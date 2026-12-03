import Accelerate
import AVFoundation
import Foundation
import Observation

/// One recorded take: audio plus everything the fast and tempo lanes found.
/// Saved as Documents/Takes/<id>/take.json next to audio.caf. Lyrics, sung melody
/// and AI cleanup get added to this same record later.
struct Take: Codable, Identifiable, Hashable {
    struct ChordMark: Codable, Hashable {
        var name: String
        /// Seconds from the start of the take.
        var at: Double
    }

    struct NoteMark: Codable, Hashable {
        var at: Double
        var midi: Int
        /// 0 = low E … 5 = high e
        var string: Int
        var fret: Int
    }

    var id: UUID
    var title: String
    var createdAt: Date
    var duration: Double
    var key: String?
    var bpm: Double?
    var beatsPerBar: Int
    /// Bar start times (seconds from the start), projected from the tempo lane.
    var barTimes: [Double]
    var chords: [ChordMark]
    var notes: [NoteMark]
    var audioFileName: String

    /// Distinct chords in order of first appearance, e.g. "Bm G D A".
    var chordSummary: String {
        var seen: [String] = []
        for chord in chords where !seen.contains(chord.name) { seen.append(chord.name) }
        return seen.prefix(6).map(LiveDashboardView.pretty).joined(separator: " ")
    }

    /// The same notes with string/fret re-chosen over the whole take (the live tab
    /// can only look backwards). Older takes get this when they're loaded.
    func refingered() -> Take {
        var copy = fixingOctaveSlips()
        let notes = copy.notes
        let spots = Fretboard.bestFingering(midis: notes.map(\.midi), times: notes.map(\.at))
        for (index, spot) in spots.enumerated() {
            if let spot {
                copy.notes[index].string = spot.string
                copy.notes[index].fret = spot.fret
            }
        }
        return copy
    }

    /// Pitch detection slips by an octave now and then (an E3 inside a 12th-fret riff).
    /// A slip is a lone note 10+ semitones from both neighbours while they're close to
    /// each other (within 9); it moves by octaves toward them. A real move down the neck
    /// is followed by more low notes, so it's left alone. End notes need a 12+ leap from
    /// their one neighbour. Mirrors fix_octave_slips in prototypes/fastlane_reference.py.
    func fixingOctaveSlips() -> Take {
        var copy = self
        for index in copy.notes.indices {
            let neighbours = [index - 1, index + 1]
                .filter { copy.notes.indices.contains($0) }
                .map { copy.notes[$0].midi }
            guard !neighbours.isEmpty else { continue }
            if neighbours.count == 2, abs(neighbours[0] - neighbours[1]) > 9 { continue }
            let midi = copy.notes[index].midi
            let minLeap = neighbours.count == 2 ? 10 : 12
            guard neighbours.allSatisfy({ abs(midi - $0) >= minLeap }) else { continue }
            let target = Double(neighbours.reduce(0, +)) / Double(neighbours.count)
            let candidates = [-2, -1, 1, 2].map { midi + 12 * $0 }
            guard let best = candidates.min(by: { abs(Double($0) - target) < abs(Double($1) - target) }),
                  abs(Double(best) - target) <= 7 else { continue }
            copy.notes[index].midi = best
        }
        return copy
    }

    /// Bar boundaries to use for charts: the detected ones, or 4-second blocks.
    var effectiveBarTimes: [Double] {
        if barTimes.count >= 2 { return barTimes }
        return stride(from: 0, to: max(duration, 4), by: 4).map { $0 }
    }
}

/// Keeps the list of takes and reads/writes them on disk.
@MainActor
@Observable
final class TakeStore {
    private(set) var takes: [Take] = []

    private let folder: URL = URL.documentsDirectory.appending(path: "Takes", directoryHint: .isDirectory)

    init() {
        load()
    }

    func load() {
        try? FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
        let decoder = JSONDecoder()
        decoder.dateDecodingStrategy = .iso8601
        let entries = (try? FileManager.default.contentsOfDirectory(at: folder, includingPropertiesForKeys: nil)) ?? []
        takes = entries.compactMap { directory in
            guard let data = try? Data(contentsOf: directory.appending(path: "take.json")),
                  let take = try? decoder.decode(Take.self, from: data) else { return nil }
            return take.refingered()
        }
        .sorted { $0.createdAt > $1.createdAt }
    }

    /// Where a new take's audio goes (the folder is created).
    func newAudioURL(for id: UUID) -> URL {
        let directory = folder.appending(path: id.uuidString, directoryHint: .isDirectory)
        try? FileManager.default.createDirectory(at: directory, withIntermediateDirectories: true)
        return directory.appending(path: "audio.caf")
    }

    func audioURL(for take: Take) -> URL {
        folder.appending(path: take.id.uuidString, directoryHint: .isDirectory).appending(path: take.audioFileName)
    }

    /// Turns a finished capture into a saved take.
    @discardableResult
    func save(_ capture: LiveListener.TakeCapture) -> Take {
        let formatter = DateFormatter()
        formatter.dateFormat = "MMM d, h:mm a"
        let take = Take(
            id: capture.id,
            title: "Take · \(formatter.string(from: .now))",
            createdAt: .now,
            duration: capture.duration,
            key: capture.key,
            bpm: capture.bpm,
            beatsPerBar: capture.beatsPerBar,
            barTimes: capture.barTimes,
            chords: capture.chords.map { Take.ChordMark(name: $0.name, at: $0.at) },
            notes: capture.notes.map { Take.NoteMark(at: $0.at, midi: $0.midi, string: $0.string, fret: $0.fret) },
            audioFileName: capture.audioURL.lastPathComponent
        ).refingered()
        write(take)
        takes.insert(take, at: 0)
        if AppSettings.isOn(AppSettings.levelTakes) { Self.makeLoud(capture.audioURL) }
        return take
    }

    /// Levels a take for playback. The mic records with no automatic gain
    /// (`.measurement` mode, right for the iRig), so built-in-mic takes come out very
    /// quiet and a hot iRig take could come out loud. Every take is brought to the
    /// same average level, about -20 dBFS RMS: a comfortable level, quieter than
    /// commercial music (around -9 to -14), so nothing blasts out at full volume.
    /// Quiet takes go up (at most +36 dB), loud ones come down (at most -12 dB), and a
    /// soft limiter rounds off the few peaks that would clip. Safe to call again: a
    /// take within 1 dB of the target isn't rewritten.
    static func makeLoud(_ url: URL, targetRMSDB: Float = -20, maxGainDB: Float = 36, maxCutDB: Float = 12) {
        guard let input = try? AVAudioFile(forReading: url) else { return }
        let format = input.processingFormat
        let frames = AVAudioFrameCount(input.length)
        guard frames > 0,
              let buffer = AVAudioPCMBuffer(pcmFormat: format, frameCapacity: frames),
              (try? input.read(into: buffer)) != nil,
              let channels = buffer.floatChannelData else { return }
        let count = Int(buffer.frameLength)
        let channelCount = Int(format.channelCount)

        var sumSquares: Float = 0
        for channel in 0..<channelCount {
            var meanSquare: Float = 0
            vDSP_measqv(channels[channel], 1, &meanSquare, vDSP_Length(count))
            sumSquares += meanSquare
        }
        let rms = (sumSquares / Float(channelCount)).squareRoot()
        guard rms > 0 else { return }
        let gainDB = max(-maxCutDB, min(maxGainDB, targetRMSDB - 20 * log10(rms)))
        guard abs(gainDB) >= 1 else { return }
        var gain = pow(10, gainDB / 20)

        let knee: Float = 0.8
        for channel in 0..<channelCount {
            let samples = channels[channel]
            vDSP_vsmul(samples, 1, &gain, samples, 1, vDSP_Length(count))
            for index in 0..<count {
                let magnitude = abs(samples[index])
                if magnitude > knee {
                    // Above the knee, ease towards 1.0 instead of clipping.
                    let limited = knee + (1 - knee) * tanh((magnitude - knee) / (1 - knee))
                    samples[index] = samples[index] < 0 ? -limited : limited
                }
            }
        }

        let tempURL = FileManager.default.temporaryDirectory.appending(path: "loud-\(UUID().uuidString).caf")
        do {
            let output = try AVAudioFile(forWriting: tempURL, settings: format.settings,
                                         commonFormat: format.commonFormat, interleaved: format.isInterleaved)
            try output.write(from: buffer)
        } catch {
            return
        }
        _ = try? FileManager.default.replaceItemAt(url, withItemAt: tempURL)
    }

    func rename(_ take: Take, to title: String) {
        guard let index = takes.firstIndex(where: { $0.id == take.id }) else { return }
        let trimmed = title.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !trimmed.isEmpty else { return }
        takes[index].title = trimmed
        write(takes[index])
    }

    func delete(_ take: Take) {
        try? FileManager.default.removeItem(at: folder.appending(path: take.id.uuidString, directoryHint: .isDirectory))
        takes.removeAll { $0.id == take.id }
    }

    private func write(_ take: Take) {
        let encoder = JSONEncoder()
        encoder.outputFormatting = [.prettyPrinted, .sortedKeys]
        encoder.dateEncodingStrategy = .iso8601
        let directory = folder.appending(path: take.id.uuidString, directoryHint: .isDirectory)
        try? FileManager.default.createDirectory(at: directory, withIntermediateDirectories: true)
        if let data = try? encoder.encode(take) {
            try? data.write(to: directory.appending(path: "take.json"), options: .atomic)
        }
    }
}

/// Plays a take's audio and reports the playhead.
@MainActor
@Observable
final class TakePlayer {
    private(set) var isPlaying = false
    private(set) var currentTime: Double = 0
    @ObservationIgnored private var player: AVAudioPlayer?
    @ObservationIgnored private var pollTask: Task<Void, Never>?

    func toggle(url: URL) {
        if isPlaying {
            pause()
            return
        }
        do {
            if player == nil || player?.url != url {
                if AppSettings.isOn(AppSettings.levelTakes) {
                    TakeStore.makeLoud(url)   // takes saved before the boost existed
                }
                player = try AVAudioPlayer(contentsOf: url)
                player?.volume = 1
                player?.prepareToPlay()
            }
            let session = AVAudioSession.sharedInstance()
            if session.category != .playAndRecord {
                try session.setCategory(.playback)
            }
            try session.setActive(true)
            player?.play()
            isPlaying = true
            pollTask = Task { [weak self] in
                while let self, self.isPlaying, !Task.isCancelled {
                    self.currentTime = self.player?.currentTime ?? 0
                    if self.player?.isPlaying == false { self.isPlaying = false }
                    try? await Task.sleep(for: .milliseconds(40))
                }
            }
        } catch {
            isPlaying = false
        }
    }

    /// Moves the playhead (loads the take if it isn't yet).
    func seek(to time: Double, url: URL) {
        if player == nil || player?.url != url {
            if AppSettings.isOn(AppSettings.levelTakes) { TakeStore.makeLoud(url) }
            player = try? AVAudioPlayer(contentsOf: url)
            player?.prepareToPlay()
        }
        player?.currentTime = max(0, time)
        currentTime = player?.currentTime ?? 0
    }

    func pause() {
        player?.pause()
        isPlaying = false
        pollTask?.cancel()
    }

    func stop() {
        player?.stop()
        player = nil
        isPlaying = false
        currentTime = 0
        pollTask?.cancel()
    }
}

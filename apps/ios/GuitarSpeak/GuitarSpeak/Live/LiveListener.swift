import AVFoundation
import Foundation
import Observation

/// Listens to the input continuously and keeps a live picture of the music, in
/// three lanes that update at different speeds (design doc §13–14):
///
/// | Lane    | Updates            | What                                   | How                         |
/// |---------|--------------------|----------------------------------------|-----------------------------|
/// | Fast    | every ~43 ms       | chord, single note + cents, level      | `FastLane` on the input tap |
/// | Tempo   | every 2 s (8 s)    | BPM, beat grid → beat light, bar count | Music Understanding, rhythm |
/// | Context | every 6 s (12 s)   | key, energy, instruments               | Music Understanding         |
///
/// First on-device test (2026-12-01) showed the single-lane version took 5–10 s to
/// notice a chord change; chords now come from the fast lane.
@MainActor
@Observable
final class LiveListener {
    enum Phase: Equatable {
        case idle, warmingUp, ready, listening
    }

    struct Change: Identifiable {
        let id = UUID()
        let name: String
        let at: TimeInterval
    }

    /// One plucked note placed on the neck, for the tab strip.
    struct TabNote: Identifiable {
        let id = UUID()
        let at: TimeInterval
        let midi: Int
        /// 0 = low E … 5 = high e
        let string: Int
        let fret: Int
    }

    // MARK: State shown by the dashboard

    private(set) var phase: Phase = .idle
    private(set) var analyzerStatus = "Warming up the analyzer…"
    private(set) var routeDescription = "—"
    private(set) var errorMessage: String?
    private(set) var elapsed: TimeInterval = 0
    private(set) var levelDB: Double = -120
    private(set) var tooQuiet = false

    // Fast lane
    /// The chord being heard right now (instant).
    private(set) var chord: String?
    /// Chords that held for at least `chordCommitSeconds`. Brief blips while
    /// changing chords (open strings ringing) never make it in here.
    private(set) var chordTrail: [Change] = []
    private(set) var note: String?
    private(set) var cents: Double = 0
    /// Single notes for the tab strip (last ~2 minutes).
    private(set) var tabNotes: [TabNote] = []

    // Tempo lane
    private(set) var bpm: Double?
    private(set) var beatsPerBar = 4
    /// 0-based beat within the bar, or -1 when unknown.
    private(set) var beatInBar = -1
    private(set) var barNumber = 0

    // Context lane
    private(set) var key: String?
    private(set) var keyLocked = false
    private(set) var keyHistory: [Change] = []
    private(set) var pace: Double?
    private(set) var instruments: [MusicReport.InstrumentSummary] = []

    // Diagnostics
    private(set) var lastTempoSeconds: Double?
    private(set) var lastContextSeconds: Double?
    private(set) var analysesRun = 0

    /// What a take captured, handed to the take store when recording stops.
    struct TakeCapture {
        let id: UUID
        let audioURL: URL
        let duration: TimeInterval
        let chords: [Change]        // times relative to the take start
        let notes: [TabNote]        // times relative to the take start
        let barTimes: [TimeInterval]
        let key: String?
        let bpm: Double?
        let beatsPerBar: Int
    }

    /// True while a take is being recorded (Songs tab).
    private(set) var isRecordingTake = false
    private(set) var takeStartedAt: TimeInterval = 0

    let chordCommitSeconds = 0.25
    let tempoWindowSeconds = 8.0
    let tempoEverySeconds = 2.0
    let contextWindowSeconds = 12.0
    let contextEverySeconds = 6.0

    var isListening: Bool { phase == .listening }

    var singingDetected: Bool {
        guard let vocal = instruments.first(where: { $0.name.lowercased().contains("vocal") }) else { return false }
        return vocal.meanActivity > 0.15 || vocal.activeSeconds > 1
    }

    // MARK: Internals

    private enum Lane { case tempo, context }

    @ObservationIgnored private let analyzer: any MusicAnalyzer
    @ObservationIgnored private let clock = ContinuousClock()
    @ObservationIgnored private var engine: AVAudioEngine?
    @ObservationIgnored private var ring: SampleRing?
    @ObservationIgnored private var fastLane: FastLane?
    @ObservationIgnored private var loopTask: Task<Void, Never>?
    @ObservationIgnored private var startedAt: ContinuousClock.Instant?
    @ObservationIgnored private var isAnalyzing = false
    @ObservationIgnored private var recentKeys: [String] = []
    @ObservationIgnored private var beatAnchor: ContinuousClock.Instant?
    @ObservationIgnored private var beatAnchorIndex = 0
    @ObservationIgnored private var beatPeriod: Double?
    @ObservationIgnored private var beatAnchorElapsed: Double?
    @ObservationIgnored private var fretboard = Fretboard()
    @ObservationIgnored private var chordStartedAt: TimeInterval = 0
    @ObservationIgnored private var sink: AudioFileSink?
    @ObservationIgnored private var takeID: UUID?
    @ObservationIgnored private var takeAudioURL: URL?
    @ObservationIgnored private var takeChords: [Change] = []
    @ObservationIgnored private var takeNotes: [TabNote] = []

    init(analyzer: any MusicAnalyzer = AppleMusicAnalyzer()) {
        self.analyzer = analyzer
    }

    // MARK: Lifecycle

    /// Load the models up front so the first live update is fast.
    func warmUp() async {
        guard phase == .idle else { return }
        phase = .warmingUp
        do {
            let seconds = try await AnalyzerWarmup.run(with: analyzer)
            analyzerStatus = String(format: "Analyzer ready (warm-up %.1f s)", seconds)
        } catch {
            analyzerStatus = "Warm-up failed: \(error.localizedDescription)"
        }
        if phase == .warmingUp { phase = .ready }
    }

    func start() async {
        guard phase != .listening else { return }
        errorMessage = nil
        guard await AVAudioApplication.requestRecordPermission() else {
            errorMessage = "Microphone access is off. Turn it on in Settings → Privacy & Security → Microphone → Guitar Speech."
            return
        }
        do {
            let session = AVAudioSession.sharedInstance()
            try session.setCategory(.playAndRecord, mode: .measurement, options: [.defaultToSpeaker])
            try session.setPreferredSampleRate(48_000)
            try session.setActive(true)
            routeDescription = session.currentRoute.inputs
                .map { "\($0.portName) (\($0.channels?.count ?? 0) ch)" }
                .joined(separator: ", ")

            let engine = AVAudioEngine()
            let input = engine.inputNode
            let format = input.outputFormat(forBus: 0)
            guard format.sampleRate > 0, format.channelCount > 0 else {
                errorMessage = "No audio input is available."
                return
            }
            let ring = SampleRing(sampleRate: format.sampleRate, seconds: contextWindowSeconds + 2)
            let fastLane = FastLane(sampleRate: format.sampleRate)
            let sink = AudioFileSink(sampleRate: format.sampleRate)
            input.installTap(onBus: 0, bufferSize: 4096, format: format,
                             block: ring.makeTapBlock(fastLane: fastLane, sink: sink))
            engine.prepare()
            try engine.start()

            self.engine = engine
            self.ring = ring
            self.fastLane = fastLane
            self.sink = sink
            resetResults()
            startedAt = clock.now
            phase = .listening
            loopTask = Task { [weak self] in
                await self?.runLoop()
            }
        } catch {
            errorMessage = "Couldn't start listening: \(error.localizedDescription)"
            stopEngine()
        }
    }

    /// Stops listening. A take in progress is finished and returned (so it isn't lost).
    @discardableResult
    func stop() -> TakeCapture? {
        let capture = isRecordingTake ? endTake() : nil
        loopTask?.cancel()
        loopTask = nil
        stopEngine()
        beatInBar = -1
        levelDB = -120
        tooQuiet = false
        note = nil
        if phase == .listening { phase = .ready }
        return capture
    }

    private func stopEngine() {
        engine?.inputNode.removeTap(onBus: 0)
        engine?.stop()
        engine = nil
        fastLane = nil
        sink?.stop()
        sink = nil
    }

    // MARK: Takes

    /// Starts recording a take (starting to listen first if needed). Returns false if
    /// the audio file couldn't be opened.
    func beginTake(id: UUID, audioURL: URL) async -> Bool {
        if phase != .listening { await start() }
        guard phase == .listening, let sink else { return false }
        do {
            try sink.start(url: audioURL)
        } catch {
            errorMessage = "Couldn't start recording: \(error.localizedDescription)"
            return false
        }
        takeID = id
        takeAudioURL = audioURL
        takeStartedAt = elapsed
        takeChords = []
        takeNotes = []
        if let current = chordTrail.last, current.name == chord {
            takeChords.append(Change(name: current.name, at: 0))
        }
        isRecordingTake = true
        return true
    }

    /// Stops recording and returns what was captured.
    func endTake() -> TakeCapture? {
        guard isRecordingTake, let id = takeID, let url = takeAudioURL else { return nil }
        sink?.stop()
        isRecordingTake = false
        let start = takeStartedAt
        let end = elapsed
        let bars = barLineTimes(from: start, to: end).map { $0 - start }
        let capture = TakeCapture(
            id: id,
            audioURL: url,
            duration: max(0, end - start),
            chords: takeChords,
            notes: takeNotes,
            barTimes: bars,
            key: key,
            bpm: bpm,
            beatsPerBar: beatsPerBar
        )
        takeID = nil
        takeAudioURL = nil
        takeChords = []
        takeNotes = []
        return capture
    }

    /// Live "Clear": forgets the chord trail, timeline, key history and live tab without
    /// stopping, so a new song starts fresh. The current chord stays; the key is found
    /// again in about 6 s. A take being recorded keeps everything it has captured.
    func clearHistory() {
        chordTrail = chord.map { [Change(name: $0, at: elapsed)] } ?? []
        tabNotes = []
        fretboard.reset()
        key = nil
        keyLocked = false
        keyHistory = []
        recentKeys = []
    }

    private func resetResults() {
        elapsed = 0
        chord = nil
        chordTrail = []
        chordStartedAt = 0
        note = nil
        cents = 0
        bpm = nil
        beatsPerBar = 4
        beatInBar = -1
        barNumber = 0
        beatAnchor = nil
        beatPeriod = nil
        beatAnchorElapsed = nil
        tabNotes = []
        fretboard.reset()
        key = nil
        keyLocked = false
        keyHistory = []
        recentKeys = []
        pace = nil
        instruments = []
        lastTempoSeconds = nil
        lastContextSeconds = nil
        analysesRun = 0
    }

    // MARK: Live loop

    private func runLoop() async {
        // Start "overdue" so each lane runs as soon as it has enough audio.
        var lastTempo = clock.now - .seconds(60)
        var lastContext = clock.now - .seconds(60)
        while !Task.isCancelled && phase == .listening {
            tick()
            if !isAnalyzing, let ring {
                let available = ring.availableSeconds
                if available >= 4, lastTempo.duration(to: clock.now) >= .seconds(tempoEverySeconds) {
                    lastTempo = clock.now
                    isAnalyzing = true
                    Task { await analyze(lane: .tempo, ring: ring) }
                } else if available >= 6, lastContext.duration(to: clock.now) >= .seconds(contextEverySeconds) {
                    lastContext = clock.now
                    isAnalyzing = true
                    Task { await analyze(lane: .context, ring: ring) }
                }
            }
            try? await Task.sleep(for: .milliseconds(40))
        }
    }

    /// Per-frame updates: clock, level meter, fast lane, beat light.
    private func tick() {
        if let startedAt {
            elapsed = Self.seconds(startedAt.duration(to: clock.now))
        }
        if let ring {
            levelDB = ring.latestLevelDB
        }
        if let fastLane {
            let snapshot = fastLane.snapshot()
            if snapshot.chord != chord {
                chord = snapshot.chord
                chordStartedAt = elapsed
            }
            // Commit a chord once it has held long enough; blips never get in.
            if let name = chord, name != chordTrail.last?.name, elapsed - chordStartedAt >= chordCommitSeconds {
                let change = Change(name: name, at: chordStartedAt)
                chordTrail.append(change)
                chordTrail.removeAll { elapsed - $0.at > 150 }
                // Move the hand to the chord only when strumming. While picking, the chord
                // detector reports passing "chords" that would yank a 12th-fret riff down
                // to open position (seen on the 2026-12-02 15:38 take).
                let picking = tabNotes.last.map { elapsed - $0.at < 1.5 } ?? false
                if !picking, let shape = ChordShapes.shape(for: name) { fretboard.follow(shape) }
                if isRecordingTake {
                    takeChords.append(Change(name: name, at: max(0, change.at - takeStartedAt)))
                }
            }
            note = snapshot.note
            cents = snapshot.cents
            let events = fastLane.drainNoteEvents()
            if !events.isEmpty {
                for event in events {
                    if let spot = fretboard.place(midi: event.midi) {
                        tabNotes.append(TabNote(at: event.time, midi: event.midi, string: spot.string, fret: spot.fret))
                        if isRecordingTake, event.time >= takeStartedAt {
                            takeNotes.append(TabNote(at: event.time - takeStartedAt, midi: event.midi,
                                                     string: spot.string, fret: spot.fret))
                        }
                    }
                }
                tabNotes.removeAll { elapsed - $0.at > 150 }
            }
        }
        if let anchor = beatAnchor, let period = beatPeriod, period > 0 {
            let since = Self.seconds(anchor.duration(to: clock.now))
            if since >= 0 {
                beatInBar = (beatAnchorIndex + Int(since / period)) % beatsPerBar
            }
            barNumber = Int(elapsed / (period * Double(beatsPerBar))) + 1
        }
    }

    private func analyze(lane: Lane, ring: SampleRing) async {
        defer { isAnalyzing = false }

        let windowSeconds = lane == .tempo ? tempoWindowSeconds : contextWindowSeconds
        let samples = ring.snapshot(lastSeconds: windowSeconds)
        let sampleRate = ring.sampleRate
        let windowEnd = clock.now
        let snapshotSeconds = Double(samples.count) / sampleRate
        let at = elapsed
        let features: Set<MusicFeature> = lane == .tempo ? [.rhythm] : [.key, .pace, .instruments]

        do {
            let written = try await Task.detached(priority: .userInitiated) {
                try LevelNormalizer.writeNormalized(samples: samples, sampleRate: sampleRate)
            }.value
            defer { try? FileManager.default.removeItem(at: written.url) }

            // Near-silence: don't boost room noise into "music".
            tooQuiet = written.originalPeakDB < -55
            guard !tooQuiet else { return }

            let report = try await analyzer.analyze(fileURL: written.url, sourceName: "live", features: features)
            guard phase == .listening else { return }
            analysesRun += 1
            switch lane {
            case .tempo:
                lastTempoSeconds = report.analysisSeconds
                applyTempo(report, windowEnd: windowEnd, snapshotSeconds: snapshotSeconds)
            case .context:
                lastContextSeconds = report.analysisSeconds
                applyContext(report, at: at)
            }
        } catch {
            errorMessage = "Live analysis: \(error.localizedDescription)"
        }
    }

    private func applyTempo(_ report: MusicReport, windowEnd: ContinuousClock.Instant, snapshotSeconds: Double) {
        if let tempo = report.beatsPerMinute ?? report.bpmFromBeatGaps, tempo > 0 {
            bpm = tempo
            beatPeriod = 60 / tempo
        }
        if report.barTimes.count >= 2, !report.beatTimes.isEmpty {
            let perBar = Double(report.beatTimes.count) / Double(report.barTimes.count)
            beatsPerBar = max(2, min(7, Int(perBar.rounded())))
        }
        if let lastBeat = report.beatTimes.last {
            let barStart = report.barTimes.last(where: { $0 <= lastBeat + 0.01 }) ?? report.beatTimes.first ?? 0
            let beatsIntoBar = report.beatTimes.filter { $0 >= barStart - 0.01 && $0 <= lastBeat + 0.01 }.count
            beatAnchorIndex = max(0, beatsIntoBar - 1) % beatsPerBar
            let anchor = windowEnd - .seconds(max(0, snapshotSeconds - lastBeat))
            beatAnchor = anchor
            if let startedAt {
                beatAnchorElapsed = Self.seconds(startedAt.duration(to: anchor))
            }
        }
    }

    /// Start times (seconds since listening began) of bars between `from` and `to`,
    /// projected from the latest beat grid. Empty until a tempo is known.
    func barLineTimes(from: TimeInterval, to: TimeInterval) -> [TimeInterval] {
        guard let anchor = beatAnchorElapsed, let period = beatPeriod, period > 0 else { return [] }
        let barLength = period * Double(beatsPerBar)
        let firstBarStart = anchor - Double(beatAnchorIndex) * period
        let startIndex = Int(((from - firstBarStart) / barLength).rounded(.up))
        let endIndex = Int(((to - firstBarStart) / barLength).rounded(.down))
        guard startIndex <= endIndex, endIndex - startIndex < 200 else { return [] }
        return (startIndex...endIndex).map { firstBarStart + Double($0) * barLength }
    }

    private func applyContext(_ report: MusicReport, at: TimeInterval) {
        // Key: majority of the last 3 context windows; "locked" when 2+ agree.
        if let windowKey = report.dominantKey {
            recentKeys.append(windowKey)
            if recentKeys.count > 3 { recentKeys.removeFirst() }
        }
        var votes: [String: Int] = [:]
        for k in recentKeys { votes[k, default: 0] += 1 }
        if let best = votes.max(by: { $0.value < $1.value }) {
            if best.key != key {
                keyHistory.append(Change(name: best.key, at: at))
            }
            key = best.key
            keyLocked = best.value >= 2
        }
        pace = report.averagePace
        instruments = report.instruments
    }

    private static func seconds(_ duration: Duration) -> Double {
        let parts = duration.components
        return Double(parts.seconds) + Double(parts.attoseconds) / 1e18
    }
}

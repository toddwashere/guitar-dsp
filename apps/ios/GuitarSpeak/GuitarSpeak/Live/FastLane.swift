import Accelerate
import Foundation

/// The fast lane: current chord and single note, updated every ~43 ms.
///
/// Runs on the input tap thread, fed with mono samples. A line-by-line port of
/// `apps/ios/prototypes/fastlane_reference.py`, whose parameters were tuned on
/// Todd's recordings (2026-12-02): it followed Bm → G → D → A on the slow and fast
/// takes and read "Mary Had a Little Lamb" note for note.
///
/// Chord: 8192-point Hann FFT every 2048 samples → 12-bin chroma (70–1600 Hz,
/// √magnitude) plus a bass chroma (70–260 Hz) → smoothed → cosine match against
/// overtone-aware major/minor templates, + a bonus when the chord's root is in the
/// bass → must beat the current chord by a margin for 2 frames to switch.
/// Note: YIN pitch detection on the newest 4096 samples (70–1200 Hz).
///
/// Later this moves to shared C++ (design doc §7) so the Mac plugin and Android
/// get the same detector; the Python reference keeps the two honest.
final class FastLane: @unchecked Sendable {
    /// A single plucked note, for the tab strip: when it started and its MIDI pitch.
    struct NoteEvent: Sendable {
        /// Seconds since listening started (audio clock).
        let time: Double
        let midi: Int
    }

    struct Snapshot: Sendable, Equatable {
        /// e.g. "Bm", "F#" (nil until the first confident chord).
        var chord: String?
        /// e.g. "G#4" (nil when there's no clear single pitch, as in a strum).
        var note: String?
        /// How far the note is from perfectly in tune, -50…+50.
        var cents: Double = 0
        var frequency: Double?
    }

    // MARK: Parameters (keep in sync with fastlane_reference.py)

    private let fftSize = 8192
    private let log2n: vDSP_Length = 13
    private let hop = 2048
    private let alpha: Float = 0.4
    private let holdFrames = 2
    private let threshold: Float = 0.45
    private let bassWeight: Float = 0.25
    private let switchMargin: Float = 0.04
    private let gateRelativeDB = 30.0
    private let gateAbsoluteDB = -75.0
    private let peakDecayDBPerSecond = 6.0

    private let yinWindow = 4096
    private let yinThreshold: Float = 0.15
    private let minFrequency = 70.0
    private let maxFrequency = 1200.0
    private let noteHoldFrames = 2

    // Note onsets (for tab): spectral-flux peak on the newest 2048 samples.
    private let onsetSize = 2048
    private let onsetLog2n: vDSP_Length = 11
    private let onsetThresholdRatio: Float = 2.0
    private let onsetThresholdFloor: Float = 10.0
    private let onsetMinGapFrames = 2
    private let onsetHistoryFrames = 16
    private let onsetPitchWaitFrames = 3

    static let noteNames = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]

    // MARK: Working state (touched only on the tap thread)

    private let sampleRate: Double
    private let fftSetup: FFTSetup
    private var fifo: [Float] = []
    private let window: [Float]
    private var windowed: [Float]
    private var real: [Float]
    private var imag: [Float]
    private var magnitudes: [Float]
    private var correlation: [Float]
    private var cmnd: [Float]
    private let fullBins: [(bin: Int, pitchClass: Int)]
    private let bassBins: [(bin: Int, pitchClass: Int)]
    private var smoothChroma = [Float](repeating: 0, count: 12)
    private var smoothBass = [Float](repeating: 0, count: 12)
    private var peakDB = -120.0

    private let chordNames: [String]
    private let templates: [[Float]]
    private let roots: [Int]
    private var currentChord: Int?
    private var candidateChord: Int?
    private var candidateCount = 0

    private var shownNote: String?
    private var candidateNote: String?
    private var candidateNoteCount = 0

    private let onsetSetup: FFTSetup
    private let onsetWindow: [Float]
    private var onsetWindowed: [Float]
    private var onsetReal: [Float]
    private var onsetImag: [Float]
    private var onsetMagnitudes: [Float]
    private var previousLogSpectrum: [Float]?
    private let onsetBins: ClosedRange<Int>
    private var fluxHistory: [Float] = []
    private var gateHistory: [Bool] = []
    private var frameTimes: [Double] = []
    private var frameIndex = 0
    private var lastOnsetFrame = -99
    private var levelHistory: [Double] = []
    private var brightnessHistory: [Double] = []
    private let brightnessLowBins: [Int]
    private let brightnessHighBins: [Int]
    /// `rise`: how much louder the attack is than the quietest of the 3 frames before (dB).
    /// `fluxRatio`: onset strength over the recent median. `brightness`: see analyzeFrame.
    private var pendingOnset: (frame: Int, time: Double, rise: Double, fluxRatio: Double, brightness: Double)?
    private var lastNoteMidi: Int?
    private var lastNoteTime = -Double.infinity

    // A real pick makes the level jump; a second flux bump from the same pluck (pick
    // noise, then the string) doesn't. On the Mary Had a Little Lamb take real notes
    // rose ≥ 5.9 dB and the phantom repeats ≤ 2.7 dB (most went down), and these rules
    // give exactly the 26-note verse with no doubles.
    private let sameNoteMinRiseDB = 4.0      // re-picking the same note
    private let sameNoteMinGap = 0.15        // s; closer same-pitch onsets are one pluck
    private let newNoteMinRiseDB = 0.0       // a different note must at least not fade
    // Last-resort pitch for low picks (see analyzeFrame).
    private let lowPickMaxBrightness = 3.0
    private let lowPickMinRiseDB = 4.0
    private let lowPickMinFluxRatio = 13.0
    private var samplesConsumed = 0

    // MARK: Published to the UI

    private let lock = NSLock()
    private var published = Snapshot()
    private var pendingEvents: [NoteEvent] = []

    init(sampleRate: Double) {
        self.sampleRate = sampleRate
        guard let setup = vDSP_create_fftsetup(13, FFTRadix(kFFTRadix2)) else {
            fatalError("vDSP FFT setup failed")
        }
        fftSetup = setup
        window = vDSP.window(ofType: Float.self, usingSequence: .hanningDenormalized, count: 8192, isHalfWindow: false)
        windowed = [Float](repeating: 0, count: 8192)
        real = [Float](repeating: 0, count: 4096)
        imag = [Float](repeating: 0, count: 4096)
        magnitudes = [Float](repeating: 0, count: 4096)
        correlation = [Float](repeating: 0, count: 4096)
        cmnd = [Float](repeating: 1, count: 4096)

        let binWidth = sampleRate / 8192
        brightnessLowBins = Array((1..<4096).filter { Double($0) * binWidth > 70 && Double($0) * binWidth < 500 })
        brightnessHighBins = Array((1..<4096).filter { Double($0) * binWidth > 1000 && Double($0) * binWidth < 5000 })
        fullBins = Self.pitchClassBins(lowHz: 70, highHz: 1600, binWidth: binWidth)
        bassBins = Self.pitchClassBins(lowHz: 70, highHz: 260, binWidth: binWidth)

        guard let shortSetup = vDSP_create_fftsetup(11, FFTRadix(kFFTRadix2)) else {
            fatalError("vDSP FFT setup failed")
        }
        onsetSetup = shortSetup
        onsetWindow = vDSP.window(ofType: Float.self, usingSequence: .hanningDenormalized, count: 2048, isHalfWindow: false)
        onsetWindowed = [Float](repeating: 0, count: 2048)
        onsetReal = [Float](repeating: 0, count: 1024)
        onsetImag = [Float](repeating: 0, count: 1024)
        onsetMagnitudes = [Float](repeating: 0, count: 1024)
        let shortBinWidth = sampleRate / 2048
        onsetBins = max(1, Int((70 / shortBinWidth).rounded(.up)))...min(1023, Int((5000 / shortBinWidth).rounded(.down)))

        let built = Self.makeTemplates()
        chordNames = built.names
        templates = built.templates
        roots = built.roots
        fifo.reserveCapacity(8192 + 8192)
    }

    deinit {
        vDSP_destroy_fftsetup(fftSetup)
        vDSP_destroy_fftsetup(onsetSetup)
    }

    /// Note starts detected since the last call, oldest first. Safe from any thread.
    func drainNoteEvents() -> [NoteEvent] {
        lock.withLock {
            let events = pendingEvents
            pendingEvents.removeAll(keepingCapacity: true)
            return events
        }
    }

    /// Latest chord and note. Safe to call from any thread.
    func snapshot() -> Snapshot {
        lock.withLock { published }
    }

    /// Feed mono input. Called from the input tap thread only.
    func process(_ samples: UnsafePointer<Float>, count: Int) {
        fifo.append(contentsOf: UnsafeBufferPointer(start: samples, count: count))
        while fifo.count >= fftSize {
            analyzeFrame()
            fifo.removeFirst(hop)
            samplesConsumed += hop
        }
    }

    // MARK: - One frame

    private func analyzeFrame() {
        let n = fftSize

        // Level of the newest hop, and an adaptive gate: within 30 dB of the recent
        // loudest frame (that peak decays 6 dB/s) and above -75 dBFS.
        var meanSquare: Float = 0
        fifo.withUnsafeBufferPointer { p in
            vDSP_measqv(p.baseAddress! + (n - hop), 1, &meanSquare, vDSP_Length(hop))
        }
        let levelDB = 10 * log10(Double(meanSquare) + 1e-12)
        peakDB = max(levelDB, peakDB - peakDecayDBPerSecond * Double(hop) / sampleRate)
        let gateOpen = levelDB > gateAbsoluteDB && levelDB > peakDB - gateRelativeDB

        computeSpectrum()
        // Brightness: high band (1–5 kHz) over low band (70–500 Hz). A strum is bright
        // (3–22 on the test takes); a single low pick is dark (0.8–2.8).
        var lowSum: Float = 0
        var highSum: Float = 0
        for bin in brightnessLowBins { lowSum += magnitudes[bin] }
        for bin in brightnessHighBins { highSum += magnitudes[bin] }
        let brightness = Double(highSum / (lowSum + 1e-9))

        // Chroma (√magnitude, 70–1600 Hz) and bass chroma (magnitude, 70–260 Hz).
        var chroma = [Float](repeating: 0, count: 12)
        var bass = [Float](repeating: 0, count: 12)
        for entry in fullBins { chroma[entry.pitchClass] += magnitudes[entry.bin].squareRoot() }
        for entry in bassBins { bass[entry.pitchClass] += magnitudes[entry.bin] }
        for i in 0..<12 {
            smoothChroma[i] = (1 - alpha) * smoothChroma[i] + alpha * chroma[i]
            smoothBass[i] = (1 - alpha) * smoothBass[i] + alpha * bass[i]
        }

        let label = gateOpen ? bestChord() : nil
        if label == nil || label == currentChord {
            candidateChord = nil
            candidateCount = 0
        } else if label == candidateChord {
            candidateCount += 1
            if candidateCount >= holdFrames {
                currentChord = label
                candidateChord = nil
                candidateCount = 0
            }
        } else {
            candidateChord = label
            candidateCount = 1
        }

        // Single note.
        // Note onsets for the tab strip (decided one frame late: peak picking).
        let frameTime = Double(samplesConsumed + fftSize) / sampleRate
        trackOnset(gateOpen: gateOpen, time: frameTime, levelDB: levelDB, brightness: brightness)

        var noteName: String?
        var cents = 0.0
        var frequency: Double?
        var midiNote: Int?
        if gateOpen, let pitch = detectPitch() {
            let midi = 69 + 12 * log2(pitch / 440)
            let rounded = Int(midi.rounded())
            midiNote = rounded
            noteName = Self.noteNames[((rounded % 12) + 12) % 12] + String(rounded / 12 - 1)
            cents = (midi - Double(rounded)) * 100
            frequency = pitch
        }
        if noteName == shownNote {
            candidateNote = nil
            candidateNoteCount = 0
        } else if noteName == candidateNote {
            candidateNoteCount += 1
            if candidateNoteCount >= noteHoldFrames {
                shownNote = noteName
                candidateNote = nil
                candidateNoteCount = 0
            }
        } else {
            candidateNote = noteName
            candidateNoteCount = 1
        }

        // A pending onset becomes a note at the first confident pitch (within 3 frames).
        var newEvent: NoteEvent?
        if let pending = pendingOnset {
            // Fast picking: the 4096-sample window can still hold the previous note and
            // come back unclear, so try the newest 2048 samples before giving up.
            var onsetMidi = midiNote
            if onsetMidi == nil, gateOpen, let pitch = detectPitch(window: 2048) {
                onsetMidi = Int((69 + 12 * log2(pitch / 440)).rounded())
            }
            // Low strings: a new low note picked while the last one still rings is two
            // pitches at once, so YIN rarely gets under 0.15 (a low riff lost 10 of 34
            // picks). On the pick's last chance, take the best YIN dip if it's a new low
            // note (< 250 Hz, dip < 0.5) from a dark, strong, rising attack, so strums
            // (bright) don't turn into notes.
            if onsetMidi == nil, gateOpen, frameIndex - pending.frame >= onsetPitchWaitFrames,
               pending.brightness < lowPickMaxBrightness, pending.rise >= lowPickMinRiseDB,
               pending.fluxRatio >= lowPickMinFluxRatio,
               let pitch = detectPitch(looseMaxCMND: 0.5), pitch < 250 {
                let midi = Int((69 + 12 * log2(pitch / 440)).rounded())
                if midi != lastNoteMidi { onsetMidi = midi }
            }
            // Octave slips are fixed on saved takes (Take.fixingOctaveSlips), where the next
            // note is known: live, a big leap can't be told apart from a real move down
            // the neck.
            if let midi = onsetMidi {
                let isRepeat = midi == lastNoteMidi
                let keep = isRepeat
                    ? pending.rise >= sameNoteMinRiseDB && pending.time - lastNoteTime >= sameNoteMinGap
                    : pending.rise >= newNoteMinRiseDB
                if keep {
                    newEvent = NoteEvent(time: pending.time, midi: midi)
                    lastNoteMidi = midi
                    lastNoteTime = pending.time
                }
                pendingOnset = nil
            } else if frameIndex - pending.frame > onsetPitchWaitFrames {
                pendingOnset = nil
            }
        }
        frameIndex += 1

        let chordName = currentChord.map { chordNames[$0] }
        let snapshot = Snapshot(
            chord: chordName,
            note: shownNote,
            cents: shownNote != nil && shownNote == noteName ? cents : (shownNote != nil ? published.cents : 0),
            frequency: shownNote != nil ? (frequency ?? published.frequency) : nil
        )
        lock.withLock {
            published = snapshot
            if let newEvent {
                pendingEvents.append(newEvent)
                if pendingEvents.count > 256 { pendingEvents.removeFirst(pendingEvents.count - 256) }
            }
        }
    }

    /// Spectral flux of the newest 2048 samples (log magnitude, 70–5000 Hz). An onset is
    /// a flux peak above 2 × the recent median + 10, at least 2 frames after the last one.
    /// Tuned on the "Mary Had a Little Lamb" take: repeated notes come out separately.
    private func trackOnset(gateOpen: Bool, time: Double, levelDB: Double, brightness: Double) {
        let n = onsetSize
        fifo.withUnsafeBufferPointer { p in
            onsetWindow.withUnsafeBufferPointer { w in
                onsetWindowed.withUnsafeMutableBufferPointer { out in
                    vDSP_vmul(p.baseAddress! + (fftSize - n), 1, w.baseAddress!, 1, out.baseAddress!, 1, vDSP_Length(n))
                }
            }
        }
        onsetReal.withUnsafeMutableBufferPointer { rp in
            onsetImag.withUnsafeMutableBufferPointer { ip in
                var split = DSPSplitComplex(realp: rp.baseAddress!, imagp: ip.baseAddress!)
                onsetWindowed.withUnsafeBufferPointer { wp in
                    wp.baseAddress!.withMemoryRebound(to: DSPComplex.self, capacity: n / 2) { complex in
                        vDSP_ctoz(complex, 2, &split, 1, vDSP_Length(n / 2))
                    }
                }
                vDSP_fft_zrip(onsetSetup, &split, 1, onsetLog2n, FFTDirection(FFT_FORWARD))
                onsetMagnitudes.withUnsafeMutableBufferPointer { mp in
                    vDSP_zvabs(&split, 1, mp.baseAddress!, 1, vDSP_Length(n / 2))
                }
            }
        }
        // vDSP's real FFT is scaled by 2 relative to numpy; halve to match the reference.
        let logSpectrum = onsetBins.map { log1p(100 * onsetMagnitudes[$0] * 0.5) }
        var flux: Float = 0
        if let previous = previousLogSpectrum {
            for i in 0..<logSpectrum.count { flux += max(0, logSpectrum[i] - previous[i]) }
        }
        previousLogSpectrum = logSpectrum

        fluxHistory.append(flux)
        gateHistory.append(gateOpen)
        frameTimes.append(time)
        levelHistory.append(levelDB)
        brightnessHistory.append(brightness)
        let keep = onsetHistoryFrames + 3
        if fluxHistory.count > keep {
            fluxHistory.removeFirst(fluxHistory.count - keep)
            gateHistory.removeFirst(gateHistory.count - keep)
            frameTimes.removeFirst(frameTimes.count - keep)
            levelHistory.removeFirst(levelHistory.count - keep)
            brightnessHistory.removeFirst(brightnessHistory.count - keep)
        }

        // Peak-pick the previous frame.
        let count = fluxHistory.count
        guard count >= 3 else { return }
        let candidate = fluxHistory[count - 2]
        let before = fluxHistory[count - 3]
        let after = fluxHistory[count - 1]
        let recent = fluxHistory[0..<(count - 2)].suffix(onsetHistoryFrames).sorted()
        let median = recent.isEmpty ? 0 : recent[recent.count / 2]
        let candidateFrame = frameIndex - 1
        if gateHistory[count - 2],
           candidate > before, candidate >= after,
           candidate > median * onsetThresholdRatio + onsetThresholdFloor,
           candidateFrame - lastOnsetFrame >= onsetMinGapFrames {
            lastOnsetFrame = candidateFrame
            let attack = max(levelHistory[count - 2], levelHistory[count - 1])
            let quietBefore = levelHistory[max(0, count - 5)..<(count - 2)].min()
            let rise = quietBefore.map { attack - $0 } ?? 99
            pendingOnset = (candidateFrame, frameTimes[count - 2], rise,
                            Double(candidate) / (Double(median) + 1e-9), brightnessHistory[count - 2])
        }
    }

    /// Windowed real FFT of the whole fifo (8192 samples) into `magnitudes`.
    private func computeSpectrum() {
        let n = fftSize
        fifo.withUnsafeBufferPointer { p in
            window.withUnsafeBufferPointer { w in
                windowed.withUnsafeMutableBufferPointer { out in
                    vDSP_vmul(p.baseAddress!, 1, w.baseAddress!, 1, out.baseAddress!, 1, vDSP_Length(n))
                }
            }
        }
        real.withUnsafeMutableBufferPointer { rp in
            imag.withUnsafeMutableBufferPointer { ip in
                var split = DSPSplitComplex(realp: rp.baseAddress!, imagp: ip.baseAddress!)
                windowed.withUnsafeBufferPointer { wp in
                    wp.baseAddress!.withMemoryRebound(to: DSPComplex.self, capacity: n / 2) { complex in
                        vDSP_ctoz(complex, 2, &split, 1, vDSP_Length(n / 2))
                    }
                }
                vDSP_fft_zrip(fftSetup, &split, 1, log2n, FFTDirection(FFT_FORWARD))
                magnitudes.withUnsafeMutableBufferPointer { mp in
                    vDSP_zvabs(&split, 1, mp.baseAddress!, 1, vDSP_Length(n / 2))
                }
            }
        }
    }

    /// Index of the best-matching chord template, or nil if nothing is confident.
    private func bestChord() -> Int? {
        let mean = smoothChroma.reduce(0, +) / 12
        var centered = smoothChroma.map { $0 - mean }
        let norm = centered.reduce(0) { $0 + $1 * $1 }.squareRoot()
        guard norm > 0 else { return nil }
        centered = centered.map { $0 / norm }
        let bassMax = max(smoothBass.max() ?? 0, 1e-12)

        var scores = [Float](repeating: 0, count: templates.count)
        for j in 0..<templates.count {
            var dot: Float = 0
            for i in 0..<12 { dot += templates[j][i] * centered[i] }
            scores[j] = dot + bassWeight * smoothBass[roots[j]] / bassMax
        }
        guard let best = scores.indices.max(by: { scores[$0] < scores[$1] }),
              scores[best] >= threshold else { return nil }
        // Keep the current chord unless the challenger clearly beats it.
        if let current = currentChord, best != current, scores[best] - scores[current] < switchMargin {
            return current
        }
        return best
    }

    /// YIN fundamental frequency of the newest `window` samples (4096 by default), or nil if unclear.
    /// With `looseMaxCMND`, returns the best dip anywhere in range instead of the first
    /// one under the 0.15 threshold, if that dip is under `looseMaxCMND` (last resort).
    private func detectPitch(window: Int? = nil, looseMaxCMND: Float? = nil) -> Double? {
        let yinWindow = window ?? self.yinWindow
        let half = yinWindow / 2
        let tauMax = min(half - 1, Int(sampleRate / minFrequency))
        let tauMin = max(2, Int(sampleRate / maxFrequency))
        let start = fftSize - yinWindow

        return fifo.withUnsafeBufferPointer { p -> Double? in
            let x = p.baseAddress! + start
            // r(t) = Σ_{j<half} x[j]·x[j+t]  (vDSP_conv with a +1 filter stride correlates)
            correlation.withUnsafeMutableBufferPointer { r in
                vDSP_conv(x, 1, x, 1, r.baseAddress!, 1, vDSP_Length(tauMax + 1), vDSP_Length(half))
            }
            var energy0: Float = 0
            vDSP_svesq(x, 1, &energy0, vDSP_Length(half))

            // Cumulative mean normalized difference.
            var energyT = energy0
            var runningSum: Float = 0
            cmnd[0] = 1
            for t in 1...tauMax {
                let leaving = x[t - 1]
                let entering = x[t + half - 1]
                energyT += entering * entering - leaving * leaving
                let difference = max(0, energy0 + energyT - 2 * correlation[t])
                runningSum += difference
                cmnd[t] = runningSum > 0 ? difference * Float(t) / runningSum : 1
            }

            if let looseMaxCMND {
                var best = tauMin
                for t in tauMin..<tauMax where cmnd[t] < cmnd[best] { best = t }
                return cmnd[best] < looseMaxCMND ? sampleRate / Double(best) : nil
            }

            var t = tauMin
            while t < tauMax {
                if cmnd[t] < yinThreshold {
                    while t + 1 < tauMax && cmnd[t + 1] < cmnd[t] { t += 1 }
                    let a = cmnd[t - 1], b = cmnd[t], c = cmnd[t + 1]
                    let denominator = a - 2 * b + c
                    let shift = denominator != 0 ? 0.5 * (a - c) / denominator : 0
                    return sampleRate / (Double(t) + Double(shift))
                }
                t += 1
            }
            return nil
        }
    }

    // MARK: - Setup helpers

    private static func pitchClassBins(lowHz: Double, highHz: Double, binWidth: Double) -> [(bin: Int, pitchClass: Int)] {
        var bins: [(bin: Int, pitchClass: Int)] = []
        let first = max(1, Int((lowHz / binWidth).rounded(.up)))
        let last = min(4095, Int((highHz / binWidth).rounded(.down)))
        guard first <= last else { return bins }
        for bin in first...last {
            let frequency = Double(bin) * binWidth
            let midi = Int((69 + 12 * log2(frequency / 440)).rounded())
            bins.append((bin, ((midi % 12) + 12) % 12))
        }
        return bins
    }

    /// 24 templates (12 major + 12 minor). Each chord tone adds its first 6
    /// overtones (decay 0.7), the root gets a bonus, then mean-centred and normalized.
    private static func makeTemplates() -> (names: [String], templates: [[Float]], roots: [Int]) {
        var names: [String] = []
        var templates: [[Float]] = []
        var roots: [Int] = []
        let shapes: [(suffix: String, intervals: [Int])] = [("", [0, 4, 7]), ("m", [0, 3, 7])]
        for root in 0..<12 {
            for shape in shapes {
                var v = [Float](repeating: 0, count: 12)
                for interval in shape.intervals {
                    for harmonic in 1...6 {
                        let offset = Int((12 * log2(Double(harmonic))).rounded())
                        v[(root + interval + offset) % 12] += Float(pow(0.7, Double(harmonic - 1)))
                    }
                }
                v[root] += 0.5
                let mean = v.reduce(0, +) / 12
                v = v.map { $0 - mean }
                let norm = v.reduce(0) { $0 + $1 * $1 }.squareRoot()
                templates.append(v.map { $0 / norm })
                names.append(noteNames[root] + shape.suffix)
                roots.append(root)
            }
        }
        return (names, templates, roots)
    }
}

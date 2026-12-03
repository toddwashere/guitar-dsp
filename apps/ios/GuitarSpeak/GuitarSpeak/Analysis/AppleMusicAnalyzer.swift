import AVFoundation
import Foundation
import MusicUnderstanding

/// `MusicAnalyzer` backed by Apple's Music Understanding framework (iOS 27+).
///
/// File-based for M0: we hand the framework a complete `AVURLAsset` and ask for
/// all six analyses (key, rhythm, structure, pace, instrument activity, loudness).
struct AppleMusicAnalyzer: MusicAnalyzer {
    let engineName = "Apple Music Understanding"

    /// Our platform-neutral feature names → Music Understanding analysis types.
    /// Requested explicitly (rather than `analyze()`), so nothing depends on a default set.
    private static func analysisTypes(for features: Set<MusicFeature>) -> Set<AnalysisType> {
        var types: Set<AnalysisType> = []
        for feature in features {
            switch feature {
            case .key: types.insert(.key)
            case .rhythm: types.insert(.rhythm)
            case .pace: types.insert(.pace)
            case .instruments: types.insert(.instrumentActivity)
            case .loudness: types.insert(.loudness)
            case .structure: types.insert(.structure)
            }
        }
        return types
    }

    func analyze(fileURL: URL, sourceName: String, features: Set<MusicFeature>) async throws -> MusicReport {
        // Apple recommends precise timing for the most accurate results.
        let asset = AVURLAsset(
            url: fileURL,
            options: [AVURLAssetPreferPreciseDurationAndTimingKey: true]
        )
        let audioSeconds = try await asset.load(.duration).seconds

        // Time only the framework's work (session setup + analysis).
        let clock = ContinuousClock()
        let started = clock.now
        let session = try await MusicUnderstandingSession(asset: asset)
        let result = try await session.analyze(for: Self.analysisTypes(for: features))
        let elapsed = started.duration(to: clock.now)

        var report = MusicReport(
            sourceName: sourceName,
            audioSeconds: audioSeconds.isFinite ? audioSeconds : 0,
            analysisSeconds: Self.seconds(elapsed)
        )

        // Key: contiguous ranges, each with a tonic + mode.
        if !features.contains(.key) {
            report.keyStatus = .notRequested
        } else if let key = result.key {
            report.keys = key.ranges.map { ranged in
                MusicReport.KeySpan(span: Self.span(ranged.range), name: Self.keyName(ranged.value))
            }
            report.keyStatus = report.keys.isEmpty ? .noneFound : .found
        } else {
            report.keyStatus = .notReturned
        }

        // Rhythm: every beat and bar start, plus a global BPM.
        if let rhythm = result.rhythm {
            report.beatsPerMinute = rhythm.beatsPerMinute.map { Double($0) }
            report.beatTimes = rhythm.beats.map(\.seconds)
            report.barTimes = rhythm.bars.map(\.seconds)
        }

        // Pace: perceptual events-per-minute over time ranges.
        if let pace = result.pace {
            report.pace = pace.ranges.map { ranged in
                MusicReport.PaceSpan(span: Self.span(ranged.range), eventsPerMinute: ranged.value)
            }
        }

        // Instrument activity: vocal, drum, bass, other.
        if let activity = result.instrumentActivity {
            var summaries: [MusicReport.InstrumentSummary] = []
            for (instrument, series) in activity.activity {
                let values = series.map { Double($0.value) }
                let mean = values.isEmpty ? 0 : values.reduce(0, +) / Double(values.count)
                let peak = values.max() ?? 0
                let activeSeconds = (activity.ranges[instrument] ?? [])
                    .reduce(0) { $0 + $1.duration.seconds }
                summaries.append(MusicReport.InstrumentSummary(
                    name: instrument.rawValue,
                    meanActivity: mean,
                    peakActivity: peak,
                    activeSeconds: activeSeconds
                ))
            }
            // Instruments that only appear in `ranges` (no activity series).
            for (instrument, ranges) in activity.ranges
            where !summaries.contains(where: { $0.name == instrument.rawValue }) {
                summaries.append(MusicReport.InstrumentSummary(
                    name: instrument.rawValue,
                    meanActivity: 0,
                    peakActivity: 0,
                    activeSeconds: ranges.reduce(0) { $0 + $1.duration.seconds }
                ))
            }
            report.instruments = summaries.sorted { Self.instrumentOrder($0.name) < Self.instrumentOrder($1.name) }
        }

        // Loudness (LUFS per ITU-R BS.1770, peak in dB).
        if let loudness = result.loudness {
            report.integratedLUFS = Double(loudness.integrated.value)
            report.peakDB = Double(loudness.peak.value)
            report.loudestMomentaryLUFS = loudness.momentary
                .map { Double($0.value) }
                .filter(\.isFinite)
                .max()
        }

        // Structure: sections ⊃ segments ⊃ phrases.
        if let structure = result.structure {
            report.sections = structure.sections.map(Self.span)
            report.segments = structure.segments.map(Self.span)
            report.phrases = structure.phrases.map(Self.span)
        }

        // Keep the raw output so we can compare runs and share it.
        let encoder = JSONEncoder()
        encoder.outputFormatting = [.prettyPrinted, .sortedKeys]
        if let data = try? encoder.encode(result) {
            report.rawJSON = String(data: data, encoding: .utf8)
        }

        return report
    }

    // MARK: - Helpers

    private static func span(_ range: CMTimeRange) -> TimeSpan {
        TimeSpan(start: range.start.seconds, end: range.end.seconds)
    }

    private static func seconds(_ duration: Duration) -> Double {
        let parts = duration.components
        return Double(parts.seconds) + Double(parts.attoseconds) / 1e18
    }

    /// "aFlat" + minor → "A♭ minor". Uses the enum case name, so it works whatever
    /// the raw string values turn out to be.
    private static func keyName(_ signature: KeyResult.KeySignature) -> String {
        let caseName = String(describing: signature.tonic)   // e.g. "a", "cSharp", "bFlat"
        let letter = caseName.prefix(1).uppercased()
        let accidental: String
        if caseName.hasSuffix("Sharp") {
            accidental = "♯"
        } else if caseName.hasSuffix("Flat") {
            accidental = "♭"
        } else {
            accidental = ""
        }
        let mode = signature.mode == .minor ? "minor" : "major"
        return "\(letter)\(accidental) \(mode)"
    }

    private static func instrumentOrder(_ name: String) -> Int {
        switch name.lowercased() {
        case let n where n.contains("vocal"): return 0
        case let n where n.contains("other"): return 1
        case let n where n.contains("bass"): return 2
        case let n where n.contains("drum"): return 3
        default: return 4
        }
    }
}

import Foundation

// MARK: - Platform-neutral analysis model
//
// Nothing in this file imports an Apple ML framework. `MusicReport` is the shape
// every analyzer fills in: Apple's Music Understanding today, and later an
// Android implementation or our own C++ key/beat tracker (design doc §7, §14).

/// A span of time in seconds.
struct TimeSpan: Sendable, Hashable {
    let start: Double
    let end: Double
    var duration: Double { max(0, end - start) }
}

/// Everything one analysis pass found in a piece of audio.
struct MusicReport: Sendable {
    struct KeySpan: Sendable, Identifiable {
        let id = UUID()
        let span: TimeSpan
        /// Display name, e.g. "E minor", "B♭ major".
        let name: String
    }

    struct PaceSpan: Sendable, Identifiable {
        let id = UUID()
        let span: TimeSpan
        /// Perceptual events per minute (higher = more energetic).
        let eventsPerMinute: Double
    }

    struct InstrumentSummary: Sendable, Identifiable {
        var id: String { name }
        let name: String
        let meanActivity: Double      // 0…1
        let peakActivity: Double      // 0…1
        let activeSeconds: Double     // total time inside detected ranges
    }

    /// What happened with key detection. "Not returned" and "none found" point to
    /// different causes, so we keep them apart.
    enum KeyStatus: Sendable {
        case found          // at least one key range
        case noneFound      // key result present but with no ranges
        case notReturned    // key was requested but the analyzer returned nothing
        case notRequested   // this pass didn't ask for the key (e.g. the live tempo lane)
    }

    /// File name or "Recording 15 s" — just for display.
    var sourceName: String
    /// True when only key detection was requested (diagnostic re-run).
    var keyOnly = false
    var keyStatus: KeyStatus = .notReturned
    /// Level boost applied before analysis (dB), and the take's original peak.
    var appliedGainDB: Double?
    var originalPeakDB: Double?
    /// Length of the analyzed audio, seconds.
    var audioSeconds: Double
    /// Wall-clock time the analyzer took, seconds. The key number for M0.
    var analysisSeconds: Double

    var keys: [KeySpan] = []
    var beatsPerMinute: Double?
    var beatTimes: [Double] = []
    var barTimes: [Double] = []
    var pace: [PaceSpan] = []
    var instruments: [InstrumentSummary] = []
    var integratedLUFS: Double?
    var loudestMomentaryLUFS: Double?
    var peakDB: Double?
    var sections: [TimeSpan] = []
    var segments: [TimeSpan] = []
    var phrases: [TimeSpan] = []

    /// The analyzer's full raw output as pretty-printed JSON, when available.
    var rawJSON: String?

    // MARK: Derived values

    /// The key that covers the most total time.
    var dominantKey: String? {
        var totals: [String: Double] = [:]
        for key in keys { totals[key.name, default: 0] += key.span.duration }
        return totals.max { $0.value < $1.value }?.key
    }

    /// How many seconds of audio were analyzed per second of processing.
    var speedFactor: Double? {
        guard analysisSeconds > 0 else { return nil }
        return audioSeconds / analysisSeconds
    }

    /// Tempo implied by the median gap between detected beats. A cross-check on
    /// `beatsPerMinute`.
    var bpmFromBeatGaps: Double? {
        guard beatTimes.count >= 3 else { return nil }
        let gaps = zip(beatTimes.dropFirst(), beatTimes).map { $0 - $1 }.sorted()
        let median = gaps[gaps.count / 2]
        return median > 0 ? 60 / median : nil
    }

    var averagePace: Double? {
        let total = pace.reduce(0) { $0 + $1.span.duration }
        guard total > 0 else { return nil }
        return pace.reduce(0) { $0 + $1.eventsPerMinute * $1.span.duration } / total
    }
}

/// What an analysis pass can be asked for. Platform-neutral names; each analyzer
/// maps them to its own engine.
enum MusicFeature: Sendable, Hashable, CaseIterable {
    case key, rhythm, pace, instruments, loudness, structure
}

/// Analyzes a complete audio file (a recording, or a short live window).
protocol MusicAnalyzer: Sendable {
    /// Human-readable engine name for the UI, e.g. "Apple Music Understanding".
    var engineName: String { get }
    /// Runs only the requested features; fewer features = faster.
    func analyze(fileURL: URL, sourceName: String, features: Set<MusicFeature>) async throws -> MusicReport
}

extension MusicAnalyzer {
    /// Everything, or key detection alone (Lab diagnostics).
    func analyze(fileURL: URL, sourceName: String, keyOnly: Bool) async throws -> MusicReport {
        let features: Set<MusicFeature> = keyOnly ? [.key] : Set(MusicFeature.allCases)
        var report = try await analyze(fileURL: fileURL, sourceName: sourceName, features: features)
        report.keyOnly = keyOnly
        return report
    }
}

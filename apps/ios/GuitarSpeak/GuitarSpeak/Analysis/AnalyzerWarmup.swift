import AVFoundation
import Foundation

/// Loads the analyzer's models before the player needs them.
///
/// M0 finding: the first analysis after each app launch takes ~8–10 s (model
/// loading); later ones are fast (30 s of audio in ~0.5 s). So at launch we analyze
/// a few seconds of synthetic music in the background, and the user's first real
/// take is fast. The live dashboard (M1+) will do the same before Listen starts.
enum AnalyzerWarmup {
    /// Writes ~4 s of synthetic music to a temp file: an A-minor chord with a click
    /// every half second (120 BPM), so every analysis type has something to chew on.
    static func makeWarmupFile(seconds: Double = 4) throws -> URL {
        let sampleRate = 48_000.0
        guard let format = AVAudioFormat(standardFormatWithSampleRate: sampleRate, channels: 1) else {
            throw CocoaError(.featureUnsupported)
        }
        let frameCount = AVAudioFrameCount(seconds * sampleRate)
        guard let buffer = AVAudioPCMBuffer(pcmFormat: format, frameCapacity: frameCount),
              let samples = buffer.floatChannelData?[0] else {
            throw CocoaError(.featureUnsupported)
        }
        buffer.frameLength = frameCount

        let chord: [Double] = [220.0, 261.63, 329.63]          // A3, C4, E4
        let beatInterval = Int(0.5 * sampleRate)              // 120 BPM
        let clickLength = Int(0.02 * sampleRate)
        var noise = SystemRandomNumberGenerator()

        for i in 0..<Int(frameCount) {
            let t = Double(i) / sampleRate
            var value = chord.reduce(0.0) { $0 + 0.2 * sin(2 * .pi * $1 * t) }
            let sinceBeat = i % beatInterval
            if sinceBeat < clickLength {
                let decay = 1 - Double(sinceBeat) / Double(clickLength)
                value += 0.5 * decay * Double.random(in: -1...1, using: &noise)
            }
            samples[i] = Float(value * 0.8)
        }

        let url = FileManager.default.temporaryDirectory.appending(path: "warmup.caf")
        try? FileManager.default.removeItem(at: url)
        do {
            let file = try AVAudioFile(
                forWriting: url,
                settings: format.settings,
                commonFormat: format.commonFormat,
                interleaved: format.isInterleaved
            )
            try file.write(from: buffer)
        }
        return url
    }

    /// Runs one throwaway analysis and returns how long it took, in seconds.
    static func run(with analyzer: any MusicAnalyzer) async throws -> Double {
        let url = try await Task.detached(priority: .userInitiated) {
            try AnalyzerWarmup.makeWarmupFile()
        }.value
        let report = try await analyzer.analyze(fileURL: url, sourceName: "warm-up", keyOnly: false)
        return report.analysisSeconds
    }
}

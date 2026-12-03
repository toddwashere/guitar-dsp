import Accelerate
import AVFoundation
import Foundation

/// Boosts a quiet take so its loudest sample sits near full scale before analysis.
///
/// Why: the app records in `.measurement` mode (no automatic gain, which is right
/// for the iRig), so the built-in mic a few feet from an unplugged guitar gives
/// very quiet takes (first M0 run: -52 LUFS, peak -33 dB). Tempo still came through
/// but key detection gave up. Normalizing tells us whether level was the reason.
enum LevelNormalizer {
    struct Output: Sendable {
        let url: URL
        /// Gain applied, dB (0 if the take was already loud enough).
        let gainDB: Double
        /// The take's original peak, dBFS.
        let originalPeakDB: Double
    }

    enum NormalizerError: LocalizedError {
        case emptyFile
        case unsupportedFormat

        var errorDescription: String? {
            switch self {
            case .emptyFile: return "The recording is empty."
            case .unsupportedFormat: return "Couldn't read the audio samples for level normalization."
            }
        }
    }

    /// Live path: boosts in-memory mono samples and writes them to a temp .caf.
    static func writeNormalized(
        samples: [Float],
        sampleRate: Double,
        targetPeakDB: Double = -1,
        maxGainDB: Double = 45
    ) throws -> Output {
        guard !samples.isEmpty,
              let format = AVAudioFormat(standardFormatWithSampleRate: sampleRate, channels: 1),
              let buffer = AVAudioPCMBuffer(pcmFormat: format, frameCapacity: AVAudioFrameCount(samples.count)),
              let destination = buffer.floatChannelData?[0] else {
            throw NormalizerError.emptyFile
        }
        buffer.frameLength = AVAudioFrameCount(samples.count)
        let length = vDSP_Length(samples.count)

        var peak: Float = 0
        samples.withUnsafeBufferPointer { source in
            if let base = source.baseAddress { vDSP_maxmgv(base, 1, &peak, length) }
        }
        let peakDB = peak > 0 ? 20 * log10(Double(peak)) : -160
        let gainDB = min(maxGainDB, max(0, targetPeakDB - peakDB))
        var gain = Float(pow(10, gainDB / 20))
        samples.withUnsafeBufferPointer { source in
            if let base = source.baseAddress { vDSP_vsmul(base, 1, &gain, destination, 1, length) }
        }

        let outputURL = FileManager.default.temporaryDirectory
            .appending(path: "live-\(UUID().uuidString).caf")
        do {
            let output = try AVAudioFile(
                forWriting: outputURL,
                settings: format.settings,
                commonFormat: format.commonFormat,
                interleaved: format.isInterleaved
            )
            try output.write(from: buffer)
        }
        return Output(url: outputURL, gainDB: gainDB, originalPeakDB: peakDB)
    }

    /// Reads `url`, scales it so the peak reaches `targetPeakDB` (never cutting,
    /// boosting at most `maxGainDB`), and writes a new .caf file to the temp folder.
    static func normalize(_ url: URL, targetPeakDB: Double = -1, maxGainDB: Double = 45) throws -> Output {
        let input = try AVAudioFile(forReading: url)
        let format = input.processingFormat   // deinterleaved Float32
        let frameCount = AVAudioFrameCount(input.length)
        guard frameCount > 0 else { throw NormalizerError.emptyFile }
        guard let buffer = AVAudioPCMBuffer(pcmFormat: format, frameCapacity: frameCount) else {
            throw NormalizerError.unsupportedFormat
        }
        try input.read(into: buffer)
        guard let channels = buffer.floatChannelData else { throw NormalizerError.unsupportedFormat }

        let length = vDSP_Length(buffer.frameLength)
        let channelCount = Int(format.channelCount)

        // Peak across all channels.
        var peak: Float = 0
        for channel in 0..<channelCount {
            var channelPeak: Float = 0
            vDSP_maxmgv(channels[channel], 1, &channelPeak, length)
            peak = max(peak, channelPeak)
        }
        let peakDB = peak > 0 ? 20 * log10(Double(peak)) : -160
        let gainDB = min(maxGainDB, max(0, targetPeakDB - peakDB))

        if gainDB > 0 {
            var gain = Float(pow(10, gainDB / 20))
            for channel in 0..<channelCount {
                vDSP_vsmul(channels[channel], 1, &gain, channels[channel], 1, length)
            }
        }

        let outputURL = FileManager.default.temporaryDirectory
            .appending(path: "normalized-\(UUID().uuidString).caf")
        do {
            // Scoped so the file is closed (and fully written) before we return.
            let output = try AVAudioFile(
                forWriting: outputURL,
                settings: format.settings,
                commonFormat: format.commonFormat,
                interleaved: format.isInterleaved
            )
            try output.write(from: buffer)
        }
        return Output(url: outputURL, gainDB: gainDB, originalPeakDB: peakDB)
    }
}

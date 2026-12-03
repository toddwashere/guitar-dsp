import AVFoundation
import Foundation

/// A thread-safe rolling buffer of the most recent mono audio.
///
/// The input tap (on an audio thread) appends; the live loop (main actor) takes
/// snapshots of the last N seconds to analyze. A lock is fine here: the tap runs on
/// AVAudioEngine's tap thread, not the hard real-time render thread.
final class SampleRing: @unchecked Sendable {
    let sampleRate: Double
    private let capacity: Int
    private var storage: [Float]
    private var writeIndex = 0
    private var filled = 0
    private var levelDB: Double = -120
    private let lock = NSLock()

    init(sampleRate: Double, seconds: Double) {
        self.sampleRate = sampleRate
        capacity = max(1, Int(sampleRate * seconds))
        storage = [Float](repeating: 0, count: capacity)
    }

    func append(_ samples: UnsafePointer<Float>, count: Int, levelDB: Double) {
        lock.lock()
        defer { lock.unlock() }
        for i in 0..<count {
            storage[writeIndex] = samples[i]
            writeIndex += 1
            if writeIndex == capacity { writeIndex = 0 }
        }
        filled = min(capacity, filled + count)
        self.levelDB = levelDB
    }

    /// Seconds of audio currently held.
    var availableSeconds: Double {
        lock.withLock { Double(filled) / sampleRate }
    }

    /// RMS level of the most recent tap buffer, dBFS.
    var latestLevelDB: Double {
        lock.withLock { levelDB }
    }

    /// The most recent `lastSeconds` of audio, oldest sample first.
    func snapshot(lastSeconds: Double) -> [Float] {
        lock.lock()
        defer { lock.unlock() }
        let count = min(filled, Int(lastSeconds * sampleRate))
        var out = [Float](repeating: 0, count: count)
        var index = (writeIndex - count + capacity) % capacity
        for i in 0..<count {
            out[i] = storage[index]
            index += 1
            if index == capacity { index = 0 }
        }
        return out
    }

    /// The block to install as the input-node tap. Built here, outside any actor,
    /// so it runs safely on the audio thread. Mixes all input channels to mono
    /// (e.g. iRig guitar ch 1 + vocal ch 2), measures the buffer's RMS level, and
    /// feeds the fast lane (chord + note) when one is given.
    func makeTapBlock(fastLane: FastLane? = nil, sink: AudioFileSink? = nil) -> AVAudioNodeTapBlock {
        return { [self] buffer, _ in
            guard let data = buffer.floatChannelData else { return }
            let frames = Int(buffer.frameLength)
            let channels = Int(buffer.format.channelCount)
            guard frames > 0, channels > 0 else { return }

            var mono = [Float](repeating: 0, count: frames)
            for channel in 0..<channels {
                let source = data[channel]
                for i in 0..<frames { mono[i] += source[i] }
            }
            if channels > 1 {
                let scale = 1 / Float(channels)
                for i in 0..<frames { mono[i] *= scale }
            }

            var sumOfSquares: Float = 0
            for value in mono { sumOfSquares += value * value }
            let rms = (sumOfSquares / Float(frames)).squareRoot()
            let dB = rms > 0 ? 20 * log10(Double(rms)) : -120

            mono.withUnsafeBufferPointer { pointer in
                if let base = pointer.baseAddress {
                    append(base, count: frames, levelDB: dB)
                    fastLane?.process(base, count: frames)
                    sink?.write(base, count: frames)
                }
            }
        }
    }
}

/// Writes the mono input to a file while a take is being recorded. Installed with
/// the tap for the whole listening session; `start`/`stop` switch writing on and off.
final class AudioFileSink: @unchecked Sendable {
    private let lock = NSLock()
    private let format: AVAudioFormat
    private let buffer: AVAudioPCMBuffer
    private var file: AVAudioFile?

    init?(sampleRate: Double) {
        guard let format = AVAudioFormat(standardFormatWithSampleRate: sampleRate, channels: 1),
              let buffer = AVAudioPCMBuffer(pcmFormat: format, frameCapacity: 8192) else { return nil }
        self.format = format
        self.buffer = buffer
    }

    /// Start writing to a new .caf file at `url`.
    func start(url: URL) throws {
        let newFile = try AVAudioFile(
            forWriting: url,
            settings: format.settings,
            commonFormat: format.commonFormat,
            interleaved: format.isInterleaved
        )
        lock.withLock { file = newFile }
    }

    /// Stop writing; the file is closed when released.
    func stop() {
        lock.withLock { file = nil }
    }

    /// Called from the tap thread.
    func write(_ samples: UnsafePointer<Float>, count: Int) {
        lock.lock()
        defer { lock.unlock() }
        guard let file, let destination = buffer.floatChannelData?[0] else { return }
        var offset = 0
        while offset < count {
            let chunk = min(count - offset, Int(buffer.frameCapacity))
            destination.update(from: samples + offset, count: chunk)
            buffer.frameLength = AVAudioFrameCount(chunk)
            try? file.write(from: buffer)
            offset += chunk
        }
    }
}

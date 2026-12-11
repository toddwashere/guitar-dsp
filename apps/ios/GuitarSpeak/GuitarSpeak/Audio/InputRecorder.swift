import AVFoundation
import Foundation
import Observation

/// Records a short take from the current input (built-in mic or a USB-C interface
/// such as the iRig Pro Duo I/O) to a WAV file in the app's Documents folder.
///
/// M0 deliberately records to a file and analyzes the file afterwards. Live
/// streaming analysis (loudness every 100 ms + rolling chunks) comes in M1–M2.
@MainActor
@Observable
final class InputRecorder {
    enum RecorderError: LocalizedError {
        case permissionDenied
        case couldNotStart

        var errorDescription: String? {
            switch self {
            case .permissionDenied:
                return "Microphone access is off. Turn it on in Settings → Privacy & Security → Microphone → Guitar Speech."
            case .couldNotStart:
                return "The recorder couldn't start. Check that no other app is using the input."
            }
        }
    }

    private(set) var isRecording = false
    private(set) var secondsLeft = 0
    /// Current input route, e.g. "iPhone Microphone (1 ch)" or "iRig Pro Duo I/O (2 ch)".
    private(set) var routeDescription = "—"
    /// Live input level while recording, 0…1, for a simple meter.
    private(set) var level: Double = 0

    @ObservationIgnored private var recorder: AVAudioRecorder?
    @ObservationIgnored private var routeObserver: NSObjectProtocol?

    init() {
        routeObserver = NotificationCenter.default.addObserver(
            forName: AVAudioSession.routeChangeNotification,
            object: nil,
            queue: .main
        ) { [weak self] _ in
            Task { @MainActor in self?.refreshRoute() }
        }
        refreshRoute()
    }

    /// Configure the shared audio session for music capture (no voice processing,
    /// no automatic gain) and update the route description.
    func prepareSession() throws {
        let session = AVAudioSession.sharedInstance()
        try session.setCategory(.playAndRecord, mode: .measurement, options: [.defaultToSpeaker])
        try session.setPreferredSampleRate(48_000)
        try session.setActive(true)
        refreshRoute()
    }

    func refreshRoute() {
        let inputs = AVAudioSession.sharedInstance().currentRoute.inputs
        if inputs.isEmpty {
            routeDescription = "No input yet (tap Record to activate)"
        } else {
            routeDescription = inputs
                .map { "\($0.portName) (\($0.channels?.count ?? 0) ch)" }
                .joined(separator: ", ")
        }
    }

    /// Records `seconds` of audio and returns the file URL.
    func record(seconds: Int) async throws -> URL {
        guard await AVAudioApplication.requestRecordPermission() else {
            throw RecorderError.permissionDenied
        }
        try prepareSession()

        let session = AVAudioSession.sharedInstance()
        // Keep both channels of a 2-input interface (guitar + vocal); mono otherwise.
        let channels = max(1, min(2, session.inputNumberOfChannels))

        let url = try Self.newRecordingURL()
        let settings: [String: Any] = [
            AVFormatIDKey: kAudioFormatLinearPCM,
            AVSampleRateKey: 48_000,
            AVNumberOfChannelsKey: channels,
            AVLinearPCMBitDepthKey: 16,
            AVLinearPCMIsFloatKey: false,
            AVLinearPCMIsBigEndianKey: false,
        ]

        let recorder = try AVAudioRecorder(url: url, settings: settings)
        recorder.isMeteringEnabled = true
        guard recorder.record(forDuration: TimeInterval(seconds)) else {
            throw RecorderError.couldNotStart
        }
        self.recorder = recorder
        isRecording = true
        defer {
            recorder.stop()   // safe to call twice; also stops early if the task is cancelled
            isRecording = false
            secondsLeft = 0
            level = 0
            self.recorder = nil
        }

        // Count down and update the level meter ~10× per second.
        let ticks = seconds * 10
        for tick in 0..<ticks {
            secondsLeft = seconds - tick / 10
            recorder.updateMeters()
            let dB = Double(recorder.averagePower(forChannel: 0))   // -160…0
            level = max(0, min(1, (dB + 60) / 60))
            try await Task.sleep(for: .milliseconds(100))
        }
        recorder.stop()
        return url
    }

    /// Documents/Recordings/Take 2026-12-02 08.15.03.wav — visible in the Files app.
    private static func newRecordingURL() throws -> URL {
        let folder = URL.documentsDirectory.appending(path: "Recordings", directoryHint: .isDirectory)
        try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
        let formatter = DateFormatter()
        formatter.dateFormat = "yyyy-MM-dd HH.mm.ss"
        return folder.appending(path: "Take \(formatter.string(from: .now)).wav")
    }
}

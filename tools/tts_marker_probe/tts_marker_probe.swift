// tts_marker_probe: what timing does Apple's speech engine report?
//
// Synthesises text with AVSpeechSynthesizer.write(_:toBufferCallback:toMarkerCallback:)
// and saves the audio plus every marker it reports (word / phoneme / sentence ...),
// so we can check whether engine timing gives exact slice cuts (design doc §24, step 1).
//
//   swift tools/tts_marker_probe/tts_marker_probe.swift --list
//   swift tools/tts_marker_probe/tts_marker_probe.swift "With every note I play, a word comes out." [voice-id] [out-prefix]
//
// Writes <out-prefix>.wav and <out-prefix>.json (default prefix: probe_out/probe).
// Needs macOS 14+ (marker callback). Run the same text with a few voices.
import AVFoundation
import Foundation

let args = Array(CommandLine.arguments.dropFirst())

if args.first == "--list" {
    for v in AVSpeechSynthesisVoice.speechVoices().sorted(by: { $0.language < $1.language }) where v.language.hasPrefix("en") {
        let q: String
        switch v.quality {
        case .premium: q = "premium"
        case .enhanced: q = "enhanced"
        default: q = "default"
        }
        print("\(v.language)\t\(q)\t\(v.name)\t\(v.identifier)")
    }
    exit(0)
}

let text = args.first ?? "With every note I play, a word comes out, so yes, gently it speaks."
let voiceId = args.count > 1 ? args[1] : nil
let prefix = args.count > 2 ? args[2] : "probe_out/probe"
try? FileManager.default.createDirectory(atPath: (prefix as NSString).deletingLastPathComponent,
                                         withIntermediateDirectories: true)

let utterance = AVSpeechUtterance(string: text)
if let id = voiceId, let v = AVSpeechSynthesisVoice(identifier: id) { utterance.voice = v }
else { utterance.voice = AVSpeechSynthesisVoice(language: "en-US") }

func markName(_ m: AVSpeechSynthesisMarker.Mark) -> String {
    switch m {
    case .phoneme: return "phoneme"
    case .word: return "word"
    case .sentence: return "sentence"
    case .paragraph: return "paragraph"
    case .bookmark: return "bookmark"
    @unknown default: return "unknown(\(m.rawValue))"
    }
}

let synth = AVSpeechSynthesizer()
var file: AVAudioFile?
var format: AVAudioFormat?
var frames: Int64 = 0
var markers: [[String: Any]] = []
var done = false
let ns = text as NSString

synth.write(utterance, toBufferCallback: { buffer in
    guard let pcm = buffer as? AVAudioPCMBuffer else { return }
    if pcm.frameLength == 0 { done = true; return }          // end of speech
    if file == nil {
        format = pcm.format
        file = try? AVAudioFile(forWriting: URL(fileURLWithPath: prefix + ".wav"),
                                settings: pcm.format.settings,
                                commonFormat: pcm.format.commonFormat,
                                interleaved: pcm.format.isInterleaved)
    }
    try? file?.write(from: pcm)
    frames += Int64(pcm.frameLength)
}, toMarkerCallback: { ms in
    for m in ms {
        var e: [String: Any] = ["type": markName(m.mark),
                                "byteSampleOffset": m.byteSampleOffset,
                                "framesSoFar": frames]
        let r = m.textRange
        if r.location != NSNotFound, r.location + r.length <= ns.length {
            e["start"] = r.location; e["length"] = r.length
            e["text"] = ns.substring(with: r)
        }
        if !m.phoneme.isEmpty { e["phoneme"] = m.phoneme }
        markers.append(e)
    }
})

let deadline = Date().addingTimeInterval(30)
while !done && Date() < deadline { RunLoop.main.run(until: Date().addingTimeInterval(0.05)) }
file = nil   // close the WAV

let f = format
let out: [String: Any] = [
    "text": text,
    "voice": utterance.voice?.identifier ?? "",
    "voiceName": utterance.voice?.name ?? "",
    "sampleRate": f?.sampleRate ?? 0,
    "commonFormat": f.map { String(describing: $0.commonFormat.rawValue) } ?? "",
    "bytesPerFrame": f?.streamDescription.pointee.mBytesPerFrame ?? 0,
    "totalFrames": frames,
    "finished": done,
    "markers": markers]
let json = try JSONSerialization.data(withJSONObject: out, options: [.prettyPrinted, .sortedKeys])
try json.write(to: URL(fileURLWithPath: prefix + ".json"))
let counts = Dictionary(grouping: markers, by: { $0["type"] as! String }).mapValues(\.count)
print("wrote \(prefix).wav (\(frames) frames @ \(f?.sampleRate ?? 0) Hz) and \(prefix).json  markers: \(counts)")

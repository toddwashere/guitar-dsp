// Apple's on-device language model (Apple Intelligence, Foundation Models
// framework: macOS 26 / iOS 26 and later) for the C++ app, as three C
// functions (AppleLlmBridge.h). Built into a small static library by
// src/CMakeLists.txt; the framework is weak-linked, so the app still runs on
// older systems (availability then says "too old").
import Foundation
#if canImport(FoundationModels)
import FoundationModels
#endif

/// 0 available, 1 device not eligible, 2 Apple Intelligence turned off,
/// 3 model not ready yet (downloading), 4 system too old, 5 other.
@_cdecl("gs_apple_llm_availability")
public func gs_apple_llm_availability() -> Int32 {
#if canImport(FoundationModels)
    if #available(macOS 26.0, iOS 26.0, *) {
        switch SystemLanguageModel.default.availability {
        case .available: return 0
        case .unavailable(let reason):
            switch reason {
            case .deviceNotEligible: return 1
            case .appleIntelligenceNotEnabled: return 2
            case .modelNotReady: return 3
            @unknown default: return 5
            }
        }
    }
#endif
    return 4
}

private final class Box: @unchecked Sendable {
    var text = ""
    var isError = false
}

/// Blocking: one answer to `prompt` under `instructions`. Returns malloc'd
/// UTF-8 (free with gs_apple_llm_free); *isError = 1 when it is an error
/// message. `isCancelled(ctx)` is polled while waiting; nil = never.
@_cdecl("gs_apple_llm_respond")
public func gs_apple_llm_respond(_ instructions: UnsafePointer<CChar>, _ prompt: UnsafePointer<CChar>,
                                 _ timeoutSeconds: Double,
                                 _ isCancelled: (@convention(c) (UnsafeMutableRawPointer?) -> Int32)?,
                                 _ ctx: UnsafeMutableRawPointer?,
                                 _ isError: UnsafeMutablePointer<Int32>) -> UnsafeMutablePointer<CChar>? {
    let box = Box()
#if canImport(FoundationModels)
    if #available(macOS 26.0, iOS 26.0, *) {
        let ins = String(cString: instructions), p = String(cString: prompt)
        let done = DispatchSemaphore(value: 0)
        let task = Task.detached {
            do {
                let session = LanguageModelSession(instructions: ins)
                let reply = try await session.respond(to: p)
                box.text = reply.content
            } catch let e as LanguageModelSession.GenerationError {
                box.isError = true
                switch e {
                case .guardrailViolation: box.text = "Apple Intelligence declined to answer that one"
                case .exceededContextWindowSize: box.text = "Apple Intelligence: the conversation is too long (clear it and ask again)"
                case .unsupportedLanguageOrLocale: box.text = "Apple Intelligence doesn't support this language yet"
                default: box.text = "Apple Intelligence couldn't answer (\(e.localizedDescription))"
                }
            } catch {
                box.isError = true
                box.text = "Apple Intelligence couldn't answer (\(error.localizedDescription))"
            }
            done.signal()
        }
        let deadline = Date().addingTimeInterval(timeoutSeconds)
        while done.wait(timeout: .now() + 0.1) == .timedOut {
            if let isCancelled, isCancelled(ctx) != 0 { task.cancel(); box.isError = true; box.text = "cancelled"; break }
            if Date() > deadline { task.cancel(); box.isError = true; box.text = "Apple Intelligence took too long"; break }
        }
    } else {
        box.isError = true; box.text = "Apple Intelligence needs macOS 26 or iOS 26"
    }
#else
    box.isError = true; box.text = "Apple Intelligence isn't in this build"
#endif
    isError.pointee = box.isError ? 1 : 0
    return strdup(box.text)
}

@_cdecl("gs_apple_llm_free")
public func gs_apple_llm_free(_ p: UnsafeMutablePointer<CChar>?) { free(p) }

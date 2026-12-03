import SwiftUI

/// Guitar Speak for iOS.
///
/// Tabs: Live (jam companion), Songs (record takes → tab + chord chart), Speak
/// (Guitar Speak voices, next). See docs/superpowers/specs/2026-12-01-mobile-port-design.md.
@main
struct GuitarSpeakApp: App {
    var body: some Scene {
        WindowGroup {
            RootView()
        }
    }
}

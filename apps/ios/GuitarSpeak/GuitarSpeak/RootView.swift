import SwiftUI

/// Tab bar: Live (jam companion) · Songs (record takes, tab, chord charts) ·
/// Speak (Guitar Speech voices, coming next) · Settings (one place for all settings). One listener is shared by every tab,
/// so switching tabs mid-jam doesn't restart anything.
struct RootView: View {
    @State private var listener = LiveListener()
    @State private var store = TakeStore()

    var body: some View {
        TabView {
            Tab("Live", systemImage: "waveform") {
                LiveDashboardView()
            }
            Tab("Songs", systemImage: "music.note.list") {
                SongsView()
            }
            Tab("Speak", systemImage: "quote.bubble") {
                SpeakView()
            }
            Tab("Settings", systemImage: "gearshape") {
                SettingsView()
            }
        }
        .tint(TabColors.chordText)
        .environment(listener)
        .environment(store)
        .preferredColorScheme(.dark)
        .task { await listener.warmUp() }
        .onChange(of: listener.isListening, initial: true) { _, listening in
            UIApplication.shared.isIdleTimerDisabled = listening && AppSettings.isOn(AppSettings.keepScreenAwake)
        }
    }
}

/// Placeholder for the Guitar Speech features coming over from the plugin.
struct SpeakPlaceholderView: View {
    var body: some View {
        NavigationStack {
            List {
                Section {
                    Text("Your guitar, talking and singing. This is where the plugin's voices come to the phone.")
                        .foregroundStyle(TabColors.muted)
                }
                Section("Coming next") {
                    Label("Talk box: your voice shapes the guitar", systemImage: "mouth")
                    Label("Word per note: each pluck speaks the next word", systemImage: "text.word.spacing")
                    Label("Singing guitar: the guitar sings in your song's key", systemImage: "music.mic")
                    Label("Sing it back: your recorded lyrics, played by the guitar", systemImage: "arrow.uturn.backward")
                    Label("Conversation: ask the guitar, it answers on-device", systemImage: "bubble.left.and.bubble.right")
                }
            }
            .scrollContentBackground(.hidden)
            .background(Color(red: 0.055, green: 0.059, blue: 0.071).ignoresSafeArea())
            .navigationTitle("Speak")
        }
    }
}

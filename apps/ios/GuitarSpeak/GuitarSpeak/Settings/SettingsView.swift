import SwiftUI

/// Setting keys and defaults, shared by @AppStorage views and plain code.
enum AppSettings {
    static let keepScreenAwake = "keepScreenAwake"       // default on
    static let useFlats = "useFlats"                     // default off: C♯ not D♭
    static let showChordShapes = "showChordShapes"       // default on
    static let levelTakes = "levelTakes"                 // default on

    /// UserDefaults.bool is false when unset; these default to on.
    static func isOn(_ key: String, default value: Bool = true) -> Bool {
        UserDefaults.standard.object(forKey: key) as? Bool ?? value
    }
}

/// Settings: the fourth tab, the one place for every setting.
struct SettingsView: View {
    @Environment(LiveListener.self) private var listener
    @AppStorage(AppSettings.keepScreenAwake) private var keepScreenAwake = true
    @AppStorage(AppSettings.useFlats) private var useFlats = false
    @AppStorage(AppSettings.showChordShapes) private var showChordShapes = true
    @AppStorage(AppSettings.levelTakes) private var levelTakes = true

    var body: some View {
        NavigationStack {
            Form {
                Section {
                    Toggle("Keep screen on while listening", isOn: $keepScreenAwake)
                } footer: {
                    Text("Stops the phone from locking mid-song.")
                }

                Section("Display") {
                    Toggle("Use flats (D♭, E♭, A♭…)", isOn: $useFlats)
                    Toggle("Show chord shapes in tab", isOn: $showChordShapes)
                }

                Section {
                    Toggle("Even out take volume", isOn: $levelTakes)
                } header: {
                    Text("Takes")
                } footer: {
                    Text("Brings every new take to the same comfortable playback level, turning quiet ones up and loud ones down, with a gentle limiter. Turn off to keep the raw recording.")
                }

                Section("Input") {
                    LabeledContent("Microphone", value: listener.isListening ? listener.routeDescription : "Not listening")
                    LabeledContent("Analyzer", value: listener.analyzerStatus)
                }

                Section {
                    NavigationLink("Lab (analysis tests)") {
                        ContentView()
                    }
                } footer: {
                    Text("Record or import audio and run Apple's music analysis on it, for testing.")
                }

                Section {
                    LabeledContent("Version", value: Bundle.main.object(forInfoDictionaryKey: "CFBundleShortVersionString") as? String ?? "–")
                }
            }
            .scrollContentBackground(.hidden)
            .background(Color(red: 0.055, green: 0.059, blue: 0.071).ignoresSafeArea())
            .navigationTitle("Settings")
        }
        .preferredColorScheme(.dark)
    }
}

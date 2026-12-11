import AVFoundation
import CoreAudioKit
import UIKit
import SwiftUI

/// Speak tab: runs the real Guitar Speech plugin (the same code as the Mac AU, built
/// as an AUv3 for iPhone) on your guitar: mic or iRig → plugin → headphones / amp.
/// The controls here are native iPhone controls bound to the plugin's parameters
/// (scene, voice, vowels, sensitivity); the plugin's full Mac-style screen is one tap
/// away for everything else.
///
/// The plugin ships in the "Guitar Speech" plugin app built from the repo's CMake
/// project (apps/ios/README.md, "Plugin on iPhone"); once that app is installed, iOS
/// makes the plugin available to every app, including this one.
struct SpeakView: View {
    @Environment(LiveListener.self) private var listener
    @State private var host = PluginHost()
    @State private var showingPluginUI = false
    @State private var showingMoreScenes = false

    var body: some View {
        NavigationStack {
            List {
                Section {
                    statusRow
                    Button {
                        Task { await toggle() }
                    } label: {
                        Label(host.state == .running ? "Stop" : "Start Guitar Speech",
                              systemImage: host.state == .running ? "stop.fill" : "waveform")
                            .font(.headline)
                    }
                    .disabled(host.state == .loading)
                } footer: {
                    if host.state != .running {
                        Text("Use headphones or the iRig into an amp. Every note you play sings a vowel in the chosen voice.")
                    }
                }

                if host.state == .notInstalled {
                    Section("Plugin not installed") {
                        Text("Build and run the \"Guitar Speech\" plugin app from Xcode once (apps/ios/README.md → Plugin on iPhone). After that it shows up here.")
                            .foregroundStyle(TabColors.muted)
                    }
                }

                if host.state == .running {
                    if host.speakerWarning {
                        Section {
                            Label("You're on the iPhone speaker. Plug in headphones or the iRig, or the mic will feed back.",
                                  systemImage: "exclamationmark.triangle")
                                .foregroundStyle(TabColors.chordText)
                            Toggle("Play through the speaker anyway", isOn: $host.allowSpeaker)
                        }
                    }
                    controls
                }
            }
            .scrollContentBackground(.hidden)
            .background(Color(red: 0.055, green: 0.059, blue: 0.071).ignoresSafeArea())
            .navigationTitle("Speak")
            .sheet(isPresented: $showingPluginUI) {
                PluginControlsSheet(host: host)
            }
        }
        .preferredColorScheme(.dark)
        .onDisappear { host.stop() }
    }

    // MARK: - Controls bound to plugin parameters

    @ViewBuilder
    private var controls: some View {
        Section("Scene") {
            Picker("Scene", selection: sceneBinding) {
                ForEach(PluginHost.mainScenes, id: \.id) { scene in
                    Text(scene.name).tag(scene.id)
                }
                if !PluginHost.mainScenes.contains(where: { $0.id == host.scene }) {
                    Text(PluginHost.sceneName(host.scene)).tag(host.scene)
                }
            }
            .pickerStyle(.segmented)
            DisclosureGroup("More scenes", isExpanded: $showingMoreScenes) {
                ForEach(PluginHost.allScenes, id: \.id) { scene in
                    Button {
                        host.setScene(scene.id)
                    } label: {
                        HStack {
                            Text("\(scene.id)  \(scene.name)")
                            Spacer()
                            if host.scene == scene.id { Image(systemName: "checkmark") }
                        }
                    }
                }
            }
        }

        if PluginHost.sungScenes.contains(host.scene) {
            Section("Voice") {
                Picker("Voice", selection: voiceBinding) {
                    ForEach(Array(PluginHost.voiceNames.enumerated()), id: \.offset) { index, name in
                        Text(name).tag(index)
                    }
                }
                .pickerStyle(.segmented)
                HStack {
                    ForEach(0..<PluginHost.vowelNames.count, id: \.self) { index in
                        Toggle(PluginHost.vowelNames[index], isOn: vowelBinding(index))
                            .toggleStyle(.button)
                            .frame(maxWidth: .infinity)
                    }
                }
            }
        }

        Section {
            VStack(alignment: .leading, spacing: 4) {
                Text("Note sensitivity \(Int(host.sensitivity)) dB")
                Slider(value: sensitivityBinding, in: -60...0, step: 1)
            }
            VStack(alignment: .leading, spacing: 4) {
                Text("Volume \(Int(host.volume * 100))%")
                Slider(value: $host.volume, in: 0...1)
            }
        } footer: {
            Text("Lower sensitivity (towards -60 dB) catches softer notes; raise it if strums or noise trigger vowels.")
        }

        Section {
            Button {
                showingPluginUI = true
            } label: {
                Label("Plugin screen (all controls)", systemImage: "slider.horizontal.3")
            }
            LabeledContent("Audio", value: host.audioSummary)
        }
    }

    private var statusRow: some View {
        HStack {
            Circle()
                .fill(host.state == .running ? Color.green : (host.state == .failed ? TabColors.now : TabColors.muted))
                .frame(width: 10, height: 10)
            Text(host.statusText)
                .foregroundStyle(TabColors.muted)
        }
    }

    private var sceneBinding: Binding<Int> {
        Binding(get: { host.scene }, set: { host.setScene($0) })
    }

    private var voiceBinding: Binding<Int> {
        Binding(get: { host.voice }, set: { host.setVoice($0) })
    }

    private var sensitivityBinding: Binding<Double> {
        Binding(get: { host.sensitivity }, set: { host.setSensitivity($0) })
    }

    private func vowelBinding(_ index: Int) -> Binding<Bool> {
        Binding(get: { host.vowels[index] }, set: { host.setVowel(index, on: $0) })
    }

    private func toggle() async {
        if host.state == .running {
            host.stop()
        } else {
            // One audio engine on the mic at a time: pause Live/Songs listening.
            if listener.isListening { listener.stop() }
            await host.start()
        }
    }
}

/// Finds the Guitar Speech AUv3, wires mic → plugin → output, and exposes its
/// parameters (see PluginProcessor::createHostParameters_ in the plugin).
@MainActor
@Observable
final class PluginHost {
    enum State { case idle, loading, running, notInstalled, failed }

    struct SceneInfo { let id: Int; let name: String }

    /// The three that matter on the phone today; the rest live under "More scenes".
    static let mainScenes = [SceneInfo(id: 12, name: "Sung Direct"),
                             SceneInfo(id: 11, name: "Sung Vowels"),
                             SceneInfo(id: 13, name: "Bypass")]
    /// Names from assets/scenes/*.json (ids 0–14).
    static let allScenes = [
        SceneInfo(id: 0, name: "Intro"), SceneInfo(id: 1, name: "Developers"),
        SceneInfo(id: 2, name: "Say Text"), SceneInfo(id: 3, name: "Singing Mary"),
        SceneInfo(id: 4, name: "Conversation"), SceneInfo(id: 5, name: "RAVE Voice"),
        SceneInfo(id: 6, name: "Vocal Guitar"), SceneInfo(id: 7, name: "Mic Talkbox"),
        SceneInfo(id: 8, name: "Auto Vocal"), SceneInfo(id: 9, name: "While My Guitar"),
        SceneInfo(id: 10, name: "Speak v2 Lead"), SceneInfo(id: 11, name: "Sung Vowels"),
        SceneInfo(id: 12, name: "Sung Direct"), SceneInfo(id: 13, name: "Bypass"),
        SceneInfo(id: 14, name: "Ask JB"),
    ]
    static let sungScenes: Set<Int> = [11, 12]
    /// Scene 11/12 voicePacks, in order (assets/scenes/12_sung_direct.json).
    static let voiceNames = ["Male 1", "Mighty Man", "Female 2", "Female 8"]
    static let vowelNames = ["Ah", "Eh", "Ee", "Oh", "Oo"]
    private static let vowelIDs = ["vowelAh", "vowelEh", "vowelEe", "vowelOh", "vowelOo"]

    static func sceneName(_ id: Int) -> String {
        allScenes.first { $0.id == id }?.name ?? "Scene \(id)"
    }

    private(set) var state: State = .idle
    private(set) var statusText = "Not running"
    private(set) var audioSummary = "–"
    private(set) var scene = 12
    private(set) var voice = 0
    private(set) var vowels = [true, true, true, true, true]
    private(set) var sensitivity = -32.0
    private(set) var speakerWarning = false
    var allowSpeaker = false { didSet { applyOutputGate() } }
    var volume: Double = 0.8 { didSet { applyOutputGate() } }

    @ObservationIgnored private(set) var audioUnit: AVAudioUnit?
    @ObservationIgnored private var engine: AVAudioEngine?
    @ObservationIgnored private var observerToken: AUParameterObserverToken?
    @ObservationIgnored private var routeObserver: NSObjectProtocol?

    /// Matches juce_add_plugin in src/app/CMakeLists.txt: effect ('aufx'),
    /// PLUGIN_CODE GtSp, PLUGIN_MANUFACTURER_CODE TdBF.
    static let description = AudioComponentDescription(
        componentType: kAudioUnitType_Effect,
        componentSubType: fourCC("GtSp"),
        componentManufacturer: fourCC("TdBF"),
        componentFlags: 0,
        componentFlagsMask: 0
    )

    func start() async {
        state = .loading
        statusText = "Loading the plugin…"
        let found = AVAudioUnitComponentManager.shared().components(matching: Self.description)
        guard !found.isEmpty else {
            state = .notInstalled
            statusText = "Guitar Speech plugin not found"
            return
        }
        do {
            let session = AVAudioSession.sharedInstance()
            try session.setCategory(.playAndRecord, mode: .measurement,
                                    options: [.defaultToSpeaker, .allowBluetoothA2DP])
            try session.setPreferredSampleRate(48_000)            // the pre-baked voices are 48 kHz
            try session.setPreferredIOBufferDuration(0.005)
            try session.setActive(true)

            let unit = try await AVAudioUnit.instantiate(with: Self.description, options: [.loadOutOfProcess])
            let engine = AVAudioEngine()
            let input = engine.inputNode
            let inputFormat = input.outputFormat(forBus: 0)
            guard inputFormat.sampleRate > 0 else { throw HostError.noInput }

            // A mixer in front upmixes the mono mic to the plugin's stereo input.
            let upmix = AVAudioMixerNode()
            let stereo = AVAudioFormat(standardFormatWithSampleRate: inputFormat.sampleRate, channels: 2)
            engine.attach(upmix)
            engine.attach(unit)
            engine.connect(input, to: upmix, format: inputFormat)
            engine.connect(upmix, to: unit, format: stereo)
            engine.connect(unit, to: engine.mainMixerNode, format: stereo)
            engine.prepare()

            self.audioUnit = unit
            self.engine = engine
            observeParameters(of: unit)
            setScene(scene)                 // start on Sung Direct, not the plugin's Bypass default
            updateRoute()
            routeObserver = NotificationCenter.default.addObserver(
                forName: AVAudioSession.routeChangeNotification, object: nil, queue: .main
            ) { [weak self] _ in
                Task { @MainActor in self?.updateRoute() }
            }
            try engine.start()

            state = .running
            statusText = "Running"
            audioSummary = String(format: "%@ · %.0f kHz · %.1f ms",
                                  session.currentRoute.inputs.first?.portName ?? "input",
                                  session.sampleRate / 1000, session.ioBufferDuration * 1000)
        } catch {
            stop()
            state = .failed
            statusText = "Couldn't start: \(error.localizedDescription)"
        }
    }

    func stop() {
        if let observerToken, let tree = audioUnit?.auAudioUnit.parameterTree {
            tree.removeParameterObserver(observerToken)
        }
        observerToken = nil
        if let routeObserver { NotificationCenter.default.removeObserver(routeObserver) }
        routeObserver = nil
        engine?.stop()
        engine = nil
        audioUnit = nil
        if state == .running || state == .loading {
            state = .idle
            statusText = "Not running"
        }
    }

    // MARK: Parameters

    func setScene(_ id: Int) {
        scene = id
        setParameter("scene", to: Float(id))
    }

    func setVoice(_ index: Int) {
        voice = index
        setParameter("voice", to: Float(index))
    }

    func setVowel(_ index: Int, on: Bool) {
        vowels[index] = on
        setParameter(Self.vowelIDs[index], to: on ? 1 : 0)
    }

    func setSensitivity(_ dB: Double) {
        sensitivity = dB
        setParameter("sensitivity", to: Float(dB))
    }

    private func parameter(_ identifier: String) -> AUParameter? {
        audioUnit?.auAudioUnit.parameterTree?.allParameters.first { $0.identifier == identifier }
    }

    private func setParameter(_ identifier: String, to value: Float) {
        guard let parameter = parameter(identifier) else { return }
        parameter.setValue(value, originator: observerToken)
    }

    /// Mirror changes made inside the plugin (its own screen, a restored state).
    private func observeParameters(of unit: AVAudioUnit) {
        guard let tree = unit.auAudioUnit.parameterTree else { return }
        for parameter in tree.allParameters { apply(parameter.identifier, parameter.value) }
        observerToken = tree.token(byAddingParameterObserver: { [weak self] address, value in
            guard let identifier = tree.allParameters.first(where: { $0.address == address })?.identifier else { return }
            Task { @MainActor in self?.apply(identifier, value) }
        })
    }

    private func apply(_ identifier: String, _ value: AUValue) {
        switch identifier {
        case "scene": scene = Int(value.rounded())
        case "voice": voice = Int(value.rounded())
        case "sensitivity": sensitivity = Double(value)
        default:
            if let index = Self.vowelIDs.firstIndex(of: identifier) { vowels[index] = value >= 0.5 }
        }
    }

    // MARK: Feedback guard

    /// Built-in mic + built-in speaker howls. Mute the output there unless the
    /// player says otherwise; headphones, the iRig or Bluetooth are fine.
    private func updateRoute() {
        let outputs = AVAudioSession.sharedInstance().currentRoute.outputs
        speakerWarning = outputs.contains { $0.portType == .builtInSpeaker || $0.portType == .builtInReceiver }
        applyOutputGate()
    }

    private func applyOutputGate() {
        engine?.mainMixerNode.outputVolume = (speakerWarning && !allowSpeaker) ? 0 : Float(volume)
    }

    enum HostError: LocalizedError {
        case noInput
        var errorDescription: String? { "No microphone input is available." }
    }

    private static func fourCC(_ code: String) -> OSType {
        code.utf8.reduce(0) { ($0 << 8) | OSType($1) }
    }
}

/// The plugin's own editor (the same screen as on the Mac), shown in a sheet.
private struct PluginControlsSheet: View {
    let host: PluginHost
    @State private var controller: UIViewController?
    @Environment(\.dismiss) private var dismiss

    var body: some View {
        NavigationStack {
            Group {
                if let controller {
                    PluginViewControllerView(controller: controller)
                        .ignoresSafeArea(edges: .bottom)
                } else {
                    ProgressView("Opening the plugin…")
                }
            }
            .navigationTitle("Guitar Speech")
            .navigationBarTitleDisplayMode(.inline)
            .toolbar {
                ToolbarItem(placement: .confirmationAction) {
                    Button("Done") { dismiss() }
                }
            }
        }
        .task {
            guard controller == nil, let unit = host.audioUnit else { return }
            controller = await withCheckedContinuation { continuation in
                unit.auAudioUnit.requestViewController { viewController in
                    continuation.resume(returning: viewController)
                }
            }
        }
    }
}

private struct PluginViewControllerView: UIViewControllerRepresentable {
    let controller: UIViewController

    func makeUIViewController(context: Context) -> UIViewController {
        let container = UIViewController()
        container.addChild(controller)
        controller.view.frame = container.view.bounds
        controller.view.autoresizingMask = [.flexibleWidth, .flexibleHeight]
        container.view.addSubview(controller.view)
        controller.didMove(toParent: container)
        return container
    }

    func updateUIViewController(_ uiViewController: UIViewController, context: Context) {}
}

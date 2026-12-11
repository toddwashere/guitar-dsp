import SwiftUI
import UniformTypeIdentifiers

/// M0 test screen: record a take (or import a file), run Music Understanding on
/// it, and show what it found plus how long it took.
struct ContentView: View {
    @State private var recorder = InputRecorder()
    @State private var recordSeconds = 15
    @State private var showImporter = false
    @State private var isAnalyzing = false
    @State private var report: MusicReport?
    @State private var history: [MusicReport] = []
    @State private var errorMessage: String?
    /// Boost quiet takes before analysis (see LevelNormalizer).
    @State private var normalizeLevel = true
    /// The last file we analyzed, so it can be re-run (warm timing, key only).
    @State private var lastSource: (url: URL, name: String)?
    /// Model warm-up at launch, so the first real take analyzes fast.
    @State private var warmupStatus = "Warming up…"

    private let analyzer: any MusicAnalyzer = AppleMusicAnalyzer()
    private let durations = [10, 15, 30]

    var body: some View {
        NavigationStack {
            List {
                inputSection

                if isAnalyzing {
                    Section {
                        HStack(spacing: 12) {
                            ProgressView()
                            Text("Analyzing with \(analyzer.engineName)…")
                        }
                    }
                }

                if let errorMessage {
                    Section("Error") {
                        Text(errorMessage)
                            .foregroundStyle(.red)
                            .textSelection(.enabled)
                    }
                }

                if let report {
                    ReportView(report: report)
                }

                if lastSource != nil {
                    Section {
                        Button {
                            Task { await rerun(keyOnly: false) }
                        } label: {
                            Label("Re-run everything (warm timing)", systemImage: "arrow.clockwise")
                        }
                        Button {
                            Task { await rerun(keyOnly: true) }
                        } label: {
                            Label("Re-run key detection only", systemImage: "music.note")
                        }
                    } header: {
                        Text("Diagnostics")
                    } footer: {
                        Text("Re-running the same audio shows the analysis time once the model is already loaded, and whether asking for the key on its own changes anything.")
                    }
                    .disabled(recorder.isRecording || isAnalyzing)
                }

                if history.count > 1 {
                    Section("Earlier runs (this session)") {
                        ForEach(Array(history.dropFirst().enumerated()), id: \.offset) { _, run in
                            Button {
                                report = run
                            } label: {
                                VStack(alignment: .leading, spacing: 2) {
                                    Text(run.sourceName).font(.subheadline)
                                    Text(run.oneLineSummary)
                                        .font(.caption)
                                        .foregroundStyle(.secondary)
                                }
                            }
                        }
                    }
                }
            }
            .navigationTitle("Guitar Speech · M0")
            .fileImporter(isPresented: $showImporter, allowedContentTypes: [.audio]) { result in
                switch result {
                case .success(let url):
                    Task { await analyzeImportedFile(url) }
                case .failure(let error):
                    errorMessage = error.localizedDescription
                }
            }
            .onAppear { recorder.refreshRoute() }
            .task { await warmUp() }
        }
    }

    // MARK: - Input section

    private var inputSection: some View {
        Section {
            LabeledContent("Input", value: recorder.routeDescription)
                .font(.subheadline)
            LabeledContent("Analyzer", value: warmupStatus)
                .font(.subheadline)

            Picker("Length", selection: $recordSeconds) {
                ForEach(durations, id: \.self) { Text("\($0) s").tag($0) }
            }
            .pickerStyle(.segmented)
            .disabled(recorder.isRecording || isAnalyzing)

            Button {
                Task { await recordAndAnalyze() }
            } label: {
                HStack {
                    Image(systemName: recorder.isRecording ? "record.circle.fill" : "record.circle")
                        .foregroundStyle(.red)
                    Text(recorder.isRecording
                         ? "Recording… \(recorder.secondsLeft) s"
                         : "Record \(recordSeconds) s and analyze")
                }
            }
            .disabled(recorder.isRecording || isAnalyzing)

            if recorder.isRecording {
                ProgressView(value: recorder.level)
                    .tint(recorder.level > 0.9 ? .red : .green)
            }

            Button {
                showImporter = true
            } label: {
                Label("Analyze an audio file…", systemImage: "doc.badge.plus")
            }
            .disabled(recorder.isRecording || isAnalyzing)

            Toggle("Boost quiet takes before analysis", isOn: $normalizeLevel)
                .disabled(recorder.isRecording || isAnalyzing)
        } header: {
            Text("Source")
        } footer: {
            Text("Recordings are saved in Files → On My iPhone → GuitarSpeak → Recordings. Plug in the iRig before recording to use it; the Input line shows what's active.")
        }
    }

    // MARK: - Actions

    private func recordAndAnalyze() async {
        errorMessage = nil
        do {
            let url = try await recorder.record(seconds: recordSeconds)
            await analyze(url: url, sourceName: "Recording \(recordSeconds) s · \(recorder.routeDescription)")
        } catch {
            errorMessage = error.localizedDescription
        }
    }

    private func analyzeImportedFile(_ pickedURL: URL) async {
        errorMessage = nil
        // Files from the picker are security-scoped: copy into our sandbox first.
        let didAccess = pickedURL.startAccessingSecurityScopedResource()
        defer { if didAccess { pickedURL.stopAccessingSecurityScopedResource() } }
        do {
            let copy = FileManager.default.temporaryDirectory.appending(path: pickedURL.lastPathComponent)
            try? FileManager.default.removeItem(at: copy)
            try FileManager.default.copyItem(at: pickedURL, to: copy)
            await analyze(url: copy, sourceName: pickedURL.lastPathComponent)
        } catch {
            errorMessage = "Couldn't read that file: \(error.localizedDescription)"
        }
    }

    /// Load the analysis models in the background as soon as the app opens.
    private func warmUp() async {
        guard warmupStatus == "Warming up…" else { return }   // only once per launch
        do {
            let seconds = try await AnalyzerWarmup.run(with: analyzer)
            warmupStatus = String(format: "Ready (warm-up took %.1f s)", seconds)
        } catch {
            warmupStatus = "Warm-up failed: \(error.localizedDescription)"
        }
    }

    private func rerun(keyOnly: Bool) async {
        guard let lastSource else { return }
        errorMessage = nil
        await analyze(url: lastSource.url, sourceName: lastSource.name, keyOnly: keyOnly)
    }

    private func analyze(url: URL, sourceName: String, keyOnly: Bool = false) async {
        isAnalyzing = true
        defer { isAnalyzing = false }
        lastSource = (url, sourceName)
        do {
            var fileToAnalyze = url
            var gainDB: Double?
            var originalPeakDB: Double?
            if normalizeLevel {
                // Off the main thread: reading a whole song can take a moment.
                let boosted = try await Task.detached(priority: .userInitiated) {
                    try LevelNormalizer.normalize(url)
                }.value
                fileToAnalyze = boosted.url
                gainDB = boosted.gainDB
                originalPeakDB = boosted.originalPeakDB
            }

            var result = try await analyzer.analyze(fileURL: fileToAnalyze, sourceName: sourceName, keyOnly: keyOnly)
            result.appliedGainDB = gainDB
            result.originalPeakDB = originalPeakDB
            report = result
            history.insert(result, at: 0)
        } catch {
            errorMessage = "Analysis failed: \(error.localizedDescription)\n\n\(String(describing: error))"
        }
    }
}

#Preview {
    ContentView()
}

import SwiftUI

/// Songs tab: record a take while the tab writes itself, then find it in the list.
/// Turn the phone sideways while recording for a full-screen tab.
struct SongsView: View {
    @Environment(LiveListener.self) private var listener
    @Environment(TakeStore.self) private var store
    @Environment(\.verticalSizeClass) private var verticalSizeClass
    @State private var selectedChord: SelectedChord?
    @State private var path: [Take] = []
    @State private var errorMessage: String?

    var body: some View {
        Group {
            // Full-screen tab only while recording sideways; otherwise the list and takes
            // stay put when you rotate (a take's play button used to vanish).
            if verticalSizeClass == .compact && listener.isRecordingTake {
                landscape
            } else {
                portrait
            }
        }
        .preferredColorScheme(.dark)
        .sheet(item: $selectedChord) { selection in
            ChordSheet(chordName: selection.name)
        }
    }

    // MARK: - Portrait: record panel + list of takes

    private var portrait: some View {
        NavigationStack(path: $path) {
            List {
                Section {
                    recordPanel
                        .listRowBackground(TabColors.background)
                } footer: {
                    Text(listener.isRecordingTake
                         ? "Turn your phone sideways for a full-screen tab."
                         : "Records your guitar and writes the tab as you play. Chords show up once they've rung for about half a second.")
                }

                Section("Takes") {
                    if store.takes.isEmpty {
                        Text("No takes yet. Hit record and play something.")
                            .foregroundStyle(TabColors.muted)
                    }
                    ForEach(store.takes) { take in
                        NavigationLink(value: take) {
                            TakeRow(take: take)
                        }
                    }
                    .onDelete { offsets in
                        for index in offsets { store.delete(store.takes[index]) }
                    }
                }
            }
            .scrollContentBackground(.hidden)
            .background(Color(red: 0.055, green: 0.059, blue: 0.071).ignoresSafeArea())
            .navigationTitle("Songs")
            .navigationDestination(for: Take.self) { take in
                TakeDetailView(takeID: take.id) {
                    path = []
                    Task { await toggleRecording() }
                }
            }
        }
    }

    private var recordPanel: some View {
        VStack(alignment: .leading, spacing: 10) {
            HStack {
                if listener.isRecordingTake {
                    Circle().fill(TabColors.now).frame(width: 10, height: 10)
                    Text("Recording \(LiveDashboardView.clock(listener.elapsed - listener.takeStartedAt))")
                        .font(.subheadline.weight(.semibold).monospacedDigit())
                } else {
                    Text(listener.isListening ? "Listening" : "Ready")
                        .font(.subheadline.weight(.semibold))
                        .foregroundStyle(TabColors.muted)
                }
                Spacer()
                if let chord = listener.chord, listener.isListening {
                    Text(LiveDashboardView.pretty(chord))
                        .font(.title3.weight(.bold))
                        .foregroundStyle(TabColors.chordText)
                }
            }
            liveStrip
            recordButton
            if let errorMessage {
                Text(errorMessage).font(.footnote).foregroundStyle(TabColors.now)
            }
        }
        .padding(.vertical, 6)
    }

    private var liveStrip: some View {
        TabStripView(
            notes: listener.tabNotes,
            chords: listener.chordTrail,
            barLineTimes: { from, to in listener.barLineTimes(from: from, to: to) },
            now: listener.elapsed,
            onSelectChord: { name in selectedChord = SelectedChord(name: name) }
        )
    }

    private var recordButton: some View {
        Button {
            Task { await toggleRecording() }
        } label: {
            HStack(spacing: 8) {
                Image(systemName: listener.isRecordingTake ? "stop.fill" : "record.circle")
                Text(listener.isRecordingTake ? "Stop & save take" : "Record a take")
            }
            .font(.headline)
            .frame(maxWidth: .infinity)
            .frame(height: 48)
            .foregroundStyle(Color.black)
            .background(listener.isRecordingTake ? TabColors.now : TabColors.chordText,
                        in: RoundedRectangle(cornerRadius: 14))
        }
        .buttonStyle(.plain)
    }

    // MARK: - Landscape: the tab fills the screen

    private var landscape: some View {
        VStack(spacing: 12) {
            HStack {
                if listener.isRecordingTake {
                    Circle().fill(TabColors.now).frame(width: 10, height: 10)
                    Text("Recording \(LiveDashboardView.clock(listener.elapsed - listener.takeStartedAt))")
                        .font(.subheadline.weight(.semibold).monospacedDigit())
                }
                Spacer()
                if let chord = listener.chord, listener.isListening {
                    Text(LiveDashboardView.pretty(chord))
                        .font(.title2.weight(.bold))
                        .foregroundStyle(TabColors.chordText)
                }
                Button {
                    Task { await toggleRecording() }
                } label: {
                    Label(listener.isRecordingTake ? "Stop & save" : "Record",
                          systemImage: listener.isRecordingTake ? "stop.fill" : "record.circle")
                        .font(.headline)
                        .padding(.horizontal, 16)
                        .frame(height: 44)
                        .foregroundStyle(Color.black)
                        .background(listener.isRecordingTake ? TabColors.now : TabColors.chordText, in: Capsule())
                }
                .buttonStyle(.plain)
            }
            liveStrip
                .padding(.vertical, 8)
                .background(TabColors.background, in: RoundedRectangle(cornerRadius: 16))
            Spacer(minLength: 0)
        }
        .padding()
        .background(Color(red: 0.055, green: 0.059, blue: 0.071).ignoresSafeArea())
    }

    // MARK: - Actions

    private func toggleRecording() async {
        errorMessage = nil
        if listener.isRecordingTake {
            if let capture = listener.endTake() {
                let take = store.save(capture)
                path = [take]
            }
        } else {
            let id = UUID()
            let started = await listener.beginTake(id: id, audioURL: store.newAudioURL(for: id))
            if !started { errorMessage = listener.errorMessage ?? "Couldn't start recording." }
        }
    }
}

private struct TakeRow: View {
    let take: Take

    var body: some View {
        VStack(alignment: .leading, spacing: 3) {
            Text(take.title).font(.headline)
            HStack(spacing: 8) {
                Text(LiveDashboardView.clock(take.duration))
                if let key = take.key { Text(LiveDashboardView.pretty(key)) }
                if let bpm = take.bpm { Text(String(format: "%.0f BPM", bpm)) }
            }
            .font(.caption)
            .foregroundStyle(TabColors.muted)
            if !take.chordSummary.isEmpty {
                Text(take.chordSummary)
                    .font(.caption.weight(.semibold))
                    .foregroundStyle(TabColors.chordText)
            }
        }
        .padding(.vertical, 2)
    }
}

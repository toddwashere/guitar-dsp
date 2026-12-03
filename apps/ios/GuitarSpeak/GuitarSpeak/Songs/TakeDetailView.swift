import SwiftUI

/// One saved take: play it back, read it as tab (scrolls sideways) or as a
/// bar-by-bar chord chart. Tap any chord for its diagram.
struct TakeDetailView: View {
    let takeID: UUID
    @Environment(TakeStore.self) private var store
    @State private var player = TakePlayer()
    @State private var mode: Mode = .tab
    @State private var selectedChord: SelectedChord?
    @State private var renaming = false
    @State private var newTitle = ""
    @State private var confirmingDelete = false
    @Environment(\.dismiss) private var dismiss
    /// Back to Songs and start recording a new take.
    var onNewTake: () -> Void = {}

    enum Mode: String, CaseIterable, Identifiable {
        case tab = "Tab"
        case chart = "Chart"
        var id: String { rawValue }
    }

    private var take: Take? {
        store.takes.first { $0.id == takeID }
    }

    var body: some View {
        Group {
            if let take {
                content(for: take)
            } else {
                Text("This take was deleted.").foregroundStyle(TabColors.muted)
            }
        }
        .background(Color(red: 0.055, green: 0.059, blue: 0.071).ignoresSafeArea())
        .preferredColorScheme(.dark)
        .sheet(item: $selectedChord) { selection in
            ChordSheet(chordName: selection.name)
        }
        .onDisappear { player.stop() }
    }

    private func content(for take: Take) -> some View {
        let audioURL = store.audioURL(for: take)
        return ScrollView {
            VStack(alignment: .leading, spacing: 14) {
                // Transport: play, time, scrub bar, and a new take, in every orientation.
                HStack(spacing: 12) {
                    Button {
                        player.toggle(url: audioURL)
                    } label: {
                        Image(systemName: player.isPlaying ? "pause.fill" : "play.fill")
                            .font(.title2)
                            .frame(width: 52, height: 52)
                            .foregroundStyle(Color.black)
                            .background(TabColors.chordText, in: Circle())
                    }
                    .accessibilityLabel(player.isPlaying ? "Pause" : "Play")
                    VStack(alignment: .leading, spacing: 2) {
                        Text("\(LiveDashboardView.clock(player.currentTime)) / \(LiveDashboardView.clock(take.duration))")
                            .font(.subheadline.monospacedDigit())
                        HStack(spacing: 8) {
                            if let key = take.key { Text(LiveDashboardView.pretty(key)) }
                            if let bpm = take.bpm { Text(String(format: "%.0f BPM", bpm)) }
                        }
                        .font(.caption)
                        .foregroundStyle(TabColors.muted)
                    }
                    Spacer(minLength: 8)
                    Button {
                        player.stop()
                        onNewTake()
                    } label: {
                        Label("New take", systemImage: "record.circle")
                            .font(.subheadline.weight(.semibold))
                            .padding(.horizontal, 14)
                            .frame(height: 44)
                            .foregroundStyle(TabColors.now)
                            .background(TabColors.chordChip, in: Capsule())
                    }
                    .buttonStyle(.plain)
                    .accessibilityHint("Goes back to Songs and starts recording")
                }

                Slider(
                    value: Binding(
                        get: { min(player.currentTime, take.duration) },
                        set: { player.seek(to: $0, url: audioURL) }
                    ),
                    in: 0...max(take.duration, 0.1)
                )
                .tint(TabColors.chordText)
                .accessibilityLabel("Playback position")

                Picker("View", selection: $mode) {
                    ForEach(Mode.allCases) { Text($0.rawValue).tag($0) }
                }
                .pickerStyle(.segmented)

                switch mode {
                case .tab:
                    StaticTabView(take: take, playhead: player.currentTime) { name in
                        selectedChord = SelectedChord(name: name)
                    }
                case .chart:
                    ChordChartView(take: take, playhead: player.isPlaying ? player.currentTime : nil) { name in
                        selectedChord = SelectedChord(name: name)
                    }
                }
            }
            .padding()
        }
        .navigationTitle(take.title)
        .navigationBarTitleDisplayMode(.inline)
        .toolbar {
            ToolbarItemGroup(placement: .primaryAction) {
                Button {
                    newTitle = take.title
                    renaming = true
                } label: {
                    Image(systemName: "pencil")
                }
                .accessibilityLabel("Rename take")
                Menu {
                    ShareLink(item: audioURL) {
                        Label("Share audio", systemImage: "square.and.arrow.up")
                    }
                    Button(role: .destructive) {
                        confirmingDelete = true
                    } label: {
                        Label("Delete take", systemImage: "trash")
                    }
                } label: {
                    Image(systemName: "ellipsis")
                }
                .accessibilityLabel("More")
            }
        }
        .alert("Rename take", isPresented: $renaming) {
            TextField("Title", text: $newTitle)
            Button("Save") { store.rename(take, to: newTitle) }
            Button("Cancel", role: .cancel) {}
        }
        .confirmationDialog("Delete \"\(take.title)\"?", isPresented: $confirmingDelete, titleVisibility: .visible) {
            Button("Delete take", role: .destructive) {
                player.stop()
                store.delete(take)
                dismiss()
            }
        } message: {
            Text("The recording and its tab are removed from this iPhone. This can't be undone.")
        }
    }
}

/// The whole take as tab, scrolling sideways, with the playhead.
struct StaticTabView: View {
    let take: Take
    let playhead: Double
    var onSelectChord: (String) -> Void

    private let pointsPerSecond: CGFloat = 60
    private let minGap: CGFloat = 24

    var body: some View {
        let items = makeItems()
        let positions = TabLayout.positions(for: items, origin: 0, pointsPerSecond: pointsPerSecond, minGap: minGap)
        let endX = TabLayout.x(for: take.duration, items: items, positions: positions, origin: 0, pointsPerSecond: pointsPerSecond)
        let contentWidth = max(endX, (positions.last ?? 0)) + 40 + TabStaffView.gutter
        let playheadX = playhead > 0
            ? TabLayout.x(for: playhead, items: items, positions: positions, origin: 0, pointsPerSecond: pointsPerSecond)
            : nil

        return VStack(alignment: .leading, spacing: 8) {
            ScrollViewReader { scroller in
                ScrollView(.horizontal, showsIndicators: true) {
                    ZStack(alignment: .topLeading) {
                        TabStaffView(items: items, positions: positions, barXs: [],
                                     markerX: playheadX, endTime: take.duration, onSelectChord: onSelectChord)
                            .frame(width: contentWidth)
                        // Invisible anchors every 200 pt so playback can keep the playhead in view.
                        HStack(spacing: 0) {
                            ForEach(0..<Int(contentWidth / 200) + 1, id: \.self) { index in
                                Color.clear.frame(width: 200, height: 1).id(index)
                            }
                        }
                    }
                }
                .onChange(of: Int((playheadX ?? 0) / 200)) { _, block in
                    withAnimation(.easeInOut(duration: 0.3)) { scroller.scrollTo(max(0, block), anchor: .leading) }
                }
            }
            .padding(.vertical, 8)
            .background(TabColors.background, in: RoundedRectangle(cornerRadius: 16))
            if items.isEmpty {
                Text("No notes or chords were detected in this take.")
                    .font(.footnote)
                    .foregroundStyle(TabColors.muted)
            }
        }
    }

    private func makeItems() -> [TabItem] {
        var items: [TabItem] = take.chords.enumerated().map { index, chord in
            TabItem(id: Self.stableID(take.id, kind: 0, index: index), time: chord.at, kind: .chord(chord.name))
        }
        items += take.notes.enumerated().map { index, note in
            TabItem(id: Self.stableID(take.id, kind: 1, index: index), time: note.at,
                    kind: .note(string: note.string, fret: note.fret))
        }
        return TabStaffView.visibleItems(items.sorted { $0.time < $1.time }, endTime: take.duration)
    }

    /// Deterministic ids so SwiftUI doesn't rebuild every item on each playhead tick.
    private static func stableID(_ base: UUID, kind: UInt8, index: Int) -> UUID {
        var bytes = base.uuid
        bytes.14 = kind
        bytes.15 = UInt8(truncatingIfNeeded: index)
        bytes.13 = UInt8(truncatingIfNeeded: index >> 8)
        return UUID(uuid: bytes)
    }
}

/// Bar-by-bar chord chart: four bars per row, every chord heard in each bar.
struct ChordChartView: View {
    let take: Take
    let playhead: Double?
    var onSelectChord: (String) -> Void

    private struct Bar: Identifiable {
        let id: Int
        let start: Double
        let end: Double
        let chords: [String]
    }

    /// Chords as the tab shows them: the ones that were really single picked notes
    /// (see TabStaffView.chordStyles) are left out of the chart too.
    private var chords: [Take.ChordMark] {
        var items = take.chords.enumerated().map { index, chord in
            TabItem(id: UUID(), time: chord.at, kind: .chord(chord.name))
        }
        let chordIDs = items.map(\.id)
        items += take.notes.map { TabItem(id: UUID(), time: $0.at, kind: .note(string: $0.string, fret: $0.fret)) }
        let styles = TabStaffView.chordStyles(for: items.sorted { $0.time < $1.time }, endTime: take.duration)
        return zip(take.chords, chordIDs).filter { styles[$0.1] != .hidden }.map(\.0)
    }

    private var bars: [Bar] {
        let chords = self.chords
        let starts = take.effectiveBarTimes.filter { $0 < take.duration }
        var result: [Bar] = []
        for (index, start) in starts.enumerated() {
            let end = index + 1 < starts.count ? starts[index + 1] : take.duration
            // The chord sounding as the bar starts, then any changes inside it.
            var names: [String] = []
            if let sounding = chords.last(where: { $0.at <= start + 0.05 }) { names.append(sounding.name) }
            for chord in chords where chord.at > start + 0.05 && chord.at < end - 0.05 {
                if names.last != chord.name { names.append(chord.name) }
            }
            result.append(Bar(id: index, start: start, end: end, chords: names))
        }
        return result
    }

    var body: some View {
        let columns = Array(repeating: GridItem(.flexible(), spacing: 0), count: 4)
        VStack(alignment: .leading, spacing: 8) {
            LazyVGrid(columns: columns, spacing: 0) {
                ForEach(bars) { bar in
                    let isCurrent = playhead.map { $0 >= bar.start && $0 < bar.end } ?? false
                    HStack(spacing: 4) {
                        if bar.chords.isEmpty {
                            Text("–").foregroundStyle(TabColors.muted)
                        }
                        ForEach(Array(bar.chords.enumerated()), id: \.offset) { _, name in
                            Button {
                                onSelectChord(name)
                            } label: {
                                Text(LiveDashboardView.pretty(name))
                                    .font(.headline)
                                    .foregroundStyle(TabColors.chordText)
                                    .lineLimit(1)
                                    .minimumScaleFactor(0.6)
                            }
                            .buttonStyle(.plain)
                        }
                        Spacer(minLength: 0)
                    }
                    .padding(.horizontal, 8)
                    .frame(height: 52)
                    .background(isCurrent ? TabColors.chordChip : Color.clear)
                    .overlay(alignment: .leading) {
                        Rectangle().fill(TabColors.barLine).frame(width: 1.5)
                    }
                }
            }
            .padding(.vertical, 8)
            .background(TabColors.background, in: RoundedRectangle(cornerRadius: 16))
            Text(take.barTimes.count >= 2
                 ? "Bars from the detected tempo. Lyrics will appear under the chords once speech-to-text is added."
                 : "No steady tempo was detected, so bars are 4-second blocks.")
                .font(.footnote)
                .foregroundStyle(TabColors.muted)
        }
    }
}

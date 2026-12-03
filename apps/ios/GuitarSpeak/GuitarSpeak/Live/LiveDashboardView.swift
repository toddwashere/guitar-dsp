import SwiftUI

/// Live tab: a glanceable jam companion. Big chord first (with the note + tuner
/// when you pick single notes), then one compact row of key · tempo · energy, the
/// instruments, and a 60-second chord timeline. The tab itself lives in Songs.
struct LiveDashboardView: View {
    @Environment(LiveListener.self) private var listener
    @Environment(TakeStore.self) private var store
    @State private var selectedChord: SelectedChord?

    var body: some View {
        ScrollView {
            VStack(spacing: 12) {
                header
                chordCard
                statsRow
                playingCard
                timelineCard
                if let error = listener.errorMessage {
                    Text(error)
                        .font(.footnote)
                        .foregroundStyle(Palette.redText)
                        .multilineTextAlignment(.center)
                }
            }
            .padding(.horizontal, 16)
            .padding(.top, 8)
            .padding(.bottom, 12)
        }
        .background(Palette.background.ignoresSafeArea())
        .safeAreaInset(edge: .bottom) {
            listenButton
                .padding(.horizontal, 16)
                .padding(.bottom, 8)
        }
        .preferredColorScheme(.dark)
        .sheet(item: $selectedChord) { selection in
            ChordSheet(chordName: selection.name)
        }
    }

    // MARK: - Header

    private var header: some View {
        HStack(alignment: .center) {
            VStack(alignment: .leading, spacing: 2) {
                Text("Live")
                    .font(.system(size: 28, weight: .bold, design: .rounded))
                Text(listener.isListening ? listener.routeDescription : listener.analyzerStatus)
                    .font(.caption)
                    .foregroundStyle(Palette.muted)
                    .lineLimit(1)
                // Input level as a thin bar under the title.
                Meter(fraction: levelFraction, color: listener.tooQuiet ? Palette.red : Palette.green, height: 4)
                    .frame(width: 120)
                    .opacity(listener.isListening ? 1 : 0)
                    .accessibilityLabel(levelText)
            }
            Spacer()
            if listener.isListening {
                HStack(spacing: 6) {
                    Circle().fill(Palette.red).frame(width: 8, height: 8)
                    Text("LIVE \(Self.clock(listener.elapsed))")
                        .font(.footnote.weight(.semibold).monospacedDigit())
                        .foregroundStyle(Palette.redText)
                }
                .padding(.horizontal, 12)
                .padding(.vertical, 6)
                .background(Palette.redBackground, in: Capsule())
            }
            Button {
                listener.clearHistory()
            } label: {
                Image(systemName: "eraser")
                    .font(.title3)
                    .frame(width: 44, height: 44)
            }
            .accessibilityLabel("Clear history")
            .accessibilityHint("Clears the recent chords, timeline and key, and starts fresh")
            .tint(Palette.muted)
            .disabled(listener.chordTrail.count <= 1 && listener.keyHistory.isEmpty && listener.key == nil)

        }
    }

    // MARK: - Chord (+ note when picking)

    private var chordCard: some View {
        Card {
            HStack(alignment: .firstTextBaseline) {
                Button {
                    if let chord = listener.chord { selectedChord = SelectedChord(name: chord) }
                } label: {
                    Text(listener.chord.map(Self.pretty) ?? (listener.isListening ? "…" : "–"))
                        .font(.system(size: 72, weight: .bold, design: .rounded))
                        .minimumScaleFactor(0.5)
                        .lineLimit(1)
                        .contentTransition(.opacity)
                        .animation(.easeOut(duration: 0.12), value: listener.chord)
                }
                .buttonStyle(.plain)
                .disabled(listener.chord == nil)
                .accessibilityLabel(listener.chord.map { "Chord \(Self.spoken($0))" } ?? "No chord yet")
                .accessibilityHint("Shows the chord diagram")
                Spacer()
                if listener.chord != nil && listener.key != nil {
                    Text(listener.chordInKey ? "in key" : "outside key")
                        .font(.caption.weight(.semibold))
                        .foregroundStyle(listener.chordInKey ? Palette.green : Palette.amber)
                }
            }
            if listener.chordTrail.count > 1 {
                ScrollView(.horizontal, showsIndicators: false) {
                    HStack(spacing: 6) {
                        ForEach(listener.chordTrail.suffix(8).dropLast()) { change in
                            Button {
                                selectedChord = SelectedChord(name: change.name)
                            } label: {
                                Text(Self.pretty(change.name))
                                    .font(.subheadline.weight(.semibold))
                                    .padding(.horizontal, 10)
                                    .padding(.vertical, 5)
                                    .background(Palette.chip, in: Capsule())
                            }
                            .buttonStyle(.plain)
                        }
                    }
                }
                .foregroundStyle(Palette.muted)
            }
            if let note = listener.note {
                HStack(spacing: 10) {
                    Text(Self.pretty(note))
                        .font(.headline.monospacedDigit())
                        .frame(minWidth: 44, alignment: .leading)
                    TunerBar(cents: listener.cents)
                    Text(String(format: "%+.0f¢", listener.cents))
                        .font(.caption.monospacedDigit())
                        .foregroundStyle(Palette.muted)
                        .frame(width: 40, alignment: .trailing)
                }
                .transition(.opacity)
            }
        }
    }

    // MARK: - Key · Tempo · Energy in one row

    private var statsRow: some View {
        Card {
            HStack(alignment: .top, spacing: 0) {
                stat(label: "KEY", value: listener.key.map(Self.pretty) ?? "–",
                     detail: listener.key == nil ? (listener.isListening ? "needs ~6 s" : " ") : (listener.keyLocked ? "locked" : "settling"))
                Divider().frame(height: 52).overlay(Palette.chip)
                VStack(alignment: .leading, spacing: 4) {
                    CardLabel("TEMPO")
                    Text(listener.bpm.map { String(format: "%.0f", $0) } ?? "–")
                        .font(.system(size: 22, weight: .bold, design: .rounded).monospacedDigit())
                    HStack(spacing: 5) {
                        ForEach(0..<listener.beatsPerBar, id: \.self) { index in
                            Circle()
                                .fill(beatColor(index))
                                .frame(width: 10, height: 10)
                        }
                    }
                    .accessibilityElement(children: .ignore)
                    .accessibilityLabel(listener.beatInBar >= 0 ? "Beat \(listener.beatInBar + 1) of \(listener.beatsPerBar)" : "No beat yet")
                }
                .frame(maxWidth: .infinity, alignment: .leading)
                .padding(.leading, 12)
                Divider().frame(height: 52).overlay(Palette.chip)
                stat(label: "ENERGY", value: energyLabel, detail: " ")
                    .padding(.leading, 12)
            }
        }
    }

    private func stat(label: String, value: String, detail: String) -> some View {
        VStack(alignment: .leading, spacing: 4) {
            CardLabel(label)
            Text(value)
                .font(.system(size: 20, weight: .bold, design: .rounded))
                .minimumScaleFactor(0.6)
                .lineLimit(1)
            Text(detail)
                .font(.caption2)
                .foregroundStyle(Palette.muted)
        }
        .frame(maxWidth: .infinity, alignment: .leading)
    }

    // MARK: - What's playing (compact)

    private var playingCard: some View {
        Card {
            HStack {
                CardLabel("WHAT'S PLAYING")
                Spacer()
                if listener.singingDetected {
                    Text("Singing")
                        .font(.caption.weight(.semibold))
                        .foregroundStyle(Palette.blueText)
                        .padding(.horizontal, 8)
                        .padding(.vertical, 3)
                        .background(Palette.blueBackground, in: Capsule())
                }
            }
            HStack(spacing: 12) {
                ForEach(Self.instrumentOrder, id: \.self) { key in
                    let activity = listener.instruments.first { $0.name.lowercased().contains(key) }?.meanActivity ?? 0
                    VStack(alignment: .leading, spacing: 4) {
                        Text(Self.instrumentName(key))
                            .font(.caption)
                            .foregroundStyle(Palette.muted)
                        Meter(fraction: activity, color: Self.instrumentColor(key), height: 6)
                            .animation(.easeInOut(duration: 0.4), value: activity)
                    }
                    .accessibilityElement(children: .ignore)
                    .accessibilityLabel("\(Self.instrumentName(key)) \(Int(activity * 100)) percent")
                }
            }
        }
    }

    private var timelineCard: some View {
        Card {
            HStack {
                CardLabel("LAST 60 SECONDS")
                Spacer()
                if let history = keyHistoryText {
                    Text(history)
                        .font(.caption)
                        .foregroundStyle(Palette.muted)
                        .lineLimit(1)
                }
            }
            ChordTimeline(trail: listener.chordTrail, now: listener.elapsed)
                .frame(height: 30)
        }
    }

    private var listenButton: some View {
        Button {
            if listener.isListening {
                if let capture = listener.stop() { store.save(capture) }
            } else {
                Task { await listener.start() }
            }
        } label: {
            HStack(spacing: 8) {
                Image(systemName: listener.isListening ? "stop.fill" : "waveform")
                Text(listenTitle)
            }
            .font(.headline)
            .frame(maxWidth: .infinity)
            .frame(height: 48)
            .foregroundStyle(Color.black)
            .background(listener.isListening ? Palette.red : Palette.amber, in: Capsule())
        }
        .buttonStyle(.plain)
    }

    // MARK: - Text and colour helpers

    private var listenTitle: String {
        if listener.isRecordingTake { return "Stop (saves the take)" }
        return listener.isListening ? "Stop listening" : "Start listening"
    }

    private var keyHistoryText: String? {
        let keys = listener.keyHistory.map { Self.pretty($0.name) }
        return keys.count > 1 ? "Key: " + keys.suffix(3).joined(separator: " → ") : nil
    }

    private var energyLabel: String {
        guard let pace = listener.pace else { return "–" }
        switch pace {
        case ..<8: return "Calm"
        case ..<14: return "Steady"
        case ..<20: return "Building"
        default: return "Intense"
        }
    }

    private var levelFraction: Double {
        max(0, min(1, (listener.levelDB + 60) / 60))
    }

    private var levelText: String {
        guard listener.isListening else { return "Not listening" }
        if listener.tooQuiet { return "Input too quiet" }
        return String(format: "Input level %.0f dB", listener.levelDB)
    }

    private func beatColor(_ index: Int) -> Color {
        guard index == listener.beatInBar else { return Palette.chip }
        return index == 0 ? Palette.amber : Palette.text
    }

    private static let instrumentOrder = ["other", "vocal", "bass", "drum"]

    /// "F#m" → "F♯m", "G#4" → "G♯4", "B minor" stays. With "Use flats" on: "G♭m", "A♭4".
    nonisolated static func pretty(_ name: String) -> String {
        guard AppSettings.isOn(AppSettings.useFlats, default: false) else {
            return name.replacingOccurrences(of: "#", with: "♯")
        }
        var text = name
        for (sharp, flat) in [("C#", "D♭"), ("D#", "E♭"), ("F#", "G♭"), ("G#", "A♭"), ("A#", "B♭")] {
            text = text.replacingOccurrences(of: sharp, with: flat)
        }
        return text
    }

    /// For VoiceOver: "F#m" → "F sharp minor".
    static func spoken(_ chord: String) -> String {
        var text = chord.replacingOccurrences(of: "#", with: " sharp")
        if text.hasSuffix("m") {
            text.removeLast()
            text += " minor"
        } else {
            text += " major"
        }
        return text
    }

    private static func instrumentName(_ raw: String) -> String {
        switch raw.lowercased() {
        case let n where n.contains("other"): return "Guitar"
        case let n where n.contains("vocal"): return "Vocals"
        case let n where n.contains("bass"): return "Bass"
        case let n where n.contains("drum"): return "Drums"
        default: return raw.capitalized
        }
    }

    private static func instrumentColor(_ raw: String) -> Color {
        let name = raw.lowercased()
        if name.contains("other") { return Palette.amber }
        if name.contains("vocal") { return Palette.blue }
        return Palette.gray
    }

    static func clock(_ seconds: TimeInterval) -> String {
        let total = max(0, Int(seconds))
        return String(format: "%d:%02d", total / 60, total % 60)
    }
}

extension LiveListener {
    /// Whether the current chord belongs to the detected key (diatonic, plus the
    /// major V in a minor key, e.g. F♯ in B minor).
    var chordInKey: Bool {
        guard let chord, let key else { return false }
        let names = FastLane.noteNames
        let keyParts = key.split(separator: " ")
        guard let tonicName = keyParts.first,
              let tonic = names.firstIndex(of: String(tonicName).replacingOccurrences(of: "♯", with: "#")) else { return false }
        let isMinor = keyParts.count > 1 && keyParts[1] == "minor"
        let relativeMajor = isMinor ? (tonic + 3) % 12 : tonic
        var allowed: Set<String> = []
        for (degree, quality) in [(0, ""), (2, "m"), (4, "m"), (5, ""), (7, ""), (9, "m")] {
            allowed.insert(names[(relativeMajor + degree) % 12] + quality)
        }
        if isMinor { allowed.insert(names[(tonic + 7) % 12]) }
        return allowed.contains(chord)
    }
}

// MARK: - Building blocks

private struct Card<Content: View>: View {
    @ViewBuilder var content: Content

    var body: some View {
        VStack(alignment: .leading, spacing: 8) {
            content
        }
        .frame(maxWidth: .infinity, alignment: .leading)
        .padding(14)
        .background(Palette.card, in: RoundedRectangle(cornerRadius: 18))
    }
}

private struct CardLabel: View {
    let text: String
    init(_ text: String) { self.text = text }

    var body: some View {
        Text(text)
            .font(.caption2.weight(.semibold))
            .kerning(1)
            .foregroundStyle(Palette.muted)
    }
}

private struct Meter: View {
    let fraction: Double
    let color: Color
    var height: CGFloat = 10

    var body: some View {
        GeometryReader { proxy in
            ZStack(alignment: .leading) {
                Capsule().fill(Palette.chip)
                Capsule()
                    .fill(color)
                    .frame(width: proxy.size.width * max(0, min(1, fraction)))
            }
        }
        .frame(height: height)
    }
}

/// A -50…+50 cent tuner: centre line, needle, green when within ±5 cents.
private struct TunerBar: View {
    let cents: Double?

    var body: some View {
        GeometryReader { proxy in
            let width = proxy.size.width
            ZStack(alignment: .leading) {
                Capsule().fill(Palette.chip)
                Rectangle()
                    .fill(Palette.muted)
                    .frame(width: 2)
                    .offset(x: width / 2 - 1)
                if let cents {
                    let clamped = max(-50, min(50, cents))
                    Capsule()
                        .fill(abs(cents) <= 5 ? Palette.green : Palette.amber)
                        .frame(width: 8)
                        .offset(x: width / 2 + CGFloat(clamped / 50) * (width / 2 - 4) - 4)
                        .animation(.easeOut(duration: 0.1), value: clamped)
                }
            }
        }
        .frame(height: 10)
        .accessibilityElement(children: .ignore)
        .accessibilityLabel(cents.map { String(format: "%+.0f cents", $0) } ?? "No note")
    }
}

/// Chords over the last 60 seconds, each block as wide as it lasted.
private struct ChordTimeline: View {
    let trail: [LiveListener.Change]
    let now: TimeInterval
    private let span: TimeInterval = 60

    private struct Block: Identifiable {
        let id: UUID
        let name: String
        let start: TimeInterval
        let end: TimeInterval
    }

    private var blocks: [Block] {
        let windowStart = now - span
        var result: [Block] = []
        for (index, change) in trail.enumerated() {
            let end = index + 1 < trail.count ? trail[index + 1].at : now
            guard end > windowStart else { continue }
            result.append(Block(id: change.id, name: change.name, start: max(change.at, windowStart), end: end))
        }
        return result
    }

    var body: some View {
        GeometryReader { proxy in
            let width = proxy.size.width
            ZStack(alignment: .leading) {
                RoundedRectangle(cornerRadius: 6).fill(Palette.chip.opacity(0.5))
                ForEach(blocks) { block in
                    let x = CGFloat((block.start - (now - span)) / span) * width
                    let w = max(2, CGFloat((block.end - block.start) / span) * width - 2)
                    RoundedRectangle(cornerRadius: 6)
                        .fill(Self.color(for: block.name))
                        .frame(width: w)
                        .overlay {
                            if w > 26 {
                                Text(LiveDashboardView.pretty(block.name))
                                    .font(.caption2.weight(.bold))
                                    .foregroundStyle(Color.black.opacity(0.8))
                                    .lineLimit(1)
                            }
                        }
                        .offset(x: x)
                }
            }
        }
        .accessibilityElement(children: .ignore)
        .accessibilityLabel("Chord timeline: " + blocks.map { LiveDashboardView.spoken($0.name) }.joined(separator: ", "))
    }

    /// One colour per root, lighter for major, darker for minor.
    static func color(for chord: String) -> Color {
        let root = chord.hasSuffix("m") ? String(chord.dropLast()) : chord
        let index = FastLane.noteNames.firstIndex(of: root) ?? 0
        let hue = Double(index) / 12
        return Color(hue: hue, saturation: 0.45, brightness: chord.hasSuffix("m") ? 0.72 : 0.92)
    }
}

/// Dark, stage-friendly colours. Text pairs pass 4.5:1 on the card colour.
private enum Palette {
    static let background = Color(red: 0.055, green: 0.059, blue: 0.071)   // #0E0F12
    static let card = Color(red: 0.090, green: 0.098, blue: 0.122)         // #17191F
    static let chip = Color(red: 0.165, green: 0.176, blue: 0.212)         // #2A2D36
    static let text = Color(red: 0.949, green: 0.949, blue: 0.941)         // #F2F2F0
    static let muted = Color(red: 0.639, green: 0.663, blue: 0.698)        // #A3A9B2
    static let amber = Color(red: 1.000, green: 0.710, blue: 0.278)        // #FFB547
    static let blue = Color(red: 0.361, green: 0.784, blue: 1.000)         // #5CC8FF
    static let blueText = Color(red: 0.561, green: 0.839, blue: 1.000)     // #8FD6FF
    static let blueBackground = Color(red: 0.075, green: 0.188, blue: 0.290)
    static let green = Color(red: 0.498, green: 0.847, blue: 0.651)        // #7FD8A6
    static let red = Color(red: 1.000, green: 0.353, blue: 0.306)          // #FF5A4E
    static let redText = Color(red: 1.000, green: 0.702, blue: 0.675)      // #FFB3AC
    static let redBackground = Color(red: 0.165, green: 0.078, blue: 0.078)
    static let gray = Color(red: 0.420, green: 0.447, blue: 0.502)         // #6B7280
}

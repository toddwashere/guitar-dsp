import SwiftUI

/// Something to draw on the tab: a chord change or a single note.
struct TabItem: Identifiable {
    enum Kind {
        case chord(String)
        case note(string: Int, fret: Int)
    }
    let id: UUID
    let time: TimeInterval
    let kind: Kind

    var chordName: String? {
        if case .chord(let name) = kind { return name }
        return nil
    }
}

/// Turns times into x positions the way written tab does: roughly proportional to
/// time, but every item keeps a minimum gap from the one before, so fast chord
/// changes and quick runs never pile on top of each other.
enum TabLayout {
    /// Items must be sorted by time. Returns one x per item.
    static func positions(for items: [TabItem], origin: TimeInterval,
                          pointsPerSecond: CGFloat, minGap: CGFloat) -> [CGFloat] {
        var xs: [CGFloat] = []
        xs.reserveCapacity(items.count)
        for item in items {
            var x = CGFloat(item.time - origin) * pointsPerSecond
            if let last = xs.last, x < last + minGap { x = last + minGap }
            xs.append(x)
        }
        return xs
    }

    /// x for any time (bar lines, playhead, "now"): proportional to time, carrying the
    /// push of the last item at or before it.
    static func x(for time: TimeInterval, items: [TabItem], positions: [CGFloat],
                  origin: TimeInterval, pointsPerSecond: CGFloat) -> CGFloat {
        let raw = CGFloat(time - origin) * pointsPerSecond
        guard let index = items.lastIndex(where: { $0.time <= time }) else { return raw }
        let itemRaw = CGFloat(items[index].time - origin) * pointsPerSecond
        return raw + (positions[index] - itemRaw)
    }
}

/// Draws six string lines, bar lines, chord columns (faint shapes) and single-note
/// fret numbers at given x positions, with tappable chord names above the staff.
/// Shared by the live strip and saved takes.
struct TabStaffView: View {
    let items: [TabItem]
    let positions: [CGFloat]
    let barXs: [CGFloat]
    /// Red line at "now" (live) or the playhead (takes).
    var markerX: CGFloat?
    /// Now (live) or the take's length; see `chordStyles`.
    var endTime: TimeInterval = .infinity
    var onSelectChord: (String) -> Void
    @AppStorage(AppSettings.showChordShapes) private var showChordShapes = true

    static let height: CGFloat = labelRowHeight + lineSpacing * 5 + 20
    static let labelRowHeight: CGFloat = 34
    static let lineSpacing: CGFloat = 18
    static let gutter: CGFloat = 16
    private static let stringNames = ["E", "A", "D", "G", "B", "e"]   // low → high
    private static let chipSpacing: CGFloat = 40

    /// How a detected chord is shown. While you pick single notes, the chord
    /// detector still reports chords (the notes you pick ring together), and full
    /// shape columns would bury the notes. So:
    /// - strummed (fewer than `pickingNotes` picked notes within `pickingWindow` s, and
    ///   notes don't keep arriving at `pickingRate` while it lasts; a strum or your voice
    ///   can still produce the odd stray note): name + faint shape
    /// - held under picking for at least `heldChordSeconds` s (arpeggios): name only
    /// - passing chords under picking: hidden
    enum ChordStyle { case shape, nameOnly, hidden }

    static let pickingWindow: TimeInterval = 1.0
    static let pickingNotes = 3
    /// Notes per second during a chord that mean it's really picked single notes.
    static let pickingRate = 1.0
    /// A chord is detected a little after the note that set it off.
    static let onsetLead: TimeInterval = 0.45
    static let heldChordSeconds: TimeInterval = 1.5

    /// `endTime`: when the last chord stops counting as held (now, or the take's end).
    static func chordStyles(for items: [TabItem], endTime: TimeInterval = .infinity) -> [UUID: ChordStyle] {
        let noteTimes = items.compactMap { item -> TimeInterval? in
            if case .note = item.kind { return item.time }
            return nil
        }   // items are sorted by time, so this is too
        let chords = items.filter { $0.chordName != nil }
        var styles: [UUID: ChordStyle] = [:]
        for (index, chord) in chords.enumerated() {
            let next = index + 1 < chords.count ? chords[index + 1].time : endTime
            let end = min(next, chord.time + pickingWindow)
            let busyAround = noteCount(in: noteTimes, from: chord.time - pickingWindow, to: end) >= pickingNotes
            // Slow picking (e.g. single notes down the low E string at 70 BPM): each low
            // note's overtones look like a chord, but notes keep arriving the whole time
            // the "chord" lasts. A strum only throws the odd stray note.
            let span = next - chord.time + onsetLead
            let notesDuring = noteCount(in: noteTimes, from: chord.time - onsetLead, to: next)
            let pickedThrough = span.isFinite && notesDuring >= max(2, Int((pickingRate * span).rounded(.up)))
            if !busyAround && !pickedThrough {
                styles[chord.id] = .shape
            } else if next - chord.time >= heldChordSeconds {
                styles[chord.id] = .nameOnly
            } else {
                styles[chord.id] = .hidden
            }
        }
        return styles
    }

    /// Drops chords that are hidden under picking, so they don't leave gaps in the layout.
    static func visibleItems(_ items: [TabItem], endTime: TimeInterval = .infinity) -> [TabItem] {
        let styles = chordStyles(for: items, endTime: endTime)
        return items.filter { styles[$0.id] != .hidden }
    }

    /// How many note times fall in [from, to] (binary search for the start).
    private static func noteCount(in times: [TimeInterval], from: TimeInterval, to: TimeInterval) -> Int {
        var low = 0, high = times.count
        while low < high {
            let mid = (low + high) / 2
            if times[mid] < from { low = mid + 1 } else { high = mid }
        }
        var count = 0
        while low < times.count && times[low] <= to {
            count += 1
            low += 1
        }
        return count
    }

    var body: some View {
        GeometryReader { proxy in
            let width = proxy.size.width
            let styles = Self.chordStyles(for: items, endTime: endTime)
            ZStack(alignment: .topLeading) {
                Canvas { context, _ in
                    draw(in: &context, width: width, styles: styles)
                }
                ForEach(chipItems(width: width, styles: styles)) { chip in
                    let name = chip.name
                    Button {
                        onSelectChord(name)
                    } label: {
                        Text(LiveDashboardView.pretty(name))
                            .font(.footnote.weight(.bold))
                            .foregroundStyle(TabColors.chordText)
                            .padding(.horizontal, 8)
                            .frame(minHeight: 28)
                            .background(TabColors.chordChip, in: Capsule())
                            .contentShape(Rectangle())
                    }
                    .buttonStyle(.plain)
                    .fixedSize()
                    .position(x: Self.gutter + chip.x, y: Self.labelRowHeight / 2)
                    .accessibilityLabel("\(LiveDashboardView.spoken(name)). Show chord diagram")
                }
            }
        }
        .frame(height: Self.height)
        .clipped()
    }

    private struct Chip: Identifiable {
        let id: UUID
        let name: String
        let x: CGFloat
    }

    /// Chord chips that fit: a chip is skipped if it would overlap the previous one
    /// (the chord column itself is still drawn).
    private func chipItems(width: CGFloat, styles: [UUID: ChordStyle]) -> [Chip] {
        var result: [Chip] = []
        var lastX = -CGFloat.infinity
        for (item, x) in zip(items, positions) {
            guard let name = item.chordName, x >= 0, x <= width - Self.gutter,
                  styles[item.id] != .hidden else { continue }
            if x - lastX >= Self.chipSpacing {
                result.append(Chip(id: item.id, name: name, x: x))
                lastX = x
            }
        }
        return result
    }

    private func y(string: Int) -> CGFloat {
        Self.labelRowHeight + 10 + CGFloat(5 - string) * Self.lineSpacing   // high e on top
    }

    private func draw(in context: inout GraphicsContext, width: CGFloat, styles: [UUID: ChordStyle]) {
        let left = Self.gutter
        let right = width
        let top = y(string: 5)
        let bottom = y(string: 0)

        for string in 0..<6 {
            var line = Path()
            line.move(to: CGPoint(x: left, y: y(string: string)))
            line.addLine(to: CGPoint(x: right, y: y(string: string)))
            context.stroke(line, with: .color(TabColors.line), lineWidth: 1)
            context.draw(
                Text(Self.stringNames[string]).font(.caption2.weight(.semibold)).foregroundColor(TabColors.muted),
                at: CGPoint(x: left / 2, y: y(string: string)),
                anchor: .center
            )
        }

        for barX in barXs {
            let bx = left + barX
            guard bx >= left, bx <= right else { continue }
            var line = Path()
            line.move(to: CGPoint(x: bx, y: top))
            line.addLine(to: CGPoint(x: bx, y: bottom))
            context.stroke(line, with: .color(TabColors.barLine), lineWidth: 1.5)
        }

        for (item, x) in zip(items, positions) {
            let px = left + x
            guard px >= left - 10, px <= right + 10 else { continue }
            switch item.kind {
            case .chord(let name):
                guard showChordShapes, styles[item.id] == .shape, let shape = ChordShapes.shape(for: name) else { continue }
                for (string, fret) in shape.frets.enumerated() where fret >= 0 {
                    drawFret(fret, at: CGPoint(x: px, y: y(string: string)), color: TabColors.chordFret, in: &context)
                }
            case .note(let string, let fret):
                drawFret(fret, at: CGPoint(x: px, y: y(string: string)), color: TabColors.note, in: &context)
            }
        }

        if let markerX {
            let mx = left + markerX
            if mx >= left, mx <= right {
                var marker = Path()
                marker.move(to: CGPoint(x: mx, y: top - 6))
                marker.addLine(to: CGPoint(x: mx, y: bottom + 6))
                context.stroke(marker, with: .color(TabColors.now), lineWidth: 2)
            }
        }
    }

    private func drawFret(_ fret: Int, at point: CGPoint, color: Color, in context: inout GraphicsContext) {
        let label = String(fret)
        let boxWidth: CGFloat = label.count > 1 ? 20 : 14
        let box = CGRect(x: point.x - boxWidth / 2, y: point.y - 8, width: boxWidth, height: 16)
        context.fill(Path(roundedRect: box, cornerRadius: 4), with: .color(TabColors.background))
        context.draw(
            Text(label).font(.caption.weight(.bold).monospacedDigit()).foregroundColor(color),
            at: point,
            anchor: .center
        )
    }
}

/// Colours matching the dashboard's dark cards.
enum TabColors {
    static let background = Color(red: 0.090, green: 0.098, blue: 0.122)   // card colour
    static let line = Color(red: 0.290, green: 0.306, blue: 0.345)
    static let barLine = Color(red: 0.420, green: 0.447, blue: 0.502)
    static let muted = Color(red: 0.639, green: 0.663, blue: 0.698)
    static let note = Color(red: 0.949, green: 0.949, blue: 0.941)
    static let chordFret = Color(red: 1.000, green: 0.710, blue: 0.278).opacity(0.75)
    static let chordChip = Color(red: 0.165, green: 0.176, blue: 0.212)
    static let chordText = Color(red: 1.000, green: 0.710, blue: 0.278)
    static let now = Color(red: 1.000, green: 0.353, blue: 0.306)
}

import SwiftUI

/// A chord box: six strings, five frets, dots where to press, × / ○ for muted and
/// open strings, a bar for barre chords, and the fret number when it's up the neck.
struct ChordDiagramView: View {
    let shape: ChordShape

    var body: some View {
        Canvas { context, size in
            draw(in: &context, size: size)
        }
        .aspectRatio(0.8, contentMode: .fit)
        .accessibilityElement(children: .ignore)
        .accessibilityLabel(accessibilityText)
    }

    private func draw(in context: inout GraphicsContext, size: CGSize) {
        let base = shape.baseFret
        let left = size.width * 0.2
        let right = size.width * 0.9
        let top = size.height * 0.16
        let bottom = size.height * 0.95
        let stringGap = (right - left) / 5
        let fretGap = (bottom - top) / 5
        let lineColor = TabColors.muted
        let dotRadius = min(stringGap, fretGap) * 0.32

        func stringX(_ string: Int) -> CGFloat { left + CGFloat(string) * stringGap }
        func fretY(_ row: Int) -> CGFloat { top + CGFloat(row) * fretGap }

        // Strings.
        for string in 0..<6 {
            var path = Path()
            path.move(to: CGPoint(x: stringX(string), y: top))
            path.addLine(to: CGPoint(x: stringX(string), y: bottom))
            context.stroke(path, with: .color(lineColor), lineWidth: 1.5)
        }
        // Frets (thick nut when the diagram starts at fret 1).
        for row in 0...5 {
            var path = Path()
            path.move(to: CGPoint(x: left, y: fretY(row)))
            path.addLine(to: CGPoint(x: right, y: fretY(row)))
            context.stroke(path, with: .color(lineColor), lineWidth: row == 0 && base == 1 ? 6 : 1.5)
        }
        if base > 1 {
            context.draw(
                Text("\(base)fr").font(.footnote.weight(.semibold)).foregroundColor(TabColors.muted),
                at: CGPoint(x: left - 8, y: fretY(0) + fretGap / 2),
                anchor: .trailing
            )
        }

        // Open / muted markers above the nut.
        for (string, fret) in shape.frets.enumerated() where fret <= 0 {
            context.draw(
                Text(fret < 0 ? "×" : "○").font(.headline).foregroundColor(TabColors.note),
                at: CGPoint(x: stringX(string), y: top - fretGap * 0.45),
                anchor: .center
            )
        }

        // Barre.
        if let barre = shape.barre {
            let row = barre.fret - base
            let y = fretY(row) + fretGap / 2
            let rect = CGRect(
                x: stringX(barre.fromString) - dotRadius,
                y: y - dotRadius,
                width: stringX(barre.toString) - stringX(barre.fromString) + 2 * dotRadius,
                height: 2 * dotRadius
            )
            context.fill(Path(roundedRect: rect, cornerRadius: dotRadius), with: .color(TabColors.chordText))
        }

        // Finger dots.
        for (string, fret) in shape.frets.enumerated() where fret > 0 {
            let row = fret - base
            guard row >= 0, row < 5 else { continue }
            let center = CGPoint(x: stringX(string), y: fretY(row) + fretGap / 2)
            let dot = CGRect(x: center.x - dotRadius, y: center.y - dotRadius, width: 2 * dotRadius, height: 2 * dotRadius)
            context.fill(Path(ellipseIn: dot), with: .color(TabColors.chordText))
        }
    }

    private var accessibilityText: String {
        let names = ["low E", "A", "D", "G", "B", "high E"]
        let parts = shape.frets.enumerated().map { string, fret -> String in
            switch fret {
            case ..<0: return "\(names[string]) muted"
            case 0: return "\(names[string]) open"
            default: return "\(names[string]) fret \(fret)"
            }
        }
        return "Chord diagram for \(LiveDashboardView.spoken(shape.name)): " + parts.joined(separator: ", ")
    }
}

/// The sheet shown when a chord name is tapped.
struct ChordSheet: View {
    let chordName: String

    var body: some View {
        VStack(spacing: 16) {
            Text(LiveDashboardView.pretty(chordName))
                .font(.system(size: 44, weight: .bold, design: .rounded))
            Text(LiveDashboardView.spoken(chordName).capitalized)
                .font(.subheadline)
                .foregroundStyle(TabColors.muted)
            if let shape = ChordShapes.shape(for: chordName) {
                ChordDiagramView(shape: shape)
                    .frame(maxWidth: 240)
                Text("Notes: " + shape.midiNotes.map { FastLane.noteNames[$0 % 12] }.map(LiveDashboardView.pretty).joined(separator: " "))
                    .font(.footnote.monospaced())
                    .foregroundStyle(TabColors.muted)
                Text(shape.frets.map { $0 < 0 ? "x" : String($0) }.joined(separator: " "))
                    .font(.footnote.monospaced())
                    .foregroundStyle(TabColors.muted)
                    .accessibilityLabel("Frets, low E to high E")
            } else {
                Text("No diagram for this chord yet.")
                    .foregroundStyle(TabColors.muted)
            }
        }
        .padding(24)
        .frame(maxWidth: .infinity, maxHeight: .infinity)
        .background(Color(red: 0.055, green: 0.059, blue: 0.071).ignoresSafeArea())
        .preferredColorScheme(.dark)
        .presentationDetents([.medium, .large])
    }
}

/// Wrapper so a chord name can drive `.sheet(item:)`.
struct SelectedChord: Identifiable {
    let name: String
    var id: String { name }
}

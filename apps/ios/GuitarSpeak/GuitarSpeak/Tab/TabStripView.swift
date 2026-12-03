import SwiftUI

/// The live, endless tab line: "now" sits at the right edge and everything scrolls
/// left. The visible time scales with the width, so turning the phone sideways
/// shows more. Only committed chords appear (no blips), and items keep a minimum
/// gap, so fast changes push left instead of piling up.
struct TabStripView: View {
    let notes: [LiveListener.TabNote]
    let chords: [LiveListener.Change]
    let barLineTimes: (TimeInterval, TimeInterval) -> [TimeInterval]
    let now: TimeInterval
    var pointsPerSecond: CGFloat = 48
    var minGap: CGFloat = 24
    var onSelectChord: (String) -> Void

    var body: some View {
        GeometryReader { proxy in
            let usable = max(1, proxy.size.width - TabStaffView.gutter - 8)
            let layout = makeLayout(usable: usable)
            TabStaffView(
                items: layout.items,
                positions: layout.positions,
                barXs: layout.barXs,
                markerX: usable,
                endTime: now,
                onSelectChord: onSelectChord
            )
        }
        .frame(height: TabStaffView.height)
    }

    private struct Layout {
        var items: [TabItem]
        var positions: [CGFloat]
        var barXs: [CGFloat]
    }

    private func makeLayout(usable: CGFloat) -> Layout {
        let span = TimeInterval(usable / pointsPerSecond)
        // Look a bit further back than the visible span: pushed items can come into view.
        let earliest = now - span * 2
        var items: [TabItem] = chords
            .filter { $0.at >= earliest && $0.at <= now + 0.5 }
            .map { TabItem(id: $0.id, time: $0.at, kind: .chord($0.name)) }
        items += notes
            .filter { $0.at >= earliest && $0.at <= now + 0.5 }
            .map { TabItem(id: $0.id, time: $0.at, kind: .note(string: $0.string, fret: $0.fret)) }
        items.sort { $0.time < $1.time }
        items = TabStaffView.visibleItems(items, endTime: now)

        let origin = now - span
        var positions = TabLayout.positions(for: items, origin: origin,
                                            pointsPerSecond: pointsPerSecond, minGap: minGap)
        // Keep "now" at the right edge: if pushes moved it right, slide everything left.
        let nowX = TabLayout.x(for: now, items: items, positions: positions,
                               origin: origin, pointsPerSecond: pointsPerSecond)
        let lastX = positions.last ?? 0
        let shift = max(nowX, lastX + 12) - usable
        positions = positions.map { $0 - shift }
        // Bar lines are off: with an estimated tempo they landed mid-phrase and
        // cluttered more than they helped. `barLineTimes` stays for a later opt-in.
        return Layout(items: items, positions: positions, barXs: [])
    }
}

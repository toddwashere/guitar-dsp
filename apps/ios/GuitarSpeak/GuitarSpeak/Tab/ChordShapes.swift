import Foundation

/// One way to play a chord on a standard-tuned guitar.
struct ChordShape: Sendable, Equatable {
    /// e.g. "Bm", "F#"
    let name: String
    /// Fret per string, low E → high e. -1 = muted, 0 = open.
    let frets: [Int]

    /// Lowest fret shown on a 5-fret diagram (1 = the nut is visible).
    var baseFret: Int {
        let fretted = frets.filter { $0 > 0 }
        guard let low = fretted.min(), let high = fretted.max() else { return 1 }
        return high <= 5 ? 1 : low
    }

    /// The barre fret, if one finger lies across several strings: the lowest fretted
    /// fret appears on the lowest played string and on the high e, and nothing
    /// between them is open.
    var barre: (fret: Int, fromString: Int, toString: Int)? {
        guard let first = frets.firstIndex(where: { $0 >= 0 }) else { return nil }
        let fretted = frets.filter { $0 > 0 }
        guard let low = fretted.min(), frets[first] == low, frets[5] == low else { return nil }
        guard !frets[first...5].contains(0), frets.filter({ $0 == low }).count >= 2 else { return nil }
        return (low, first, 5)
    }

    /// Sounding MIDI notes, low → high (standard tuning).
    var midiNotes: [Int] {
        frets.enumerated().compactMap { string, fret in
            fret >= 0 ? Fretboard.openStrings[string] + fret : nil
        }
    }
}

/// Common shapes for the 24 chords the fast lane detects. Open chords where a
/// common one exists, otherwise E- or A-shape barres.
enum ChordShapes {
    static let library: [String: ChordShape] = {
        let table: [(String, [Int])] = [
            ("C", [-1, 3, 2, 0, 1, 0]),   ("Cm", [-1, 3, 5, 5, 4, 3]),
            ("C#", [-1, 4, 6, 6, 6, 4]),  ("C#m", [-1, 4, 6, 6, 5, 4]),
            ("D", [-1, -1, 0, 2, 3, 2]),  ("Dm", [-1, -1, 0, 2, 3, 1]),
            ("D#", [-1, 6, 8, 8, 8, 6]),  ("D#m", [-1, 6, 8, 8, 7, 6]),
            ("E", [0, 2, 2, 1, 0, 0]),    ("Em", [0, 2, 2, 0, 0, 0]),
            ("F", [1, 3, 3, 2, 1, 1]),    ("Fm", [1, 3, 3, 1, 1, 1]),
            ("F#", [2, 4, 4, 3, 2, 2]),   ("F#m", [2, 4, 4, 2, 2, 2]),
            ("G", [3, 2, 0, 0, 0, 3]),    ("Gm", [3, 5, 5, 3, 3, 3]),
            ("G#", [4, 6, 6, 5, 4, 4]),   ("G#m", [4, 6, 6, 4, 4, 4]),
            ("A", [-1, 0, 2, 2, 2, 0]),   ("Am", [-1, 0, 2, 2, 1, 0]),
            ("A#", [-1, 1, 3, 3, 3, 1]),  ("A#m", [-1, 1, 3, 3, 2, 1]),
            ("B", [-1, 2, 4, 4, 4, 2]),   ("Bm", [-1, 2, 4, 4, 3, 2]),
        ]
        var shapes: [String: ChordShape] = [:]
        for (name, frets) in table { shapes[name] = ChordShape(name: name, frets: frets) }
        return shapes
    }()

    static func shape(for chord: String) -> ChordShape? {
        library[chord]
    }
}

/// Picks where on the neck each detected note was most likely played, the way a
/// guitarist would: stay in one 4-fret hand position, prefer nearby strings, move
/// only when a note doesn't fit. Live and one note at a time, so a placed note never
/// jumps afterwards.
struct Fretboard: Sendable {
    /// Standard tuning, low E → high e.
    static let openStrings = [40, 45, 50, 55, 59, 64]   // E2 A2 D3 G3 B3 E4
    static let maxFret = 17

    /// First fret of the current hand window (0 = open position, covering frets 1–4).
    private(set) var handFret = 0
    private var lastString: Int?

    /// String (0 = low E … 5 = high e) and fret for `midi`, or nil if it's off the neck.
    mutating func place(midi: Int) -> (string: Int, fret: Int)? {
        var best: (string: Int, fret: Int, cost: Double)?
        let windowLow = max(1, handFret)
        let windowHigh = windowLow + 3
        for string in 0..<6 {
            let fret = midi - Self.openStrings[string]
            guard fret >= 0, fret <= Self.maxFret else { continue }
            var cost = 0.0
            if fret == 0 {
                cost += handFret <= 2 ? 0 : 1.5          // open strings are free in open position
            } else {
                if fret < windowLow { cost += Double(windowLow - fret) }
                if fret > windowHigh { cost += Double(fret - windowHigh) }
            }
            if let lastString { cost += 0.3 * Double(abs(string - lastString)) }
            cost += 0.02 * Double(fret)                    // tie-break toward lower frets
            if best == nil || cost < best!.cost { best = (string, fret, cost) }
        }
        guard let choice = best else { return nil }
        if choice.fret > 0 {
            if choice.fret < windowLow { handFret = choice.fret }
            else if choice.fret > windowHigh { handFret = choice.fret - 3 }
        }
        lastString = choice.string
        return (choice.string, choice.fret)
    }

    /// After a chord, melody notes most likely stay near that chord's shape.
    mutating func follow(_ shape: ChordShape) {
        let fretted = shape.frets.filter { $0 > 0 }
        handFret = fretted.isEmpty ? 0 : (fretted.max()! <= 4 ? 0 : fretted.min()!)
    }

    mutating func reset() {
        handFret = 0
        lastString = nil
    }

    // MARK: - Whole-take fingering

    /// String and fret for every note of a finished take, chosen together so the hand
    /// stays in one position and only shifts when that saves effort (dynamic
    /// programming over every place each note can be played). Unlike `place`, it sees
    /// the notes that come next. Mirrors `best_fingering` in prototypes/fastlane_reference.py.
    ///
    /// Costs: inside a 4-fret window only the step from the last note (0.02/fret) and a
    /// little stretch from the window start (0.015/fret) count; a shift costs 1 + 0.4 per
    /// fret outside the window (40% less after a pause of 1.5 s or more), and moves the
    /// window so the new note is its bottom (shifting down) or top (shifting up). Open
    /// strings are cheap in open position and awkward higher up; a small cost for
    /// crossing strings; the first note prefers low frets; frets above 15 cost extra.
    static func bestFingering(midis: [Int], times: [Double]) -> [(string: Int, fret: Int)?] {
        struct State: Hashable { let string: Int; let fret: Int; let anchor: Int }
        var layers: [[State: (cost: Double, back: State?)]] = []
        var previous: [State: (cost: Double, back: State?)] = [:]

        for (index, midi) in midis.enumerated() {
            var current: [State: (cost: Double, back: State?)] = [:]
            let gap = index > 0 ? times[index] - times[index - 1] : 9
            for string in 0..<6 {
                let fret = midi - openStrings[string]
                guard fret >= 0, fret <= maxFret else { continue }
                let unary = 0.005 * Double(fret) + 0.1 * Double(max(0, fret - 15))
                if previous.isEmpty {
                    let state = State(string: string, fret: fret, anchor: fret)
                    current[state] = (unary + 0.05 * Double(fret), nil)   // start low
                    continue
                }
                for (from, entry) in previous {
                    var move: Double
                    var anchor = from.anchor
                    if fret == 0 {
                        move = from.anchor <= 4 ? 0.05 : 1.2
                    } else {
                        let low = from.anchor > 0 ? from.anchor : 1
                        let outside = fret < low ? low - fret : max(0, fret - (low + 3))
                        if outside == 0 {
                            move = (from.fret > 0 ? 0.02 * Double(abs(fret - from.fret)) : 0)
                                + 0.015 * Double(fret - low)
                        } else {
                            move = 1.0 + 0.4 * Double(outside)
                            if gap > 1.5 { move *= 0.6 }
                            anchor = fret < low ? fret : fret - 3
                        }
                    }
                    let cost = entry.cost + unary + move + 0.12 * Double(abs(string - from.string))
                    let state = State(string: string, fret: fret, anchor: anchor)
                    if let existing = current[state], existing.cost <= cost { continue }
                    current[state] = (cost, from)
                }
            }
            layers.append(current)
            if !current.isEmpty { previous = current }
        }

        var result = [(string: Int, fret: Int)?](repeating: nil, count: midis.count)
        var state: State?
        for index in stride(from: layers.count - 1, through: 0, by: -1) {
            let layer = layers[index]
            guard !layer.isEmpty else { continue }
            if state == nil || layer[state!] == nil {
                state = layer.min { $0.value.cost < $1.value.cost }?.key
            }
            guard let chosen = state else { continue }
            result[index] = (chosen.string, chosen.fret)
            state = layer[chosen]?.back
        }
        return result
    }
}

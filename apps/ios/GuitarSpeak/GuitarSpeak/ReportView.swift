import SwiftUI

/// Shows one `MusicReport` as a set of list sections.
struct ReportView: View {
    let report: MusicReport

    var body: some View {
        summarySection
        keySection
        rhythmSection
        instrumentSection
        paceSection
        structureSection
        rawSection
    }

    // MARK: - Sections

    private var summarySection: some View {
        Section(report.keyOnly ? "Key-only result · \(report.sourceName)" : "Result · \(report.sourceName)") {
            LabeledContent("Key", value: report.keyStatusText)
            LabeledContent("Tempo", value: report.beatsPerMinute.map { String(format: "%.1f BPM", $0) } ?? "—")
            LabeledContent("Energy (avg pace)", value: report.averagePace.map { String(format: "%.0f events/min", $0) } ?? "—")
            LabeledContent("Loudness", value: report.integratedLUFS.map { String(format: "%.1f LUFS", $0) } ?? "—")
            LabeledContent("Audio length", value: String(format: "%.1f s", report.audioSeconds))
            LabeledContent("Level boost", value: levelBoostText)
            LabeledContent("Analysis time", value: analysisTimeText)
                .fontWeight(.semibold)
        }
    }

    private var keySection: some View {
        Section("Key over time") {
            if report.keys.isEmpty {
                Text("No key detected").foregroundStyle(.secondary)
            } else {
                ForEach(report.keys) { key in
                    LabeledContent(key.name, value: Self.spanText(key.span))
                }
            }
        }
    }

    private var rhythmSection: some View {
        Section("Rhythm") {
            LabeledContent("Beats detected", value: "\(report.beatTimes.count)")
            LabeledContent("Bars detected", value: "\(report.barTimes.count)")
            if let bars = beatsPerBarText {
                LabeledContent("Beats per bar (avg)", value: bars)
            }
            LabeledContent("BPM from beat gaps", value: report.bpmFromBeatGaps.map { String(format: "%.1f", $0) } ?? "—")
            if !report.beatTimes.isEmpty {
                Text("First beats: " + report.beatTimes.prefix(12).map { String(format: "%.2f", $0) }.joined(separator: ", "))
                    .font(.caption.monospaced())
                    .foregroundStyle(.secondary)
            }
        }
    }

    private var instrumentSection: some View {
        Section("Instrument activity") {
            if report.instruments.isEmpty {
                Text("No instrument activity reported").foregroundStyle(.secondary)
            } else {
                ForEach(report.instruments) { instrument in
                    VStack(alignment: .leading, spacing: 4) {
                        HStack {
                            Text(instrument.name.capitalized)
                            Spacer()
                            Text(String(format: "avg %.0f%% · peak %.0f%% · %.1f s active",
                                        instrument.meanActivity * 100,
                                        instrument.peakActivity * 100,
                                        instrument.activeSeconds))
                                .font(.caption)
                                .foregroundStyle(.secondary)
                        }
                        ProgressView(value: min(1, max(0, instrument.meanActivity)))
                    }
                }
            }
        }
    }

    private var paceSection: some View {
        Section("Pace (energy) over time") {
            if report.pace.isEmpty {
                Text("No pace reported").foregroundStyle(.secondary)
            } else {
                ForEach(report.pace.prefix(20)) { pace in
                    LabeledContent(Self.spanText(pace.span), value: String(format: "%.0f /min", pace.eventsPerMinute))
                }
            }
        }
    }

    private var structureSection: some View {
        Section("Structure") {
            LabeledContent("Sections", value: "\(report.sections.count)")
            LabeledContent("Segments", value: "\(report.segments.count)")
            LabeledContent("Phrases", value: "\(report.phrases.count)")
            if !report.phrases.isEmpty {
                Text("Phrases: " + report.phrases.prefix(16).map { Self.spanText($0) }.joined(separator: " · "))
                    .font(.caption.monospaced())
                    .foregroundStyle(.secondary)
            }
        }
    }

    private var rawSection: some View {
        Section("Raw output") {
            if let json = report.rawJSON {
                ShareLink(item: json, preview: SharePreview("Music Understanding result.json")) {
                    Label("Share raw JSON (AirDrop it to the Mac)", systemImage: "square.and.arrow.up")
                }
                ShareLink(item: report.shareableSummary) {
                    Label("Share text summary", systemImage: "text.alignleft")
                }
                DisclosureGroup("Show JSON") {
                    Text(json.count > 6_000 ? String(json.prefix(6_000)) + "\n…" : json)
                        .font(.caption2.monospaced())
                        .textSelection(.enabled)
                }
            } else {
                Text("No raw output").foregroundStyle(.secondary)
            }
        }
    }

    // MARK: - Formatting

    private var levelBoostText: String {
        guard let gain = report.appliedGainDB else { return "off" }
        let peak = report.originalPeakDB.map { String(format: " (original peak %.1f dB)", $0) } ?? ""
        return String(format: "+%.1f dB", gain) + peak
    }

    private var analysisTimeText: String {
        var text = String(format: "%.2f s", report.analysisSeconds)
        if let speed = report.speedFactor {
            text += String(format: " (%.1f× real time)", speed)
        }
        return text
    }

    private var beatsPerBarText: String? {
        guard report.barTimes.count >= 2, !report.beatTimes.isEmpty else { return nil }
        let bars = Double(report.barTimes.count)
        return String(format: "%.1f", Double(report.beatTimes.count) / bars)
    }

    static func spanText(_ span: TimeSpan) -> String {
        String(format: "%.1f–%.1f s", span.start, span.end)
    }
}

extension MusicReport {
    /// Key line that separates "framework returned nothing" from "returned no key".
    var keyStatusText: String {
        switch keyStatus {
        case .found: return dominantKey ?? "—"
        case .noneFound: return "none found (empty result)"
        case .notReturned: return "not returned by the framework"
        case .notRequested: return "not requested"
        }
    }

    /// One line for the history list.
    var oneLineSummary: String {
        let mode = keyOnly ? "key only · " : ""
        let bpm = beatsPerMinute.map { String(format: "%.0f BPM", $0) } ?? "no BPM"
        let boost = appliedGainDB.map { String(format: " · +%.0f dB", $0) } ?? ""
        return mode + keyStatusText + " · " + bpm + String(format: " · %.1f s audio in %.2f s", audioSeconds, analysisSeconds) + boost
    }

    /// Plain-text summary to paste back into the chat.
    var shareableSummary: String {
        var lines: [String] = []
        lines.append("Guitar Speech M0 — \(sourceName)" + (keyOnly ? " [key only]" : ""))
        lines.append(String(format: "Audio %.1f s · analysis %.2f s", audioSeconds, analysisSeconds)
                     + " · boost " + (appliedGainDB.map { String(format: "+%.1f dB", $0) } ?? "off")
                     + (originalPeakDB.map { String(format: " (orig peak %.1f dB)", $0) } ?? ""))
        lines.append("Key: " + keyStatusText + " | spans: " + keys.map { "\($0.name) \(ReportView.spanText($0.span))" }.joined(separator: "; "))
        lines.append("BPM: " + (beatsPerMinute.map { String(format: "%.1f", $0) } ?? "—")
                     + " | from gaps: " + (bpmFromBeatGaps.map { String(format: "%.1f", $0) } ?? "—")
                     + " | beats \(beatTimes.count), bars \(barTimes.count)")
        lines.append("Pace avg: " + (averagePace.map { String(format: "%.0f", $0) } ?? "—"))
        lines.append("Instruments: " + instruments.map { String(format: "%@ avg %.2f peak %.2f active %.1fs", $0.name, $0.meanActivity, $0.peakActivity, $0.activeSeconds) }.joined(separator: "; "))
        lines.append("Loudness: integrated " + (integratedLUFS.map { String(format: "%.1f LUFS", $0) } ?? "—")
                     + ", loudest momentary " + (loudestMomentaryLUFS.map { String(format: "%.1f", $0) } ?? "—")
                     + ", peak " + (peakDB.map { String(format: "%.1f dB", $0) } ?? "—"))
        lines.append("Structure: \(sections.count) sections, \(segments.count) segments, \(phrases.count) phrases")
        return lines.joined(separator: "\n")
    }
}

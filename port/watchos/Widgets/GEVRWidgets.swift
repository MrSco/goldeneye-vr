// GoldenEye VR's complications (docs/apple-watch.md): Bond's arcs on any watch
// face and in the Smart Stack. In a game they are your health and armor; out of
// one, your Move ring and the watch's battery, as on the app's watch face.
// They read the snapshot the app keeps (Shared/Snapshot.swift); the battery
// they read themselves, so it is right with the app closed.
import SwiftUI
import WatchKit
import WidgetKit

struct BondEntry: TimelineEntry {
    let date: Date
    let snap: Snapshot
}

struct BondProvider: TimelineProvider {
    func placeholder(in context: Context) -> BondEntry {
        var s = Snapshot()
        s.move = 0.62
        s.battery = 0.8
        s.heartRate = 72
        return BondEntry(date: .now, snap: s)
    }

    func getSnapshot(in context: Context, completion: @escaping (BondEntry) -> Void) {
        completion(context.isPreview ? placeholder(in: context) : entry())
    }

    func getTimeline(in context: Context, completion: @escaping (Timeline<BondEntry>) -> Void) {
        // the app reloads them when a game starts or ends and, while it runs, when
        // the battery's percent changes; else every 15 minutes
        completion(Timeline(entries: [entry()], policy: .after(.now.addingTimeInterval(15 * 60))))
    }

    private func entry() -> BondEntry {
        var s = Snapshot.load()
        WKInterfaceDevice.current().isBatteryMonitoringEnabled = true
        let battery = WKInterfaceDevice.current().batteryLevel
        if battery >= 0 { s.battery = Double(battery) }
        return BondEntry(date: .now, snap: s)
    }
}

/// round: the two arcs round the middle, a heart rate or the kills in it
struct BondCircular: View {
    let snap: Snapshot
    var body: some View {
        ZStack {
            AccessoryWidgetBackground()
            BondArc(side: -1, value: snap.leftArc, count: 12, span: 140, thickness: 0.18)
                .widgetAccentable()
            BondArc(side: 1, value: snap.rightArc, count: 12, span: 140, thickness: 0.18)
            VStack(spacing: -1) {
                if snap.liveInGame {
                    Text("\(snap.kills)").font(.system(size: 17, weight: .bold, design: .rounded))
                    Text("KILLS").font(.system(size: 7, weight: .heavy, design: .monospaced))
                } else {
                    Text("007").font(.system(size: 14, weight: .black, design: .monospaced))
                    Text("\(percent(snap.rightArc))%").font(.system(size: 9, weight: .semibold, design: .rounded))
                }
            }
        }
    }
}

/// a face's corner: one arc as a gauge
struct BondCorner: View {
    let snap: Snapshot
    var body: some View {
        Text(snap.liveInGame ? "\(Int(snap.health * 100))" : "007")
            .font(.system(size: 18, weight: .bold, design: .rounded))
            .widgetCurvesContent()
            .widgetLabel {
                Gauge(value: snap.leftArc) {
                    Text(snap.liveInGame ? "HEALTH" : "MOVE")
                }
                .tint(Gradient(colors: [BondPalette.health, BondPalette.healthHot]))
            }
    }
}

/// a long slot (Modular, the Smart Stack): both arcs as bars, and the game's word
struct BondRectangular: View {
    let snap: Snapshot
    var body: some View {
        VStack(alignment: .leading, spacing: 3) {
            HStack {
                Text("GOLDENEYE VR").font(.system(size: 12, weight: .heavy, design: .monospaced))
                    .widgetAccentable()
                Spacer()
                Text(snap.liveInGame ? snap.modeTitle.uppercased() : "STANDBY")
                    .font(.system(size: 10, weight: .bold, design: .monospaced))
                    .foregroundStyle(.secondary)
            }
            bar(snap.liveInGame ? "HEALTH" : "MOVE", snap.leftArc, BondPalette.health)
            bar(snap.liveInGame ? "ARMOR" : "BATT", snap.rightArc, BondPalette.armor)
            if snap.liveInGame, !snap.weapon.isEmpty {
                Text("\(snap.weapon.uppercased())  \(snap.ammo)")
                    .font(.system(size: 10, design: .monospaced))
                    .lineLimit(1)
            }
        }
    }

    private func bar(_ label: String, _ value: Double, _ tint: Color) -> some View {
        HStack(spacing: 4) {
            Text(label).font(.system(size: 9, weight: .bold, design: .monospaced)).frame(width: 44, alignment: .leading)
            Gauge(value: min(max(value, 0), 1)) { EmptyView() }
                .gaugeStyle(.accessoryLinearCapacity)
                .tint(tint)
            Text("\(percent(value))%").font(.system(size: 9, weight: .semibold).monospacedDigit())
                .frame(width: 30, alignment: .trailing)
        }
    }
}

/// one line over the time
struct BondInline: View {
    let snap: Snapshot
    var body: some View {
        if snap.liveInGame {
            Text("007 ♥\(percent(snap.health)) ⛨\(percent(snap.armor))")
        } else {
            Text("007 · Move \(percent(snap.move))%")
        }
    }
}

struct BondWidgetView: View {
    @Environment(\.widgetFamily) private var family
    let entry: BondEntry

    var body: some View {
        switch family {
        case .accessoryCircular: BondCircular(snap: entry.snap)
        case .accessoryCorner: BondCorner(snap: entry.snap)
        case .accessoryInline: BondInline(snap: entry.snap)
        default: BondRectangular(snap: entry.snap)
        }
    }
}

struct BondWidget: Widget {
    var body: some WidgetConfiguration {
        StaticConfiguration(kind: "BondWatch", provider: BondProvider()) { entry in
            BondWidgetView(entry: entry)
                .containerBackground(for: .widget) { Color.black }
        }
        .configurationDisplayName("Bond's Watch")
        .description("Health and armor in a game; your Move ring and the battery otherwise.")
        .supportedFamilies([.accessoryCircular, .accessoryCorner, .accessoryRectangular, .accessoryInline])
    }
}

@main
struct GEVRWidgets: WidgetBundle {
    var body: some Widget {
        BondWidget()
    }
}

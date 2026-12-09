// Bond's watch: the first page, and the closest watchOS lets an app come to a
// watch face (docs/apple-watch.md). An LCD clock between GoldenEye's two arcs,
// laid out after the designer's face (2026-12-06). In a game the arcs are your
// health and armor and the LCD is the game's clock; outside one, "health" is
// your Move ring, "armor" the watch's battery and the LCD the time. watchOS's
// own clock is hidden on this page (RootView's _statusBarHidden), so the face
// holds its own readings, picked on the Settings page (FaceReadings.swift): a
// row of up to three above the LCD and one below it, inside the arcs, a small
// pair between the arcs' top ends and one between their bottom ends, the line
// over the LCD (the status or a crosshair) and the line along the top (the
// next calendar event) over the arrow to the next page. With the game's workout running it stays up, dimmed,
// when the wrist goes down (Always On). A touch on the middle (the clock, or
// the weapon under it) or a double tap presses Bond's watch in the game, to
// pause and go on; a long press opens Settings. Only a real game changes the
// face: with the demo on (DemoData) it stays the watch, the demo on the other
// pages (owner 2026-12-06). The speaker in the bottom right corner is the
// watch theme (WatchMusic): its mute in a game, play and stop outside one.
import SwiftUI
import WatchKit

struct BondFaceView: View {
    @EnvironmentObject var link: CompanionLink
    @EnvironmentObject var workout: WorkoutManager
    @EnvironmentObject var settings: WatchSettings
    @Environment(\.isLuminanceReduced) private var dim
    @ObservedObject private var events = NextEvent.shared
    var openSettings: () -> Void = {}
    /// a reading's page (the heart rate, objectives, the match)
    var openPage: (Page) -> Void = { _ in }

    var body: some View {
        TimelineView(.periodic(from: .now, by: dim ? 60 : 1)) { context in
            GeometryReader { geo in
                let w = geo.size.width, h = geo.size.height
                ZStack {
                    arcs(w: w, h: h)
                    header(w: w, h: h)
                        .position(x: w * 0.5, y: h * 0.3)
                    Button { link.pressWatchButton() } label: { clock(context.date, h: h) }
                        .buttonStyle(.plain)
                        .modifier(DoubleTapPresses())
                        .disabled(!link.liveGame)
                        .position(x: w * 0.5, y: h * 0.435)
                    underClock(context.date, w: w, h: h)
                        .position(x: w * 0.5, y: h * 0.595)
                    readings(context.date, w: w, h: h)
                    if link.musicButton { musicWedge(w: w, h: h) }
                }
                .frame(width: w, height: h)
            }
        }
        .background(settings.faceFill)
        .ignoresSafeArea()
        .contentShape(Rectangle())
        .simultaneousGesture(LongPressGesture(minimumDuration: 0.6).onEnded { _ in openSettings() })
    }

    // ---- the arcs ----

    private var leftValue: Double { link.liveGame ? link.state.health : min(workout.moveProgress, 1) }
    private var rightValue: Double { link.liveGame ? link.state.armor : Double(max(0, WKInterfaceDevice.current().batteryLevel)) }

    private func arcs(w: CGFloat, h: CGFloat) -> some View {
        // drawn in a square the width of the screen, then stretched to its height:
        // the arcs follow the tall display's sides
        ZStack {
            BondArc(side: -1, value: leftValue, dim: dim, span: 120, thickness: 0.085)
            BondArc(side: 1, value: rightValue, dim: dim, span: 120, thickness: 0.085)
        }
        .frame(width: w * 0.97, height: w * 0.97)
        .scaleEffect(x: 1, y: h / w * 0.97)
        .frame(width: w, height: h)
    }

    // ---- the watch theme's speaker ----

    /// The bottom right corner, outside the armor arc: a wedge from the arc to
    /// the screen's curve, the speaker in its middle (owner 2026-12-08: by the
    /// status line it was too small and crowded). In a game it mutes the theme
    /// and back; outside one it plays and stops it.
    private func musicWedge(w: CGFloat, h: CGFloat) -> some View {
        let wedge = CornerWedge(from: 24, to: 56)
        return Button { link.toggleMusic() } label: {
            ZStack {
                wedge.fill(BondPalette.gameWatch ? Color.black.opacity(0.3) : BondPalette.lcd.opacity(0.14))
                wedge.edge.stroke(BondPalette.lcd.opacity(0.5), lineWidth: 1.5)
                Image(systemName: link.musicOn ? "speaker.wave.2.fill" : "speaker.slash.fill")
                    .font(.system(size: h * 0.058, weight: .semibold))
                    .foregroundStyle(BondPalette.lcd)
                    .position(x: w * 0.88, y: h * 0.873)
            }
            .frame(width: w, height: h)
            .contentShape(wedge)
        }
        .buttonStyle(.plain)
        .opacity(dim ? 0.5 : 1)
    }

    // ---- the middle ----

    /// over the LCD: the status, a crosshair, or nothing (Settings)
    @ViewBuilder
    private func header(w: CGFloat, h: CGFloat) -> some View {
        switch settings.header(inGame: link.liveGame) {
        case .status:
            statusText(w: w, h: h).frame(width: w * 0.72)
        case .crosshair:
            divider(symbol: "scope", w: w, h: h)
        case .none:
            EmptyView()
        }
    }

    private func statusText(w: CGFloat, h: CGFloat) -> some View {
        Text(statusLine)
            .gameFont(h * 0.05, .bold)
            .tracking(1)
            .foregroundStyle(BondPalette.lcd.opacity(dim ? 0.5 : 0.9))
            .lineLimit(1)
            .minimumScaleFactor(0.5)
    }

    /// a thin line with a symbol in its middle (the crosshair, the arrow down)
    private func divider(symbol: String, w: CGFloat, h: CGFloat) -> some View {
        HStack(spacing: w * 0.025) {
            Rectangle().fill(BondPalette.lcd.opacity(0.45)).frame(height: 1)
            GameSymbol(symbol: symbol, size: h * 0.05, weight: .light)
                .foregroundStyle(BondPalette.lcd.opacity(0.9))
            Rectangle().fill(BondPalette.lcd.opacity(0.45)).frame(height: 1)
        }
        .frame(width: w * 0.5)
        .opacity(dim ? 0.5 : 1)
    }

    private var statusLine: String {
        if link.liveGame {
            if link.state.dead { return "K.I.A." }
            // the stage's name ("DAM"), the mode's while there is none; a spectator says so
            let name = link.state.mode == .spectating || link.state.stageName.isEmpty
                ? link.state.mode.title : link.state.stageName
            return name.uppercased() + (link.state.paused ? " · PAUSED" : "")
        }
        // what stands between you and a game, when something does; else the last mission
        if link.connected { return "GAME READY" }   // a game at its menus is talking to the watch
        if workout.running { return link.phoneReachable ? "PHONE READY" : "NO PHONE" }   // the relay's way
        return link.lastMission?.line ?? "GOLDENEYE VR"
    }

    /// under the LCD: the date; in a game what its clock counts and the weapon
    private func underClock(_ date: Date, w: CGFloat, h: CGFloat) -> some View {
        VStack(spacing: h * 0.012) {
            if !link.liveGame {
                Text(dateText(date))
                    .gameFont(h * 0.06, .semibold)
                    .tracking(3)
                    .foregroundStyle(BondPalette.lcd.opacity(dim ? 0.45 : 0.85))
            } else {
                if link.state.clockCountsDown {
                    Text("TIME LEFT")
                        .gameFont(h * 0.04, .semibold)
                        .tracking(2)
                        .foregroundStyle(BondPalette.lcd.opacity(dim ? 0.45 : 0.75))
                }
                // dimmed too, as the rest of the face stays (owner 2026-12-08)
                if let hand = link.state.hands.first {
                    // the middle pauses and goes on, as the clock does: the weapon's
                    // page is a swipe away (owner 2026-12-06: a touch here jumped
                    // to the Weapons page mid-game)
                    Button { link.pressWatchButton() } label: {
                        VStack(spacing: h * 0.012) {
                            // the counts either side of the game's ammo icon, as its status page has them
                            HStack(spacing: h * 0.012) {
                                Text(hand.weapon.uppercased())
                                    .minimumScaleFactor(0.5)
                                    .padding(.trailing, h * 0.02)
                                if let m = hand.magazine { Text("\(m)") }
                                if hand.magazine != nil || hand.spare != nil {
                                    AmmoIcon(weapon: link.state.handItems.first ?? 0,
                                             slash: hand.magazine != nil && hand.spare != nil, height: h * 0.055)
                                }
                                if let s = hand.spare { Text("\(s)") }
                            }
                            .gameFont(h * 0.05, .medium)
                            .foregroundStyle(BondPalette.lcd.opacity(0.85))
                            .lineLimit(1)
                            // the magazine, as the game's ammo counter shows it
                            if let size = hand.magazineSize, let loaded = hand.magazine {
                                AmmoBar(loaded: loaded, size: size,
                                        color: loaded == 0 ? BondPalette.health : BondPalette.lcd)
                                    .frame(width: w * 0.5, height: h * 0.014)
                            }
                        }
                        .contentShape(Rectangle())
                    }
                    .buttonStyle(.plain)
                    .opacity(dim ? 0.55 : 1)
                }
            }
        }
        .frame(width: w * 0.7)
    }

    /// "SUN • DEC 6"
    private func dateText(_ date: Date) -> String {
        let day = DateFormatter(), month = DateFormatter()
        day.setLocalizedDateFormatFromTemplate("EEE")
        month.setLocalizedDateFormatFromTemplate("MMMd")
        return (day.string(from: date) + " • " + month.string(from: date)).uppercased()
    }

    private func clock(_ date: Date, h: CGFloat) -> some View {
        let (hm, sec) = link.liveGame ? gameDigits : timeDigits(date)
        return HStack(alignment: .bottom, spacing: h * 0.02) {
            SevenSegmentText(text: hm, height: h * 0.2)
                .opacity(dim ? 0.6 : 1)
            if let sec, !dim {
                SevenSegmentText(text: sec, height: h * 0.085)
                    .padding(.bottom, h * 0.004)
            }
        }
    }

    /// The game's clock: m:ss, or h:mm with the seconds small past the hour
    private var gameDigits: (String, String?) {
        let s = max(0, link.state.clockSeconds)
        if s >= 3600 { return (String(format: "%d:%02d", s / 3600, (s / 60) % 60), String(format: "%02d", s % 60)) }
        return (String(format: "%d:%02d", s / 60, s % 60), nil)
    }

    private func timeDigits(_ date: Date) -> (String, String?) {
        let parts = Calendar.current.dateComponents([.hour, .minute, .second], from: date)
        let hour24 = parts.hour ?? 0
        let twelve = !DateFormatter.dateFormat(fromTemplate: "j", options: 0, locale: .current)!.contains("H")
        let hour = twelve ? (hour24 % 12 == 0 ? 12 : hour24 % 12) : hour24
        let hm = String(format: twelve ? "%2d:%02d" : "%02d:%02d", hour, parts.minute ?? 0)
        return (hm, String(format: "%02d", parts.second ?? 0))
    }

    // ---- the readings a face's complications would hold: a row above the LCD
    // and one below it inside the arcs, a small pair between the arcs' top ends
    // and one between their bottom ends, and the line over the arrow to the
    // next page. A touch on one opens its page where it has one.

    /// The small pairs. They sat in the screen's corners, where the curve cut
    /// STAND's S and a long value crowded the arcs' ends (owner, 2026-12-06);
    /// the gaps between the arcs' ends are roomier. The arcs' tips are
    /// 0.26-0.28 of the width in and 0.09-0.13 of the height from the top and
    /// the bottom (arcs(): a 120-degree span on a 0.97-wide circle stretched to
    /// the height), so a reading 0.13 wide centred 0.385 in clears them, and the
    /// Ultra 3's curve (the simulator's framebuffer mask) starts 0.34 in along
    /// the top and bottom edges. A long value (1,234 kcal, 12:57) shrinks to
    /// that width.
    private static let pairs: [FaceSlot: (x: CGFloat, y: CGFloat)] = [
        .topLeft: (0.385, 0.135), .topRight: (0.615, 0.135),
        .bottomLeft: (0.385, 0.835), .bottomRight: (0.615, 0.835),
    ]

    private func readings(_ date: Date, w: CGFloat, h: CGFloat) -> some View {
        ZStack {
            ForEach(FaceSlot.allCases.filter(\.corner)) { slot in
                if let r = info(settings.reading(slot, inGame: link.liveGame), date), let at = Self.pairs[slot] {
                    tappable(small(r, h: h).modifier(FitWidth(width: w * 0.13)), r.page)
                        .position(x: w * at.x, y: h * at.y)
                }
            }
            // between the arcs: the top row low enough that they have curved away
            row(FaceSlot.topRow, labels: false, date, width: w * 0.54, h: h)
                .position(x: w * 0.5, y: h * 0.238)
            // in a game the lower row says what its numbers are (the designer's
            // face), and its labels lift it a little over a bottom pair
            row(FaceSlot.bottomRow, labels: link.liveGame, date, width: w * 0.6, h: h)
                .position(x: w * 0.5, y: h * (link.liveGame && bottomPair ? 0.718 : 0.74))
            // the top line, over the arcs' ends, the screen's whole width there
            // (the pages' strip has the bottom, as the game watch's tabs do)
            if let line = topLine(date) {
                Text(line)
                    .gameFont(h * 0.04, .medium)
                    .foregroundStyle(BondPalette.lcd.opacity(dim ? 0.45 : 0.75))
                    .lineLimit(1)
                    .minimumScaleFactor(0.6)
                    .frame(width: w * 0.62)
                    .position(x: w * 0.5, y: h * 0.058)
            }
        }
        .opacity(dim ? 0.55 : 1)
    }

    private var bottomPair: Bool {
        [FaceSlot.bottomLeft, .bottomRight].contains { settings.reading($0, inGame: link.liveGame) != .none }
    }

    /// up to three readings side by side, a thin line between each two; a row
    /// wider than the gap between the arcs shrinks whole, never cuts a value
    private func row(_ slots: [FaceSlot], labels: Bool, _ date: Date, width: CGFloat, h: CGFloat) -> some View {
        let items = slots.compactMap { info(settings.reading($0, inGame: link.liveGame), date) }
        return HStack(spacing: h * 0.025) {
            ForEach(Array(items.enumerated()), id: \.offset) { i, r in
                if i > 0 {
                    Rectangle().fill(BondPalette.lcd.opacity(0.35)).frame(width: 1, height: h * (labels ? 0.09 : 0.055))
                }
                tappable(inline(r, label: labels, h: h), r.page)
            }
        }
        .modifier(FitWidth(width: width))
    }

    /// a reading in a row: its symbol and value, and in the lower row in a game its label under them
    private func inline(_ r: ReadingInfo, label: Bool, h: CGFloat) -> some View {
        VStack(spacing: 0) {
            HStack(spacing: h * 0.008) {
                if let weapon = r.ammoOf, let hand = link.state.hands.first,
                   link.models[ItemModel.ammoIcon(weapon)]?.picture != nil {
                    // the game's ammo icon between the counts, as its status page has them
                    if let m = hand.magazine { Text("\(m)") }
                    AmmoIcon(weapon: weapon, height: h * 0.062)
                    if let s = hand.spare { Text("\(s)") }
                } else {
                    // the Ammo reading with no counts (unarmed, or the gun's icon not here
                    // yet): the game's bullet still, the held gun's or the PP7's
                    let icon = r.iconOf.flatMap { held in
                        [held, ItemModel.pp7].first { link.models[ItemModel.ammoIcon($0)]?.picture != nil } }
                    Group {
                        if let icon {
                            AmmoIcon(weapon: icon, slash: false, height: h * 0.062)
                        } else {
                            GameSymbol(symbol: r.symbol, size: h * 0.048)
                                .foregroundStyle(r.tint)
                        }
                    }
                    .onAppear {
                        if let held = r.iconOf {
                            for weapon in Set([held, ItemModel.pp7]) { link.wantModel(ItemModel.ammoIcon(weapon)) }
                        }
                    }
                    Text(r.value)
                }
            }
            .gameFont(h * 0.062, .semibold, design: .rounded, digits: true)
            .foregroundStyle(r.valueTint ?? .white)
            if label {
                Text(r.label)
                    .gameFont(h * 0.034, .bold)
                    .tracking(1.5)
                    .foregroundStyle(BondPalette.lcd.opacity(0.75))
            }
        }
        .lineLimit(1)
        .fixedSize()
    }

    private func topLine(_ date: Date) -> String? {
        switch settings.line(inGame: link.liveGame) {
        case .none: return nil
        case .event: return events.line.isEmpty ? nil : events.line
        case .date:
            let f = DateFormatter()
            f.setLocalizedDateFormatFromTemplate("EEE d MMM")
            return f.string(from: date).uppercased()
        }
    }

    struct ReadingInfo {
        var symbol: String, value: String, label: String, tint: Color
        var page: Page? = nil
        var valueTint: Color? = nil     // white unless it says something (the phone off)
        var ammoOf: Int? = nil          // the Ammo reading: the weapon whose ammo icon goes between the counts
        var iconOf: Int? = nil          // the Ammo reading: the gun whose ammo icon stands in for the symbol
    }

    /// what a reading shows now; nothing for a game's reading outside one
    private func info(_ r: Reading, _ date: Date) -> ReadingInfo? {
        if r.gameOnly && !link.liveGame { return nil }
        let s = link.state
        switch r {
        case .none: return nil
        case .heart: return ReadingInfo(symbol: "heart.fill", value: heartText, label: "BPM", tint: BondPalette.health, page: .heart)
        case .battery: return ReadingInfo(symbol: batterySymbol, value: "\(batteryPercent)%", label: "BATT", tint: BondPalette.armorHot)
        case .move:
            return ReadingInfo(symbol: "flame.fill", value: "\(Int((workout.moveProgress * 100).rounded()))%", label: "MOVE",
                               tint: BondPalette.healthHot)
        case .exercise: return ReadingInfo(symbol: "figure.run", value: "\(workout.exerciseMinutes)m", label: "EXER", tint: BondPalette.armor)
        case .stand: return ReadingInfo(symbol: "figure.stand", value: "\(workout.standHours)", label: "STAND", tint: BondPalette.armor)
        case .steps: return ReadingInfo(symbol: "shoeprints.fill", value: stepsText, label: "STEPS", tint: BondPalette.armor)
        case .kcal: return ReadingInfo(symbol: "bolt.heart.fill", value: "\(workout.activeCalories)", label: "KCAL", tint: BondPalette.healthHot)
        case .time:
            let (hm, half) = shortTime(date)
            return ReadingInfo(symbol: "clock", value: hm, label: half, tint: BondPalette.lcd)
        case .date:
            let f = DateFormatter()
            f.setLocalizedDateFormatFromTemplate("EEE")
            return ReadingInfo(symbol: "calendar", value: "\(Calendar.current.component(.day, from: date))",
                               label: f.string(from: date).uppercased(), tint: BondPalette.lcd)
        case .phone:
            return link.phoneReachable
                ? ReadingInfo(symbol: "iphone", value: "ON", label: "PHONE", tint: BondPalette.lcd)
                : ReadingInfo(symbol: "iphone.slash", value: "OFF", label: "PHONE", tint: BondPalette.health,
                              valueTint: .white.opacity(0.6))
        case .ammo:
            let text = s.hands.first.map(ammoText) ?? ""
            return ReadingInfo(symbol: "circle.grid.cross.fill", value: text.isEmpty ? "--" : text, label: "AMMO",
                               tint: BondPalette.armorHot, page: .weapon,
                               ammoOf: text.isEmpty ? nil : s.handItems.first,
                               iconOf: text.isEmpty ? ItemModel.pp7 : s.handItems.first ?? ItemModel.pp7)
        case .kills: return ReadingInfo(symbol: "scope", value: "\(s.kills)", label: "KILLS", tint: BondPalette.healthHot, page: .match)
        case .deaths: return ReadingInfo(symbol: "xmark.circle", value: "\(s.deaths)", label: "DEATHS", tint: BondPalette.health, page: .match)
        case .score:
            if showsObjectives {
                return ReadingInfo(symbol: "checklist", value: "\(s.objectivesDone.nonzeroBitCount)/\(s.objectiveCount)", label: "OBJ",
                                   tint: BondPalette.armor, page: .objectives)
            }
            return ReadingInfo(symbol: "star.fill", value: "\(s.points)", label: "POINTS", tint: BondPalette.armor, page: .match)
        }
    }

    /// "3:42" with "PM" under it, or "15:42" with "TIME"
    private func shortTime(_ date: Date) -> (String, String) {
        let parts = Calendar.current.dateComponents([.hour, .minute], from: date)
        let hour24 = parts.hour ?? 0
        let twelve = !DateFormatter.dateFormat(fromTemplate: "j", options: 0, locale: .current)!.contains("H")
        guard twelve else { return (String(format: "%02d:%02d", hour24, parts.minute ?? 0), "TIME") }
        let hour = hour24 % 12 == 0 ? 12 : hour24 % 12
        return (String(format: "%d:%02d", hour, parts.minute ?? 0), hour24 < 12 ? "AM" : "PM")
    }

    private var stepsText: String {
        let n = workout.steps
        return n >= 10_000 ? String(format: "%.1fK", Double(n) / 1000) : "\(n)"
    }

    /// a reading of a small pair: the value over its label
    private func small(_ r: ReadingInfo, h: CGFloat) -> some View {
        VStack(spacing: 0) {
            Text(r.value)
                .gameFont(h * 0.045, .semibold, design: .rounded, digits: true)
                .foregroundStyle(.white.opacity(0.85))
            Text(r.label)
                .gameFont(h * 0.026, .bold)
                .foregroundStyle(BondPalette.lcd.opacity(0.55))
        }
        .lineLimit(1)
        .fixedSize()
    }

    @ViewBuilder
    private func tappable(_ reading: some View, _ page: Page?) -> some View {
        if let page {
            // the whole reading, not only its text
            Button { openPage(page) } label: { reading.contentShape(Rectangle()) }.buttonStyle(.plain)
        } else {
            reading
        }
    }

    /// the workout's live heart rate, else the newest the watch measured by itself
    private var heartText: String {
        let bpm = workout.heartRate > 0 ? workout.heartRate : workout.lastHeartRate
        return bpm > 0 ? "\(bpm)" : "--"
    }
    private var batteryPercent: Int { percent(Double(max(0, WKInterfaceDevice.current().batteryLevel))) }
    private var batterySymbol: String {
        let p = batteryPercent
        return p > 87 ? "battery.100" : p > 62 ? "battery.75" : p > 37 ? "battery.50" : p > 12 ? "battery.25" : "battery.0"
    }

    /// a mission's objectives; else the points
    private var showsObjectives: Bool {
        (link.state.mode == .solo || link.state.mode == .coop) && link.state.objectiveCount > 0
    }
}

/// The bottom right corner of the face outside the armor arc, between two
/// angles below 3 o'clock: its inner edge follows the arc a little out from it
/// (BondFaceView.arcs: a circle 0.97 of the width stretched to 0.97 of the
/// height), its ends run out from the face's middle, and the rest is the
/// screen's own corner, which the display's curve cuts (the shape stops at the
/// face's frame: the next page is beside it).
struct CornerWedge: Shape {
    var from: Double             // degrees below 3 o'clock
    var to: Double
    var gap: CGFloat = 0.03      // of the arc's radius, between the arc and the wedge

    private func ray(_ degrees: Double, in r: CGRect) -> (inner: CGPoint, edge: CGPoint) {
        let a = degrees * .pi / 180
        let rx = r.width * 0.485, ry = r.height * 0.4705
        let dx = rx * CGFloat(cos(a)), dy = ry * CGFloat(sin(a))
        let k = min(r.width / 2 / dx, r.height / 2 / dy)   // out to the frame's side or its bottom
        return (CGPoint(x: r.midX + dx * (1 + gap), y: r.midY + dy * (1 + gap)),
                CGPoint(x: r.midX + dx * k, y: r.midY + dy * k))
    }

    private func innerEdge(in r: CGRect, _ p: inout Path) {
        let n = 16
        for i in 0...n { p.addLine(to: ray(from + (to - from) * Double(i) / Double(n), in: r).inner) }
    }

    func path(in r: CGRect) -> Path {
        var p = Path()
        let start = ray(from, in: r), end = ray(to, in: r)
        p.move(to: start.edge)
        innerEdge(in: r, &p)
        p.addLine(to: end.edge)
        p.addLine(to: CGPoint(x: r.maxX, y: r.maxY))
        p.closeSubpath()
        return p
    }

    /// the edge drawn: the ends and the curve along the arc (the screen's corner draws the rest)
    var edge: WedgeEdge { WedgeEdge(wedge: self) }

    func edgePath(in r: CGRect) -> Path {
        var p = Path()
        let start = ray(from, in: r), end = ray(to, in: r)
        p.move(to: start.edge)
        innerEdge(in: r, &p)
        p.addLine(to: end.edge)
        return p
    }
}

struct WedgeEdge: Shape {
    var wedge: CornerWedge
    func path(in r: CGRect) -> Path { wedge.edgePath(in: r) }
}

/// Lays its content out at its own size, then scales it down (never up) to fit
/// the width: a row of readings shrinks whole instead of cutting a value short.
struct FitWidth: ViewModifier {
    var width: CGFloat
    @State private var natural: CGFloat = 0

    func body(content: Content) -> some View {
        content
            .fixedSize()
            .background(GeometryReader { g in
                Color.clear
                    .onAppear { natural = g.size.width }
                    .onChange(of: g.size.width) { _, now in natural = now }
            })
            .scaleEffect(natural > width ? width / natural : 1)
            .frame(width: width)
    }
}

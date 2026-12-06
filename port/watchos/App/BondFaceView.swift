// Bond's watch: the first page, and the closest watchOS lets an app come to a
// watch face (docs/apple-watch.md). An LCD clock between GoldenEye's two arcs.
// In a game the arcs are your health and armor and the LCD is the game's clock;
// outside one, "health" is your Move ring, "armor" the watch's battery and the
// LCD the time. watchOS's own clock is hidden on this page (HidesSystemClock), so the
// face holds eight readings of its own, picked on the Settings page
// (FaceReadings.swift): four inside the arcs, four small in the corners, and a
// line along the bottom. With the game's workout running it stays up, dimmed,
// when the wrist goes down (Always On). A touch on the clock (or a double tap)
// presses Bond's watch in the game; a long press opens Settings.
import AVKit
import SwiftUI
import WatchKit

struct BondFaceView: View {
    @EnvironmentObject var link: CompanionLink
    @EnvironmentObject var workout: WorkoutManager
    @EnvironmentObject var settings: WatchSettings
    @Environment(\.isLuminanceReduced) private var dim
    @ObservedObject private var events = NextEvent.shared
    var openSettings: () -> Void = {}
    /// a reading's page (the heart rate, objectives, the match, the weapon)
    var openPage: (Page) -> Void = { _ in }

    var body: some View {
        TimelineView(.periodic(from: .now, by: dim ? 60 : 1)) { context in
            GeometryReader { geo in
                let w = geo.size.width, h = geo.size.height
                ZStack {
                    arcs(w: w, h: h)
                    VStack(spacing: h * 0.018) {
                        Text(topLine)
                            .font(.system(size: h * 0.05, weight: .semibold, design: .monospaced))
                            .tracking(1.5)
                            .foregroundStyle(BondPalette.lcd.opacity(dim ? 0.5 : 0.8))
                            .lineLimit(1)
                            .minimumScaleFactor(0.6)
                        Button { link.pressWatchButton() } label: { clock(context.date, h: h) }
                            .buttonStyle(.plain)
                            .modifier(DoubleTapPresses())
                            .disabled(!link.inGame)
                        if let line = dateLine(context.date) {
                            Text(line)
                                .font(.system(size: h * 0.06, weight: .medium, design: .monospaced))
                                .tracking(2)
                                .foregroundStyle(BondPalette.lcd.opacity(dim ? 0.45 : 0.85))
                        }
                        if link.inGame, let hand = link.state.hands.first, !dim {
                            Button { openPage(.weapon) } label: {
                                Text(hand.weapon.uppercased() + (ammoText(hand).isEmpty ? "" : "  " + ammoText(hand)))
                                    .font(.system(size: h * 0.048, weight: .regular, design: .monospaced))
                                    .foregroundStyle(BondPalette.lcd.opacity(0.7))
                                    .lineLimit(1)
                                    .minimumScaleFactor(0.5)
                            }
                            .buttonStyle(.plain)
                        }
                    }
                    .frame(width: w * 0.66)
                    readings(context.date, w: w, h: h)
                }
                .frame(width: w, height: h)
            }
        }
        .background(HidesSystemClock())
        .background(BondPalette.bezel.gradient)
        .ignoresSafeArea()
        .contentShape(Rectangle())
        .simultaneousGesture(LongPressGesture(minimumDuration: 0.6).onEnded { _ in openSettings() })
    }

    // ---- the arcs ----

    private var leftValue: Double { link.inGame ? link.state.health : min(workout.moveProgress, 1) }
    private var rightValue: Double { link.inGame ? link.state.armor : Double(max(0, WKInterfaceDevice.current().batteryLevel)) }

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

    // ---- the middle ----

    private var topLine: String {
        if link.inGame {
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

    private func clock(_ date: Date, h: CGFloat) -> some View {
        let (hm, sec) = link.inGame ? gameDigits : timeDigits(date)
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

    /// Under the LCD: the date, or in a game what its clock counts
    private func dateLine(_ date: Date) -> String? {
        if link.inGame { return link.state.clockCountsDown ? "TIME LEFT" : nil }
        let f = DateFormatter()
        f.setLocalizedDateFormatFromTemplate("EEE d MMM")
        return f.string(from: date).uppercased()
    }

    // ---- the readings a face's complications would hold: four big ones inside
    // the arcs, four small ones in the screen's corners outside them, and the
    // line between the arcs' bottom ends. A touch on one opens its page where it
    // has one.

    private static let places: [FaceSlot: (x: CGFloat, y: CGFloat)] = [
        .topLeft: (0.14, 0.085), .topRight: (0.86, 0.085),
        .upperLeft: (0.35, 0.2), .upperRight: (0.65, 0.2),
        .lowerLeft: (0.35, 0.8), .lowerRight: (0.65, 0.8),
        .bottomLeft: (0.14, 0.915), .bottomRight: (0.86, 0.915),
    ]

    private func readings(_ date: Date, w: CGFloat, h: CGFloat) -> some View {
        ZStack {
            ForEach(FaceSlot.allCases) { slot in
                if let r = info(settings.reading(slot, inGame: link.inGame), date), let at = Self.places[slot] {
                    tappable(slot.big ? AnyView(corner(r, h: h)) : AnyView(small(r, h: h)), r.page)
                        .position(x: w * at.x, y: h * at.y)
                }
            }
            if let line = bottomLine(date) {
                Text(line)
                    .font(.system(size: h * 0.042, weight: .medium, design: .monospaced))
                    .foregroundStyle(BondPalette.lcd.opacity(dim ? 0.45 : 0.75))
                    .lineLimit(1)
                    .minimumScaleFactor(0.6)
                    .frame(width: w * 0.44)
                    .position(x: w * 0.5, y: h * 0.915)
            }
        }
        .opacity(dim ? 0.55 : 1)
    }

    private func bottomLine(_ date: Date) -> String? {
        switch settings.line(inGame: link.inGame) {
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
    }

    /// what a reading shows now; nothing for a game's reading outside one
    private func info(_ r: Reading, _ date: Date) -> ReadingInfo? {
        if r.gameOnly && !link.inGame { return nil }
        let s = link.state
        switch r {
        case .none: return nil
        case .heart: return ReadingInfo(symbol: "heart.fill", value: heartText, label: "BPM", tint: BondPalette.health, page: .heart)
        case .battery: return ReadingInfo(symbol: batterySymbol, value: "\(batteryPercent)%", label: "BATT", tint: BondPalette.armorHot)
        case .move:
            return ReadingInfo(symbol: "flame.fill", value: "\(Int((workout.moveProgress * 100).rounded()))%", label: "MOVE",
                               tint: BondPalette.healthHot)
        case .exercise: return ReadingInfo(symbol: "figure.run", value: "\(workout.exerciseMinutes)", label: "EXERCISE", tint: BondPalette.armor)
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
            return ReadingInfo(symbol: link.phoneReachable ? "iphone" : "iphone.slash", value: link.phoneReachable ? "ON" : "OFF",
                               label: "PHONE", tint: BondPalette.lcd)
        case .health: return ReadingInfo(symbol: "cross.fill", value: percent(s.health), label: "HEALTH", tint: BondPalette.health)
        case .armor: return ReadingInfo(symbol: "shield.fill", value: percent(s.armor), label: "ARMOR", tint: BondPalette.armor)
        case .ammo:
            let text = s.hands.first.map(ammoText) ?? ""
            return ReadingInfo(symbol: "circle.grid.cross.fill", value: text.isEmpty ? "--" : text, label: "AMMO",
                               tint: BondPalette.armorHot, page: .weapon)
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

    private func percent(_ v: Double) -> String { "\(Int((v * 100).rounded()))%" }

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

    /// a corner's reading outside the arcs: the value over its label
    private func small(_ r: ReadingInfo, h: CGFloat) -> some View {
        VStack(spacing: 0) {
            Text(r.value)
                .font(.system(size: h * 0.045, weight: .semibold, design: .rounded).monospacedDigit())
                .foregroundStyle(.white.opacity(0.85))
            Text(r.label)
                .font(.system(size: h * 0.026, weight: .bold, design: .monospaced))
                .foregroundStyle(BondPalette.lcd.opacity(0.55))
        }
        .lineLimit(1)
        .minimumScaleFactor(0.6)
        .frame(width: h * 0.13)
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
    private var batteryPercent: Int { Int((max(0, WKInterfaceDevice.current().batteryLevel) * 100).rounded()) }
    private var batterySymbol: String {
        let p = batteryPercent
        return p > 87 ? "battery.100" : p > 62 ? "battery.75" : p > 37 ? "battery.50" : p > 12 ? "battery.25" : "battery.0"
    }

    /// a mission's objectives; else the points
    private var showsObjectives: Bool {
        (link.state.mode == .solo || link.state.mode == .coop) && link.state.objectiveCount > 0
    }

    /// a reading inside the arcs: its symbol and value over its label
    private func corner(_ r: ReadingInfo, h: CGFloat) -> some View {
        VStack(spacing: 0) {
            HStack(spacing: 2) {
                Image(systemName: r.symbol).font(.system(size: h * 0.045)).foregroundStyle(r.tint)
                Text(r.value)
                    .font(.system(size: h * 0.06, weight: .semibold, design: .rounded).monospacedDigit())
                    .foregroundStyle(.white)
                    .lineLimit(1)
                    .minimumScaleFactor(0.6)
            }
            Text(r.label)
                .font(.system(size: h * 0.034, weight: .bold, design: .monospaced))
                .tracking(1)
                .foregroundStyle(BondPalette.lcd.opacity(0.6))
                .lineLimit(1)
                .minimumScaleFactor(0.6)
                .frame(maxWidth: h * 0.2)   // EXERCISE shrinks to its column
        }
        .frame(width: h * 0.26)
    }
}

/// watchOS hides its clock while a video player is on screen, and no API hides
/// it otherwise (statusBarHidden is unavailable on watchOS). So: a player with
/// nothing to play, invisible, untouchable and silent to VoiceOver, behind the
/// face. Public API only; the clock comes back on the other pages.
struct HidesSystemClock: View {
    var body: some View {
        VideoPlayer(player: nil)
            .focusable(false)
            .disabled(true)
            .opacity(0)
            .allowsHitTesting(false)
            .accessibilityHidden(true)
    }
}

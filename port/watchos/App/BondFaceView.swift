// Bond's watch: the first page, and the closest watchOS lets an app come to a
// watch face (docs/apple-watch.md). An LCD clock between GoldenEye's two arcs.
// In a game the arcs are your health and armor and the LCD is the game's clock
// (watchOS shows the time of day in the top right anyway); outside one,
// "health" is your Move ring, "armor" the watch's battery and the LCD the
// time. Four readings sit where a face's complications would, the top right
// one under watchOS's own clock. With the game's workout running it stays up,
// dimmed, when the wrist goes down (Always On). A touch on the clock (or a
// double tap) presses Bond's watch in the game; a long press opens Settings.
import SwiftUI
import WatchKit

struct BondFaceView: View {
    @EnvironmentObject var link: CompanionLink
    @EnvironmentObject var workout: WorkoutManager
    @Environment(\.isLuminanceReduced) private var dim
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
                    corners(w: w, h: h)
                }
                .frame(width: w, height: h)
            }
        }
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
            return link.state.mode.title.uppercased() + (link.state.paused ? " · PAUSED" : "")
        }
        return link.connected ? "GOLDENEYE VR Â· READY" : "GOLDENEYE VR"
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

    // ---- the four readings a face's complications would hold: two up top (the
    // right one under watchOS's clock, which no app can hide), two in the bottom
    // corners, their symbols on the outside, clear of the arcs' ends. A touch on
    // one opens its page where it has one.

    private func corners(w: CGFloat, h: CGFloat) -> some View {
        let inset = w * 0.16
        return ZStack {
            tappable(corner(symbol: "heart.fill", value: heartText, label: "BPM", tint: BondPalette.health, h: h), .heart)
                .position(x: w * 0.35, y: h * 0.2)
            corner(symbol: batterySymbol, value: "\(batteryPercent)%", label: "BATT", tint: BondPalette.armorHot, h: h)
                .position(x: w * 0.65, y: h * 0.2)
            tappable(corner(symbol: link.inGame ? "scope" : "flame.fill", value: bottomLeft, label: bottomLeftLabel,
                            tint: BondPalette.healthHot, h: h), link.inGame ? .match : nil)
                .position(x: inset, y: h * 0.9)
            tappable(corner(symbol: bottomRightSymbol, value: bottomRight, label: bottomRightLabel,
                            tint: BondPalette.armor, h: h, symbolAfter: true),
                     !link.inGame ? nil : showsObjectives ? .objectives : .match)
                .position(x: w - inset, y: h * 0.9)
        }
        .opacity(dim ? 0.55 : 1)
    }

    @ViewBuilder
    private func tappable(_ reading: some View, _ page: Page?) -> some View {
        if let page {
            // the whole corner, not only its text: it sits by the screen's curved edge
            Button { openPage(page) } label: { reading.contentShape(Rectangle()) }.buttonStyle(.plain)
        } else {
            reading
        }
    }

    private var bottomLeft: String { link.inGame ? "\(link.state.kills)" : "\(Int((workout.moveProgress * 100).rounded()))%" }
    private var bottomLeftLabel: String { link.inGame ? "KILLS" : "MOVE" }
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

    // in a game the objectives or the points; outside one the Exercise ring's
    // minutes (the Move ring is the left arc)
    private var showsObjectives: Bool {
        (link.state.mode == .solo || link.state.mode == .coop) && link.state.objectiveCount > 0
    }
    private var bottomRightSymbol: String {
        !link.inGame ? "figure.run" : showsObjectives ? "checklist" : "star.fill"
    }
    private var bottomRight: String {
        if !link.inGame { return "\(workout.exerciseMinutes)" }
        if showsObjectives { return "\(link.state.objectivesDone.nonzeroBitCount)/\(link.state.objectiveCount)" }
        return "\(link.state.points)"
    }
    private var bottomRightLabel: String { !link.inGame ? "EXERCISE" : showsObjectives ? "OBJ" : "POINTS" }

    private func corner(symbol: String, value: String, label: String, tint: Color, h: CGFloat,
                        symbolAfter: Bool = false) -> some View {
        VStack(spacing: 0) {
            HStack(spacing: 2) {
                if !symbolAfter { Image(systemName: symbol).font(.system(size: h * 0.045)).foregroundStyle(tint) }
                Text(value)
                    .font(.system(size: h * 0.06, weight: .semibold, design: .rounded).monospacedDigit())
                    .foregroundStyle(.white)
                    .lineLimit(1)
                    .minimumScaleFactor(0.6)
                if symbolAfter { Image(systemName: symbol).font(.system(size: h * 0.045)).foregroundStyle(tint) }
            }
            Text(label)
                .font(.system(size: h * 0.034, weight: .bold, design: .monospaced))
                .tracking(1)
                .foregroundStyle(BondPalette.lcd.opacity(0.6))
                .lineLimit(1)
                .minimumScaleFactor(0.6)
                .frame(maxWidth: h * 0.17)   // EXERCISE shrinks to stay inside the round corner
        }
        .frame(width: h * 0.26)
    }
}

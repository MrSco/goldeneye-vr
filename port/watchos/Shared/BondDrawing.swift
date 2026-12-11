// The look shared by the app and the complications: Bond's watch arcs and its
// LCD digits, drawn from shapes (no game art: the ROM's stays the player's).
//
// The arcs follow GoldenEye's pause watch: health a curved bar of segments up
// the left side, armor up the right, filling from the bottom; the lit part in
// the game's colours, the rest a dim ghost of it.
import SwiftUI

enum BondPalette {
    static let lcd = Color(red: 0.42, green: 1.0, blue: 0.36)          // the watch's green text (mpmenu.c 0x00ff00)
    static let lcdGhost = Color(red: 0.42, green: 1.0, blue: 0.36).opacity(0.08)
    static let health = Color(red: 1.0, green: 0.27, blue: 0.12)
    static let healthHot = Color(red: 1.0, green: 0.62, blue: 0.16)
    static let armor = Color(red: 0.22, green: 0.56, blue: 1.0)
    static let armorHot = Color(red: 0.45, green: 0.86, blue: 1.0)
    static let bezel = Color(red: 0.05, green: 0.06, blue: 0.05)

    /// the Game watch look (Settings, WatchSettings.faceBackground): the pages on
    /// the green screen of GoldenEye's own watch, the models on it as holograms.
    /// The game's is green 24..64 top to bottom at 0xB0 over the world (glass2.c),
    /// measured off the game at 54..74 (2026-12-06); here one green, the middle,
    /// as a model's SceneView can't be clear on watchOS and takes it as its
    /// background. The app sets it; the complications don't.
    static var gameWatch = false
    static let screen = Color(red: 0.0, green: 0.25, blue: 0.015)
    /// labels and the less important figures: grey on black, a pale green on the green screen
    static var dim: Color { gameWatch ? Color(red: 0.5, green: 0.8, blue: 0.46) : .secondary }
    /// a list's row, and the one in focus (the game's brighter bar, options.c 0x3000B0)
    static func row(_ focused: Bool) -> Color {
        gameWatch ? Color(red: 0.05, green: 0.62, blue: 0.05).opacity(focused ? 0.62 : 0.22)
                  : Color.white.opacity(focused ? 0.16 : 0.07)
    }
}

/// One arc of segments: `side` -1 is the left (health), +1 the right (armor).
struct SegmentArc: Shape {
    var side: Double
    var from: Int                 // the segments drawn, of `count`
    var to: Int
    var count = 23
    var span: Double = 112        // degrees of the circle the arc covers
    var thickness: Double = 0.13  // of the radius
    var gap: Double = 0.18        // of a segment's angle

    func path(in rect: CGRect) -> Path {
        var p = Path()
        let c = CGPoint(x: rect.midX, y: rect.midY)
        let r = min(rect.width, rect.height) / 2
        let inner = r * (1 - thickness)
        // angles as on paper (counterclockwise from 3 o'clock, y up): the arc's
        // middle is at 9 o'clock (left) or 3 o'clock (right), segment 0 at the bottom
        let mid = side < 0 ? 180.0 : 0.0
        let start = side < 0 ? mid + span / 2 : mid - span / 2
        let step = span / Double(count) * (side < 0 ? -1 : 1)
        func point(_ degrees: Double, _ radius: CGFloat) -> CGPoint {
            let a = degrees * .pi / 180
            return CGPoint(x: c.x + radius * CGFloat(cos(a)), y: c.y - radius * CGFloat(sin(a)))   // the screen's y is down
        }
        let lo = max(0, from), hi = min(count, to)
        guard lo < hi else { return p }
        for i in lo..<hi {
            let a0 = start + step * (Double(i) + gap / 2)
            let a1 = start + step * (Double(i + 1) - gap / 2)
            let n = 4
            p.move(to: point(a0, r))
            for k in 1...n { p.addLine(to: point(a0 + (a1 - a0) * Double(k) / Double(n), r)) }
            for k in stride(from: n, through: 0, by: -1) { p.addLine(to: point(a0 + (a1 - a0) * Double(k) / Double(n), inner)) }
            p.closeSubpath()
        }
        return p
    }
}

/// Health or armor as Bond's watch shows it: lit segments over a ghost.
struct BondArc: View {
    var side: Double
    var value: Double             // 0...1
    var dim = false
    var count = 23
    var span: Double = 112
    var thickness: Double = 0.13

    var body: some View {
        let lit = Int((min(max(value, 0), 1) * Double(count)).rounded(.up))
        let base = side < 0 ? BondPalette.health : BondPalette.armor
        let hot = side < 0 ? BondPalette.healthHot : BondPalette.armorHot
        ZStack {
            SegmentArc(side: side, from: 0, to: count, count: count, span: span, thickness: thickness)
                // the unlit segments: a shade of the arc's colour, or dark on the
                // Game watch's green, where that shade turned brown and teal
                .fill(BondPalette.gameWatch ? Color.black.opacity(dim ? 0.2 : 0.32) : base.opacity(dim ? 0.10 : 0.16))
            SegmentArc(side: side, from: 0, to: lit, count: count, span: span, thickness: thickness)
                .fill(LinearGradient(colors: [base, hot], startPoint: .bottom, endPoint: .top))
                .opacity(dim ? 0.55 : 1)
                .shadow(color: base.opacity(dim ? 0 : 0.7), radius: 3)
        }
        .animation(.easeOut(duration: 0.25), value: lit)
    }
}

/// A seven-segment LCD figure with its unlit segments faintly there.
struct SevenSegmentText: View {
    var text: String              // digits, ':', ' ', '-'
    var color: Color = BondPalette.lcd
    var ghost: Color = BondPalette.lcdGhost
    var height: CGFloat = 40

    private static let segments: [Character: Set<Int>] = [
        "0": [0, 1, 2, 4, 5, 6], "1": [2, 5], "2": [0, 2, 3, 4, 6], "3": [0, 2, 3, 5, 6],
        "4": [1, 2, 3, 5], "5": [0, 1, 3, 5, 6], "6": [0, 1, 3, 4, 5, 6], "7": [0, 2, 5],
        "8": [0, 1, 2, 3, 4, 5, 6], "9": [0, 1, 2, 3, 5, 6], "-": [3], " ": [],
    ]

    var body: some View {
        HStack(spacing: height * 0.12) {
            ForEach(Array(text.enumerated()), id: \.offset) { _, ch in
                if ch == ":" {
                    VStack(spacing: height * 0.28) {
                        Circle().fill(color).frame(width: height * 0.1, height: height * 0.1)
                        Circle().fill(color).frame(width: height * 0.1, height: height * 0.1)
                    }
                    .frame(width: height * 0.14)
                } else {
                    let on = Self.segments[ch] ?? []
                    ZStack {
                        ForEach(0..<7, id: \.self) { i in
                            SevenSegmentShape(index: i).fill(on.contains(i) ? color : ghost)
                        }
                    }
                    .frame(width: height * 0.52, height: height)
                }
            }
        }
        .shadow(color: color.opacity(0.45), radius: height * 0.06)
    }
}

/// Segment i of a digit: 0 top, 1 upper left, 2 upper right, 3 middle, 4 lower left, 5 lower right, 6 bottom.
struct SevenSegmentShape: Shape {
    var index: Int

    func path(in r: CGRect) -> Path {
        let w = r.width, h = r.height
        let t = w * 0.2                      // the stroke
        let skew = w * 0.08                  // an LCD's lean
        func x(_ v: CGFloat, _ y: CGFloat) -> CGFloat { r.minX + v + skew * (1 - y / h) }
        func horizontal(_ y: CGFloat) -> Path {
            var p = Path()
            p.move(to: CGPoint(x: x(t * 0.6, y), y: r.minY + y))
            p.addLine(to: CGPoint(x: x(t * 1.1, y - t / 2), y: r.minY + y - t / 2))
            p.addLine(to: CGPoint(x: x(w - t * 1.1, y - t / 2), y: r.minY + y - t / 2))
            p.addLine(to: CGPoint(x: x(w - t * 0.6, y), y: r.minY + y))
            p.addLine(to: CGPoint(x: x(w - t * 1.1, y + t / 2), y: r.minY + y + t / 2))
            p.addLine(to: CGPoint(x: x(t * 1.1, y + t / 2), y: r.minY + y + t / 2))
            p.closeSubpath()
            return p
        }
        func vertical(_ left: Bool, _ y0: CGFloat, _ y1: CGFloat) -> Path {
            let cx = left ? t / 2 : w - t / 2
            var p = Path()
            p.move(to: CGPoint(x: x(cx, y0 + t * 0.6), y: r.minY + y0 + t * 0.6))
            p.addLine(to: CGPoint(x: x(cx + t / 2, y0 + t * 1.1), y: r.minY + y0 + t * 1.1))
            p.addLine(to: CGPoint(x: x(cx + t / 2, y1 - t * 1.1), y: r.minY + y1 - t * 1.1))
            p.addLine(to: CGPoint(x: x(cx, y1 - t * 0.6), y: r.minY + y1 - t * 0.6))
            p.addLine(to: CGPoint(x: x(cx - t / 2, y1 - t * 1.1), y: r.minY + y1 - t * 1.1))
            p.addLine(to: CGPoint(x: x(cx - t / 2, y0 + t * 1.1), y: r.minY + y0 + t * 1.1))
            p.closeSubpath()
            return p
        }
        switch index {
        case 0: return horizontal(t / 2)
        case 1: return vertical(true, 0, h / 2)
        case 2: return vertical(false, 0, h / 2)
        case 3: return horizontal(h / 2)
        case 4: return vertical(true, h / 2, h)
        case 5: return vertical(false, h / 2, h)
        default: return horizontal(h - t / 2)
        }
    }
}

/// A magazine as GoldenEye's ammo counter shows it, one segment a round, the
/// spent ones a faint ghost like the LCD's unlit segments. A big magazine
/// (the RCP-90's 80) gets at most `most` segments, each a few rounds.
struct AmmoBar: View {
    var loaded: Int
    var size: Int
    var color: Color = BondPalette.lcd
    var most = 20

    var body: some View {
        let per = max(1, Int((Double(size) / Double(most)).rounded(.up)))
        let count = max(1, Int((Double(size) / Double(per)).rounded(.up)))
        let lit = Int((Double(max(0, loaded)) / Double(per)).rounded(.up))
        GeometryReader { g in
            let gap = max(1, g.size.width * 0.012)
            HStack(spacing: gap) {
                ForEach(0..<count, id: \.self) { i in
                    Rectangle().fill(i < lit ? color : color.opacity(0.12))
                }
            }
        }
        .shadow(color: color.opacity(0.4), radius: 1.5)
    }
}

/// A 0...1 value as the percent every reading shows, the app's and the
/// complications' alike (rounded, as watchOS's own battery reading is; the
/// complications truncated, so 69.9% read 69 beside the app's 70; owner,
/// 2026-12-06)
func percent(_ value: Double) -> Int { Int((min(max(value, 0), 9.99) * 100).rounded()) }

/// The game's clock as LCD digits: m:ss, or h:mm:ss past the hour
func clockText(_ seconds: Int) -> String {
    let s = max(0, seconds)
    if s >= 3600 { return String(format: "%d:%02d:%02d", s / 3600, (s / 60) % 60, s % 60) }
    return String(format: "%d:%02d", s / 60, s % 60)
}

// The other pages (docs/apple-watch.md): the radar, the weapon, the objectives,
// the match and the heart rate. Each says plainly when it has nothing to show.
import SwiftUI
import WatchKit

/// A page's empty state: what would be here, and why it is not
struct WaitingView: View {
    var symbol: String
    var text: String

    var body: some View {
        VStack(spacing: 8) {
            Image(systemName: symbol).font(.title2).foregroundStyle(BondPalette.lcd.opacity(0.6))
            Text(text)
                .font(.footnote)
                .multilineTextAlignment(.center)
                .foregroundStyle(.secondary)
        }
        .padding()
    }
}

struct PageTitle: View {
    var text: String
    var body: some View {
        Text(text.uppercased())
            .font(.system(size: 13, weight: .bold, design: .monospaced))
            .tracking(2)
            .foregroundStyle(BondPalette.lcd.opacity(0.75))
            .lineLimit(1)
            .minimumScaleFactor(0.6)
    }
}

// ---- the radar: GoldenEye's multiplayer radar, the other players round you ----

struct RadarPage: View {
    @EnvironmentObject var link: CompanionLink
    @Environment(\.isLuminanceReduced) private var dim

    var body: some View {
        if link.inGame && link.state.radar {
            GeometryReader { geo in
                let size = min(geo.size.width, geo.size.height) * 0.92
                ZStack {
                    Circle().fill(Color.black)
                    ForEach([0.33, 0.66, 1.0], id: \.self) { f in
                        Circle().stroke(BondPalette.lcd.opacity(f == 1 ? 0.5 : 0.15), lineWidth: f == 1 ? 1.5 : 1)
                            .frame(width: size * f, height: size * f)
                    }
                    Path { p in
                        p.move(to: CGPoint(x: size / 2, y: 0)); p.addLine(to: CGPoint(x: size / 2, y: size))
                        p.move(to: CGPoint(x: 0, y: size / 2)); p.addLine(to: CGPoint(x: size, y: size / 2))
                    }
                    .stroke(BondPalette.lcd.opacity(0.1), lineWidth: 1)
                    .frame(width: size, height: size)
                    if !dim { RadarSweep().frame(width: size, height: size) }
                    ForEach(Array(link.state.blips.enumerated()), id: \.offset) { i, b in
                        Circle()
                            .fill(Color(red: b.r, green: b.g, blue: b.b))
                            .frame(width: i == 0 ? 10 : 12, height: i == 0 ? 10 : 12)
                            .shadow(color: Color(red: b.r, green: b.g, blue: b.b), radius: 4)
                            .opacity(max(b.a, 0.35))
                            .offset(x: b.x * size / 2, y: -b.y * size / 2)
                    }
                    Image(systemName: "arrowtriangle.up.fill")
                        .font(.system(size: 9))
                        .foregroundStyle(BondPalette.lcd.opacity(0.7))
                        .offset(y: -size / 2 + 8)
                }
                .frame(width: size, height: size)
                .position(x: geo.size.width / 2, y: geo.size.height / 2)
            }
        } else {
            WaitingView(symbol: "dot.radiowaves.left.and.right",
                        text: link.inGame ? "No radar in this game." : "The radar shows the other players in a multiplayer match.")
        }
    }
}

private struct RadarSweep: View {
    @State private var angle = 0.0
    var body: some View {
        Circle()
            .fill(AngularGradient(colors: [BondPalette.lcd.opacity(0.25), .clear, .clear], center: .center))
            .rotationEffect(.degrees(angle))
            .onAppear { withAnimation(.linear(duration: 3).repeatForever(autoreverses: false)) { angle = 360 } }
    }
}

// ---- the weapon: what the ammo counter shows, per hand ----

struct WeaponPage: View {
    @EnvironmentObject var link: CompanionLink

    var body: some View {
        if link.inGame, !link.state.hands.isEmpty {
            VStack(spacing: 10) {
                ForEach(Array(link.state.hands.enumerated()), id: \.offset) { i, hand in
                    VStack(spacing: 4) {
                        if link.state.hands.count > 1 {
                            Text(i == 0 ? "RIGHT" : "LEFT")
                                .font(.system(size: 10, weight: .bold, design: .monospaced))
                                .foregroundStyle(.secondary)
                        }
                        Text(hand.weapon.uppercased())
                            .font(.system(size: 15, weight: .bold, design: .monospaced))
                            .foregroundStyle(BondPalette.lcd)
                            .lineLimit(1)
                            .minimumScaleFactor(0.5)
                        ammo(hand, big: link.state.hands.count == 1)
                        if let size = hand.magazineSize, let loaded = hand.magazine {
                            AmmoBar(loaded: loaded, size: size,
                                    color: loaded == 0 ? BondPalette.health : BondPalette.lcd)
                                .frame(height: link.state.hands.count == 1 ? 8 : 5)
                                .padding(.horizontal, 12)
                        }
                    }
                }
            }
            .padding(.horizontal, 6)
        } else {
            WaitingView(symbol: "scope", text: link.inGame ? "Empty handed." : "Your weapon and ammo, in a game.")
        }
    }

    @ViewBuilder
    private func ammo(_ hand: Hand, big: Bool) -> some View {
        let height: CGFloat = big ? 56 : 34
        if let m = hand.magazine {
            HStack(alignment: .bottom, spacing: 6) {
                SevenSegmentText(text: String(m), color: m == 0 ? BondPalette.health : BondPalette.lcd, height: height)
                if let s = hand.spare {
                    Text("/ \(s)")
                        .font(.system(size: height * 0.38, weight: .semibold, design: .monospaced))
                        .foregroundStyle(.secondary)
                }
            }
        } else if let s = hand.spare {
            SevenSegmentText(text: String(s), color: s == 0 ? BondPalette.health : BondPalette.lcd, height: height)
        } else {
            Text("—").font(.title3).foregroundStyle(.secondary)
        }
    }
}

// ---- the objectives: the mission's list, as the watch's page has it ----

struct ObjectivesPage: View {
    @EnvironmentObject var link: CompanionLink

    var body: some View {
        if link.inGame, !link.objectives.isEmpty {
            // a long list shrinks to fit (RootView's FitHeight): no page scrolls
            VStack(alignment: .leading, spacing: 8) {
                PageTitle(text: "Mission objectives")
                ForEach(link.objectives) { o in
                    HStack(alignment: .top, spacing: 6) {
                        Text(String(Character(UnicodeScalar(UInt8(97 + o.id % 26)))) + ".")
                            .font(.system(size: 13, weight: .bold, design: .monospaced))
                            .foregroundStyle(BondPalette.lcd.opacity(0.7))
                        Text(o.text)
                            .font(.system(size: 13))
                            .foregroundStyle(o.status == .open ? .white : .secondary)
                            .strikethrough(o.status == .complete, color: BondPalette.lcd)
                        Spacer(minLength: 0)
                        Image(systemName: o.status == .complete ? "checkmark.circle.fill"
                                          : o.status == .failed ? "xmark.octagon.fill" : "circle")
                            .foregroundStyle(o.status == .complete ? BondPalette.lcd
                                             : o.status == .failed ? BondPalette.health : .secondary)
                    }
                }
            }
            .padding(.horizontal, 4)
        } else {
            WaitingView(symbol: "checklist", text: "The mission's objectives, ticked off as you go.")
        }
    }
}

// ---- the match: the clock and the score ----

struct MatchPage: View {
    @EnvironmentObject var link: CompanionLink

    var body: some View {
        if link.inGame, link.state.mode == .multiplayer || link.state.mode == .solo || link.state.mode == .coop {
            VStack(spacing: 8) {
                PageTitle(text: link.state.mode == .multiplayer ? (link.state.clockCountsDown ? "Time left" : "Time played")
                                                                : "Mission time")
                SevenSegmentText(text: clockText(link.state.clockSeconds), height: 40)
                HStack(spacing: 14) {
                    if link.state.mode == .multiplayer {
                        stat("PTS", link.state.points, BondPalette.lcd)
                        stat("KILLS", link.state.kills, BondPalette.healthHot)
                        stat("DIED", link.state.deaths, BondPalette.armorHot)
                    } else {
                        stat("KILLS", link.state.kills, BondPalette.healthHot)
                        stat("DONE", link.state.objectivesDone.nonzeroBitCount, BondPalette.lcd)
                        stat("OF", link.state.objectiveCount, .secondary)
                    }
                }
            }
        } else {
            WaitingView(symbol: "trophy", text: "The match clock and your score, in a game.")
        }
    }

    private func stat(_ label: String, _ value: Int, _ tint: some ShapeStyle) -> some View {
        VStack(spacing: 2) {
            Text("\(value)").font(.system(size: 22, weight: .bold, design: .rounded).monospacedDigit())
            Text(label).font(.system(size: 9, weight: .bold, design: .monospaced)).foregroundStyle(tint)
        }
    }
}

// ---- the heart rate and the workout behind it ----

struct HeartPage: View {
    @EnvironmentObject var link: CompanionLink
    @EnvironmentObject var workout: WorkoutManager
    @State private var beat = false

    var body: some View {
        VStack(spacing: 8) {
            HStack(alignment: .firstTextBaseline, spacing: 6) {
                Image(systemName: "heart.fill")
                    .foregroundStyle(BondPalette.health)
                    .scaleEffect(beat ? 1.15 : 0.95)
                    .animation(workout.heartRate > 0
                               ? .easeInOut(duration: 30 / Double(max(workout.heartRate, 40))).repeatForever() : .default,
                               value: beat)
                    .onAppear { beat = true }
                Text(workout.heartRate > 0 ? "\(workout.heartRate)" : "--")
                    .font(.system(size: 44, weight: .semibold, design: .rounded).monospacedDigit())
                Text("BPM").font(.footnote.bold()).foregroundStyle(.secondary)
            }
            if workout.running {
                if let start = workout.startedAt {
                    Text(start, style: .timer).font(.system(.body, design: .monospaced)).foregroundStyle(BondPalette.lcd)
                }
                Text("\(Int(workout.calories)) kcal").font(.footnote).foregroundStyle(.secondary)
                Button(role: .destructive) { workout.end() } label: { Label("End workout", systemImage: "stop.fill") }
            } else {
                Text("Keeps the app up in a game, reads your heart rate and lets a Quest or a PC reach the watch through your iPhone.")
                    .font(.caption2)
                    .multilineTextAlignment(.center)
                    .foregroundStyle(.secondary)
                Button { workout.start(byGame: false) } label: {
                    Label("Start workout", systemImage: "figure.run").lineLimit(1).minimumScaleFactor(0.7)
                }
                    .tint(BondPalette.lcd)
            }
        }
        .padding(.horizontal, 4)
    }
}

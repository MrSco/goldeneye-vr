// The other pages (docs/apple-watch.md): GoldenEye's own watch's (mission
// status, weapons and gadgets, controls, options, objectives and briefing),
// then ours (the radar, the match, the heart rate). Each says plainly when it
// has nothing to show. Every page fits the screen; the long lists (the
// inventory, the briefing) open in a sheet of their own, which scrolls.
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
                .foregroundStyle(BondPalette.dim)
        }
        .padding()
    }
}

/// A page's button, small and in the watch's LCD letters: a full watchOS
/// button is a third of a small watch's screen, and the pages fit the screen
struct PageButton: View {
    var title: String
    var symbol: String
    var tint: Color = BondPalette.lcd
    var action: () -> Void

    var body: some View {
        // a line chosen on the game's watch beeps (options.c watch_play_beep_sound)
        Button(action: { WatchSounds.shared.play(.beep); action() }) {
            Label(title.uppercased(), systemImage: symbol)
                .gameFont(13, .bold)
                .lineLimit(1)
                .minimumScaleFactor(0.7)
                .foregroundStyle(tint)
                .padding(.vertical, 7)
                .padding(.horizontal, 14)
                .background(Capsule().fill(tint.opacity(0.16)))
                .overlay(Capsule().stroke(tint.opacity(0.55), lineWidth: 1))
                .contentShape(Capsule())
        }
        .buttonStyle(.plain)
    }
}

#if targetEnvironment(simulator)
/// the live tests' timed sheet (SIMCTL_CHILD_GEVR_WATCH_SHEET=briefing@40 or
/// inventory@40, scores@40): opened as a touch would, that many seconds after the page comes
func simulatorSheet(_ name: String, open: @escaping () -> Void) {
    let parts = (ProcessInfo.processInfo.environment["GEVR_WATCH_SHEET"] ?? "").split(separator: "@")
    guard parts.count == 2, parts[0] == name, let at = Double(parts[1]) else { return }
    DispatchQueue.main.asyncAfter(deadline: .now() + at, execute: open)
}
#endif

struct PageTitle: View {
    var text: String
    var body: some View {
        Text(text.uppercased())
            .gameFont(13, .bold)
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
            // a square as wide as the page, which the page shrinks to its height (FitHeight
            // measures a page at its ideal height: a GeometryReader alone has ~10 points,
            // and drew the radar a dot)
            Color.clear
                .aspectRatio(1, contentMode: .fit)
                .overlay {
                    GeometryReader { geo in
                        let size = min(geo.size.width, geo.size.height)
                        Group {
                            if let disc = link.pictures[GamePicture.radarDisc()] {
                                gameRadar(disc, size: size)
                            } else {
                                drawnRadar(size: size)
                            }
                        }
                        .frame(width: size, height: size)
                        .position(x: geo.size.width / 2, y: geo.size.height / 2)
                    }
                }
                .onAppear { link.wantModel(GamePicture.radarDisc()) }
        } else {
            WaitingView(symbol: "dot.radiowaves.left.and.right",
                        text: !link.inGame ? "The radar shows the other players in a multiplayer match."
                            : link.state.dead ? "K.I.A. The radar is back when you respawn." : "No radar in this game.")
        }
    }

    /// GoldenEye's own radar (radar.c), as big as the page: its disc a see-through
    /// black (the prim colour's 0xA0, the picture's alpha cutting it out) over the
    /// arena, here its photo; each player a square of the black at 0x40, four
    /// units across of the disc's 32, round a square of their colour two across,
    /// you in the middle
    private func gameRadar(_ disc: GamePicture, size: CGFloat) -> some View {
        let unit = size / 32
        let cutout = Image(uiImage: disc.image).resizable()
        return ZStack {
            Group {
                if let photo = link.pictures[GamePicture.arena(link.matchStage)] {
                    Image(uiImage: photo.image).resizable().interpolation(.medium).aspectRatio(contentMode: .fill)
                } else {
                    BondPalette.lcd.opacity(0.22)   // no photo (yet): the game's scene, as a glow
                }
            }
            .frame(width: size, height: size)
            .mask(cutout)
            .onAppear { link.wantModel(GamePicture.arena(link.matchStage)) }
            Color.black.opacity(Double(0xA0) / 255).mask(cutout)
            ForEach(Array(link.state.blips.enumerated()), id: \.offset) { _, b in
                ZStack {
                    Rectangle().fill(Color.black.opacity(Double(0x40) / 255)).frame(width: unit * 4, height: unit * 4)
                    Rectangle().fill(Color(red: b.r, green: b.g, blue: b.b).opacity(b.a)).frame(width: unit * 2, height: unit * 2)
                }
                .offset(x: b.x * size / 2, y: -b.y * size / 2)
            }
        }
    }

    /// the watch's own radar, until the game's disc has come (an older game sends none)
    private func drawnRadar(size: CGFloat) -> some View {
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

// ---- mission status: GoldenEye's first watch page, and its abort ----

struct StatusPage: View {
    @EnvironmentObject var link: CompanionLink
    @State private var confirming = false

    var body: some View {
        let s = link.state
        if link.inGame, s.mode == .solo || s.mode == .coop {
            let complete = s.options.contains(.complete)
            VStack(spacing: 5) {
                PageTitle(text: "Mission status")
                Text(missionLine(s))
                    .gameFont(12, .bold)
                    .foregroundStyle(BondPalette.dim)
                    .lineLimit(1)
                    .minimumScaleFactor(0.6)
                // the status small beside the mission's time, as one line: room
                // for the gun below (owner 2026-12-06)
                HStack(alignment: .center, spacing: 8) {
                    Text(complete ? "COMPLETE" : "INCOMPLETE")
                        .gameFont(12, .heavy)
                        .foregroundStyle(complete ? BondPalette.lcd : BondPalette.healthHot)
                        .lineLimit(1)
                        .minimumScaleFactor(0.6)
                    SevenSegmentText(text: clockText(s.clockSeconds), height: 20)
                }
                // as the game's page: ABORT, then CONFIRM or CANCEL
                PageButton(title: "Abort", symbol: "xmark.octagon", tint: BondPalette.health) { confirming = true }
                // the gun in hand as GoldenEye's own status page shows it: still,
                // side on and see-through, its name and ammo just under it
                // (options.c draw_current_hand_item_and_ammo; owner 2026-12-07)
                if let item = s.handItems.first, item > 1 {
                    ItemModelView(item: item, still: true).frame(height: 52)
                }
                if let hand = s.hands.first, !hand.weapon.isEmpty {
                    HandLine(hand: hand, item: s.handItems.first ?? 0)
                }
            }
            .confirmationDialog("Abort the mission?", isPresented: $confirming, titleVisibility: .visible) {
                Button("Confirm", role: .destructive) { link.abortMission() }
                Button("Cancel", role: .cancel) {}
            } message: {
                if s.mode == .coop { Text("The host's abort ends it for the party; anyone else's leaves the party.") }
            }
        } else {
            WaitingView(symbol: "flag.checkered", text: "The mission's status, and its abort, in a mission.")
        }
    }

    /// "DAM · AGENT"
    private func missionLine(_ s: GameState) -> String {
        let level = ["AGENT", "SECRET AGENT", "00 AGENT", "007"]
        return ([s.stageName.uppercased()] + (s.difficulty < level.count ? [level[s.difficulty]] : []))
            .filter { !$0.isEmpty }.joined(separator: " · ")
    }
}

/// The mission status page's line under the gun: its name, then the magazine,
/// the ammo's icon and the reserve, as the game's page has them
/// (gunDrawWatchAmmoDisplay: the reserve alone for a weapon without magazines,
/// nothing for one without ammo). The icon is the game's own picture, the HD
/// pack's or XBLA's when one replaces it (AmmoIcon).
private struct HandLine: View {
    let hand: Hand
    let item: Int

    var body: some View {
        HStack(alignment: .center, spacing: 8) {
            Text(hand.weapon.uppercased())
                .gameFont(12, .bold)
                .foregroundStyle(BondPalette.lcd)
                .lineLimit(1)
                .minimumScaleFactor(0.6)
                .layoutPriority(1)
            if hand.magazine != nil || hand.spare != nil {
                HStack(alignment: .center, spacing: 4) {
                    if let m = hand.magazine {
                        Text("\(m)").foregroundStyle(m == 0 ? BondPalette.health : BondPalette.lcd)
                    }
                    AmmoIcon(weapon: item, slash: hand.magazine != nil && hand.spare != nil)
                    if let r = hand.spare {
                        Text("\(r)").foregroundStyle(BondPalette.lcd)
                    }
                }
                .gameFont(13, .heavy)
                .lineLimit(1)
                .fixedSize()
            }
        }
    }
}

/// a weapon's ammo icon as the game draws it by its counts, asked for like a
/// model (gevr_companion.h GEVR_COMP_MODEL_AMMO); until it comes, a slash
/// between the two counts
struct AmmoIcon: View {
    @EnvironmentObject var link: CompanionLink
    let weapon: Int
    var slash = true
    var height: CGFloat = 16

    var body: some View {
        let ask = ItemModel.ammoIcon(weapon)
        Group {
            if weapon > 1, let model = link.models[ask], let picture = model.picture {
                Image(uiImage: picture)
                    .resizable()
                    .interpolation(model.pictureIsSmall ? .none : .medium)
                    .aspectRatio(contentMode: .fit)
                    .frame(height: height)
            } else if slash {
                Text("/").foregroundStyle(BondPalette.dim)
            }
        }
        .onAppear { if weapon > 1 { link.wantModel(ask) } }
        .onChange(of: weapon) { _, now in if now > 1 { link.wantModel(ItemModel.ammoIcon(now)) } }
    }
}

// ---- weapons and gadgets: what the ammo counter shows, per hand, and the
// inventory to equip from (GoldenEye's second watch page) ----

struct WeaponPage: View {
    @EnvironmentObject var link: CompanionLink
    @State private var choosing = false

    var body: some View {
        if link.inGame {
            VStack(spacing: 10) {
                if link.state.hands.isEmpty {
                    Text("EMPTY HANDED")
                        .gameFont(15, .bold)
                        .foregroundStyle(BondPalette.dim)
                }
                ForEach(Array(link.state.hands.enumerated()), id: \.offset) { i, hand in
                    let one = link.state.hands.count == 1
                    VStack(spacing: 4) {
                        // the item turning, as GoldenEye's watch shows it (asked for, ItemModel)
                        if i < link.state.handItems.count, link.state.handItems[i] > 1 {
                            ItemModelView(item: link.state.handItems[i])
                                .frame(height: one ? 62 : 34)
                        }
                        if link.state.hands.count > 1 {
                            Text(i == 0 ? "RIGHT" : "LEFT")
                                .gameFont(10, .bold)
                                .foregroundStyle(BondPalette.dim)
                        }
                        Text(hand.weapon.uppercased())
                            .gameFont(15, .bold)
                            .foregroundStyle(BondPalette.lcd)
                            .lineLimit(1)
                            .minimumScaleFactor(0.5)
                        ammo(hand, item: i < link.state.handItems.count ? link.state.handItems[i] : 0, big: one)
                        if let size = hand.magazineSize, let loaded = hand.magazine {
                            AmmoBar(loaded: loaded, size: size,
                                    color: loaded == 0 ? BondPalette.health : BondPalette.lcd)
                                .frame(height: link.state.hands.count == 1 ? 8 : 5)
                                .padding(.horizontal, 12)
                        }
                    }
                }
                if !link.inventory.isEmpty && !link.state.dead {
                    PageButton(title: "Inventory", symbol: "square.stack.3d.up") { choosing = true }
                }
            }
            .padding(.horizontal, 6)
            .sheet(isPresented: $choosing) { InventorySheet() }
            #if targetEnvironment(simulator)
            .onAppear { simulatorSheet("inventory") { choosing = true } }
            #endif
        } else {
            WaitingView(symbol: "scope", text: "Your weapons and gadgets, their ammo, and the inventory to equip from, in a game.")
        }
    }

    @ViewBuilder
    private func ammo(_ hand: Hand, item: Int, big: Bool) -> some View {
        let height: CGFloat = big ? 46 : 30
        if let m = hand.magazine {
            HStack(alignment: .bottom, spacing: 6) {
                SevenSegmentText(text: String(m), color: m == 0 ? BondPalette.health : BondPalette.lcd, height: height)
                if let s = hand.spare {
                    // the game's ammo icon between the counts, as its status page has it
                    HStack(alignment: .bottom, spacing: 4) {
                        AmmoIcon(weapon: item, height: height * 0.5)
                        Text("\(s)")
                    }
                    .gameFont(height * 0.38, .semibold)
                    .foregroundStyle(BondPalette.dim)
                }
            }
        } else if let s = hand.spare {
            SevenSegmentText(text: String(s), color: s == 0 ? BondPalette.health : BondPalette.lcd, height: height)
        } else {
            Text("—").font(.title3).foregroundStyle(BondPalette.dim)
        }
    }
}

/// The inventory as GoldenEye's watch lists it: the line the crown has
/// stopped on turns above the list, as the game's page shows its highlighted
/// item; a touch equips the line, as A does there (the game checks it still
/// holds that item).
struct InventorySheet: View {
    @EnvironmentObject var link: CompanionLink
    @Environment(\.dismiss) private var dismiss
    @State private var focused: Int?

    var body: some View {
        NavigationStack {
            VStack(spacing: 2) {
                if let line = link.inventory.first(where: { $0.id == (focused ?? -1) }), line.item > 1 {
                    ItemModelView(item: line.item).frame(height: 62)
                }
                ScrollView {
                    LazyVStack(spacing: 4) {
                        ForEach(link.inventory) { line in
                            row(line).id(line.id)
                        }
                    }
                    .scrollTargetLayout()
                }
                .scrollPosition(id: $focused, anchor: .center)
            }
            .navigationTitle("Inventory")
            .modifier(GameWatchSheet())
            .onAppear {
                // the hand's line first, and every line's model asked for in turn
                focused = link.inventory.first(where: { link.state.handItems.contains($0.item) })?.id ?? link.inventory.first?.id
                for line in link.inventory { link.wantModel(line.item) }
            }
        }
    }

    private func row(_ line: InventoryItem) -> some View {
        let inHand = line.item != 0 && link.state.handItems.contains(line.item)
        // the game watch's list: green lines, the one in focus white on its bar
        let colour: Color = BondPalette.gameWatch ? (line.id == focused ? .white : BondPalette.lcd)
                                                  : (inHand ? BondPalette.lcd : .white)
        return Button {
            link.equip(line)
            dismiss()
        } label: {
            HStack {
                Text(line.name.uppercased())
                    .gameFont(14, .bold)
                    .foregroundStyle(colour)
                    .lineLimit(1)
                    .minimumScaleFactor(0.6)
                Spacer(minLength: 4)
                if inHand { Image(systemName: "checkmark").foregroundStyle(BondPalette.lcd) }
            }
            .padding(.vertical, 6)
            .padding(.horizontal, 10)
            .background(RoundedRectangle(cornerRadius: 8).fill(BondPalette.row(line.id == focused)))
        }
        .buttonStyle(.plain)
    }
}

// ---- controls: the controller style (GoldenEye's third watch page) ----

/// the controller the game's Controls page draws: the Touch pair in a headset
/// (gevr_companion.h GEVR_COMP_MODEL_TOUCH), GoldenEye's N64 controller
/// (ITEM_JOYPAD) otherwise
enum ControllerModel {
    static let touch = 0xFE, joypad = 0x55
}

struct ControlsPage: View {
    @EnvironmentObject var link: CompanionLink

    var body: some View {
        let s = link.state
        if link.inGame, s.hasPages {
            VStack(spacing: 4) {
                PageTitle(text: "Control style")
                Text(s.controlStyleName.isEmpty ? "—" : s.controlStyleName.uppercased())
                    .gameFont(20, .heavy)
                    .foregroundStyle(BondPalette.lcd)
                    .lineLimit(1)
                    .minimumScaleFactor(0.5)
                ItemModelView(item: s.vr ? ControllerModel.touch : ControllerModel.joypad)
                    .frame(height: 86)
                Text(s.vr ? "TOUCH CONTROLLERS" : "CONTROLLER")
                    .gameFont(10, .bold)
                    .foregroundStyle(BondPalette.dim)
            }
        } else {
            WaitingView(symbol: "gamecontroller", text: "Your control style, in a mission.")
        }
    }
}

// ---- options: the game's options as its watch shows them (read only) ----

struct OptionsPage: View {
    @EnvironmentObject var link: CompanionLink

    var body: some View {
        let s = link.state
        if link.inGame, s.hasPages {
            let o = s.options
            VStack(spacing: 6) {
                volume("MUSIC", s.musicVolume)
                volume("FX", s.fxVolume)
                Grid(alignment: .leading, horizontalSpacing: 10, verticalSpacing: 4) {
                    GridRow { value("LOOK", o.contains(.lookUpright) ? "UPRIGHT" : "REVERSE")
                              value("AUTO-AIM", onOff(o.contains(.autoAim))) }
                    GridRow { value("AIM", o.contains(.aimToggle) ? "TOGGLE" : "HOLD")
                              value("SIGHT", onOff(o.contains(.sight))) }
                    GridRow { value("AHEAD", onOff(o.contains(.lookAhead)))
                              value("AMMO", onOff(o.contains(.ammo))) }
                    GridRow { value("SCREEN", ["FULL", "WIDE", "CINEMA"][min(max(s.screenSize, 0), 2)])
                              value("RATIO", s.ratio == 1 ? "16:9" : "NORMAL") }
                }
            }
        } else {
            WaitingView(symbol: "slider.horizontal.3", text: "The game's options, in a mission.")
        }
    }

    private func onOff(_ on: Bool) -> String { on ? "ON" : "OFF" }

    private func volume(_ label: String, _ level: Double) -> some View {
        HStack(spacing: 6) {
            Text(label)
                .gameFont(10, .bold)
                .foregroundStyle(BondPalette.dim)
                .frame(width: 40, alignment: .leading)
            AmmoBar(loaded: Int((level * 20).rounded()), size: 20, color: BondPalette.lcd)
                .frame(height: 6)
        }
    }

    private func value(_ label: String, _ text: String) -> some View {
        VStack(alignment: .leading, spacing: 0) {
            Text(label).gameFont(9, .bold).foregroundStyle(BondPalette.dim)
            Text(text).gameFont(12, .bold).foregroundStyle(BondPalette.lcd)
                .lineLimit(1).minimumScaleFactor(0.7)
        }
    }
}

// ---- the objectives: the mission's list, as the watch's page has it, and
// the briefing (GoldenEye's last watch page) ----

struct ObjectivesPage: View {
    @EnvironmentObject var link: CompanionLink
    @State private var reading = false

    var body: some View {
        if link.inGame, !link.objectives.isEmpty {
            // compact rows, and a long list shrinks to fit (RootView's FitHeight):
            // no page scrolls, the crown turns the pages (owner 2026-12-06: four
            // of Dam's two-line rows ran up under the clock)
            VStack(alignment: .leading, spacing: 5) {
                PageTitle(text: "Mission objectives")
                ForEach(link.objectives) { o in
                    HStack(alignment: .firstTextBaseline, spacing: 5) {
                        Text(String(Character(UnicodeScalar(UInt8(97 + o.id % 26)))) + ".")
                            .gameFont(12, .bold)
                            .foregroundStyle(BondPalette.lcd.opacity(0.7))
                        Text(o.text)
                            .gameFont(12, .regular, design: .default, smallCaps: true)   // the game's text is lower case, its font small capitals
                            .lineSpacing(-1)
                            .foregroundStyle(o.status == .open ? Color.white : BondPalette.dim)
                            .strikethrough(o.status == .complete, color: BondPalette.lcd)
                            .fixedSize(horizontal: false, vertical: true)
                        Spacer(minLength: 0)
                        Image(systemName: o.status == .complete ? "checkmark.circle.fill"
                                          : o.status == .failed ? "xmark.octagon.fill" : "circle")
                            .font(.system(size: 12))
                            .foregroundStyle(o.status == .complete ? BondPalette.lcd
                                             : o.status == .failed ? BondPalette.health : BondPalette.dim)
                    }
                }
                if let briefing = link.briefing, !briefing.sections.isEmpty {
                    PageButton(title: "Briefing", symbol: "doc.text") { reading = true }
                        .frame(maxWidth: .infinity)
                        .sheet(isPresented: $reading) { BriefingSheet(briefing: briefing) }
                }
            }
            .padding(.horizontal, 4)
            #if targetEnvironment(simulator)
            .onAppear { simulatorSheet("briefing") { reading = true } }
            #endif
        } else {
            WaitingView(symbol: "checklist", text: "The mission's objectives, ticked off as you go, and its briefing.")
        }
    }
}

/// M's briefing and the rest, as GoldenEye's watch has them; the crown scrolls
struct BriefingSheet: View {
    var briefing: Briefing

    var body: some View {
        NavigationStack {
            ScrollView {
                VStack(alignment: .leading, spacing: 10) {
                    if !briefing.title.isEmpty {
                        Text(briefing.title.uppercased())
                            .gameFont(14, .heavy)
                            .foregroundStyle(BondPalette.lcd)
                    }
                    ForEach(briefing.sections) { section in
                        VStack(alignment: .leading, spacing: 4) {
                            PageTitle(text: section.name)
                            // lower case in the game, which its font draws as small capitals
                            Text(section.text).gameFont(14, .regular, design: .default, smallCaps: true)
                        }
                    }
                }
                .frame(maxWidth: .infinity, alignment: .leading)
                .padding(.horizontal, 8)   // inside the screen's curve
            }
            .navigationTitle("Briefing")
            .modifier(GameWatchSheet())
        }
    }
}

/// a sheet on the Game watch look: the game watch's green screen behind it too
struct GameWatchSheet: ViewModifier {
    func body(content: Content) -> some View {
        if BondPalette.gameWatch {
            content.containerBackground(BondPalette.screen, for: .navigation)
        } else {
            content
        }
    }
}

// ---- the match: the clock and the score ----

struct MatchPage: View {
    @EnvironmentObject var link: CompanionLink
    @State private var board = false

    var body: some View {
        if link.inGame, link.state.mode == .multiplayer || link.state.mode == .solo || link.state.mode == .coop {
            if link.state.mode == .multiplayer || link.demo {   // the demo's match beside its mission
                match
            } else {
                VStack(spacing: 8) {
                    PageTitle(text: "Mission time")
                    SevenSegmentText(text: clockText(link.state.clockSeconds), height: 40)
                    HStack(spacing: 14) {
                        stat("KILLS", link.state.kills, BondPalette.healthHot)
                        stat("DONE", link.state.objectivesDone.nonzeroBitCount, BondPalette.lcd)
                        stat("OF", link.state.objectiveCount, BondPalette.dim)
                    }
                }
            }
        } else {
            WaitingView(symbol: "trophy", text: "The match clock and your score, in a game.")
        }
    }

    /// a match: the arena's photo as the map grid shows it, the clock, and the
    /// leaders with their portraits as the character select has them (you among
    /// them always); the whole board in a sheet. A game before the scoreboard
    /// (2026-12-08) sends none: your own counts, as before.
    private var match: some View {
        let s = link.state
        return VStack(spacing: 4) {
            ZStack(alignment: .bottom) {
                GamePictureView(key: GamePicture.arena(link.matchStage), opaque: true)
                if !link.matchStageName.isEmpty {
                    Text(link.matchStageName.uppercased())
                        .gameFont(10, .bold)
                        .tracking(1)
                        .foregroundStyle(.white)
                        .lineLimit(1)
                        .minimumScaleFactor(0.6)
                        .padding(.horizontal, 4)
                        .background(Color.black.opacity(0.6))
                }
            }
            .frame(height: 38)
            HStack(spacing: 6) {
                Text(s.clockCountsDown ? "LEFT" : "PLAYED")
                    .gameFont(9, .bold)
                    .foregroundStyle(BondPalette.dim)
                SevenSegmentText(text: clockText(s.clockSeconds), height: 22)
            }
            if link.scores.isEmpty {
                HStack(spacing: 14) {
                    stat("PTS", s.points, BondPalette.lcd)
                    stat("KILLS", s.kills, BondPalette.healthHot)
                    stat("DIED", s.deaths, BondPalette.armorHot)
                }
            } else {
                VStack(spacing: 2) {
                    ForEach(Array(leaders.enumerated()), id: \.offset) { _, row in
                        ScoreRow(player: row.player, place: row.place, height: 20)
                    }
                }
                if link.scores.count > leaders.count {
                    PageButton(title: "Scores", symbol: "list.number") { board = true }
                }
            }
        }
        .padding(.horizontal, 4)
        .sheet(isPresented: $board) { ScoreSheet() }
        #if targetEnvironment(simulator)
        .onAppear { simulatorSheet("scores") { board = true } }
        #endif
    }

    /// the first three, the last of them you if you are further down
    private var leaders: [(place: Int, player: PlayerScore)] {
        var rows = Array(link.scores.enumerated().prefix(3)).map { (place: $0.offset + 1, player: $0.element) }
        if !rows.contains(where: { $0.player.me }), let mine = link.scores.firstIndex(where: \.me), !rows.isEmpty {
            rows[rows.count - 1] = (place: mine + 1, player: link.scores[mine])
        }
        return rows
    }

    private func stat(_ label: String, _ value: Int, _ tint: some ShapeStyle) -> some View {
        VStack(spacing: 2) {
            Text("\(value)").gameFont(22, .bold, design: .rounded, digits: true)
            Text(label).gameFont(9, .bold).foregroundStyle(tint)
        }
    }
}

/// a player on the board: their place, portrait, name and kills / deaths, points
private struct ScoreRow: View {
    let player: PlayerScore
    let place: Int
    var height: CGFloat

    var body: some View {
        HStack(spacing: 5) {
            Text("\(place)")
                .gameFont(height * 0.5, .bold, design: .rounded, digits: true)
                .foregroundStyle(BondPalette.dim)
                .frame(width: height * 0.55)
            GamePictureView(key: GamePicture.portrait(player.character), opaque: true)
                .frame(width: height * 0.8, height: height)
                .opacity(player.dead ? 0.45 : 1)
            VStack(alignment: .leading, spacing: 0) {
                Text(player.name)
                    .gameFont(height * 0.5, .bold, .text)
                    .foregroundStyle(player.team == 0 ? BondPalette.health : player.team == 1 ? BondPalette.armorHot
                                     : player.me ? BondPalette.lcd : .white)
                    .lineLimit(1)
                    .minimumScaleFactor(0.6)
                Text("\(player.kills) K · \(player.deaths) D")
                    .gameFont(height * 0.36, .semibold, .text, digits: true)
                    .foregroundStyle(BondPalette.dim)
            }
            Spacer(minLength: 2)
            Text("\(player.points)")
                .gameFont(height * 0.7, .bold, design: .rounded, digits: true)
                .foregroundStyle(player.me ? BondPalette.lcd : .white)
        }
        .padding(.horizontal, 3)
        .background(RoundedRectangle(cornerRadius: 4).fill(player.me ? BondPalette.lcd.opacity(0.14) : .clear))
    }
}

/// the whole board: every player of the match, best first; the crown scrolls
private struct ScoreSheet: View {
    @EnvironmentObject var link: CompanionLink

    var body: some View {
        ScrollView {
            VStack(spacing: 4) {
                PageTitle(text: "Scores")
                ForEach(Array(link.scores.enumerated()), id: \.element.slot) { i, player in
                    ScoreRow(player: player, place: i + 1, height: 26)
                }
            }
            .padding(.horizontal, 6)
        }
        .modifier(GameWatchSheet())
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
                    .gameFont(44, .semibold, design: .rounded, digits: true)
                Text("BPM").font(.footnote.bold()).foregroundStyle(BondPalette.dim)
            }
            if workout.running {
                if let start = workout.startedAt {
                    Text(start, style: .timer).font(.system(.body, design: .monospaced)).foregroundStyle(BondPalette.lcd)
                }
                Text("\(Int(workout.calories)) kcal").font(.footnote).foregroundStyle(BondPalette.dim)
                Button(role: .destructive) { workout.end() } label: { Label("End workout", systemImage: "stop.fill") }
            } else {
                Text("Keeps the app up in a game, reads your heart rate and lets a Quest or a PC reach the watch through your iPhone.")
                    .font(.caption2)
                    .multilineTextAlignment(.center)
                    .foregroundStyle(BondPalette.dim)
                Button { workout.start() } label: {
                    Label("Start workout", systemImage: "figure.run").lineLimit(1).minimumScaleFactor(0.7)
                }
                    .tint(BondPalette.lcd)
            }
        }
        .padding(.horizontal, 4)
    }
}

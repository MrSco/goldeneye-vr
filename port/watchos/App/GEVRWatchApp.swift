// GoldenEye VR on the Apple Watch (docs/apple-watch.md): pages side by side as
// on GoldenEye's own watch, turned with the Digital Crown or a swipe, a strip of
// them along the bottom (no page dots), the player's own pick and order of them,
// and Settings.
import HealthKit
import SwiftUI
import WatchKit

/// The iPhone app passing a Quest or a PC on, left for another app or locked,
/// asks for a workout (HKHealthStore.startWatchApp): watchOS starts this app
/// for it, in the background if need be. Settings > Workout says whether it
/// may (off: never).
final class GEVRWatchDelegate: NSObject, WKApplicationDelegate {
    func handle(_ workoutConfiguration: HKWorkoutConfiguration) {
        Task { @MainActor in
            guard WatchSettings.shared.workoutStart != .off else { return }
            WorkoutManager.shared.start()
        }
    }
}

@main
struct GEVRWatchApp: App {
    @WKApplicationDelegateAdaptor(GEVRWatchDelegate.self) private var delegate
    @StateObject private var link = CompanionLink.shared
    @StateObject private var workout = WorkoutManager.shared
    @StateObject private var settings = WatchSettings.shared
    @Environment(\.scenePhase) private var phase

    init() {
        WKInterfaceDevice.current().isBatteryMonitoringEnabled = true
        CompanionLink.shared.start()
        NextEvent.shared.start()
    }

    var body: some Scene {
        WindowGroup {
            RootView()
                .environmentObject(link)
                .environmentObject(workout)
                .environmentObject(settings)
                .task { await workout.requestAuthorization() }
        }
        // the app leaving the screen: the watch theme fades out, and comes back
        // with the app (CompanionLink.appPhase)
        .onChange(of: phase) { _, now in link.appPhase(now) }
    }
}

struct RootView: View {
    @EnvironmentObject var link: CompanionLink
    @EnvironmentObject var settings: WatchSettings
    /// the page at the top of the pager (nil only for a moment, between pages)
    @State private var current: Page? = .bond
    @State private var crown = 0.0
    @State private var showSettings = false
    /// the game page this watch last asked the game's watch for, and when: the
    /// game's states say the page it was on until the turn lands, and those
    /// must not turn this one back
    @State private var asked: (page: Int, at: Date)?
    /// a turn this watch makes by itself (following the game's watch, a game
    /// starting, the mode's pages changing) until then: no sound for it
    @State private var quietUntil = Date.distantPast

    private var selection: Page { current ?? .bond }

    var body: some View {
        let pages = settings.pages(for: link.state.mode, connected: link.inGame, gamePages: link.state.hasPages,
                                   demo: link.demo)
        NavigationStack {
            // The pages side by side, as GoldenEye's own watch has them (owner,
            // 2026-12-06): a swipe turns one, and so does each click of the Digital
            // Crown, which watchOS gives only to scrolling up and down. Every page
            // fits the screen; only Settings scrolls.
            GeometryReader { geo in
                let screen = geo.size
                ZStack {
                    ScrollViewReader { proxy in
                        ScrollView(.horizontal) {
                            HStack(spacing: 0) {
                                ForEach(pages) { page in
                                    pageView(page, screen: screen)
                                }
                            }
                            .scrollTargetLayout()
                        }
                        .scrollIndicators(.hidden)
                        .scrollPosition(id: $current)
                        .scrollTargetBehavior(.paging)
                        .ignoresSafeArea()
                        // the mode's pages coming or going (a game found, a match):
                        // the same page stays in view (else the first), and the
                        // strip and the crown with it; the scroll keeps its offset
                        // by itself, which would show another page
                        .onChange(of: pages) { _, now in
                            let keep = now.contains(selection) ? selection : (now.first ?? .bond)
                            quietUntil = Date().addingTimeInterval(0.5)
                            current = keep
                            crown = Double(now.firstIndex(of: keep) ?? 0)
                            DispatchQueue.main.async { proxy.scrollTo(keep, anchor: .leading) }
                        }
                    }
                    // over every page, as on GoldenEye's own watch: which page this is
                    // of how many; a touch on one turns to it (the first, home)
                    PageStrip(pages: pages, current: selection, turn: turn(to:))
                        .frame(width: screen.width, height: screen.height)
                    // the workout about to end by itself: a minute to keep it
                    WorkoutEndingBanner()
                }
            }
            .ignoresSafeArea()
            // a swipe past the first page or the last bounces back over this:
            // each edge has its page's own background (black showed beside the
            // game watch's green, owner 2026-12-08)
            .background {
                HStack(spacing: 0) {
                    Rectangle().fill(pages.first == .bond ? settings.faceFill : settings.pageFill)
                    Rectangle().fill(pages.last == .bond ? settings.faceFill : settings.pageFill)
                }
                .ignoresSafeArea()
            }
            // the crown: a page a click, with the watch's tick
            .focusable()
            .digitalCrownRotation($crown, from: 0, through: Double(max(pages.count - 1, 0)), by: 1,
                                  sensitivity: .low, isContinuous: false, isHapticFeedbackEnabled: true)
            .digitalCrownAccessory(.hidden)
            .onChange(of: crown) { _, now in
                let i = min(max(Int(now.rounded()), 0), pages.count - 1)
                if i >= 0, pages[i] != selection { turn(to: pages[i]) }
            }
            .onChange(of: current) { _, now in
                if let now, let i = pages.firstIndex(of: now), Double(i) != crown { crown = Double(i) }
                // turned here (a swipe, the crown, the strip, a reading): the game's
                // watch's beep, and one turn in 32 its static (options.c)
                if now != nil && Date() > quietUntil {
                    link.sounds.play(.beep)
                    if Int.random(in: 0..<32) == 0 { link.sounds.play(.crackle) }
                }
                // GoldenEye's watch up: a game page turned here turns it too
                if let index = now?.gameIndex, let up = link.state.watchPage, up != index, link.inGame {
                    asked = (index, Date())
                    link.turnGamePage(index)
                }
            }
            // ...and its turns turn this one; its closing comes home to Bond's Watch
            .onChange(of: link.state.watchPage) { was, now in
                guard link.inGame else { return }
                if let now {
                    if let asked, asked.page != now, Date().timeIntervalSince(asked.at) < 1 { return }   // ours, on its way
                    asked = nil
                    if let page = Page(gameIndex: now), pages.contains(page), page != selection {
                        quietUntil = Date().addingTimeInterval(0.5)
                        turn(to: page)
                    }
                } else if was != nil {
                    asked = nil
                    if selection.gameIndex != nil {
                        quietUntil = Date().addingTimeInterval(0.5)
                        turn(to: .bond)
                    }
                }
            }
            .toolbar {
                // not on Bond's Watch: its corners are its own (the clock presses
                // the in-game watch there, a long press opens Settings)
                if selection != .bond { toolbar }
            }
            // nor its bar, nor watchOS's clock: Bond's Watch shows the time itself.
            // No public API hides that clock (an invisible VideoPlayer does, but
            // not inside a TabView or NavigationStack; a stack per page crashes
            // UIKit), so this is SwiftUI's private modifier: App Review may object
            // (docs/apple-watch.md).
            .toolbar(selection == .bond ? .hidden : .automatic, for: .navigationBar)
            ._statusBarHidden(selection == .bond)
        }
        .sheet(isPresented: $showSettings) { NavigationStack { SettingsView() } }
        #if targetEnvironment(simulator)
        // simulator screenshots: SIMCTL_CHILD_GEVR_WATCH_PAGE=heart (a page) or =settings;
        // and the live tests' touches, timed from launch (SIMCTL_CHILD_GEVR_WATCH_DO=
        // "page:controls@60,equip:1@70,abort@85": a page turned as a swipe would, an
        // inventory line equipped, the abort confirmed; "watch@5" presses the
        // game's watch button, up or down; "music@5" touches the theme's speaker;
        // "workout@3" starts the workout as the Heart page's button does;
        // "ending@3" shows the workout's minute of warning, with no workout)
        .onAppear {
            let env = ProcessInfo.processInfo.environment
            let want = env["GEVR_WATCH_PAGE"] ?? ""
            DispatchQueue.main.asyncAfter(deadline: .now() + 2) {   // as a swipe would, once it is up
                if want == "settings" { showSettings = true } else if let page = Page(rawValue: want) { turn(to: page) }
            }
            for step in (env["GEVR_WATCH_DO"] ?? "").split(separator: ",") {
                let parts = step.split(separator: "@")
                guard parts.count == 2, let at = Double(parts[1]) else { continue }
                let what = parts[0].split(separator: ":").map(String.init)
                DispatchQueue.main.asyncAfter(deadline: .now() + at) {
                    switch what.first {
                    case "page": if what.count > 1, let page = Page(rawValue: what[1]) { turn(to: page) }
                    case "equip":
                        if what.count > 1, let line = Int(what[1]), line < link.inventory.count { link.equip(link.inventory[line]) }
                    case "abort": link.abortMission()
                    case "watch": link.pressWatchButton()
                    case "music": link.toggleMusic()
                    case "workout": WorkoutManager.shared.start()
                    case "ending": WorkoutManager.shared.previewEnding()
                    default: break
                    }
                }
            }
        }
        #endif
        .onChange(of: link.liveGame) { _, playing in
            // a game starting: its first page (Bond's Watch with health and armor),
            // wherever the workout was started from (not the demo's coming)
            if playing, let first = pages.first {
                quietUntil = Date().addingTimeInterval(0.5)
                turn(to: first)
            }
        }
    }

    private func turn(to page: Page) {
        withAnimation { current = page }
    }

    /// one page, the screen's size, on its own background; on every page but
    /// Bond's Watch between the toolbar (and watchOS's clock) and the pages'
    /// strip, and shrunk to fit there when its content is taller (a long
    /// objectives list)
    private func pageView(_ page: Page, screen: CGSize) -> some View {
        let bond = page == .bond
        // below the toolbar's buttons, which reach a fifth of the way down
        // (a tall page's title went under them), and above the strip
        let top = screen.height * 0.2, bottom = screen.height * 0.14
        let room = screen.height - top - bottom
        return Group {
            if bond {
                view(for: page)
            } else {
                view(for: page)
                    .modifier(FitHeight(height: room))
                    .padding(.horizontal, screen.width * 0.07)   // inside the screen's curve
                    .padding(.top, top)
                    .padding(.bottom, bottom)
            }
        }
        .id(settings.faceBackground)   // a new look draws the page anew (BondPalette reads it)
        .frame(width: screen.width, height: screen.height)
        .background(bond ? settings.faceFill : settings.pageFill)
        .id(page)
    }

    @ToolbarContentBuilder
    private var toolbar: some ToolbarContent {
        ToolbarItem(placement: .topBarLeading) {
            // the watch theme: its speaker in Settings' place while the game's
            // watch is up, or while it plays outside a game (a long press on
            // Bond's Watch still opens Settings)
            if link.musicButton && (link.liveGame || link.musicOn) {
                MusicMuteButton()
            } else {
                Button { showSettings = true } label: { Image(systemName: "gearshape") }
            }
        }
        ToolbarItem(placement: .topBarTrailing) {
            // double tap (Series 9 / Ultra 2 and later) or a touch: Bond's watch in the game
            Button { link.pressWatchButton() } label: { Image(systemName: "applewatch.radiowaves.left.and.right") }
                .modifier(DoubleTapPresses())
                .disabled(!link.inGame)
        }
    }

    @ViewBuilder
    private func view(for page: Page) -> some View {
        switch page {
        case .bond:
            BondFaceView(openSettings: { showSettings = true }, openPage: { page in
                // only a page that is on (Settings) and fits the mode
                if settings.pages(for: link.state.mode, connected: link.inGame, gamePages: link.state.hasPages,
                                  demo: link.demo).contains(page) { turn(to: page) }
            })
        case .status: StatusPage()
        case .weapon: WeaponPage()
        case .controls: ControlsPage()
        case .options: OptionsPage()
        case .objectives: ObjectivesPage()
        case .radar: RadarPage()
        case .match: MatchPage()
        case .heart: HeartPage()
        }
    }
}

/// The workout's minute of warning before it ends by itself (no game played
/// for a while: WorkoutManager.gameTick), over every page: the watch taps as it
/// comes, and a touch keeps the workout going.
struct WorkoutEndingBanner: View {
    @EnvironmentObject var workout: WorkoutManager

    var body: some View {
        if let endsAt = workout.endsAt {
            VStack(spacing: 6) {
                Text("No game for a while")
                    .font(.caption2)
                    .foregroundStyle(BondPalette.dim)
                HStack(spacing: 4) {
                    Text("Workout ends in")
                    Text(endsAt, style: .timer).monospacedDigit()
                }
                .font(.footnote.weight(.semibold))
                .lineLimit(1)
                .minimumScaleFactor(0.7)
                Button("Keep going") { workout.touched() }
                    .tint(BondPalette.lcd)
                    .accessibilityHint("The workout goes on")
            }
            .padding(10)
            .background(.black.opacity(0.85), in: RoundedRectangle(cornerRadius: 16))
            .overlay(RoundedRectangle(cornerRadius: 16).stroke(BondPalette.lcd.opacity(0.5), lineWidth: 1))
            .padding(.horizontal, 10)
        }
    }
}

/// Settings (owner 2026-12-11: the one long list scrolled too far): a short
/// menu of screens, with the link and what the watch holds from the game on it
struct SettingsView: View {
    @EnvironmentObject var settings: WatchSettings
    @EnvironmentObject var link: CompanionLink
    @EnvironmentObject var workout: WorkoutManager

    var body: some View {
        List {
            Section {
                NavigationLink { FaceSettings() } label: { Label("Bond's Watch", systemImage: "watchface.applewatch.case") }
                NavigationLink { PagesSettings() } label: { Label("Pages", systemImage: "rectangle.stack") }
                NavigationLink { LookSettings() } label: { Label("Look", systemImage: "paintpalette") }
                NavigationLink { SoundSettings() } label: { Label("Sound", systemImage: "speaker.wave.2") }
                NavigationLink { TapsSettings() } label: { Label("Taps", systemImage: "hand.tap") }
                NavigationLink { WorkoutSettings() } label: { Label("Workout", systemImage: "figure.run") }
                NavigationLink { DemoSettings() } label: { Label("Demo", systemImage: "play.rectangle") }
            }
            Section("Link") {
                LabeledContent("iPhone", value: link.phoneReachable ? "Connected" : "Not reachable")
                LabeledContent("Game", value: link.demo ? "Demo" : link.inGame ? link.state.mode.title : (link.connected ? "In the menus" : "None"))
            }
            Section {
                LabeledContent("Pause music", value: link.assets.theme)
                LabeledContent("Sound effects", value: link.assets.sounds)
                LabeledContent("Game font", value: link.assets.fonts)
                LabeledContent("Demo guns", value: link.assets.demoModels)
            } header: {
                Text("From the game")
            } footer: {
                Text("What this watch keeps of your game's own: it renders them from its ROM and sends each once, as soon as it is open (the theme takes a minute or so). Not yet: open the game with the iPhone app in reach.")
            }
        }
        .navigationTitle("Settings")
    }
}

struct FaceSettings: View {
    @EnvironmentObject var settings: WatchSettings
    @EnvironmentObject var link: CompanionLink

    var body: some View {
        List {
            Section {
                // top to bottom, as on the face
                NavigationLink {
                    FaceLineSettings()
                } label: {
                    LabeledContent("Top line", value: settings.line(inGame: false).title)
                }
                ForEach([FaceSlot.topLeft, .topRight, .top1, .top2, .top3]) { slotLink($0) }
                NavigationLink {
                    FaceHeaderSettings()
                } label: {
                    LabeledContent("Over the clock", value: settings.header(inGame: false).title)
                }
                ForEach([FaceSlot.bottom1, .bottom2, .bottom3]) { slotLink($0) }
                ForEach([FaceSlot.bottomLeft, .bottomRight]) { slotLink($0) }
                Button("Default readings") { settings.face = [:] }
            } header: {
                Text("Bond's Watch")
            } footer: {
                Text("What each reading shows standing by and in a game. A row with Nothing in a slot closes up; the pairs are small, between the arcs' ends. A long press on the face opens Settings.")
            }
        }
        .navigationTitle("Bond's Watch")
    }

    private func slotLink(_ slot: FaceSlot) -> some View {
        NavigationLink {
            FaceSlotSettings(slot: slot)
        } label: {
            LabeledContent(slot.title, value: summary(slot))
        }
    }

    /// "Heart rate" or "Move / Kills"
    private func summary(_ slot: FaceSlot) -> String {
        let standby = settings.reading(slot, inGame: false), game = settings.reading(slot, inGame: true)
        return standby == game ? standby.title : standby.title + " / " + game.title
    }
}

struct PagesSettings: View {
    @EnvironmentObject var settings: WatchSettings
    @EnvironmentObject var link: CompanionLink

    var body: some View {
        List {
            Section {
                ForEach(settings.order) { page in
                    HStack {
                        Toggle(isOn: Binding(get: { page == .bond || settings.isOn(page) },
                                             set: { settings.setOn(page, $0) })) {
                            Label(page.title, systemImage: page.symbol)
                        }
                        .disabled(page == .bond)
                    }
                    .swipeActions(edge: .leading) {
                        Button { settings.move(page, by: -1) } label: { Image(systemName: "arrow.up") }.tint(.blue)
                    }
                    .swipeActions(edge: .trailing) {
                        Button { settings.move(page, by: 1) } label: { Image(systemName: "arrow.down") }.tint(.blue)
                    }
                }
                Toggle("Only the mode's pages", isOn: $settings.fitPages)
            } header: {
                Text("Pages")
            } footer: {
                Text("Swipe a page right to move it up, left to move it down. GoldenEye's own watch pages (status, controls, options, objectives) show in missions and turn with the game's watch while it is up; the radar and score show in multiplayer.")
            }
        }
        .navigationTitle("Pages")
    }
}

struct LookSettings: View {
    @EnvironmentObject var settings: WatchSettings
    @EnvironmentObject var link: CompanionLink

    var body: some View {
        List {
            Section {
                Picker("Background", selection: $settings.faceBackground) {
                    ForEach(FaceBackground.allCases) { Text($0.title).tag($0) }
                }
                Picker("Font", selection: $settings.gameFont) {
                    Text("Watch").tag(false)
                    Text("Game").tag(true)
                }
            } header: {
                Text("Look")
            } footer: {
                Text("Game watch (the default) puts every page on the green screen of GoldenEye's own watch, with the guns and controllers as holograms; Black or Gradient go behind Bond's Watch. Font: the game's letters (the default), or the watch's own crisp ones; the game's are as your game draws them now (the N64's, the HD pack's or the XBLA release's); a game sends them once it talks to the watch, and the watch keeps the last ones.")
            }
        }
        .navigationTitle("Look")
    }
}

struct SoundSettings: View {
    @EnvironmentObject var settings: WatchSettings
    @EnvironmentObject var link: CompanionLink

    var body: some View {
        List {
            Section {
                Toggle("Sound effects", isOn: $settings.soundEffects)
                if settings.soundEffects { volumeRow("Effects volume", $settings.soundsVolume) }
                Toggle("Pause music", isOn: $settings.pauseMusic)
                    .onChange(of: settings.pauseMusic) { _, _ in link.updateMusic() }
                if settings.pauseMusic {
                    volumeRow("Music volume", $settings.musicVolume)
                    Toggle("Muted in a game", isOn: $settings.musicMuted)
                        .onChange(of: settings.musicMuted) { _, _ in link.updateMusic() }
                    if !link.liveGame && link.musicReady {
                        Button(link.musicOn ? "Stop the theme" : "Play the theme") { link.toggleMusic() }
                    }
                }
            } header: {
                Text("Sound")
            } footer: {
                Text("Sound effects: the game's own watch sounds as you turn the pages, touch their buttons, change a setting and press Bond's watch. Pause music: GoldenEye's watch theme on this watch while the game's watch is up; the speaker in Bond's Watch's bottom right corner mutes it. Outside a game the same speaker plays and stops it. The volumes set each against the other; the watch's own volume sits over both. Your game renders both from its ROM the first time (the theme takes a minute or so) and sends them once.")
            }
        }
        .navigationTitle("Sound")
    }

    /// a level in tenths: the crown or - / + moves it, and the percent shows where it is
    private func volumeRow(_ title: String, _ value: Binding<Double>) -> some View {
        VStack(alignment: .leading, spacing: 2) {
            Text("\(title) \(Int((value.wrappedValue * 100).rounded()))%").font(.footnote)
            Slider(value: value, in: 0.1...1, step: 0.1) { Text(title) }
        }
    }
}

struct TapsSettings: View {
    @EnvironmentObject var settings: WatchSettings
    @EnvironmentObject var link: CompanionLink

    var body: some View {
        List {
            Section("Taps") {
                Toggle("When hit", isOn: $settings.tapHit)
                Toggle("Low health", isOn: $settings.tapLowHealth)
                Toggle("A kill", isOn: $settings.tapKill)
                Toggle("Killed", isOn: $settings.tapDeath)
            }
        }
        .navigationTitle("Taps")
    }
}

struct WorkoutSettings: View {
    @EnvironmentObject var settings: WatchSettings
    @EnvironmentObject var workout: WorkoutManager

    var body: some View {
        List {
            Section {
                Picker("Start by itself", selection: $settings.workoutStart) {
                    ForEach(WorkoutStart.allCases) { Text($0.title).tag($0) }
                }
                if workout.running {
                    Button("End workout", role: .destructive) { workout.end() }
                }
            } header: {
                Text("Workout")
            } footer: {
                Text("A Fitness Gaming workout keeps the app up, measures your heart rate, and keeps the iPhone app passing a Quest or a PC on to the watch with the phone locked. Quest & PC (the default): it starts by itself only then, when you leave the iPhone app while it passes a game on. Every game: any game starts one. Off: only the Heart page or the Action Button starts one. It ends by itself 5 minutes after the game closes, or 10 at its menus or paused; the watch taps a minute before, and Keep going holds it. Fitness saves it to your last play.")
            }
        }
        .navigationTitle("Workout")
    }
}

struct DemoSettings: View {
    @EnvironmentObject var settings: WatchSettings
    @EnvironmentObject var link: CompanionLink

    var body: some View {
        List {
            Section {
                Toggle("Demo data", isOn: $settings.demoData)
                    .onChange(of: settings.demoData) { _, _ in link.demoTick() }
            } header: {
                Text("Demo")
            } footer: {
                Text("With no game in a level, GoldenEye's watch pages show a made-up mission: a PP7 in hand, objectives, a briefing. Bond's Watch stays your watch. A game in a level takes over at once, and sends the guns the demo has no model of yet.")
            }
        }
        .navigationTitle("Demo")
    }
}

/// one reading's picks: standing by, and in a game
struct FaceSlotSettings: View {
    @EnvironmentObject var settings: WatchSettings
    let slot: FaceSlot

    var body: some View {
        List {
            Picker("Standing by", selection: Binding(get: { settings.reading(slot, inGame: false) },
                                                     set: { settings.setReading(slot, inGame: false, $0) })) {
                ForEach(Reading.choices(inGame: false)) { Text($0.title).tag($0) }
            }
            Picker("In a game", selection: Binding(get: { settings.reading(slot, inGame: true) },
                                                   set: { settings.setReading(slot, inGame: true, $0) })) {
                ForEach(Reading.choices(inGame: true)) { Text($0.title).tag($0) }
            }
        }
        .navigationTitle(slot.title)
    }
}

/// over the clock: the status (the stage in a game), a crosshair, or nothing
struct FaceHeaderSettings: View {
    @EnvironmentObject var settings: WatchSettings

    var body: some View {
        List {
            Picker("Standing by", selection: Binding(get: { settings.header(inGame: false) },
                                                     set: { settings.setHeader(inGame: false, $0) })) {
                ForEach(FaceHeader.allCases) { Text($0.title).tag($0) }
            }
            Picker("In a game", selection: Binding(get: { settings.header(inGame: true) },
                                                   set: { settings.setHeader(inGame: true, $0) })) {
                ForEach(FaceHeader.allCases) { Text($0.title).tag($0) }
            }
        }
        .navigationTitle("Over the clock")
    }
}

struct FaceLineSettings: View {
    @EnvironmentObject var settings: WatchSettings

    var body: some View {
        List {
            Picker("Standing by", selection: Binding(get: { settings.line(inGame: false) },
                                                     set: { settings.setLine(inGame: false, $0) })) {
                ForEach(FaceLine.allCases) { Text($0.title).tag($0) }
            }
            Picker("In a game", selection: Binding(get: { settings.line(inGame: true) },
                                                   set: { settings.setLine(inGame: true, $0) })) {
                ForEach(FaceLine.allCases) { Text($0.title).tag($0) }
            }
        }
        .navigationTitle("Top line")
    }
}

/// double tap (watchOS 11, Series 9 / Ultra 2 and later) presses the button
struct DoubleTapPresses: ViewModifier {
    func body(content: Content) -> some View {
        if #available(watchOS 11.0, *) {
            content.handGestureShortcut(.primaryAction)
        } else {
            content
        }
    }
}

/// the watch theme's speaker on the pages' toolbar, in the gear's place: the
/// mute while the game's watch is up, the stop while it plays outside a game
struct MusicMuteButton: View {
    @EnvironmentObject var link: CompanionLink

    var body: some View {
        Button { link.toggleMusic() } label: {
            Image(systemName: link.musicOn ? "speaker.wave.2.fill" : "speaker.slash.fill")
        }
    }
}

/// A page's content at its own height, shrunk whole when that is more than
/// `height`: the pages fit the screen, none scrolls
struct FitHeight: ViewModifier {
    var height: CGFloat
    @State private var natural: CGFloat = 0

    func body(content: Content) -> some View {
        content
            .fixedSize(horizontal: false, vertical: true)
            .background(GeometryReader { g in
                Color.clear
                    .onAppear { natural = g.size.height }
                    .onChange(of: g.size.height) { _, now in natural = now }
            })
            .scaleEffect(natural > height ? height / natural : 1)
            .frame(maxHeight: height)
    }
}

/// The pages' strip along the bottom of every page, as GoldenEye's own watch
/// has its tabs under the screen: a segment a page, the current one lit with
/// its name under it (owner and the designer, 2026-12-06; the dots it replaces
/// sat over the arcs). A touch on a segment turns to its page: the first is
/// Bond's Watch.
struct PageStrip: View {
    var pages: [Page]
    var current: Page
    var turn: (Page) -> Void
    @Environment(\.isLuminanceReduced) private var dim

    var body: some View {
        GeometryReader { g in
            let w = g.size.width, h = g.size.height
            let width = w * 0.44
            let gap = w * 0.018
            let n = max(pages.count, 1)
            let seg = (width - gap * CGFloat(n - 1)) / CGFloat(n)
            let at = pages.firstIndex(of: current) ?? 0
            let markX = w * 0.5 - width / 2 + (seg + gap) * CGFloat(at) + seg / 2
            ZStack {
                HStack(spacing: gap) {
                    ForEach(pages) { page in
                        Button { turn(page) } label: {
                            Rectangle()
                                .fill(BondPalette.lcd.opacity(page == current ? 1 : 0.35))
                                .frame(height: page == current ? 3 : 1.5)
                                .frame(maxWidth: .infinity, minHeight: h * 0.09)   // a touch's height
                                .contentShape(Rectangle())
                        }
                        .buttonStyle(.plain)
                    }
                }
                .frame(width: width)
                .shadow(color: BondPalette.lcd.opacity(0.5), radius: 2)
                .position(x: w / 2, y: h * 0.915)
                Text(current.tab)
                    .gameFont(h * 0.028, .semibold)
                    .tracking(1)
                    .fixedSize()
                    .foregroundStyle(BondPalette.lcd.opacity(0.85))
                    .position(x: markX, y: h * 0.952)
                .animation(.easeOut(duration: 0.2), value: at)
                .allowsHitTesting(false)
            }
            .opacity(dim ? 0.5 : 1)
        }
        .ignoresSafeArea()
    }
}

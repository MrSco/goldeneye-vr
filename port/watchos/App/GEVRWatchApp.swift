// GoldenEye VR on the Apple Watch (docs/apple-watch.md): pages turned with
// the Digital Crown or a swipe (our own pager: no page dots), the player's own
// pick and order of them, and Settings.
import SwiftUI
import WatchKit

@main
struct GEVRWatchApp: App {
    @StateObject private var link = CompanionLink.shared
    @StateObject private var workout = WorkoutManager.shared
    @StateObject private var settings = WatchSettings.shared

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
    }
}

struct RootView: View {
    @EnvironmentObject var link: CompanionLink
    @EnvironmentObject var settings: WatchSettings
    /// the page at the top of the pager (nil only for a moment, between pages)
    @State private var current: Page? = .bond
    @State private var heights: [Page: CGFloat] = [:]
    @State private var showSettings = false

    private var selection: Page { current ?? .bond }

    var body: some View {
        let pages = settings.pages(for: link.state.mode, connected: link.inGame)
        NavigationStack {
            // The pages one under another, turned with the Digital Crown or a swipe
            // as watchOS's vertical TabView turns them, but without its page dots
            // (they sat over Bond's Watch's right arc, and it has no public way to
            // hide them). A page taller than the screen scrolls to its end first.
            GeometryReader { geo in
                let screen = geo.size
                ScrollView(.vertical) {
                    VStack(spacing: 0) {
                        ForEach(pages) { page in
                            pageView(page, screen: screen)
                        }
                    }
                    .scrollTargetLayout()
                }
                .scrollIndicators(.hidden)
                .scrollPosition(id: $current, anchor: .top)
                .scrollTargetBehavior(PageTurns(heights: pages.map { heights[$0] ?? screen.height }))
                .onPreferenceChange(PageHeights.self) { heights = $0 }
                .ignoresSafeArea()
            }
            .ignoresSafeArea()
            .background(Color.black)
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
        // simulator screenshots: SIMCTL_CHILD_GEVR_WATCH_PAGE=heart (a page) or =settings
        .onAppear {
            let want = ProcessInfo.processInfo.environment["GEVR_WATCH_PAGE"] ?? ""
            DispatchQueue.main.asyncAfter(deadline: .now() + 2) {   // as a swipe would, once it is up
                if want == "settings" { showSettings = true } else if let page = Page(rawValue: want) { turn(to: page) }
            }
        }
        #endif
        .onChange(of: pages) { _, now in
            if !now.contains(selection), let first = now.first { current = first }
        }
        .onChange(of: link.inGame) { _, playing in
            // a game starting: its first page (Bond's Watch with health and armor),
            // wherever the workout was started from
            if playing, let first = pages.first { turn(to: first) }
        }
    }

    private func turn(to page: Page) {
        withAnimation { current = page }
    }

    /// one page, a screen high (taller when its content is), on its own background;
    /// below the toolbar's buttons on every page but Bond's Watch
    private func pageView(_ page: Page, screen: CGSize) -> some View {
        let bond = page == .bond
        let grows = page == .objectives || page == .heart
        return view(for: page)
            .padding(.top, bond ? 0 : screen.height * 0.15)
            .padding(.bottom, bond ? 0 : screen.height * 0.05)
            .frame(width: screen.width)
            .frame(minHeight: screen.height, maxHeight: grows ? nil : screen.height)
            .background(bond ? settings.faceFill : AnyShapeStyle(Color.black))
            .background(GeometryReader { g in Color.clear.preference(key: PageHeights.self, value: [page: g.size.height]) })
            .id(page)
    }

    @ToolbarContentBuilder
    private var toolbar: some ToolbarContent {
        ToolbarItem(placement: .topBarLeading) {
            Button { showSettings = true } label: { Image(systemName: "gearshape") }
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
                if settings.pages(for: link.state.mode, connected: link.inGame).contains(page) { turn(to: page) }
            }, openNext: {
                let pages = settings.pages(for: link.state.mode, connected: link.inGame)
                if let i = pages.firstIndex(of: .bond), i + 1 < pages.count { turn(to: pages[i + 1]) }
            })
        case .radar: RadarPage()
        case .weapon: WeaponPage()
        case .objectives: ObjectivesPage()
        case .match: MatchPage()
        case .heart: HeartPage()
        }
    }
}

struct SettingsView: View {
    @EnvironmentObject var settings: WatchSettings
    @EnvironmentObject var link: CompanionLink
    @EnvironmentObject var workout: WorkoutManager

    var body: some View {
        List {
            Section {
                // top to bottom, as on the face
                ForEach([FaceSlot.topLeft, .topRight, .top1, .top2, .top3]) { slotLink($0) }
                NavigationLink {
                    FaceHeaderSettings()
                } label: {
                    LabeledContent("Over the clock", value: settings.header(inGame: false).title)
                }
                ForEach([FaceSlot.bottom1, .bottom2, .bottom3]) { slotLink($0) }
                NavigationLink {
                    FaceLineSettings()
                } label: {
                    LabeledContent("Bottom line", value: settings.line(inGame: false).title)
                }
                ForEach([FaceSlot.bottomLeft, .bottomRight]) { slotLink($0) }
                Picker("Background", selection: $settings.faceBackground) {
                    ForEach(FaceBackground.allCases) { Text($0.title).tag($0) }
                }
                Button("Default readings") { settings.face = [:] }
            } header: {
                Text("Bond's Watch")
            } footer: {
                Text("What each reading shows standing by and in a game. A row with Nothing in a slot closes up; the pairs are small, between the arcs' ends. A long press on the face opens these settings.")
            }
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
                Text("Swipe a page right to move it up, left to move it down. The radar and score show in multiplayer, the objectives in missions.")
            }
            Section("Taps") {
                Toggle("When hit", isOn: $settings.tapHit)
                Toggle("Low health", isOn: $settings.tapLowHealth)
                Toggle("A kill", isOn: $settings.tapKill)
                Toggle("Killed", isOn: $settings.tapDeath)
            }
            Section {
                Toggle("Workout with a game", isOn: $settings.autoWorkout)
                if workout.running {
                    Button("End workout", role: .destructive) { workout.end() }
                }
            } header: {
                Text("Workout")
            } footer: {
                Text("A game starts a Fitness Gaming workout: the app stays up, your heart rate is measured, and the iPhone app relays a Quest or a PC to the watch with the phone locked.")
            }
            Section("Link") {
                LabeledContent("iPhone", value: link.phoneReachable ? "Connected" : "Not reachable")
                LabeledContent("Game", value: link.inGame ? link.state.mode.title : (link.connected ? "In the menus" : "None"))
            }
        }
        .navigationTitle("Settings")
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
        .navigationTitle("Bottom line")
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

/// each page's height, measured, for the pager's stops
struct PageHeights: PreferenceKey {
    static var defaultValue: [Page: CGFloat] = [:]
    static func reduce(value: inout [Page: CGFloat], nextValue: () -> [Page: CGFloat]) {
        value.merge(nextValue()) { $1 }
    }
}

/// Where a crown turn or a swipe comes to rest: a page's top, or (a page taller
/// than the screen) anywhere in it down to its end, one page at a time.
struct PageTurns: ScrollTargetBehavior {
    var heights: [CGFloat]

    func updateTarget(_ target: inout ScrollTarget, context: TargetContext) {
        let screen = context.containerSize.height
        guard screen > 0, !heights.isEmpty else { return }
        let end = max(0, context.contentSize.height - screen)
        var stops: [CGFloat] = []      // the tops, and a tall page's last screen
        var tall: [ClosedRange<CGFloat>] = []
        var top: CGFloat = 0
        for h in heights {
            stops.append(min(top, end))
            if h > screen + 1 {
                stops.append(min(top + h - screen, end))
                tall.append(top...min(top + h - screen, end))
            }
            top += h
        }
        let from = context.originalTarget.rect.minY
        let y = target.rect.minY
        // inside a tall page, where the gesture began: rest where it stops
        if tall.contains(where: { $0.contains(y) && $0.contains(from) }) { return }
        let v = context.velocity.dy
        let pick: CGFloat
        if v > 0 {
            pick = stops.first { $0 > from + 1 } ?? stops.last ?? 0
        } else if v < 0 {
            pick = stops.last { $0 < from - 1 } ?? stops.first ?? 0
        } else {
            pick = stops.min { abs($0 - y) < abs($1 - y) } ?? 0
        }
        target.rect.origin.y = pick
    }
}

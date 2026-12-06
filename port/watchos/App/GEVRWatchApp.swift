// GoldenEye VR on the Apple Watch (docs/apple-watch.md): pages turned with
// the Digital Crown or a swipe, the player's own pick and order of them, and
// Settings at the end.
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
    @State private var selection: Page = .bond
    @State private var showSettings = false

    var body: some View {
        let pages = settings.pages(for: link.state.mode, connected: link.inGame)
        NavigationStack {
            TabView(selection: $selection) {
                ForEach(pages) { page in
                    view(for: page)
                        .tag(page)
                        .containerBackground(page == .bond ? BondPalette.bezel.gradient : Color.black.gradient, for: .tabView)
                }
            }
            .tabViewStyle(.verticalPage)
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
                if want == "settings" { showSettings = true } else if let page = Page(rawValue: want) { withAnimation { selection = page } }
            }
        }
        #endif
        .onChange(of: pages) { _, now in
            if !now.contains(selection), let first = now.first { selection = first }
        }
        .onChange(of: link.inGame) { _, playing in
            // a game starting: its first page (Bond's Watch with health and armor),
            // wherever the workout was started from
            if playing, let first = pages.first { selection = first }
        }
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
                if settings.pages(for: link.state.mode, connected: link.inGame).contains(page) {
                    withAnimation { selection = page }
                }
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
                ForEach(FaceSlot.allCases) { slot in
                    NavigationLink {
                        FaceSlotSettings(slot: slot)
                    } label: {
                        LabeledContent(slot.title, value: summary(slot))
                    }
                }
                NavigationLink {
                    FaceLineSettings()
                } label: {
                    LabeledContent("Bottom line", value: settings.line(inGame: false).title)
                }
                Button("Default readings") { settings.face = [:] }
            } header: {
                Text("Bond's Watch")
            } footer: {
                Text("What each reading shows standing by and in a game. The four corners are small, outside the arcs. A long press on the face opens these settings.")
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

// The watch's side of the companion (docs/apple-watch.md): the game's packets
// from the iPhone (its own game, or a Quest/PC/TV's through the phone's relay),
// the taps on the wrist, and the answers back (heart rate, the Action Button).
import Combine
import Foundation
import SwiftUI
import WatchConnectivity
import WatchKit
import WidgetKit

@MainActor
final class CompanionLink: NSObject, ObservableObject {
    static let shared = CompanionLink()

    @Published private(set) var state = GameState.idle
    @Published private(set) var objectives: [Objective] = []
    /// the game's inventory and the mission's briefing (GoldenEye's own watch pages)
    @Published private(set) var inventory: [InventoryItem] = []
    @Published private(set) var briefing: Briefing?
    /// items' 3D models as the game draws them on its watch, asked for as pages show them
    @Published private(set) var models: [Int: ItemModel] = [:]
    /// the game's pictures (GamePicture: the crosshair, the radar's disc, arena photos,
    /// portraits), by their key (AskKind.key), asked for as pages show them
    @Published private(set) var pictures: [Int: GamePicture] = [:]
    /// a match's players, best first (GevrCompanionScores)
    @Published private(set) var scores: [PlayerScore] = []
    @Published private(set) var lastHeard = Date.distantPast
    /// the pages show DemoData: the setting on and no game in a level
    @Published private(set) var demo = false
    /// the talking game's watch theme hash, from its menus or a level (the
    /// demo's state stands in for the menus' own, so it is kept apart), 0: none
    private var gameMusicHash: UInt16 = 0
    private var demoSeconds = 0
    private var demoHand = DemoData.inventory[1]
    @Published private(set) var phoneReachable = false
    /// the mission that ended last: Bond's Watch's line outside a game
    @Published private(set) var lastMission = LastMission.load()

    let settings = WatchSettings.shared
    let workout = WorkoutManager.shared

    private var commandSeq: UInt8 = 0
    private var command: UInt8 = 0
    private var arg: UInt8 = 0
    private var argItem: UInt8 = 0
    private var pressAt = Date.distantPast
    private var wantedModels: [Int] = []          // asked for by the pages, in order (keys: AskKind.key)
    private var asks: [Int: Int] = [:]            // each key's asks of this game: one that never comes stops at 8
    private var fontsCame: Set<Int> = []          // the game's fonts this game has sent (Font: Game)
    private var modelAsked = -1, modelAskedAt = Date.distantPast
    private var demoAsks: [Int: Int] = [:]        // the demo's models asked for of a game (nextDemoModel)
    private var modelParts: [Int: (hash: UInt16, parts: Int, got: [Int: Data])] = [:]
    private var seq: UInt16 = 0
    private var lastHitTap = Date.distantPast
    private var lowWarned = false
    private var snapshotSavedAt = Date.distantPast
    private var reloadedMode: GameMode?
    private var reloadedBattery = -1
    private var heartSentAt = Date.distantPast
    private var musicAskedAt = Date.distantPast
    let music = WatchMusic.shared
    /// the game's watch's sound effects (WatchSounds), asked for as the music is
    let sounds = WatchSounds.shared
    private var soundsAskedAt = Date.distantPast
    private var soundsAsks = 0
    /// outside a game: the theme played by hand (the speaker on Bond's Watch)
    @Published private(set) var musicByHand = false
    /// what this watch holds of the game's own (Settings -> From the game), refreshed each second
    @Published private(set) var assets = AssetStatus()

    /// a game that has said nothing for 6 s is gone (the phone locked, the game quit; one at
    /// its menus or quitting a level says so). 3 s was too short for the link: a model's
    /// parts on their way held the states back, and the face left the game (2026-12-08)
    var connected: Bool { Date().timeIntervalSince(lastHeard) < 6 }
    /// so long without a word that the next game may be another (its letters others)
    private var longGone: Bool { Date().timeIntervalSince(lastHeard) > 30 }
    /// the pages have a mission to show: a game's, or the demo's
    var inGame: Bool { demo || (connected && state.mode.inGame) }
    /// the match's stage for the Radar and Match pages: the demo's own beside its mission
    var matchStage: Int { demo ? DemoData.arenaStage : state.stage }
    var matchStageName: String { demo ? DemoData.arenaName : state.stageName }
    /// a real game in a level: what reaches a game, the workout and the complications
    var liveGame: Bool { !demo && connected && state.mode.inGame }
    /// what the game is doing, for the workout's end (WorkoutManager.gameTick)
    var activity: GameActivity {
        liveGame ? (state.paused ? .paused : .playing) : (connected ? .menus : .gone)
    }

    func start() {
        guard WCSession.isSupported() else { return }
        WCSession.default.delegate = self
        WCSession.default.activate()
        Timer.scheduledTimer(withTimeInterval: 1, repeats: true) { [weak self] _ in
            Task { @MainActor in self?.tick() }
        }
    }

    /// the Action Button (or the Watch button on the page): the in-game watch
    func pressWatchButton() {
        // the game's watch going up, or down: its own sound (a game without the pages says paused)
        if liveGame { sounds.play(gameWatchUp ? .watchOff : .watchOn) }
        run(.watch)
        WKInterfaceDevice.current().play(.click)
    }

    /// a page turned here turns the game's watch, while it is up (Page.gameIndex)
    func turnGamePage(_ index: Int) {
        run(.page, arg: UInt8(clamping: index))
    }

    /// the Weapons page's pick: the game checks the line still holds that item
    func equip(_ line: InventoryItem) {
        sounds.play(.beep)   // as the game's watch equips (options.c)
        run(.equip, arg: UInt8(clamping: line.id), item: UInt8(clamping: line.item))
        WKInterfaceDevice.current().play(.click)
    }

    /// the mission status page's abort, confirmed on the watch
    func abortMission() {
        sounds.play(.beep)
        run(.abort)
        WKInterfaceDevice.current().play(.stop)
    }

    /// a key's model or picture is here
    private func have(_ key: Int) -> Bool { key > 0xFF ? pictures[key] != nil : models[key] != nil }

    /// a page shows an item (or a picture, by its key): its model, asked for
    /// unless it is here (one at a time, see askModel)
    func wantModel(_ item: Int) {
        guard item > 1, !have(item), !wantedModels.contains(item) else { return }   // 0 none, 1 unarmed
        if demo {
            // the demo: what a game sent before
            if item > 0xFF {
                if let data = ModelCache.data(item), let picture = GamePicture(data) { pictures[item] = picture }
            } else if let model = ModelCache.load(item) {
                models[item] = model
            }
            return
        }
        wantedModels.append(item)
        askModel()
    }

    /// The game draws one asked-for model at a time, and the relay passes on only the newest
    /// press: so one ask at a time, again after 3 s if it never came, and never within 0.6 s
    /// of a real press (an equip must reach the game before an ask takes its place).
    private func askModel() {
        // the pages' asks go to a game in a level; the demo's to any game talking,
        // its menus too (gevr_companion_game.c gevrCompanionMenuDraw)
        // (and the fonts, with Font: Game, to any game talking: its menus too)
        let page = liveGame ? wantedModels.first(where: { !have($0) && asks[$0, default: 0] < 8 }) : nil
        guard let item = page ?? (connected ? nextFont() ?? nextDemoModel() : nil) else { return }
        let now = Date()
        guard now.timeIntervalSince(pressAt) > 0.6, now.timeIntervalSince(musicAskedAt) > 1,
              now.timeIntervalSince(soundsAskedAt) > 1 else { return }
        if modelAsked == item && now.timeIntervalSince(modelAskedAt) < 3 { return }
        if page == nil && item >> 8 != AskKind.font.rawValue { demoAsks[item, default: 0] += 1 }
        asks[item, default: 0] += 1
        modelAsked = item
        modelAskedAt = now
        commandSeq &+= 1
        command = WatchCommand.model.rawValue
        arg = UInt8(item >> 8)             // the ask's kind (AskKind); an item's 0
        argItem = UInt8(item & 0xFF)
        send()
    }

    /// Font: Game: each of the game's fonts once a game (another game, another art
    /// set: other letters), again after 3 s while it never came, 8 times at most
    private func nextFont() -> Int? {
        guard settings.gameFont else { return nil }
        return GameFonts.Which.allCases.map { AskKind.font.key($0.rawValue) }
            .first { !fontsCame.contains($0) && asks[$0, default: 0] < 8 }
    }

    private func modelPart(item: Int, part: Int, parts: Int, hash: UInt16, data: Data) {
        var entry = modelParts[item] ?? (hash, parts, [:])
        if entry.hash != hash || entry.parts != parts { entry = (hash, parts, [:]) }   // a newer capture
        entry.got[part] = data
        if modelAsked == item { modelAskedAt = Date() }   // on its way: no new ask while its parts come
        guard entry.got.count == parts else { modelParts[item] = entry; return }
        modelParts[item] = nil
        let whole = (0..<parts).reduce(into: Data()) { $0.append(entry.got[$1] ?? Data()) }
        if item == Int(WatchMusicAsk.item) {   // the music, straight from a game (the phone sends it as a file)
            if music.store(whole, hash: gameMusicHash) { updateMusic() }
            return
        }
        if item == Int(WatchSounds.item) {     // the sound effects, kept under the hash they carry
            sounds.store(whole)
            return
        }
        switch AskKind(rawValue: item >> 8) {
        case .font:
            fontsCame.insert(item)
            GameFonts.shared.store(item & 0xFF, whole)
        case .picture, .portrait:
            if let picture = GamePicture(whole) {
                pictures[item] = picture
                ModelCache.save(item, whole)   // the demo's, later
            }
        default:
            if let model = ItemModel(whole) {
                models[item] = model
                ModelCache.save(item, whole)
            }
        }
        if modelAsked == item { modelAsked = -1 }
        askModel()
    }

    /// a new press: sent now, and again with every answer until the next (the game runs each once)
    private func run(_ c: WatchCommand, arg: UInt8 = 0, item: UInt8 = 0) {
        if demo { demoRun(c, arg: Int(arg), item: Int(item)); return }
        workout.touched()   // the player is here: the workout stays
        pressAt = Date()
        commandSeq &+= 1
        command = c.rawValue
        self.arg = arg
        argItem = item
        send()
    }

    /// to the phone: the heart rate and the newest press
    private func answer() -> Data {
        seq &+= 1
        return Packet.fromWatch(heartRate: workout.heartRate, commandSeq: commandSeq, command: command,
                                arg: arg, argItem: argItem, seq: seq)
    }

    private func send() {
        let session = WCSession.default
        guard session.activationState == .activated, session.isReachable else { return }
        session.sendMessageData(answer(), replyHandler: nil, errorHandler: nil)
    }

    private func tick() {
        phoneReachable = WCSession.default.isReachable
        if !demo && !connected && state.mode != .idle {
            missionEnded(state)
            state = .idle   // the game stopped talking: back to the watch face's own arcs
        }
        if longGone && (!fontsCame.isEmpty || !asks.isEmpty || soundsAsks > 0) {   // the next game's letters may be others
            // (not after a few quiet seconds: the fonts came again and again, and held the link)
            fontsCame = []
            asks = [:]
            soundsAsks = 0
        }
        demoTick()
        NextEvent.shared.refresh(force: false)
        // the heart rate every 5 s while it is measured (the reply to each game packet carries it too)
        if workout.heartRate > 0, Date().timeIntervalSince(heartSentAt) > 5 {
            heartSentAt = Date()
            send()
        }
        workout.gameTick(activity)
        askModel()
        askMusic()
        askSounds()
        updateMusic()
        let now = assetStatus()
        if now != assets { assets = now }
        saveSnapshot(force: false)
    }

    fileprivate func received(_ data: Data) {
        guard let packet = Packet.decode(data) else { return }
        lastHeard = Date()
        switch packet {
        case .state(let s):
            gameMusicHash = s.musicHash
            if demo {
                guard s.mode.inGame else { break }   // the demo stays while the game is at its menus
                leaveDemo()
            }
            let wasInGame = state.mode.inGame
            taps(from: state, to: s)
            // a page turned in a paused game (from the headset): play, for the workout
            if s.mode.inGame && s.watchPage != nil && s.watchPage != state.watchPage { workout.touched() }
            if state.mode.inGame && (!s.mode.inGame || s.stage != state.stage) { missionEnded(state) }
            if s != state { state = s }
            updateMusic()
            if !s.mode.inGame {
                // the menus' states come once a second: parts on their way stay
                // (the demo's guns come from the menus); a level's are dropped
                if wasInGame { modelParts = [:] }
                if !objectives.isEmpty { objectives = [] }
                if !inventory.isEmpty { inventory = [] }
                if briefing != nil { briefing = nil }
                if !scores.isEmpty { scores = [] }
                // another game, another stage or art set: models asked for afresh (the fonts too,
                // once, from a level: the art set is picked at the menus)
                if !models.isEmpty { models = [:] }
                if !pictures.isEmpty { pictures = [:] }
                if wasInGame {
                    fontsCame = []
                    asks = [:]
                }
                wantedModels = []
            }
        case .objectives(_, var list):
            #if targetEnvironment(simulator)
            // size checks: SIMCTL_CHILD_GEVR_WATCH_OBJECTIVES=6 pads the mission's list
            // with long rows to that many (the most a mission has)
            let want = Int(ProcessInfo.processInfo.environment["GEVR_WATCH_OBJECTIVES"] ?? "") ?? 0
            while list.count < want {
                list.append(Objective(id: list.count, status: list.count % 3 == 1 ? .complete : .open,
                                      text: "obtain the long-named covert item from the depot"))
            }
            #endif
            if list != objectives { objectives = list }
        case .inventory(_, let list):
            if list != inventory { inventory = list }
        case .briefing(_, let b):
            if b != briefing { briefing = b }
        case .model(let item, let part, let parts, let hash, let data):
            modelPart(item: item, part: part, parts: parts, hash: hash, data: data)
        case .scores(_, let list):
            if list != scores { scores = list }
        }
        saveSnapshot(force: false)
    }

    /// a mission's last state, kept for the face (multiplayer and spectating are not missions)
    private func missionEnded(_ last: GameState) {
        guard last.mode == .solo || last.mode == .coop, !last.stageName.isEmpty else { return }
        let mission = LastMission(stage: last.stageName, difficulty: last.difficulty, seconds: last.clockSeconds,
                                  dead: last.dead,
                                  complete: last.objectiveCount > 0 && last.objectivesDone.nonzeroBitCount >= last.objectiveCount,
                                  at: Date())
        lastMission = mission
        mission.save()
    }

    // ---- the pause music (WatchMusic) ----
    //
    // In a game the game leads: the theme plays while its watch is up, and the
    // speaker mutes it (kept). Outside one (the demo too: owner 2026-12-06, the
    // music is not the demo's) the speaker plays and stops it by hand, as a
    // watch's own feature; never on by itself, and a game coming stops it.

    /// the setting is on and a game has sent this watch the theme
    var musicReady: Bool { settings.pauseMusic && music.hash != 0 }

    /// a real game's watch is up (or, from a game without the pages, it is paused)
    private var gameWatchUp: Bool {
        liveGame && (state.watchPage != nil || (!state.hasPages && state.paused))
    }

    /// the speaker button shows: in a game while its watch is up, otherwise whenever the music is here
    var musicButton: Bool { musicReady && (!liveGame || gameWatchUp) }

    /// the speaker's look: sounding (or would be) or not
    var musicOn: Bool { liveGame ? !settings.musicMuted : musicByHand }

    /// the speaker: in a game the mute, outside one play and stop
    func toggleMusic() {
        if liveGame { settings.musicMuted.toggle() } else { musicByHand.toggle() }
        sounds.play(.choose)   // an option changed, as the game's are
        updateMusic()
    }

    func updateMusic() {
        if liveGame && musicByHand { musicByHand = false }   // a game took over: it leads now
        if !musicReady && musicByHand { musicByHand = false }
        music.update(play: !away && musicReady && (liveGame ? gameWatchUp && !settings.musicMuted : musicByHand))
    }

    /// the app off the screen (home, another app): silent, faded out at once;
    /// back, the music as it was (owner 2026-12-06: it crackled and cut off,
    /// and came back only with a touch on the speaker)
    private var away = false
    private var phaseNow = ScenePhase.active
    func appAway(_ isAway: Bool) {
        guard isAway != away else { return }
        away = isAway
        sounds.setAway(isAway)
        if isAway { music.leave() } else { updateMusic() }
    }

    /// The scene's phase. Without a workout watchOS suspends the app the
    /// moment it leaves the screen (the crown, the wrist lowered), before the
    /// phase says background: so the theme goes as it turns inactive. With the
    /// game's workout the app runs on in the background, and the theme goes
    /// when it gets there (the wrist lowered keeps it).
    func appPhase(_ phase: ScenePhase) {
        phaseNow = phase
        switch phase {
        case .active:
            // coming up, the app flickers inactive and active for a moment:
            // the theme waits for it to settle, so it starts once
            Task { @MainActor in
                try? await Task.sleep(for: .milliseconds(500))
                if self.phaseNow == .active { self.appAway(false) }
            }
        case .inactive: if !workout.running { appAway(true) }
        case .background: appAway(true)
        @unknown default: break
        }
    }

    /// asked for while the game has another theme than the one kept here (a
    /// first game, another ROM), at its menus or in a level (owner 2026-12-11:
    /// everything as the game opens, not when a mission starts; a game before
    /// v0.6.1 says its hash only in a level); again after 30 s if it never came
    /// (the game renders it for a minute or so; the phone sends it as a file, a megabyte)
    private func askMusic() {
        guard settings.pauseMusic, connected, gameMusicHash != 0, music.hash != gameMusicHash else { return }
        let now = Date()
        guard now.timeIntervalSince(musicAskedAt) > 30, now.timeIntervalSince(pressAt) > 0.6,
              now.timeIntervalSince(modelAskedAt) > 1 else { return }
        musicAskedAt = now
        commandSeq &+= 1
        command = WatchCommand.model.rawValue
        arg = 0
        argItem = WatchMusicAsk.item
        send()
    }

    /// The sound effects: asked for in a level while the game has others than
    /// the ones kept here (a first game, another ROM), and from a game at its
    /// menus (it sends no hash there) while none are kept; again after 20 s if
    /// they never came, 6 times a game at most (an older game has none to give)
    private func askSounds() {
        guard settings.soundEffects, connected, soundsAsks < 6 else { return }
        guard liveGame && state.soundsHash != 0 ? sounds.hash != state.soundsHash : sounds.hash == 0 else { return }
        let now = Date()
        guard now.timeIntervalSince(soundsAskedAt) > 20, now.timeIntervalSince(pressAt) > 0.6,
              now.timeIntervalSince(musicAskedAt) > 1, now.timeIntervalSince(modelAskedAt) > 1 else { return }
        soundsAskedAt = now
        soundsAsks += 1
        commandSeq &+= 1
        command = WatchCommand.model.rawValue
        arg = 0
        argItem = WatchSounds.item
        send()
    }

    /// Settings' From the game: each of the game's own things this watch keeps
    /// (owner 2026-12-11: show their sync as the link's iPhone and game show)
    private func assetStatus() -> AssetStatus {
        let now = Date()
        func coming(_ asked: Date, within seconds: Double) -> Bool { connected && now.timeIntervalSince(asked) < seconds }
        func parts(_ item: Int) -> String? {
            guard let p = modelParts[item], p.parts > 0 else { return nil }
            return "Coming \(p.got.count * 100 / p.parts)%"
        }
        var a = AssetStatus()
        if !settings.pauseMusic {
            a.theme = "Off"
        } else if music.hash != 0 && (gameMusicHash == 0 || music.hash == gameMusicHash) {
            a.theme = "Here"
        } else if coming(musicAskedAt, within: 120) {
            // the game renders it for a minute or so, then the iPhone hands it over as one file
            a.theme = music.hash != 0 ? "Updating" : "Coming"
        } else {
            a.theme = music.hash != 0 ? "Another game's" : "Not yet"
        }
        let soundsItem = Int(WatchSounds.item)
        if !settings.soundEffects {
            a.sounds = "Off"
        } else if let p = parts(soundsItem) {
            a.sounds = p
        } else if sounds.hash != 0 && (!liveGame || state.soundsHash == 0 || sounds.hash == state.soundsHash) {
            a.sounds = "Here"
        } else if coming(soundsAskedAt, within: 25) {
            a.sounds = sounds.hash != 0 ? "Updating" : "Coming"
        } else {
            a.sounds = sounds.hash != 0 ? "Another game's" : "Not yet"
        }
        let fonts = GameFonts.Which.allCases.filter { GameFonts.shared.has($0) }.count
        a.fonts = !settings.gameFont ? "Off" : fonts == GameFonts.Which.allCases.count ? "Here"
            : "\(fonts) of \(GameFonts.Which.allCases.count)"
        let guns = DemoData.inventory.map(\.item).filter { $0 > 1 }
        let demoItems = guns + [ControllerModel.joypad]
        let held = demoItems.filter { have($0) || ModelCache.has($0) }.count
        a.demoModels = !settings.demoData ? "Off" : held == demoItems.count ? "Here" : "\(held) of \(demoItems.count)"
        return a
    }

    /// kept under the hash the file carries: a file that lands after another game
    /// has come along is that file's game's theme, not the new one's (a game from
    /// before the header carried it: the game heard from now)
    fileprivate func receivedMusic(_ data: Data) {
        let carried = WatchMusic.carriedHash(data)
        if music.store(data, hash: carried != 0 ? carried : gameMusicHash) { updateMusic() }
    }

    // ---- the demo (DemoData) ----

    /// on with the setting while no game is in a level, off when one is or the setting is
    func demoTick() {
        if demo {
            if !settings.demoData { leaveDemo(); return }
            if state.watchPage == nil { demoSeconds += 1 }   // the mission's clock stops with the watch up
            showDemo()
        } else if settings.demoData && !(connected && state.mode.inGame) {
            demo = true
            demoSeconds = 0
            // the PP7, or the first gun this watch has a model of
            demoHand = DemoData.inventory.first { $0.item > 1 && ModelCache.has($0.item) } ?? DemoData.inventory[1]
            objectives = DemoData.objectives
            inventory = DemoData.inventory
            briefing = DemoData.briefing
            scores = DemoData.scores
            models = [:]
            pictures = [:]
            wantedModels = []
            showDemo()
        }
    }

    /// The demo's guns and controller come from a game (the app carries none of
    /// its art): with Demo data on, a game that is talking, at its menus or in a
    /// level, is asked, when the pages want nothing, for each one this watch has
    /// no model of yet, five times at most (a relay found anew drops its first
    /// press). Owner 2026-12-06: only the silenced PP7, the one a game had
    /// shown, drew; then still only it, with no level played.
    private func nextDemoModel() -> Int? {
        guard settings.demoData else { return nil }
        let guns = DemoData.inventory.map(\.item).filter { $0 > 1 }
        let items = guns + [ControllerModel.joypad] + guns.map(ItemModel.ammoIcon)   // and the guns' ammo icons
            + DemoData.pictures   // and the match's radar disc, arena photo and portraits
        return items.first { $0 > 1 && !have($0) && !ModelCache.has($0) && demoAsks[$0, default: 0] < 5 }
    }

    private func showDemo(watchPage: Int?? = nil) {
        let page = watchPage ?? state.watchPage
        state = DemoData.state(seconds: demoSeconds, hand: demoHand, watchPage: page)
    }

    private func leaveDemo() {
        demo = false
        state = .idle
        objectives = []
        inventory = []
        briefing = nil
        models = [:]
        pictures = [:]
        scores = []
        wantedModels = []
        modelParts = [:]
    }

    /// the demo's presses: the watch up and down (a pause), its pages, an equip
    private func demoRun(_ c: WatchCommand, arg: Int, item: Int) {
        switch c {
        case .watch:
            showDemo(watchPage: .some(state.watchPage == nil ? 0 : nil))
        case .page: if state.watchPage != nil { showDemo(watchPage: .some(arg)) }
        case .equip:
            if let line = DemoData.inventory.first(where: { $0.id == arg }) { demoHand = line }
            showDemo()
        case .abort:
            demoSeconds = 0
            showDemo(watchPage: .some(nil))
        default: break
        }
    }

    // ---- the taps ----

    private func taps(from old: GameState, to new: GameState) {
        let device = WKInterfaceDevice.current()
        guard old.mode == new.mode || old.mode == .idle else { return }   // a new game's counters start anew
        if settings.tapDeath, new.deathEvents != old.deathEvents, old.mode != .idle {
            device.play(.failure)
            return
        }
        if settings.tapKill, new.killEvents != old.killEvents, old.mode != .idle {
            device.play(.success)
        }
        if settings.tapHit, new.hits != old.hits, old.mode != .idle,
           Date().timeIntervalSince(lastHitTap) > 0.5 {   // hits closer than that are one tap
            lastHitTap = Date()
            device.play(.directionDown)
        }
        let low = !new.dead && new.health > 0 && new.health < 0.25
        if settings.tapLowHealth, low, !lowWarned {
            device.play(.retry)
        }
        lowWarned = low
    }

    // ---- the complications ----

    func saveSnapshot(force: Bool) {
        // the complications show a real game only, never the demo
        let inGame = liveGame
        guard force || Date().timeIntervalSince(snapshotSavedAt) > 15 || reloadedMode != (inGame ? state.mode : .idle) else { return }
        snapshotSavedAt = Date()
        var snap = Snapshot.load()
        snap.inGame = inGame
        snap.modeTitle = inGame ? state.mode.title : "Standby"
        if inGame {
            snap.health = state.health
            snap.armor = state.armor
            snap.kills = state.kills
            snap.weapon = state.hands.first?.weapon ?? ""
            snap.ammo = state.hands.first.map(ammoText) ?? ""
        }
        snap.move = workout.moveProgress
        snap.battery = Double(max(0, WKInterfaceDevice.current().batteryLevel))
        snap.heartRate = workout.heartRate
        snap.updated = Date()
        snap.save()
        let mode = inGame ? state.mode : GameMode.idle
        let battery = percent(snap.battery)
        if mode != reloadedMode || battery != reloadedBattery {
            // a game starting or ending changes the complications at once, and so does
            // the battery's percent while the app runs (it read a 15 minutes' old
            // percent beside the app's: owner, 2026-12-06); the rest waits for their
            // timeline. A reload with a workout running or the app in front is free
            // of WidgetKit's daily budget, and the snapshot is saved every 15 s at most.
            reloadedMode = mode
            reloadedBattery = battery
            WidgetCenter.shared.reloadAllTimelines()
        }
    }
}

func ammoText(_ hand: Hand) -> String {
    switch (hand.magazine, hand.spare) {
    case let (m?, s?): return "\(m) / \(s)"
    case let (nil, s?): return "\(s)"
    default: return ""
    }
}

extension CompanionLink: WCSessionDelegate {
    nonisolated func session(_ session: WCSession, activationDidCompleteWith state: WCSessionActivationState, error: Error?) {
        Task { @MainActor in self.phoneReachable = session.isReachable }
    }

    nonisolated func sessionReachabilityDidChange(_ session: WCSession) {
        Task { @MainActor in self.phoneReachable = session.isReachable }
    }

    nonisolated func session(_ session: WCSession, didReceiveMessageData messageData: Data) {
        Task { @MainActor in self.received(messageData) }
    }

    /// the watch music, from the iPhone app as one file (ios_watch.mm): read before this returns (WatchConnectivity deletes it)
    nonisolated func session(_ session: WCSession, didReceive file: WCSessionFile) {
        guard file.metadata?["gevr"] as? String == "music", let data = try? Data(contentsOf: file.fileURL) else { return }
        Task { @MainActor in self.receivedMusic(data) }
    }

    /// the phone's packets ask for an answer: the heart rate and the newest press ride back on it
    nonisolated func session(_ session: WCSession, didReceiveMessageData messageData: Data, replyHandler: @escaping (Data) -> Void) {
        Task { @MainActor in
            self.received(messageData)
            replyHandler(self.answer())
        }
    }
}

/// What the player picked on the Settings page (kept on the watch, in UserDefaults).
@MainActor
final class WatchSettings: ObservableObject {
    static let shared = WatchSettings()
    private static let store = UserDefaults.standard

    @Published var pageOrder: String { didSet { Self.store.set(pageOrder, forKey: "pageOrder") } }
    @Published var pagesOff: String { didSet { Self.store.set(pagesOff, forKey: "pagesOff") } }
    @Published var fitPages: Bool { didSet { Self.store.set(fitPages, forKey: "fitPages") } }     // hide the pages a mode has nothing for
    @Published var tapHit: Bool { didSet { Self.store.set(tapHit, forKey: "tapHit") } }
    @Published var tapLowHealth: Bool { didSet { Self.store.set(tapLowHealth, forKey: "tapLowHealth") } }
    @Published var tapKill: Bool { didSet { Self.store.set(tapKill, forKey: "tapKill") } }
    @Published var tapDeath: Bool { didSet { Self.store.set(tapDeath, forKey: "tapDeath") } }
    /// when a workout starts by itself (WorkoutStart)
    @Published var workoutStart: WorkoutStart { didSet { Self.store.set(workoutStart.rawValue, forKey: "workoutStart") } }
    /// a made-up mission on the pages while no game is in a level (DemoData)
    @Published var demoData: Bool { didSet { Self.store.set(demoData, forKey: "demoData") } }
    /// GoldenEye's watch theme on the watch while the game's watch is up (WatchMusic), and its mute
    @Published var pauseMusic: Bool { didSet { Self.store.set(pauseMusic, forKey: "pauseMusic") } }
    @Published var musicMuted: Bool { didSet { Self.store.set(musicMuted, forKey: "musicMuted") } }
    /// the game's watch's sounds as its pages turn and its buttons are touched (WatchSounds)
    @Published var soundEffects: Bool { didSet { Self.store.set(soundEffects, forKey: "soundEffects") } }
    /// their levels, 0.1-1 in tenths (owner 2026-12-09: the sounds were far too loud);
    /// heard as the square (soundsGain, musicGain), so each tenth is a like step to the ear
    @Published var soundsVolume: Double {
        didSet { Self.store.set(soundsVolume, forKey: "soundsVolume"); WatchSounds.shared.applyVolume() }
    }
    @Published var musicVolume: Double {
        didSet { Self.store.set(musicVolume, forKey: "musicVolume"); WatchMusic.shared.applyVolume() }
    }
    var soundsGain: Float { Float(soundsVolume * soundsVolume) }
    var musicGain: Float { Float(musicVolume * musicVolume) }
    private var chime: AnyCancellable?
    /// the pages' letters: the watch's own, or the game's (GameFonts: the ones it draws now)
    @Published var gameFont: Bool { didSet { Self.store.set(gameFont, forKey: "gameFont") } }
    /// Bond's Watch's picks: "<slot>.standby" / "<slot>.game" -> a Reading, "line.*" -> a FaceLine,
    /// "header.*" -> a FaceHeader;
    /// a slot left out shows its default
    @Published var face: [String: String] { didSet { Self.store.set(face, forKey: "face") } }
    @Published var faceBackground: FaceBackground {
        didSet {
            Self.store.set(faceBackground.rawValue, forKey: "faceBackground")
            BondPalette.gameWatch = faceBackground == .gameWatch
        }
    }

    private init() {
        let s = Self.store
        s.register(defaults: ["pageOrder": Page.allCases.map(\.rawValue).joined(separator: ","), "pagesOff": "",
                              "fitPages": true, "tapHit": true, "tapLowHealth": true, "tapKill": true,
                              "tapDeath": true, "demoData": true,
                              // owner 2026-12-11: the theme on out of the box (off, its speaker and
                              // volume never showed), muted in a game, at 80%
                              "pauseMusic": true, "musicMuted": true, "soundEffects": true, "gameFont": true,
                              // the sounds at half (a quarter of their old 0.7)
                              "soundsVolume": 0.5, "musicVolume": 0.8,
                              // owner 2026-12-08: out of the box the game's look (green, its
                              // letters) and the demo, and no workout unless asked for
                              "faceBackground": FaceBackground.gameWatch.rawValue])
        pageOrder = s.string(forKey: "pageOrder") ?? ""
        pagesOff = s.string(forKey: "pagesOff") ?? ""
        fitPages = s.bool(forKey: "fitPages")
        tapHit = s.bool(forKey: "tapHit")
        tapLowHealth = s.bool(forKey: "tapLowHealth")
        tapKill = s.bool(forKey: "tapKill")
        tapDeath = s.bool(forKey: "tapDeath")
        // the old switch ("Workout with a game", before 2026-12-08), if someone set it
        let old = (s.object(forKey: "autoWorkout") as? Bool).map { $0 ? WorkoutStart.always : .off }
        workoutStart = s.string(forKey: "workoutStart").flatMap(WorkoutStart.init(rawValue:)) ?? old ?? .relay
        demoData = s.bool(forKey: "demoData")
        pauseMusic = s.bool(forKey: "pauseMusic")
        musicMuted = s.bool(forKey: "musicMuted")
        soundEffects = s.bool(forKey: "soundEffects")
        soundsVolume = min(1, max(0.1, s.double(forKey: "soundsVolume")))
        musicVolume = min(1, max(0.1, s.double(forKey: "musicVolume")))
        gameFont = s.bool(forKey: "gameFont")
        face = s.dictionary(forKey: "face") as? [String: String] ?? [:]
        faceBackground = s.string(forKey: "faceBackground").flatMap(FaceBackground.init(rawValue:)) ?? .gameWatch
        BondPalette.gameWatch = faceBackground == .gameWatch   // didSet doesn't run in init
        // a setting changed sounds as a game option does (WatchSounds): after the
        // change, so Sound effects turned on says so and turned off is quiet
        chime = objectWillChange.sink { _ in
            DispatchQueue.main.async { WatchSounds.shared.play(.choose) }
        }
    }

    private static func faceKey(_ name: String, _ inGame: Bool) -> String { name + (inGame ? ".game" : ".standby") }

    func reading(_ slot: FaceSlot, inGame: Bool) -> Reading {
        face[Self.faceKey(slot.rawValue, inGame)].flatMap(Reading.init(rawValue:))
            ?? (inGame ? slot.defaults.game : slot.defaults.standby)
    }

    func setReading(_ slot: FaceSlot, inGame: Bool, _ r: Reading) { face[Self.faceKey(slot.rawValue, inGame)] = r.rawValue }

    /// Bond's Watch's background (Game watch: the whole screen green, as every
    /// page; owner 2026-12-06, no disc inside the arcs)
    var faceFill: AnyShapeStyle {
        switch faceBackground {
        case .black: return AnyShapeStyle(Color.black)
        case .gradient: return AnyShapeStyle(BondPalette.bezel.gradient)
        case .gameWatch: return AnyShapeStyle(BondPalette.screen)
        }
    }

    /// the other pages' background: black, or the game watch's green screen
    var pageFill: AnyShapeStyle {
        faceBackground == .gameWatch ? AnyShapeStyle(BondPalette.screen) : AnyShapeStyle(Color.black)
    }

    func line(inGame: Bool) -> FaceLine { face[Self.faceKey("line", inGame)].flatMap(FaceLine.init(rawValue:)) ?? .event }

    func setLine(inGame: Bool, _ l: FaceLine) { face[Self.faceKey("line", inGame)] = l.rawValue }

    func header(inGame: Bool) -> FaceHeader { face[Self.faceKey("header", inGame)].flatMap(FaceHeader.init(rawValue:)) ?? .status }

    func setHeader(inGame: Bool, _ h: FaceHeader) { face[Self.faceKey("header", inGame)] = h.rawValue }

    var order: [Page] {
        var list = pageOrder.split(separator: ",").compactMap { Page(rawValue: String($0)) }
        for p in Page.allCases where !list.contains(p) { list.append(p) }   // a page a newer app added
        return list
    }

    func isOn(_ p: Page) -> Bool { !pagesOff.split(separator: ",").contains(Substring(p.rawValue)) }

    func setOn(_ p: Page, _ on: Bool) {
        var off = Set(pagesOff.split(separator: ",").map(String.init))
        if on { off.remove(p.rawValue) } else { off.insert(p.rawValue) }
        pagesOff = off.sorted().joined(separator: ",")
    }

    func move(_ p: Page, by step: Int) {
        var list = order
        guard let i = list.firstIndex(of: p) else { return }
        let j = min(max(i + step, 0), list.count - 1)
        list.swapAt(i, j)
        pageOrder = list.map(\.rawValue).joined(separator: ",")
    }

    /// the pages to show now: the player's, in their order, less those this mode has nothing for
    /// gamePages: the game sends the Controls and Options pages' values (an older one does not)
    /// demo: the demo's mission and its match both (their pages all show)
    func pages(for mode: GameMode, connected: Bool, gamePages: Bool = true, demo: Bool = false) -> [Page] {
        order.filter { p in
            guard isOn(p) || p == .bond else { return false }   // the watch face is always there
            guard fitPages, connected else { return true }
            if demo && (p == .radar || p == .match) { return true }
            switch p {
            case .radar: return mode == .multiplayer
            // GoldenEye's own watch pages: a mission's (the game's watch is a mission's)
            case .status, .objectives: return mode == .solo || mode == .coop
            case .controls, .options: return (mode == .solo || mode == .coop) && gamePages
            case .match: return mode == .multiplayer
            case .weapon: return mode != .spectating && mode != .idle
            default: return true
            }
        }
    }
}

/// The pages: Bond's Watch, then GoldenEye's own watch's in its order (mission
/// status, weapons and gadgets, controls, options, objectives and briefing;
/// owner, 2026-12-06), then ours. A saved order keeps the old names
/// ("weapon" is Weapons & Gadgets now).
enum Page: String, CaseIterable, Identifiable {
    case bond, status, weapon, controls, options, objectives, radar, match, heart
    var id: String { rawValue }
    var title: String {
        switch self {
        case .bond: return "Bond's Watch"
        case .status: return "Mission Status"
        case .weapon: return "Weapons & Gadgets"
        case .controls: return "Controls"
        case .options: return "Options"
        case .objectives: return "Objectives & Briefing"
        case .radar: return "Radar"
        case .match: return "Match"
        case .heart: return "Heart Rate"
        }
    }
    /// the pages' strip (PageStrip), as GoldenEye's own watch names its pages
    var tab: String {
        switch self {
        case .bond: return "WATCH"
        case .status: return "STATUS"
        case .weapon: return "WEAPONS"
        case .controls: return "CONTROLS"
        case .options: return "OPTIONS"
        case .objectives: return "BRIEFING"
        case .radar: return "RADAR"
        case .match: return "MATCH"
        case .heart: return "HEART"
        }
    }
    var symbol: String {
        switch self {
        case .bond: return "applewatch"
        case .status: return "flag.checkered"
        case .weapon: return "scope"
        case .controls: return "gamecontroller"
        case .options: return "slider.horizontal.3"
        case .objectives: return "checklist"
        case .radar: return "dot.radiowaves.left.and.right"
        case .match: return "trophy"
        case .heart: return "heart.fill"
        }
    }
    /// GoldenEye's watch page this one is (GEVR_COMP_PAGE_*): the two turn together
    var gameIndex: Int? {
        switch self {
        case .status: return 0
        case .weapon: return 1
        case .controls: return 2
        case .options: return 3
        case .objectives: return 4
        default: return nil
        }
    }
    init?(gameIndex: Int) {
        guard let page = Page.allCases.first(where: { $0.gameIndex == gameIndex }) else { return nil }
        self = page
    }
}

/// The mission that ended last, as Bond's Watch says it: "DAM · AGENT · 0:52",
/// "FACILITY · K.I.A.", "RUNWAY · 00 · ABORTED" (left before its objectives).
struct LastMission: Codable, Equatable {
    var stage: String
    var difficulty: Int
    var seconds: Int
    var dead: Bool
    var complete: Bool
    var at: Date

    private static let key = "lastMission"
    static func load() -> LastMission? {
        guard let data = UserDefaults.standard.data(forKey: key) else { return nil }
        return try? JSONDecoder().decode(LastMission.self, from: data)
    }
    func save() {
        if let data = try? JSONEncoder().encode(self) { UserDefaults.standard.set(data, forKey: Self.key) }
    }

    var line: String {
        let name = stage.uppercased()
        if dead { return name + " · K.I.A." }
        let level = ["AGENT", "SECRET", "00", "007"]
        let parts = [name] + (difficulty >= 0 && difficulty < level.count ? [level[difficulty]] : [])
            + [complete ? clockText(seconds) : "ABORTED"]
        return parts.joined(separator: " · ")
    }
}

/// Settings' From the game: each of the game's own things on this watch, as a
/// word ("Here", "Coming", "Coming 40%", "2 of 3", "Not yet", "Off")
struct AssetStatus: Equatable {
    var theme = ""        // the watch theme (Pause music)
    var sounds = ""       // the sound effects
    var fonts = ""        // the game's letters (Font: Game)
    var demoModels = ""   // the demo's guns and controller
}

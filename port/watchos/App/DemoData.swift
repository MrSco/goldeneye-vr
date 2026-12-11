// Demo data (Settings -> Demo data, on by default since 2026-12-08): with no game in a level
// the pages show a made-up mission (and a match, for the Radar and Match pages) instead of standing empty, to look round
// the app, try a look or a reading, or show it to someone (owner 2026-12-06).
// A game entering a level takes over at once; leaving it brings the demo back.
// Bond's Watch stays the watch (the time, the Move ring, the battery): the demo
// is on the other pages only (owner 2026-12-06). The guns and controllers are
// the ones a game sent this watch (ModelCache); with the setting on, a game in
// a level is asked for each the demo lacks (CompanionLink.nextDemoModel): the
// app carries none of the game's art.
import Foundation

enum DemoData {
    /// PP7 (ITEM_WPPK) first, as Bond starts most missions; ITEM_IDS as the game's
    static let inventory: [InventoryItem] = [
        InventoryItem(id: 0, item: 1, name: "Unarmed"),
        InventoryItem(id: 1, item: 4, name: "PP7"),
        InventoryItem(id: 2, item: 5, name: "PP7 (Silenced)"),
        InventoryItem(id: 3, item: 8, name: "KF7 Soviet"),
        InventoryItem(id: 4, item: 17, name: "Sniper Rifle"),
    ]

    /// what each demo gun holds: magazine, spare, magazine size (nil: no ammo)
    static func ammo(_ item: Int) -> (Int?, Int?, Int?) {
        switch item {
        case 4, 5: return (7, 42, 7)
        case 8: return (30, 60, 30)
        case 17: return (8, 16, 8)
        default: return (nil, nil, nil)
        }
    }

    static let objectives: [Objective] = [
        Objective(id: 0, status: .complete, text: "neutralize all alarms"),
        Objective(id: 1, status: .open, text: "install covert modem"),
        Objective(id: 2, status: .open, text: "intercept data backup"),
        Objective(id: 3, status: .open, text: "bungee jump from platform"),
    ]

    static let briefing = Briefing(title: "Demo mission", sections: [
        Briefing.Section(name: "demo", text: "No game is in a level: this is the watch's demo data (Settings, Demo data). Start a mission and its own briefing comes here."),
        Briefing.Section(name: "the pages", text: "Turn the Digital Crown or swipe for GoldenEye's watch pages. The guns come from your game: play a level once with Demo data on and it sends each one."),
    ])

    // A match beside the mission, so the Radar and Match pages have one too
    // (owner 2026-12-08): Temple, as the map grid has it, and four players.
    static let arenaStage = 38          // LEVELID_TEMPLE
    static let arenaName = "Temple"

    /// best first, you second; characters as mp_chr_setup's rows (Bond, Natalya, Trevelyan, Xenia)
    static let scores: [PlayerScore] = [
        PlayerScore(slot: 2, character: 2, me: false, team: nil, dead: false, points: 6, kills: 6, deaths: 2, name: "Trevelyan"),
        PlayerScore(slot: 0, character: 0, me: true, team: nil, dead: false, points: 4, kills: 4, deaths: 3, name: "Bond"),
        PlayerScore(slot: 1, character: 1, me: false, team: nil, dead: false, points: 3, kills: 3, deaths: 4, name: "Natalya"),
        PlayerScore(slot: 3, character: 3, me: false, team: nil, dead: false, points: 1, kills: 1, deaths: 5, name: "Xenia"),
    ]

    /// the radar as radar.c draws a free-for-all: you white in the middle, the
    /// others yellow (0xFFFF00A0, fainter at the edge, 0x60), on the move
    static func blips(seconds: Int) -> [Blip] {
        var list = [Blip(x: 0, y: 0, r: 1, g: 1, b: 1, a: 1)]
        for (i, start) in [0.3, 2.4, 4.4].enumerated() {
            let turn = start + Double(seconds) * (i == 1 ? -0.05 : 0.04)
            let reach = [0.45, 0.75, 1.0][i]
            list.append(Blip(x: cos(turn) * reach, y: sin(turn) * reach, r: 1, g: 1, b: 0,
                             a: Double(reach < 1 ? 0xA0 : 0x60) / 255))
        }
        return list
    }

    /// the match's pictures, asked of a game as the guns are (CompanionLink.nextDemoModel)
    static var pictures: [Int] {
        [GamePicture.radarDisc(), GamePicture.arena(arenaStage)] + scores.map { GamePicture.portrait($0.character) }
    }

    /// the mission as the pages show it: the clock, the hand, the watch up or down
    static func state(seconds: Int, hand: InventoryItem, watchPage: Int?) -> GameState {
        var s = GameState()
        s.mode = .solo
        s.stage = 33
        s.stageName = "Dam"
        s.difficulty = 0
        s.health = 0.72
        s.armor = 0.45
        s.clockSeconds = seconds
        let (magazine, spare, size) = ammo(hand.item)
        s.hands = [Hand(weapon: hand.name, magazine: magazine, spare: spare, magazineSize: size)]
        s.handItems = [hand.item, 0]
        s.kills = 3
        s.hits = 2
        s.objectiveCount = objectives.count
        s.objectivesDone = 1
        s.radar = true
        s.blips = blips(seconds: seconds)
        s.hasPages = true
        s.watchPage = watchPage
        s.paused = watchPage != nil
        s.controlStyle = 0
        s.controlStyleName = "1.1 Honey"
        s.options = [.lookUpright, .autoAim, .sight, .lookAhead, .ammo]
        s.musicVolume = 0.8
        s.fxVolume = 0.9
        return s
    }
}

/// The models a game sent, kept on the watch (Application Support/models):
/// the demo's guns and controllers. A live game always sends its own (its art
/// set may differ), so only the demo reads these.
enum ModelCache {
    private static var folder: URL? {
        guard let base = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask).first else { return nil }
        let dir = base.appendingPathComponent("models", isDirectory: true)
        try? FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true)
        return dir
    }

    static func save(_ item: Int, _ data: Data) {
        guard let url = folder?.appendingPathComponent("\(item).model") else { return }
        try? data.write(to: url, options: .atomic)
    }

    static func has(_ item: Int) -> Bool {
        guard let url = folder?.appendingPathComponent("\(item).model") else { return false }
        return FileManager.default.fileExists(atPath: url.path)
    }

    static func load(_ item: Int) -> ItemModel? { data(item).flatMap(ItemModel.init) }

    static func data(_ item: Int) -> Data? {
        guard let url = folder?.appendingPathComponent("\(item).model") else { return nil }
        return try? Data(contentsOf: url)
    }
}

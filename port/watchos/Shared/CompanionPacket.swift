// The watch companion's packets (port/include/gevr_companion.h): the same
// little-endian layout, read field by field at these offsets. test_companion.py
// compiles the C header and holds every offset below to it.
import Foundation

enum Wire {
    static let magic: UInt32 = 0x4357_4547   // "GEWC"
    static let version: UInt8 = 1
    static let kindState: UInt8 = 1
    static let kindObjectives: UInt8 = 2
    static let kindFromWatch: UInt8 = 3
    static let kindInventory: UInt8 = 4
    static let kindBriefing: UInt8 = 5
    static let kindModel: UInt8 = 6
    static let kindScores: UInt8 = 7

    // GevrCompanionState
    static let stateMode = 8
    static let stateFlags = 9
    static let stateHealth = 10
    static let stateArmor = 11
    static let stateMagazine = 12      // int16[2]
    static let stateSpare = 16         // int16[2]
    static let stateWeapon = 20        // char[2][20]
    static let nameSize = 20
    static let stateClock60 = 60
    static let statePoints = 64
    static let stateKills = 66
    static let stateDeaths = 68
    static let stateHits = 70
    static let stateKillEvents = 72
    static let stateDeathEvents = 74
    static let stateObjectivesHash = 76
    static let stateObjectivesDone = 78
    static let stateObjectiveCount = 80
    static let stateStage = 81
    static let stateBlipCount = 82
    static let stateBlips = 83         // GevrCompanionBlip[8], 6 bytes each
    static let blipSize = 6
    static let blipsMax = 8
    static let stateStageName = 131    // char[20]
    static let stateDifficulty = 151   // a mission's 0...3, 255 in multiplayer
    static let stateMagSize = 152     // int16[2]: a newer game's; an older one's state ends here
    static let stateWatchPage = 156    // the game's watch pages (2026-12-06): an older game's state ends here
    static let stateHandItem = 157     // uint8[2]
    static let stateControlStyle = 159
    static let stateOptions = 160
    static let stateScreen = 161
    static let stateMusicVolume = 162
    static let stateFxVolume = 163
    static let stateInventoryHash = 164
    static let stateBriefingHash = 166
    static let stateControlStyleName = 168   // char[20]
    static let stateMusicHash = 188    // the watch music's (2026-12-06): an older game's state ends here
    static let stateScoresHash = 190   // the scoreboard's (2026-12-08): an older game's state ends here
    static let stateSoundsHash = 192   // the sound effects' (2026-12-09): an older game's state ends here
    static let stateSize = 194

    // GevrCompanionObjectives
    static let objectivesHash = 8
    static let objectivesCount = 10
    static let objectivesItems = 11    // GevrCompanionObjective[10], 61 bytes each
    static let objectiveSize = 61
    static let objectiveText = 60
    static let objectivesMax = 10
    static let objectivesSize = 621

    // GevrCompanionInventory
    static let inventoryHash = 8
    static let inventoryCount = 10
    static let inventoryItems = 11     // GevrCompanionItem[40], 21 bytes each
    static let itemSize = 21
    static let itemName = 1            // char[20], after the item's id
    static let inventoryMax = 40
    static let inventorySize = 851

    // GevrCompanionBriefing: sent only up to its text's end
    static let briefingHash = 8
    static let briefingTextSize = 10
    static let briefingText = 12
    static let briefingTextMax = 7000

    // GevrCompanionModel: one part of an item's 3D model, sent up to its data's end
    static let modelItem = 8
    static let modelPart = 9
    static let modelParts = 10
    static let modelReserved = 11      // the ask's kind (GEVR_COMP_ASK_*, 2026-12-08); 0 from an older game
    static let modelHash = 12
    static let modelPartSize = 14
    static let modelData = 16
    static let modelPartMax = 6000

    // GevrCompanionScores: a match's players, best first (2026-12-08)
    static let scoresHash = 8
    static let scoresCount = 10
    static let scoresPlayers = 11      // GevrCompanionPlayer[8], 30 bytes each
    static let playerSize = 30
    static let playerChr = 1
    static let playerFlags = 2
    static let playerPoints = 4
    static let playerKills = 6
    static let playerDeaths = 8
    static let playerName = 10         // char[20]
    static let playersMax = 8
    static let scoresSize = 251

    // GevrCompanionFromWatch
    static let fromHeartRate = 8
    static let fromCommandSeq = 9
    static let fromCommand = 10
    static let fromArg = 11
    static let fromArgItem = 12        // an older game reads 12 bytes and stops before it
    static let fromSize = 13
}

/// GevrCompanionFromWatch.command
enum WatchCommand: UInt8 {
    case none = 0, watch = 1, page = 2, equip = 3, abort = 4, model = 5
}

/// GEVR_COMP_CMD_MODEL's arg (gevr_companion.h GEVR_COMP_ASK_*): what the ask's
/// item names. A model's key on the watch is kind << 8 | item.
enum AskKind: Int {
    case item = 0, picture = 1, font = 2, portrait = 3

    func key(_ id: Int) -> Int { rawValue << 8 | (id & 0xFF) }
}

enum GameMode: UInt8 {
    case idle = 0, solo = 1, coop = 2, multiplayer = 3, spectating = 4

    var title: String {
        switch self {
        case .idle: return "Standby"
        case .solo: return "Mission"
        case .coop: return "Co-op"
        case .multiplayer: return "Multiplayer"
        case .spectating: return "Spectating"
        }
    }
    var inGame: Bool { self != .idle }
}

struct Blip: Hashable {
    var x: Double, y: Double          // -1...1, +y ahead
    var r: Double, g: Double, b: Double, a: Double
}

struct Hand: Hashable {
    var weapon: String
    var magazine: Int?                // nil: the weapon has no magazine
    var spare: Int?                   // nil: it takes no ammo
    var magazineSize: Int? = nil      // nil: no magazine, or an older game that does not say
}

/// GevrCompanionState.options
struct GameOptions: OptionSet, Hashable {
    let rawValue: UInt8
    static let lookUpright = GameOptions(rawValue: 1 << 0)
    static let autoAim = GameOptions(rawValue: 1 << 1)
    static let aimToggle = GameOptions(rawValue: 1 << 2)
    static let sight = GameOptions(rawValue: 1 << 3)
    static let lookAhead = GameOptions(rawValue: 1 << 4)
    static let ammo = GameOptions(rawValue: 1 << 5)
    static let complete = GameOptions(rawValue: 1 << 6)   // the mission status page's "complete"
}

struct GameState: Equatable {
    var mode: GameMode = .idle
    var dead = false
    var radar = false
    var clockCountsDown = false
    var twoGuns = false
    var vr = false
    var paused = false                // the watch held up or the pause page
    var health: Double = 0            // 0...1
    var armor: Double = 0
    var hands: [Hand] = []
    var clockSeconds: Int = 0
    var points = 0, kills = 0, deaths = 0
    var hits: UInt16 = 0, killEvents: UInt16 = 0, deathEvents: UInt16 = 0
    var objectivesHash: UInt16 = 0
    var objectivesDone: UInt16 = 0
    var objectiveCount = 0
    var stage = 0
    var stageName = ""               // "Dam", "Temple"
    var difficulty = 255             // a mission's 0 Agent ... 3 007
    var blips: [Blip] = []
    // GoldenEye's own watch pages (a game since 2026-12-06; false: an older game)
    var hasPages = false
    var watchPage: Int?               // the game's watch page while it is up (Page.gameIndex), nil: down
    var handItems: [Int] = [0, 0]     // each hand's ITEM_IDS, 0: empty
    var controlStyle = 0
    var controlStyleName = ""         // "1.1 HONEY"
    var options: GameOptions = []
    var screenSize = 0                // 0 full, 1 wide, 2 cinema
    var ratio = 0                     // 0 normal, 1 16:9
    var musicVolume: Double = 0       // 0...1
    var fxVolume: Double = 0
    var inventoryHash: UInt16 = 0
    var briefingHash: UInt16 = 0
    var musicHash: UInt16 = 0         // the game's watch theme, 0: none (the watch asks when it holds another)
    var soundsHash: UInt16 = 0        // its watch's sound effects (WatchSounds), 0: none or an older game

    static let idle = GameState()
}

/// one line of the game's inventory, as its watch lists it
struct InventoryItem: Hashable, Identifiable {
    var id: Int                       // the line, what the game equips by
    var item: Int                     // ITEM_IDS, checked by the game before it equips
    var name: String
}

/// the mission's briefing: its title, then the sections (background, M, Q, Moneypenny)
struct Briefing: Equatable {
    struct Section: Hashable, Identifiable {
        var name: String
        var text: String
        var id: String { name }
    }
    var title: String
    var sections: [Section]

    /// GoldenEye spaces its titles out ("B Y E L O M O R Y E  D A M"): the
    /// letters together again, the words apart, for the watch's narrow screen
    static func unspaced(_ title: String) -> String {
        let words = title.components(separatedBy: "  ")
        guard words.allSatisfy({ w in
            w.enumerated().allSatisfy { i, c in i % 2 == 1 ? c == " " : c != " " }
        }) else { return title }
        return words.map { $0.replacingOccurrences(of: " ", with: "") }.joined(separator: " ")
    }

    /// "2. background" -> "background": the page's own numbers mean nothing here
    static func unnumbered(_ name: String) -> String {
        guard let dot = name.firstIndex(of: "."), dot != name.startIndex, name[..<dot].allSatisfy(\.isNumber) else { return name }
        return name[name.index(after: dot)...].trimmingCharacters(in: .whitespaces)
    }
}

/// one player of a match (GevrCompanionPlayer), as the pause menu's scoreboard has them
struct PlayerScore: Hashable, Identifiable {
    var slot: Int
    var character: Int?               // mp_chr_setup's row: the portrait's ask (AskKind.portrait); nil none
    var me: Bool
    var team: Int?                    // 0 red, 1 blue
    var dead: Bool
    var points: Int, kills: Int, deaths: Int
    var name: String
    var id: Int { slot }
}

struct Objective: Hashable, Identifiable {
    enum Status: UInt8 { case open = 0, complete = 1, failed = 2 }
    var id: Int
    var status: Status
    var text: String
}

extension Data {
    fileprivate func u8(_ at: Int) -> UInt8 { self[startIndex + at] }
    fileprivate func u16(_ at: Int) -> UInt16 { UInt16(u8(at)) | UInt16(u8(at + 1)) << 8 }
    fileprivate func s16(_ at: Int) -> Int { Int(Int16(bitPattern: u16(at))) }
    fileprivate func u32(_ at: Int) -> UInt32 { UInt32(u16(at)) | UInt32(u16(at + 2)) << 16 }
    fileprivate func s32(_ at: Int) -> Int { Int(Int32(bitPattern: u32(at))) }
    fileprivate func text(_ at: Int, _ size: Int) -> String {
        let bytes = self[(startIndex + at)..<(startIndex + at + size)].prefix { $0 != 0 }
        return String(decoding: bytes, as: UTF8.self)
    }
}

enum Packet {
    case state(GameState)
    case objectives(hash: UInt16, [Objective])
    case inventory(hash: UInt16, [InventoryItem])
    case briefing(hash: UInt16, Briefing)
    case model(item: Int, part: Int, parts: Int, hash: UInt16, Data)   // item: the key (AskKind.key)
    case scores(hash: UInt16, [PlayerScore])

    static func kind(of data: Data) -> UInt8? {
        guard data.count >= 8, data.u32(0) == Wire.magic, data.u8(4) == Wire.version else { return nil }
        return data.u8(5)
    }

    static func decode(_ data: Data) -> Packet? {
        switch kind(of: data) {
        case Wire.kindState where data.count >= Wire.stateMagSize:
            var s = GameState()
            s.mode = GameMode(rawValue: data.u8(Wire.stateMode)) ?? .idle
            let flags = data.u8(Wire.stateFlags)
            s.dead = flags & 1 != 0
            s.radar = flags & 2 != 0
            s.clockCountsDown = flags & 4 != 0
            s.twoGuns = flags & 8 != 0
            s.vr = flags & 16 != 0
            s.paused = flags & 32 != 0
            s.health = Double(data.u8(Wire.stateHealth)) / 255
            s.armor = Double(data.u8(Wire.stateArmor)) / 255
            for hand in 0..<2 {
                let name = data.text(Wire.stateWeapon + hand * Wire.nameSize, Wire.nameSize)
                if name.isEmpty { continue }
                let magazine = data.s16(Wire.stateMagazine + hand * 2)
                let spare = data.s16(Wire.stateSpare + hand * 2)
                let size = data.count >= Wire.stateMusicHash ? data.s16(Wire.stateMagSize + hand * 2) : 0
                s.hands.append(Hand(weapon: name, magazine: magazine < 0 ? nil : magazine, spare: spare < 0 ? nil : spare,
                                    magazineSize: magazine < 0 || size <= 0 ? nil : size))
            }
            s.clockSeconds = data.s32(Wire.stateClock60) / 60
            s.points = data.s16(Wire.statePoints)
            s.kills = data.s16(Wire.stateKills)
            s.deaths = data.s16(Wire.stateDeaths)
            s.hits = data.u16(Wire.stateHits)
            s.killEvents = data.u16(Wire.stateKillEvents)
            s.deathEvents = data.u16(Wire.stateDeathEvents)
            s.objectivesHash = data.u16(Wire.stateObjectivesHash)
            s.objectivesDone = data.u16(Wire.stateObjectivesDone)
            s.objectiveCount = Int(data.u8(Wire.stateObjectiveCount))
            s.stage = Int(data.u8(Wire.stateStage))
            s.stageName = data.text(Wire.stateStageName, Wire.nameSize)
            s.difficulty = Int(data.u8(Wire.stateDifficulty))
            let count = min(Int(data.u8(Wire.stateBlipCount)), Wire.blipsMax)
            for i in 0..<count {
                let at = Wire.stateBlips + i * Wire.blipSize
                s.blips.append(Blip(x: Double(Int8(bitPattern: data.u8(at))) / 127,
                                    y: Double(Int8(bitPattern: data.u8(at + 1))) / 127,
                                    r: Double(data.u8(at + 2)) / 255, g: Double(data.u8(at + 3)) / 255,
                                    b: Double(data.u8(at + 4)) / 255, a: Double(data.u8(at + 5)) / 255))
            }
            if data.count >= Wire.stateMusicHash {   // the pages' game and newer
                s.hasPages = true
                let page = Int(data.u8(Wire.stateWatchPage))
                s.watchPage = page <= 4 ? page : nil
                s.handItems = [Int(data.u8(Wire.stateHandItem)), Int(data.u8(Wire.stateHandItem + 1))]
                s.controlStyle = Int(data.u8(Wire.stateControlStyle))
                s.controlStyleName = data.text(Wire.stateControlStyleName, Wire.nameSize)
                s.options = GameOptions(rawValue: data.u8(Wire.stateOptions))
                s.screenSize = Int(data.u8(Wire.stateScreen) & 0x0f)
                s.ratio = Int(data.u8(Wire.stateScreen) >> 4)
                s.musicVolume = Double(data.u8(Wire.stateMusicVolume)) / 255
                s.fxVolume = Double(data.u8(Wire.stateFxVolume)) / 255
                s.inventoryHash = data.u16(Wire.stateInventoryHash)
                s.briefingHash = data.u16(Wire.stateBriefingHash)
            }
            if data.count >= Wire.stateScoresHash { s.musicHash = data.u16(Wire.stateMusicHash) }
            if data.count >= Wire.stateSoundsHash + 2 { s.soundsHash = data.u16(Wire.stateSoundsHash) }
            return .state(s)
        case Wire.kindObjectives where data.count >= Wire.objectivesItems:
            let count = min(Int(data.u8(Wire.objectivesCount)), Wire.objectivesMax)
            var list: [Objective] = []
            for i in 0..<count {
                let at = Wire.objectivesItems + i * Wire.objectiveSize
                guard at + Wire.objectiveSize <= data.count else { break }
                list.append(Objective(id: i, status: Objective.Status(rawValue: data.u8(at)) ?? .open,
                                      text: data.text(at + 1, Wire.objectiveText)))
            }
            return .objectives(hash: data.u16(Wire.objectivesHash), list)
        case Wire.kindInventory where data.count >= Wire.inventoryItems:
            let count = min(Int(data.u8(Wire.inventoryCount)), Wire.inventoryMax)
            var list: [InventoryItem] = []
            for i in 0..<count {
                let at = Wire.inventoryItems + i * Wire.itemSize
                guard at + Wire.itemSize <= data.count else { break }
                list.append(InventoryItem(id: i, item: Int(data.u8(at)), name: data.text(at + Wire.itemName, Wire.nameSize)))
            }
            return .inventory(hash: data.u16(Wire.inventoryHash), list)
        case Wire.kindBriefing where data.count >= Wire.briefingText:
            let size = min(Int(data.u16(Wire.briefingTextSize)), data.count - Wire.briefingText, Wire.briefingTextMax)
            let bytes = data[(data.startIndex + Wire.briefingText)..<(data.startIndex + Wire.briefingText + size)]
            var strings = bytes.split(separator: 0, omittingEmptySubsequences: false).map { String(decoding: $0, as: UTF8.self) }
            let title = Briefing.unspaced(strings.isEmpty ? "" : strings.removeFirst())
            var sections: [Briefing.Section] = []
            while strings.count >= 2 {
                let name = Briefing.unnumbered(strings.removeFirst()), text = strings.removeFirst()
                if !text.isEmpty { sections.append(.init(name: name, text: text)) }
            }
            return .briefing(hash: data.u16(Wire.briefingHash), Briefing(title: title, sections: sections))
        case Wire.kindModel where data.count >= Wire.modelData:
            let size = min(Int(data.u16(Wire.modelPartSize)), data.count - Wire.modelData, Wire.modelPartMax)
            let parts = Int(data.u8(Wire.modelParts)), part = Int(data.u8(Wire.modelPart))
            guard part < parts else { return nil }
            let bytes = Data(data[(data.startIndex + Wire.modelData)..<(data.startIndex + Wire.modelData + size)])
            let key = Int(data.u8(Wire.modelReserved)) << 8 | Int(data.u8(Wire.modelItem))
            return .model(item: key, part: part, parts: parts, hash: data.u16(Wire.modelHash), bytes)
        case Wire.kindScores where data.count >= Wire.scoresPlayers:
            let count = min(Int(data.u8(Wire.scoresCount)), Wire.playersMax)
            var list: [PlayerScore] = []
            for i in 0..<count {
                let at = Wire.scoresPlayers + i * Wire.playerSize
                guard at + Wire.playerSize <= data.count else { break }
                let chr = Int(data.u8(at + Wire.playerChr)), flags = data.u8(at + Wire.playerFlags)
                list.append(PlayerScore(slot: Int(data.u8(at)), character: chr == 0xFF ? nil : chr,
                                        me: flags & 1 != 0, team: flags & 2 != 0 ? 0 : flags & 4 != 0 ? 1 : nil,
                                        dead: flags & 8 != 0, points: data.s16(at + Wire.playerPoints),
                                        kills: data.s16(at + Wire.playerKills), deaths: data.s16(at + Wire.playerDeaths),
                                        name: data.text(at + Wire.playerName, Wire.nameSize)))
            }
            return .scores(hash: data.u16(Wire.scoresHash), list)
        default:
            return nil
        }
    }

    /// GevrCompanionFromWatch: the heart rate and the newest press (with its arguments)
    static func fromWatch(heartRate: Int, commandSeq: UInt8, command: UInt8, arg: UInt8 = 0, argItem: UInt8 = 0,
                          seq: UInt16) -> Data {
        var d = Data(count: Wire.fromSize)
        withUnsafeBytes(of: Wire.magic.littleEndian) { d.replaceSubrange(0..<4, with: $0) }
        d[4] = Wire.version
        d[5] = Wire.kindFromWatch
        d[6] = UInt8(seq & 0xff)
        d[7] = UInt8(seq >> 8)
        d[Wire.fromHeartRate] = UInt8(clamping: heartRate)
        d[Wire.fromCommandSeq] = commandSeq
        d[Wire.fromCommand] = command
        d[Wire.fromArg] = arg
        d[Wire.fromArgItem] = argItem
        return d
    }
}

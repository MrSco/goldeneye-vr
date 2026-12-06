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
    static let stateSize = 156

    // GevrCompanionObjectives
    static let objectivesHash = 8
    static let objectivesCount = 10
    static let objectivesItems = 11    // GevrCompanionObjective[10], 61 bytes each
    static let objectiveSize = 61
    static let objectiveText = 60
    static let objectivesMax = 10
    static let objectivesSize = 621

    // GevrCompanionFromWatch
    static let fromHeartRate = 8
    static let fromCommandSeq = 9
    static let fromCommand = 10
    static let fromSize = 12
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

    static let idle = GameState()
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
                let size = data.count >= Wire.stateSize ? data.s16(Wire.stateMagSize + hand * 2) : 0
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
        default:
            return nil
        }
    }

    /// GevrCompanionFromWatch: the heart rate and the newest press
    static func fromWatch(heartRate: Int, commandSeq: UInt8, command: UInt8, seq: UInt16) -> Data {
        var d = Data(count: Wire.fromSize)
        withUnsafeBytes(of: Wire.magic.littleEndian) { d.replaceSubrange(0..<4, with: $0) }
        d[4] = Wire.version
        d[5] = Wire.kindFromWatch
        d[6] = UInt8(seq & 0xff)
        d[7] = UInt8(seq >> 8)
        d[Wire.fromHeartRate] = UInt8(clamping: heartRate)
        d[Wire.fromCommandSeq] = commandSeq
        d[Wire.fromCommand] = command
        return d
    }
}

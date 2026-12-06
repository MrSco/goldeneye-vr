// Bond's Watch's readings: what each slot on the face shows, standing by and
// in a game, as picked on the Settings page (docs/apple-watch.md). Two rows of
// up to three inside the arcs (above and below the LCD), a small pair in the gap
// between the arcs' top ends and one between their bottom ends, the line over
// the LCD and the line along the top.
import Foundation

enum FaceSlot: String, CaseIterable, Identifiable {
    case topLeft, topRight
    case top1, top2, top3
    case bottom1, bottom2, bottom3
    case bottomLeft, bottomRight
    var id: String { rawValue }

    var title: String {
        switch self {
        case .topLeft: return "Top pair, left"
        case .topRight: return "Top pair, right"
        case .top1: return "Top row, left"
        case .top2: return "Top row, middle"
        case .top3: return "Top row, right"
        case .bottom1: return "Bottom row, left"
        case .bottom2: return "Bottom row, middle"
        case .bottom3: return "Bottom row, right"
        case .bottomLeft: return "Bottom pair, left"
        case .bottomRight: return "Bottom pair, right"
        }
    }

    /// a small reading in the gap between the arcs' ends (the screen's corners
    /// until 2026-12-06, hence the slots' names, kept for the saved settings)
    var corner: Bool { [.topLeft, .topRight, .bottomLeft, .bottomRight].contains(self) }

    static let topRow: [FaceSlot] = [.top1, .top2, .top3]
    static let bottomRow: [FaceSlot] = [.bottom1, .bottom2, .bottom3]

    /// what a new watch shows (the designer's face, 2026-12-06)
    var defaults: (standby: Reading, game: Reading) {
        switch self {
        case .topLeft: return (.none, .kcal)
        case .topRight: return (.none, .time)
        case .top1: return (.heart, .heart)
        case .top2: return (.phone, .none)       // in a game the weapon line under the LCD has the ammo
        case .top3: return (.battery, .battery)   // at the right, by the arc that is the battery standing by
        case .bottom1: return (.move, .kills)
        case .bottom2: return (.exercise, .none)
        case .bottom3: return (.steps, .score)
        case .bottomLeft: return (.stand, .none)
        case .bottomRight: return (.kcal, .none)
        }
    }
}

enum Reading: String, CaseIterable, Identifiable {
    case none, heart, battery, move, exercise, stand, steps, kcal, time, date, phone
    // no health or armor: the arcs show them (owner, 2026-12-06); a saved pick
    // of either reads as unknown and falls back to the slot's default
    case ammo, kills, deaths, score
    var id: String { rawValue }

    var title: String {
        switch self {
        case .none: return "Nothing"
        case .heart: return "Heart rate"
        case .battery: return "Battery"
        case .move: return "Move"
        case .exercise: return "Exercise"
        case .stand: return "Stand"
        case .steps: return "Steps"
        case .kcal: return "Calories"
        case .time: return "Time"
        case .date: return "Date"
        case .phone: return "Phone"
        case .ammo: return "Ammo"
        case .kills: return "Kills"
        case .deaths: return "Deaths"
        case .score: return "Score"
        }
    }

    /// the game's own readings, which have nothing to show standing by
    var gameOnly: Bool { [.ammo, .kills, .deaths, .score].contains(self) }

    static func choices(inGame: Bool) -> [Reading] { allCases.filter { inGame || !$0.gameOnly } }
}

/// the line over the LCD
enum FaceHeader: String, CaseIterable, Identifiable {
    case status, crosshair, none
    var id: String { rawValue }
    var title: String {
        switch self {
        case .status: return "Status"        // GAME READY, the last mission; the stage in a game
        case .crosshair: return "Crosshair"
        case .none: return "Nothing"
        }
    }
}

/// behind Bond's Watch: plain black (owner, 2026-12-06), or the dark green
/// gradient it had at first; or the whole app on GoldenEye's own watch screen,
/// green with the models as holograms (owner, 2026-12-06: Game watch)
enum FaceBackground: String, CaseIterable, Identifiable {
    case black, gradient, gameWatch
    var id: String { rawValue }
    var title: String {
        switch self {
        case .black: return "Black"
        case .gradient: return "Gradient"
        case .gameWatch: return "Game watch"
        }
    }
}

/// the line along the top, over the arcs' ends (the bottom line until the
/// pages' strip took the bottom, 2026-12-06; its saved picks keep the name)
enum FaceLine: String, CaseIterable, Identifiable {
    case none, event, date
    var id: String { rawValue }
    var title: String {
        switch self {
        case .none: return "Nothing"
        case .event: return "Next calendar event"
        case .date: return "Date"
        }
    }
}

// Bond's Watch's readings: what each slot on the face shows, standing by and
// in a game, as picked on the Settings page (docs/apple-watch.md). The four
// big ones sit inside the arcs, the four small ones in the screen's corners
// outside them, and a line runs along the bottom.
import Foundation

enum FaceSlot: String, CaseIterable, Identifiable {
    case topLeft, topRight, upperLeft, upperRight, lowerLeft, lowerRight, bottomLeft, bottomRight
    var id: String { rawValue }

    var title: String {
        switch self {
        case .topLeft: return "Top left corner"
        case .topRight: return "Top right corner"
        case .upperLeft: return "Upper left"
        case .upperRight: return "Upper right"
        case .lowerLeft: return "Lower left"
        case .lowerRight: return "Lower right"
        case .bottomLeft: return "Bottom left corner"
        case .bottomRight: return "Bottom right corner"
        }
    }

    /// inside the arcs; the corners outside them are small
    var big: Bool { ![.topLeft, .topRight, .bottomLeft, .bottomRight].contains(self) }

    /// what a new watch shows: the face as it was before slots, plus the time of
    /// day up top in a game (watchOS's own clock is hidden on this page)
    var defaults: (standby: Reading, game: Reading) {
        switch self {
        case .topLeft: return (.phone, .kcal)
        case .topRight: return (.kcal, .time)
        case .upperLeft: return (.heart, .heart)
        case .upperRight: return (.battery, .battery)
        case .lowerLeft: return (.move, .kills)
        case .lowerRight: return (.exercise, .score)
        case .bottomLeft: return (.stand, .none)
        case .bottomRight: return (.steps, .none)
        }
    }
}

enum Reading: String, CaseIterable, Identifiable {
    case none, heart, battery, move, exercise, stand, steps, kcal, time, date, phone
    case health, armor, ammo, kills, deaths, score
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
        case .kcal: return "Active calories"
        case .time: return "Time"
        case .date: return "Date"
        case .phone: return "iPhone link"
        case .health: return "Health"
        case .armor: return "Armor"
        case .ammo: return "Ammo"
        case .kills: return "Kills"
        case .deaths: return "Deaths"
        case .score: return "Objectives / points"
        }
    }

    /// the game's own readings, which have nothing to show standing by
    var gameOnly: Bool { [.health, .armor, .ammo, .kills, .deaths, .score].contains(self) }

    static func choices(inGame: Bool) -> [Reading] { allCases.filter { inGame || !$0.gameOnly } }
}

/// the line along the bottom, between the arcs' ends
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

// What the complications show (Widgets/GEVRWidgets.swift): the app writes it to
// the App Group, the widget extension reads it. Small and flat on purpose: a
// complication draws from it without the app running.
import Foundation

struct Snapshot: Codable, Equatable {
    var inGame = false
    var modeTitle = "Standby"
    var health: Double = 0        // in a game: the game's
    var armor: Double = 0
    var kills = 0
    var weapon = ""
    var ammo = ""                 // "7 / 42"
    var move: Double = 0          // out of a game: the Move ring, 0...1+
    var battery: Double = 1       // the watch's, 0...1
    var heartRate = 0
    var updated = Date.distantPast

    static let appGroup = "group.com.mrsco.goldeneyevr"
    private static let key = "snapshot"

    static func load() -> Snapshot {
        guard let data = UserDefaults(suiteName: appGroup)?.data(forKey: key),
              let s = try? JSONDecoder().decode(Snapshot.self, from: data) else { return Snapshot() }
        return s
    }

    func save() {
        guard let data = try? JSONEncoder().encode(self) else { return }
        UserDefaults(suiteName: Snapshot.appGroup)?.set(data, forKey: Snapshot.key)
    }

    /// a game that stopped talking a while ago is over, whatever it last said
    var liveInGame: Bool { inGame && Date().timeIntervalSince(updated) < 120 }

    /// Bond's two arcs: the game's health and armor in a game, your Move ring and
    /// the watch's battery outside one
    var leftArc: Double { liveInGame ? health : min(move, 1) }
    var rightArc: Double { liveInGame ? armor : battery }
}

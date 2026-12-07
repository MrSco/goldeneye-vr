// When the workout ends by itself (docs/apple-watch.md, Workout; owner
// 2026-12-07: it ran on after the game was closed, left at its menus or sent
// to the background). However it was started (a game, the Action Button, the
// Heart page), it ends after a while with no play: 5 minutes with no game
// talking, 10 with the game at its menus (a game sent to the background says
// idle as its menus do) or paused. The last sign of play is a level running,
// a press on the watch, or a page turned in a paused game. A minute before the
// end the watch taps and says so, and a touch keeps it.
//
// Foundation only: port/watchos/Tests/WorkoutQuietCheck.swift runs it on a Mac.
import Foundation

/// what the game is doing, for the workout's end (CompanionLink.activity)
enum GameActivity {
    case playing   // a level running
    case paused    // a level paused, its watch up
    case menus     // a game talking from its menus, or sent to the background (its HUD stopped)
    case gone      // no game talking: closed, the phone away, or none found yet
}

struct WorkoutQuiet {
    /// no game talking this long: it was closed, or the phone went
    let goneLimit: TimeInterval
    /// at its menus (or in the background), or paused, this long
    let idleLimit: TimeInterval
    /// the warning's length
    let warnFor: TimeInterval

    /// the last sign of play: the saved workout ends here when the quiet ends it
    private(set) var lastActive: Date
    /// the workout ends then unless play comes back (nil: no warning)
    private(set) var endsAt: Date?

    enum Step: Equatable {
        case none
        case warn   // the minute's warning began: tap
        case end    // the quiet is over: end the workout, saved to lastActive
    }

    /// scale: the simulator's shortened waits (WorkoutManager.timeScale)
    init(now: Date, scale: Double = 1) {
        goneLimit = 5 * 60 * scale
        idleLimit = 10 * 60 * scale
        warnFor = 60 * scale
        lastActive = now
    }

    /// a workout starting: by hand, a game has the quiet's time to come
    mutating func started(_ now: Date) {
        lastActive = now
        endsAt = nil
    }

    /// a touch on the watch (a press, a page turned in a game, Keep going)
    mutating func touched(_ now: Date) {
        lastActive = now
        endsAt = nil
    }

    /// once a second
    mutating func tick(_ activity: GameActivity, running: Bool, now: Date) -> Step {
        if activity == .playing {
            lastActive = now
            endsAt = nil
            return .none
        }
        guard running else { endsAt = nil; return .none }
        let due = lastActive.addingTimeInterval(activity == .gone ? goneLimit : idleLimit)
        if due > now.addingTimeInterval(warnFor) {
            endsAt = nil   // not yet, or the game came back to its menus (the longer wait)
            return .none
        }
        if let endsAt {
            if now < endsAt { return .none }
            self.endsAt = nil
            return .end
        }
        // a full minute's warning, however it got here (the game gone during the menus' wait)
        endsAt = max(due, now.addingTimeInterval(warnFor))
        return .warn
    }
}

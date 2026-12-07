// The workout's end by itself (port/watchos/App/WorkoutQuiet.swift), played
// through second by second (owner 2026-12-07: the workout ran on after the
// game was closed, left at its menus or sent to the background). On a Mac:
//
//   swiftc -parse-as-library -o /tmp/wq port/watchos/App/WorkoutQuiet.swift port/watchos/Tests/WorkoutQuietCheck.swift && /tmp/wq
//
// Prints PASS, or each FAIL and exits 1.
import Foundation

var failures = 0
func check(_ ok: Bool, _ what: String) {
    if !ok { failures += 1; print("FAIL:", what) }
}

/// a run of seconds: the activity each second (and touches), from a workout started at 0
struct Run {
    var quiet: WorkoutQuiet
    let t0 = Date(timeIntervalSinceReferenceDate: 0)
    var second = 0
    var warnedAt: Int?
    var endedAt: Int?
    var savedTo: Int?   // the saved workout's end, seconds from the start
    var running = true

    init() {
        quiet = WorkoutQuiet(now: t0)
        quiet.started(t0)
    }

    mutating func play(_ activity: GameActivity, for seconds: Int, touchEvery: Int = 0) {
        for _ in 0..<seconds {
            second += 1
            let now = t0.addingTimeInterval(TimeInterval(second))
            if touchEvery > 0 && second % touchEvery == 0 { quiet.touched(now) }
            switch quiet.tick(activity, running: running, now: now) {
            case .none: break
            case .warn:
                if warnedAt == nil { warnedAt = second }
                check(quiet.endsAt != nil, "a warning with no end time at \(second)")
            case .end:
                check(running, "ended twice")
                endedAt = second
                savedTo = Int(quiet.lastActive.timeIntervalSince(t0))
                running = false
            }
        }
    }
}

let min = 60

@main
enum WorkoutQuietCheck {
    static func main() {
        // started by hand, no game ever: 5 minutes, warned at 4, saved to the start (discarded)
        do {
            var r = Run()
            r.play(.gone, for: 10 * min)
            check(r.warnedAt == 4 * min, "hand start, no game: warned at \(String(describing: r.warnedAt)), want 240")
            check(r.endedAt == 5 * min, "hand start, no game: ended at \(String(describing: r.endedAt)), want 300")
            check(r.savedTo == 0, "hand start, no game: saved to \(String(describing: r.savedTo)), want 0")
        }

        // a game played, then closed: 5 minutes after the last play, saved to it
        do {
            var r = Run()
            r.play(.playing, for: 20 * min)
            r.play(.gone, for: 10 * min)
            check(r.warnedAt == 24 * min, "closed: warned at \(String(describing: r.warnedAt)), want 1440")
            check(r.endedAt == 25 * min, "closed: ended at \(String(describing: r.endedAt)), want 1500")
            check(r.savedTo == 20 * min, "closed: saved to \(String(describing: r.savedTo)), want 1200")
        }

        // left at its menus, or sent to the background (idle states): 10 minutes
        do {
            var r = Run()
            r.play(.playing, for: 5 * min)
            r.play(.menus, for: 20 * min)
            check(r.warnedAt == 14 * min && r.endedAt == 15 * min && r.savedTo == 5 * min,
                  "menus: warned \(String(describing: r.warnedAt)) ended \(String(describing: r.endedAt)) saved \(String(describing: r.savedTo)), want 840/900/300")
        }

        // paused and left: 10 minutes
        do {
            var r = Run()
            r.play(.playing, for: 5 * min)
            r.play(.paused, for: 20 * min)
            check(r.endedAt == 15 * min, "paused: ended at \(String(describing: r.endedAt)), want 900")
        }

        // paused, but the player turns the watch's pages every 3 minutes: it stays
        do {
            var r = Run()
            r.play(.playing, for: 5 * min)
            r.play(.paused, for: 30 * min, touchEvery: 3 * min)
            check(r.warnedAt == nil && r.endedAt == nil, "paused with touches: warned \(String(describing: r.warnedAt)) ended \(String(describing: r.endedAt))")
        }

        // warned, then Keep going: 10 more minutes at the menus
        do {
            var r = Run()
            r.play(.menus, for: 9 * min + 30)   // warned at 9:00
            check(r.warnedAt == 9 * min, "keep going: warned at \(String(describing: r.warnedAt)), want 540")
            r.quiet.touched(r.t0.addingTimeInterval(TimeInterval(r.second)))
            check(r.quiet.endsAt == nil, "keep going: the warning stayed")
            r.play(.menus, for: 12 * min)
            check(r.endedAt == 9 * min + 30 + 10 * min, "keep going: ended at \(String(describing: r.endedAt)), want 1170")
        }

        // 7 minutes at the menus, then the game closed: past its 5 already, still a full minute's warning
        do {
            var r = Run()
            r.play(.menus, for: 7 * min)
            r.play(.gone, for: 5 * min)
            check(r.warnedAt == 7 * min + 1, "menus then gone: warned at \(String(describing: r.warnedAt)), want 421")
            check(r.endedAt == 8 * min + 1, "menus then gone: ended at \(String(describing: r.endedAt)), want 481")
        }

        // gone into the warning, then the game back at its menus: the warning goes, the menus' 10 minutes hold
        do {
            var r = Run()
            r.play(.gone, for: 4 * min + 30)
            check(r.quiet.endsAt != nil, "gone then menus: no warning at 4:30")
            r.play(.menus, for: 1)
            check(r.quiet.endsAt == nil, "gone then menus: the warning stayed with the menus' wait")
            r.play(.menus, for: 10 * min)
            check(r.endedAt == 10 * min, "gone then menus: ended at \(String(describing: r.endedAt)), want 600")
        }

        // warned, then the level runs again: no end
        do {
            var r = Run()
            r.play(.menus, for: 9 * min + 30)
            r.play(.playing, for: 1)
            check(r.quiet.endsAt == nil, "play back: the warning stayed")
            r.play(.playing, for: 30 * min)
            check(r.endedAt == nil, "play back: ended at \(String(describing: r.endedAt))")
        }

        // no workout running: nothing to warn or end
        do {
            var r = Run()
            r.running = false
            r.play(.gone, for: 30 * min)
            check(r.warnedAt == nil && r.endedAt == nil && r.quiet.endsAt == nil, "not running: warned or ended")
        }

        if failures > 0 { exit(1) }
        print("PASS")
    }
}

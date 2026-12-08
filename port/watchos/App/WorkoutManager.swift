// The workout during a game (docs/apple-watch.md): it keeps the app up with
// the wrist down (the screen dims instead of going to the clock), measures the
// heart rate, saves the game to Fitness as Fitness Gaming, and is mirrored to
// the iPhone app, which HealthKit then keeps running in the background: the
// relay a Quest or a PC talks to (port/ios/ios_watch.mm).
import Foundation
import HealthKit
import WatchKit

/// When a workout starts by itself (Settings > Workout). Owner 2026-12-08: no
/// game takes the watch over unasked, but a Quest's or a PC's needs one: the
/// iPhone app that passes it on runs in the background only while a workout
/// is mirrored to it, so leaving that app asks the watch for one
/// (ios_watch.mm relayKeepAlive, GEVRWatchDelegate).
enum WorkoutStart: String, CaseIterable, Identifiable {
    case off, relay, always
    var id: String { rawValue }
    var title: String {
        switch self {
        case .off: return "Off"
        case .relay: return "Quest & PC"
        case .always: return "Every game"
        }
    }
}

@MainActor
final class WorkoutManager: NSObject, ObservableObject {
    static let shared = WorkoutManager()

    @Published private(set) var running = false
    @Published private(set) var heartRate = 0
    /// the newest heart rate the watch measured on its own (no workout): Bond's Watch shows it
    @Published private(set) var lastHeartRate = 0
    @Published private(set) var calories: Double = 0
    @Published private(set) var startedAt: Date?
    @Published private(set) var moveProgress: Double = 0   // today's Move ring, 0...1+
    @Published private(set) var exerciseMinutes = 0        // today's Exercise ring
    @Published private(set) var standHours = 0             // today's Stand ring
    @Published private(set) var steps = 0                  // today's
    @Published private(set) var activeCalories = 0         // today's Move ring, in kcal
    @Published private(set) var authorized = false
    /// the workout ends then unless play comes back or the player keeps it
    /// (the minute's warning over the pages: WorkoutEndingBanner)
    @Published private(set) var endsAt: Date?

    private let store = HKHealthStore()
    private var session: HKWorkoutSession?
    private var builder: HKLiveWorkoutBuilder?
    private var moveQueriedAt = Date.distantPast
    private var heartQueriedAt = Date.distantPast

    /// the workout's end by itself (WorkoutQuiet); the saved workout ends at
    /// the last play, not the idle minutes after (end(at:))
    private var quiet = WorkoutQuiet(now: Date(), scale: WorkoutManager.timeScale)
    #if targetEnvironment(simulator)
    /// simulator checks: SIMCTL_CHILD_GEVR_WATCH_WORKOUT_SCALE=0.1 makes the waits a tenth
    private static let timeScale = Double(ProcessInfo.processInfo.environment["GEVR_WATCH_WORKOUT_SCALE"] ?? "") ?? 1
    /// screenshots: the warning shown with no workout (GEVR_WATCH_DO=ending@3)
    private var previewing = false
    func previewEnding() {
        previewing = true
        endsAt = Date().addingTimeInterval(60)
    }
    #else
    private static let timeScale = 1.0
    private let previewing = false
    #endif
    /// the end the delegate saves (end(at:)), nil: when the session ended
    private var endDate: Date?

    func requestAuthorization() async {
        guard HKHealthStore.isHealthDataAvailable() else { return }
        let share: Set<HKSampleType> = [HKQuantityType.workoutType(), HKQuantityType(.activeEnergyBurned)]
        let read: Set<HKObjectType> = [HKQuantityType(.heartRate), HKQuantityType(.activeEnergyBurned),
                                       HKObjectType.activitySummaryType(), HKQuantityType.workoutType(),
                                       HKQuantityType(.stepCount)]
        do {
            try await store.requestAuthorization(toShare: share, read: read)
            authorized = true
            refreshMove(force: true)
        } catch {
            authorized = false
        }
    }

    func start() {
        guard !running, HKHealthStore.isHealthDataAvailable() else { return }
        let config = HKWorkoutConfiguration()
        config.activityType = .fitnessGaming
        config.locationType = .indoor
        do {
            let session = try HKWorkoutSession(healthStore: store, configuration: config)
            let builder = session.associatedWorkoutBuilder()
            builder.dataSource = HKLiveWorkoutDataSource(healthStore: store, workoutConfiguration: config)
            session.delegate = self
            builder.delegate = self
            self.session = session
            self.builder = builder
            let start = Date()
            session.startActivity(with: start)
            builder.beginCollection(withStart: start) { _, _ in }
            startedAt = start
            running = true
            quiet.started(start)
            endsAt = nil
            endDate = nil
            Task {
                // the iPhone app wakes for it and keeps the relay up (iOS 17)
                try? await session.startMirroringToCompanionDevice()
            }
            GameIntents.donateWatchButton()
        } catch {
            running = false
        }
    }

    /// ended by hand: saved to now
    func end() { end(at: nil) }

    /// ended, saved as ending at the date (the last play), or now
    private func end(at date: Date?) {
        guard let session, running else { return }
        endDate = date
        endsAt = nil
        session.end()
        running = false
    }

    /// a touch on the watch (a press, a page turned in a game, Keep going): play goes on
    func touched() {
        quiet.touched(Date())
        endsAt = nil
    }

    /// once a second (CompanionLink.tick): a game starts it, a long quiet ends it
    func gameTick(_ activity: GameActivity) {
        refreshMove(force: false)
        refreshLastHeart()
        if activity == .playing, !running, WatchSettings.shared.workoutStart == .always,
           WKApplication.shared().applicationState == .active {   // a workout only starts in front
            start()
        }
        let step = quiet.tick(activity, running: running, now: Date())
        if endsAt != quiet.endsAt && !previewing { endsAt = quiet.endsAt }
        switch step {
        case .none: break
        case .warn: WKInterfaceDevice.current().play(.notification)   // the workout runs: it taps in the background too
        case .end:
            end(at: quiet.lastActive)
            WKInterfaceDevice.current().play(.stop)
        }
    }

    /// the watch measures the heart rate every few minutes by itself: its newest
    /// sample of the last hour, once a minute, for the face out of a workout
    private func refreshLastHeart() {
        guard authorized, !running, Date().timeIntervalSince(heartQueriedAt) > 60 else { return }
        heartQueriedAt = Date()
        let hourAgo = HKQuery.predicateForSamples(withStart: Date().addingTimeInterval(-3600), end: nil)
        let newest = NSSortDescriptor(key: HKSampleSortIdentifierEndDate, ascending: false)
        let query = HKSampleQuery(sampleType: HKQuantityType(.heartRate), predicate: hourAgo, limit: 1,
                                  sortDescriptors: [newest]) { _, samples, _ in
            let bpm = (samples?.first as? HKQuantitySample)?.quantity
                .doubleValue(for: HKUnit.count().unitDivided(by: .minute())) ?? 0
            Task { @MainActor in self.lastHeartRate = Int(bpm.rounded()) }
        }
        store.execute(query)
    }

    /// today's Move ring, every 5 minutes (the watch face's left arc out of a game)
    private func refreshMove(force: Bool) {
        guard authorized || force, force || Date().timeIntervalSince(moveQueriedAt) > 300 else { return }
        moveQueriedAt = Date()
        let calendar = Calendar.current
        var today = calendar.dateComponents([.era, .year, .month, .day], from: Date())
        today.calendar = calendar
        let predicate = HKQuery.predicate(forActivitySummariesBetweenStart: today, end: today)
        let query = HKActivitySummaryQuery(predicate: predicate) { _, summaries, _ in
            guard let s = summaries?.first else { return }
            let goal = s.activeEnergyBurnedGoal.doubleValue(for: .kilocalorie())
            let burned = s.activeEnergyBurned.doubleValue(for: .kilocalorie())
            let progress = goal > 0 ? burned / goal : 0
            let exercise = Int(s.appleExerciseTime.doubleValue(for: .minute()).rounded())
            let stand = Int(s.appleStandHours.doubleValue(for: .count()).rounded())
            Task { @MainActor in
                self.moveProgress = progress
                self.activeCalories = Int(burned.rounded())
                self.exerciseMinutes = exercise
                self.standHours = stand
            }
        }
        store.execute(query)
        // and today's steps
        let midnight = Calendar.current.startOfDay(for: Date())
        let stepsQuery = HKStatisticsQuery(quantityType: HKQuantityType(.stepCount),
                                           quantitySamplePredicate: HKQuery.predicateForSamples(withStart: midnight, end: nil),
                                           options: .cumulativeSum) { _, stats, _ in
            let n = Int((stats?.sumQuantity()?.doubleValue(for: .count()) ?? 0).rounded())
            Task { @MainActor in self.steps = n }
        }
        store.execute(stepsQuery)
    }
}

extension WorkoutManager: HKWorkoutSessionDelegate {
    nonisolated func workoutSession(_ workoutSession: HKWorkoutSession, didChangeTo toState: HKWorkoutSessionState,
                                    from fromState: HKWorkoutSessionState, date: Date) {
        guard toState == .ended else { return }
        Task { @MainActor in
            guard let builder = self.builder else { return }
            // ended by its quiet: saved to the last play, the idle minutes left
            // out; a workout with under a minute of play (started by hand, no game
            // came) is not saved at all
            let start = self.startedAt ?? date
            let end = min(max(self.endDate ?? date, start), date)
            if self.endDate != nil && end.timeIntervalSince(start) < 60 {
                builder.discardWorkout()
            } else {
                builder.endCollection(withEnd: end) { ok, _ in
                    if ok {
                        builder.finishWorkout { _, _ in }
                    } else {   // not taken (a sample past it): saved to the session's end
                        builder.endCollection(withEnd: date) { _, _ in builder.finishWorkout { _, _ in } }
                    }
                }
            }
            self.endDate = nil
            self.endsAt = nil
            self.running = false
            self.heartRate = 0
            self.session = nil
            self.builder = nil
            self.startedAt = nil
        }
    }

    nonisolated func workoutSession(_ workoutSession: HKWorkoutSession, didFailWithError error: Error) {
        Task { @MainActor in
            self.running = false
            self.endsAt = nil
        }
    }
}

extension WorkoutManager: HKLiveWorkoutBuilderDelegate {
    nonisolated func workoutBuilderDidCollectEvent(_ workoutBuilder: HKLiveWorkoutBuilder) {}

    nonisolated func workoutBuilder(_ workoutBuilder: HKLiveWorkoutBuilder, didCollectDataOf collectedTypes: Set<HKSampleType>) {
        let hr = workoutBuilder.statistics(for: HKQuantityType(.heartRate))?
            .mostRecentQuantity()?.doubleValue(for: HKUnit.count().unitDivided(by: .minute()))
        let kcal = workoutBuilder.statistics(for: HKQuantityType(.activeEnergyBurned))?
            .sumQuantity()?.doubleValue(for: .kilocalorie())
        Task { @MainActor in
            if let hr { self.heartRate = Int(hr.rounded()) }
            if let kcal { self.calories = kcal }
        }
    }
}

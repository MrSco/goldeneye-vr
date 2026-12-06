// The workout during a game (docs/apple-watch.md): it keeps the app up with
// the wrist down (the screen dims instead of going to the clock), measures the
// heart rate, saves the game to Fitness as Fitness Gaming, and is mirrored to
// the iPhone app, which HealthKit then keeps running in the background: the
// relay a Quest or a PC talks to (port/ios/ios_watch.mm).
import Foundation
import HealthKit
import WatchKit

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

    private let store = HKHealthStore()
    private var session: HKWorkoutSession?
    private var builder: HKLiveWorkoutBuilder?
    private var quietSince: Date?
    private var startedByGame = false
    private var moveQueriedAt = Date.distantPast
    private var heartQueriedAt = Date.distantPast

    /// a game that has been gone this long ends the workout it started
    private let endAfterQuiet: TimeInterval = 5 * 60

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

    func start(byGame: Bool) {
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
            startedByGame = byGame
            let start = Date()
            session.startActivity(with: start)
            builder.beginCollection(withStart: start) { _, _ in }
            startedAt = start
            running = true
            quietSince = nil
            Task {
                // the iPhone app wakes for it and keeps the relay up (iOS 17)
                try? await session.startMirroringToCompanionDevice()
            }
            GameIntents.donateWatchButton()
        } catch {
            running = false
        }
    }

    func end() {
        guard let session, running else { return }
        session.end()
        running = false
    }

    /// once a second (CompanionLink.tick): a game starts it, a long quiet ends the one it started
    func gameTick(inGame: Bool) {
        refreshMove(force: false)
        refreshLastHeart()
        if inGame {
            quietSince = nil
            if !running, WatchSettings.shared.autoWorkout,
               WKApplication.shared().applicationState == .active {   // a workout only starts in front
                start(byGame: true)
            }
        } else if running && startedByGame {
            if quietSince == nil { quietSince = Date() }
            if let q = quietSince, Date().timeIntervalSince(q) > endAfterQuiet { end() }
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
            builder.endCollection(withEnd: date) { _, _ in
                builder.finishWorkout { _, _ in }
            }
            self.running = false
            self.heartRate = 0
            self.session = nil
            self.builder = nil
            self.startedAt = nil
        }
    }

    nonisolated func workoutSession(_ workoutSession: HKWorkoutSession, didFailWithError error: Error) {
        Task { @MainActor in self.running = false }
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

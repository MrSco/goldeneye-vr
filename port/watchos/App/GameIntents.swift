// The Ultra's Action Button (docs/apple-watch.md). Set to GoldenEye VR in the
// watch's Settings > Action Button, its first press starts the game workout
// (StartWorkoutIntent); during the workout each press opens or closes the
// in-game watch (an intent donated once the workout runs).
import AppIntents
import Foundation

enum GameWorkoutStyle: String, AppEnum {
    case play

    static var typeDisplayRepresentation: TypeDisplayRepresentation = "Game"
    static var caseDisplayRepresentations: [GameWorkoutStyle: DisplayRepresentation] = [
        .play: DisplayRepresentation(title: "Play GoldenEye VR", image: .init(systemName: "gamecontroller.fill")),
    ]
}

struct StartGameWorkoutIntent: StartWorkoutIntent {
    static var title: LocalizedStringResource = "Play GoldenEye VR"
    static var openAppWhenRun = true

    @Parameter(title: "Game")
    var workoutStyle: GameWorkoutStyle

    static var suggestedWorkouts: [StartGameWorkoutIntent] = [StartGameWorkoutIntent(style: .play)]

    init() {}
    init(style: GameWorkoutStyle) { workoutStyle = style }

    var displayRepresentation: DisplayRepresentation {
        GameWorkoutStyle.caseDisplayRepresentations[workoutStyle] ?? DisplayRepresentation(title: "Play GoldenEye VR")
    }

    @MainActor
    func perform() async throws -> some IntentResult {
        WorkoutManager.shared.start(byGame: false)
        return .result()
    }
}

/// A press during the workout: Bond's watch in the game
struct OpenGameWatchIntent: AppIntent {
    static var title: LocalizedStringResource = "Open Bond's Watch"
    static var description = IntentDescription("Opens or closes the watch in GoldenEye VR.")

    @MainActor
    func perform() async throws -> some IntentResult {
        CompanionLink.shared.pressWatchButton()
        return .result()
    }
}

enum GameIntents {
    /// after the workout starts: the Action Button's presses come to OpenGameWatchIntent
    static func donateWatchButton() {
        Task {
            _ = try? await IntentDonationManager.shared.donate(intent: OpenGameWatchIntent())
        }
    }
}

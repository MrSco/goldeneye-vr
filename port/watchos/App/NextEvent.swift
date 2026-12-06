// The next calendar event for Bond's Watch's bottom line ("9:00 AM · DENTIST",
// "NOW · STANDUP"): the next timed event in the coming 36 hours, from the
// calendars the watch has (synced from the iPhone). Asks for calendar access
// once; without it the line stays empty.
import EventKit
import Foundation

@MainActor
final class NextEvent: ObservableObject {
    static let shared = NextEvent()

    @Published private(set) var line = ""

    private let store = EKEventStore()
    private var refreshedAt = Date.distantPast

    func start() {
        NotificationCenter.default.addObserver(forName: .EKEventStoreChanged, object: store, queue: .main) { _ in
            Task { @MainActor in NextEvent.shared.refresh(force: true) }
        }
        Task {
            if EKEventStore.authorizationStatus(for: .event) == .notDetermined {
                _ = try? await store.requestFullAccessToEvents()
            }
            refresh(force: true)
        }
    }

    /// once a minute (CompanionLink's tick), at once when the calendars change
    func refresh(force: Bool) {
        guard force || Date().timeIntervalSince(refreshedAt) > 60 else { return }
        refreshedAt = Date()
        guard EKEventStore.authorizationStatus(for: .event) == .fullAccess else {
            line = ""
            return
        }
        let now = Date()
        let until = now.addingTimeInterval(36 * 3600)
        let next = store.events(matching: store.predicateForEvents(withStart: now, end: until, calendars: nil))
            .filter { !$0.isAllDay && $0.endDate > now }
            .min { $0.startDate < $1.startDate }
        let text = next.map { Self.describe($0, now: now) } ?? ""
        if text != line { line = text }
    }

    private static func describe(_ event: EKEvent, now: Date) -> String {
        let title = (event.title ?? "").uppercased()
        if event.startDate <= now { return "NOW · " + title }
        let f = DateFormatter()
        f.setLocalizedDateFormatFromTemplate(Calendar.current.isDateInToday(event.startDate) ? "jmm" : "EEE jmm")
        return f.string(from: event.startDate).uppercased() + " · " + title
    }
}

import Foundation
import AppIntents

@_silgen_name("ios_workout_ai_queue_canonical_workout")
private func ios_workout_ai_queue_canonical_workout(_ canonicalJson: UnsafePointer<CChar>?,
                                                    _ outError: UnsafeMutablePointer<UnsafeMutablePointer<CChar>?>?) -> Bool

@_silgen_name("ios_workout_ai_free_string")
private func ios_workout_ai_free_string(_ value: UnsafeMutablePointer<CChar>?)

@available(iOS 16.0, *)
private func queueCanonicalWorkoutFromIntent(_ canonicalJson: String) throws {
    var errorPointer: UnsafeMutablePointer<CChar>?
    let queued = canonicalJson.withCString { jsonPointer in
        ios_workout_ai_queue_canonical_workout(jsonPointer, &errorPointer)
    }

    let errorMessage: String? = {
        guard let errorPointer else {
            return nil
        }
        defer { ios_workout_ai_free_string(errorPointer) }
        return String(cString: errorPointer)
    }()

    if !queued {
        throw NSError(domain: "QZWorkoutIntent",
                      code: 1,
                      userInfo: [NSLocalizedDescriptionKey: errorMessage ?? "Unable to queue workout"])
    }
}

@available(iOS 16.0, *)
enum WorkoutShortcutDevice: String, AppEnum {
    case bike
    case treadmill
    case elliptical
    case rower

    static var typeDisplayRepresentation = TypeDisplayRepresentation(name: "Workout Device")
    static var caseDisplayRepresentations: [WorkoutShortcutDevice: DisplayRepresentation] = [
        .bike: DisplayRepresentation(title: "Bike"),
        .treadmill: DisplayRepresentation(title: "Treadmill"),
        .elliptical: DisplayRepresentation(title: "Elliptical"),
        .rower: DisplayRepresentation(title: "Rower")
    ]
}

@available(iOS 16.0, *)
enum WorkoutShortcutIntensity: String, AppEnum {
    case easy
    case moderate
    case hard

    static var typeDisplayRepresentation = TypeDisplayRepresentation(name: "Workout Intensity")
    static var caseDisplayRepresentations: [WorkoutShortcutIntensity: DisplayRepresentation] = [
        .easy: DisplayRepresentation(title: "Easy"),
        .moderate: DisplayRepresentation(title: "Moderate"),
        .hard: DisplayRepresentation(title: "Hard")
    ]
}

@available(iOS 16.0, *)
struct StartQuickWorkoutIntent: AppIntent {
    static var title: LocalizedStringResource = "Preview Quick Workout"
    static var description = IntentDescription("Create a structured workout for review in QZ.")
    static var openAppWhenRun = true

    @Parameter(title: "Duration Minutes", default: 45)
    var durationMinutes: Int

    @Parameter(title: "Device", default: .bike)
    var device: WorkoutShortcutDevice

    @Parameter(title: "Intensity", default: .moderate)
    var intensity: WorkoutShortcutIntensity

    func perform() async throws -> some IntentResult & ProvidesDialog {
        let service = WorkoutAIService()
        let canonicalJson = service.buildQuickWorkoutCanonicalJson(durationMinutes: durationMinutes,
                                                                  device: device.rawValue,
                                                                  intensity: intensity.rawValue)
        try queueCanonicalWorkoutFromIntent(canonicalJson)

        return .result(dialog: "Workout prepared for preview in Training Programs. Review the intervals and connected equipment in QZ before starting manually.")
    }
}

@available(iOS 16.0, *)
struct GenerateCustomWorkoutIntent: AppIntent {
    static var title: LocalizedStringResource = "Generate Custom Workout"
    static var description = IntentDescription("Generate an on-device workout for review in QZ.")
    static var openAppWhenRun = true

    @Parameter(title: "Request")
    var request: String

    @Parameter(title: "Device", default: .bike)
    var device: WorkoutShortcutDevice

    func perform() async throws -> some IntentResult & ProvidesDialog {
        let service = WorkoutAIService()
        let canonicalJson = try await withCheckedThrowingContinuation { (continuation: CheckedContinuation<String, Error>) in
            service.generateCanonicalWorkout(prompt: request, device: device.rawValue) { json, error in
                if let json {
                    continuation.resume(returning: json as String)
                } else {
                    continuation.resume(throwing: NSError(domain: "QZWorkoutIntent",
                                                          code: 2,
                                                          userInfo: [NSLocalizedDescriptionKey: (error as String?) ?? "AI generation failed"]))
                }
            }
        }

        do {
            try queueCanonicalWorkoutFromIntent(canonicalJson)
        } catch {
            throw NSError(domain: "QZWorkoutIntent",
                          code: 3,
                          userInfo: [NSLocalizedDescriptionKey: error.localizedDescription])
        }

        return .result(dialog: "Custom workout prepared for preview in Training Programs. Review the intervals and connected equipment in QZ before starting manually.")
    }
}

@available(iOS 16.0, *)
struct QZWorkoutShortcuts: AppShortcutsProvider {
    static var appShortcuts: [AppShortcut] {
        AppShortcut(
            intent: StartQuickWorkoutIntent(),
            phrases: [
                "Preview a workout in \(.applicationName)",
                "Create a workout in \(.applicationName)"
            ],
            shortTitle: "Quick Workout",
            systemImageName: "figure.indoor.cycle"
        )
        AppShortcut(
            intent: GenerateCustomWorkoutIntent(),
            phrases: [
                "Generate a custom workout in \(.applicationName)",
                "Create a custom workout in \(.applicationName)"
            ],
            shortTitle: "Custom Workout",
            systemImageName: "waveform.and.mic"
        )
    }
}

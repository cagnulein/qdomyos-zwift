import Foundation

func date(_ seconds: Double) -> Date { Date(timeIntervalSince1970: seconds) }
func check(_ boundaries: [Double], _ expected: [(Double, Double)]) {
    let intervals = workoutSegmentIntervals(start: date(100), end: date(200), boundaries: boundaries)
    precondition(intervals.count == expected.count, "Unexpected number of intervals: \(intervals)")
    for (interval, pair) in zip(intervals, expected) {
        precondition(interval.start == date(pair.0) && interval.end == date(pair.1), "Wrong interval: \(interval)")
    }
}
check([], [])
check([130], [(100, 130), (130, 200)])
check([170, 130, 130], [(100, 130), (130, 170), (170, 200)])
check([0, 100, 200, 201, .nan, .infinity, 150], [(100, 150), (150, 200)])
precondition(workoutSegmentIntervals(start: date(200), end: date(100), boundaries: [150]).isEmpty)
print("HealthKit segment interval tests passed")

func boundary(_ timestamp: Double, _ kind: WorkoutBoundaryKind, _ meters: Double = 0) -> WorkoutBoundary {
    WorkoutBoundary(timestamp: timestamp, kind: kind, meters: meters)
}
let mixed = [
    boundary(190, .segment), boundary(140, .distanceLap, 1000),
    boundary(120, .segment), boundary(170, .distanceLap, 1000),
    boundary(140, .distanceLap, 1000), boundary(90, .distanceLap, 1000),
    boundary(210, .distanceLap, 1000), boundary(100, .distanceLap, 1000)
]
let laps = workoutDistanceLaps(start: date(100), end: date(200), boundaries: mixed)
precondition(laps.map { $0.interval } == [DateInterval(start: date(100), end: date(140)),
                                         DateInterval(start: date(140), end: date(170))])
precondition(laps.map { $0.meters } == [1000, 1000])
let segments = workoutTrainingSegments(start: date(100), end: date(200), boundaries: mixed)
precondition(segments == [DateInterval(start: date(100), end: date(120)),
                          DateInterval(start: date(120), end: date(190)),
                          DateInterval(start: date(190), end: date(200))])
let reset = mixed + [boundary(150, .segmentAndLapReset)]
let resetLaps = workoutDistanceLaps(start: date(100), end: date(200), boundaries: reset)
precondition(resetLaps.count == 2 && resetLaps[1].interval.start == date(150))
precondition(workoutTrainingSegments(start: date(100), end: date(200), boundaries: reset).count == 4)
precondition(workoutDistanceLaps(start: date(100), end: date(200), boundaries: [boundary(130, .segment)]).isEmpty)
precondition(workoutTrainingSegments(start: date(100), end: date(200), boundaries: [boundary(130, .distanceLap, 1000)]).isEmpty)
precondition(workoutDistanceLaps(start: date(100), end: date(200), boundaries: [boundary(200, .distanceLap, 500)]).count == 1)
precondition(workoutDistanceLaps(start: date(100), end: date(200), boundaries: [boundary(130, .distanceLap, 0), boundary(.nan, .distanceLap, 1000)]).isEmpty)
let encoded = mixed.map { $0.wire }
precondition(decodedWorkoutBoundaries(typed: encoded, legacy: [123]) == mixed)
precondition(decodedWorkoutBoundaries(typed: [], legacy: [123]).isEmpty)
precondition(decodedWorkoutBoundaries(typed: nil, legacy: [123]) == [boundary(123, .segment)])
precondition(decodedWorkoutBoundaries(typed: [[123, 1, -1], [123, 99, 0], [123, .nan, 0], [123]], legacy: []).isEmpty)
print("Typed HealthKit boundary regression tests passed")

// Yuri's 8 distance laps and four unrelated training transitions: all 8 laps
// remain complete and the four phase boundaries produce five separate segments.
let yuri = (1...8).map { boundary(100 + Double($0) * 400, .distanceLap, 1000) } +
           [boundary(200, .segment), boundary(1000, .segment), boundary(2200, .segment), boundary(3250, .segment)]
precondition(workoutDistanceLaps(start: date(100), end: date(3500), boundaries: yuri).count == 8)
precondition(workoutTrainingSegments(start: date(100), end: date(3500), boundaries: yuri).count == 5)

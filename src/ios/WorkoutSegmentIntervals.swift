import Foundation

// Returns non-overlapping intervals, including the final interval after the last boundary.
// A workout without boundaries has no explicit segments.
func workoutSegmentIntervals(start: Date, end: Date, boundaries: [Double]) -> [DateInterval] {
    guard end > start else { return [] }
    let times = Set(boundaries.filter { $0.isFinite && $0 > start.timeIntervalSince1970 && $0 < end.timeIntervalSince1970 }).sorted()
    guard !times.isEmpty else { return [] }
    var result: [DateInterval] = []
    var previous = start
    for timestamp in times + [end.timeIntervalSince1970] {
        let next = Date(timeIntervalSince1970: timestamp)
        result.append(DateInterval(start: previous, end: next))
        previous = next
    }
    return result
}

// Typed boundary payload shared by iPhone and Watch. Legacy peers still receive timestamp-only
// segment boundaries; typed peers never reinterpret an AutoLap as a training interval.
enum WorkoutBoundaryKind: Int {
    case segment = 0
    case distanceLap = 1
    case segmentAndLapReset = 2
}

struct WorkoutBoundary: Hashable {
    let timestamp: Double
    let kind: WorkoutBoundaryKind
    let meters: Double

    init(timestamp: Double, kind: WorkoutBoundaryKind, meters: Double = 0) {
        self.timestamp = timestamp
        self.kind = kind
        self.meters = meters
    }

    var wire: [Double] { [timestamp, Double(kind.rawValue), meters] }

    init?(wire: [Double]) {
        guard wire.count == 3, wire[0].isFinite, wire[1].isFinite,
              wire[1] >= 0, wire[1] <= 2, wire[1].rounded() == wire[1],
              let kind = WorkoutBoundaryKind(rawValue: Int(wire[1])),
              wire[2].isFinite, wire[2] >= 0,
              (kind == .distanceLap ? wire[2] > 0 : wire[2] == 0) else { return nil }
        self.init(timestamp: wire[0], kind: kind, meters: wire[2])
    }
}

struct WorkoutDistanceLap {
    let interval: DateInterval
    let meters: Double
}

func workoutDistanceLaps(start: Date, end: Date, boundaries: [WorkoutBoundary]) -> [WorkoutDistanceLap] {
    guard end > start else { return [] }
    let ordered = Set(boundaries.filter {
        $0.timestamp.isFinite && $0.timestamp > start.timeIntervalSince1970 &&
        $0.timestamp <= end.timeIntervalSince1970 &&
        ($0.kind == .segmentAndLapReset || ($0.kind == .distanceLap && $0.meters.isFinite && $0.meters > 0))
    }).sorted {
        // At an identical timestamp close an actual lap before applying a manual reset.
        if $0.timestamp == $1.timestamp {
            if $0.kind == $1.kind { return $0.meters < $1.meters }
            return $0.kind.rawValue < $1.kind.rawValue
        }
        return $0.timestamp < $1.timestamp
    }
    var previous = start
    var laps: [WorkoutDistanceLap] = []
    for boundary in ordered {
        let next = Date(timeIntervalSince1970: boundary.timestamp)
        guard next > previous else { continue }
        if boundary.kind == .distanceLap {
            laps.append(WorkoutDistanceLap(interval: DateInterval(start: previous, end: next), meters: boundary.meters))
        }
        // Manual/phase laps reset QZ's distance lap counter; do not span that reset.
        previous = next
    }
    // Never label the unfinished final stretch as a full distance lap.
    return laps
}

func workoutTrainingSegments(start: Date, end: Date, boundaries: [WorkoutBoundary]) -> [DateInterval] {
    workoutSegmentIntervals(start: start, end: end, boundaries: boundaries.filter {
        $0.kind != .distanceLap
    }.map { $0.timestamp })
}

func decodedWorkoutBoundaries(typed: [[Double]]?, legacy: [Double]) -> [WorkoutBoundary] {
    if let typed = typed { return typed.compactMap { WorkoutBoundary(wire: $0) } }
    return legacy.filter { $0.isFinite }.map { WorkoutBoundary(timestamp: $0, kind: .segment) }
}

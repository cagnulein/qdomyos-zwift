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

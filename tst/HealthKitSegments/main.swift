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

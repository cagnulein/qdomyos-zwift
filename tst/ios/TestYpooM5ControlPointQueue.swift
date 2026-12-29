import CoreBluetooth
import Foundation

// Run with: python3 tools/test_ypoo_m5_ios_control.py (macOS with Xcode).
@main
struct TestYpooM5ControlPointQueue {
    static func main() {
        for forward in [false, true] {
            for send in [false, true] {
                let features = virtualTreadmillFTMSFeatures(forwardControl: forward, sendDistance: send)
                let legacy: [UInt8] = forward ? [0x0d, 0x14, 0, 0, 0x03, 0, 0, 0] : [0x83, 0x14, 0, 0, 0x0c, 0xe0, 0, 0]
                var expected = legacy
                if !send { expected[0] &= 0xfb }
                precondition(features == Data(expected))
            }
        }
        // Both FTMS packet layouts omit the distance field, including after reconnect.
        for distance: UInt64 in [2720, 3710] {
            let legacy = encodeVirtualTreadmillData(speed: 500, inclination: 20, heartRate: 80,
                                                    elapsed: 1800, distanceMeters: distance, includeAverageSpeed: false, sendDistance: false)
            precondition(legacy == Data([0x08, 0x05, 0xf4, 0x01, 20, 0, 20, 0, 80, 0x08, 0x07]))
            let modern = encodeVirtualTreadmillData(speed: 500, inclination: 20, heartRate: 80,
                                                    elapsed: 1800, distanceMeters: distance, includeAverageSpeed: true, sendDistance: false)
            let average = UInt16(Double(distance) * 3.6 / 1800 * 100)
            precondition(modern == Data([0x0a, 0x05, 0xf4, 0x01, UInt8(average & 0xff),
                                         UInt8(average >> 8), 20, 0, 20, 0, 80, 0x08, 0x07]))
            for includeAverage in [false, true] {
                let withDistance = encodeVirtualTreadmillData(speed: 500, inclination: 20, heartRate: 80,
                    elapsed: 1800, distanceMeters: distance, includeAverageSpeed: includeAverage)
                var expected = includeAverage ? modern : legacy
                expected[0] |= 0x04
                let offset = includeAverage ? 6 : 4
                expected.insert(contentsOf: [UInt8(distance & 0xff), UInt8((distance >> 8) & 0xff),
                    UInt8((distance >> 16) & 0xff)], at: offset)
                precondition(withDistance == expected)
            }
        }
        // Keep the Objective-C selector used by lockscreen.mm aligned with Swift.
        let forwarding = #selector(virtualtreadmill_zwift.enableControlPointForwarding(speedRange:inclineRange:))
        precondition(NSStringFromSelector(forwarding) == "enableControlPointForwardingWithSpeedRange:inclineRange:")
        let wahoo = makeWahooRunService()
        precondition(wahoo.uuid == wahooRunServiceUUID && wahoo.isPrimary)
        let chars = wahoo.characteristics ?? []
        precondition(chars.count == 2)
        precondition(chars[0].uuid == wahooRunNotifyUUID && chars[0].properties.contains([.read, .notify, .writeWithoutResponse]))
        precondition(chars[1].uuid == wahooRunWriteUUID && chars[1].properties.contains([.writeWithoutResponse, .indicate]))
        precondition(wahooRunGrade(Data([0x11, 0x28, 0x04])) == 1064)
        precondition(wahooRunGrade(Data([0x11, 0x47, 0x04])) == 1095)
        precondition(wahooRunGrade(Data([0x11, 0x9c, 0xff])) == -100)
        precondition(wahooRunGrade(Data([0x11, 0xff, 0x7f])) == 32767)
        precondition(wahooRunGrade(Data([0x11, 0x00, 0x80])) == -32768)
        precondition(wahooRunGrade(Data()) == nil)
        precondition(wahooRunGrade(Data([0x11, 0])) == nil)
        precondition(wahooRunGrade(Data([0x02, 0, 0])) == nil)
        precondition(wahooRunSimulationCommand(-100) == Data([0x11, 0, 0, 0x9c, 0xff, 0, 0]))
        let queue = TreadmillControlPointWriteQueue()
        let start = Data([0x07])
        let speed = Data([0x02, 0x78, 0x00])
        let incline = Data([0x03, 0x0a, 0x00])
        let stop = Data([0x08, 0x01])

        // Multiple writes in the same second retain their order without timestamps.
        for data in [start, speed, incline, speed] {
            precondition(queue.enqueue(data) == .success)
        }
        for data in [start, speed, incline, speed] {
            precondition(queue.take() == data)
        }
        precondition(queue.take() == nil)

        // Stop must supersede pending starts/targets, even when the queue is full.
        for _ in 0..<16 { precondition(queue.enqueue(start) == .success) }
        precondition(queue.enqueue(speed) == .insufficientResources)
        precondition(queue.enqueue(stop) == .success)
        precondition(queue.take() == stop)
        precondition(queue.take() == nil)

        // A Wahoo slope remains serialized and is discarded by a subsequent Stop.
        let wahooSlope = wahooRunSimulationCommand(1064)
        precondition(queue.enqueue(wahooSlope) == .success)
        precondition(queue.take() == Data([0x11, 0, 0, 0x28, 0x04, 0, 0]))
        precondition(queue.enqueue(wahooSlope) == .success)
        precondition(queue.enqueue(stop) == .success)
        precondition(queue.take() == stop && queue.take() == nil)

        let zeroSpeed = Data([0x02, 0, 0])
        precondition(queue.enqueue(start) == .success)
        precondition(queue.enqueue(incline) == .success)
        precondition(queue.enqueue(zeroSpeed) == .success)
        precondition(queue.take() == zeroSpeed)
        precondition(queue.take() == nil)

        // A disconnect cannot leave a delayed start behind or lose an accepted stop.
        precondition(queue.enqueue(start) == .success)
        queue.clear(keepingStop: true)
        precondition(queue.take() == nil)
        precondition(queue.enqueue(stop) == .success)
        precondition(queue.enqueue(start) == .success)
        queue.clear(keepingStop: true)
        precondition(queue.take() == stop)
        precondition(queue.take() == nil)
        precondition(queue.enqueue(start) == .success)
        queue.clear()
        precondition(queue.take() == nil)

        // Reject malformed values before the Qt FTMS parser indexes their bytes.
        precondition(queue.enqueue(Data()) == .requestNotSupported)
        precondition(queue.enqueue(Data([0xff])) == .requestNotSupported)
        for data in [Data([0x02]), Data([0x03, 0]), Data([0x08]), Data([0x11, 0, 0])] {
            precondition(queue.enqueue(data) == .invalidAttributeValueLength)
        }
        precondition(queue.take() == nil)
        print("YPOO M5 iOS queue tests passed: ordering, stop priority, bounds, disconnects, malformed writes.")
    }
}

import Foundation
import Network

// Stand-ins for the Qt and WatchKit integration; the actual relay server and
// Network framework are compiled and exercised on a macOS runner.
class swiftDebug { func qtDebug(_ message: String) { print(message) } }
class WatchKitConnection {
    static var currentHeartRate = 0
    static var stepCadence = 0
    static var kcal = 0.0
    static var totalKcal = 0.0
    static var distance = 0.0
    static var cadence = 0.0
    static var speed = 0.0
    static var power = 0.0
}

@main
struct RelayRecoveryTests {
    static func waitUntil(_ predicate: () -> Bool) -> Bool {
        let deadline = Date().addingTimeInterval(5)
        while !predicate() && Date() < deadline {
            RunLoop.main.run(until: Date().addingTimeInterval(0.01))
        }
        return predicate()
    }

    static func main() {
        let server = Server(serviceType: "_qzrelaytest._tcp", retryBase: 0.05)
        server.start()
        guard let first = server.listener else { fatalError("listener not created") }
        server.start()
        precondition(server.listener === first, "duplicate start must not replace listener")
        server.handleListenerState(.failed(.posix(.ECONNABORTED)), listener: first)
        precondition(server.listener == nil, "failed listener must be discarded")
        server.start()
        precondition(server.listener == nil, "start during backoff must not duplicate retry")
        precondition(waitUntil { server.listener != nil }, "listener must recover without app relaunch")
        guard let second = server.listener else { fatalError("listener not recovered") }
        precondition(second !== first, "failed NWListener cannot be reused")
        server.handleListenerState(.failed(.posix(.ECONNABORTED)), listener: first)
        precondition(server.listener === second, "late failure must not invalidate replacement")
        server.handleListenerState(.cancelled, listener: second)
        precondition(waitUntil { server.listener != nil }, "cancelled listener must recover")
        print("Apple Watch relay recovery tests passed")
    }
}

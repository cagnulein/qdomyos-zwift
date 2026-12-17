import XCTest

// No target app, launch(), activate(), taps or dismissal: observe the existing
// QZ process, not a foreground state manufactured by the test.
final class ForegroundProbe: XCTestCase {
    @MainActor
    func testExistingForeground() throws {
        let bundle = try XCTUnwrap(ProcessInfo.processInfo.environment["QZ_BUNDLE_ID"])
        let app = XCUIApplication(bundleIdentifier: bundle)
        let before = app.state
        print("QZ_FOREGROUND_PROBE before=\(before.rawValue) bundle=\(bundle)")
        XCTAssertEqual(before, .runningForeground, "QZ is not in the foreground")
        guard before == .runningForeground else { return }
        var report: [String: Any] = ["bundle": bundle, "before": before.rawValue]
        for label in ["QZ Fitness", "Pause", "Stop"] {
            let query = app.descendants(matching: .any).matching(
                NSPredicate(format: "label == %@", label))
            let elements = query.allElementsBoundByIndex
            let rows = elements.map { element -> [String: Any] in
                let frame = element.frame
                return ["exists": element.exists, "hittable": element.isHittable,
                        "frame": NSStringFromCGRect(frame), "type": element.elementType.rawValue]
            }
            report[label] = rows
            XCTAssertFalse(rows.isEmpty, "Missing live QZ label: \(label)")
            if label != "QZ Fitness" {
                XCTAssertTrue(elements.contains { $0.exists && $0.isHittable },
                              "QZ control is not hittable: \(label)")
            }
        }
        let after = app.state
        report["after"] = after.rawValue
        let data = try JSONSerialization.data(withJSONObject: report, options: [.sortedKeys])
        print("QZ_FOREGROUND_PROBE " + String(decoding: data, as: UTF8.self))
        let attachment = XCTAttachment(data: data, uniformTypeIdentifier: "public.json")
        attachment.name = "qz-foreground-state"
        attachment.lifetime = .keepAlways
        add(attachment)
        XCTAssertEqual(after, .runningForeground)
    }
}

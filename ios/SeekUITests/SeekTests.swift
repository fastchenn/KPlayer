import UIKit
import XCTest

final class SeekTests: XCTestCase {
    func testTapAndDrag() {
        continueAfterFailure = false
        XCUIDevice.shared.orientation = .portrait
        let app = XCUIApplication()
        app.launch()
        let bar = app.descendants(matching: .any)["playbackProgress"]
        let status = app.staticTexts["committed"]
        XCTAssertTrue(bar.waitForExistence(timeout: 12))
        var commits = 0
        func expect(_ time: Double) {
            commits += 1
            let parts = status.label.split(separator: " ")
            XCTAssertEqual(parts.count, 2)
            XCTAssertEqual(Int(parts[0]), commits)
            XCTAssertEqual(Double(parts[1]) ?? -1, time, accuracy: 1.5)
        }
        func point(_ x: CGFloat, _ y: CGFloat = 0.5) -> XCUICoordinate {
            bar.coordinate(withNormalizedOffset: CGVector(dx: x, dy: y))
        }
        for orientation in [UIDeviceOrientation.portrait, .landscapeLeft] {
            XCUIDevice.shared.orientation = orientation
            XCTAssertTrue(bar.isHittable)
            XCTAssertEqual(bar.frame.width > 500, orientation == .landscapeLeft)
            point(0.25).tap()
            expect(30)
            point(0.75, 0.2).tap()
            expect(90)
            point(0.8).press(forDuration: 0.18, thenDragTo: point(0.4))
            expect(48)
            point(0.5).tap()
            expect(60)
        }
        XCUIDevice.shared.orientation = .portrait
    }
}

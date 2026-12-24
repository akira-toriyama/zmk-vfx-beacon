import Foundation
import XCTest
@testable import SpriteSenderCore

final class DiscoveryTests: XCTestCase {
    private let a = UUID(), b = UUID(), c = UUID()

    func testTheOnlyOneInRangeIsConnectedToAfterListening() throws {
        var d = Discovery()
        XCTAssertEqual(d.hear(a), .listen)
        XCTAssertEqual(d.hear(a), .scan, "reported again, it neither counts twice nor starts the listening over")
        XCTAssertEqual(try d.only(), a)
    }

    func testTwoInRangeAndNoneNamedConnectToNone() {
        var d = Discovery()
        XCTAssertEqual(d.hear(a), .listen)
        XCTAssertEqual(d.hear(b), .scan)
        XCTAssertThrowsError(try d.only()) {
            XCTAssertEqual($0 as? Discovery.Several, .init(count: 2))
            XCTAssertEqual("\($0)", "2 Prospector Dongles in range and none named, so none was connected to: "
                           + "`sprite-sender list` prints the identifiers in range, for --device or the config's device")
        }
        XCTAssertEqual(d.hear(c), .scan)
        XCTAssertThrowsError(try d.only()) { XCTAssertEqual($0 as? Discovery.Several, .init(count: 3)) }
        XCTAssertEqual(d.heard, [a, b, c], "what `list` prints")
    }

    func testTheOneNamedIsConnectedToAtOnceAndNoOther() {
        var first = Discovery(wanted: a)
        XCTAssertEqual(first.hear(a), .connect(a))
        var second = Discovery(wanted: a)
        XCTAssertEqual(second.hear(b), .scan)
        XCTAssertEqual(second.hear(c), .scan)
        XCTAssertEqual(second.hear(a), .connect(a))
    }

    func testAScanThatRanOutSaysWhatItHeard() {
        XCTAssertEqual(Discovery().notFound, "no Prospector Dongle found")
        var d = Discovery(wanted: a)
        XCTAssertEqual(d.notFound, "the Prospector Dongle named was not found, nor any other")
        let howToName = "`sprite-sender list` prints the identifiers in range, for --device or the config's device"
        _ = d.hear(b)
        XCTAssertEqual(d.notFound, "the Prospector Dongle named was not found, but 1 other was: \(howToName)")
        _ = d.hear(c)
        XCTAssertEqual(d.notFound, "the Prospector Dongle named was not found, but 2 others were: \(howToName)")
    }
}

import Foundation
import XCTest
@testable import SpriteSenderCore

final class DiscoveryTests: XCTestCase {
    private let a = UUID(), b = UUID(), c = UUID()
    private let howToName = "`sprite-sender list` prints the identifiers in range, for --device or the config's device"

    func testTheOnlyOneInRangeIsConnectedToAfterListening() {
        var d = Discovery()
        XCTAssertEqual(d.hear(a), .listen)
        XCTAssertEqual(d.hear(a), .scan, "reported again, it is no second one and does not start the listening over")
    }

    func testTwoInRangeAndNoneNamedConnectToNone() {
        var d = Discovery()
        XCTAssertEqual(d.hear(a), .listen)
        XCTAssertEqual(d.hear(a), .scan)
        XCTAssertEqual(d.hear(b), .refuse)
        XCTAssertEqual(Discovery.several, "more than one Prospector Dongle in range and none named, so none was connected to: \(howToName)")
    }

    func testTheOneNamedIsConnectedToAtOnceAndNoOther() {
        var first = Discovery(wanted: a)
        XCTAssertEqual(first.hear(a), .connect)
        var last = Discovery(wanted: a)
        XCTAssertEqual(last.hear(b), .scan)
        XCTAssertEqual(last.hear(c), .scan)
        XCTAssertEqual(last.hear(a), .connect)
    }

    func testAScanThatRanOutSaysWhatItHeard() {
        XCTAssertEqual(Discovery().notFound, "no Prospector Dongle found")
        var d = Discovery(wanted: a)
        XCTAssertEqual(d.notFound, "the Prospector Dongle named was not found, nor any other")
        _ = d.hear(b)
        XCTAssertEqual(d.notFound, "the Prospector Dongle named was not found, but 1 other was: \(howToName)")
        _ = d.hear(c)
        XCTAssertEqual(d.notFound, "the Prospector Dongle named was not found, but 2 others were: \(howToName)")
    }
}

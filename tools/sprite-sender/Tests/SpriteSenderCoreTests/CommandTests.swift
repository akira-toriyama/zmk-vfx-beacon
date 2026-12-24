import Foundation
import XCTest
@testable import SpriteSenderCore

final class CommandTests: XCTestCase {
    func testEveryCommandWithItsArguments() throws {
        let text = "00000000-0000-4000-8000-00000000000A"
        let device = try XCTUnwrap(UUID(uuidString: text))
        let other = "00000000-0000-4000-8000-00000000000B"
        let commands: [([String], Command)] = [
            (["daily", "--config", "c"], .daily(config: "c", device: nil, dryRun: false)),
            (["daily", "--config", "c", "--dry-run"], .daily(config: "c", device: nil, dryRun: true)),
            (["daily", "--dry-run", "--config", "c"], .daily(config: "c", device: nil, dryRun: true)),
            (["daily", "--config", "a", "--config", "b"], .daily(config: "b", device: nil, dryRun: false)),
            (["daily", "--config", "--dry-run"], .daily(config: "--dry-run", device: nil, dryRun: false)),
            (["daily", "--config", ""], .daily(config: "", device: nil, dryRun: false)),
            (["daily", "--device", text, "--config", "c"], .daily(config: "c", device: device, dryRun: false)),
            (["daily", "--config", "c", "--device", text.lowercased(), "--dry-run"], .daily(config: "c", device: device, dryRun: true)),
            (["daily", "--config", "c", "--device", other, "--device", text], .daily(config: "c", device: device, dryRun: false)),
            (["send", "p.spk"], .send(pack: "p.spk", device: nil)),
            (["send", "--config"], .send(pack: "--config", device: nil)),
            (["send", "p.spk", "--device", text], .send(pack: "p.spk", device: device)),
            (["send", "--device", text, "p.spk"], .send(pack: "p.spk", device: device)),
            (["report"], .report(device: nil)),
            (["report", "--device", text], .report(device: device)),
            (["list"], .list),
            (["colours", "--config", "c"], .colours(config: "c", count: nil)),
            (["colours", "--count", "5", "--config", "c"], .colours(config: "c", count: 5)),
            (["colours", "--config", "c", "--count", "1", "--count", "2"], .colours(config: "c", count: 2)),
        ]
        for (arguments, command) in commands {
            XCTAssertEqual(try Command(arguments), command, "\(arguments)")
        }
    }

    func testHelpAndVersionWinWhereverTheyStand() {
        for arguments in [["--help"], ["-h"], ["daily", "--config", "--help"], ["send", "a", "b", "-h"], ["--version", "--help"], ["nothing", "-h"]] {
            XCTAssertEqual(try Command(arguments), .help, "\(arguments)")
        }
        for arguments in [["--version"], ["-V"], ["daily", "--config", "c", "--version"], ["nothing", "-V"]] {
            XCTAssertEqual(try Command(arguments), .version, "\(arguments)")
        }
    }

    func testARefusalSaysWhatIsWrong() {
        let identifier = "00000000-0000-4000-8000-00000000000A"
        let badDevice = "--device takes an identifier that `sprite-sender list` prints"
        let refusals: [([String], String)] = [
            ([], Command.usage),
            ([""], "unknown command ''\n\(Command.usage)"),
            (["dayly"], "unknown command 'dayly'\n\(Command.usage)"),
            (["--dry-run"], "unknown command '--dry-run'\n\(Command.usage)"),
            (["daily"], "daily needs --config <sender.json>"),
            (["daily", "--dry-run"], "daily needs --config <sender.json>"),
            (["daily", "--config"], "--config needs a path"),
            (["daily", "--config", "c", "--dryrun"], "unknown argument '--dryrun'\n\(Command.usage)"),
            (["daily", "--config=c"], "unknown argument '--config=c'\n\(Command.usage)"),
            (["daily", "--config", "c", "--count", "5"], "unknown argument '--count'\n\(Command.usage)"),
            (["send"], "send takes one pack\n\(Command.usage)"),
            (["send", "a", "b"], "send takes one pack\n\(Command.usage)"),
            (["send", "--device", identifier], "send takes one pack\n\(Command.usage)"),
            (["report", "x"], "unknown argument 'x'\n\(Command.usage)"),
            (["report", "--config", "c"], "unknown argument '--config'\n\(Command.usage)"),
            (["list", "x"], "list takes no argument\n\(Command.usage)"),
            (["list", "--device", identifier], "list takes no argument\n\(Command.usage)"),
            (["colours", "--config", "c", "--device", identifier], "unknown argument '--device'\n\(Command.usage)"),
            (["report", "--device"], badDevice),
            (["report", "--device", "Prospector Dongle"], badDevice),
            (["daily", "--config", "c", "--device", "--dry-run"], badDevice),
            (["send", "p.spk", "--device", identifier + "0"], badDevice),
            (["colours"], "colours needs --config <sender.json>"),
            (["colours", "--config", "c", "--dry-run"], "unknown argument '--dry-run'\n\(Command.usage)"),
            (["colours", "--count", "x"], "--count takes a whole number from 1"),
            (["colours", "--config", "c", "--count"], "--count takes a whole number from 1"),
            (["colours", "--config", "c", "--count", "0"], "--count takes a whole number from 1"),
        ]
        for (arguments, message) in refusals {
            XCTAssertThrowsError(try Command(arguments), "\(arguments)") {
                XCTAssertEqual("\($0)", message, "\(arguments)")
            }
        }
    }
}

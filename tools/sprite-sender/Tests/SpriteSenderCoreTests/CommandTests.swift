import XCTest
@testable import SpriteSenderCore

final class CommandTests: XCTestCase {
    func testEveryCommandWithItsArguments() throws {
        let commands: [([String], Command)] = [
            (["daily", "--config", "c"], .daily(config: "c", dryRun: false)),
            (["daily", "--config", "c", "--dry-run"], .daily(config: "c", dryRun: true)),
            (["daily", "--dry-run", "--config", "c"], .daily(config: "c", dryRun: true)),
            (["daily", "--config", "a", "--config", "b"], .daily(config: "b", dryRun: false)),
            (["daily", "--config", "--dry-run"], .daily(config: "--dry-run", dryRun: false)),
            (["daily", "--config", ""], .daily(config: "", dryRun: false)),
            (["send", "p.spk"], .send(pack: "p.spk")),
            (["send", "--config"], .send(pack: "--config")),
            (["report"], .report),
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
            (["report", "x"], "report takes no argument\n\(Command.usage)"),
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

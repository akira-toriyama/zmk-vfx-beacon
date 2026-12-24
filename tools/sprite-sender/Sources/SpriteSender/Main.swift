import Foundation
import SpriteSenderCore

/// sprite-sender: the Mac side of the Prospector Dongle's daily sprite swap.
///
///   sprite-sender daily --config <sender.json> [--device <identifier>] [--dry-run]
///       The next GIF of the rotation (SpriteSenderCore.Rotation), packed
///       with its back view when the config has one, named by
///       tools/name_dictionary.py when the config names its CSV, else after its
///       number (SpriteSenderCore.SpriteName), and sent to the device: the one
///       --device names, else the config's, else the only one heard
///       (SpriteSenderCore.Discovery).
///       --dry-run packs and prints the sizes but moves no state and sends
///       nothing.
///   sprite-sender send <pack.spk> [--device <identifier>]
///       One pack as it is: the hardware check.
///   sprite-sender report [--device <identifier>]
///       Connect, print the device's report as one line on stdout, leave.
///   sprite-sender list
///       Listen for a minute and print each Prospector Dongle heard, one line
///       on stdout as soon as it is: the identifier this Mac knows the device
///       by, and the signal's strength. It connects to none.
///   sprite-sender colours --config <sender.json> [--count N]
///       The colours the sprite on the device shows most, from the GIF the
///       state names (the one tried last) and its back view when the
///       collection has one: one line on stdout,
///       RRGGBB each, the one to light the keys with first
///       (tools/sprite_colours.py says how they are picked).
///       zmk-vfx-lantern's tools/lantern_port.py palette takes the line as
///       slots 0.. Nothing is sent.
///
/// Exit codes: Exit.swift. Nothing it prints names a GIF or the sprite, but
/// some of it can point to the GIF: the log's lines and the report (Log.swift),
/// and the colours line, which sprite_colours.py gives anyone who runs it over
/// the same public collection. So none of it goes anywhere public.
@main
enum Main {
    /// The commit package.sh wrote into the bundle's Info.plist. A bare
    /// `swift build` has none, nor has an app packaged from a tree that git
    /// does not track.
    static var version: String {
        Bundle.main.object(forInfoDictionaryKey: "SpriteSenderCommit") as? String ?? "unpackaged"
    }

    static func main() {
        let command: Command
        do {
            command = try Command(Array(CommandLine.arguments.dropFirst()))
        } catch {
            Exit.usage(error.description)
        }
        switch command {
        case .help:
            print(Command.usage)
            Exit.ok()
        case .version:
            print("sprite-sender \(version)")
            Exit.ok()
        case .daily(let config, let device, let dryRun):
            daily(configPath: config, device: device, dryRun: dryRun)
        case .send(let path, let device):
            guard let pack = FileManager.default.contents(atPath: path), !pack.isEmpty else {
                Exit.usage("cannot read the pack")
            }
            Sender(.send(pack: pack), device: device).run()
        case .report(let device):
            Sender(.report, device: device).run()
        case .list:
            Sender(.list).run()
        case .colours(let config, let count):
            colours(configPath: config, count: count)
        }
    }

    static func config(at configPath: String) -> SenderConfig {
        let configURL = URL(fileURLWithPath: configPath).standardizedFileURL
        guard let json = FileManager.default.contents(atPath: configURL.path) else {
            // A volume that is not there is a day skipped, not a config error.
            Exit.failure("cannot read the config file")
        }
        do {
            return try SenderConfig(json: json, base: configURL.deletingLastPathComponent())
        } catch {
            Exit.config("\(error)")
        }
    }

    static func daily(configPath: String, device: UUID?, dryRun: Bool) -> Never {
        let config = config(at: configPath)
        let fm = FileManager.default
        let entries: [String]
        do {
            entries = try fm.contentsOfDirectory(atPath: config.frontDirectory.path)
        } catch {
            Exit.failure("cannot list the front directory")
        }
        let candidates = Rotation.candidates(entries, range: config.range)
        let last = fm.contents(atPath: config.stateFile.path).flatMap(Rotation.number(inState:))
        guard let chosen = Rotation.next(after: last, in: candidates) else {
            Exit.failure("the front directory has no <number>.gif\(config.range == nil ? "" : " in the range") (ASCII digits from 1, no leading zero)")
        }
        // Neither the chosen GIF's number, which names the subject
        // (Log.swift), nor what gives it: the range's bounds or a missing
        // state (without a state the pick is the range's first GIF, and a
        // range of one number is the number), nor the count, which for an open
        // range over a public collection gives the range's first number.
        Log.line(config.range == nil ? "rotation: every GIF" : "rotation: a range")

        let choice = spriteName(config, of: chosen)
        Log.line("name: \(choice.source)")
        let front = config.frontDirectory.appendingPathComponent(Rotation.fileName(of: chosen))
        let back = backView(config, of: chosen)

        if !dryRun {
            Sender.checkAuthorization()
            moveState(config, to: chosen)
        }
        guard isRegularFile(front) else {
            Exit.failure("the chosen entry is not a readable file")
        }
        let pack: Data
        do {
            pack = try Packer.pack(front: front, back: back, name: choice.name)
        } catch {
            Exit.failure("no pack: \(error)")
        }
        guard !pack.isEmpty else { Exit.failure("the converter wrote an empty pack") }
        Log.line("pack: \(pack.count) bytes, \(back == nil ? "1 animation" : "2 animations")")
        if dryRun {
            Exit.ok()
        }
        Sender(.send(pack: pack), device: device ?? config.device).run()
    }

    /// The GIF the state names is the sprite on the device only after a daily
    /// that succeeded (the state moves before the transfer, Rotation), so that
    /// is when the caller runs this.
    static func colours(configPath: String, count: Int?) -> Never {
        let config = config(at: configPath)
        guard let last = FileManager.default.contents(atPath: config.stateFile.path).flatMap(Rotation.number(inState:)) else {
            Exit.failure("no state: nothing has been sent yet")
        }
        let front = config.frontDirectory.appendingPathComponent(Rotation.fileName(of: last))
        guard isRegularFile(front) else {
            Exit.failure("the GIF the state names is not a readable file")
        }
        do {
            print(try Colours.line(front: front, back: backView(config, of: last), count: count))
        } catch {
            Exit.failure("no colours: \(error)")
        }
        Exit.ok()
    }

    /// The GIF's sprite name, before the state moves, so that no failure here
    /// costs a GIF of the rotation: a CSV that cannot be read is a day skipped,
    /// like the config file, and one the tool refuses is a config error.
    static func spriteName(_ config: SenderConfig, of number: Int) -> SpriteName.Choice {
        guard let csv = config.namesFile else { return SpriteName.choose(number: number, toolOutput: nil) }
        guard isRegularFile(csv.resolvingSymlinksInPath()) else {
            Exit.failure("the names CSV is not a readable file")
        }
        do {
            let output = try Tools.run("name_dictionary.py", [csv.path, "--number", String(number)])
            return SpriteName.choose(number: number, toolOutput: output)
        } catch Tools.Error.exited(_, 2, let message?) {
            Exit.config(message)
        } catch {
            Exit.failure("no sprite name: \(error)")
        }
    }

    /// The GIF's back view: the file of the same name in the config's back
    /// directory, when the collection has one. The one rule for the pack
    /// (daily) and the colours.
    static func backView(_ config: SenderConfig, of number: Int) -> URL? {
        guard let back = config.backDirectory?.appendingPathComponent(Rotation.fileName(of: number)) else { return nil }
        guard isRegularFile(back) else {
            Log.line("no back view for this GIF: front only")
            return nil
        }
        return back
    }

    /// The rotation moves before the transfer (Rotation). The error is not
    /// printed: Foundation's names the path.
    static func moveState(_ config: SenderConfig, to chosen: Int) {
        do {
            try FileManager.default.createDirectory(
                at: config.stateFile.deletingLastPathComponent(), withIntermediateDirectories: true)
            try Rotation.state(for: chosen).write(to: config.stateFile, options: .atomic)
        } catch {
            Exit.failure("cannot write the state file")
        }
    }

    static func isRegularFile(_ url: URL) -> Bool {
        (try? url.resourceValues(forKeys: [.isRegularFileKey]).isRegularFile) == true
            && FileManager.default.isReadableFile(atPath: url.path)
    }
}

import Foundation

/// The arguments, read: what the executable is asked to do, or the UsageError
/// that refuses them. Reading them touches no file and no device.
public enum Command: Equatable, Sendable {
    case help
    case version
    /// `device` nil, here and below: the config's, where there is one, else
    /// the only Prospector Dongle in range (Discovery).
    case daily(config: String, device: UUID?, dryRun: Bool)
    case send(pack: String, device: UUID?)
    case report(device: UUID?)
    case list
    /// `count` nil: the colour tool's default.
    case colours(config: String, count: Int?)

    public static let usage = """
        usage: sprite-sender daily --config <sender.json> [--device <identifier>] [--dry-run]
               sprite-sender send <pack.spk> [--device <identifier>]
               sprite-sender report [--device <identifier>]
               sprite-sender list
               sprite-sender colours --config <sender.json> [--count N]
               sprite-sender --help | --version
        """

    public struct UsageError: Error, Equatable, CustomStringConvertible {
        public let description: String

        init(_ description: String) {
            self.description = description
        }
    }

    /// `arguments` without the executable's name. --help and --version win
    /// wherever they stand.
    public init(_ arguments: [String]) throws(UsageError) {
        if arguments.contains("--help") || arguments.contains("-h") {
            self = .help
            return
        }
        if arguments.contains("--version") || arguments.contains("-V") {
            self = .version
            return
        }
        guard let verb = arguments.first else { throw UsageError(Self.usage) }
        let rest = arguments.dropFirst()
        switch verb {
        case "daily":
            let options = try Options(rest, of: [.config, .device, .dryRun])
            self = .daily(config: try options.config(for: verb), device: options.device, dryRun: options.dryRun)
        case "send":
            let options = try Options(rest, of: [.device], operands: true)
            guard options.operands.count == 1 else {
                throw UsageError("send takes one pack\n\(Self.usage)")
            }
            self = .send(pack: options.operands[0], device: options.device)
        case "report":
            self = .report(device: try Options(rest, of: [.device]).device)
        case "list":
            guard rest.isEmpty else { throw UsageError("list takes no argument\n\(Self.usage)") }
            self = .list
        case "colours":
            let options = try Options(rest, of: [.config, .count])
            self = .colours(config: try options.config(for: verb), count: options.count)
        default:
            throw UsageError("unknown command '\(verb)'\n\(Self.usage)")
        }
    }

    /// The options after a verb. An argument that is none the verb takes is
    /// unknown to it, or an operand where it takes those; an option given twice
    /// counts as given last.
    private struct Options {
        enum Name: String {
            case config = "--config"
            case device = "--device"
            case dryRun = "--dry-run"
            case count = "--count"
        }

        private var config: String?
        private(set) var device: UUID?
        private(set) var dryRun = false
        private(set) var count: Int?
        private(set) var operands: [String] = []

        init(_ arguments: ArraySlice<String>, of taken: Set<Name>, operands takesOperands: Bool = false) throws(UsageError) {
            var rest = arguments
            while let argument = rest.popFirst() {
                guard let name = Name(rawValue: argument), taken.contains(name) else {
                    guard takesOperands else {
                        throw UsageError("unknown argument '\(argument)'\n\(Command.usage)")
                    }
                    operands.append(argument)
                    continue
                }
                switch name {
                case .config:
                    guard let path = rest.popFirst() else { throw UsageError("--config needs a path") }
                    config = path
                case .device:
                    guard let text = rest.popFirst(), let identifier = UUID(uuidString: text) else {
                        throw UsageError("--device takes an identifier that `sprite-sender list` prints")
                    }
                    device = identifier
                case .dryRun:
                    dryRun = true
                case .count:
                    guard let text = rest.popFirst(), let number = Int(text), number >= 1 else {
                        throw UsageError("--count takes a whole number from 1")
                    }
                    count = number
                }
            }
        }

        func config(for verb: String) throws(UsageError) -> String {
            guard let config else { throw UsageError("\(verb) needs --config <sender.json>") }
            return config
        }
    }
}

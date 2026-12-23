/// The arguments, read: what the executable is asked to do, or the UsageError
/// that refuses them. Reading them touches no file and no device.
public enum Command: Equatable, Sendable {
    case help
    case version
    case daily(config: String, dryRun: Bool)
    case send(pack: String)
    case report
    /// `count` nil: the colour tool's default.
    case colours(config: String, count: Int?)

    public static let usage = """
        usage: sprite-sender daily --config <sender.json> [--dry-run]
               sprite-sender send <pack.spk>
               sprite-sender report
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
            let options = try Options(rest, of: [.config, .dryRun])
            self = .daily(config: try options.config(for: verb), dryRun: options.dryRun)
        case "send":
            guard rest.count == 1, let pack = rest.first else {
                throw UsageError("send takes one pack\n\(Self.usage)")
            }
            self = .send(pack: pack)
        case "report":
            guard rest.isEmpty else { throw UsageError("report takes no argument\n\(Self.usage)") }
            self = .report
        case "colours":
            let options = try Options(rest, of: [.config, .count])
            self = .colours(config: try options.config(for: verb), count: options.count)
        default:
            throw UsageError("unknown command '\(verb)'\n\(Self.usage)")
        }
    }

    /// The options after a verb. An option the verb does not take is unknown
    /// to it; one given twice counts as given last.
    private struct Options {
        enum Name: String {
            case config = "--config"
            case dryRun = "--dry-run"
            case count = "--count"
        }

        private var config: String?
        private(set) var dryRun = false
        private(set) var count: Int?

        init(_ arguments: ArraySlice<String>, of taken: Set<Name>) throws(UsageError) {
            var rest = arguments
            while let argument = rest.popFirst() {
                guard let name = Name(rawValue: argument), taken.contains(name) else {
                    throw UsageError("unknown argument '\(argument)'\n\(Command.usage)")
                }
                switch name {
                case .config:
                    guard let path = rest.popFirst() else { throw UsageError("--config needs a path") }
                    config = path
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

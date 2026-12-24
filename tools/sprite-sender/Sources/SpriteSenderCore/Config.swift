import Foundation

/// The config file: one JSON object. Absolute paths stay as they are and
/// relative ones resolve against the file's directory, so the file need not
/// sit with the collection.
///
///   { "front": "<dir>", "back": "<dir>", "state": "<file>", "range": "1 ~ 649",
///     "names": "<pokemon_species_names.csv>", "device": "<identifier>" }
///
/// `back` is optional: without it every pack holds the front animation only.
/// `state` is the file the rotation keeps its position in (Rotation); its
/// number names the GIF, so it stays out of anything public, and its directory
/// is made when missing.
/// `range` is optional: the numbers the rotation keeps (Rotation.NumberRange).
/// Without it, every `<number>.gif` of the front directory.
/// `names` is optional: the CSV tools/name_dictionary.py takes a GIF's sprite
/// name from. Without it the name is the number (SpriteName.choose).
/// `device` is optional: the Prospector Dongle to send to, by the identifier
/// `sprite-sender list` prints. Without it, the only one in range (Discovery).
/// Any other key is a config error: ignored, a misspelled optional key would
/// change the run without a word.
public struct SenderConfig: Equatable, Sendable {
    public var frontDirectory: URL
    public var backDirectory: URL?
    public var stateFile: URL
    public var range: Rotation.NumberRange?
    public var namesFile: URL?
    public var device: UUID?

    public init(
        frontDirectory: URL, backDirectory: URL?, stateFile: URL,
        range: Rotation.NumberRange? = nil, namesFile: URL? = nil, device: UUID? = nil
    ) {
        self.frontDirectory = frontDirectory
        self.backDirectory = backDirectory
        self.stateFile = stateFile
        self.range = range
        self.namesFile = namesFile
        self.device = device
    }

    private enum Key: String, CaseIterable {
        case front, back, state, range, names, device
    }

    /// The descriptions name keys and never a value: they reach the log.
    public enum Error: Swift.Error, Equatable, CustomStringConvertible {
        case notJSON
        case notAnObject
        case unknownKey(String)
        case missingKey(String)
        case notAString(String)
        case emptyPath(String)
        case badRange
        case badDevice

        public var description: String {
            switch self {
            case .notJSON: return "the file is not JSON"
            case .notAnObject: return "the file is not a JSON object"
            case .unknownKey(let key):
                return "\(key.debugDescription) is not a key (\(Key.allCases.map(\.rawValue).joined(separator: ", ")))"
            case .missingKey(let key): return "\(key) is missing"
            case .notAString(let key): return "\(key) is not a string"
            case .emptyPath(let key): return "\(key) is empty"
            case .badRange:
                return "range is not \"<first> ~ <last>\" or \"<first> ~\" (ASCII digits from 1, the ASCII tilde)"
            case .badDevice: return "device is not an identifier that `sprite-sender list` prints"
            }
        }
    }

    /// Parses the file's bytes; `base` is the directory the relative paths
    /// resolve against (the config file's). An optional key set to null counts
    /// as left out.
    public init(json: Data, base: URL) throws(Error) {
        guard let value = try? JSONSerialization.jsonObject(with: json, options: .fragmentsAllowed) else {
            throw .notJSON
        }
        guard let object = value as? [String: Any] else { throw .notAnObject }
        // The unknown keys first, so that a misspelled `front` is named and not
        // only missed; the least of them, as a dictionary has no order.
        if let key = object.keys.filter({ Key(rawValue: $0) == nil }).min() { throw .unknownKey(key) }

        func text(_ key: Key) throws(Error) -> String {
            guard let value = object[key.rawValue] else { throw .missingKey(key.rawValue) }
            guard let text = value as? String else { throw .notAString(key.rawValue) }
            return text
        }
        func path(_ key: Key) throws(Error) -> URL {
            let path = try text(key)
            guard !path.isEmpty else { throw .emptyPath(key.rawValue) }
            return URL(fileURLWithPath: path, relativeTo: base).standardizedFileURL
        }
        func has(_ key: Key) -> Bool {
            object[key.rawValue].map { !($0 is NSNull) } ?? false
        }
        frontDirectory = try path(.front)
        backDirectory = has(.back) ? try path(.back) : nil
        stateFile = try path(.state)
        if has(.range) {
            guard let numbers = Rotation.NumberRange(try text(.range)) else { throw .badRange }
            range = numbers
        }
        namesFile = has(.names) ? try path(.names) : nil
        if has(.device) {
            guard let identifier = UUID(uuidString: try text(.device)) else { throw .badDevice }
            device = identifier
        }
    }
}

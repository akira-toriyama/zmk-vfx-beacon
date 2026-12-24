import Foundation

/// Which of the Prospector Dongles a scan hears the run connects to. The one
/// that `--device` or sender.json's `device` names, at once; with none named,
/// the first one heard, unless a second is heard in the listenSeconds after it.
/// BEGIN erases a sprite room that keeps no copy, so a wrong guess cannot be
/// undone. The listening can miss a second one, so only naming the device is
/// sure.
public struct Discovery: Equatable, Sendable {
    /// How long the scan listens on for a second Prospector Dongle. Each
    /// advertises about once a second (ADV_INTERVAL in src/ble_receiver.c), but
    /// a Mac hears few of those. In 82 scans with one in range (measured) it was
    /// heard within 3 s in 26, within 15 s in 77 and within 30 s in all, the
    /// slowest after 29.8 s. One farther away can take longer.
    public static let listenSeconds = 30.0

    /// What one more advertisement asks of the scan.
    public enum Next: Equatable, Sendable {
        /// Go on as before.
        case scan
        /// Listen on for listenSeconds, then connect to the one just heard.
        case listen
        /// Connect to the one just heard.
        case connect
        /// Stop: `several` says why.
        case refuse
    }

    /// The identifier is CoreBluetooth's, the one this Mac gave the device, not
    /// the device's own: another Mac knows it by another.
    public let wanted: UUID?
    private var heard: Set<UUID> = []

    public init(wanted: UUID? = nil) {
        self.wanted = wanted
    }

    /// CoreBluetooth can report a device more than once.
    public mutating func hear(_ identifier: UUID) -> Next {
        guard heard.insert(identifier).inserted else { return .scan }
        if let wanted {
            return identifier == wanted ? .connect : .scan
        }
        return heard.count == 1 ? .listen : .refuse
    }

    public static let several =
        "more than one Prospector Dongle in range and none named, so none was connected to: \(howToName)"

    /// Why a scan that ran out of time has nothing to connect to.
    public var notFound: String {
        guard wanted != nil else { return "no Prospector Dongle found" }
        guard !heard.isEmpty else { return "the Prospector Dongle named was not found, nor any other" }
        return "the Prospector Dongle named was not found, but \(heard.count) other\(heard.count == 1 ? " was" : "s were"): \(Self.howToName)"
    }

    private static let howToName =
        "`sprite-sender list` prints the identifiers in range, for --device or the config's device"
}

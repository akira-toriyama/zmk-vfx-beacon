import Foundation

/// Which of the Prospector Dongles a scan hears the run connects to. The one
/// that `--device` or sender.json's `device` names, at once; with none named,
/// the only one heard, after listening on for a second. Two and none named end
/// the run before it connects: BEGIN erases a sprite room that keeps no copy,
/// so a wrong guess cannot be undone.
public struct Discovery: Equatable, Sendable {
    /// How long the scan listens on after the first Prospector Dongle it hears.
    /// Each advertises about once a second (ADV_INTERVAL in src/ble_receiver.c),
    /// so a second one in range is missed only when three in a row are lost.
    public static let listenSeconds = 3.0

    /// What one more advertisement asks of the scan.
    public enum Next: Equatable, Sendable {
        /// Go on as before.
        case scan
        /// Listen for listenSeconds more, then ask `only()`.
        case listen
        case connect(UUID)
    }

    /// The identifier is CoreBluetooth's, the one this Mac gave the device, not
    /// the device's own: another Mac knows it by another.
    public let wanted: UUID?
    /// In the order they were first heard.
    public private(set) var heard: [UUID] = []

    public init(wanted: UUID? = nil) {
        self.wanted = wanted
    }

    /// CoreBluetooth can report a device more than once.
    public mutating func hear(_ identifier: UUID) -> Next {
        guard !heard.contains(identifier) else { return .scan }
        heard.append(identifier)
        if let wanted {
            return identifier == wanted ? .connect(identifier) : .scan
        }
        return heard.count == 1 ? .listen : .scan
    }

    /// The one Prospector Dongle heard when the listening is over.
    public func only() throws(Several) -> UUID {
        guard heard.count == 1 else { throw Several(count: heard.count) }
        return heard[0]
    }

    public struct Several: Error, Equatable, CustomStringConvertible {
        public let count: Int

        public var description: String {
            "\(count) Prospector Dongles in range and none named, so none was connected to: \(Discovery.howToName)"
        }
    }

    /// Why a scan that ran out of time has nothing to connect to.
    public var notFound: String {
        guard wanted != nil else { return "no Prospector Dongle found" }
        guard !heard.isEmpty else { return "the Prospector Dongle named was not found, nor any other" }
        return "the Prospector Dongle named was not found, but \(heard.count) other\(heard.count == 1 ? " was" : "s were"): \(Discovery.howToName)"
    }

    private static let howToName =
        "`sprite-sender list` prints the identifiers in range, for --device or the config's device"
}

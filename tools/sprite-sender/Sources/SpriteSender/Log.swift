import Foundation

/// stderr, one stamped line each; a LaunchAgent's StandardErrorPath keeps them
/// in a file. No line names a GIF, a path into the collection, the sprite name,
/// its length, the GIF's number or how many GIFs the rotation holds: the log
/// lives outside every repository, but a line is what gets pasted. The number
/// names the subject, as a rare length does matched against the public list of
/// names, and the count of an open range over a public collection gives the
/// range's first number, the GIF of a run without a state.
///
/// Lines still tell something of the GIF:
/// - the name's alphabet (the `name:` line, the report's `name=`) says whether
///   the name dictionary's katakana name fit the HP bar, which holds five
///   katakana, so with a complete dictionary `ASCII` is a name of six or more,
///   a length, and a run of such days can place the GIF;
/// - with a back directory, whether the GIF has a back view (the `no back view
///   for this GIF` line of daily and colours, the `pack:` line's animations)
///   puts it among the collection's numbers that have one or among the rest;
/// - the pack's size (the `pack:`, `start` and `end answered:` lines, the erase
///   time of `begin answered`, the report's expected, received, erase_ms and
///   store_ms) can name the GIF to someone who makes packs from the same
///   collection.
/// So no line goes anywhere public.
enum Log {
    private static let stamp: ISO8601DateFormatter = {
        let f = ISO8601DateFormatter()
        f.timeZone = .current
        f.formatOptions = [.withInternetDateTime, .withFractionalSeconds]
        return f
    }()

    static func line(_ message: String) {
        FileHandle.standardError.write(Data("\(stamp.string(from: Date())) \(message)\n".utf8))
    }
}

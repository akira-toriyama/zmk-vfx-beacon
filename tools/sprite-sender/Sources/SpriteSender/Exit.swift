import Foundation

/// 0 the pack plays on the device (or the dry run, the report, the list or the
/// colours succeeded),
/// 1 it does not (no device, two and none named, a refused pack, a config, its
/// names CSV or a collection that cannot be read: launchd tries again tomorrow),
/// 2 bad usage or config. A config error is one of Log's stamped lines, since
/// the morning run can meet it; a usage error goes to the terminal that typed
/// it, unstamped.
enum Exit {
    static func ok() -> Never { exit(0) }
    static func failure(_ message: String) -> Never {
        Log.line("failed: \(message)")
        exit(1)
    }
    static func config(_ message: String) -> Never {
        Log.line("bad config: \(message)")
        exit(2)
    }
    static func usage(_ message: String) -> Never {
        FileHandle.standardError.write(Data("sprite-sender: \(message)\n".utf8))
        exit(2)
    }
}

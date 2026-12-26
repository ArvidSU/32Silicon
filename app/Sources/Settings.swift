import Foundation

enum Settings {
    static let popSiliconDomain = "local.peggle.compat"

    static var store: URL {
        let home = ProcessInfo.processInfo.environment["HOME"] ?? NSHomeDirectory()
        return URL(fileURLWithPath: home).appendingPathComponent("Library/Application Support/32Silicon/Preferences")
    }

    @discardableResult
    static func carryOverFromPopSilicon(to identifier: String) throws -> Int {
        let domain = popSiliconDomain as CFString
        guard let keys = CFPreferencesCopyKeyList(domain, kCFPreferencesCurrentUser, kCFPreferencesAnyHost) as? [String],
              !keys.isEmpty,
              let values = CFPreferencesCopyMultiple(keys as CFArray, domain, kCFPreferencesCurrentUser,
                                                     kCFPreferencesAnyHost) as? [String: Any]
        else { return 0 }
        let file = store.appendingPathComponent("\(identifier).plist")
        var current: [String: Any] = [:]
        if let data = try? Data(contentsOf: file),
           let existing = try? PropertyListSerialization.propertyList(from: data, options: [], format: nil) as? [String: Any] {
            current = existing
        }
        var added = 0
        for (key, value) in values where current[key] == nil {
            current[key] = value
            added += 1
        }
        guard added > 0 else { return 0 }
        try FileManager.default.createDirectory(at: store, withIntermediateDirectories: true)
        let data = try PropertyListSerialization.data(fromPropertyList: current, format: .xml, options: 0)
        try data.write(to: file, options: .atomic)
        return added
    }
}

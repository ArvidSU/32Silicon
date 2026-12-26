import AppKit
import Foundation

enum Treatment: Equatable {
    case plain
    case steamStub
    case valveDRM
    case macProtect(payload: URL, inner: URL?)
    case script

    var summary: String {
        switch self {
        case .plain: return "32-bit Intel app"
        case .script: return "32-bit Intel app started by a script"
        case .steamStub: return "32-bit Intel app with Steam's ownership check"
        case .valveDRM: return "Uses Steam's DRM; Steam must be running and signed in"
        case .macProtect: return "MacProtect-wrapped; its game code is recovered"
        }
    }

    var key: String {
        switch self {
        case .plain: return "plain"
        case .steamStub: return "steam-stub"
        case .valveDRM: return "valve-drm"
        case .macProtect: return "macprotect"
        case .script: return "script"
        }
    }
}

enum Verdict: Equatable {
    case ready(Treatment)
    case native
    case powerPC
    case unreadable(String)
}

enum Guest {
    static func verdict(for bundle: URL) -> Verdict {
        guard let info = BundleInfo(bundle) else { return .unreadable("This isn't an app bundle.") }
        if let payload = macProtectPayload(in: bundle) {
            let inner = bundle.appendingPathComponent("Contents/Resources")
                .appendingPathComponent(payload.deletingPathExtension().lastPathComponent + ".app")
            return .ready(.macProtect(payload: payload, inner: FileManager.default.fileExists(atPath: inner.path) ? inner : nil))
        }
        if let executable = info.executableURL, isScript(executable) {
            let images = programs(in: bundle, besides: executable)
            if images.contains(where: { $0.info.isLegacyIntel && !$0.info.runsNatively }) { return .ready(.script) }
            if images.contains(where: { $0.info.runsNatively }) { return .native }
            return .unreadable("It's started by a script, and has no 32-bit Intel program for it to start.")
        }
        guard let executable = info.executableURL, let machO = MachOFile.inspect(executable) else {
            return .unreadable("Its program file is missing or isn't a Mac program.")
        }
        if machO.isPowerPCOnly { return .powerPC }
        if machO.runsNatively { return .native }
        guard machO.isLegacyIntel else { return .unreadable("It has no 32-bit Intel code.") }
        if machO.hasValveDRM { return .ready(.valveDRM) }
        if machO.hasSteamStub { return .ready(.steamStub) }
        return .ready(.plain)
    }

    static func macProtectPayload(in bundle: URL) -> URL? {
        let resources = bundle.appendingPathComponent("Contents/Resources")
        guard let names = try? FileManager.default.contentsOfDirectory(atPath: resources.path) else { return nil }
        for name in names where name.hasSuffix(".payload") {
            let url = resources.appendingPathComponent(name)
            guard let handle = try? FileHandle(forReadingFrom: url) else { continue }
            let head = handle.readData(ofLength: 4096)
            handle.closeFile()
            if let info = MachOFile.inspect(MachOFile.unswizzleMacProtect(head)), info.isLegacyIntel {
                return url
            }
        }
        return nil
    }

    static func writeImage(from source: URL, treatment: Treatment, to destination: URL, progress: (String) -> Void) throws {
        let fileManager = FileManager.default
        if fileManager.fileExists(atPath: destination.path) { try fileManager.removeItem(at: destination) }
        try fileManager.createDirectory(at: destination.deletingLastPathComponent(), withIntermediateDirectories: true)
        switch treatment {
        case .plain, .steamStub, .valveDRM:
            guard let executable = BundleInfo(source)?.executableURL else { throw ToolError("The app's program is missing.") }
            try Shell.thinI386(try Data(contentsOf: executable), to: destination)
        case .macProtect(let payload, _):
            progress("Recovering the protected game code…")
            try Shell.thinI386(MachOFile.unswizzleMacProtect(try Data(contentsOf: payload)), to: destination)
        case .script:
            throw ToolError("A script-started app has no single program image.")
        }
    }

    static func isScript(_ url: URL) -> Bool {
        guard let handle = try? FileHandle(forReadingFrom: url) else { return false }
        defer { handle.closeFile() }
        return handle.readData(ofLength: 2) == Data("#!".utf8)
    }

    static func programs(in bundle: URL, besides executable: URL) -> [(name: String, info: MachOInfo)] {
        let macOS = bundle.appendingPathComponent("Contents/MacOS")
        let names = ((try? FileManager.default.contentsOfDirectory(atPath: macOS.path)) ?? []).sorted()
        return names.compactMap { name in
            guard name != executable.lastPathComponent, let info = MachOFile.inspect(macOS.appendingPathComponent(name)),
                  info.isProgram else { return nil }
            return (name, info)
        }
    }

    static func wrapScriptPrograms(in bundle: URL, progress: (String) -> Void) throws {
        let fileManager = FileManager.default
        guard let info = BundleInfo(bundle), let executable = info.executableURL else {
            throw ToolError("\(bundle.lastPathComponent) can't be read.")
        }
        let contents = bundle.appendingPathComponent("Contents")
        let support = contents.appendingPathComponent("SharedSupport/32Silicon")
        let images = support.appendingPathComponent("Images")
        try fileManager.createDirectory(at: images, withIntermediateDirectories: true)
        var wrapped: [String: String] = [:]
        for program in programs(in: bundle, besides: executable) where program.info.isLegacyIntel && !program.info.runsNatively {
            progress("Preparing \(program.name)…")
            let original = contents.appendingPathComponent("MacOS/\(program.name)")
            try Shell.thinI386(try Data(contentsOf: original), to: images.appendingPathComponent(program.name))
            try fileManager.removeItem(at: original)
            try fileManager.copyItem(at: Runtime.executable, to: original)
            wrapped[program.name] = "SharedSupport/32Silicon/Images/\(program.name)"
        }
        let libraries = support.appendingPathComponent("Runtime")
        if fileManager.fileExists(atPath: libraries.path) { try fileManager.removeItem(at: libraries) }
        try Shell.copy(Runtime.guestLibraries, to: libraries)
        var plist = info.plist
        plist["S32GuestImages"] = wrapped
        plist["S32Treatment"] = Treatment.script.key
        try BundleInfo.write(plist, to: bundle)
    }

    static func scriptReferences(of bundle: URL) -> [String] {
        guard let executable = BundleInfo(bundle)?.executableURL,
              let text = try? String(contentsOf: executable, encoding: .utf8) else { return [] }
        let parent = bundle.deletingLastPathComponent().standardized.path
        let inside = bundle.standardized.path
        let separators = CharacterSet.whitespacesAndNewlines.union(CharacterSet(charactersIn: "\"'=:;()`&|<>"))
        var found: [String] = []
        for token in text.components(separatedBy: separators) where token.hasPrefix("../") {
            let path = executable.deletingLastPathComponent().appendingPathComponent(token).standardized.path
            guard path.hasPrefix(parent + "/"), path != inside, !path.hasPrefix(inside + "/"),
                  FileManager.default.fileExists(atPath: path) else { continue }
            let relative = String(path.dropFirst(parent.count + 1))
            if !relative.isEmpty && !found.contains(relative) { found.append(relative) }
        }
        return found
    }

    private static let sharedFolders: Set<String> = ["Applications", "Desktop", "Documents", "Downloads", "Utilities"]

    /// Files kept beside an app that its program names, such as a game's data folder.
    static func neighbors(of bundle: URL, image: Data) -> [String] {
        let parent = bundle.deletingLastPathComponent().standardized
        let home = FileManager.default.homeDirectoryForCurrentUser.standardized
        guard !sharedFolders.contains(parent.lastPathComponent), parent.path != home.path, parent.path != "/",
              let names = try? FileManager.default.contentsOfDirectory(atPath: parent.path) else { return [] }
        return names.sorted().filter { name in
            guard !name.hasPrefix("."), !name.hasSuffix(".app"), name.count > 2 else { return false }
            let word = Data(name.utf8)
            var from = image.startIndex
            while let found = image.range(of: word, in: from..<image.endIndex) {
                let before = found.lowerBound > image.startIndex ? image[found.lowerBound - 1] : 0
                let after = found.upperBound < image.endIndex ? image[found.upperBound] : 0
                if before == 0 || before == UInt8(ascii: "/"), after == 0 || after == UInt8(ascii: "/") { return true }
                from = found.upperBound
            }
            return false
        }
    }

    /// Everything beside an app that has to come along when the app is moved.
    static func companions(of bundle: URL) -> [String] {
        let folder = bundle.appendingPathComponent("Contents/MacOS")
        var found = scriptReferences(of: bundle)
        for name in (try? FileManager.default.contentsOfDirectory(atPath: folder.path)) ?? [] {
            guard let data = try? Data(contentsOf: folder.appendingPathComponent(name), options: .alwaysMapped),
                  let image = MachOFile.i386Slice(of: data) else { continue }
            for neighbor in neighbors(of: bundle, image: image)
            where !found.contains(where: { $0 == neighbor || $0.hasPrefix(neighbor + "/") }) {
                found.append(neighbor)
            }
        }
        return found
    }

    static func mergeMacProtectInner(_ inner: URL?, into staged: URL) throws {
        guard let inner = inner else { return }
        let fileManager = FileManager.default
        let innerResources = inner.appendingPathComponent("Contents/Resources")
        if fileManager.fileExists(atPath: innerResources.path) {
            try Shell.copy(innerResources, to: staged.appendingPathComponent("Contents/Resources"))
        }
        let innerMacOS = inner.appendingPathComponent("Contents/MacOS")
        let mainName = BundleInfo(inner)?.executableName
        for name in (try? fileManager.contentsOfDirectory(atPath: innerMacOS.path)) ?? [] where name != mainName {
            let target = staged.appendingPathComponent("Contents/MacOS/\(name)")
            if !fileManager.fileExists(atPath: target.path) {
                try Shell.copy(innerMacOS.appendingPathComponent(name), to: target)
            }
        }
    }
}

enum Steam {
    static func isRunning() -> Bool {
        !NSRunningApplication.runningApplications(withBundleIdentifier: "com.valvesoftware.steam").isEmpty
            || Shell.run("/usr/bin/pgrep", ["-x", "steam_osx"]).succeeded
    }

    static func launch() {
        Shell.run("/usr/bin/open", ["-g", "-a", "Steam"])
    }
}

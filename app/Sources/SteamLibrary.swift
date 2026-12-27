import Foundation

struct SteamGame: Identifiable {
    enum State: Equatable {
        case ready(Treatment)
        case popSilicon(Treatment)
        case patched
        case native
        case powerPC
        case otherVersion(String)
        case unsupported(String)

        var isApp: Bool {
            if case .unsupported = self { return false }
            return true
        }
    }

    let app: URL
    let title: String
    let state: State
    var launch: SteamLaunch?

    var id: String { app.path }
    var isExecutable: Bool { app.pathExtension != "app" }
    var backup: URL {
        if isExecutable { return SteamLibrary.guestImage(for: app) }
        return app.appendingPathExtension("bak")
    }
    var hasBackup: Bool { FileManager.default.fileExists(atPath: backup.path) }
    var popSiliconCopy: URL { app.appendingPathExtension("popsilicon") }
    var hasPopSiliconCopy: Bool { FileManager.default.fileExists(atPath: popSiliconCopy.path) }

    var canPatch: Bool {
        switch state {
        case .ready, .popSilicon: return true
        default: return false
        }
    }

    var status: String {
        switch state {
        case .ready(let treatment): return treatment.summary
        case .popSilicon: return "Installed with PopSilicon; can switch to 32Silicon"
        case .patched:
            if launch != nil { return "Patched with 32Silicon. Steam doesn't start it on a Mac, so play it from here" }
            if hasPopSiliconCopy { return "Patched with 32Silicon; the PopSilicon copy is kept beside it" }
            return hasBackup ? "Patched with 32Silicon" : "Patched with 32Silicon (no original saved)"
        case .native: return "Already runs on this Mac"
        case .powerPC: return "PowerPC only; not supported"
        case .otherVersion(let advice): return advice
        case .unsupported(let reason): return reason
        }
    }
}

/// Valve's games that Steam installs on a Mac but has no Play button for. The current Mac files of all four can't open a
/// window on any Mac; an older build, which Steam offers as a beta, is complete. Nobody knows how Valve's anti-cheat
/// reacts to a translated game, so -insecure keeps them off the servers it protects.
struct SteamLaunch: Equatable {
    private static let mods = ["240": ("cstrike", "previous_build"), "300": ("dod", "previous_build"),
                               "320": ("hl2mp", "steam_legacy"), "360": ("hl1mp", "previous_build")]

    let appID: String
    let script: URL
    let mod: String
    let branch: String

    init?(appID: String, folder: URL) {
        guard let (mod, branch) = SteamLaunch.mods[appID] else { return nil }
        self.appID = appID
        self.mod = mod
        self.branch = branch
        script = folder.appendingPathComponent("hl2.sh")
    }

    func start() throws {
        let process = Process()
        process.executableURL = URL(fileURLWithPath: "/bin/bash")
        process.arguments = [script.path, "-steam", "-game", mod, "-insecure"]
        process.currentDirectoryURL = script.deletingLastPathComponent()
        process.environment = ProcessInfo.processInfo.environment.merging(["SteamAppId": appID, "SteamGameId": appID]) { _, new in new }
        process.standardInput = FileHandle.nullDevice
        process.standardOutput = FileHandle.nullDevice
        process.standardError = FileHandle.nullDevice
        try process.run()
    }
}

enum SteamLibrary {
    static var root: URL {
        if let override = ProcessInfo.processInfo.environment["S32_STEAM_ROOT"] {
            return URL(fileURLWithPath: override)
        }
        return FileManager.default.homeDirectoryForCurrentUser
            .appendingPathComponent("Library/Application Support/Steam")
    }

    static var isInstalled: Bool { FileManager.default.fileExists(atPath: root.appendingPathComponent("steamapps").path) }

    static func libraries() -> [URL] {
        var result = [root]
        let vdf = root.appendingPathComponent("steamapps/libraryfolders.vdf")
        if let text = try? String(contentsOf: vdf, encoding: .utf8) {
            for line in text.split(separator: "\n") {
                let fields = line.split(separator: "\"").map(String.init).filter { !$0.trimmingCharacters(in: .whitespaces).isEmpty }
                guard fields.count == 2, fields[0] == "path" || Int(fields[0]) != nil, fields[1].hasPrefix("/") else { continue }
                let url = URL(fileURLWithPath: fields[1].replacingOccurrences(of: "\\\\", with: "\\"))
                if !result.contains(where: { $0.standardizedFileURL == url.standardizedFileURL }) { result.append(url) }
            }
        }
        return result.filter { FileManager.default.fileExists(atPath: $0.appendingPathComponent("steamapps").path) }
    }

    static func scan() -> [SteamGame] {
        var games: [SteamGame] = []
        for library in libraries() {
            let steamapps = library.appendingPathComponent("steamapps")
            var titles: [String: [String]] = [:]
            var launches: [String: SteamLaunch] = [:]
            let common = steamapps.appendingPathComponent("common")
            for name in (try? FileManager.default.contentsOfDirectory(atPath: steamapps.path)) ?? []
            where name.hasPrefix("appmanifest_") && name.hasSuffix(".acf") {
                guard let text = try? String(contentsOf: steamapps.appendingPathComponent(name), encoding: .utf8) else { continue }
                guard let folder = value("installdir", in: text), let title = value("name", in: text) else { continue }
                titles[folder, default: []].append(title)
                if let id = value("appid", in: text) {
                    launches[folder] = launches[folder] ?? SteamLaunch(appID: id, folder: common.appendingPathComponent(folder))
                }
            }
            for folder in ((try? FileManager.default.contentsOfDirectory(atPath: common.path)) ?? []).sorted() {
                let directory = common.appendingPathComponent(folder)
                var found = apps(in: directory, depth: 0).map { (app: $0, state: classify($0)) }
                if !found.contains(where: { $0.state.isApp && !isHelper($0.app, in: directory) }) {
                    let programs = executables(in: directory).map { (app: $0, state: classify($0)) }
                    if !programs.isEmpty { found = programs }
                }
                if found.isEmpty, let starter = missingStarter(in: directory) { found = [(app: starter, state: classify(starter))] }
                let name = title(of: folder, holding: titles[folder] ?? [])
                if let launch = launches[folder], !FileManager.default.fileExists(atPath: directory.appendingPathComponent("hl2_osx").path) {
                    games.append(SteamGame(app: directory, title: name, state: .otherVersion(
                        "Needs Valve's older Mac build: in Steam, open Properties > Betas, choose \(launch.branch), then rescan")))
                    continue
                }
                for (app, state) in found {
                    let title = found.count > 1 ? "\(name) — \(app.deletingPathExtension().lastPathComponent)" : name
                    games.append(SteamGame(app: app, title: title, state: state, launch: launches[folder]))
                }
            }
        }
        return games
    }

    /// Half-Life, Half-Life 2 and the games made from them share a folder.
    private static func title(of folder: String, holding titles: [String]) -> String {
        guard titles.count > 1 else { return titles.first ?? folder }
        let main = titles.contains(folder) ? folder : titles.sorted()[0]
        return titles.count == 2 ? "\(main) and 1 other game" : "\(main) and \(titles.count - 1) other games"
    }

    static func guestImage(for executable: URL) -> URL {
        executable.deletingLastPathComponent().appendingPathComponent("32Silicon").appendingPathComponent(executable.lastPathComponent)
    }

    static func classify(_ app: URL) -> SteamGame.State {
        var isDirectory: ObjCBool = false
        if FileManager.default.fileExists(atPath: app.path, isDirectory: &isDirectory), !isDirectory.boolValue {
            return classifyExecutable(app)
        }
        if missingStarter(in: app.deletingLastPathComponent()) == app { return .ready(.noStarter) }
        guard let info = BundleInfo(app) else { return .unsupported("Not an app bundle") }
        if info.guestImage != nil || info.plist["S32GuestImages"] != nil { return .patched }
        let backup = app.appendingPathExtension("bak")
        if FileManager.default.fileExists(atPath: backup.path), popSiliconImage(in: app) != nil,
           case .ready(let treatment) = Guest.verdict(for: backup) {
            return .popSilicon(treatment)
        }
        switch Guest.verdict(for: app) {
        case .ready(let treatment): return .ready(treatment)
        case .native: return .native
        case .powerPC: return .powerPC
        case .unreadable(let reason): return .unsupported(reason)
        }
    }

    static func classifyExecutable(_ executable: URL) -> SteamGame.State {
        guard let machO = MachOFile.inspect(executable) else { return .unsupported("Not a Mac program") }
        let saved = FileManager.default.fileExists(atPath: guestImage(for: executable).path)
        if machO.runsNatively { return saved ? .patched : .native }
        if machO.isPowerPCOnly { return .powerPC }
        guard machO.isLegacyIntel else { return .unsupported("It has no 32-bit Intel code.") }
        if machO.hasValveDRM { return .unsupported("Uses Steam's DRM outside an app bundle, which 32Silicon can't patch yet") }
        return .ready(machO.hasSteamStub ? .steamStub : .plain)
    }

    private static func executables(in directory: URL) -> [URL] {
        guard let names = try? FileManager.default.contentsOfDirectory(atPath: directory.path) else { return [] }
        return names.sorted().filter { !$0.hasPrefix(".") }.map { directory.appendingPathComponent($0) }.filter { url in
            var isDirectory: ObjCBool = false
            guard FileManager.default.fileExists(atPath: url.path, isDirectory: &isDirectory), !isDirectory.boolValue,
                  FileManager.default.isExecutableFile(atPath: url.path), let machO = MachOFile.inspect(url) else { return false }
            if machO.isLegacyIntel { return machO.isProgram }
            return machO.runsNatively && MachOFile.inspect(guestImage(for: url))?.isProgram == true
        }
    }

    /// Valve's Mac files of Team Fortress 2 have the game's libraries but not hl2_osx, which Steam's Play button starts.
    private static func missingStarter(in directory: URL) -> URL? {
        let starter = directory.appendingPathComponent("hl2_osx")
        guard !FileManager.default.fileExists(atPath: starter.path),
              MachOFile.inspect(directory.appendingPathComponent("bin/launcher.dylib"))?.isLegacyIntel == true else { return nil }
        return starter
    }

    static func popSiliconImage(in app: URL) -> URL? {
        let shared = app.appendingPathComponent("Contents/SharedSupport")
        let names = (try? FileManager.default.contentsOfDirectory(atPath: shared.path)) ?? []
        guard let name = names.first(where: { $0.hasSuffix(".image") }) else { return nil }
        return shared.appendingPathComponent(name)
    }

    private static func apps(in directory: URL, depth: Int) -> [URL] {
        guard depth < 2, let names = try? FileManager.default.contentsOfDirectory(atPath: directory.path) else { return [] }
        var found: [URL] = []
        for name in names.sorted() where !name.hasPrefix(".") {
            let url = directory.appendingPathComponent(name)
            if name.hasSuffix(".app") {
                found.append(url)
            } else if !name.hasSuffix(".bak") && !name.hasSuffix(".popsilicon") {
                var isDirectory: ObjCBool = false
                if FileManager.default.fileExists(atPath: url.path, isDirectory: &isDirectory), isDirectory.boolValue {
                    found += apps(in: url, depth: depth + 1)
                }
            }
        }
        return found
    }

    /// Left 4 Dead has an app for its add-ons in bin, beside the libraries.
    private static func isHelper(_ app: URL, in directory: URL) -> Bool {
        app.deletingLastPathComponent().standardizedFileURL.path == directory.appendingPathComponent("bin").standardizedFileURL.path
    }

    private static func value(_ key: String, in text: String) -> String? {
        for line in text.split(separator: "\n") {
            let fields = line.split(separator: "\"").map(String.init).filter { !$0.trimmingCharacters(in: .whitespaces).isEmpty }
            if fields.count == 2, fields[0] == key { return fields[1] }
        }
        return nil
    }
}

enum SteamPatcher {
    static func ensureNotRunning(_ game: SteamGame) throws {
        let prefix = game.app.standardizedFileURL.path + (game.isExecutable ? "" : "/Contents/MacOS/")
        let processes = Shell.run("/bin/ps", ["-axo", "command="]).output
        if processes.split(separator: "\n").contains(where: { $0.hasPrefix(prefix) }) {
            throw ToolError("Quit \(game.title) first.")
        }
    }

    static func patch(_ game: SteamGame, progress: (String) -> Void) throws {
        try Runtime.check()
        try ensureNotRunning(game)
        if game.isExecutable {
            guard case .ready = game.state else { throw ToolError("\(game.title) can't be patched: \(game.status).") }
            try patchExecutable(game, progress: progress)
            return
        }
        let fileManager = FileManager.default
        let app = game.app
        let source: URL
        let treatment: Treatment
        switch game.state {
        case .ready(let t):
            guard !game.hasBackup else {
                throw ToolError("\(game.backup.lastPathComponent) already exists. Move it away before patching.")
            }
            source = app
            treatment = t
        case .popSilicon(let t):
            guard !game.hasPopSiliconCopy else {
                throw ToolError("\(game.popSiliconCopy.lastPathComponent) already exists. Move it away before patching.")
            }
            source = game.backup
            treatment = t
        default:
            throw ToolError("\(game.title) can't be patched.")
        }
        guard let info = BundleInfo(source), let executableName = info.executableName else {
            throw ToolError("\(source.lastPathComponent) can't be read.")
        }

        let parent = app.deletingLastPathComponent()
        let base = app.deletingPathExtension().lastPathComponent
        let staging = parent.appendingPathComponent(".\(base).32silicon-staging.app")
        if fileManager.fileExists(atPath: staging.path) { try fileManager.removeItem(at: staging) }
        defer { try? fileManager.removeItem(at: staging) }

        progress("Copying the game…")
        try Shell.copy(source, to: staging)
        let contents = staging.appendingPathComponent("Contents")
        if case .macProtect(_, let inner) = treatment { try Guest.mergeMacProtectInner(inner, into: staging) }
        try Guest.wrapPrograms(in: staging, progress: progress)
        try Guest.wrapHelpers(in: staging, progress: progress)
        var plist = BundleInfo(staging)?.plist ?? info.plist
        if treatment != .script {
            let image = contents.appendingPathComponent("SharedSupport/32Silicon/\(executableName)")
            try Guest.writeImage(from: source, treatment: treatment, to: image, progress: progress)

            progress("Adding the 32Silicon runtime…")
            try Runtime.install(into: contents, executableName: executableName)
            plist["S32GuestImage"] = "SharedSupport/32Silicon/\(executableName)"
        }
        plist["S32Treatment"] = treatment.key
        BundleInfo.allowOnThisMac(&plist)
        try BundleInfo.write(plist, to: staging)
        progress("Signing…")
        try Shell.sign(staging)

        progress("Installing…")
        if case .ready = game.state {
            try fileManager.moveItem(at: app, to: game.backup)
            do {
                try fileManager.moveItem(at: staging, to: app)
            } catch {
                try? fileManager.moveItem(at: game.backup, to: app)
                throw error
            }
        } else {
            try fileManager.moveItem(at: app, to: game.popSiliconCopy)
            do {
                try fileManager.moveItem(at: staging, to: app)
            } catch {
                try? fileManager.moveItem(at: game.popSiliconCopy, to: app)
                throw error
            }
            if let identifier = info.identifier {
                progress("Carrying over settings…")
                do {
                    try Settings.carryOverFromPopSilicon(to: identifier)
                } catch {
                    progress("Settings were not carried over: \(error.localizedDescription)")
                }
            }
        }
    }

    static func patchExecutable(_ game: SteamGame, progress: (String) -> Void) throws {
        let fileManager = FileManager.default
        let executable = game.app
        let addsStarter = game.state == .ready(.noStarter)
        let image = game.backup
        let support = image.deletingLastPathComponent()
        if fileManager.fileExists(atPath: image.path) { try fileManager.removeItem(at: image) }
        try putBackLibraries(from: support)
        progress("Adding the 32Silicon runtime…")
        let libraries = support.appendingPathComponent("Runtime")
        try Runtime.installLibraries(beside: support)
        let staging = executable.deletingLastPathComponent().appendingPathComponent(".\(executable.lastPathComponent).32silicon-staging")
        if fileManager.fileExists(atPath: staging.path) { try fileManager.removeItem(at: staging) }
        defer { try? fileManager.removeItem(at: staging) }
        try fileManager.copyItem(at: Runtime.executable, to: staging)
        progress("Signing…")
        Shell.run("/usr/bin/xattr", ["-c", staging.path])
        Shell.run("/usr/bin/xattr", ["-cr", libraries.path])
        let signed = Shell.run("/usr/bin/codesign", ["--force", "--sign", "-", "--identifier", executable.lastPathComponent,
                                                     staging.path])
        guard signed.succeeded else { throw ToolError("Could not sign the runtime: \(signed.output)") }
        progress("Installing…")
        if addsStarter {
            try fileManager.copyItem(at: Runtime.sourceStarter, to: image)
        } else {
            try fileManager.moveItem(at: executable, to: image)
        }
        do {
            try fileManager.moveItem(at: staging, to: executable)
        } catch {
            if addsStarter { try? fileManager.removeItem(at: image) } else { try? fileManager.moveItem(at: image, to: executable) }
            throw error
        }
    }

    /// Version 0.1.1 and older also offered a game's libraries for patching, which left the game unable to load them.
    static func putBackLibraries(from support: URL) throws {
        let fileManager = FileManager.default
        for name in (try? fileManager.contentsOfDirectory(atPath: support.path)) ?? [] where name != "Runtime" {
            let original = support.appendingPathComponent(name)
            let place = support.deletingLastPathComponent().appendingPathComponent(name)
            guard let library = MachOFile.inspect(original), !library.isProgram else { continue }
            if let now = MachOFile.inspect(place), !now.runsNatively || !now.isProgram {
                try fileManager.removeItem(at: original)
                continue
            }
            if fileManager.fileExists(atPath: place.path) { try fileManager.removeItem(at: place) }
            try fileManager.moveItem(at: original, to: place)
        }
    }

    static func restore(_ game: SteamGame) throws {
        try ensureNotRunning(game)
        if game.isExecutable {
            let fileManager = FileManager.default
            guard fileManager.fileExists(atPath: game.backup.path) else {
                throw ToolError("There's no saved original of \(game.title) to put back.")
            }
            let support = game.backup.deletingLastPathComponent()
            try fileManager.removeItem(at: game.app)
            if fileManager.contentsEqual(atPath: game.backup.path, andPath: support.appendingPathComponent("Runtime/source-start").path) {
                try fileManager.removeItem(at: game.backup)
            } else {
                try fileManager.moveItem(at: game.backup, to: game.app)
            }
            try putBackLibraries(from: support)
            let left = ((try? fileManager.contentsOfDirectory(atPath: support.path)) ?? []).filter { $0 != "Runtime" && $0 != ".DS_Store" }
            if left.isEmpty { try? fileManager.removeItem(at: support) }
            return
        }
        let fileManager = FileManager.default
        let original = game.hasPopSiliconCopy ? game.popSiliconCopy : game.backup
        guard fileManager.fileExists(atPath: original.path) else {
            throw ToolError("There's no saved original of \(game.title) to put back.")
        }
        try fileManager.trashItem(at: game.app, resultingItemURL: nil)
        try fileManager.moveItem(at: original, to: game.app)
    }
}

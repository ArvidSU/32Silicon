import AppKit
import Foundation

struct InstallerComponent {
    let name: String
    let version: String?
    let payload: URL
    let flat: Bool
    let location: String
    let mappings: [String: String]
}

struct InstalledItem: Identifiable {
    let relativePath: String
    let replaces: Bool
    var id: String { relativePath }
    var destination: String { "/" + relativePath }
    var name: String {
        let name = (relativePath as NSString).lastPathComponent
        return name.hasSuffix(".localized") ? String(name.dropLast(10)) : name
    }
}

final class InstallerPackage {
    let source: URL
    let title: String
    let version: String?
    let components: [InstallerComponent]
    private var cleanups: [() -> Void]
    var staging: URL?
    var items: [InstalledItem] = []

    init(source: URL, title: String, version: String?, components: [InstallerComponent], cleanups: [() -> Void]) {
        self.source = source
        self.title = title
        self.version = version
        self.components = components
        self.cleanups = cleanups
    }

    func close() {
        if let staging = staging { try? FileManager.default.removeItem(at: staging.deletingLastPathComponent()) }
        staging = nil
        cleanups.reversed().forEach { $0() }
        cleanups = []
    }

    deinit { close() }
}

enum DiskImage {
    static func scratch(_ name: String) throws -> URL {
        let url = FileManager.default.temporaryDirectory
            .appendingPathComponent("32Silicon-\(name)-\(UUID().uuidString)")
        try FileManager.default.createDirectory(at: url, withIntermediateDirectories: true)
        return url
    }

    static func attach(_ url: URL, item: String) throws -> (mount: URL, detach: () -> Void) {
        let mount = try scratch("disk")
        let attach = Shell.run("/usr/bin/hdiutil", ["attach", "-nobrowse", "-readonly", "-noautoopen", "-noverify",
                                                    "-mountpoint", mount.path, url.path])
        guard attach.succeeded else {
            try? FileManager.default.removeItem(at: mount)
            throw ToolError("\(url.lastPathComponent) couldn't be opened. If it shows a licence, open it in the Finder first and drop the \(item) from it.")
        }
        let detach = {
            Shell.run("/usr/bin/hdiutil", ["detach", "-quiet", "-force", mount.path])
            try? FileManager.default.removeItem(at: mount)
        }
        return (mount, detach)
    }
}

enum InstallerReader {
    static func open(_ url: URL) throws -> InstallerPackage {
        if url.pathExtension.lowercased() == "dmg" { return try openDiskImage(url) }
        return try openPackage(url, cleanups: [])
    }

    private static func scratch(_ name: String) throws -> URL {
        try DiskImage.scratch(name)
    }

    private static func openDiskImage(_ url: URL) throws -> InstallerPackage {
        let (mount, detach) = try DiskImage.attach(url, item: "package")
        let found = packages(in: mount, depth: 2)
        guard let first = found.first else {
            detach()
            throw ToolError("\(url.lastPathComponent) has no installer package in it.")
        }
        do {
            return try openPackage(first, cleanups: [detach])
        } catch {
            detach()
            throw error
        }
    }

    private static func packages(in folder: URL, depth: Int) -> [URL] {
        guard depth > 0, let names = try? FileManager.default.contentsOfDirectory(atPath: folder.path) else { return [] }
        var found: [URL] = []
        for name in names.sorted() where !name.hasPrefix(".") {
            let url = folder.appendingPathComponent(name)
            let ext = url.pathExtension.lowercased()
            if ext == "pkg" || ext == "mpkg" {
                found.append(url)
            } else if isDirectory(url) && ext.isEmpty {
                found += packages(in: url, depth: depth - 1)
            }
        }
        return found
    }

    private static func isDirectory(_ url: URL) -> Bool {
        var directory: ObjCBool = false
        return FileManager.default.fileExists(atPath: url.path, isDirectory: &directory) && directory.boolValue
    }

    private static func openPackage(_ url: URL, cleanups: [() -> Void]) throws -> InstallerPackage {
        var cleanups = cleanups
        var components: [InstallerComponent] = []
        var title = url.deletingPathExtension().lastPathComponent
        var version: String?
        if isDirectory(url) {
            var seen = Set<String>()
            components = bundleComponents(url, seen: &seen)
            if let info = NSDictionary(contentsOf: url.appendingPathComponent("Contents/Info.plist")) {
                version = info["CFBundleShortVersionString"] as? String
            }
        } else {
            let expanded = try scratch("expanded")
            cleanups.append { try? FileManager.default.removeItem(at: expanded) }
            let target = expanded.appendingPathComponent("package")
            let result = Shell.run("/usr/sbin/pkgutil", ["--expand", url.path, target.path])
            guard result.succeeded else {
                cleanups.reversed().forEach { $0() }
                throw ToolError("\(url.lastPathComponent) isn't an installer package this Mac can read.")
            }
            components = flatComponents(target)
            if let first = components.first, components.count == 1 { version = first.version }
        }
        if components.isEmpty {
            cleanups.reversed().forEach { $0() }
            throw ToolError("\(url.lastPathComponent) doesn't install any files.")
        }
        if components.count == 1, title.isEmpty { title = components[0].name }
        return InstallerPackage(source: url, title: title, version: version, components: components, cleanups: cleanups)
    }

    private static func bundleComponents(_ url: URL, seen: inout Set<String>) -> [InstallerComponent] {
        let key = url.standardizedFileURL.path
        guard !seen.contains(key) else { return [] }
        seen.insert(key)
        let contents = url.appendingPathComponent("Contents")
        let info = NSDictionary(contentsOf: contents.appendingPathComponent("Info.plist")) as? [String: Any] ?? [:]
        var components: [InstallerComponent] = []
        for name in ["Archive.pax.gz", "Archive.pax"] {
            let payload = contents.appendingPathComponent(name)
            guard FileManager.default.fileExists(atPath: payload.path) else { continue }
            let mappings = (info["IFPkgPathMappings"] as? [String: String]) ?? [:]
            components.append(InstallerComponent(name: (info["CFBundleName"] as? String) ?? url.deletingPathExtension().lastPathComponent,
                                                 version: info["CFBundleShortVersionString"] as? String,
                                                 payload: payload, flat: false,
                                                 location: (info["IFPkgFlagDefaultLocation"] as? String) ?? "/",
                                                 mappings: mappings))
            break
        }
        var children: [URL] = []
        let componentDirectory = (info["IFPkgFlagComponentDirectory"] as? String).map { contents.appendingPathComponent($0) }
        for entry in (info["IFPkgFlagPackageList"] as? [[String: Any]]) ?? [] {
            guard let location = entry["IFPkgFlagPackageLocation"] as? String else { continue }
            if (entry["IFPkgFlagPackageSelection"] as? String) == "unselected" { continue }
            children.append((componentDirectory ?? contents.appendingPathComponent("Packages")).appendingPathComponent(location))
        }
        children += packages(in: contents.appendingPathComponent("Packages"), depth: 1)
        children += packages(in: contents.appendingPathComponent("Resources"), depth: 1)
        for dist in (try? FileManager.default.contentsOfDirectory(atPath: contents.path)) ?? [] where dist.hasSuffix(".dist") {
            children += distributionReferences(contents.appendingPathComponent(dist), base: url)
        }
        for child in children where isDirectory(child) {
            components += bundleComponents(child, seen: &seen)
        }
        return components
    }

    private static func distributionReferences(_ dist: URL, base: URL) -> [URL] {
        guard let text = try? String(contentsOf: dist, encoding: .utf8),
              let pattern = try? NSRegularExpression(pattern: ">\\s*(?:file:)?#?([^<>]+?\\.m?pkg)\\s*<") else { return [] }
        let range = NSRange(text.startIndex..., in: text)
        return pattern.matches(in: text, range: range).compactMap { match in
            guard let found = Range(match.range(at: 1), in: text) else { return nil }
            let reference = String(text[found]).removingPercentEncoding ?? String(text[found])
            return reference.contains("/") ? base.appendingPathComponent(reference) :
                base.appendingPathComponent("Contents/Packages").appendingPathComponent(reference)
        }
    }

    private static func flatComponents(_ expanded: URL) -> [InstallerComponent] {
        var folders = [expanded]
        folders += ((try? FileManager.default.contentsOfDirectory(atPath: expanded.path)) ?? []).sorted()
            .map { expanded.appendingPathComponent($0) }.filter { isDirectory($0) }
        return folders.compactMap { folder in
            let payload = folder.appendingPathComponent("Payload")
            guard FileManager.default.fileExists(atPath: payload.path) else { return nil }
            let info = (try? String(contentsOf: folder.appendingPathComponent("PackageInfo"), encoding: .utf8)) ?? ""
            let name = folder == expanded ? "Package" : folder.deletingPathExtension().lastPathComponent
            return InstallerComponent(name: name, version: attribute("version", in: info), payload: payload, flat: true,
                                      location: attribute("install-location", in: info) ?? "/", mappings: [:])
        }
    }

    private static func attribute(_ name: String, in xml: String) -> String? {
        guard let start = xml.range(of: "<pkg-info"), let end = xml.range(of: ">", range: start.upperBound..<xml.endIndex),
              let pattern = try? NSRegularExpression(pattern: "\\s\(name)=\"([^\"]*)\"") else { return nil }
        let tag = String(xml[start.lowerBound..<end.lowerBound])
        guard let match = pattern.firstMatch(in: tag, range: NSRange(tag.startIndex..., in: tag)),
              let found = Range(match.range(at: 1), in: tag) else { return nil }
        return String(tag[found])
    }
}

enum PackageInstaller {
    static func stage(_ package: InstallerPackage, progress: (String) -> Void) throws {
        let fileManager = FileManager.default
        let work = fileManager.temporaryDirectory.appendingPathComponent("32Silicon-install-\(UUID().uuidString)")
        let root = work.appendingPathComponent("root")
        try fileManager.createDirectory(at: root, withIntermediateDirectories: true)
        package.staging = root
        for (index, component) in package.components.enumerated() {
            progress(package.components.count > 1 ? "Unpacking \(component.name) (\(index + 1) of \(package.components.count))…"
                                                   : "Unpacking \(component.name)…")
            let unpacked = work.appendingPathComponent("component-\(index)")
            try fileManager.createDirectory(at: unpacked, withIntermediateDirectories: true)
            let result = component.flat
                ? Shell.run("/usr/bin/tar", ["-xf", component.payload.path, "-C", unpacked.path])
                : Shell.run("/usr/bin/ditto", ["-x"] + (component.payload.pathExtension == "gz" ? ["-z"] : []) +
                                              [component.payload.path, unpacked.path])
            guard result.succeeded else {
                throw ToolError("\(component.name) couldn't be unpacked: \(result.output.trimmingCharacters(in: .whitespacesAndNewlines))")
            }
            for (from, to) in component.mappings {
                let source = unpacked.appendingPathComponent(from)
                guard fileManager.fileExists(atPath: source.path) else { continue }
                let target = unpacked.appendingPathComponent(to)
                try fileManager.createDirectory(at: target.deletingLastPathComponent(), withIntermediateDirectories: true)
                if fileManager.fileExists(atPath: target.path) { try fileManager.removeItem(at: target) }
                try fileManager.moveItem(at: source, to: target)
            }
            let location = root.appendingPathComponent(component.location)
            try fileManager.createDirectory(at: location, withIntermediateDirectories: true)
            let merged = Shell.run("/usr/bin/ditto", [unpacked.path, location.path])
            guard merged.succeeded else { throw ToolError("\(component.name) couldn't be staged: \(merged.output)") }
            try? fileManager.removeItem(at: unpacked)
        }
        package.items = newItems(under: root, target: "/")
    }

    private static func newItems(under staged: URL, target: String, relative: String = "") -> [InstalledItem] {
        let fileManager = FileManager.default
        let names = ((try? fileManager.contentsOfDirectory(atPath: staged.path)) ?? []).filter { $0 != ".DS_Store" }.sorted()
        var items: [InstalledItem] = []
        for name in names {
            let path = relative.isEmpty ? name : relative + "/" + name
            let destination = (target as NSString).appendingPathComponent(path)
            var directory: ObjCBool = false
            let exists = fileManager.fileExists(atPath: destination, isDirectory: &directory)
            let stagedItem = staged.appendingPathComponent(name)
            let plainFolder = stagedItem.pathExtension.isEmpty && isFolder(stagedItem)
            let children = plainFolder ? ((try? fileManager.contentsOfDirectory(atPath: stagedItem.path)) ?? [])
                .filter { $0 != ".DS_Store" } : []
            if plainFolder && ((exists && directory.boolValue) || (!exists && children.count == 1)) {
                items += newItems(under: stagedItem, target: target, relative: path)
            } else {
                items.append(InstalledItem(relativePath: path, replaces: exists))
            }
        }
        return items
    }

    private static func isFolder(_ url: URL) -> Bool {
        var directory: ObjCBool = false
        return FileManager.default.fileExists(atPath: url.path, isDirectory: &directory) && directory.boolValue
    }

    static func needsAdministrator(_ items: [InstalledItem]) -> Bool {
        items.contains { item in
            let parent = (item.destination as NSString).deletingLastPathComponent
            if !FileManager.default.isWritableFile(atPath: firstExisting(parent)) { return true }
            return item.replaces && !FileManager.default.isWritableFile(atPath: item.destination)
        }
    }

    private static func firstExisting(_ path: String) -> String {
        var current = path
        while !FileManager.default.fileExists(atPath: current) && current != "/" {
            current = (current as NSString).deletingLastPathComponent
        }
        return current
    }

    static func install(_ package: InstallerPackage, items: [InstalledItem], into target: String = "/",
                        progress: (String) -> Void) throws {
        guard let root = package.staging else { throw ToolError("Nothing has been unpacked yet.") }
        let pairs = items.map { (root.appendingPathComponent($0.relativePath).path,
                                 (target as NSString).appendingPathComponent($0.relativePath)) }
        progress("Copying files…")
        if target != "/" || !needsAdministrator(items) {
            for (source, destination) in pairs {
                try FileManager.default.createDirectory(atPath: (destination as NSString).deletingLastPathComponent,
                                                        withIntermediateDirectories: true)
                let result = Shell.run("/usr/bin/ditto", [source, destination])
                guard result.succeeded else { throw ToolError("Couldn't copy \(destination): \(result.output)") }
            }
            return
        }
        let quote = { (text: String) in "'" + text.replacingOccurrences(of: "'", with: "'\\''") + "'" }
        let script = pairs.map { "/bin/mkdir -p \(quote(($0.1 as NSString).deletingLastPathComponent)) && /usr/bin/ditto \(quote($0.0)) \(quote($0.1))" }
            .joined(separator: " && ")
        let appleScript = "do shell script \"" + script.replacingOccurrences(of: "\\", with: "\\\\")
            .replacingOccurrences(of: "\"", with: "\\\"") + "\" with administrator privileges"
        let result = Shell.run("/usr/bin/osascript", ["-e", appleScript])
        guard result.succeeded else {
            if result.output.contains("-128") { throw ToolError("The installation was cancelled.") }
            throw ToolError("The files couldn't be copied: \(result.output.trimmingCharacters(in: .whitespacesAndNewlines))")
        }
    }
}

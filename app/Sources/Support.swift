import AppKit
import Foundation

struct ToolError: LocalizedError {
    let message: String
    init(_ message: String) { self.message = message }
    var errorDescription: String? { message }
}

struct ProcessResult {
    let status: Int32
    let output: String
    var succeeded: Bool { status == 0 }
}

enum Shell {
    @discardableResult
    static func run(_ tool: String, _ arguments: [String], environment: [String: String]? = nil,
                    onLine: ((String) -> Void)? = nil) -> ProcessResult {
        let process = Process()
        let pipe = Pipe()
        process.executableURL = URL(fileURLWithPath: tool)
        process.arguments = arguments
        process.standardOutput = pipe
        process.standardError = pipe
        process.standardInput = FileHandle.nullDevice
        if let environment = environment {
            process.environment = ProcessInfo.processInfo.environment.merging(environment) { _, new in new }
        }
        var collected = Data()
        let lock = NSLock()
        pipe.fileHandleForReading.readabilityHandler = { handle in
            let chunk = handle.availableData
            guard !chunk.isEmpty else { return }
            lock.lock()
            collected.append(chunk)
            lock.unlock()
            if let onLine = onLine {
                String(decoding: chunk, as: UTF8.self).split(separator: "\n").forEach { onLine(String($0)) }
            }
        }
        do {
            try process.run()
        } catch {
            pipe.fileHandleForReading.readabilityHandler = nil
            return ProcessResult(status: -1, output: error.localizedDescription)
        }
        process.waitUntilExit()
        pipe.fileHandleForReading.readabilityHandler = nil
        lock.lock()
        collected.append(pipe.fileHandleForReading.readDataToEndOfFile())
        let text = String(decoding: collected, as: UTF8.self)
        lock.unlock()
        return ProcessResult(status: process.terminationStatus, output: text)
    }

    static func copy(_ source: URL, to destination: URL) throws {
        if run("/bin/cp", ["-Rpc", source.path, destination.path]).succeeded { return }
        try? FileManager.default.removeItem(at: destination)
        let result = run("/usr/bin/ditto", [source.path, destination.path])
        guard result.succeeded else { throw ToolError("Could not copy \(source.lastPathComponent): \(result.output)") }
    }

    static func sign(_ bundle: URL) throws {
        let fileManager = FileManager.default
        let loose = ((try? fileManager.contentsOfDirectory(atPath: bundle.path)) ?? []).filter { $0 != "Contents" }
        if !loose.isEmpty {
            let keep = bundle.appendingPathComponent("Contents/SharedSupport/32Silicon/Root")
            try fileManager.createDirectory(at: keep, withIntermediateDirectories: true)
            for name in loose where name != ".DS_Store" {
                let target = keep.appendingPathComponent(name)
                if fileManager.fileExists(atPath: target.path) { try fileManager.removeItem(at: target) }
                try fileManager.moveItem(at: bundle.appendingPathComponent(name), to: target)
            }
            try? fileManager.removeItem(at: bundle.appendingPathComponent(".DS_Store"))
        }
        repairFrameworks(in: bundle.appendingPathComponent("Contents/Frameworks"))
        run("/usr/bin/xattr", ["-cr", bundle.path])
        let result = run("/usr/bin/codesign", ["--force", "--deep", "--sign", "-", bundle.path])
        if result.succeeded { return }
        try? fileManager.removeItem(at: bundle.appendingPathComponent("Contents/_CodeSignature"))
        guard let executable = BundleInfo(bundle)?.executableURL,
              run("/usr/bin/codesign", ["--verify", executable.path]).succeeded else {
            throw ToolError("Could not sign \(bundle.lastPathComponent): \(result.output.trimmingCharacters(in: .whitespacesAndNewlines))")
        }
    }

    static func sameItem(_ a: URL, _ b: URL) -> Bool {
        let fileManager = FileManager.default
        var aDirectory: ObjCBool = false, bDirectory: ObjCBool = false
        guard fileManager.fileExists(atPath: a.path, isDirectory: &aDirectory),
              fileManager.fileExists(atPath: b.path, isDirectory: &bDirectory),
              aDirectory.boolValue == bDirectory.boolValue else { return false }
        if aDirectory.boolValue {
            let names = { (url: URL) in Set((try? fileManager.contentsOfDirectory(atPath: url.path)) ?? []) }
            return names(a) == names(b)
        }
        let size = { (url: URL) in (try? fileManager.attributesOfItem(atPath: url.path)[.size] as? NSNumber)?.int64Value }
        return size(a) != nil && size(a) == size(b)
    }

    static func repairFrameworks(in directory: URL) {
        let fileManager = FileManager.default
        for name in (try? fileManager.contentsOfDirectory(atPath: directory.path)) ?? [] where name.hasSuffix(".framework") {
            let framework = directory.appendingPathComponent(name)
            let versions = framework.appendingPathComponent("Versions")
            let current = versions.appendingPathComponent("Current")
            guard (try? fileManager.destinationOfSymbolicLink(atPath: current.path)) == nil,
                  !fileManager.fileExists(atPath: current.path),
                  let version = ((try? fileManager.contentsOfDirectory(atPath: versions.path)) ?? [])
                      .filter({ !$0.hasPrefix(".") }).sorted().last
            else { continue }
            try? fileManager.createSymbolicLink(atPath: current.path, withDestinationPath: version)
            for item in (try? fileManager.contentsOfDirectory(atPath: versions.appendingPathComponent(version).path)) ?? []
            where !item.hasPrefix(".") && item != "_CodeSignature" {
                let link = framework.appendingPathComponent(item)
                let inside = versions.appendingPathComponent(version).appendingPathComponent(item)
                if (try? fileManager.destinationOfSymbolicLink(atPath: link.path)) == nil, sameItem(link, inside) {
                    try? fileManager.removeItem(at: link)
                }
                if !fileManager.fileExists(atPath: link.path) {
                    try? fileManager.createSymbolicLink(atPath: link.path, withDestinationPath: "Versions/Current/\(item)")
                }
            }
            repairFrameworks(in: versions.appendingPathComponent(version).appendingPathComponent("Frameworks"))
        }
    }

    static func thinI386(_ data: Data, to destination: URL) throws {
        guard let slice = MachOFile.i386Slice(of: data) else {
            throw ToolError("\(destination.lastPathComponent) has no 32-bit Intel code.")
        }
        try slice.write(to: destination)
        try FileManager.default.setAttributes([.posixPermissions: 0o755], ofItemAtPath: destination.path)
    }
}

struct BundleInfo {
    let url: URL
    let plist: [String: Any]

    init?(_ url: URL) {
        let plistURL = url.appendingPathComponent("Contents/Info.plist")
        guard let data = try? Data(contentsOf: plistURL),
              let plist = try? PropertyListSerialization.propertyList(from: data, options: [], format: nil) as? [String: Any]
        else { return nil }
        self.url = url
        self.plist = plist
    }

    var name: String {
        for key in ["CFBundleDisplayName", "CFBundleName"] {
            if let value = plist[key] as? String, !value.trimmingCharacters(in: .whitespaces).isEmpty { return value }
        }
        return url.deletingPathExtension().lastPathComponent
    }

    var fileName: String { url.deletingPathExtension().lastPathComponent }
    var identifier: String? { plist["CFBundleIdentifier"] as? String }
    var version: String? { plist["CFBundleShortVersionString"] as? String ?? plist["CFBundleVersion"] as? String }
    var executableName: String? {
        if let name = plist["CFBundleExecutable"] as? String { return name }
        let path = url.appendingPathComponent("Contents/MacOS/\(fileName)").path
        return FileManager.default.isExecutableFile(atPath: path) ? fileName : nil
    }
    var executableURL: URL? {
        executableName.map { url.appendingPathComponent("Contents/MacOS/\($0)") }
    }
    var guestImage: String? { plist["S32GuestImage"] as? String }
    var guestApp: String? { plist["S32GuestApp"] as? String }

    var icon: NSImage {
        NSWorkspace.shared.icon(forFile: url.path)
    }

    static func write(_ plist: [String: Any], to bundle: URL) throws {
        let data = try PropertyListSerialization.data(fromPropertyList: plist, format: .xml, options: 0)
        try data.write(to: bundle.appendingPathComponent("Contents/Info.plist"), options: .atomic)
    }
}

enum Runtime {
    static var directory: URL {
        if let override = ProcessInfo.processInfo.environment["S32_APP_RUNTIME"] {
            return URL(fileURLWithPath: override)
        }
        return Bundle.main.resourceURL!.appendingPathComponent("Runtime")
    }

    static var executable: URL { directory.appendingPathComponent("32silicon") }
    static var guestLibraries: URL { directory.appendingPathComponent("i386") }

    static func check() throws {
        #if arch(arm64)
        let library = "libs32host.dylib"
        #else
        let library = "libs32.dylib"
        #endif
        guard FileManager.default.isExecutableFile(atPath: executable.path),
              FileManager.default.fileExists(atPath: guestLibraries.appendingPathComponent(library).path) else {
            throw ToolError("This copy of 32Silicon is missing its runtime. Download it again.")
        }
    }

    static func install(into contents: URL, executableName: String) throws {
        let fileManager = FileManager.default
        let support = contents.appendingPathComponent("SharedSupport/32Silicon")
        try fileManager.createDirectory(at: support, withIntermediateDirectories: true)
        let libraries = support.appendingPathComponent("Runtime")
        if fileManager.fileExists(atPath: libraries.path) { try fileManager.removeItem(at: libraries) }
        try Shell.copy(guestLibraries, to: libraries)
        let macOS = contents.appendingPathComponent("MacOS")
        try fileManager.createDirectory(at: macOS, withIntermediateDirectories: true)
        let launcher = macOS.appendingPathComponent(executableName)
        if fileManager.fileExists(atPath: launcher.path) { try fileManager.removeItem(at: launcher) }
        try fileManager.copyItem(at: executable, to: launcher)
    }
}

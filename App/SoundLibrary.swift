import Foundation

/// A preset inside an SF2 file. `file` is the file name; G-KEYS looks for it in
/// the sounds bundled with the app and in the "Sonidos" folder of the app's documents.
struct SoundRef: Codable, Equatable, Hashable {
    var file: String
    var bank: Int
    var program: Int
    var name: String
    var key: String { "\(file)#\(bank)#\(program)" }
}

struct SoundEntry: Identifiable, Hashable {
    var id: String { "\(ref.file)#\(ref.bank)#\(ref.program)" }
    let ref: SoundRef
    /// The category shown: chosen by hand, or the one G-KEYS guessed.
    var category: String
    /// The category G-KEYS guessed from the name.
    var detected: String = ""
    let source: String
    let bytes: Int64
    let imported: Bool
}

enum SoundLibrary {
    static let categories = ["Todos", "Pianos", "Keys", "Pads", "Synth", "Cuerdas", "Percusión", "Otros"]

    /// Documents/Sonidos: where imported SF2 files are copied (visible in the Files app).
    static var userFolder: URL {
        let docs = FileManager.default.urls(for: .documentDirectory, in: .userDomainMask)[0]
        let folder = docs.appendingPathComponent("Sonidos", isDirectory: true)
        try? FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
        return folder
    }

    /// Every SF2 shipped inside the app (any folder of the bundle), except GKeys.sf2.
    static func bundledFiles() -> [URL] {
        var results: [URL] = []
        let roots = [Bundle.main.bundleURL] + Bundle.allBundles.map(\.bundleURL)
        var seen = Set<String>()
        for root in roots {
            guard let walker = FileManager.default.enumerator(at: root, includingPropertiesForKeys: nil) else { continue }
            for case let url as URL in walker where url.pathExtension.lowercased() == "sf2" {
                if url.lastPathComponent == "GKeys.sf2" || seen.contains(url.lastPathComponent) { continue }
                seen.insert(url.lastPathComponent)
                results.append(url)
            }
        }
        return results
    }

    static func userFiles() -> [URL] {
        let items = (try? FileManager.default.contentsOfDirectory(at: userFolder, includingPropertiesForKeys: nil)) ?? []
        return items.filter { $0.pathExtension.lowercased() == "sf2" }
    }

    static func url(for ref: SoundRef) -> URL? {
        let user = userFolder.appendingPathComponent(ref.file)
        if FileManager.default.fileExists(atPath: user.path) { return user }
        return bundledFiles().first { $0.lastPathComponent == ref.file }
    }

    /// Reads the preset list (phdr) of an SF2 file without loading its samples.
    static func presets(in url: URL) -> [(bank: Int, program: Int, name: String)] {
        guard let handle = try? FileHandle(forReadingFrom: url) else { return [] }
        defer { try? handle.close() }
        func read(_ count: Int) -> Data? {
            guard let data = try? handle.read(upToCount: count), data.count == count else { return nil }
            return data
        }
        func u32(_ d: Data) -> UInt32 { d.withUnsafeBytes { $0.loadUnaligned(as: UInt32.self) }.littleEndian }
        func tag(_ d: Data) -> String { String(decoding: d, as: UTF8.self) }
        guard let riff = read(12), tag(riff.prefix(4)) == "RIFF", tag(riff.suffix(4)) == "sfbk" else { return [] }
        while let header = read(8) {
            let id = tag(header.prefix(4))
            let size = UInt64(u32(header.suffix(4)))
            let start = (try? handle.offset()) ?? 0
            let next = start + size + (size & 1)
            if id == "LIST", let type = read(4), tag(type) == "pdta" {
                while let sub = read(8), ((try? handle.offset()) ?? next) <= next {
                    let subSize = UInt64(u32(sub.suffix(4)))
                    let subStart = (try? handle.offset()) ?? 0
                    if tag(sub.prefix(4)) == "phdr", let body = read(Int(subSize)) {
                        var found: [(bank: Int, program: Int, name: String)] = []
                        let count = Int(subSize / 38)
                        for i in 0..<max(0, count - 1) { // the last record is the terminator
                            let record = body.subdata(in: (i * 38)..<(i * 38 + 38))
                            let nameBytes = record.prefix(20).prefix { $0 != 0 }
                            let name = String(decoding: nameBytes, as: UTF8.self).trimmingCharacters(in: .whitespaces)
                            let program = Int(record[20]) | Int(record[21]) << 8
                            let bank = Int(record[22]) | Int(record[23]) << 8
                            found.append((bank, program, name.isEmpty ? "Preset" : name))
                        }
                        return found.sorted { $0.bank != $1.bank ? $0.bank < $1.bank : $0.program < $1.program }
                    }
                    try? handle.seek(toOffset: subStart + subSize + (subSize & 1))
                }
            }
            try? handle.seek(toOffset: next)
        }
        return []
    }

    static func category(for text: String) -> String {
        let t = text.lowercased()
        func any(_ words: [String]) -> Bool { words.contains { t.contains($0) } }
        if any(["drum", "kit", "perc", "batería", "bateria", "standard", "808", "909"]) { return "Percusión" }
        if any(["rhodes", "wurli", "electric", "eléctrico", "organ", "órgano", "clav", "keys", "dx", "ep "]) { return "Keys" }
        if any(["piano", "grand", "upright", "felt", "steinway", "yamaha"]) { return "Pianos" }
        if any(["pad", "ambient", "atmos", "shimmer", "swell", "ocean", "texture"]) { return "Pads" }
        if any(["synth", "lead", "bass", "pluck", "arp", "saw", "trance", "analog", "poly"]) { return "Synth" }
        if any(["string", "violin", "cello", "cuerda", "orchestra"]) { return "Cuerdas" }
        return "Otros"
    }

    /// Lists every preset. Files hidden by the user are skipped, and the same file
    /// (same size and presets) is listed only once even if it was imported twice.
    static func scan(hidden: Set<String> = []) -> [SoundEntry] {
        var entries: [SoundEntry] = []
        var seenNames = Set<String>(), seenSignatures = Set<String>()
        for (files, source, imported) in [(bundledFiles(), "Incluido en G-KEYS", false), (userFiles(), "Importado", true)] {
            for url in files {
                let file = url.lastPathComponent
                if hidden.contains(file) || seenNames.contains(file.lowercased()) { continue }
                let bytes = (try? FileManager.default.attributesOfItem(atPath: url.path)[.size] as? Int64) ?? 0
                let list = presets(in: url)
                let signature = "\(bytes)#" + list.map { $0.name }.joined(separator: "|")
                if seenSignatures.contains(signature) { continue }
                seenNames.insert(file.lowercased())
                seenSignatures.insert(signature)
                let base = url.deletingPathExtension().lastPathComponent
                for p in list {
                    let name = list.count == 1 ? base : "\(base) · \(p.name)"
                    let category = p.bank >= 128 ? "Percusión" : category(for: name)
                    entries.append(SoundEntry(ref: SoundRef(file: file, bank: p.bank, program: p.program, name: name),
                                              category: category, detected: category, source: source, bytes: bytes, imported: imported))
                }
            }
        }
        return entries.sorted { $0.ref.name.localizedStandardCompare($1.ref.name) == .orderedAscending }
    }

    /// Removes an imported file from Documents/Sonidos.
    static func deleteImported(_ file: String) {
        try? FileManager.default.removeItem(at: userFolder.appendingPathComponent(file))
    }

    /// Copies SF2 files picked in the Files app into Documents/Sonidos.
    /// Files already in the library (same name, or same size and presets) are skipped.
    static func importFiles(_ urls: [URL], existing: [SoundEntry]) -> (copied: Int, duplicates: Int) {
        var copied = 0, duplicates = 0
        var names = Set(existing.map { $0.ref.file.lowercased() })
        var signatures = Set<String>()
        for file in Set(existing.map(\.ref.file)) {
            if let url = url(for: SoundRef(file: file, bank: 0, program: 0, name: "")) {
                let bytes = (try? FileManager.default.attributesOfItem(atPath: url.path)[.size] as? Int64) ?? 0
                signatures.insert("\(bytes)#" + presets(in: url).map { $0.name }.joined(separator: "|"))
            }
        }
        for url in urls where url.pathExtension.lowercased() == "sf2" {
            let access = url.startAccessingSecurityScopedResource()
            defer { if access { url.stopAccessingSecurityScopedResource() } }
            let bytes = (try? FileManager.default.attributesOfItem(atPath: url.path)[.size] as? Int64) ?? 0
            let signature = "\(bytes)#" + presets(in: url).map { $0.name }.joined(separator: "|")
            if names.contains(url.lastPathComponent.lowercased()) || signatures.contains(signature) {
                duplicates += 1
                continue
            }
            let target = userFolder.appendingPathComponent(url.lastPathComponent)
            if (try? FileManager.default.copyItem(at: url, to: target)) != nil {
                copied += 1
                names.insert(url.lastPathComponent.lowercased())
                signatures.insert(signature)
            }
        }
        return (copied, duplicates)
    }
}

import Foundation

/// A preset inside an SF2 file. `file` is the file name; G-KEYS looks for it in
/// the sounds bundled with the app and in the "Sonidos" folder of the app's documents.
struct SoundRef: Codable, Equatable, Hashable {
    var file: String
    var bank: Int
    var program: Int
    var name: String
}

struct SoundEntry: Identifiable, Hashable {
    var id: String { "\(ref.file)#\(ref.bank)#\(ref.program)" }
    let ref: SoundRef
    let category: String
    let source: String
    let bytes: Int64
}

enum SoundLibrary {
    static let categories = ["Todos", "Pianos", "Keys", "Pads", "Synth", "Cuerdas", "Otros"]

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
        if any(["rhodes", "wurli", "electric", "eléctrico", "organ", "órgano", "clav", "keys", "dx", "ep "]) { return "Keys" }
        if any(["piano", "grand", "upright", "felt", "steinway", "yamaha"]) { return "Pianos" }
        if any(["pad", "ambient", "atmos", "shimmer", "swell", "ocean", "texture"]) { return "Pads" }
        if any(["synth", "lead", "bass", "pluck", "arp", "saw", "trance", "analog", "poly"]) { return "Synth" }
        if any(["string", "violin", "cello", "cuerda", "orchestra"]) { return "Cuerdas" }
        return "Otros"
    }

    static func scan() -> [SoundEntry] {
        var entries: [SoundEntry] = []
        for (files, source) in [(bundledFiles(), "Incluido en G-KEYS"), (userFiles(), "Importado")] {
            for url in files {
                let bytes = (try? FileManager.default.attributesOfItem(atPath: url.path)[.size] as? Int64) ?? 0
                let file = url.lastPathComponent
                let base = url.deletingPathExtension().lastPathComponent
                let list = presets(in: url)
                for p in list {
                    let name = list.count == 1 ? base : "\(base) · \(p.name)"
                    entries.append(SoundEntry(ref: SoundRef(file: file, bank: p.bank, program: p.program, name: name),
                                              category: category(for: name), source: source, bytes: bytes))
                }
            }
        }
        return entries.sorted { $0.ref.name.localizedStandardCompare($1.ref.name) == .orderedAscending }
    }

    /// Copies SF2 files picked in the Files app into Documents/Sonidos.
    static func importFiles(_ urls: [URL]) -> Int {
        var copied = 0
        for url in urls where url.pathExtension.lowercased() == "sf2" {
            let access = url.startAccessingSecurityScopedResource()
            defer { if access { url.stopAccessingSecurityScopedResource() } }
            let target = userFolder.appendingPathComponent(url.lastPathComponent)
            try? FileManager.default.removeItem(at: target)
            if (try? FileManager.default.copyItem(at: url, to: target)) != nil { copied += 1 }
        }
        return copied
    }
}

import SwiftUI

@main
struct GKeysApp: App {
    @StateObject private var model = PerformanceModel()
    var body: some Scene {
        WindowGroup {
            StageView()
                .environmentObject(model)
                .preferredColorScheme(.dark)
        }
    }
}

@MainActor
final class PerformanceModel: ObservableObject {
    @Published var session: Session
    @Published var midiSources = 0
    @Published var activeNotes = 0
    @Published var padKey: Int? = nil
    @Published var learning: MIDIAction? = nil
    @Published var error: String? = nil
    @Published var audioRoute: AudioRouteInfo? = nil
    @Published var library: [SoundEntry] = []
    private let rig = AudioRig()
    private var midi: MIDIInput?
    private var buttonHeld = Set<Int>()

    init() {
        let url = Self.storageURL
        if let data = try? Data(contentsOf: url), let saved = try? JSONDecoder().decode(Session.self, from: data) {
            session = saved
        } else {
            session = Session()
        }
        if !session.songs.contains(where: { $0.id == session.selected }) { session.selected = session.songs.first?.id }
        library = SoundLibrary.scan()
        applyDefaultSounds()
        rig.onControl = { [weak self] cc, value in self?.handleCC(cc, value: value) }
        rig.onNotes = { [weak self] count in self?.activeNotes = count }
        rig.onError = { [weak self] message in self?.error = message }
        rig.onRoute = { [weak self] route in self?.audioRoute = route }
        let audioRig = rig
        midi = MIDIInput { [weak audioRig] bytes in audioRig?.receive(bytes) }
        midi?.onCount = { [weak self] count in self?.midiSources = count }
        midiSources = midi?.sourceCount ?? 0
        if let current { rig.select(current) }
        rig.setPadSound(session.padSound)
        rig.setMaster(session.master)
        rig.setPadLevel(session.padVolume)
        rig.setReverb(session.reverbAmount ?? 0.12)
        rig.setCutoff(session.cutoffHz ?? 18_000)
        rig.setBuffer(milliseconds: session.bufferMilliseconds)
        rig.refreshRoute()
    }

    private static var storageURL: URL {
        let directory = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0]
        try? FileManager.default.createDirectory(at: directory, withIntermediateDirectories: true)
        return directory.appendingPathComponent("performance.json")
    }
    func save() {
        guard let data = try? JSONEncoder().encode(session) else { return }
        do { try data.write(to: Self.storageURL, options: .atomic) }
        catch { self.error = "No se pudo guardar la lista: \(error.localizedDescription)" }
    }
    var current: Song? { session.songs.first { $0.id == session.selected } }
    var currentIndex: Int? { session.songs.firstIndex { $0.id == session.selected } }

    func select(_ id: UUID) {
        guard let song = session.songs.first(where: { $0.id == id }) else { return }
        session.selected = id
        rig.select(song)
        save()
    }
    func step(_ direction: Int) {
        guard let index = currentIndex else { return }
        let next = index + direction
        if session.songs.indices.contains(next) { select(session.songs[next].id) }
    }
    func addSong() {
        let template = current ?? Song.starter[0]
        var song = template
        song.id = UUID()
        song.title = "Nueva canción"
        session.songs.append(song)
        select(song.id)
    }
    func delete(at offsets: IndexSet) {
        session.songs.remove(atOffsets: offsets)
        if current == nil, let song = session.songs.first { select(song.id) }
        save()
    }
    func move(from source: IndexSet, to destination: Int) {
        session.songs.move(fromOffsets: source, toOffset: destination)
        save()
    }
    func update(_ song: Song, reload: Bool = false) {
        guard let index = session.songs.firstIndex(where: { $0.id == song.id }) else { return }
        let old = session.songs[index]
        session.songs[index] = song
        if session.selected == song.id {
            if reload && zip(old.layers, song.layers).contains(where: { $0.0.instrument != $0.1.instrument || $0.0.sound != $0.1.sound }) {
                rig.select(song)
            } else {
                rig.updatePlayingSong(song)
                for (index, layer) in song.layers.enumerated() {
                    rig.setLayer(index, volume: layer.isMuted ? 0 : layer.volume)
                }
            }
        }
        save()
    }
    func setMaster(_ level: Double) {
        session.master = level
        rig.setMaster(level)
        save()
    }
    func setPadVolume(_ level: Double) {
        session.padVolume = level
        rig.setPadLevel(level)
        save()
    }
    func setReverb(_ level: Double) {
        session.reverbAmount = level
        rig.setReverb(level)
        save()
    }
    func setCutoff(_ hertz: Double) {
        session.cutoffHz = hertz
        rig.setCutoff(hertz)
        save()
    }
    func togglePad(_ key: Int) {
        padKey = padKey == key ? nil : key
        rig.setDrone(padKey.map { 48 + $0 })
    }
    func stopPad() { padKey = nil; rig.setDrone(nil) }
    func panic() { padKey = nil; rig.panic() }
    func testOutput() { rig.testOutput() }
    func previewNote(_ note: UInt8) { rig.previewNote(note) }
    func setBuffer(_ milliseconds: Int) {
        session.bufferMilliseconds = milliseconds
        rig.setBuffer(milliseconds: milliseconds)
        save()
    }
    // MARK: Sounds

    /// Replaces the built-in test sounds with the user's own SF2 sounds, by category.
    private func applyDefaultSounds() {
        guard !library.isEmpty else { return }
        func pick(_ category: String, _ n: Int) -> SoundRef? {
            let matches = library.filter { $0.category == category }
            let pool = matches.isEmpty ? library : matches
            return pool[n % pool.count].ref
        }
        var changed = false
        for s in session.songs.indices {
            var song = session.songs[s]
            var used: [String: Int] = [:]
            for i in 0..<8 {
                var layer = song.layers[i]
                let category = Song.stripCategories[i]
                if layer.sound == nil {
                    let n = used[category, default: 0]
                    layer.sound = pick(category, n)
                    used[category] = n + 1
                    song.setLayer(layer, at: i)
                    changed = true
                }
            }
            session.songs[s] = song
        }
        if session.padSound == nil {
            session.padSound = library.first { $0.category == "Pads" && $0.ref.name.lowercased().contains("worship") }?.ref
                ?? pick("Pads", 0)
            changed = true
        }
        if changed { save() }
    }

    func rescanLibrary() { library = SoundLibrary.scan() }

    func importSounds(_ urls: [URL]) -> Int {
        let count = SoundLibrary.importFiles(urls)
        rescanLibrary()
        return count
    }

    /// index 0-7: a channel; 8: the tonic pad.
    func setSound(_ ref: SoundRef, at index: Int) {
        if index == 8 {
            session.padSound = ref
            rig.setPadSound(ref)
            save()
            return
        }
        guard var song = current else { return }
        var layer = song.layers[index]
        layer.sound = ref
        if layer.volume <= 0.001 { layer.volume = 0.7 }
        layer.muted = false
        song.setLayer(layer, at: index)
        update(song, reload: true)
    }

    func shiftOctave(_ delta: Int) {
        guard var song = current else { return }
        song.octave = min(3, max(-3, song.octaveShift + delta))
        update(song)
    }

    func shiftTranspose(_ delta: Int) {
        guard var song = current else { return }
        song.transpose = min(12, max(-12, song.transposeShift + delta))
        update(song)
    }

    func beginLearning(_ action: MIDIAction) { learning = action }
    func clearAssignment(_ action: MIDIAction) { session.assignments[action] = nil; save() }

    private func handleCC(_ cc: UInt8, value: UInt8) {
        if let learning {
            session.assignments = session.assignments.filter { $0.value != Int(cc) }
            session.assignments[learning] = Int(cc)
            self.learning = nil
            save()
            return
        }
        guard let action = session.assignments.first(where: { $0.value == Int(cc) })?.key else { return }
        let amount = Double(value) / 127.0
        switch action {
        case .master: setMaster(amount)
        case .padVolume: setPadVolume(amount)
        case .layerOne, .layerTwo, .layerThree, .layerFour, .layerFive, .layerSix, .layerSeven, .layerEight:
            guard var song = current else { return }
            guard let index = action.layerIndex else { return }
            var layer = song.layers[index]
            layer.volume = amount
            song.setLayer(layer, at: index)
            update(song)
        case .nextSong, .previousSong, .padToggle, .octaveDown, .octaveUp, .transposeDown, .transposeUp:
            if value >= 64 && !buttonHeld.contains(Int(cc)) {
                buttonHeld.insert(Int(cc))
                switch action {
                case .nextSong: step(1)
                case .previousSong: step(-1)
                case .padToggle: togglePad(current?.key ?? 0)
                case .octaveDown: shiftOctave(-1)
                case .octaveUp: shiftOctave(1)
                case .transposeDown: shiftTranspose(-1)
                case .transposeUp: shiftTranspose(1)
                default: break
                }
            } else if value < 64 { buttonHeld.remove(Int(cc)) }
        }
    }
}

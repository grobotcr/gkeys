import SwiftUI

@main
struct GKeysApp: App {
    @StateObject private var model = PerformanceModel()
    var body: some Scene {
        WindowGroup {
            PerformanceView()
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
        rig.onControl = { [weak self] cc, value in self?.handleCC(cc, value: value) }
        rig.onNotes = { [weak self] count in self?.activeNotes = count }
        rig.onError = { [weak self] message in self?.error = message }
        rig.onRoute = { [weak self] route in self?.audioRoute = route }
        let audioRig = rig
        midi = MIDIInput { [weak audioRig] bytes in audioRig?.receive(bytes) }
        midi?.onCount = { [weak self] count in self?.midiSources = count }
        midiSources = midi?.sourceCount ?? 0
        if let current { rig.select(current) }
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
            if reload && zip(old.layers, song.layers).contains(where: { $0.0.instrument != $0.1.instrument }) {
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
        case .nextSong, .previousSong, .padToggle:
            if value >= 64 && !buttonHeld.contains(Int(cc)) {
                buttonHeld.insert(Int(cc))
                switch action {
                case .nextSong: step(1)
                case .previousSong: step(-1)
                case .padToggle: togglePad(current?.key ?? 0)
                default: break
                }
            } else if value < 64 { buttonHeld.remove(Int(cc)) }
        }
    }
}

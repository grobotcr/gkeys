import SwiftUI

@main
struct GKeysApp: App {
    @StateObject private var model = PerformanceModel()
    @Environment(\.scenePhase) private var scenePhase
    var body: some Scene {
        WindowGroup {
            StageView()
                .environmentObject(model)
                .preferredColorScheme(.dark)
        }
        .onChange(of: scenePhase) { _, phase in
            if phase != .active { model.saveNow() }
        }
    }
}

@MainActor
final class MIDIMonitor: ObservableObject {
    @Published var last: MIDIEventInfo? = nil
}

@MainActor
final class PerformanceModel: ObservableObject {
    @Published var session: Session
    @Published var midiSources = 0
    @Published var activeNotes = 0
    @Published var padKey: Int? = nil
    @Published var learning: MIDIAction? = nil
    @Published var error: String? = nil
    /// Shown as a banner (never as an alert) so typing is not interrupted.
    @Published var saveProblem: String? = nil
    private var pendingSave: Task<Void, Never>? = nil
    @Published var audioRoute: AudioRouteInfo? = nil
    @Published var library: [SoundEntry] = []
    /// Separate object so the stage does not redraw on every note.
    let monitor = MIDIMonitor()
    @Published var detectingDrumChannel = false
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
        // Assignments from earlier versions were CC numbers on any channel.
        if session.bindings == nil {
            session.bindings = session.assignments.map { MIDIBinding(kind: "cc", channel: -1, number: $0.value, action: $0.key) }
        }
        library = scannedLibrary()
        if session.bundledCleanupDone != true {
            forgetMissingSounds()
            session.bundledCleanupDone = true
        }
        applyDefaultSounds()
        rig.onEvent = { [weak self] event in self?.handleEvent(event) }
        rig.onNotes = { [weak self] count in self?.activeNotes = count }
        rig.onError = { [weak self] message in self?.error = message }
        rig.onFxPlaying = { [weak self] playing in self?.fxPlaying = playing }
        rig.onRoute = { [weak self] route in self?.audioRoute = route }
        let audioRig = rig
        midi = MIDIInput { [weak audioRig] bytes in audioRig?.receive(bytes) }
        midi?.onCount = { [weak self] count in self?.midiSources = count }
        midiSources = midi?.sourceCount ?? 0
        applyWholeSession()
    }

    /// Sends the whole session to the audio engine (at start and after an import).
    private func applyWholeSession() {
        if let current { rig.select(current) }
        rig.setPadSound(session.padSound)
        rig.setDrumSound(session.drumSound)
        rig.setDrumVolume(session.drumVolume ?? 0.8)
        pushRouting()
        pushShifts()
        rig.setMaster(session.master)
        rig.setPadLevel(session.padVolume)
        rig.setFxLevel(session.fxVolume ?? 0.8)
        for (index, pad) in session.effectPads.enumerated() where !pad.isEmpty {
            rig.setFxPad(index, url: fxURL(pad), volume: pad.volume)
        }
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
    func save() { saveNow() }
    func saveNow() {
        pendingSave?.cancel(); pendingSave = nil
        guard let data = try? JSONEncoder().encode(session) else { return }
        do {
            try data.write(to: Self.storageURL, options: .atomic)
            if saveProblem != nil { saveProblem = nil }
        } catch {
            let ns = error as NSError
            let full = ns.domain == NSCocoaErrorDomain && ns.code == NSFileWriteOutOfSpaceError
            let message = full
                ? "El iPad no tiene espacio: tus cambios no se están guardando. Libera espacio en Ajustes > General > Almacenamiento del iPad."
                : "No se pudieron guardar los cambios: \(error.localizedDescription)"
            if saveProblem != message { saveProblem = message }
        }
    }
    /// Groups quick edits (typing a name or notes) into one write.
    func scheduleSave() {
        pendingSave?.cancel()
        pendingSave = Task { [weak self] in
            try? await Task.sleep(nanoseconds: 700_000_000)
            guard !Task.isCancelled else { return }
            self?.saveNow()
        }
    }
    var current: Song? { session.songs.first { $0.id == session.selected } }
    var currentIndex: Int? { session.songs.firstIndex { $0.id == session.selected } }

    func select(_ id: UUID) {
        guard let song = session.songs.first(where: { $0.id == id }) else { return }
        session.selected = id
        rig.select(song)
        pushShifts()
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
        defer { pushShifts() }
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
        scheduleSave()
    }
    func setMaster(_ level: Double) {
        session.master = level
        rig.setMaster(level)
        save()
    }
    // MARK: - Moving the session to another iPad

    /// A backup: the session plus the audio of the effect pads. Sounds (SF2) are
    /// not included; once imported on the other iPad they are found by file name.
    struct Backup: Codable {
        var format = "G-KEYS iPad"
        var version = 1
        var session: Session
        var effects: [String: Data]
    }

    func exportBackup() -> Data? {
        var effects: [String: Data] = [:]
        for pad in session.effectPads {
            if let url = fxURL(pad), let data = try? Data(contentsOf: url) { effects[url.lastPathComponent] = data }
        }
        return try? JSONEncoder().encode(Backup(session: session, effects: effects))
    }

    /// Replaces this iPad's songs and settings with a backup's.
    func importBackup(_ data: Data) -> Bool {
        guard let backup = try? JSONDecoder().decode(Backup.self, from: data) else {
            error = "Ese archivo no es una sesión de G-KEYS para iPad. (Las sesiones de la computadora no se pueden abrir en el iPad.)"
            return false
        }
        for (name, audio) in backup.effects {
            try? audio.write(to: Self.effectsFolder.appendingPathComponent(name), options: .atomic)
        }
        rig.panic()
        var imported = backup.session
        imported.bufferMilliseconds = session.bufferMilliseconds   // this iPad's audio setting
        imported.bundledCleanupDone = true
        if !imported.songs.contains(where: { $0.id == imported.selected }) { imported.selected = imported.songs.first?.id }
        session = imported
        library = scannedLibrary()
        save()
        applyWholeSession()
        return true
    }

    // MARK: - Sound-effect pads

    @Published var fxPlaying: Set<Int> = []

    static var effectsFolder: URL {
        let folder = FileManager.default.urls(for: .documentDirectory, in: .userDomainMask)[0].appendingPathComponent("Efectos")
        try? FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
        return folder
    }

    func fxURL(_ pad: FXPad) -> URL? { pad.file.map { Self.effectsFolder.appendingPathComponent($0) } }

    private func setPads(_ change: (inout [FXPad]) -> Void) {
        var pads = session.effectPads
        change(&pads)
        session.fxPads = pads
        save()
    }

    func setPadPanelMode(_ mode: Int) { session.padPanelMode = mode; save() }

    /// Copies a file picked in the Files app into Documents/Efectos and puts it on a pad.
    func assignFx(_ index: Int, from url: URL) {
        let scoped = url.startAccessingSecurityScopedResource()
        defer { if scoped { url.stopAccessingSecurityScopedResource() } }
        let name = url.lastPathComponent
        let target = Self.effectsFolder.appendingPathComponent(name)
        do {
            if !FileManager.default.fileExists(atPath: target.path) {
                try FileManager.default.copyItem(at: url, to: target)
            }
        } catch {
            self.error = "No se pudo copiar \(name): \(error.localizedDescription)"
            return
        }
        setPads { $0[index] = FXPad(file: name, name: url.deletingPathExtension().lastPathComponent,
                                    loops: $0[index].loops, volume: $0[index].volume) }
        rig.setFxPad(index, url: target, volume: session.effectPads[index].volume)
    }

    func clearFx(_ index: Int) {
        rig.stopFx(index, fade: 0.2)
        setPads { $0[index] = FXPad() }
        rig.setFxPad(index, url: nil, volume: 0.8)
    }

    func setFxLoops(_ index: Int, _ loops: Bool) {
        if !loops { rig.stopFx(index, fade: 0.6) }
        setPads { $0[index].loops = loops }
    }

    func setFxPadVolume(_ index: Int, _ volume: Double) {
        setPads { $0[index].volume = volume }
        rig.setFxPadVolume(index, volume)
    }

    func setFxLevel(_ level: Double) {
        session.fxVolume = level
        rig.setFxLevel(level)
        scheduleSave()
    }

    /// One tap plays a one-shot from the start; a looping pad starts, or fades out if playing.
    func triggerFx(_ index: Int) {
        let pad = session.effectPads[index]
        guard !pad.isEmpty else { return }
        if pad.loops && fxPlaying.contains(index) { rig.stopFx(index, fade: 1.5) }
        else { rig.playFx(index, loops: pad.loops) }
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
    /// Sounds whose file is no longer on the iPad (for example sounds that
    /// earlier versions included) are cleared so the channel shows "Sin sonido".
    private func forgetMissingSounds() {
        func exists(_ ref: SoundRef?) -> Bool { ref.map { SoundLibrary.url(for: $0) != nil } ?? true }
        var changed = false
        for s in session.songs.indices {
            for i in 0..<8 where !exists(session.songs[s].layers[i].sound) {
                var layer = session.songs[s].layers[i]
                layer.sound = nil
                session.songs[s].setLayer(layer, at: i)
                changed = true
            }
        }
        if !exists(session.padSound) { session.padSound = nil; changed = true }
        if !exists(session.drumSound) { session.drumSound = nil; changed = true }
        if changed { save() }
    }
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

    func rescanLibrary() { library = scannedLibrary() }
    private func scannedLibrary() -> [SoundEntry] {
        let chosen = session.soundCategories ?? [:]
        return SoundLibrary.scan(hidden: Set(session.hiddenSounds ?? [])).map { entry in
            var entry = entry
            if let category = chosen[entry.ref.key] { entry.category = category }
            return entry
        }
    }
    /// Moves a sound to another category; nil goes back to the one G-KEYS guessed.
    func setCategory(_ ref: SoundRef, _ category: String?) {
        var chosen = session.soundCategories ?? [:]
        chosen[ref.key] = category
        session.soundCategories = chosen
        library = library.map { entry in
            guard entry.ref.key == ref.key else { return entry }
            var entry = entry
            entry.category = category ?? entry.detected
            return entry
        }
        save()
    }

    func importSounds(_ urls: [URL]) -> (copied: Int, duplicates: Int) {
        let result = SoundLibrary.importFiles(urls, existing: library)
        rescanLibrary()
        return result
    }

    /// Removes a sound file from the library: imported files are deleted, the ones
    /// included in the app are hidden. Channels that used it get one of your other sounds.
    func deleteSound(_ entry: SoundEntry) {
        let file = entry.ref.file
        if entry.imported {
            SoundLibrary.deleteImported(file)
        } else {
            var hidden = session.hiddenSounds ?? []
            if !hidden.contains(file) { hidden.append(file) }
            session.hiddenSounds = hidden
        }
        rescanLibrary()
        for s in session.songs.indices {
            var song = session.songs[s]
            for i in 0..<8 where song.layers[i].sound?.file == file {
                var layer = song.layers[i]
                layer.sound = nil
                song.setLayer(layer, at: i)
            }
            session.songs[s] = song
        }
        if session.padSound?.file == file { session.padSound = nil }
        if session.drumSound?.file == file { session.drumSound = nil; rig.setDrumSound(nil) }
        applyDefaultSounds()
        save()
        applyWholeSession()
    }

    /// Sends the whole session to the audio engine (at start and after an import).
    private func applyWholeSession() {
        if let current { rig.select(current) }
        rig.setPadSound(session.padSound)
        pushShifts()
    }

    func soundOctave(_ ref: SoundRef?) -> Int {
        guard let ref else { return 0 }
        return session.soundOctaves?[ref.key] ?? 0
    }

    /// Corrects a sound that plays too low or too high, everywhere it is used.
    func shiftSoundOctave(_ ref: SoundRef, by delta: Int?) {
        var octaves = session.soundOctaves ?? [:]
        let value = delta.map { min(4, max(-4, (octaves[ref.key] ?? 0) + $0)) } ?? 0
        octaves[ref.key] = value == 0 ? nil : value
        session.soundOctaves = octaves
        save()
        pushShifts()
    }

    private func pushShifts() {
        let layers = (0..<8).map { soundOctave(current?.layers[$0].sound) }
        rig.setSoundShifts(layers: layers, pad: soundOctave(session.padSound), drum: soundOctave(session.drumSound))
    }

    /// index 0-7: a channel; 8: the tonic pad; 9: percussion pads.
    func setSound(_ ref: SoundRef, at index: Int) {
        if index == 8 || index == 9 {
            if index == 8 { session.padSound = ref; rig.setPadSound(ref) }
            else { session.drumSound = ref; rig.setDrumSound(ref) }
            save()
            pushShifts()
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

    /// Makes the current song sound in `key` (0 = C), using the shortest transposition.
    func transposeTo(_ key: Int) {
        guard var song = current else { return }
        var delta = ((key - song.key) % 12 + 12) % 12
        if delta > 6 { delta -= 12 }
        song.transpose = delta
        update(song)
    }

    func shiftTranspose(_ delta: Int) {
        guard var song = current else { return }
        song.transpose = min(12, max(-12, song.transposeShift + delta))
        update(song)
    }

    // MARK: MIDI

    var bindings: [MIDIBinding] { session.bindings ?? [] }

    func bindings(for action: MIDIAction) -> [MIDIBinding] { bindings.filter { $0.action == action } }

    func beginLearning(_ action: MIDIAction) {
        detectingDrumChannel = false
        learning = action
        pushRouting()
    }

    func cancelLearning() {
        learning = nil
        detectingDrumChannel = false
        pushRouting()
    }

    func removeBinding(_ binding: MIDIBinding) {
        session.bindings = bindings.filter { $0 != binding }
        save()
        pushRouting()
    }

    func detectDrumChannel() {
        learning = nil
        detectingDrumChannel = true
        pushRouting()
    }

    func setKeyboardChannel(_ channel: Int?) {
        session.keyboardChannel = channel
        save()
        pushRouting()
    }

    func setDrumChannel(_ channel: Int) {
        session.drumChannel = channel
        save()
        pushRouting()
    }

    func setDrumVolume(_ value: Double) {
        session.drumVolume = value
        rig.setDrumVolume(value)
        save()
    }

    private func pushRouting() {
        var notes = Set<Int>()
        for b in bindings where b.kind == "note" { notes.insert((b.channel < 0 ? 16 : b.channel) * 128 + b.number) }
        rig.setRouting(boundNotes: notes, learning: learning != nil || detectingDrumChannel,
                       keyboardChannel: session.keyboardChannel, drumChannel: session.percussionChannel)
    }

    private func handleEvent(_ event: MIDIEventInfo) {
        monitor.last = event
        if detectingDrumChannel {
            guard event.kind == "note", event.value > 0 else { return }
            detectingDrumChannel = false
            setDrumChannel(event.channel)
            return
        }
        if let learning {
            // Notes are learned on press; knobs and buttons on any movement.
            if event.kind == "note" && event.value == 0 { return }
            var list = bindings.filter { !$0.matches(kind: event.kind, channel: event.channel, number: event.number) }
            if learning != .ignore { list.removeAll { $0.action == learning } }
            list.append(MIDIBinding(kind: event.kind, channel: event.channel, number: event.number, action: learning))
            session.bindings = list
            self.learning = nil
            save()
            pushRouting()
            return
        }
        guard let binding = bindings.first(where: { $0.matches(kind: event.kind, channel: event.channel, number: event.number) })
        else { return }
        let action = binding.action
        let amount = Double(event.value) / 127.0
        if action.isContinuous {
            switch action {
            case .master: setMaster(amount)
            case .padVolume: setPadVolume(amount * 0.6)
            case .fxVolume: setFxLevel(amount)
            case .reverb: setReverb(amount)
            case .brightness: setCutoff(500 + amount * 17_500)
            default:
                guard var song = current, let index = action.layerIndex else { return }
                var layer = song.layers[index]
                layer.volume = amount
                song.setLayer(layer, at: index)
                update(song)
            }
            return
        }
        // Buttons act once per press; a note's release or a CC below 64 frees the button.
        let key = (event.kind == "note" ? 10_000 : 0) + event.channel * 128 + event.number
        guard event.value >= 64 || (event.kind == "note" && event.value > 0) else { buttonHeld.remove(key); return }
        guard !buttonHeld.contains(key) else { return }
        buttonHeld.insert(key)
        if event.kind == "note" { buttonHeld.remove(key) } // note-off arrives separately
        switch action {
        case .nextSong: step(1)
        case .previousSong: step(-1)
        case .padToggle: togglePad(current?.key ?? 0)
        case .octaveDown: shiftOctave(-1)
        case .octaveUp: shiftOctave(1)
        case .transposeDown: shiftTranspose(-1)
        case .transposeUp: shiftTranspose(1)
        case .panic: panic()
        case .rotatorSpeed:
            // Every Rotator in the song switches between slow and fast together.
            guard var song = current else { return }
            let fast = song.layers.contains { $0.fx.contains { $0.type == .rotator && $0.value(.a) >= 0.5 } }
            for index in song.layers.indices {
                var layer = song.layers[index]
                var slots = layer.fx
                guard slots.contains(where: { $0.type == .rotator }) else { continue }
                for s in slots.indices where slots[s].type == .rotator { slots[s].a = fast ? 0 : 1 }
                layer.effects = slots
                song.setLayer(layer, at: index)
            }
            update(song)
        default:
            if let index = action.fxIndex { triggerFx(index); return }
            if let index = action.muteIndex, var song = current {
                var layer = song.layers[index]
                layer.muted = !layer.isMuted
                song.setLayer(layer, at: index)
                update(song)
            }
        }
    }
}

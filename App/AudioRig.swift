import AVFoundation
import CoreMIDI
import Foundation

struct AudioRouteInfo {
    var output: String
    var inputs: String
    var channels: Int
    var sampleRate: Int
    var bufferMs: Int
    var usb: Bool
}

/// All instrument and MIDI state is confined to the audio control queue.
final class AudioRig {
    private lazy var engine = AVAudioEngine()
    private lazy var banks = (0..<2).map { _ in (0..<8).map { _ in AVAudioUnitSampler() } }
    private lazy var mixers = (0..<2).map { _ in AVAudioMixerNode() }
    private lazy var instrumentMix = AVAudioMixerNode()
    private lazy var filter = AVAudioUnitEQ(numberOfBands: 1)
    private lazy var reverb = AVAudioUnitReverb()
    private lazy var drone = AVAudioUnitSampler()
    private lazy var droneMix = AVAudioMixerNode()
    private lazy var drums = AVAudioUnitSampler()
    private lazy var drumMix = AVAudioMixerNode()
    private let queue = DispatchQueue(label: "app.gkeys.audio", qos: .userInteractive)
    private let soundbank = AudioRig.findSoundbank()

    /// Finds GKeys.sf2 in the app bundle (Xcode) or in a nested resource
    /// bundle (Swift Playgrounds / Swift package builds).
    private static func findSoundbank() -> URL? {
        if let url = Bundle.main.url(forResource: "GKeys", withExtension: "sf2") { return url }
        for bundle in Bundle.allBundles + Bundle.allFrameworks {
            if let url = bundle.url(forResource: "GKeys", withExtension: "sf2") { return url }
        }
        let items = (try? FileManager.default.contentsOfDirectory(
            at: Bundle.main.bundleURL, includingPropertiesForKeys: nil)) ?? []
        for item in items where item.pathExtension == "bundle" {
            if let url = Bundle(url: item)?.url(forResource: "GKeys", withExtension: "sf2") { return url }
        }
        return nil
    }
    private var currentBank = 0
    private var song: Song?
    private var droneKey: Int?
    private var noteShift = [Int](repeating: 0, count: 128)
    private var fading = false
    private var pendingSong: Song?
    private var masterVolume = 0.8
    private var padLevel = 0.18
    private var noteCount = 0
    var onEvent: ((MIDIEventInfo) -> Void)?
    // Routing, changed only on the audio queue.
    private var boundNotes = Set<Int>()       // channel * 128 + note; channel 16 = any
    private var learning = false
    private var keyboardChannel: Int? = nil
    private var drumChannel = 9
    private var drumsLoaded = false
    private var soundShifts = [Int](repeating: 0, count: 8)
    private var padShift = 0
    private var drumShift = 0
    var onNotes: ((Int) -> Void)?
    var onError: ((String) -> Void)?
    var onRoute: ((AudioRouteInfo) -> Void)?

    init() {
        // Keep the Swift Playground UI responsive while the audio units initialize.
        queue.async { [weak self] in self?.configure() }
    }

    private func configure() {
        do {
            let session = AVAudioSession.sharedInstance()
            try session.setCategory(.playback, mode: .default)
            try session.setPreferredSampleRate(48_000)
            try session.setPreferredIOBufferDuration(0.005)
            try session.setActive(true)
            engine.attach(instrumentMix)
            engine.attach(filter)
            engine.attach(reverb)
            filter.bands[0].filterType = .lowPass
            filter.bands[0].frequency = 18_000
            filter.bands[0].bypass = false
            reverb.loadFactoryPreset(.mediumHall)
            reverb.wetDryMix = 12
            for i in 0..<2 {
                engine.attach(mixers[i])
                for sampler in banks[i] {
                    engine.attach(sampler)
                    engine.connect(sampler, to: mixers[i], format: nil)
                }
                engine.connect(mixers[i], to: instrumentMix, format: nil)
                mixers[i].outputVolume = 0
            }
            engine.connect(instrumentMix, to: filter, format: nil)
            engine.connect(filter, to: reverb, format: nil)
            engine.connect(reverb, to: engine.mainMixerNode, format: nil)
            engine.attach(drums)
            engine.attach(drumMix)
            engine.connect(drums, to: drumMix, format: nil)
            engine.connect(drumMix, to: instrumentMix, format: nil)
            drumMix.outputVolume = 0.8
            engine.attach(drone)
            engine.attach(droneMix)
            engine.connect(drone, to: droneMix, format: nil)
            engine.connect(droneMix, to: engine.mainMixerNode, format: nil)
            if let soundbank {
                try drone.loadSoundBankInstrument(at: soundbank, program: 2, bankMSB: 0x79, bankLSB: 0)
            }
            droneMix.outputVolume = Float(padLevel)
            engine.mainMixerNode.outputVolume = Float(masterVolume)
            try engine.start()
        } catch {
            DispatchQueue.main.async { [weak self] in self?.onError?("Audio: \(error.localizedDescription)") }
        }
        NotificationCenter.default.addObserver(self, selector: #selector(restartAudio),
                                               name: AVAudioSession.interruptionNotification, object: nil)
        NotificationCenter.default.addObserver(self, selector: #selector(restartAudio),
                                               name: .AVAudioEngineConfigurationChange, object: engine)
        NotificationCenter.default.addObserver(self, selector: #selector(audioRouteChanged),
                                               name: AVAudioSession.routeChangeNotification, object: nil)
    }

    @objc private func restartAudio() {
        queue.async { [weak self] in
            guard let self, !self.engine.isRunning else { return }
            do {
                try AVAudioSession.sharedInstance().setActive(true)
                try self.engine.start()
                self.publishRoute()
            } catch {
                DispatchQueue.main.async { self.onError?("Reconecta la salida de audio: \(error.localizedDescription)") }
            }
        }
    }

    @objc private func audioRouteChanged() {
        queue.async { [weak self] in
            guard let self else { return }
            if !self.engine.isRunning { self.restartAudio() }
            self.publishRoute()
        }
    }

    func refreshRoute() { queue.async { [weak self] in self?.publishRoute() } }

    private func publishRoute() {
        let session = AVAudioSession.sharedInstance()
        let outputs = session.currentRoute.outputs
        let info = AudioRouteInfo(
            output: outputs.map(\.portName).joined(separator: " + ").isEmpty ? "Sin salida" : outputs.map(\.portName).joined(separator: " + "),
            inputs: session.currentRoute.inputs.map(\.portName).joined(separator: " + "),
            channels: session.outputNumberOfChannels,
            sampleRate: Int(session.sampleRate),
            bufferMs: Int((session.ioBufferDuration * 1000).rounded()),
            usb: outputs.contains { $0.portType == .usbAudio }
        )
        DispatchQueue.main.async { [weak self] in self?.onRoute?(info) }
    }

    func setBuffer(milliseconds: Int) {
        queue.async { [weak self] in
            do {
                try AVAudioSession.sharedInstance().setPreferredIOBufferDuration(Double(milliseconds) / 1000)
                self?.publishRoute()
            } catch {
                DispatchQueue.main.async { [weak self] in self?.onError?("No se pudo ajustar el búfer: \(error.localizedDescription)") }
            }
        }
    }

    func testOutput() {
        queue.async { [weak self] in
            guard let self else { return }
            let sampler = banks[currentBank][0]
            sampler.startNote(60, withVelocity: 90, onChannel: 0)
            queue.asyncAfter(deadline: .now() + 0.5) { sampler.stopNote(60, onChannel: 0) }
        }
    }
    func previewNote(_ note: UInt8) {
        receive([0x90, note, 95])
        queue.asyncAfter(deadline: .now() + 0.45) { [weak self] in self?.parse([0x80, note, 0]) }
    }

    func select(_ newSong: Song) {
        queue.async { [weak self] in self?.load(newSong) }
    }

    private func load(_ newSong: Song) {
        guard !fading else { pendingSong = newSong; return }
        guard soundbank != nil else {
            DispatchQueue.main.async { [weak self] in self?.onError?("No se encontró el banco de sonidos.") }
            return
        }
        let next = 1 - currentBank
        let layers = newSong.layers
        do {
            for index in 0..<8 {
                try loadSampler(banks[next][index], layers[index].sound, fallbackProgram: UInt8(layers[index].instrument.rawValue))
                banks[next][index].volume = layers[index].isMuted ? 0 : Float(layers[index].volume)
            }
        } catch {
            DispatchQueue.main.async { [weak self] in self?.onError?("No se pudo cargar el sonido: \(error.localizedDescription)") }
            return
        }
        let old = currentBank
        let hadSong = song != nil
        song = newSong
        currentBank = next
        if !hadSong {
            mixers[next].outputVolume = 1
            return
        }
        fading = true
        let steps = 20
        for n in 1...steps {
            queue.asyncAfter(deadline: .now() + Double(n) * 0.025) { [weak self] in
                guard let self else { return }
                self.mixers[next].outputVolume = Float(n) / Float(steps)
                self.mixers[old].outputVolume = 1 - Float(n) / Float(steps)
                if n == steps {
                    for sampler in self.banks[old] {
                        for channel in UInt8(0)...UInt8(15) {
                            sampler.sendController(123, withValue: 0, onChannel: channel)
                        }
                    }
                    self.fading = false
                    if let pending = self.pendingSong {
                        self.pendingSong = nil
                        self.load(pending)
                    }
                }
            }
        }
    }

    func setMaster(_ value: Double) {
        queue.async { [weak self] in
            self?.masterVolume = value
            self?.engine.mainMixerNode.outputVolume = Float(value)
        }
    }
    func setPadLevel(_ value: Double) {
        queue.async { [weak self] in
            self?.padLevel = value
            self?.droneMix.outputVolume = Float(value)
        }
    }
    func setLayer(_ index: Int, volume: Double) {
        queue.async { [weak self] in
            guard let self, (0..<8).contains(index) else { return }
            self.banks[self.currentBank][index].volume = Float(volume)
        }
    }
    func setReverb(_ value: Double) {
        queue.async { [weak self] in self?.reverb.wetDryMix = Float(max(0, min(100, value * 100))) }
    }
    func setCutoff(_ value: Double) {
        queue.async { [weak self] in self?.filter.bands[0].frequency = Float(max(500, min(18_000, value))) }
    }
    func updatePlayingSong(_ updated: Song) {
        queue.async { [weak self] in
            guard self?.song?.id == updated.id else { return }
            self?.song = updated
        }
    }
    /// Loads the tonic pad's sound; a pad that is sounding keeps playing on the new sound.
    func setPadSound(_ ref: SoundRef?) {
        queue.async { [weak self] in
            guard let self else { return }
            do {
                try self.loadSampler(self.drone, ref, fallbackProgram: 2)
                if let key = self.droneKey {
                    for (offset, velocity) in [(0, UInt8(82)), (7, UInt8(40)), (12, UInt8(53))] {
                        self.drone.startNote(self.clampNote(key + offset + self.padShift * 12), withVelocity: velocity, onChannel: 0)
                    }
                }
            } catch {
                DispatchQueue.main.async { [weak self] in self?.onError?("No se pudo cargar el sonido del pad: \(error.localizedDescription)") }
            }
        }
    }

    func setDrone(_ key: Int?) {
        queue.async { [weak self] in
            guard let self else { return }
            if let prior = self.droneKey {
                // Stop every octave the pad could have used, in case its shift changed.
                for shift in -4...4 { for offset in [0, 7, 12] { self.drone.stopNote(self.clampNote(prior + offset + shift * 12), onChannel: 0) } }
            }
            self.droneKey = key
            if let key {
                for (offset, velocity) in [(0, UInt8(82)), (7, UInt8(40)), (12, UInt8(53))] {
                    self.drone.startNote(self.clampNote(key + offset + self.padShift * 12), withVelocity: velocity, onChannel: 0)
                }
            }
        }
    }

    private func clampNote(_ value: Int) -> UInt8 { UInt8(min(127, max(0, value))) }

    private func loadSampler(_ sampler: AVAudioUnitSampler, _ ref: SoundRef?, fallbackProgram: UInt8) throws {
        if let ref, let url = SoundLibrary.url(for: ref) {
            // SF2 percussion kits live in bank 128.
            let percussion = ref.bank >= 128
            try sampler.loadSoundBankInstrument(at: url, program: UInt8(clamping: ref.program),
                                                bankMSB: percussion ? 0x78 : 0x79,
                                                bankLSB: percussion ? 0 : UInt8(clamping: ref.bank))
        } else if let soundbank {
            try sampler.loadSoundBankInstrument(at: soundbank, program: fallbackProgram, bankMSB: 0x79, bankLSB: 0)
        }
    }

    /// Which notes are taken by MIDI assignments, and how channels are used.
    func setRouting(boundNotes: Set<Int>, learning: Bool, keyboardChannel: Int?, drumChannel: Int) {
        queue.async { [weak self] in
            self?.boundNotes = boundNotes
            self?.learning = learning
            self?.keyboardChannel = keyboardChannel
            self?.drumChannel = drumChannel
        }
    }

    /// Octave corrections per sound (some SF2 files are mapped too low or too high).
    func setSoundShifts(layers: [Int], pad: Int, drum: Int) {
        queue.async { [weak self] in
            guard let self else { return }
            let padChanged = pad != self.padShift
            self.soundShifts = layers
            self.drumShift = drum
            if padChanged, let key = self.droneKey {
                for offset in [0, 7, 12] { self.drone.stopNote(self.clampNote(key + offset + self.padShift * 12), onChannel: 0) }
                self.padShift = pad
                for (offset, velocity) in [(0, UInt8(82)), (7, UInt8(40)), (12, UInt8(53))] {
                    self.drone.startNote(self.clampNote(key + offset + pad * 12), withVelocity: velocity, onChannel: 0)
                }
            } else {
                self.padShift = pad
            }
        }
    }

    func setDrumSound(_ ref: SoundRef?) {
        queue.async { [weak self] in
            guard let self else { return }
            guard let ref else { self.drumsLoaded = false; return }
            do {
                try self.loadSampler(self.drums, ref, fallbackProgram: 0)
                self.drumsLoaded = true
            } catch {
                self.drumsLoaded = false
                DispatchQueue.main.async { [weak self] in self?.onError?("No se pudo cargar la percusión: \(error.localizedDescription)") }
            }
        }
    }

    func setDrumVolume(_ value: Double) {
        queue.async { [weak self] in self?.drumMix.outputVolume = Float(value) }
    }

    func panic() {
        queue.async { [weak self] in
            guard let self else { return }
            for bank in banks {
                for sampler in bank {
                    for channel in UInt8(0)...UInt8(15) {
                        sampler.sendController(64, withValue: 0, onChannel: channel)
                        sampler.sendController(120, withValue: 0, onChannel: channel)
                    }
                }
            }
            for channel in UInt8(0)...UInt8(15) { drums.sendController(120, withValue: 0, onChannel: channel) }
            for offset in [0, 7, 12] {
                if let key = droneKey { drone.stopNote(clampNote(key + offset + padShift * 12), onChannel: 0) }
            }
            droneKey = nil
            noteCount = 0
            DispatchQueue.main.async { [weak self] in self?.onNotes?(0) }
        }
    }

    func receive(_ bytes: [UInt8]) {
        queue.async { [weak self] in self?.parse(bytes) }
    }
    private func parse(_ bytes: [UInt8]) {
        var index = 0
        var status: UInt8 = 0
        while index < bytes.count {
            let byte = bytes[index]
            if byte >= 0xF8 { index += 1; continue }
            if byte >= 0xF0 { status = 0; index += 1; continue }
            if byte & 0x80 != 0 { status = byte; index += 1 }
            if status == 0 { index += 1; continue }
            let kind = status & 0xF0
            let count = kind == 0xC0 || kind == 0xD0 ? 1 : 2
            guard index + count <= bytes.count else { return }
            let a = bytes[index]
            let b = count == 2 ? bytes[index + 1] : 0
            if a & 0x80 != 0 || (count == 2 && b & 0x80 != 0) { index += 1; continue }
            index += count
            let channel = status & 0x0F
            switch kind {
            case 0x90 where b > 0:
                let ch = Int(channel), note = Int(a)
                if learning || boundNotes.contains(ch * 128 + note) || boundNotes.contains(16 * 128 + note) {
                    let event = MIDIEventInfo(kind: "note", channel: ch, number: note, value: Int(b))
                    DispatchQueue.main.async { [weak self] in self?.onEvent?(event) }
                    break
                }
                if ch == drumChannel {
                    // Percussion pads never play the piano.
                    if drumsLoaded { drums.startNote(clampNote(note + drumShift * 12), withVelocity: b, onChannel: 0) }
                    let event = MIDIEventInfo(kind: "note", channel: ch, number: note, value: Int(b))
                    DispatchQueue.main.async { [weak self] in self?.onEvent?(event) }
                    break
                }
                if let keyboardChannel, keyboardChannel != ch { break }
                guard let song else { break }
                noteShift[note] = song.noteShift
                for (i, layer) in song.layers.enumerated()
                    where !layer.isMuted && layer.volume > 0 && note >= layer.lowKey && note <= layer.highKey {
                    let played = note + song.noteShift + layer.transpose + soundShifts[i] * 12
                    if (0...127).contains(played) {
                        banks[currentBank][i].startNote(UInt8(played), withVelocity: b, onChannel: channel)
                    }
                }
                noteCount += 1
                DispatchQueue.main.async { [weak self] in self?.onNotes?(self?.noteCount ?? 0) }
                let event = MIDIEventInfo(kind: "note", channel: ch, number: note, value: Int(b))
                DispatchQueue.main.async { [weak self] in self?.onEvent?(event) }
            case 0x80, 0x90:
                let ch = Int(channel), note = Int(a)
                if learning || boundNotes.contains(ch * 128 + note) || boundNotes.contains(16 * 128 + note) {
                    let event = MIDIEventInfo(kind: "note", channel: ch, number: note, value: 0)
                    DispatchQueue.main.async { [weak self] in self?.onEvent?(event) }
                    break
                }
                if ch == drumChannel {
                    if drumsLoaded { drums.stopNote(clampNote(note + drumShift * 12), onChannel: 0) }
                    break
                }
                if let song {
                    for (i, layer) in song.layers.enumerated() {
                        let played = note + noteShift[note] + layer.transpose + soundShifts[i] * 12
                        if (0...127).contains(played) {
                            for bank in banks { bank[i].stopNote(UInt8(played), onChannel: channel) }
                        }
                    }
                }
                noteCount = max(0, noteCount - 1)
                DispatchQueue.main.async { [weak self] in self?.onNotes?(self?.noteCount ?? 0) }
            case 0xB0:
                if a == 64 {
                    for bank in banks { for sampler in bank { sampler.sendController(a, withValue: b, onChannel: channel) } }
                } else if a != 0 && a != 32 && a != 120 && a != 123 {
                    let event = MIDIEventInfo(kind: "cc", channel: Int(channel), number: Int(a), value: Int(b))
                    DispatchQueue.main.async { [weak self] in self?.onEvent?(event) }
                }
            case 0xE0:
                let bend = UInt16(a) | UInt16(b) << 7
                for sampler in banks[currentBank] { sampler.sendPitchBend(bend, onChannel: channel) }
            default: break  // Program changes never alter a live patch accidentally.
            }
        }
    }
}

final class MIDIInput {
    private var client = MIDIClientRef()
    private var port = MIDIPortRef()
    private var destination = MIDIEndpointRef()
    private var connected = Set<MIDIEndpointRef>()
    var sourceCount: Int { connected.count }
    private let receive: ([UInt8]) -> Void
    var onCount: ((Int) -> Void)?

    init(receive: @escaping ([UInt8]) -> Void) {
        self.receive = receive
        guard MIDIClientCreateWithBlock("G-KEYS" as CFString, &client, { [weak self] _ in
            self?.refresh()
        }) == noErr else { return }
        guard MIDIInputPortCreateWithBlock(client, "Entradas" as CFString, &port, { [weak self] list, _ in
            self?.accept(list)
        }) == noErr else { return }
        _ = MIDIDestinationCreateWithBlock(client, "G-KEYS In" as CFString, &destination, { [weak self] list, _ in
            self?.accept(list)
        })
        refresh()
    }
    private func accept(_ list: UnsafePointer<MIDIPacketList>) {
        let offset = MemoryLayout<MIDIPacketList>.offset(of: \.packet) ?? 8
        var packet = UnsafeRawPointer(list).advanced(by: offset)
            .assumingMemoryBound(to: MIDIPacket.self)
        for _ in 0..<Int(list.pointee.numPackets) {
            let data = withUnsafeBytes(of: packet.pointee.data) { Array($0.prefix(Int(packet.pointee.length))) }
            receive(data)
            packet = UnsafeRawPointer(MIDIPacketNext(packet)).assumingMemoryBound(to: MIDIPacket.self)
        }
    }
    private func refresh() {
        guard port != 0 else { return }
        for i in 0..<MIDIGetNumberOfSources() {
            let source = MIDIGetSource(i)
            if source != 0 && !connected.contains(source) {
                if MIDIPortConnectSource(port, source, nil) == noErr { connected.insert(source) }
            }
        }
        let count = connected.count
        DispatchQueue.main.async { [weak self] in self?.onCount?(count) }
    }
    deinit {
        if destination != 0 { MIDIEndpointDispose(destination) }
        if port != 0 { MIDIPortDispose(port) }
        if client != 0 { MIDIClientDispose(client) }
    }
}

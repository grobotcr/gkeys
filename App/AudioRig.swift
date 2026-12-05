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
    /// Two pad voices so a new key fades in while the previous one fades out.
    private lazy var drones = [AVAudioUnitSampler(), AVAudioUnitSampler()]
    private lazy var droneGains = [AVAudioMixerNode(), AVAudioMixerNode()]
    private var droneVoiceKey: [Int?] = [nil, nil]   // note played by each voice (key + pad shift)
    private var droneFades: [DispatchSourceTimer?] = [nil, nil]
    private var droneVoice = 0
    private static let padFadeIn = 1.4, padFadeOut = 2.6
    private lazy var droneMix = AVAudioMixerNode()
    private lazy var drums = AVAudioUnitSampler()
    private lazy var drumMix = AVAudioMixerNode()
    private let queue = DispatchQueue(label: "app.gkeys.audio", qos: .userInteractive)
    /// Which channels have a sound loaded; channels without one stay silent.
    private var hasSound = [[Bool]](repeating: [Bool](repeating: false, count: 8), count: 2)
    private var padLoaded = false

    private var currentBank = 0
    private var song: Song?
    private var droneKey: Int?
    private var noteShift = [Int](repeating: 0, count: 128)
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
    // Effects per channel and bank, and the MIDI effects' state.
    private var chains: [[EffectChain]] = []
    private var sounding = [[Int: [Int]]](repeating: [:], count: 8)   // input note → played notes
    private var arpHeld = [[Int]](repeating: [], count: 8)             // notes held, in press order
    private var arpInput = [[Int: Int]](repeating: [:], count: 8)      // input note → held note
    private var arpPlaying = [Int?](repeating: nil, count: 8)
    private var arpStep = [Int](repeating: 0, count: 8)
    private var arpVelocity = [UInt8](repeating: 90, count: 8)
    private var arpTimer: DispatchSourceTimer?
    private var arpBPM = 0
    // Sound-effect pads.
    private lazy var fxPlayers = (0..<12).map { _ in AVAudioPlayerNode() }
    private lazy var fxGains = (0..<12).map { _ in AVAudioMixerNode() }
    private lazy var fxMix = AVAudioMixerNode()
    private var fxBuffers = [AVAudioPCMBuffer?](repeating: nil, count: 12)
    private var fxFades = [DispatchSourceTimer?](repeating: nil, count: 12)
    private var fxVolumes = [Float](repeating: 0.8, count: 12)
    private var fxPlaying: Set<Int> = []
    private var fxTokens = [Int](repeating: 0, count: 12)
    var onFxPlaying: ((Set<Int>) -> Void)?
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
                chains.append(banks[i].map { EffectChain(sampler: $0, destination: mixers[i], engine: engine) })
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
            engine.attach(droneMix)
            for (sampler, gain) in zip(drones, droneGains) {
                engine.attach(sampler)
                engine.attach(gain)
                engine.connect(sampler, to: gain, format: nil)
                engine.connect(gain, to: droneMix, format: nil)
                gain.outputVolume = 0
            }
            engine.connect(droneMix, to: engine.mainMixerNode, format: nil)
            engine.attach(fxMix)
            for (player, gain) in zip(fxPlayers, fxGains) {
                engine.attach(player)
                engine.attach(gain)
                engine.connect(player, to: gain, format: nil)
                engine.connect(gain, to: fxMix, format: nil)
            }
            engine.connect(fxMix, to: engine.mainMixerNode, format: nil)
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
        let next = 1 - currentBank
        let layers = newSong.layers
        do {
            for index in 0..<8 {
                hasSound[next][index] = try loadSampler(banks[next][index], layers[index].sound)
                banks[next][index].volume = layers[index].isMuted ? 0 : Float(layers[index].volume)
            }
        } catch {
            DispatchQueue.main.async { [weak self] in self?.onError?("No se pudo cargar el sonido: \(error.localizedDescription)") }
            return
        }
        applyEffects(bank: next, song: newSong)
        stopMidiEffects()
        song = newSong
        currentBank = next
        // No crossfade: keys still held on the previous song keep sounding (with its
        // effects) until they are released, and their tails ring out naturally.
        // New notes go to the new song. Note-offs and the pedal reach both banks.
        mixers[next].outputVolume = 1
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
            guard let self, self.song?.id == updated.id else { return }
            self.song = updated
            self.applyEffects(bank: self.currentBank, song: updated)
            if self.arpTimer != nil && self.arpBPM != updated.bpm { self.startArpTimer() }
        }
    }
    /// Loads the tonic pad's sound; a pad that is sounding keeps playing on the new sound.
    func setPadSound(_ ref: SoundRef?) {
        queue.async { [weak self] in
            guard let self else { return }
            do {
                var loaded = false
                for sampler in self.drones { loaded = try self.loadSampler(sampler, ref) }
                self.padLoaded = loaded
                if let key = self.droneKey {
                    let voice = self.droneVoice
                    self.stopVoice(voice)
                    self.startVoice(voice, key: key, fade: false)
                }
            } catch {
                DispatchQueue.main.async { [weak self] in self?.onError?("No se pudo cargar el sonido del pad: \(error.localizedDescription)") }
            }
        }
    }

    func setDrone(_ key: Int?) {
        queue.async { [weak self] in
            guard let self, key != self.droneKey else { return }
            // The sounding key fades out while the new one fades in on the other voice.
            if self.droneKey != nil { self.fadeOutVoice(self.droneVoice) }
            self.droneKey = key
            if let key {
                self.droneVoice = 1 - self.droneVoice
                self.stopVoice(self.droneVoice)
                self.startVoice(self.droneVoice, key: key, fade: true)
            }
        }
    }

    private func clampNote(_ value: Int) -> UInt8 { UInt8(min(127, max(0, value))) }

    // MARK: - Sound-effect pads

    /// Loads a pad's audio file (nil empties the pad). Reading happens on the audio queue.
    func setFxPad(_ index: Int, url: URL?, volume: Double) {
        queue.async { [weak self] in
            guard let self else { return }
            self.fxVolumes[index] = Float(volume)
            self.stopFxNow(index)
            self.fxBuffers[index] = nil
            guard let url else { return }
            do {
                let file = try AVAudioFile(forReading: url)
                guard let buffer = AVAudioPCMBuffer(pcmFormat: file.processingFormat,
                                                    frameCapacity: AVAudioFrameCount(file.length)) else { return }
                try file.read(into: buffer)
                // The player plays the file's own format; its mixer converts the rate.
                self.engine.disconnectNodeOutput(self.fxPlayers[index])
                self.engine.connect(self.fxPlayers[index], to: self.fxGains[index], format: buffer.format)
                self.fxBuffers[index] = buffer
            } catch {
                DispatchQueue.main.async { self.onError?("No se pudo abrir \(url.lastPathComponent): \(error.localizedDescription)") }
            }
        }
    }

    func setFxPadVolume(_ index: Int, _ volume: Double) {
        queue.async { [weak self] in
            guard let self else { return }
            self.fxVolumes[index] = Float(volume)
            if self.fxFades[index] == nil { self.fxGains[index].outputVolume = Float(volume) }
        }
    }

    func setFxLevel(_ value: Double) {
        queue.async { [weak self] in self?.fxMix.outputVolume = Float(value) }
    }

    func playFx(_ index: Int, loops: Bool) {
        queue.async { [weak self] in
            guard let self, let buffer = self.fxBuffers[index] else { return }
            if !self.engine.isRunning { try? self.engine.start() }
            self.fxFades[index]?.cancel()
            self.fxFades[index] = nil
            let player = self.fxPlayers[index]
            player.stop()
            self.fxGains[index].outputVolume = self.fxVolumes[index]
            self.fxTokens[index] += 1
            let token = self.fxTokens[index]
            let options: AVAudioPlayerNodeBufferOptions = loops ? [.loops, .interrupts] : [.interrupts]
            player.scheduleBuffer(buffer, at: nil, options: options, completionCallbackType: .dataPlayedBack) { [weak self] _ in
                self?.queue.async {
                    guard let self, self.fxTokens[index] == token else { return }
                    self.setFxPlaying(index, false)
                }
            }
            player.play()
            self.setFxPlaying(index, true)
        }
    }

    /// Fades a pad out over `fade` seconds, then stops it.
    func stopFx(_ index: Int, fade: Double) {
        queue.async { [weak self] in
            guard let self, self.fxPlaying.contains(index) else { return }
            self.fxFades[index]?.cancel()
            let gain = self.fxGains[index]
            let start = gain.outputVolume
            let began = DispatchTime.now().uptimeNanoseconds
            let timer = DispatchSource.makeTimerSource(queue: self.queue)
            timer.schedule(deadline: .now(), repeating: .milliseconds(15), leeway: .milliseconds(2))
            timer.setEventHandler { [weak self] in
                guard let self else { return }
                let t = Float(min(1, Double(DispatchTime.now().uptimeNanoseconds - began) / 1e9 / max(0.01, fade)))
                gain.outputVolume = start * (1 - t)
                if t >= 1 { self.stopFxNow(index) }
            }
            self.fxFades[index] = timer
            timer.resume()
        }
    }

    private func stopFxNow(_ index: Int) {
        fxFades[index]?.cancel()
        fxFades[index] = nil
        fxTokens[index] += 1
        fxPlayers[index].stop()
        fxGains[index].outputVolume = fxVolumes[index]
        setFxPlaying(index, false)
    }

    private func setFxPlaying(_ index: Int, _ on: Bool) {
        let before = fxPlaying
        if on { fxPlaying.insert(index) } else { fxPlaying.remove(index) }
        guard fxPlaying != before else { return }
        let now = fxPlaying
        DispatchQueue.main.async { [weak self] in self?.onFxPlaying?(now) }
    }

    // MARK: - Pad voices

    private func startVoice(_ voice: Int, key: Int, fade: Bool) {
        guard padLoaded else { return }
        let base = key + padShift * 12
        droneVoiceKey[voice] = base
        for (offset, velocity) in [(0, UInt8(82)), (7, UInt8(40)), (12, UInt8(53))] {
            drones[voice].startNote(clampNote(base + offset), withVelocity: velocity, onChannel: 0)
        }
        if fade { ramp(voice, to: 1, over: Self.padFadeIn, then: nil) }
        else { droneFades[voice]?.cancel(); droneGains[voice].outputVolume = 1 }
    }

    private func stopVoice(_ voice: Int) {
        droneFades[voice]?.cancel()
        droneFades[voice] = nil
        if let base = droneVoiceKey[voice] {
            for offset in [0, 7, 12] { drones[voice].stopNote(clampNote(base + offset), onChannel: 0) }
        }
        droneVoiceKey[voice] = nil
        droneGains[voice].outputVolume = 0
    }

    private func fadeOutVoice(_ voice: Int) {
        ramp(voice, to: 0, over: Self.padFadeOut) { [weak self] in self?.stopVoice(voice) }
    }

    /// Moves a voice's level smoothly (sine curve) on the audio queue.
    private func ramp(_ voice: Int, to target: Float, over seconds: Double, then done: (() -> Void)?) {
        droneFades[voice]?.cancel()
        let gain = droneGains[voice]
        let start = gain.outputVolume
        let began = DispatchTime.now()
        let timer = DispatchSource.makeTimerSource(queue: queue)
        timer.schedule(deadline: .now(), repeating: .milliseconds(15), leeway: .milliseconds(2))
        timer.setEventHandler { [weak self] in
            guard let self else { return }
            let elapsed = Double(DispatchTime.now().uptimeNanoseconds - began.uptimeNanoseconds) / 1e9
            let t = Float(min(1, elapsed / seconds))
            let curve = 0.5 - 0.5 * cos(t * .pi)
            gain.outputVolume = start + (target - start) * curve
            if t >= 1 {
                self.droneFades[voice]?.cancel()
                self.droneFades[voice] = nil
                done?()
            }
        }
        droneFades[voice] = timer
        timer.resume()
    }

    // MARK: - Channel envelope

    private var envHeld = [Int](repeating: 0, count: 8)
    private var envPending = [Set<Int>](repeating: [], count: 8)
    private var envRelease = [DispatchWorkItem?](repeating: nil, count: 8)
    private var pedalDown = false

    private func envelopeNoteOn(_ i: Int) {
        if envHeld[i] == 0 {
            envRelease[i]?.cancel()
            envRelease[i] = nil
            flushPending(i)          // notes still releasing are let go now
            chains[currentBank][i].gate(true)
        }
        envHeld[i] += 1
    }

    private func envelopeNoteOff(_ i: Int, layer: Layer) {
        envHeld[i] = max(0, envHeld[i] - 1)
        if envHeld[i] == 0 && !(pedalDown && !layer.ignoresPedal) { startRelease(i, layer: layer) }
    }

    private func startRelease(_ i: Int, layer: Layer) {
        chains[currentBank][i].gate(false)
        envRelease[i]?.cancel()
        let work = DispatchWorkItem { [weak self] in self?.flushPending(i) }
        envRelease[i] = work
        queue.asyncAfter(deadline: .now() + layer.env.releaseSeconds, execute: work)
    }

    private func flushPending(_ i: Int) {
        for n in envPending[i] { stop(i, n) }
        envPending[i].removeAll()
    }

    // MARK: - Effects

    private func applyEffects(bank: Int, song: Song) {
        guard chains.count == 2 else { return }
        for (i, layer) in song.layers.enumerated() {
            chains[bank][i].apply(layer.fx, bpm: song.bpm, engine: engine, queue: queue)
            chains[bank][i].setEnvelope(layer.env)
            if !layer.env.isOn && !envPending[i].isEmpty { flushPending(i) }
        }
    }

    /// Notes to play for one key on one channel, after its MIDI effect.
    private func expand(_ played: Int, input note: Int, effect: MIDIEffectType, song: Song) -> [Int] {
        var notes = [played]
        switch effect {
        case .octaveUp: notes.append(played + 12)
        case .octaveDown: notes.append(played - 12)
        case .easyChord:
            // A triad that belongs to the song's key (major scale); outside it, a major triad.
            let scale = [0, 2, 4, 5, 7, 9, 11]
            let degree = ((note - song.key) % 12 + 12) % 12
            if let index = scale.firstIndex(of: degree) {
                notes.append(played + (scale[(index + 2) % 7] - degree + 12) % 12)
                notes.append(played + (scale[(index + 4) % 7] - degree + 12) % 12)
            } else {
                notes += [played + 4, played + 7]
            }
        case .none, .arpeggiator: break
        }
        return notes.filter { (0...127).contains($0) }
    }

    private func arpPress(_ layer: Int, input note: Int, played: Int, velocity: UInt8) {
        arpInput[layer][note] = played
        if !arpHeld[layer].contains(played) { arpHeld[layer].append(played) }
        arpVelocity[layer] = velocity
        if arpTimer == nil {
            arpStep[layer] = 0
            arpTicks[layer] = 0
            startArpTimer()
            arpTick(only: layer)
        } else if arpHeld[layer].count == 1 {
            arpTicks[layer] = 0
            arpStep[layer] = 0
            arpTick(only: layer)
        }
    }

    private func arpRelease(_ layer: Int, input note: Int) {
        guard let played = arpInput[layer].removeValue(forKey: note) else { return }
        if !arpInput[layer].values.contains(played) { arpHeld[layer].removeAll { $0 == played } }
        if arpHeld[layer].isEmpty {
            if let playing = arpPlaying[layer] { stop(layer, playing) }
            arpPlaying[layer] = nil
        }
        if arpHeld.allSatisfy(\.isEmpty) { arpTimer?.cancel(); arpTimer = nil }
    }

    private func startArpTimer() {
        arpTimer?.cancel()
        let bpm = song?.bpm ?? 72
        arpBPM = bpm
        // Ticks of a twelfth of a beat: every speed (1/4, 1/8, 1/8 T, 1/16) is a whole number of them.
        let step = 60.0 / Double(max(40, min(220, bpm))) / 12
        let timer = DispatchSource.makeTimerSource(flags: .strict, queue: queue)
        timer.schedule(deadline: .now() + step, repeating: step, leeway: .milliseconds(1))
        timer.setEventHandler { [weak self] in self?.arpTick() }
        timer.resume()
        arpTimer = timer
    }

    private var arpTicks = [Int](repeating: 0, count: 8)

    private func arpTick(only: Int? = nil) {
        for layer in 0..<8 where only == nil || only == layer {
            let held = arpHeld[layer].sorted()
            guard !held.isEmpty else { continue }
            if only == nil {
                let rate = song?.layers[layer].midiFx.rateIndex ?? 3
                let every = [12, 6, 4, 3][rate]
                arpTicks[layer] += 1
                guard arpTicks[layer] >= every else { continue }
                arpTicks[layer] = 0
            }
            // Up through the held notes, then the same an octave higher.
            let pattern = held + held.map { $0 + 12 }.filter { $0 <= 127 }
            let next = pattern[arpStep[layer] % pattern.count]
            arpStep[layer] += 1
            if let playing = arpPlaying[layer] { stop(layer, playing) }
            if hasSound[currentBank][layer] {
                banks[currentBank][layer].startNote(UInt8(next), withVelocity: arpVelocity[layer], onChannel: 0)
            }
            arpPlaying[layer] = next
        }
    }

    private func stop(_ layer: Int, _ note: Int) {
        guard (0...127).contains(note) else { return }
        for bank in banks { bank[layer].stopNote(UInt8(note), onChannel: 0) }
    }

    private func stopMidiEffects() {
        arpTimer?.cancel(); arpTimer = nil
        for layer in 0..<8 {
            if let playing = arpPlaying[layer] { stop(layer, playing) }
            arpPlaying[layer] = nil
            arpHeld[layer] = []
            arpInput[layer] = [:]
        }
    }

    /// Loads a sound; returns false when the channel has no sound (it then stays silent).
    @discardableResult
    private func loadSampler(_ sampler: AVAudioUnitSampler, _ ref: SoundRef?) throws -> Bool {
        if let ref, let url = SoundLibrary.url(for: ref) {
            // SF2 percussion kits live in bank 128.
            let percussion = ref.bank >= 128
            try sampler.loadSoundBankInstrument(at: url, program: UInt8(clamping: ref.program),
                                                bankMSB: percussion ? 0x78 : 0x79,
                                                bankLSB: percussion ? 0 : UInt8(clamping: ref.bank))
            return true
        }
        return false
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
                self.padShift = pad
                self.fadeOutVoice(self.droneVoice)
                self.droneVoice = 1 - self.droneVoice
                self.stopVoice(self.droneVoice)
                self.startVoice(self.droneVoice, key: key, fade: true)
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
                self.drumsLoaded = try self.loadSampler(self.drums, ref)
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
            stopVoice(0)
            stopVoice(1)
            for index in 0..<12 where fxPlaying.contains(index) { stopFxNow(index) }
            droneKey = nil
            stopMidiEffects()
            for layer in 0..<8 {
                sounding[layer] = [:]
                envRelease[layer]?.cancel()
                envPending[layer].removeAll()
                envHeld[layer] = 0
            }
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
                    let effect = layer.midiFx.isOn ? layer.midiFx.type : .none
                    if effect == .arpeggiator {
                        if (0...127).contains(played) { arpPress(i, input: note, played: played, velocity: b) }
                        continue
                    }
                    let notes = expand(played, input: note, effect: effect, song: song)
                    if let previous = sounding[i][note] { for n in previous { stop(i, n) } }
                    if layer.isMono {
                        // One note at a time: the new key replaces the others.
                        for (other, playing) in sounding[i] where other != note {
                            for n in playing { stop(i, n) }
                            sounding[i][other] = nil
                            if layer.env.isOn { envHeld[i] = max(0, envHeld[i] - 1) }
                        }
                        flushPending(i)
                    }
                    if layer.env.isOn { envelopeNoteOn(i) }
                    sounding[i][note] = notes
                    // Touch sensitivity: 0 plays every note at the same level.
                    let velocity = UInt8(max(1, min(127, (layer.touchSense * Double(b) + (1 - layer.touchSense) * 100).rounded())))
                    if hasSound[currentBank][i] {
                        for n in notes { banks[currentBank][i].startNote(UInt8(n), withVelocity: velocity, onChannel: 0) }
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
                        arpRelease(i, input: note)
                        if let notes = sounding[i].removeValue(forKey: note) {
                            if layer.env.isOn {
                                // With an envelope the notes wait for its release to end.
                                envPending[i].formUnion(notes)
                                envelopeNoteOff(i, layer: layer)
                            } else {
                                for n in notes { stop(i, n) }
                            }
                        } else {
                            stop(i, note + noteShift[note] + layer.transpose + soundShifts[i] * 12)
                        }
                    }
                }
                noteCount = max(0, noteCount - 1)
                DispatchQueue.main.async { [weak self] in self?.onNotes?(self?.noteCount ?? 0) }
            case 0xB0:
                if a == 64 {
                    pedalDown = b >= 64
                    for i in 0..<8 {
                        // "Sin pedal" channels ignore it.
                        let ignore = song?.layers[i].ignoresPedal ?? false
                        for bank in banks { bank[i].sendController(a, withValue: ignore ? 0 : b, onChannel: 0) }
                        if !pedalDown, let layer = song?.layers[i], layer.env.isOn, envHeld[i] == 0, !envPending[i].isEmpty {
                            startRelease(i, layer: layer)
                        }
                    }
                } else if a != 0 && a != 32 && a != 120 && a != 123 {
                    let event = MIDIEventInfo(kind: "cc", channel: Int(channel), number: Int(a), value: Int(b))
                    DispatchQueue.main.async { [weak self] in self?.onEvent?(event) }
                }
            case 0xE0:
                let bend = UInt16(a) | UInt16(b) << 7
                for sampler in banks[currentBank] { sampler.sendPitchBend(bend, onChannel: 0) }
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

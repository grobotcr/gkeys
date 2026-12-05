import AVFoundation

/// The wet part of one effect: one or more chains that go from the slot's input to
/// its output. The dry sound never passes through here, so changing an effect never
/// interrupts what is playing.
final class EffectUnit {
    let type: EffectType
    private(set) var nodes: [AVAudioNode] = []
    private(set) var chains: [[AVAudioNode]] = []
    private var delays: [AVAudioUnitDelay] = []

    init(_ type: EffectType, engine: AVAudioEngine, format: AVAudioFormat) {
        self.type = type
        switch type {
        case .chorus:
            for (cents, seconds) in [(9.0, 0.017), (-9.0, 0.024)] {
                let pitch = AVAudioUnitTimePitch()
                pitch.pitch = Float(cents)
                let delay = AVAudioUnitDelay()
                delay.delayTime = seconds
                delay.feedback = 0
                delay.wetDryMix = 100
                delay.lowPassCutoff = 16_000
                chains.append([pitch, delay])
            }
        case .delay:
            let delay = AVAudioUnitDelay()
            delay.feedback = 38
            delay.wetDryMix = 100
            delay.lowPassCutoff = 6_500
            delays = [delay]
            chains.append([delay])
        case .hall, .space:
            let reverb = AVAudioUnitReverb()
            reverb.loadFactoryPreset(type == .hall ? .largeHall : .cathedral)
            reverb.wetDryMix = 100
            chains.append([reverb])
        case .shimmer:
            let room = AVAudioUnitReverb()
            room.loadFactoryPreset(.largeHall2)
            room.wetDryMix = 100
            let octave = AVAudioUnitTimePitch()
            octave.pitch = 1200
            let air = AVAudioUnitReverb()
            air.loadFactoryPreset(.cathedral)
            air.wetDryMix = 100
            chains.append([room])
            chains.append([octave, air])
        case .bitcrusher:
            let distortion = AVAudioUnitDistortion()
            distortion.loadFactoryPreset(.multiDecimated2)
            distortion.wetDryMix = 100
            chains.append([distortion])
        case .none:
            break
        }
        nodes = chains.flatMap { $0 }
        for node in nodes { engine.attach(node) }
        for chain in chains {
            for pair in zip(chain, chain.dropFirst()) { engine.connect(pair.0, to: pair.1, format: format) }
        }
    }

    func setTempo(_ bpm: Int) {
        // A dotted eighth, the usual worship delay, at the song's tempo.
        let dotted = 60.0 / Double(max(40, min(220, bpm))) * 0.75
        for delay in delays { delay.delayTime = min(2, dotted) }
    }

    func remove(from engine: AVAudioEngine) {
        for node in nodes { engine.disconnectNodeOutput(node) }
        for node in nodes { engine.detach(node) }
    }
}

/// One effect slot: input mixer → effect → output mixer. The output level is the
/// slot's mix; changing the effect fades the slot out, swaps it and fades it back in.
final class EffectSlotNodes {
    let input = AVAudioMixerNode()
    let output = AVAudioMixerNode()
    private(set) var unit: EffectUnit?
    private var type: EffectType = .none
    private var target: Float = 0
    private var fade: DispatchSourceTimer?
    private var swapping = false
    private var pending: (EffectType, Float, Int)?

    func attach(to engine: AVAudioEngine) {
        engine.attach(input)
        engine.attach(output)
        output.outputVolume = 0
    }

    func apply(_ slot: EffectSlot, bpm: Int, engine: AVAudioEngine, format: AVAudioFormat, queue: DispatchQueue) {
        let wanted = slot.isOn ? slot.type : .none
        let level = wanted == .none ? 0 : Float(max(0, min(1, slot.mix)))
        if swapping { pending = (wanted, level, bpm); return }
        if wanted == type {
            unit?.setTempo(bpm)
            if level != target { target = level; ramp(to: level, seconds: 0.08, queue: queue, then: nil) }
            return
        }
        // Fade out what is there (its tail keeps ringing meanwhile), then swap.
        swapping = true
        ramp(to: 0, seconds: type == .none ? 0 : 0.35, queue: queue) { [weak self] in
            guard let self else { return }
            self.rebuild(wanted, engine: engine, format: format)
            self.unit?.setTempo(bpm)
            self.target = level
            self.swapping = false
            self.ramp(to: level, seconds: 0.25, queue: queue, then: nil)
            if let next = self.pending {
                self.pending = nil
                let slot = EffectSlot(type: next.0, isOn: next.0 != .none, mix: Double(next.1))
                self.apply(slot, bpm: next.2, engine: engine, format: format, queue: queue)
            }
        }
    }

    private func rebuild(_ wanted: EffectType, engine: AVAudioEngine, format: AVAudioFormat) {
        engine.disconnectNodeOutput(input)
        unit?.remove(from: engine)
        unit = nil
        type = wanted
        guard wanted != .none else { return }
        let built = EffectUnit(wanted, engine: engine, format: format)
        unit = built
        let starts = built.chains.map { AVAudioConnectionPoint(node: $0[0], bus: 0) }
        engine.connect(input, to: starts, fromBus: 0, format: format)
        for (index, chain) in built.chains.enumerated() {
            engine.connect(chain[chain.count - 1], to: output, fromBus: 0, toBus: AVAudioNodeBus(index), format: format)
        }
    }

    private func ramp(to level: Float, seconds: Double, queue: DispatchQueue, then done: (() -> Void)?) {
        fade?.cancel()
        fade = nil
        let start = output.outputVolume
        if seconds <= 0 || start == level {
            output.outputVolume = level
            done?()
            return
        }
        let began = DispatchTime.now().uptimeNanoseconds
        let timer = DispatchSource.makeTimerSource(queue: queue)
        timer.schedule(deadline: .now(), repeating: .milliseconds(10), leeway: .milliseconds(2))
        timer.setEventHandler { [weak self] in
            guard let self else { return }
            let t = Float(min(1, Double(DispatchTime.now().uptimeNanoseconds - began) / 1e9 / seconds))
            self.output.outputVolume = start + (level - start) * t
            if t >= 1 {
                self.fade?.cancel()
                self.fade = nil
                done?()
            }
        }
        fade = timer
        timer.resume()
    }
}

/// The effects of one channel in one bank. The sampler feeds a splitter: the dry
/// sound goes straight to the bank mixer and each of the three slots adds its effect
/// in parallel, so effects can change while notes are sounding.
final class EffectChain {
    let sampler: AVAudioUnitSampler
    private let slots = [EffectSlotNodes(), EffectSlotNodes(), EffectSlotNodes()]
    private let format: AVAudioFormat

    init(sampler: AVAudioUnitSampler, destination: AVAudioMixerNode, engine: AVAudioEngine) {
        self.sampler = sampler
        format = sampler.outputFormat(forBus: 0)
        let split = AVAudioMixerNode()
        engine.attach(split)
        for slot in slots { slot.attach(to: engine) }
        engine.disconnectNodeOutput(sampler)
        engine.connect(sampler, to: split, format: format)
        var points = [AVAudioConnectionPoint(node: destination, bus: destination.nextAvailableInputBus)]
        points += slots.map { AVAudioConnectionPoint(node: $0.input, bus: 0) }
        engine.connect(split, to: points, fromBus: 0, format: format)
        for slot in slots {
            engine.connect(slot.output, to: destination, fromBus: 0, toBus: destination.nextAvailableInputBus, format: format)
        }
    }

    func apply(_ settings: [EffectSlot], bpm: Int, engine: AVAudioEngine, queue: DispatchQueue) {
        for (slot, setting) in zip(slots, settings) {
            slot.apply(setting, bpm: bpm, engine: engine, format: format, queue: queue)
        }
    }
}

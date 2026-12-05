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
        case .none, .tone, .cutoff, .eq, .compressor, .rotator, .pulse, .chorus:
            break // the series effects live in the channel's fixed stage
        }
        nodes = chains.flatMap { $0 }
        for node in nodes { engine.attach(node) }
        for chain in chains {
            for pair in zip(chain, chain.dropFirst()) { engine.connect(pair.0, to: pair.1, format: format) }
        }
    }

    func set(_ slot: EffectSlot, bpm: Int) {
        // Delay time in beats of the song's tempo (a dotted eighth by default).
        let beats = EffectSlot.divisions[EffectSlot.divisionIndex(slot.value(.a))]
        let seconds = 60.0 / Double(max(40, min(220, bpm))) * beats
        for delay in delays {
            delay.delayTime = min(2, seconds)
            delay.feedback = Float(slot.value(.b) * 90)
        }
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
    private var pending: (EffectSlot, Int)?

    func attach(to engine: AVAudioEngine) {
        engine.attach(input)
        engine.attach(output)
        output.outputVolume = 0
    }

    func apply(_ slot: EffectSlot, bpm: Int, engine: AVAudioEngine, format: AVAudioFormat, queue: DispatchQueue) {
        // Series effects and the chorus are done by the channel's own processing.
        let wanted = slot.isOn && !slot.type.isSerial && slot.type != .chorus ? slot.type : .none
        let level = wanted == .none ? 0 : Float(max(0, min(1, slot.mix)))
        if swapping { pending = (slot, bpm); return }
        if wanted == type {
            unit?.set(slot, bpm: bpm)
            if level != target { target = level; ramp(to: level, seconds: 0.08, queue: queue, then: nil) }
            return
        }
        // Fade out what is there (its tail keeps ringing meanwhile), then swap.
        swapping = true
        ramp(to: 0, seconds: type == .none ? 0 : 0.35, queue: queue) { [weak self] in
            guard let self else { return }
            self.rebuild(wanted, engine: engine, format: format)
            self.unit?.set(slot, bpm: bpm)
            self.target = level
            self.swapping = false
            self.ramp(to: level, seconds: 0.25, queue: queue, then: nil)
            if let next = self.pending {
                self.pending = nil
                self.apply(next.0, bpm: next.1, engine: engine, format: format, queue: queue)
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
    // The series stage, always in place and neutral when unused, so turning these
    // effects on, off or changing them never rewires anything:
    // sampler → EQ (tone + 3 bands) → [compressor | dry] → splitter.
    private let eq = AVAudioUnitEQ(numberOfBands: 7)
    private let compSplit = AVAudioMixerNode()
    private let compressor = AVAudioUnitEffect(audioComponentDescription: AudioComponentDescription(
        componentType: kAudioUnitType_Effect, componentSubType: kAudioUnitSubType_DynamicsProcessor,
        componentManufacturer: kAudioUnitManufacturer_Apple, componentFlags: 0, componentFlagsMask: 0))
    private let compWet = AVAudioMixerNode()
    private let compDry = AVAudioMixerNode()
    private let compSum = AVAudioMixerNode()
    private let rotator: AVAudioUnitEffect = {
        RotatorAudioUnit.register()
        return AVAudioUnitEffect(audioComponentDescription: RotatorAudioUnit.description)
    }()
    var rotatorDSP: RotatorDSP? { (rotator.auAudioUnit as? RotatorAudioUnit)?.dsp }

    /// Envelope settings and note gates from the MIDI side.
    func setEnvelope(_ env: ChannelEnvelope) {
        guard let dsp = rotatorDSP else { return }
        dsp.envelopeOn = env.isOn
        dsp.attack = env.attackSeconds
        dsp.hold = env.holdSeconds
        dsp.decay = env.decaySeconds
        dsp.sustain = Float(env.sustain)
        dsp.release = env.releaseSeconds
    }
    func gate(_ on: Bool) { rotatorDSP?.gate(on) }

    init(sampler: AVAudioUnitSampler, destination: AVAudioMixerNode, engine: AVAudioEngine) {
        self.sampler = sampler
        format = sampler.outputFormat(forBus: 0)
        let split = AVAudioMixerNode()
        engine.attach(split)
        for slot in slots { slot.attach(to: engine) }
        for node in [eq, compSplit, compressor, compWet, compDry, compSum, rotator] as [AVAudioNode] { engine.attach(node) }
        configureEQ()
        compWet.outputVolume = 0
        compDry.outputVolume = 1
        engine.disconnectNodeOutput(sampler)
        engine.connect(sampler, to: eq, format: format)
        engine.connect(eq, to: compSplit, format: format)
        engine.connect(compSplit, to: [AVAudioConnectionPoint(node: compressor, bus: 0),
                                       AVAudioConnectionPoint(node: compDry, bus: 0)], fromBus: 0, format: format)
        engine.connect(compressor, to: compWet, format: format)
        engine.connect(compWet, to: compSum, fromBus: 0, toBus: 0, format: format)
        engine.connect(compDry, to: compSum, fromBus: 0, toBus: 1, format: format)
        engine.connect(compSum, to: rotator, format: format)
        engine.connect(rotator, to: split, format: format)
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
        let active = settings.filter { $0.isOn }
        setTone(active.first { $0.type == .tone }?.value(.a) ?? 0.5)
        if let cut = active.first(where: { $0.type == .cutoff }) {
            let band = eq.bands[5]
            band.frequency = Float(min(20_000, EffectSlot.cutoffHz(cut.value(.a))))
            band.bandwidth = Float(2.0 - 1.85 * cut.value(.b))   // narrower = more resonance
            band.bypass = false
            let lowCut = cut.value(.c)
            eq.bands[6].bypass = lowCut < 0.01
            eq.bands[6].frequency = Float(EffectSlot.lowCutHz(lowCut))
        } else {
            eq.bands[5].bypass = true
            eq.bands[6].bypass = true
        }
        if let dsp = rotatorDSP {
            if let rot = active.first(where: { $0.type == .rotator }) {
                dsp.fast = rot.value(.a) >= 0.5
                dsp.balance = Float(rot.value(.b))
                dsp.distance = Float(rot.value(.c))
                dsp.mix = Float(rot.mix)
            } else {
                dsp.mix = 0
            }
            if let ch = active.first(where: { $0.type == .chorus }) {
                dsp.chorusMix = Float(ch.mix)
                dsp.chorusSpeed = Float(ch.value(.a))
                dsp.chorusDepth = Float(ch.value(.b))
            } else {
                dsp.chorusMix = 0
            }
            if let pu = active.first(where: { $0.type == .pulse }) {
                let beats = EffectSlot.divisions[EffectSlot.divisionIndex(pu.value(.a))]
                dsp.pulseHz = Double(max(40, min(220, bpm))) / 60 / beats
                dsp.pulseDepth = Float(pu.value(.b))
                dsp.pulseSoft = Float(pu.value(.c))
                dsp.pulseOn = true
            } else {
                dsp.pulseOn = false
            }
        }
        let eqSlot = active.first { $0.type == .eq }
        let gains = [eqSlot?.value(.a), eqSlot?.value(.b), eqSlot?.value(.c)].map { Float((($0 ?? 0.5) - 0.5) * 24) }
        for (index, gain) in gains.enumerated() { eq.bands[2 + index].gain = gain }
        if let comp = active.first(where: { $0.type == .compressor }) {
            let intensity = comp.value(.a)
            setCompressor(threshold: -4 - 30 * intensity, headroom: 18 - 14 * intensity, makeup: 9 * intensity)
            compWet.outputVolume = Float(comp.mix)
            compDry.outputVolume = Float(1 - comp.mix)
        } else {
            compWet.outputVolume = 0
            compDry.outputVolume = 1
        }
    }

    private func configureEQ() {
        eq.globalGain = 0
        let low = eq.bands[0]          // tone: darker
        low.filterType = .lowPass
        low.frequency = 20_000
        low.bandwidth = 0.7
        low.bypass = true
        let high = eq.bands[1]         // tone: brighter
        high.filterType = .highShelf
        high.frequency = 3_000
        high.gain = 0
        high.bypass = false
        let lowCut = eq.bands[6]       // Cutoff effect: low filter (high-pass)
        lowCut.filterType = .highPass
        lowCut.frequency = 20
        lowCut.bypass = true
        let cut = eq.bands[5]          // Cutoff effect: resonant low-pass
        cut.filterType = .resonantLowPass
        cut.frequency = 20_000
        cut.bandwidth = 1.5
        cut.bypass = true
        let shapes: [(AVAudioUnitEQFilterType, Float)] = [(.lowShelf, 120), (.parametric, 1_000), (.highShelf, 6_000)]
        for (index, shape) in shapes.enumerated() {
            let band = eq.bands[2 + index]
            band.filterType = shape.0
            band.frequency = shape.1
            band.bandwidth = 1.2
            band.gain = 0
            band.bypass = false
        }
    }

    /// 0 = dark (low-pass down to 800 Hz), 0.5 = neutral, 1 = bright (+9 dB above 3 kHz).
    private func setTone(_ value: Double) {
        if value < 0.49 {
            let amount = (0.5 - value) * 2
            eq.bands[0].frequency = Float(20_000 * pow(800.0 / 20_000.0, amount))
            eq.bands[0].bypass = false
            eq.bands[1].gain = 0
        } else {
            eq.bands[0].bypass = true
            eq.bands[0].frequency = 20_000
            eq.bands[1].gain = Float(max(0, value - 0.5) * 2 * 9)
        }
    }

    private func setCompressor(threshold: Double, headroom: Double, makeup: Double) {
        let unit = compressor.audioUnit
        AudioUnitSetParameter(unit, kDynamicsProcessorParam_Threshold, kAudioUnitScope_Global, 0, AudioUnitParameterValue(threshold), 0)
        AudioUnitSetParameter(unit, kDynamicsProcessorParam_HeadRoom, kAudioUnitScope_Global, 0, AudioUnitParameterValue(headroom), 0)
        AudioUnitSetParameter(unit, kDynamicsProcessorParam_AttackTime, kAudioUnitScope_Global, 0, 0.008, 0)
        AudioUnitSetParameter(unit, kDynamicsProcessorParam_ReleaseTime, kAudioUnitScope_Global, 0, 0.15, 0)
        AudioUnitSetParameter(unit, kDynamicsProcessorParam_OverallGain, kAudioUnitScope_Global, 0, AudioUnitParameterValue(makeup), 0)
    }
}

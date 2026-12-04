import AVFoundation

/// One effect in a channel's chain. Every effect except the bitcrusher is mixed in
/// parallel: the dry sound always passes through and the effect is added on top.
final class EffectUnit {
    let type: EffectType
    private(set) var nodes: [AVAudioNode] = []
    let input: AVAudioNode
    let output: AVAudioNode
    private var wetGain: AVAudioMixerNode?
    private var delays: [AVAudioUnitDelay] = []
    private var crusher: AVAudioUnitDistortion?

    /// Builds and wires the effect. The caller connects input and output.
    init(_ type: EffectType, engine: AVAudioEngine, format: AVAudioFormat) {
        self.type = type
        if type == .bitcrusher {
            let distortion = AVAudioUnitDistortion()
            distortion.loadFactoryPreset(.multiDecimated2)
            crusher = distortion
            nodes = [distortion]
            input = distortion
            output = distortion
            engine.attach(distortion)
            return
        }
        let split = AVAudioMixerNode()
        let sum = AVAudioMixerNode()
        let wet = AVAudioMixerNode()
        var chains: [[AVAudioNode]] = []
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
        case .none, .bitcrusher:
            break
        }
        nodes = [split, sum, wet] + chains.flatMap { $0 }
        for node in nodes { engine.attach(node) }
        var points = [AVAudioConnectionPoint(node: sum, bus: 0)]
        for (index, chain) in chains.enumerated() {
            points.append(AVAudioConnectionPoint(node: chain[0], bus: 0))
            for pair in zip(chain, chain.dropFirst()) { engine.connect(pair.0, to: pair.1, format: format) }
            engine.connect(chain[chain.count - 1], to: wet, fromBus: 0, toBus: AVAudioNodeBus(index), format: format)
        }
        engine.connect(split, to: points, fromBus: 0, format: format)
        engine.connect(wet, to: sum, fromBus: 0, toBus: 1, format: format)
        wetGain = wet
        input = split
        output = sum
    }

    func apply(_ slot: EffectSlot, bpm: Int) {
        let mix = Float(max(0, min(1, slot.mix)))
        if let crusher {
            crusher.wetDryMix = mix * 100
            crusher.bypass = !slot.isOn
        }
        wetGain?.outputVolume = slot.isOn ? mix : 0
        // A dotted eighth, the usual worship delay, at the song's tempo.
        let dotted = 60.0 / Double(max(40, min(220, bpm))) * 0.75
        for delay in delays { delay.delayTime = min(2, dotted) }
    }

    func remove(from engine: AVAudioEngine) {
        for node in nodes { engine.disconnectNodeOutput(node) }
        for node in nodes { engine.detach(node) }
    }
}

/// The effects of one channel in one bank: sampler → effects → bank mixer.
final class EffectChain {
    let sampler: AVAudioUnitSampler
    let destination: AVAudioMixerNode
    private(set) var units: [EffectUnit?] = [nil, nil, nil]
    private var types: [EffectType] = [.none, .none, .none]

    init(sampler: AVAudioUnitSampler, destination: AVAudioMixerNode) {
        self.sampler = sampler
        self.destination = destination
    }

    func apply(_ slots: [EffectSlot], bpm: Int, engine: AVAudioEngine) {
        let wanted = slots.map(\.type)
        if wanted != types { rebuild(wanted, engine: engine) }
        for (unit, slot) in zip(units, slots) { unit?.apply(slot, bpm: bpm) }
    }

    private func rebuild(_ wanted: [EffectType], engine: AVAudioEngine) {
        let format = sampler.outputFormat(forBus: 0)
        engine.disconnectNodeOutput(sampler)
        for unit in units { unit?.remove(from: engine) }
        units = wanted.map { $0 == .none ? nil : EffectUnit($0, engine: engine, format: format) }
        types = wanted
        var previous: AVAudioNode = sampler
        for unit in units.compactMap({ $0 }) {
            engine.connect(previous, to: unit.input, format: format)
            previous = unit.output
        }
        engine.connect(previous, to: destination, fromBus: 0, toBus: destination.nextAvailableInputBus, format: format)
    }
}

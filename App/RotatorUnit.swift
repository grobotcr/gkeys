import AVFoundation
import AudioToolbox

/// The channel's own processing, in this order: volume envelope (AHDSR), Pulse,
/// Chorus and Rotator. Whatever is not in use passes the sound through untouched.
final class RotatorDSP {
    // Rotator settings, written from the audio queue and read while rendering.
    var fast = false
    var balance: Float = 0.5
    var distance: Float = 0.2
    var mix: Float = 0          // 0 = off
    // Chorus.
    var chorusMix: Float = 0
    var chorusSpeed: Float = 0.3
    var chorusDepth: Float = 0.5
    // Pulse.
    var pulseOn = false
    var pulseHz: Double = 2
    var pulseDepth: Float = 0.8
    var pulseSoft: Float = 0.3
    // Envelope.
    var envelopeOn = false
    var attack = 0.002, hold = 0.0, decay = 0.2, sustain: Float = 1, release = 0.5
    private var envStage = 0        // 0 idle, 1 attack, 2 hold, 3 decay/sustain, 4 release
    private var envGain: Float = 0
    private var holdLeft = 0.0
    private var pendingGate: Int32 = 0   // 1 note on, 2 release (set by the MIDI side)

    func gate(_ on: Bool) { pendingGate = on ? 1 : 2 }

    private var rate: Double = 48_000
    private var current: Float = 0          // smoothed rotator mix
    private var chorusCurrent: Float = 0
    private var hornPhase = 0.0, drumPhase = 0.0, hornSpeed = 0.8, drumSpeed = 0.7
    private var crossover: Float = 0
    private var high = [Float](repeating: 0, count: 8192)
    private var low = [Float](repeating: 0, count: 8192)
    private var chorusL = [Float](repeating: 0, count: 4096)
    private var chorusR = [Float](repeating: 0, count: 4096)
    private var write = 0, chorusWrite = 0
    private var lfo = 0.0
    private var pulsePhase = 0.0
    private var pulseGain: Float = 1

    func prepare(sampleRate: Double) {
        rate = sampleRate
        let size = max(1024, Int(sampleRate * 0.1))
        high = [Float](repeating: 0, count: size)
        low = [Float](repeating: 0, count: size)
        chorusL = [Float](repeating: 0, count: max(1024, Int(sampleRate * 0.05)))
        chorusR = chorusL
        write = 0
        chorusWrite = 0
    }

    private func read(_ buffer: UnsafePointer<Float>, _ count: Int, _ head: Int, _ delay: Float) -> Float {
        var position = Float(head) - max(1, min(Float(count - 2), delay))
        if position < 0 { position += Float(count) }
        let a = Int(position) % count
        let b = (a + 1) % count
        let t = position - floor(position)
        return buffer[a] + (buffer[b] - buffer[a]) * t
    }

    func process(_ l: UnsafeMutablePointer<Float>, _ r: UnsafeMutablePointer<Float>, _ frames: Int) {
        envelope(l, r, frames)
        if pulseOn { pulse(l, r, frames) } else { pulseGain = 1 }
        chorus(l, r, frames)
        rotator(l, r, frames)
    }

    private func envelope(_ l: UnsafeMutablePointer<Float>, _ r: UnsafeMutablePointer<Float>, _ frames: Int) {
        let event = pendingGate
        pendingGate = 0
        guard envelopeOn else { envStage = 0; envGain = 0; return }
        if event == 1 { envStage = 1 }
        if event == 2 && envStage != 0 { envStage = 4 }
        let attackStep = Float(1 / (attack * rate))
        let decayRate = Float(1 - exp(-1 / (decay * rate * 0.25)))
        let releaseRate = Float(1 - exp(-1 / (release * rate * 0.25)))
        for i in 0..<frames {
            switch envStage {
            case 1:
                envGain += attackStep
                if envGain >= 1 { envGain = 1; envStage = 2; holdLeft = hold * rate }
            case 2:
                holdLeft -= 1
                if holdLeft <= 0 { envStage = 3 }
            case 3:
                envGain += (sustain - envGain) * decayRate
            case 4:
                envGain -= envGain * releaseRate
                if envGain < 0.0005 { envGain = 0; envStage = 0 }
            default:
                envGain = 0
            }
            l[i] *= envGain
            r[i] *= envGain
        }
    }

    private func pulse(_ l: UnsafeMutablePointer<Float>, _ r: UnsafeMutablePointer<Float>, _ frames: Int) {
        let step = pulseHz / rate
        let glide = 1 - exp(-1 / Float(rate * (0.001 + 0.03 * Double(pulseSoft))))
        for i in 0..<frames {
            pulsePhase += step
            if pulsePhase >= 1 { pulsePhase -= 1 }
            let gate: Float = pulsePhase < 0.5 ? 1 : 1 - pulseDepth
            pulseGain += (gate - pulseGain) * glide
            l[i] *= pulseGain
            r[i] *= pulseGain
        }
    }

    private func chorus(_ l: UnsafeMutablePointer<Float>, _ r: UnsafeMutablePointer<Float>, _ frames: Int) {
        let target = chorusMix
        if target <= 0 && chorusCurrent < 0.0005 { chorusCurrent = 0; return }
        // Two voices swept around 12 ms. Speed 0.1-4 Hz, depth 0.5-6 ms.
        let speed = 0.1 * pow(40, Double(chorusSpeed))
        let base = Float(rate) * 0.012
        let depth = Float(rate) * (0.0005 + 0.0055 * chorusDepth)
        let step = 2 * Double.pi * speed / rate
        let count = chorusL.count
        let mixNow = chorusCurrent
        chorusL.withUnsafeMutableBufferPointer { lp in
            chorusR.withUnsafeMutableBufferPointer { rp in
                guard let bl = lp.baseAddress, let br = rp.baseAddress else { return }
                for i in 0..<frames {
                    bl[chorusWrite] = l[i]
                    br[chorusWrite] = r[i]
                    chorusWrite = (chorusWrite + 1) % count
                    let a = read(bl, count, chorusWrite, base + depth * Float(sin(lfo)))
                    let b = read(br, count, chorusWrite, base + depth * Float(sin(lfo + 1.9)))
                    lfo += step
                    if lfo > 2 * .pi { lfo -= 2 * .pi }
                    l[i] += a * mixNow
                    r[i] += b * mixNow
                }
            }
        }
        chorusCurrent += (target - chorusCurrent) * min(1, Float(frames) / Float(rate * 0.05))
    }

    private func rotator(_ l: UnsafeMutablePointer<Float>, _ r: UnsafeMutablePointer<Float>, _ frames: Int) {
        let target = mix
        if target <= 0 && current < 0.0005 { current = 0; return }
        let hornTarget = fast ? 6.7 : 0.8, drumTarget = fast ? 5.9 : 0.7
        let hornRate = 1 - exp(-1 / (rate * 0.6)), drumRate = 1 - exp(-1 / (rate * 2.2))
        let hornGain = min(1, 2 * balance), drumGain = min(1, 2 * (1 - balance))
        let hornDepth = Float(rate) * 0.0009 * (1 - 0.6 * distance)
        let drumDepth = Float(rate) * 0.0004 * (1 - 0.6 * distance)
        let hornAm = 0.45 * (1 - 0.7 * distance), drumAm = 0.25 * (1 - 0.7 * distance)
        let base = Float(rate) * 0.003
        let split = 1 - exp(-2 * Float.pi * 800 / Float(rate))
        let room = 0.3 * distance
        let smooth = min(1, Float(frames) / Float(rate * 0.05))
        let count = high.count
        let blend = current
        high.withUnsafeMutableBufferPointer { hp in
            low.withUnsafeMutableBufferPointer { lp in
                guard let h = hp.baseAddress, let d = lp.baseAddress else { return }
                for i in 0..<frames {
                    hornSpeed += (hornTarget - hornSpeed) * hornRate
                    drumSpeed += (drumTarget - drumSpeed) * drumRate
                    hornPhase += 2 * .pi * hornSpeed / rate
                    drumPhase += 2 * .pi * drumSpeed / rate
                    if hornPhase > 2 * .pi { hornPhase -= 2 * .pi }
                    if drumPhase > 2 * .pi { drumPhase -= 2 * .pi }
                    let mono = 0.5 * (l[i] + r[i])
                    crossover += split * (mono - crossover)
                    h[write] = mono - crossover
                    d[write] = crossover
                    write = (write + 1) % count
                    let hs = Float(sin(hornPhase)), hc = Float(cos(hornPhase))
                    let ds = Float(sin(drumPhase)), dc = Float(cos(drumPhase))
                    let hornL = read(h, count, write, base + hornDepth * (1 + hs)) * (1 - hornAm * (0.5 + 0.5 * hc))
                    let hornR = read(h, count, write, base + hornDepth * (1 - hs)) * (1 - hornAm * (0.5 - 0.5 * hc))
                    let drumL = read(d, count, write, base + drumDepth * (1 + ds)) * (1 - drumAm * (0.5 + 0.5 * dc))
                    let drumR = read(d, count, write, base + drumDepth * (1 - ds)) * (1 - drumAm * (0.5 - 0.5 * dc))
                    let wetL = (hornL * hornGain + drumL * drumGain) * (1 - room) + mono * room
                    let wetR = (hornR * hornGain + drumR * drumGain) * (1 - room) + mono * room
                    l[i] += (wetL - l[i]) * blend
                    r[i] += (wetR - r[i]) * blend
                }
            }
        }
        current += (target - current) * smooth
    }
}

/// Wraps RotatorDSP as an audio unit so it can sit in the engine's graph.
final class RotatorAudioUnit: AUAudioUnit {
    static let description = AudioComponentDescription(
        componentType: kAudioUnitType_Effect, componentSubType: 0x676b726f /* gkro */,
        componentManufacturer: 0x474b4559 /* GKEY */, componentFlags: 0, componentFlagsMask: 0)
    private static let registered: Void = {
        AUAudioUnit.registerSubclass(RotatorAudioUnit.self, as: RotatorAudioUnit.description,
                                     name: "G-KEYS: Rotator", version: 1)
    }()
    static func register() { _ = registered }

    let dsp = RotatorDSP()
    private var inputBus: AUAudioUnitBus!
    private var outputBus: AUAudioUnitBus!
    private var inputArray: AUAudioUnitBusArray!
    private var outputArray: AUAudioUnitBusArray!
    private var inputBuffer: AVAudioPCMBuffer?

    override init(componentDescription: AudioComponentDescription, options: AudioComponentInstantiationOptions = []) throws {
        try super.init(componentDescription: componentDescription, options: options)
        let format = AVAudioFormat(standardFormatWithSampleRate: 44_100, channels: 2)!
        inputBus = try AUAudioUnitBus(format: format)
        inputBus.maximumChannelCount = 2
        outputBus = try AUAudioUnitBus(format: format)
        outputBus.maximumChannelCount = 2
        inputArray = AUAudioUnitBusArray(audioUnit: self, busType: .input, busses: [inputBus])
        outputArray = AUAudioUnitBusArray(audioUnit: self, busType: .output, busses: [outputBus])
        maximumFramesToRender = 4096
    }

    override var inputBusses: AUAudioUnitBusArray { inputArray }
    override var outputBusses: AUAudioUnitBusArray { outputArray }
    override var canProcessInPlace: Bool { true }

    override func allocateRenderResources() throws {
        try super.allocateRenderResources()
        inputBuffer = AVAudioPCMBuffer(pcmFormat: inputBus.format, frameCapacity: maximumFramesToRender)
        dsp.prepare(sampleRate: outputBus.format.sampleRate)
    }

    override func deallocateRenderResources() {
        inputBuffer = nil
        super.deallocateRenderResources()
    }

    override var internalRenderBlock: AUInternalRenderBlock {
        let dsp = self.dsp
        return { [weak self] _, timestamp, frames, _, outputData, _, pullInput in
            guard let pullInput, let buffer = self?.inputBuffer else { return kAudioUnitErr_NoConnection }
            guard frames <= buffer.frameCapacity else { return kAudioUnitErr_TooManyFramesToProcess }
            let input = UnsafeMutableAudioBufferListPointer(buffer.mutableAudioBufferList)
            let bytes = frames * UInt32(MemoryLayout<Float>.size)
            for index in 0..<input.count { input[index].mDataByteSize = bytes }
            var flags = AudioUnitRenderActionFlags()
            let status = pullInput(&flags, timestamp, frames, 0, buffer.mutableAudioBufferList)
            guard status == noErr else { return status }
            let output = UnsafeMutableAudioBufferListPointer(outputData)
            for index in 0..<min(input.count, output.count) {
                if output[index].mData == nil {
                    output[index].mData = input[index].mData
                } else if output[index].mData != input[index].mData, let source = input[index].mData {
                    memcpy(output[index].mData, source, Int(bytes))
                }
                output[index].mDataByteSize = bytes
            }
            if output.count >= 2,
               let l = output[0].mData?.assumingMemoryBound(to: Float.self),
               let r = output[1].mData?.assumingMemoryBound(to: Float.self) {
                dsp.process(l, r, Int(frames))
            }
            return noErr
        }
    }
}

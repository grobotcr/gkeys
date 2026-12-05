import AVFoundation
import AudioToolbox

/// The Rotator effect: a rotary speaker. The sound is split at 800 Hz into a horn
/// (highs) and a drum (lows) that spin at their own speeds; each one moves the pitch
/// slightly, the level and the side it is heard from. "Rápida" speeds both up
/// gradually, as a real cabinet does. When no Rotator is chosen it passes the sound
/// through untouched.
final class RotatorDSP {
    // Settings, written from the audio queue and read while rendering.
    var fast = false
    var balance: Float = 0.5
    var distance: Float = 0.2
    var mix: Float = 0          // 0 = off

    private var rate: Double = 48_000
    private var current: Float = 0          // smoothed mix
    private var hornPhase = 0.0, drumPhase = 0.0, hornSpeed = 0.8, drumSpeed = 0.7
    private var crossover: Float = 0
    private var high = [Float](repeating: 0, count: 8192)
    private var low = [Float](repeating: 0, count: 8192)
    private var write = 0

    func prepare(sampleRate: Double) {
        rate = sampleRate
        let size = max(1024, Int(sampleRate * 0.1))
        high = [Float](repeating: 0, count: size)
        low = [Float](repeating: 0, count: size)
        write = 0
    }

    private func read(_ buffer: UnsafePointer<Float>, _ count: Int, _ delay: Float) -> Float {
        var position = Float(write) - max(1, min(Float(count - 2), delay))
        if position < 0 { position += Float(count) }
        let a = Int(position) % count
        let b = (a + 1) % count
        let t = position - floor(position)
        return buffer[a] + (buffer[b] - buffer[a]) * t
    }

    func process(_ l: UnsafeMutablePointer<Float>, _ r: UnsafeMutablePointer<Float>, _ frames: Int) {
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
                    let hornL = read(h, count, base + hornDepth * (1 + hs)) * (1 - hornAm * (0.5 + 0.5 * hc))
                    let hornR = read(h, count, base + hornDepth * (1 - hs)) * (1 - hornAm * (0.5 - 0.5 * hc))
                    let drumL = read(d, count, base + drumDepth * (1 + ds)) * (1 - drumAm * (0.5 + 0.5 * dc))
                    let drumR = read(d, count, base + drumDepth * (1 - ds)) * (1 - drumAm * (0.5 - 0.5 * dc))
                    let wetL = (hornL * hornGain + drumL * drumGain) * (1 - room) + mono * room
                    let wetR = (hornR * hornGain + drumR * drumGain) * (1 - room) + mono * room
                    l[i] += (wetL - l[i]) * current
                    r[i] += (wetR - r[i]) * current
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

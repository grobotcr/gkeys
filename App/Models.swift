import Foundation

enum Instrument: Int, Codable, CaseIterable, Identifiable {
    case piano = 0, electric = 1, pad = 2
    var id: Int { rawValue }
    var label: String {
        switch self {
        case .piano: "Piano cálido"
        case .electric: "Piano eléctrico"
        case .pad: "Pad atmosférico"
        }
    }
    var symbol: String {
        switch self {
        case .piano: "pianokeys"
        case .electric: "waveform"
        case .pad: "sparkles"
        }
    }
}

struct Layer: Codable, Equatable {
    var instrument: Instrument
    var volume: Double
    var lowKey: Int = 0
    var highKey: Int = 127
    var transpose: Int = 0
    // Optional so that sessions saved by the first iPad release remain readable.
    var muted: Bool? = nil
    var isMuted: Bool { muted == true }
    var insertReverb: Double? = nil
    /// A preset from one of the user's SF2 files; nil means the built-in instrument.
    var sound: SoundRef? = nil
    var soundName: String { sound?.name ?? "Sin sonido" }
    /// Three audio effect slots and one MIDI effect slot (optional for older sessions).
    var effects: [EffectSlot]? = nil
    var midiEffect: MIDIEffectSlot? = nil
    // Playing options of the channel (optional for older sessions).
    var mono: Bool? = nil          // one note at a time
    var noPedal: Bool? = nil       // ignores the sustain pedal
    var touch: Double? = nil       // velocity sensitivity: 0 = every note at the same level
    var envelope: ChannelEnvelope? = nil
    var isMono: Bool { mono ?? false }
    var ignoresPedal: Bool { noPedal ?? false }
    var touchSense: Double { touch ?? 1 }
    var env: ChannelEnvelope { envelope ?? ChannelEnvelope() }
    var fx: [EffectSlot] {
        // The single channel reverb of version 0.15 becomes the first effect.
        if effects == nil, let amount = insertReverb, amount > 0 {
            return [EffectSlot(type: .hall, isOn: true, mix: amount), EffectSlot(), EffectSlot()]
        }
        let saved = effects ?? []
        return (0..<3).map { $0 < saved.count ? saved[$0] : EffectSlot() }
    }
    var midiFx: MIDIEffectSlot { midiEffect ?? MIDIEffectSlot() }
}

/// Volume envelope of a channel over the sound's own (each value 0-1).
struct ChannelEnvelope: Codable, Equatable {
    var isOn = false
    var attack = 0.0, hold = 0.0, decay = 0.5, sustain = 1.0, release = 0.55
    static func seconds(_ v: Double, _ shortest: Double, _ longest: Double) -> Double {
        shortest * pow(longest / shortest, max(0, min(1, v)))
    }
    var attackSeconds: Double { Self.seconds(attack, 0.002, 4) }
    var decaySeconds: Double { Self.seconds(decay, 0.01, 4) }
    var releaseSeconds: Double { Self.seconds(release, 0.02, 6) }
    var holdSeconds: Double { hold * 2 }
}

enum EffectType: String, Codable, CaseIterable, Identifiable {
    case none, tone, cutoff, eq, compressor, chorus, delay, hall, space, shimmer, bitcrusher, rotator, pulse
    var id: String { rawValue }
    var label: String {
        switch self {
        case .none: "Vacío"
        case .tone: "Tono"
        case .cutoff: "Cutoff"
        case .eq: "Ecualizador"
        case .compressor: "Compresor"
        case .chorus: "Chorus"
        case .delay: "Delay"
        case .hall: "Reverb Sala"
        case .space: "Reverb Espacial"
        case .shimmer: "Shimmer"
        case .bitcrusher: "Bitcrusher"
        case .rotator: "Rotator"
        case .pulse: "Pulse"
        }
    }
    /// Fits a channel strip next to the knob.
    var shortLabel: String {
        switch self {
        case .hall: "Sala"
        case .space: "Espacio"
        case .bitcrusher: "Crusher"
        case .eq: "EQ"
        case .compressor: "Comp."
        default: label
        }
    }
    var defaultMix: Double { EffectSlot.defaults(self).mix }
    /// Effects that change the sound itself (in series) rather than adding to it.
    var isSerial: Bool { self == .tone || self == .cutoff || self == .eq || self == .compressor || self == .rotator || self == .pulse }
    /// The knobs this effect has; the first one is the knob on the channel strip.
    var parameters: [EffectParameter] {
        switch self {
        case .none: []
        case .tone: [.init(.a, "Tono", .tone)]
        case .cutoff: [.init(.a, "Cutoff", .hertz), .init(.b, "Resonancia", .percent), .init(.c, "Low filter", .lowCut)]
        case .chorus: [.init(.mix, "Mezcla", .percent), .init(.a, "Velocidad", .percent), .init(.b, "Profundidad", .percent)]
        case .pulse: [.init(.a, "Tiempo", .division), .init(.b, "Profundidad", .percent), .init(.c, "Suavidad", .percent)]
        case .eq: [.init(.a, "Graves", .decibels), .init(.b, "Medios", .decibels), .init(.c, "Agudos", .decibels)]
        case .compressor: [.init(.a, "Intensidad", .percent), .init(.mix, "Cantidad", .percent)]
        case .delay: [.init(.mix, "Volumen", .percent), .init(.a, "Tiempo", .division), .init(.b, "Repeticiones", .percent)]
        case .rotator: [.init(.a, "Velocidad", .speed), .init(.b, "Balance", .balance),
                        .init(.c, "Distancia", .percent), .init(.mix, "Mezcla", .percent)]
        default: [.init(.mix, "Mezcla", .percent)]
        }
    }
}

struct EffectParameter: Identifiable {
    enum Field { case mix, a, b, c }
    enum Format { case percent, decibels, tone, division, hertz, speed, balance, lowCut }
    let field: Field
    let name: String
    let format: Format
    var id: String { name }
    init(_ field: Field, _ name: String, _ format: Format) { self.field = field; self.name = name; self.format = format }

    func text(_ value: Double) -> String {
        switch format {
        case .percent: return "\(Int((value * 100).rounded()))%"
        case .decibels:
            let db = (value - 0.5) * 24
            return abs(db) < 0.25 ? "0 dB" : String(format: "%+.1f dB", db)
        case .tone:
            let amount = Int((abs(value - 0.5) * 200).rounded())
            return amount == 0 ? "Neutro" : value < 0.5 ? "Oscuro \(amount)" : "Brillante \(amount)"
        case .division: return EffectSlot.divisionNames[EffectSlot.divisionIndex(value)]
        case .speed: return value < 0.5 ? "Lenta" : "Rápida"
        case .lowCut:
            if value < 0.01 { return "Apagado" }
            let hz = EffectSlot.lowCutHz(value)
            return hz >= 1000 ? String(format: "%.1f kHz", hz / 1000) : "\(Int(hz.rounded())) Hz"
        case .balance:
            let pct = Int((value * 100).rounded())
            return pct == 50 ? "Centro" : value < 0.5 ? "Graves \(100 - pct)" : "Agudos \(pct)"
        case .hertz:
            let hz = EffectSlot.cutoffHz(value)
            return hz >= 1000 ? String(format: hz >= 10_000 ? "%.0f kHz" : "%.1f kHz", hz / 1000) : "\(Int(hz.rounded())) Hz"
        }
    }
}

struct EffectSlot: Codable, Equatable {
    var type: EffectType = .none
    var isOn: Bool = true
    var mix: Double = 0.35
    var a: Double? = nil
    var b: Double? = nil
    var c: Double? = nil

    /// Delay times, in beats of the song's tempo.
    static let divisions: [Double] = [0.25, 1.0 / 3.0, 0.5, 0.75, 1, 1.5, 2]
    static let divisionNames = ["1/16", "1/8 T", "1/8", "1/8 ·", "1/4", "1/4 ·", "1/2"]
    static func divisionIndex(_ value: Double) -> Int {
        max(0, min(divisions.count - 1, Int((value * Double(divisions.count - 1)).rounded())))
    }

    /// Cutoff knob (0-1) to Hz, 80 Hz to 20 kHz.
    static func cutoffHz(_ value: Double) -> Double { 80 * pow(20_000.0 / 80.0, max(0, min(1, value))) }
    /// Low filter knob (0-1) to Hz, 20 Hz to 2 kHz (0 = off).
    static func lowCutHz(_ value: Double) -> Double { 20 * pow(100.0, max(0, min(1, value))) }

    static func defaults(_ type: EffectType) -> EffectSlot {
        switch type {
        case .none: EffectSlot()
        case .tone: EffectSlot(type: type, mix: 1, a: 0.5)
        case .cutoff: EffectSlot(type: type, mix: 1, a: 0.7, b: 0.25, c: 0)
        case .pulse: EffectSlot(type: type, mix: 1, a: 0.33, b: 0.8, c: 0.3)
        case .eq: EffectSlot(type: type, mix: 1, a: 0.5, b: 0.5, c: 0.5)
        case .compressor: EffectSlot(type: type, mix: 1, a: 0.4)
        case .chorus: EffectSlot(type: type, mix: 0.5, a: 0.3, b: 0.5)
        case .delay: EffectSlot(type: type, mix: 0.3, a: 0.5, b: 0.42)
        case .hall: EffectSlot(type: type, mix: 0.35)
        case .space: EffectSlot(type: type, mix: 0.45)
        case .shimmer: EffectSlot(type: type, mix: 0.4)
        case .bitcrusher: EffectSlot(type: type, mix: 0.5)
        case .rotator: EffectSlot(type: type, mix: 1, a: 0, b: 0.5, c: 0.2)
        }
    }

    func value(_ field: EffectParameter.Field) -> Double {
        let d = EffectSlot.defaults(type)
        switch field {
        case .mix: return mix
        case .a: return a ?? d.a ?? 0.5
        case .b: return b ?? d.b ?? 0.5
        case .c: return c ?? d.c ?? 0.5
        }
    }

    mutating func set(_ field: EffectParameter.Field, _ value: Double) {
        let v = max(0, min(1, value))
        switch field {
        case .mix: mix = v
        case .a: a = v
        case .b: b = v
        case .c: c = v
        }
    }
}

enum MIDIEffectType: String, Codable, CaseIterable, Identifiable {
    case none, octaveUp, octaveDown, easyChord, arpeggiator
    var id: String { rawValue }
    var label: String {
        switch self {
        case .none: "Vacío"
        case .octaveUp: "Octava arriba"
        case .octaveDown: "Octava abajo"
        case .easyChord: "Acorde fácil"
        case .arpeggiator: "Arpegiador"
        }
    }
}

struct MIDIEffectSlot: Codable, Equatable {
    var type: MIDIEffectType = .none
    var isOn: Bool = true
    /// Arpeggiator speed: index into `rates`.
    var rate: Int? = nil
    static let rates: [Double] = [1, 0.5, 1.0 / 3.0, 0.25]     // in beats
    static let rateNames = ["1/4", "1/8", "1/8 T", "1/16"]
    var rateIndex: Int { max(0, min(3, rate ?? 3)) }
}

struct Song: Identifiable, Codable, Equatable {
    var id = UUID()
    var title: String
    var key: Int
    var first: Layer
    var second: Layer
    var extraLayers: [Layer]? = nil
    var notes: String? = nil
    var octave: Int? = nil
    var transpose: Int? = nil
    /// Beats per minute for the delay and the arpeggiator.
    var tempo: Int? = nil
    var bpm: Int { tempo ?? 72 }
    var octaveShift: Int { octave ?? 0 }
    var transposeShift: Int { transpose ?? 0 }
    /// Semitones added to every played note.
    var noteShift: Int { octaveShift * 12 + transposeShift }
    static let stripCategories = ["Pianos", "Pads", "Pianos", "Pads", "Pads", "Pads", "Synth", "Synth"]
    static let stripNames = ["PIANO", "PAD", "PIANO 2", "B. PAD", "SHIMMER", "H. PAD", "ARP", "LEAD"]
    static let extraDefaults: [Layer] = [
        Layer(instrument: .piano, volume: 0), Layer(instrument: .pad, volume: 0),
        Layer(instrument: .pad, volume: 0), Layer(instrument: .pad, volume: 0),
        Layer(instrument: .electric, volume: 0), Layer(instrument: .electric, volume: 0)
    ]
    var layers: [Layer] {
        [first, second] + (0..<6).map { index in
            let extras = extraLayers ?? []
            return index < extras.count ? extras[index] : Self.extraDefaults[index]
        }
    }
    mutating func setLayer(_ layer: Layer, at index: Int) {
        guard (0..<8).contains(index) else { return }
        if index == 0 { first = layer }
        else if index == 1 { second = layer }
        else {
            var extras = Array(layers.dropFirst(2))
            extras[index - 2] = layer
            extraLayers = extras
        }
    }
    static let starter: [Song] = [
        Song(title: "Piano + ambiente", key: 0,
             first: Layer(instrument: .piano, volume: 0.85),
             second: Layer(instrument: .pad, volume: 0.32)),
        Song(title: "Momento de oración", key: 7,
             first: Layer(instrument: .electric, volume: 0.75),
             second: Layer(instrument: .pad, volume: 0.48)),
        Song(title: "Cierre / ministración", key: 2,
             first: Layer(instrument: .pad, volume: 0.65),
             second: Layer(instrument: .piano, volume: 0.64))
    ]
}

enum MIDIAction: String, Codable, Hashable, CaseIterable, Identifiable {
    case master, layerOne, layerTwo, layerThree, layerFour, layerFive, layerSix, layerSeven, layerEight
    case padVolume, nextSong, previousSong, padToggle
    case octaveDown, octaveUp, transposeDown, transposeUp
    case panic, reverb, brightness
    case muteOne, muteTwo, muteThree, muteFour, muteFive, muteSix, muteSeven, muteEight
    case fxOne, fxTwo, fxThree, fxFour, fxFive, fxSix, fxSeven, fxEight, fxNine, fxTen, fxEleven, fxTwelve
    case fxVolume
    case rotatorSpeed
    case ignore
    var id: String { rawValue }
    var layerIndex: Int? {
        switch self {
        case .layerOne: 0
        case .layerTwo: 1
        case .layerThree: 2
        case .layerFour: 3
        case .layerFive: 4
        case .layerSix: 5
        case .layerSeven: 6
        case .layerEight: 7
        default: nil
        }
    }
    var muteIndex: Int? {
        switch self {
        case .muteOne: 0
        case .muteTwo: 1
        case .muteThree: 2
        case .muteFour: 3
        case .muteFive: 4
        case .muteSix: 5
        case .muteSeven: 6
        case .muteEight: 7
        default: nil
        }
    }
    /// Sound-effect pad 0-11.
    var fxIndex: Int? {
        let all: [MIDIAction] = [.fxOne, .fxTwo, .fxThree, .fxFour, .fxFive, .fxSix,
                                 .fxSeven, .fxEight, .fxNine, .fxTen, .fxEleven, .fxTwelve]
        return all.firstIndex(of: self)
    }
    /// Faders and knobs use the value; everything else acts once per press.
    var isContinuous: Bool { layerIndex != nil || [.master, .padVolume, .reverb, .brightness, .fxVolume].contains(self) }
    var group: String {
        if layerIndex != nil { return "Volumen de cada canal" }
        if muteIndex != nil { return "Activar / apagar canal" }
        if fxIndex != nil { return "Pads de efectos" }
        switch self {
        case .fxVolume: return "Pads de efectos"
        case .master, .padVolume, .reverb, .brightness, .rotatorSpeed: return "Volumen y efectos"
        case .ignore: return "Ignorados"
        default: return "Botones"
        }
    }
    var label: String {
        if let i = layerIndex { return "Volumen \(Song.stripNames[i])" }
        if let i = muteIndex { return "Activar / apagar \(Song.stripNames[i])" }
        if let i = fxIndex { return "Efecto \(i + 1)" }
        switch self {
        case .fxVolume: return "Volumen de los efectos"
        case .rotatorSpeed: return "Rotator: lenta / rápida"
        case .master: return "Volumen general"
        case .padVolume: return "Volumen del pad de tonalidad"
        case .reverb: return "Reverb"
        case .brightness: return "Brillo"
        case .nextSong: return "Canción siguiente"
        case .previousSong: return "Canción anterior"
        case .padToggle: return "Activar / detener pad de tonalidad"
        case .octaveDown: return "Bajar octava"
        case .octaveUp: return "Subir octava"
        case .transposeDown: return "Transponer -1"
        case .transposeUp: return "Transponer +1"
        case .panic: return "Pánico (cortar todo)"
        case .ignore: return "Ignorar (no hace nada)"
        default: return rawValue
        }
    }
}

/// One control of the MIDI keyboard tied to an action. channel -1 means any channel.
struct MIDIBinding: Codable, Hashable, Identifiable {
    var kind: String   // "cc" or "note"
    var channel: Int
    var number: Int
    var action: MIDIAction
    var id: String { "\(kind)-\(channel)-\(number)" }
    var controlLabel: String {
        let control = kind == "cc" ? "CC \(number)" : "Nota \(NoteName.label(number))\(number / 12 - 1)"
        return channel < 0 ? control : "\(control) · canal \(channel + 1)"
    }
    func matches(kind: String, channel: Int, number: Int) -> Bool {
        self.kind == kind && self.number == number && (self.channel < 0 || self.channel == channel)
    }
}

/// A message from the keyboard, shown in the MIDI monitor and used for learning.
struct MIDIEventInfo: Equatable {
    var kind: String
    var channel: Int
    var number: Int
    var value: Int
    var label: String {
        let control = kind == "cc" ? "CC \(number) = \(value)" : "Nota \(NoteName.label(number))\(number / 12 - 1) (\(number))"
        return "\(control) · canal \(channel + 1)"
    }
}

struct Session: Codable {
    var songs: [Song] = Song.starter
    var selected: UUID? = nil
    var assignments: [MIDIAction: Int] = [:]
    var master: Double = 0.8
    var padVolume: Double = 0.18
    var bufferMilliseconds: Int = 5
    var reverbAmount: Double? = nil
    var cutoffHz: Double? = nil
    var padSound: SoundRef? = nil
    var bindings: [MIDIBinding]? = nil
    var keyboardChannel: Int? = nil      // nil: every channel plays the piano (except percussion)
    var drumSound: SoundRef? = nil
    var drumChannel: Int? = nil          // 0-based; default 9 = channel 10
    var drumVolume: Double? = nil
    var soundOctaves: [String: Int]? = nil
    var hiddenSounds: [String]? = nil
    /// Categories chosen by hand in the library, by sound key.
    var soundCategories: [String: String]? = nil
    var percussionChannel: Int { drumChannel ?? 9 }
    /// The pad panel's second mode: twelve sound-effect pads (claps, cymbal swells, rain…).
    var fxPads: [FXPad]? = nil
    var fxVolume: Double? = nil
    var padPanelMode: Int? = nil         // 0 pads de tonalidad, 1 efectos
    /// Set once the sounds of early versions were cleared (never again after that,
    /// so an imported session keeps sounds that are still to be imported).
    var bundledCleanupDone: Bool? = nil
    var effectPads: [FXPad] {
        let saved = fxPads ?? []
        return (0..<12).map { $0 < saved.count ? saved[$0] : FXPad() }
    }
}

/// One sound-effect pad: an audio file copied into Documents/Efectos.
struct FXPad: Codable, Equatable {
    var file: String? = nil   // file name inside Documents/Efectos
    var name: String = ""
    var loops: Bool = false   // loops until tapped again (rain, swells), else plays once
    var volume: Double = 0.8
    var isEmpty: Bool { file == nil }
}

enum NoteName {
    static let names = ["C", "C♯", "D", "E♭", "E", "F", "F♯", "G", "A♭", "A", "B♭", "B"]
    static func label(_ value: Int) -> String { names[((value % 12) + 12) % 12] }
}

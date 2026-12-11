// The watch's sound effects (Settings -> Sound effects, on unless turned off;
// owner 2026-12-09: "a more authentic feel when you're moving between the
// pages and tapping and hitting things"): the sounds GoldenEye's own watch
// makes as it is used, here as this one is. A page turned beeps, and one turn
// in 32 crackles as the game's static does; a button that opens or picks
// something beeps; a setting changed sounds as a game option does; pressing
// Bond's watch sounds as the watch going up or down.
//
// The app ships none of the game's audio: the game renders the sounds from
// the player's own ROM with its own sound player (src/game/gevr_watchmusic.c)
// when this watch asks (GEVR_COMP_MODEL_SOUNDS: the state's soundsHash is not
// the one kept here, or in the menus none is kept). They come with the
// models' parts, about 25 KB, and are kept: the demo has them too.
import AVFoundation
import Foundation

/// GoldenEye's own sounds, by its numbers (bondconstants.h *_SFX), as the game sends them
enum GameSound: UInt16 {
    case beep = 159         // CAMERA_BEEP1_SFX: a page turned, a line chosen, a gun equipped
    case crackle = 236      // WATCH_STATIC_SFX: one page turn in 32
    case choose = 43        // OPTION_CHOOSE_SFX: an option changed
    case watchOn = 237      // WATCH_ON_SFX: the watch raised
    case watchOff = 238     // WATCH_OFF_SFX: ...and lowered
}

@MainActor
final class WatchSounds {
    static let shared = WatchSounds()
    /// GEVR_COMP_CMD_MODEL's item for the sounds (gevr_companion.h GEVR_COMP_MODEL_SOUNDS)
    static let item: UInt8 = 0xFC

    /// the game's soundsHash of the kept sounds, 0: none
    private(set) var hash: UInt16 = 0
    private var buffers: [UInt16: AVAudioPCMBuffer]?
    private var engine: AVAudioEngine?
    private var players: [AVAudioPlayerNode] = []
    private var nextPlayer = 0
    private var playedAt: [GameSound: Date] = [:]
    private var idle: Task<Void, Never>?
    private var away = false

    private static var file: URL? {
        guard let base = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask).first else { return nil }
        try? FileManager.default.createDirectory(at: base, withIntermediateDirectories: true)
        return base.appendingPathComponent("watch-sounds.bin")
    }

    private init() {
        hash = UInt16(truncatingIfNeeded: UserDefaults.standard.integer(forKey: "soundsHash"))
        if hash != 0, Self.file.map({ FileManager.default.fileExists(atPath: $0.path) }) != true { hash = 0 }
    }

    /// the game's file, kept under the hash it carries; false: not the sounds
    @discardableResult
    func store(_ data: Data) -> Bool {
        guard let parsed = Self.parse(data), let url = Self.file, (try? data.write(to: url, options: .atomic)) != nil else { return false }
        stop()
        buffers = nil
        hash = parsed.hash == 0 ? 1 : parsed.hash
        UserDefaults.standard.set(Int(hash), forKey: "soundsHash")
        return true
    }

    /// One of the game's sounds, now: when they are on and here. The same sound
    /// twice within 80 ms sounds once (a touch that also changes a setting).
    func play(_ sound: GameSound) {
        guard !away, WatchSettings.shared.soundEffects else { return }
        let now = Date()
        if let at = playedAt[sound], now.timeIntervalSince(at) < 0.08 { return }
        if buffers == nil, let url = Self.file, let data = try? Data(contentsOf: url) { buffers = Self.decode(data) }
        guard let buffer = buffers?[sound.rawValue], buffer.frameLength > 0, start(buffer.format) else { return }
        playedAt[sound] = now
        // a few players, so the static plays over the beep it came with
        let player = players[nextPlayer % players.count]
        nextPlayer += 1
        player.scheduleBuffer(buffer, at: nil, options: .interrupts)
        if !player.isPlaying { player.play() }
        // the engine stays up between touches, and goes after a quiet while
        idle?.cancel()
        idle = Task { @MainActor [weak self] in
            try? await Task.sleep(for: .seconds(8))
            if !Task.isCancelled { self?.stop() }
        }
    }

    /// the engine running, started when it is not (first, or the system stopped it)
    private func start(_ format: AVAudioFormat) -> Bool {
        if let engine, engine.isRunning { return true }
        stop()
        let session = AVAudioSession.sharedInstance()
        // the theme's playback session stands while it plays; else these are
        // the app's own sounds, which Silent Mode silences
        if !WatchMusic.shared.playing { try? session.setCategory(.ambient, mode: .default, options: []) }
        try? session.setActive(true)
        let engine = AVAudioEngine()
        let players = (0..<3).map { _ in AVAudioPlayerNode() }
        for player in players {
            engine.attach(player)
            engine.connect(player, to: engine.mainMixerNode, format: format)
        }
        engine.mainMixerNode.outputVolume = WatchSettings.shared.soundsGain
        do { try engine.start() } catch { return false }
        self.engine = engine
        self.players = players
        return true
    }

    /// Effects volume moved: the running engine takes it (the setting's chime is heard at it)
    func applyVolume() {
        engine?.mainMixerNode.outputVolume = WatchSettings.shared.soundsGain
    }

    private func stop() {
        idle?.cancel()
        idle = nil
        guard let engine else { return }
        players.forEach { $0.stop() }
        engine.stop()
        self.engine = nil
        players = []
        if !WatchMusic.shared.playing { try? AVAudioSession.sharedInstance().setActive(false, options: .notifyOthersOnDeactivation) }
    }

    /// The app leaving the screen, and back: away, the engine goes at once (an
    /// app watchOS suspends with audio running crackles, as the theme did)
    func setAway(_ isAway: Bool) {
        away = isAway
        if isAway { stop() }
    }

    // ---- the file ----

    private static func u16(_ d: Data, _ at: Int) -> Int { Int(d[d.startIndex + at]) | Int(d[d.startIndex + at + 1]) << 8 }
    private static func u32(_ d: Data, _ at: Int) -> Int { u16(d, at) | u16(d, at + 2) << 16 }

    /// the hash, rate and each sound's number and sample count, or nil
    static func parse(_ data: Data) -> (hash: UInt16, rate: Int, sounds: [(id: UInt16, samples: Int)])? {
        guard data.count >= 12, data.prefix(4) == Data("GEWS".utf8), data[data.startIndex + 4] == 1 else { return nil }
        let count = Int(data[data.startIndex + 5]), rate = u32(data, 8)
        guard (8000...48000).contains(rate), data.count >= 12 + 8 * count else { return nil }
        let sounds = (0..<count).map { (id: UInt16(u16(data, 12 + 8 * $0)), samples: u32(data, 16 + 8 * $0)) }
        let bytes = sounds.reduce(12 + 8 * count) { $0 + ($1.samples + 1) / 2 }
        guard data.count >= bytes else { return nil }
        return (UInt16(u16(data, 6)), rate, sounds)
    }

    /// each sound's IMA ADPCM (as the theme's, WatchMusic.decode) to a buffer
    static func decode(_ data: Data) -> [UInt16: AVAudioPCMBuffer]? {
        guard let (_, rate, sounds) = parse(data),
              let format = AVAudioFormat(commonFormat: .pcmFormatFloat32, sampleRate: Double(rate), channels: 1, interleaved: false)
        else { return nil }
        var out: [UInt16: AVAudioPCMBuffer] = [:]
        var at = 12 + 8 * sounds.count
        data.withUnsafeBytes { (raw: UnsafeRawBufferPointer) in
            let bytes = raw.bindMemory(to: UInt8.self)
            for sound in sounds {
                defer { at += (sound.samples + 1) / 2 }
                guard sound.samples > 0,
                      let buffer = AVAudioPCMBuffer(pcmFormat: format, frameCapacity: AVAudioFrameCount(sound.samples)),
                      let samples = buffer.floatChannelData?[0] else { continue }
                var predictor: Int32 = 0, index = 0
                for i in 0..<sound.samples {
                    let code = Int32(bytes[at + (i >> 1)] >> (i & 1 == 1 ? 4 : 0)) & 15
                    let step = WatchMusic.steps[index]
                    var delta = step >> 3
                    if code & 4 != 0 { delta += step }
                    if code & 2 != 0 { delta += step >> 1 }
                    if code & 1 != 0 { delta += step >> 2 }
                    predictor = max(-32768, min(32767, code & 8 != 0 ? predictor - delta : predictor + delta))
                    index = max(0, min(88, index + WatchMusic.indexStep[Int(code)]))
                    samples[i] = Float(predictor) / 32768
                }
                buffer.frameLength = AVAudioFrameCount(sound.samples)
                out[sound.id] = buffer
            }
        }
        return out
    }
}

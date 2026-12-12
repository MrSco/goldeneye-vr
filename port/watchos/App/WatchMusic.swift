// The pause music (Settings -> Pause music, owner 2026-12-06; on by default
// since 2026-12-11, muted in a game until the speaker unmutes it, at 80%):
// GoldenEye's watch theme on the watch's speaker while the game's watch is
// up, muted and back with the speaker button over the pages.
//
// The app carries none of the game's audio. The game renders the theme from
// the player's ROM (src/game/gevr_watchmusic.c) when this watch asks for it
// (the state's musicHash is not the one kept here); the iPhone app hands it
// over as one file (ios_watch.mm). It is kept in Application Support with
// its hash, so it comes once per ROM: GEVR_COMP_MODEL_MUSIC's layout, a
// 24-byte header and IMA ADPCM, an intro then the 3-minute repeat that loops.
import AVFoundation
import Foundation

@MainActor
final class WatchMusic: ObservableObject {
    static let shared = WatchMusic()

    /// the game's musicHash the kept music was asked under, 0: none
    @Published private(set) var hash: UInt16
    @Published private(set) var playing = false

    private var engine: AVAudioEngine?
    private var player: AVAudioPlayerNode?
    private var buffers: (intro: AVAudioPCMBuffer?, loop: AVAudioPCMBuffer)?

    private static var file: URL? {
        guard let base = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask).first else { return nil }
        try? FileManager.default.createDirectory(at: base, withIntermediateDirectories: true)
        return base.appendingPathComponent("watch-music.bin")
    }

    private init() {
        hash = UInt16(truncatingIfNeeded: UserDefaults.standard.integer(forKey: "musicHash"))
        if hash != 0, Self.file.map({ FileManager.default.fileExists(atPath: $0.path) }) != true { hash = 0 }
    }

    /// the game's file, kept under the hash the state carried; false: not music
    @discardableResult
    func store(_ data: Data, hash newHash: UInt16) -> Bool {
        guard Self.parse(data) != nil, let url = Self.file, (try? data.write(to: url, options: .atomic)) != nil else { return false }
        stop(fade: false)
        buffers = nil
        hash = newHash == 0 ? 1 : newHash
        UserDefaults.standard.set(Int(hash), forKey: "musicHash")
        return true
    }

    /// on while the game's watch is up and the music is wanted; off otherwise.
    /// An engine the system stopped (the app sent away, an interruption) is
    /// started again here, so the music comes back without a touch.
    func update(play: Bool) {
        if play {
            if playing && engine?.isRunning == true { return }
            stop(fade: false)
            start()
        } else if playing {
            stop(fade: true)
        }
    }

    private func start() {
        endFade()   // an old engine still fading (the app away mid-fade) goes now, unheard
        if buffers == nil, let url = Self.file, let data = try? Data(contentsOf: url) { buffers = Self.decode(data) }
        guard let buffers else { return }
        let session = AVAudioSession.sharedInstance()
        try? session.setCategory(.playback, mode: .default, options: [])
        try? session.setActive(true)
        let engine = AVAudioEngine(), player = AVAudioPlayerNode()
        engine.attach(player)
        engine.connect(player, to: engine.mainMixerNode, format: buffers.loop.format)
        engine.mainMixerNode.outputVolume = 0
        do { try engine.start() } catch { return }
        // GoldenEye's watch starts its theme from the top each time it comes up
        if let intro = buffers.intro { player.scheduleBuffer(intro, at: nil) }
        player.scheduleBuffer(buffers.loop, at: nil, options: .loops)
        player.play()
        self.engine = engine
        self.player = player
        playing = true
        ramp(engine, from: 0, to: WatchSettings.shared.musicGain, steps: 5) {}   // in without a click
    }

    /// Music volume moved: the playing theme takes it at once
    func applyVolume() {
        if playing, let engine { engine.mainMixerNode.outputVolume = WatchSettings.shared.musicGain }
    }

    /// an engine fading out, and what ends it
    private var fading: (engine: AVAudioEngine, finish: () -> Void)?

    /// off: faded (a cut clicks) over steps of 20 ms, or at once
    private func stop(fade: Bool, steps: Int = 12) {
        let wasPlaying = playing
        playing = false
        guard let engine, let player else { return }
        self.engine = nil
        self.player = nil
        endFade()
        let finish = {
            player.stop()
            engine.stop()
            if wasPlaying { try? AVAudioSession.sharedInstance().setActive(false, options: .notifyOthersOnDeactivation) }
        }
        guard fade && engine.isRunning else { finish(); return }
        fading = (engine, finish)
        ramp(engine, from: engine.mainMixerNode.outputVolume, to: 0, steps: steps) { [weak self] in
            if self?.fading?.engine === engine { self?.endFade() }
        }
    }

    private func endFade() {
        guard let fade = fading else { return }
        fading = nil
        fade.finish()
    }

    /// The engine's volume stepped every 20 ms. A ramp the app was suspended
    /// in (its steps late) ends there: its rest would play on the app's return
    /// (owner 2026-12-06: the fade-out was heard on reopening).
    private func ramp(_ engine: AVAudioEngine, from: Float, to: Float, steps: Int, then: @escaping () -> Void) {
        Task { @MainActor in
            let began = Date()
            for i in 1...steps {
                try? await Task.sleep(for: .milliseconds(20))
                if Date().timeIntervalSince(began) > 0.05 * Double(steps) + 0.3 { break }
                engine.mainMixerNode.outputVolume = from + (to - from) * Float(i) / Float(steps)
            }
            then()
        }
    }

    /// The app leaving the screen: the music fades out in a tenth of a second,
    /// as it starts to go, while the app still runs. watchOS suspends an app
    /// without a workout as it goes home, before the scene says background, and
    /// its audio crackles and cuts (owner 2026-12-06). update(play:) brings the
    /// theme back on return.
    func leave() {
        if playing { stop(fade: true, steps: 5) }
    }

    // ---- the file ----

    private static func u32(_ d: Data, _ at: Int) -> Int {
        (0..<4).reduce(0) { $0 | Int(d[d.startIndex + at + $1]) << (8 * $1) }
    }

    /// rate, intro and loop sample counts, or nil
    /// the theme's hash the game wrote in the header (bytes 6-7), 0 from a game before it
    static func carriedHash(_ data: Data) -> UInt16 {
        guard data.count >= 8 else { return 0 }
        return UInt16(data[data.startIndex + 6]) | UInt16(data[data.startIndex + 7]) << 8
    }

    static func parse(_ data: Data) -> (rate: Int, intro: Int, loop: Int)? {
        guard data.count >= 24, data.prefix(4) == Data("GEWM".utf8), data[data.startIndex + 4] == 1 else { return nil }
        let rate = u32(data, 8), intro = u32(data, 12), loop = u32(data, 16)
        guard (4000...48000).contains(rate), loop > 0, data.count >= 24 + (intro + loop + 1) / 2 else { return nil }
        return (rate, intro, loop)
    }

    static let steps: [Int32] = [   // IMA ADPCM (WatchSounds too)
        7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97,
        107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796,
        876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428,
        4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350,
        22385, 24623, 27086, 29794, 32767,
    ]
    static let indexStep: [Int] = [-1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8]

    /// IMA ADPCM to two buffers: the intro (nil when there is none) and the loop
    static func decode(_ data: Data) -> (intro: AVAudioPCMBuffer?, loop: AVAudioPCMBuffer)? {
        guard let (rate, intro, loop) = parse(data),
              let format = AVAudioFormat(commonFormat: .pcmFormatFloat32, sampleRate: Double(rate), channels: 1, interleaved: false),
              let introBuffer = AVAudioPCMBuffer(pcmFormat: format, frameCapacity: AVAudioFrameCount(max(intro, 1))),
              let loopBuffer = AVAudioPCMBuffer(pcmFormat: format, frameCapacity: AVAudioFrameCount(loop)),
              let introOut = introBuffer.floatChannelData?[0], let loopOut = loopBuffer.floatChannelData?[0] else { return nil }
        var predictor: Int32 = 0, index = 0
        data.withUnsafeBytes { (raw: UnsafeRawBufferPointer) in
            let bytes = raw.bindMemory(to: UInt8.self)
            for i in 0..<(intro + loop) {
                let code = Int32(bytes[24 + (i >> 1)] >> (i & 1 == 1 ? 4 : 0)) & 15
                let step = steps[index]
                var delta = step >> 3
                if code & 4 != 0 { delta += step }
                if code & 2 != 0 { delta += step >> 1 }
                if code & 1 != 0 { delta += step >> 2 }
                predictor = max(-32768, min(32767, code & 8 != 0 ? predictor - delta : predictor + delta))
                index = max(0, min(88, index + indexStep[Int(code)]))
                let sample = Float(predictor) / 32768
                if i < intro { introOut[i] = sample } else { loopOut[i - intro] = sample }
            }
        }
        introBuffer.frameLength = AVAudioFrameCount(intro)
        loopBuffer.frameLength = AVAudioFrameCount(loop)
        return (intro > 0 ? introBuffer : nil, loopBuffer)
    }
}

/// GEVR_COMP_CMD_MODEL's item for the music (gevr_companion.h GEVR_COMP_MODEL_MUSIC)
enum WatchMusicAsk {
    static let item: UInt8 = 0xFD
}

import CoreText
import SwiftUI

/// GoldenEye's own fonts on the watch (Settings, Font: Game): Bank Gothic, the
/// lettering of the game's watch and folders (its lower case small capitals),
/// and Zurich, the HUD's. The game traces the letters it draws now (the N64's,
/// the HD pack's or Bean's) into TrueType fonts (gevr_companion.c
/// compFontBuild) and sends them when asked, as it sends a model; each is kept
/// here, so the last game's letters stay outside a game, and registered for
/// this app only. Its name carries a hash of the letters: another art set is
/// another font, and a view asking for it by name gets the new one at once.
@MainActor
final class GameFonts: ObservableObject {
    static let shared = GameFonts()

    enum Which: Int, CaseIterable {
        case title = 0   // Bank Gothic (gevr_companion.h GEVR_COMP_FONT_TITLE)
        case text = 1    // Zurich (GEVR_COMP_FONT_TEXT)
    }

    /// each font's PostScript name, while it is registered
    @Published private(set) var names: [Int: String] = [:]
    private var fonts: [Int: CGFont] = [:]
    private var bytes: [Int: Data] = [:]

    private static var folder: URL? {
        guard let base = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask).first else { return nil }
        let dir = base.appendingPathComponent("fonts", isDirectory: true)
        try? FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true)
        return dir
    }

    private static func file(_ which: Int) -> URL? { folder?.appendingPathComponent("\(which).ttf") }

    private init() {
        for w in Which.allCases {
            if let url = Self.file(w.rawValue), let data = try? Data(contentsOf: url) { install(w.rawValue, data) }
        }
    }

    /// what a game sent: kept and put in place of the one before, unless it is the same
    func store(_ which: Int, _ data: Data) {
        guard Which(rawValue: which) != nil, data != bytes[which] else { return }
        guard install(which, data) else { return }
        if let url = Self.file(which) { try? data.write(to: url, options: .atomic) }
    }

    @discardableResult
    private func install(_ which: Int, _ data: Data) -> Bool {
        guard let provider = CGDataProvider(data: data as CFData), let font = CGFont(provider),
              let name = font.postScriptName as String? else { return false }
        if let old = fonts[which] { CTFontManagerUnregisterGraphicsFont(old, nil) }
        fonts[which] = nil
        names[which] = nil
        var error: Unmanaged<CFError>?
        // a font of that name already here (the same letters, registered before) is as good
        if !CTFontManagerRegisterGraphicsFont(font, &error), UIFont(name: name, size: 12) == nil { return false }
        fonts[which] = font
        bytes[which] = data
        names[which] = name
        return true
    }

    func has(_ which: Which) -> Bool { names[which.rawValue] != nil }

    func font(_ which: Which, size: CGFloat) -> Font? {
        names[which.rawValue].map { Font.custom($0, fixedSize: size) }
    }
}

/// a page's letters: the watch's own (a system font) or, with Font set to Game
/// and the game's here, the game's at the same size
private struct GameFontModifier: ViewModifier {
    @ObservedObject private var fonts = GameFonts.shared
    @ObservedObject private var settings = WatchSettings.shared
    let size: CGFloat
    let weight: Font.Weight
    let which: GameFonts.Which
    let design: Font.Design
    let digits: Bool
    let smallCaps: Bool

    func body(content: Content) -> some View {
        let system = Font.system(size: size, weight: weight, design: design)
        // the game's lower case: Bank Gothic's own small capitals, the watch's made so
        let watch = smallCaps ? system.lowercaseSmallCaps() : digits ? system.monospacedDigit() : system
        content.font(settings.gameFont ? fonts.font(which, size: size) ?? watch : watch)
    }
}

extension View {
    /// .font(.system(size:weight:design:)), or the game's own with Font: Game
    func gameFont(_ size: CGFloat, _ weight: Font.Weight = .bold, _ which: GameFonts.Which = .title,
                  design: Font.Design = .monospaced, digits: Bool = false, smallCaps: Bool = false) -> some View {
        modifier(GameFontModifier(size: size, weight: weight, which: which, design: design, digits: digits,
                                  smallCaps: smallCaps))
    }
}

import SwiftUI
import UIKit

/// One of the game's pictures (gevr_companion.h GEVR_COMP_ASK_PICTURE and
/// _PORTRAIT): the crosshair, the radar's disc, an arena's photo, a
/// character's portrait. The game draws it as its own screen does and the
/// renderer keeps its textured rectangles (the HD pack's or Bean's pictures in
/// place of the N64's) in a model's layout (ItemModel's): here they are put
/// back together where they were drawn, each at its texture's resolution.
final class GamePicture {
    let image: UIImage
    /// the N64's own small picture (hard pixels), or a bigger pack's (smoothed)
    let isSmall: Bool
    /// width / height as the game drew it
    let aspect: CGFloat

    static func crosshair() -> Int { AskKind.picture.key(0x00) }
    static func radarDisc() -> Int { AskKind.picture.key(0x01) }
    /// stage: LEVELID (GameState.stage)
    static func arena(_ stage: Int) -> Int { AskKind.picture.key(0x80 | (stage & 0x7F)) }
    /// character: mp_chr_setup's row (PlayerScore.character); nil the "?"
    static func portrait(_ character: Int?) -> Int { AskKind.portrait.key(character ?? 0xFF) }

    init?(_ data: Data) {
        let d = [UInt8](data)
        guard d.count >= 20, d[0] == 1 else { return nil }
        func u16(_ at: Int) -> Int { Int(d[at]) | Int(d[at + 1]) << 8 }
        func s16(_ at: Int) -> Int { Int(Int16(bitPattern: UInt16(u16(at)))) }
        func f32(_ at: Int) -> Double {
            Double(Float(bitPattern: UInt32(u16(at)) | UInt32(u16(at + 2)) << 16))
        }
        let textureCount = Int(d[2]), groupCount = Int(d[3])
        let centre = (f32(4), f32(8)), radius = f32(16)
        var at = 20
        var textures: [(px: [UInt8], w: Int, h: Int)] = []
        for _ in 0..<textureCount {
            guard at + 4 <= d.count else { return nil }
            let w = Int(d[at]), h = Int(d[at + 1]), flags = d[at + 2]
            at += 4
            guard w > 0, h > 0, at + w * h * 2 <= d.count else { return nil }
            var px = [UInt8](repeating: 0, count: w * h * 4)
            for i in 0..<(w * h) {
                let p = u16(at + i * 2)
                if flags & 16 != 0 {
                    px[i * 4] = UInt8((p >> 12) & 15) * 17
                    px[i * 4 + 1] = UInt8((p >> 8) & 15) * 17
                    px[i * 4 + 2] = UInt8((p >> 4) & 15) * 17
                    px[i * 4 + 3] = UInt8(p & 15) * 17
                } else {
                    px[i * 4] = UInt8(((p >> 11) & 31) * 255 / 31)
                    px[i * 4 + 1] = UInt8(((p >> 6) & 31) * 255 / 31)
                    px[i * 4 + 2] = UInt8(((p >> 1) & 31) * 255 / 31)
                    px[i * 4 + 3] = p & 1 != 0 ? 255 : 0
                }
            }
            at += w * h * 2
            textures.append((px, w, h))
        }
        // each rectangle (two triangles, six vertices): where it was drawn, and the part
        // of its texture it shows, turned as its texture coordinates run (GoldenEye's
        // run up the screen: its pictures are stored upside down)
        struct Rect { var x0, x1, y0, y1: Double; var tex: Int; var cols: Range<Int>; var rows: Range<Int>; var flipH, flipV: Bool }
        var rects: [Rect] = []
        for _ in 0..<groupCount {
            guard at + 4 <= d.count else { return nil }
            let texture = Int(d[at]), count = u16(at + 2)
            at += 4
            guard at + count * 14 <= d.count, count % 3 == 0 else { return nil }
            var verts: [(x: Double, y: Double, u: Double, v: Double)] = []
            for i in 0..<count {
                let v = at + i * 14
                verts.append((centre.0 + Double(s16(v)) / 32767 * radius, centre.1 + Double(s16(v + 2)) / 32767 * radius,
                              Double(s16(v + 6)) / 512, Double(s16(v + 8)) / 512))
            }
            at += count * 14
            guard texture < textures.count else { continue }
            let tex = textures[texture]
            for first in stride(from: 0, to: verts.count - 5, by: 6) {
                let vs = verts[first..<first + 6]
                let xs = vs.map(\.x), ys = vs.map(\.y), us = vs.map(\.u), vv = vs.map(\.v)
                func span(_ v: [Double], _ n: Int) -> Range<Int> {
                    let lo = Int((max(0, min(1, v.min() ?? 0)) * Double(n)).rounded())
                    let hi = Int((max(0, min(1, v.max() ?? 1)) * Double(n)).rounded())
                    return hi > lo ? lo..<hi : 0..<n
                }
                let top = ys.max() ?? 0, right = xs.max() ?? 0
                func mean(_ v: [Double]) -> Double { v.isEmpty ? 0 : v.reduce(0, +) / Double(v.count) }
                let flipV = mean(vs.filter { $0.y == top }.map(\.v)) > mean(vs.filter { $0.y != top }.map(\.v))
                let flipH = mean(vs.filter { $0.x == right }.map(\.u)) < mean(vs.filter { $0.x != right }.map(\.u))
                rects.append(Rect(x0: xs.min() ?? 0, x1: right, y0: ys.min() ?? 0, y1: top, tex: texture,
                                  cols: span(us, tex.w), rows: span(vv, tex.h), flipH: flipH, flipV: flipV))
            }
        }
        guard at == d.count, !rects.isEmpty else { return nil }
        // texels per unit on each axis (the positions' units are the screen's, not square)
        let sx = rects.map { Double($0.cols.count) / max(1e-6, $0.x1 - $0.x0) }.max() ?? 1
        let sy = rects.map { Double($0.rows.count) / max(1e-6, $0.y1 - $0.y0) }.max() ?? 1
        let left = rects.map(\.x0).min() ?? 0, top = rects.map(\.y1).max() ?? 0
        let width = max(1, Int(((rects.map(\.x1).max() ?? 0) - left) * sx + 0.5))
        let height = max(1, Int((top - (rects.map(\.y0).min() ?? 0)) * sy + 0.5))
        guard width <= 1024, height <= 1024 else { return nil }
        var canvas = [UInt8](repeating: 0, count: width * height * 4)
        for r in rects {
            let tex = textures[r.tex]
            let ox = Int((r.x0 - left) * sx + 0.5), oy = Int((top - r.y1) * sy + 0.5)
            let w = max(1, Int((r.x1 - r.x0) * sx + 0.5)), h = max(1, Int((r.y1 - r.y0) * sy + 0.5))
            for y in 0..<h where oy + y < height {
                for x in 0..<w where ox + x < width {
                    // nearest texel of the rectangle's part
                    var tx = x * r.cols.count / w, ty = y * r.rows.count / h
                    if r.flipH { tx = r.cols.count - 1 - tx }
                    if r.flipV { ty = r.rows.count - 1 - ty }
                    let from = ((r.rows.lowerBound + ty) * tex.w + r.cols.lowerBound + tx) * 4
                    let to = ((oy + y) * width + ox + x) * 4
                    canvas[to..<to + 4] = tex.px[from..<from + 4]
                }
            }
        }
        guard let provider = CGDataProvider(data: Data(canvas) as CFData),
              let cg = CGImage(width: width, height: height, bitsPerComponent: 8, bitsPerPixel: 32, bytesPerRow: width * 4,
                               space: CGColorSpaceCreateDeviceRGB(),
                               bitmapInfo: CGBitmapInfo(rawValue: CGImageAlphaInfo.last.rawValue),
                               provider: provider, decode: nil, shouldInterpolate: true, intent: .defaultIntent)
        else { return nil }
        image = UIImage(cgImage: cg)
        isSmall = textures.map { max($0.w, $0.h) }.max() ?? 0 <= 32
        // as drawn: the positions' units are the screen's, so the pixels' ratio is the rectangles' own
        aspect = CGFloat(width) / CGFloat(height)
    }
}

/// a picture of the game's, asked for when shown; nothing until it comes.
/// Opaque: the photos and portraits are intensity pictures (their alpha is
/// their brightness, drawn on the game's own dark screens), so they keep a
/// black ground under them.
struct GamePictureView: View {
    @EnvironmentObject var link: CompanionLink
    let key: Int
    var opaque = false

    var body: some View {
        Group {
            if let picture = link.pictures[key] {
                Image(uiImage: picture.image)
                    .resizable()
                    .interpolation(picture.isSmall ? .none : .medium)
                    .aspectRatio(picture.aspect, contentMode: .fit)
                    .background(opaque ? Color.black : Color.clear)
            } else {
                Color.clear
            }
        }
        .onAppear { link.wantModel(key) }
        .onChange(of: key) { _, now in link.wantModel(now) }
    }
}

/// a reading's symbol: the scope is the game's own crosshair once a game has
/// sent it (asked for when shown, in a game), any other an SF Symbol
struct GameSymbol: View {
    @EnvironmentObject var link: CompanionLink
    let symbol: String
    let size: CGFloat
    var weight: Font.Weight = .regular

    var body: some View {
        if symbol == "scope", let picture = link.pictures[GamePicture.crosshair()] {
            Image(uiImage: picture.image)
                .resizable()
                .interpolation(picture.isSmall ? .none : .medium)
                .aspectRatio(picture.aspect, contentMode: .fit)
                .frame(height: size * 1.2)
        } else {
            Image(systemName: symbol)
                .font(.system(size: size, weight: weight))
                .onAppear { if symbol == "scope" { link.wantModel(GamePicture.crosshair()) } }
        }
    }
}

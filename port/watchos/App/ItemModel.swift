import SceneKit
import SwiftUI
import UIKit

/// An item's 3D model as GoldenEye draws it on its watch's inventory page,
/// captured by the game's renderer (gevr_companion.h GevrCompanionModel,
/// docs/apple-watch.md): the triangles with the game's own shading in their
/// colours, the native textures, centred on the origin with radius 1, y up.
final class ItemModel {
    let item: Int
    let triangles: Int
    private let geometry: SCNGeometry
    /// how far it reaches up and down from the middle of its height (midY), and
    /// out from the axis it turns about
    private let reachY: Float, midY: Float, reachOut: Float
    /// how far it reaches along x either way: toward the camera when held side on
    private let sideThickness: Float
    /// an ammo icon's picture (item GEVR_COMP_MODEL_AMMO | weapon): its one
    /// rectangle's texture, turned as the rectangle draws it, and whether it is
    /// the N64's own small one (drawn with hard pixels) or a bigger pack's
    private(set) var picture: UIImage?
    private(set) var pictureIsSmall = true

    /// the ask for a weapon's ammo icon (gevr_companion.h GEVR_COMP_MODEL_AMMO)
    static func ammoIcon(_ weapon: Int) -> Int { 0x80 | weapon }
    static let pp7 = 4   // ITEM_WPPK: its 9 mm icon stands for ammo when no gun has counts

    init?(_ data: Data) {
        let d = [UInt8](data)
        guard d.count >= 20, d[0] == 1 else { return nil }
        func u16(_ at: Int) -> Int { Int(d[at]) | Int(d[at + 1]) << 8 }
        func s16(_ at: Int) -> Int16 { Int16(bitPattern: UInt16(u16(at))) }
        item = Int(d[1])
        let textureCount = Int(d[2]), groupCount = Int(d[3])
        var at = 20

        var firstTexture: (rgba: [UInt8], w: Int, h: Int)?
        var materials: [Int: SCNMaterial] = [:]
        var textureLight: [Int: Float] = [:]   // each texture's mean brightness, 0...1
        for t in 0..<textureCount {
            guard at + 4 <= d.count else { return nil }
            let w = Int(d[at]), h = Int(d[at + 1]), flags = d[at + 2]
            at += 4
            guard w > 0, h > 0, at + w * h * 2 <= d.count else { return nil }
            var rgba = [UInt8](repeating: 0, count: w * h * 4)
            for i in 0..<(w * h) {
                let p = u16(at + i * 2)
                if flags & 16 != 0 {   // RGBA4444
                    rgba[i * 4] = UInt8((p >> 12) & 15) * 17
                    rgba[i * 4 + 1] = UInt8((p >> 8) & 15) * 17
                    rgba[i * 4 + 2] = UInt8((p >> 4) & 15) * 17
                    rgba[i * 4 + 3] = UInt8(p & 15) * 17
                } else {               // RGBA5551
                    rgba[i * 4] = UInt8(((p >> 11) & 31) * 255 / 31)
                    rgba[i * 4 + 1] = UInt8(((p >> 6) & 31) * 255 / 31)
                    rgba[i * 4 + 2] = UInt8(((p >> 1) & 31) * 255 / 31)
                    rgba[i * 4 + 3] = p & 1 != 0 ? 255 : 0
                }
            }
            at += w * h * 2
            var sum = 0
            for i in 0..<(w * h) {
                sum += (Int(rgba[i * 4]) * 3 + Int(rgba[i * 4 + 1]) * 6 + Int(rgba[i * 4 + 2])) * Int(rgba[i * 4 + 3]) / 2550
            }
            textureLight[t] = Float(sum) / Float(w * h * 255)
            if t == 0 { firstTexture = (rgba, w, h) }
            let m = ItemModel.material()
            m.diffuse.contents = ItemModel.image(rgba, w, h)
            m.diffuse.wrapS = flags & 1 != 0 ? .clamp : flags & 4 != 0 ? .mirror : .repeat
            m.diffuse.wrapT = flags & 2 != 0 ? .clamp : flags & 8 != 0 ? .mirror : .repeat
            materials[t] = m
        }

        var positions: [SCNVector3] = [], uvs: [CGPoint] = [], colours: [Float] = []
        var light: Float = 0
        var elements: [SCNGeometryElement] = [], elementMaterials: [SCNMaterial] = []
        for _ in 0..<groupCount {
            guard at + 4 <= d.count else { return nil }
            let texture = Int(d[at]), count = u16(at + 2)
            at += 4
            guard at + count * 14 <= d.count, count % 3 == 0 else { return nil }
            let first = positions.count
            for i in 0..<count {
                let v = at + i * 14
                positions.append(SCNVector3(Float(s16(v)) / 32767, Float(s16(v + 2)) / 32767, Float(s16(v + 4)) / 32767))
                uvs.append(CGPoint(x: Double(s16(v + 6)) / 512, y: Double(s16(v + 8)) / 512))
                colours += [Float(d[v + 10]) / 255, Float(d[v + 11]) / 255, Float(d[v + 12]) / 255, Float(d[v + 13]) / 255]
                light += (Float(d[v + 10]) * 0.3 + Float(d[v + 11]) * 0.6 + Float(d[v + 12]) * 0.1) / 255
                    * (textureLight[texture] ?? 1)
            }
            at += count * 14
            elements.append(SCNGeometryElement(indices: (0..<count).map { UInt32(first + $0) }, primitiveType: .triangles))
            elementMaterials.append(materials[texture] ?? ItemModel.material())
        }
        guard at == d.count, !positions.isEmpty else { return nil }
        triangles = positions.count / 3
        if item >= 0x80 && item < 0xFD, let tex = firstTexture {
            // the part of the texture the game's rectangle covers (its texture is
            // padded: GoldenEye's 9mm round is 5 of its 8 texels across, and an HD or
            // XBLA picture keeps those proportions), turned as the rectangle's texture
            // coordinates run: GoldenEye's run up the screen (its icons are stored
            // upside down), so the side the top edge samples goes on top
            let ys = positions.map(\.y), xs = positions.map(\.x)
            func span(_ v: [CGFloat], _ n: Int) -> Range<Int> {
                let lo = Int((max(0, min(1, v.min() ?? 0)) * CGFloat(n)).rounded())
                let hi = Int((max(0, min(1, v.max() ?? 1)) * CGFloat(n)).rounded())
                return hi > lo ? lo..<hi : 0..<n
            }
            let cols = span(uvs.map(\.x), tex.w), rows = span(uvs.map(\.y), tex.h)
            let top = ys.max() ?? 0, right = xs.max() ?? 0
            let vTop = zip(positions, uvs).filter { $0.0.y == top }.map { $0.1.y }
            let vBottom = zip(positions, uvs).filter { $0.0.y != top }.map { $0.1.y }
            let uRight = zip(positions, uvs).filter { $0.0.x == right }.map { $0.1.x }
            let uLeft = zip(positions, uvs).filter { $0.0.x != right }.map { $0.1.x }
            func mean(_ v: [CGFloat]) -> CGFloat { v.isEmpty ? 0 : v.reduce(0, +) / CGFloat(v.count) }
            let flipV = mean(vTop) > mean(vBottom), flipH = mean(uRight) < mean(uLeft)
            let w = cols.count, h = rows.count
            var px = [UInt8](repeating: 0, count: w * h * 4)
            for y in 0..<h {
                for x in 0..<w {
                    let sx = cols.lowerBound + (flipH ? w - 1 - x : x), sy = rows.lowerBound + (flipV ? h - 1 - y : y)
                    let from = (sy * tex.w + sx) * 4
                    px[(y * w + x) * 4 ..< (y * w + x) * 4 + 4] = tex.rgba[from ..< from + 4]
                }
            }
            picture = ItemModel.image(px, w, h)
            pictureIsSmall = max(w, h) <= 32
        }
        // the game's shading brought up for a small screen, a dark gun the most;
        // a light one (the N64 controller, the Touch pair) not past white
        let gain = CGFloat(min(1.7, max(1.0, 0.5 / max(light / Float(positions.count), 0.01))))
        for m in elementMaterials { m.diffuse.intensity = gain }
        let ys = positions.map(\.y)
        midY = ((ys.max() ?? 0) + (ys.min() ?? 0)) / 2
        reachY = max(0.05, ((ys.max() ?? 1) - (ys.min() ?? -1)) / 2)
        reachOut = max(0.05, positions.map { ($0.x * $0.x + $0.z * $0.z).squareRoot() }.max() ?? 1)
        sideThickness = max(0.02, positions.map { abs($0.x) }.max() ?? 0.1)
        let colourData = colours.withUnsafeBufferPointer { Data(buffer: $0) }
        let colourSource = SCNGeometrySource(data: colourData, semantic: .color, vectorCount: positions.count,
                                             usesFloatComponents: true, componentsPerVector: 4, bytesPerComponent: 4,
                                             dataOffset: 0, dataStride: 16)
        geometry = SCNGeometry(sources: [SCNGeometrySource(vertices: positions),
                                         SCNGeometrySource(textureCoordinates: uvs), colourSource],
                               elements: elements)
        geometry.materials = elementMaterials
    }

    /// as the game's watch draws it: its own shading, both faces (the watch draws
    /// shells open at the back), and a little of the watch's green so that a
    /// black gun shows on the black screen
    private static func material() -> SCNMaterial {
        let m = SCNMaterial()
        m.lightingModel = .constant
        m.diffuse.contents = UIColor.white
        m.diffuse.minificationFilter = .linear
        m.diffuse.magnificationFilter = .linear
        m.emission.contents = UIColor(BondPalette.lcd)
        m.emission.intensity = 0.1
        m.isDoubleSided = true
        return m
    }

    /// on the Game watch look, as GoldenEye's watch shows its items: the model
    /// in the screen's green, its shading kept. Opaque: see-through, a model's
    /// inner faces (both sides drawn) muddied it into a blob.
    private static func hologram(_ geometry: SCNGeometry) -> SCNGeometry {
        guard let copy = geometry.copy() as? SCNGeometry else { return geometry }
        copy.materials = geometry.materials.map { m in
            let h = (m.copy() as? SCNMaterial) ?? m
            h.multiply.contents = UIColor(red: 0.36, green: 0.86, blue: 0.32, alpha: 1)   // a white controller not past full green
            h.emission.contents = UIColor(red: 0.0, green: 0.35, blue: 0.02, alpha: 1)
            h.emission.intensity = 0.12
            return h
        }
        return copy
    }

    private static func image(_ rgba: [UInt8], _ w: Int, _ h: Int) -> UIImage? {
        guard let provider = CGDataProvider(data: Data(rgba) as CFData),
              let cg = CGImage(width: w, height: h, bitsPerComponent: 8, bitsPerPixel: 32, bytesPerRow: w * 4,
                               space: CGColorSpaceCreateDeviceRGB(),
                               bitmapInfo: CGBitmapInfo(rawValue: CGImageAlphaInfo.last.rawValue),
                               provider: provider, decode: nil, shouldInterpolate: true, intent: .defaultIntent)
        else { return nil }
        return UIImage(cgImage: cg)
    }

    /// a scene of its own for each view, the geometry shared: side on, turning
    /// about y as the game's watch turns it, as big as the view (width / height
    /// aspect) lets it be at every turn. Still: the mission status page's side
    /// shot, held (options.c draw_current_hand_item_and_ammo: the camera on the
    /// item's +x, so a gun's barrel points left and its grip right)
    func makeScene(aspect: CGFloat, still: Bool = false) -> (scene: SCNScene, camera: SCNNode) {
        let scene = SCNScene()
        let hologram = BondPalette.gameWatch
        scene.background.contents = hologram ? UIColor(BondPalette.screen) : UIColor.black   // SceneView draws opaque
        let turn = SCNNode()
        let model = SCNNode(geometry: hologram ? ItemModel.hologram(geometry) : geometry)
        // a gun's barrel across the screen at first; a controller face on, as the game's page has it
        let controller = item == ControllerModel.touch || item == ControllerModel.joypad
        model.eulerAngles.y = controller ? 0 : still ? -.pi / 2 : .pi / 2
        model.position.y = -midY          // its height about the middle of the view
        turn.addChildNode(model)
        if !still { turn.runAction(.repeatForever(.rotateBy(x: 0, y: .pi * 2, z: 0, duration: 7))) }
        scene.rootNode.addChildNode(turn)
        let camera = SCNNode()
        camera.camera = SCNCamera()
        camera.camera?.fieldOfView = 30
        camera.camera?.projectionDirection = .vertical
        camera.camera?.zNear = 0.05
        fit(camera, aspect: aspect, still: still)
        scene.rootNode.addChildNode(camera)
        return (scene, camera)
    }

    /// the camera back as far as the view's shape needs; again whenever the
    /// view changes size (a sheet lays out small while it slides in)
    func fit(_ camera: SCNNode, aspect: CGFloat, still: Bool = false) {
        let t = tan(Float(camera.camera?.fieldOfView ?? 30) / 2 * .pi / 180)
        // the part turned toward the camera is reachOut nearer than the axis;
        // held side on, only the item's thickness (its x, turned to face us) is
        let toward = still ? sideThickness : reachOut
        let distance = max(reachOut * 1.08 / (t * Float(max(aspect, 0.3))), reachY * 1.1 / t) + toward
        camera.position = SCNVector3(0, still ? 0 : distance * 0.05, distance)   // still: straight from the side
        camera.look(at: SCNVector3(0, 0, 0))
    }
}

/// An item's model turning, or nothing until it has come (the page asks for
/// it). Still: held side on and see-through, as the mission status page shows
/// the gun in hand.
struct ItemModelView: View {
    @EnvironmentObject var link: CompanionLink
    let item: Int
    var still = false

    var body: some View {
        Group {
            if let model = link.models[item] {
                GeometryReader { g in
                    ItemModelScene(model: model, aspect: g.size.height > 0 ? g.size.width / g.size.height : 1, still: still)
                }
                // the scene is drawn opaque on the page's own background, so the
                // whole view faded is the model see-through: only its front faces,
                // no muddle of the inner ones (the game's page shows the watch through it)
                .opacity(still ? 0.7 : 1)
                .id(item)
            } else {
                Color.clear
            }
        }
        .onAppear { link.wantModel(item) }
        .onChange(of: item) { _, now in link.wantModel(now) }
    }
}

private struct ItemModelScene: View {
    let model: ItemModel
    let aspect: CGFloat
    var still = false
    @State private var made: (scene: SCNScene, camera: SCNNode)?

    var body: some View {
        Group {
            if let made {
                SceneView(scene: made.scene, pointOfView: made.camera, options: [], preferredFramesPerSecond: 30)
            } else {
                Color.clear
            }
        }
        .onAppear { if made == nil { made = model.makeScene(aspect: aspect, still: still) } }
        .onChange(of: aspect) { _, now in if let made { model.fit(made.camera, aspect: now, still: still) } }
    }
}

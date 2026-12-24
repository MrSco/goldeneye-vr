# Bean parity backlog

What Dab's Mod (`other_projects/dabs-mod`) does for Project Bean that the port
does not yet. Rewritten 2026-11-19 from a code audit of every Dab Bean pass and
of the 2026-10-14 list (the October list had gone stale: shipped items were never
deleted and some never-done ones looked handled). Each line was checked by Dab's
name and by behaviour. Nothing here was checked on a headset. One line an item;
delete a line when it ships. Sorted by what a player sees, most first.

References: gb = `port/src/gebean.c`, gbs = `port/src/gebeanstage.c`,
xm = `port/src/xblamesh.c`, all Dab's. Size S/M/L.

## Missing

- **Throat gaps** (gb `beanAddNeckTube`; xm `xblaMeshCollarUnderHead`,
  `xblaMeshHeadTubeOn`): a head cut off a high collar on a body cut lower
  (Bond's tuxedo head on the Russian guard) leaves the throat open. M

## Partial

- **Grenade or mine left in hand after a throw** (gb toggled lists): same
  mechanism as Dab's; needs a headset check. S

## Declined (the user's call)

- N64 brightness match (gbs `matchN64Brightness`): the user sees no brightness problem (2026-11-19).

## Not Dab fixes (port-only gaps, no Dab code to port)

- Rocket-launcher sight screen and taser arc: Dab too shows live screens on
  parts 0-3 only.

## Shipped

Room culling for GoldenEye's own cameras; corpse fade, scorch and crumple; node
mode; boot sequence; Bean HD fill; paintUnlit; plain white decals and faces;
level cut-out clamps (both of clampCutouts' clauses: the fading lamp cone, #441); doorway gaps, reveals and slots; markBacked and markFights
(f9ad4446); markDecals; markShadows; markWaterPictures and the water slide; room
dealing; hidden rooms not drawn; release sky table and cap fade; release and CE
fog; scrolling pictures; tinted glass; third-person muzzle flash; cut-out edge
bleed; tree UVs; vertex drops; markUnderSea, Frigate's hull reflection
(bbd5ff40); the monitors' pictures (DAB gemonitor.c); shots against HD props (DAB xblaMeshObjShotTest, 31754136); shot-out lamps darken HD rooms (DAB gelights.c, not yet seen on screen); HD props, guards and held models take no floor-tile shade, as the release draws them (texel times baked vertex colour; DAB's Xenia shader log, ge-bean.md "The release's lighting"; Dam's server-room chairs, #441); first-person HD muzzle-flash cards (DAB fpBuildCards); mirrored gun lettering (DAB beanFixLettering); hat seating on HD heads (DAB xblaMeshHatSeat); seam weld and neck weights on HD bodies and heads; the sky colour under the dome (DAB gebeanSkyRender's fill); hidden native rooms stop no shot (DAB shotGeRooms); GoldenEye's water leaves in rooms Bean leaves dry (DAB fileWaterLeaves; Egyptian's pool); lettering painted on black made clear (DAB beanKeyStencil); sphere-mapped prop draws without UVs get the map's lookup (DAB beanSphereUv; not yet seen on screen); opaque twins the release never shows left out (DAB dropTwins); a shot-out door pane goes with GoldenEye's glass (DAB xblamesh fade toggle; not yet seen on screen); surfaces GoldenEye draws without fog drawn without it (DAB nofog); the truck's dual rear wheels (DAB beanDoubleWheels); the KF7's front sight on the bore (DAB fpMendVertex); props' cut-out cards sampled clamped (DAB beanClampCards); the crypt block's repaint and end faces, the cell doors' and table's colours (DAB beanRepaints, beanVertexColourFixes); alpha-tested level faces that never pass left out (DAB alphaTested); a model Bean draws takes its near detail level (DAB modelDistanceIsFullDetail); shots against the HD bodies where the boxes miss (DAB xblaMeshHitTest); the Community Edition's stage data fixes on every look (DAB g_RomPatches; Surface's Klobb pair at the right bytes); props the game draws on top keep it (Cuba's plants; the hands keep their depth); rooms and props drawn until the HD fog is whole (DAB's raised far plane, through the port's cull tests); the backdrop fogged by its distance from the eye (DAB takeBackdrop; its separate pass not needed, nothing is cut by distance here); a skinned list's glass after its solid parts and soft cut-outs as a core and a fringe (DAB softspan; the release's HD heads have no soft hair, their lenses are glass); faces over another room's space drawn culled (DAB markOverlaps); Aztec's armour closet kept out: room 45 and room 18 drawn by the portal walk, props beside the closet hidden from inside it; Mines stick to the HD surface: a mine landing on a prop or door moves out to (or in to) the HD mesh's face within 40 units; CE HD sea picture: the Community Edition's 512x512 new/texture/bg/water1 and water2 repaint the sea's images on their 32-texel tile; Held-gun nudge: Bean's RPG-7 and Moonraker held by the grip on the game's held model (DetailedGuns off); Dam fog from the player prop's z in world units, as the release's environment tick reads it (default.xex 0x82118168, player +0x5bc; DAB reads the camera's height, which left the spawn's fog at 80000, #433); Community Edition colour/UV fixes on retail copies: Dab's generated byte patches (gevr_bean_cefixes.h) and the stool's seat rim UVs; the release's own briefing folder, its walletbond mesh over GoldenEye's 46 list nodes (DAB geFolderBeanBuild, #435; the file select's four folders stay GoldenEye's, repainted: the release has no such screen), its nodes drawn back to front as its depth-less lists need, the crest where the release puts it, stretched across a 16:9 screen as the release draws it (GoldenEye's pillarbox with Bean off), the release's front-end font at its own glyph advance and spacing, and the main menu's rows, A hint and tab buttons where the release has them.

Not needed in the port: DAB's cartRows (its casing fits are on Perfect Dark's
models; the port's sit on GoldenEye's own within 0.1 to 0.4 units, the shell's rim
with GoldenEye's, and Dab's shell flip put it 13.5 off); weldVertices, markDecalLifts and markDecalCorners and
the far-off triangle moves (Dab's s16 room vertices; the port's are floats);
the CCTV lens test (the port's shots use N64 geometry); Dab's tile and texture
table readers and native water (GoldenEye does its own).

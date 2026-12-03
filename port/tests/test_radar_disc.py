"""The multiplayer radar's dark disc draws (#377: only the dots and the gauges showed).

Two causes, both needed for the disc:
- fast3d sized a texture rectangle's picture by the block that was loaded, not
  the tile: the radar's 32x32 picture comes with its mip levels as one block,
  42 rows, so the rectangle showed the top 32/42 stretched. A rectangle from a
  block is now capped to the tile's masks, as a triangle's already was.
- the disc is a palette (CI8) picture and microcode_constructor turns the
  palette lookup off, so each texel's index was its alpha: 4-48% opacity, all
  but invisible on dark rock. The lookup is turned back on for the disc, as
  Dab's Mod draws it (gehud.c), a solid disc at the prim colour's 0xA0.

Checks both in the source: the order of the radar's commands, and the cap.
"""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def main():
    radar = (ROOT / "src/game/radar.c").read_text(encoding="utf-8")
    start = radar.index("Gfx *display_red_blue_on_radar(Gfx *DL)")
    radar = radar[start:]
    select = radar.index("texSelect(&DL, mpradarimages")
    ucode = radar.index("DL = microcode_constructor(DL);", select)
    lut = radar.find("gDPSetTextureLUT(DL++, G_TT_RGBA16);", ucode)
    rect = radar.index("gSPTextureRectangle(", ucode)
    assert 0 < lut < rect, "the disc is drawn with its palette looked up (after microcode_constructor turns it off)"

    gfx = (ROOT / "port/fast3d/gfx_pc.cpp").read_text(encoding="utf-8")
    cap = re.search(r"if \(rdp\.texture_tile\[tile\]\.from_block\s*\|\|\s*\(is_rect && !rdp\.loaded_texture\[rdp\.texture_tile\[tile\]\.tmem\]\.loaded_by_tile\)\)\s*gevr_cap_to_mask\(", gfx)
    assert cap, "a texture rectangle loaded from a block is capped to its tile's masks"
    ci4 = gfx[gfx.index("static void import_texture_ci4("):]
    ci4 = ci4[:ci4.index("gevr_upload_native(")]
    assert re.search(r"if \(!loaded_texture\.loaded_by_tile\)\s*gevr_cap_to_mask\(", ci4), \
        "a palette (CI4) rectangle uploads what its UVs are scaled by: the block cut to the masks"
    print("radar disc: palette looked up, the rectangle sized by its tile")


if __name__ == "__main__":
    main()

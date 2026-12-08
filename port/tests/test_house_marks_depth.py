"""The marks on the real house (bullet holes, blood, scorches; gevr_house_decal.h) lie exactly on
the see-through surfaces that write the house's depth (gevrHouseOccludeDepth). Drawn with the
plain decal offset they fought those surfaces in the headset: bands that moved with the head and
cut the marks at the edge of the view (owner 2026-12-08). They take the depth band GoldenEye's
own impacts take (explosion.c, VR_IMPACT_DL_*), and a scorch, which texSelect does not draw as a
decal, sits a little off its surface as GoldenEye's own scorch does.

The fight only shows on the headset's depth buffer, so this checks the draw list's source."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
setup = (ROOT / "src/game/gevr_house_setup.c").read_text(encoding="utf-8")
explosion = (ROOT / "src/game/explosion.c").read_text(encoding="utf-8")
pc = (ROOT / "port/fast3d/gfx_pc.cpp").read_text(encoding="utf-8")


def body(text, signature):
    """The function's text, from its signature to its closing brace at column 0."""
    start = text.index(signature)
    return text[start:text.index("\n}\n", start)]


BEGIN, END = "gDPNoOpTag(gdl++, 0x56610000);", "gDPNoOpTag(gdl++, 0x56610001);"
# the tags are the ones fast3d reads as the impacts' band, and GoldenEye's impacts use them
assert "VR_IMPACT_DL_BEGIN" in pc and "gevrImpactDl = tag_w1 == VR_IMPACT_DL_BEGIN;" in pc
assert "0x56610000);   /* VR_IMPACT_DL_BEGIN" in explosion

draw = body(setup, "static Gfx *houseDrawDecals(")
loop = draw.index("for (i = 0; i < GEVR_HOUSE_DECALS; i++)")
tri = draw.index("gSP2Triangles(", loop)
assert BEGIN in draw and draw.index(BEGIN) < loop, "the house's marks are drawn outside the impacts' depth band"
assert END in draw and draw.index(END) > tri, "the band is shut before the house's last mark"
assert draw.count(BEGIN) == 1 and draw.count(END) == 1
# every way out after the band opens shuts it: no return between the two
assert "return" not in draw[draw.index(BEGIN):draw.index(END)]

# the marks are texSelect'ed in a decal mode (z mode 2): GoldenEye's own impact table
mark = body(setup, "void gevrHouseMarkAt(")
corners = [line for line in mark.splitlines() if "gevrHouseDecalCorners(" in line]
assert len(corners) == 1
assert "GEVR_HOUSE_MARK_SCORCH ?" in corners[0] and "0.0f, c);" in corners[0], \
    "a scorch is drawn on its surface, where it fights it"
print("house marks: in the impacts' depth band, the scorch off its surface")

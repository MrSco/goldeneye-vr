"""A reset memory pool takes its pictures out of the renderer's cache (#380).

"Data bacf up", "Ms.Blacf": online on Windows (v0.5.32) a lowercase k drew as
an f. fast3d keeps each upload by the picture's address and shape
(gfx_texture_cache_lookup), with no look at its bytes. Every stage load puts
the two fonts back into the stage pool (textrelated.c load_font_tables,
gevr_romswap.c gevrRomSwapFont), wherever the pool has got to, and Zurich's k
and f (Bank Gothic's too) are both 8 texels wide padded, 12 (7) high: a k that
landed where an earlier stage's f was drew that f. image.c already dropped
the upload at each picture it loads; the fonts never went through it. Now
memp.c's mempResetBank drops every upload read from the bank.

Builds the production erase (gfx_pc.cpp gfx_texture_cache_erase_range) with
the production cache types (gfx_pc.h) and runs the stage-to-stage sequence;
checks in the source that a bank reset reaches it.
"""
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def text(path):
    return (ROOT / path).read_text(encoding="utf-8").replace("\r\n", "\n")


def function(source, signature):
    start = source.index(signature)
    return source[start:source.index("\n}\n", start) + 3]


def main():
    header = text("port/fast3d/gfx_pc.h")
    types = header[header.index("struct TextureCacheKey {"):]
    types = types[:types.index("};", types.index("struct TextureCacheMapIter {")) + 2]
    gfx = text("port/fast3d/gfx_pc.cpp")
    erase = function(gfx, "static size_t gfx_texture_cache_erase_range(")

    fixture = r"""
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <list>
#include <unordered_map>
#include <vector>
/* TYPES */
/* ERASE */
static TextureCacheMap map;
static std::list<TextureCacheMapIter> lru;
static std::vector<uint32_t> freeIds;

/* fast3d's key for a font glyph: I8, padded width, the tile's pitch */
static TextureCacheKey glyph(const uint8_t *at, uint32_t w, uint32_t h) {
    TextureCacheKey key = { at, {}, 4 /* G_IM_FMT_I */, 1 /* G_IM_SIZ_8b */, 0, 0, 0 };
    key.width = w; key.height = h; key.source_pitch = w;
    return key;
}

/* gfx_texture_cache_lookup's miss: a new entry at the back of the LRU */
static void upload(const TextureCacheKey &key, uint32_t id) {
    auto it = map.insert(std::make_pair(key, TextureCacheValue())).first;
    it->second.texture_id = id;
    it->second.lru_location = lru.insert(lru.end(), { it });
}

static uint32_t drawn(const TextureCacheKey &key) {
    auto it = map.find(key);
    return it == map.end() ? 0 : it->second.texture_id;
}

int main() {
    /* the bank with memory either side of it */
    static uint8_t arena[256 + (1 << 16) + 256];
    uint8_t *const stagePool = arena + 256, *const elsewhere = arena;
    const uint8_t *lo = stagePool, *hi = stagePool + (1 << 16);

    /* the title stage: Zurich's f (5 wide, 8 padded, 12 high) drawn in the briefing */
    const uint8_t *titleF = stagePool + 0x7f34;
    upload(glyph(titleF, 8, 12), 7);
    upload(glyph(stagePool + 0x1000, 16, 16), 8);    /* another stage picture */
    upload(glyph(elsewhere, 8, 12), 9);              /* not the pool's: kept */
    upload(glyph(hi, 8, 12), 10);                    /* just past it: kept */

    /* the next stage's fonts start 0x210 lower: its k (6 wide, 8 padded) is where f was */
    const TextureCacheKey nextK = glyph(titleF, 8, 12);
    assert(drawn(nextK) == 7);   /* the bug: the cache answers with the title's f */

    /* memp.c mempResetBank(MEMPOOL_STAGE) -> video.c -> gfx_texture_cache_delete_range */
    assert(gfx_texture_cache_erase_range(map, lru, freeIds, lo, hi) == 2);
    assert(drawn(nextK) == 0);   /* a miss: k is uploaded from its own bytes */
    assert(drawn(glyph(elsewhere, 8, 12)) == 9 && drawn(glyph(hi, 8, 12)) == 10);
    assert(map.size() == 2 && lru.size() == 2);
    assert(freeIds.size() == 2 && ((freeIds[0] == 7 && freeIds[1] == 8) || (freeIds[0] == 8 && freeIds[1] == 7)));
    for (const TextureCacheMapIter &node : lru) {   /* the LRU only holds live entries */
        assert(map.find(node.it->first) != map.end());
    }

    /* an empty range and a reset of an empty cache change nothing */
    assert(gfx_texture_cache_erase_range(map, lru, freeIds, lo, lo) == 0 && map.size() == 2);
    upload(nextK, 11);
    assert(drawn(nextK) == 11);
    puts("pool texture cache: a reset pool's pictures are uploaded again, others kept");
    return 0;
}
""".replace("/* TYPES */", types).replace("/* ERASE */", erase)

    # The reset reaches the erase, before the stage loads its fonts.
    memp = function(text("src/memp.c"), "void mempResetBank(u8 bank) {")
    assert "videoFreeCachedTextureRange(g_mempPools[bank].start, g_mempPools[bank].end);" in memp, \
        "mempResetBank drops the uploads of the whole bank"
    video = function(text("port/src/video.c"), "void videoFreeCachedTextureRange(const void *start, const void *end)")
    assert "gfx_texture_cache_delete_range((const uint8_t *)start, (const uint8_t *)end);" in video
    delete = function(gfx, "void gfx_texture_cache_delete_range(const uint8_t *lo, const uint8_t *hi) {")
    assert "gfx_texture_cache_erase_range(gfx_texture_cache.map, gfx_texture_cache.lru, gfx_texture_cache.free_texture_ids" in delete
    assert "rendering_state.textures[i] = nullptr;" in delete, "a bound texture from the pool is unbound"
    boss = text("src/boss.c")
    assert boss.index("mempResetBank(MEMPOOL_STAGE);") < boss.index("lvlStageLoad(g_StageNum);"), \
        "the stage bank is reset before the stage loads (and with it the fonts)"
    lv = text("src/game/lv.c")
    assert "load_font_tables();" in lv
    assert "void gfx_texture_cache_delete_range(const uint8_t *lo, const uint8_t *hi)" in text("port/server/server_headset.c"), \
        "the dedicated server links memp.c too"

    cxx = shutil.which("g++") or shutil.which("clang++") or "c++"
    with tempfile.TemporaryDirectory(prefix="pool-texcache-") as directory:
        out = Path(directory)
        (out / "fixture.cpp").write_text(fixture, encoding="utf-8")
        subprocess.run([cxx, "-std=c++20", "-Wall", str(out / "fixture.cpp"), "-o", str(out / "fixture.exe")], check=True)
        subprocess.run([str(out / "fixture.exe")], check=True)


if __name__ == "__main__":
    main()

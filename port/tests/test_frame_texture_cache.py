"""Memory the game starts over takes its pictures out of the renderer's cache (reports #56).

A Quest 2 crashed ten minutes into a bots match (v0.5.21): the game's own memory
stayed flat, the headset's free memory ran to nothing, and a frame stalled past the
watchdog's 8 s. fast3d keeps an upload for each address a picture is read from
(gfx_texture_cache_lookup). The death blood mask (blood_animation.c) takes a fresh
buffer of the game's per-frame memory (dyn.c's aux buffers, each started over every
other frame) at every step of its run, and nothing dropped the uploads left behind:
about 120 a death, never drawn again. With an HD pack matching the mask each was an
HD upload - the cache went from 337 to 1688 entries, and a hidden PC copy's graphics
memory from 239 MB to 1809 MB in five minutes.

The class: memory a picture was read from starts over, the cache keeps the upload.
Every place the game starts texture memory over must reach the cache:
  - a memory bank reset (memp.c mempResetBank, #380)
  - a texture pool set up again (image.c texInitPool: weapon buffers, previews)
  - a per-frame buffer started over (dyn.c dynSwapBuffers)
  - a picture decoded where another was (image.c texLoad, at its own address)

Builds the production record (gfx_pc.cpp gfx_frame_memory_note / _reuse) and erase
with the production cache types (gfx_pc.h), plays the blood run for 600 frames, and
checks in the source that each of the above reaches the cache.

And when the cache is full (gfx_texture_cache_evict): the entry unused the longest goes, but never
one the renderer still points to. The second picture stays bound while others pass through the
first; it was erased as the oldest, the next draw wrote its sampler settings into the freed entry,
and its texture id went to another picture.
"""
from pathlib import Path
import re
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
    record = gfx[gfx.index("struct GfxFrameMemory {"):gfx.index("static bool gfx_texture_cache_lookup(")]
    assert "static void gfx_texture_cache_evict(" in record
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
/* RECORD */
static TextureCacheMap map;
static std::list<TextureCacheMapIter> lru;
static std::vector<uint32_t> freeIds;
static uint32_t nextId = 1;

/* the blood mask's key: I4, 96x80 (blood_animation.c gDPLoadTextureBlock_4b) */
static TextureCacheKey mask(const uint8_t *at) {
    TextureCacheKey key = { at, {}, 4 /* G_IM_FMT_I */, 0 /* G_IM_SIZ_4b */, 0, 0, 0 };
    key.width = 96; key.height = 80; key.source_pitch = 48;
    return key;
}

/* gfx_texture_cache_lookup: a hit, or a miss that uploads and notes where it read */
static void draw(const TextureCacheKey &key) {
    if (map.find(key) != map.end()) return;
    auto it = map.insert(std::make_pair(key, TextureCacheValue())).first;
    it->second.texture_id = nextId++;
    it->second.lru_location = lru.insert(lru.end(), { it });
    gfx_frame_memory_note(s_tcFrameMemory, 2, key.texture_addr);
}

/* dyn.c dynSwapBuffers -> video.c -> gfx_texture_cache_frame_memory */
static size_t swap(int index, const uint8_t *lo, const uint8_t *hi) {
    const uint8_t *dropLo, *dropHi;
    if (!gfx_frame_memory_reuse(s_tcFrameMemory[index], lo, hi, &dropLo, &dropHi)) return 0;
    return gfx_texture_cache_erase_range(map, lru, freeIds, dropLo, dropHi);
}

int main() {
    /* dyn.c's aux memory: two halves, with the stage's pictures beside them */
    static uint8_t arena[2 * 65536 + 4096];
    uint8_t *const half[3] = { arena, arena + 65536, arena + 2 * 65536 };
    const TextureCacheKey wall = mask(half[2] + 64);   /* a stage picture: never dropped */
    draw(wall);

    /* before the fix nothing dropped them: a death's run left ~120 behind */
    size_t dropped = 0;
    int active = 0;
    for (int frame = 0; frame < 600; frame++) {
        active ^= 1;                                            /* dynSwapBuffers */
        dropped += swap(active, half[active], half[active + 1]);
        uint8_t *pos = half[active];
        pos += 16 * (frame % 7);                                /* the frame's other aux data */
        if (frame % 100 < 60) {                                 /* a death: 60 steps, 100 frames apart */
            draw(mask(pos));                                    /* blood_animation.c: a fresh buffer */
            draw(mask(pos + 96 * 80));                          /* and its transpose's */
        }
        draw(wall);
        /* what the cache holds: the stage's picture and this frame's and the last frame's masks */
        assert(map.size() <= 5);
        assert(map.find(wall) != map.end());
    }
    assert(dropped > 500);
    for (const TextureCacheMapIter &node : lru) {
        assert(map.find(node.it->first) != map.end());
    }

    /* a buffer nothing was read from drops nothing (no scan on a quiet frame) */
    map.clear(); lru.clear();
    GfxFrameMemory quiet[2];
    const uint8_t *lo, *hi;
    assert(!gfx_frame_memory_reuse(quiet[0], half[0], half[1], &lo, &hi));
    assert(!gfx_frame_memory_reuse(quiet[0], half[0], half[1], &lo, &hi));
    /* a picture elsewhere does not mark a buffer */
    gfx_frame_memory_note(quiet, 2, half[2] + 8);
    assert(!gfx_frame_memory_reuse(quiet[0], half[0], half[1], &lo, &hi));
    /* one read from it does, and the drop is that buffer's range */
    gfx_frame_memory_note(quiet, 2, half[0] + 8);
    assert(gfx_frame_memory_reuse(quiet[0], half[0], half[1], &lo, &hi) && lo == half[0] && hi == half[1]);
    /* a new stage's buffers elsewhere: the read one's last range is what goes */
    gfx_frame_memory_note(quiet, 2, half[0] + 8);
    assert(gfx_frame_memory_reuse(quiet[0], half[1], half[2], &lo, &hi) && lo == half[0] && hi == half[1]);
    /* a full cache: the second picture bound since the start, the first ever another one */
    map.clear(); lru.clear(); freeIds.clear();
    static uint8_t pictures[200];
    TextureCacheNode *bound[2] = { nullptr, nullptr };
    draw(mask(&pictures[0]));
    bound[1] = &*map.find(mask(&pictures[0]));
    const uint32_t kept = bound[1]->second.texture_id;
    for (int i = 1; i < 200; i++) {
        if (map.size() >= 8) {
            gfx_texture_cache_evict(map, lru, freeIds, bound);
            assert(map.size() == 7 && lru.size() == 7);
        }
        draw(mask(&pictures[i]));
        bound[0] = &*map.find(mask(&pictures[i]));
        assert(map.find(mask(&pictures[0])) != map.end() && &*map.find(mask(&pictures[0])) == bound[1]);
        if (i > 1) assert(map.find(mask(&pictures[i - 1])) != map.end());   /* the oldest goes, not the newest */
    }
    assert(freeIds.size() == 200 - 8);
    for (uint32_t id : freeIds) assert(id != kept);   /* never handed to another picture */
    /* nothing but the bound two: nothing goes */
    map.clear(); lru.clear(); freeIds.clear();
    draw(mask(&pictures[0])); draw(mask(&pictures[1]));
    bound[0] = &*map.find(mask(&pictures[0])); bound[1] = &*map.find(mask(&pictures[1]));
    gfx_texture_cache_evict(map, lru, freeIds, bound);
    assert(map.size() == 2 && lru.size() == 2 && freeIds.empty());
    puts("frame texture cache: 600 frames of the blood run keep at most 5 entries; quiet buffers drop nothing; a full one keeps the bound two");
    return 0;
}
""".replace("/* TYPES */", types).replace("/* ERASE */", erase).replace("/* RECORD */", record)

    # every miss is noted; a buffer starting over reaches the erase
    lookup = function(gfx, "static bool gfx_texture_cache_lookup(int i, const TextureCacheKey& key) {")
    miss = lookup[lookup.index("if (it != gfx_texture_cache.map.end())"):]
    miss = miss[miss.index("\n    }\n"):]
    assert "gfx_frame_memory_note(s_tcFrameMemory, 2, key.texture_addr);" in miss, "a miss notes where it read"
    # the renderer's own two pointers are what the eviction spares, and nothing erases one and keeps it
    assert re.search(r"gfx_texture_cache_evict\(gfx_texture_cache\.map, gfx_texture_cache\.lru, "
                     r"gfx_texture_cache\.free_texture_ids,\s*rendering_state\.textures\);", lookup)
    assert "gfx_texture_cache.map.erase" not in lookup
    for name in re.findall(r"\n(?:static )?void (gfx_texture_cache_\w+)\([^;{]*\)\s*\{", gfx):
        body = gfx[gfx.index(f"void {name}("):]
        body = body[:body.index("\n}\n")]
        if "gfx_texture_cache.map.erase" in body or "gfx_texture_cache_erase_range(gfx_texture_cache" in body:
            assert re.search(r"rendering_state\.textures\[\w+\] = (?:rendering_state\.textures\[1\] = )?nullptr", body), \
                f"{name} erases entries and leaves the renderer's pointers to them"
    frame = function(gfx, "void gfx_texture_cache_frame_memory(int index, const uint8_t *lo, const uint8_t *hi) {")
    assert "gfx_texture_cache_delete_range(dropLo, dropHi);" in frame
    assert "void gfx_texture_cache_frame_memory(int index, const uint8_t *lo, const uint8_t *hi);" in text("port/fast3d/gfx_api.h")
    video = text("port/src/video.c")
    assert "gfx_texture_cache_frame_memory(index, (const uint8_t *)start, (const uint8_t *)end);" in \
        function(video, "void videoFrameMemoryReused(s32 index, const void *start, const void *end)")
    assert "gfx_texture_cache_delete_range((const uint8_t *)start, (const uint8_t *)end);" in \
        function(video, "void videoFreeCachedTextureRange(const void *start, const void *end)")
    server = text("port/server/server_headset.c")
    assert "void gfx_texture_cache_frame_memory(int index, const uint8_t *lo, const uint8_t *hi)" in server, \
        "the dedicated server links dyn.c too"

    # the class: each place texture memory starts over reaches the cache
    swap = function(text("src/game/dyn.c"), "void dynSwapBuffers(void) {")
    assert re.search(r"videoFrameMemoryReused\(g_GfxActiveBufferIndex, g_VtxBuffers\[g_GfxActiveBufferIndex\],\s*"
                     r"g_VtxBuffers\[g_GfxActiveBufferIndex \+ 1\]\);", swap), "dynSwapBuffers names the buffer it starts"
    image = text("src/game/image.c")
    pool = function(image, "void texInitPool(struct texpool *arg0, u8 *arg1, s32 arg2)")
    assert "videoFreeCachedTextureRange(arg1, endbuf);" in pool, "a pool set up again drops what it held"
    assert pool.index("videoFreeCachedTextureRange(arg1, endbuf);") > pool.index("arg1 = (u8 *)(((uintptr_t) arg1 + 7)")
    assert "videoFreeCachedTexture(tex->data);" in function(image, "void texLoad(uintptr_t *updateword, struct texpool *pool)")
    assert "videoFreeCachedTextureRange(g_mempPools[bank].start, g_mempPools[bank].end);" in \
        function(text("src/memp.c"), "void mempResetBank(u8 bank) {")
    # dynAllocate is the only per-frame allocator a picture can come from; a new one must be added here
    dyn = text("src/game/dyn.c")
    assert "g_VtxBuffers[g_GfxActiveBufferIndex]" in function(dyn, "static void *gevrDynAllocate(")
    blood = text("src/game/blood_animation.c")
    assert "dynAllocate(BLOOD_IMG_WIDTH * BLOOD_IMG_HEIGHT)" in blood, "the blood mask comes from dynAllocate"

    cxx = shutil.which("g++") or shutil.which("clang++") or "c++"
    with tempfile.TemporaryDirectory(prefix="frame-texcache-") as directory:
        out = Path(directory)
        (out / "fixture.cpp").write_text(fixture, encoding="utf-8")
        subprocess.run([cxx, "-std=c++20", "-Wall", str(out / "fixture.cpp"), "-o", str(out / "fixture.exe")], check=True)
        subprocess.run([str(out / "fixture.exe")], check=True)


if __name__ == "__main__":
    main()

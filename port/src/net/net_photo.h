#ifndef NET_PHOTO_H
#define NET_PHOTO_H
/* A player's photos over the match connection (docs/in-game-launcher.md step 6c,
 * net_core.c NET_MSG_LOBBY_PHOTO): one packed photo (gevr_photo.h gevrPhotoPack, a
 * JPEG) per match slot, sent in reliable chunks of NET_PHOTO_CHUNK bytes:
 *   u32 id      the photo's: a hash of its bytes, never 0
 *   u32 total   its size (0: the slot has none now, a removal)
 *   u32 offset  where this chunk goes
 *   u8  halves  bit 0 the front set, bit 1 the side
 *   u16 len     the chunk's bytes, then the bytes
 * The reliable channel keeps them in order: a chunk out of place starts it over.
 * Kept in memory only, never saved (on a server either). */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define NET_PHOTO_MAX (48 * 1024)   /* gevr_photo.h GEVR_PHOTO_PACK_MAX */
#define NET_PHOTO_CHUNK 1000
#define NET_PHOTO_HEAD 15           /* a chunk's fields before its bytes */

typedef struct NetPhoto {
    uint32_t id;        /* the whole photo's (0: none) */
    uint32_t size;
    uint8_t halves;
    uint8_t *data;      /* malloc'd, size bytes */
    uint32_t in_id;     /* the one arriving */
    uint32_t in_total;
    uint32_t in_got;
    uint8_t *in_data;
} NetPhoto;

/* FNV-1a over the bytes; 0 is "none", so never 0 */
static inline uint32_t netPhotoHash(const uint8_t *data, uint32_t size)
{
    uint32_t h = 2166136261u;
    for (uint32_t i = 0; i < size; i++) h = (h ^ data[i]) * 16777619u;
    return h ? h : 1u;
}

static inline void netPhotoDropArriving(NetPhoto *p)
{
    free(p->in_data);
    p->in_data = NULL;
    p->in_id = p->in_total = p->in_got = 0;
}

static inline void netPhotoClear(NetPhoto *p)
{
    netPhotoDropArriving(p);
    free(p->data);
    memset(p, 0, sizeof(*p));
}

/* this machine's own (a copy of data): 1 changed, 0 the same, -1 too big or no memory */
static inline int netPhotoTake(NetPhoto *p, const uint8_t *data, uint32_t size, uint8_t halves)
{
    uint8_t *copy;
    uint32_t id;

    if (!data || !size) {
        const int had = p->id != 0;
        netPhotoClear(p);
        return had;
    }
    if (size > NET_PHOTO_MAX) return -1;
    id = netPhotoHash(data, size);
    if (id == p->id && size == p->size && halves == p->halves) return 0;
    copy = (uint8_t *)malloc(size);
    if (!copy) return -1;
    memcpy(copy, data, size);
    netPhotoClear(p);
    p->id = id;
    p->size = size;
    p->halves = halves;
    p->data = copy;
    return 1;
}

/* a chunk arrived: 1 the photo is whole now (or removed), 0 more to come, -1 refused
 * (the one arriving is dropped; the photo kept is as it was) */
static inline int netPhotoChunk(NetPhoto *p, uint32_t id, uint32_t total, uint32_t offset, uint8_t halves,
                                const uint8_t *bytes, uint32_t len)
{
    if (total == 0) {
        netPhotoClear(p);
        return 1;
    }
    if (id == 0 || total > NET_PHOTO_MAX || len == 0 || len > NET_PHOTO_CHUNK ||
        offset > total || len > total - offset) {
        netPhotoDropArriving(p);
        return -1;
    }
    if (offset == 0) {
        netPhotoDropArriving(p);
        p->in_data = (uint8_t *)malloc(total);
        if (!p->in_data) return -1;
        p->in_id = id;
        p->in_total = total;
    } else if (!p->in_data || p->in_id != id || p->in_total != total || p->in_got != offset) {
        netPhotoDropArriving(p);
        return -1;
    }
    memcpy(p->in_data + offset, bytes, len);
    p->in_got = offset + len;
    if (p->in_got < total) return 0;
    if (netPhotoHash(p->in_data, total) != id) {
        netPhotoDropArriving(p);
        return -1;
    }
    free(p->data);
    p->data = p->in_data;
    p->size = total;
    p->id = id;
    p->halves = halves;
    p->in_data = NULL;
    p->in_id = p->in_total = p->in_got = 0;
    return 1;
}

/* the chunks of a photo (p NULL or empty: the one removal), each written by
 * put(ctx, chunk fields + bytes, size); the count sent */
static inline int netPhotoChunks(const NetPhoto *p, void (*put)(void *ctx, const uint8_t *chunk, uint32_t size), void *ctx)
{
    uint8_t raw[NET_PHOTO_HEAD + NET_PHOTO_CHUNK];
    const uint32_t total = p && p->id ? p->size : 0;
    uint32_t offset = 0;
    int count = 0;

    do {
        const uint32_t len = total - offset > NET_PHOTO_CHUNK ? NET_PHOTO_CHUNK : total - offset;
        const uint32_t id = total ? p->id : 0;
        uint8_t *w = raw;
        w[0] = (uint8_t)(id >> 24); w[1] = (uint8_t)(id >> 16); w[2] = (uint8_t)(id >> 8); w[3] = (uint8_t)id;
        w[4] = (uint8_t)(total >> 24); w[5] = (uint8_t)(total >> 16); w[6] = (uint8_t)(total >> 8); w[7] = (uint8_t)total;
        w[8] = (uint8_t)(offset >> 24); w[9] = (uint8_t)(offset >> 16); w[10] = (uint8_t)(offset >> 8); w[11] = (uint8_t)offset;
        w[12] = total ? p->halves : 0;
        w[13] = (uint8_t)(len >> 8); w[14] = (uint8_t)len;
        if (len) memcpy(raw + NET_PHOTO_HEAD, p->data + offset, len);
        put(ctx, raw, NET_PHOTO_HEAD + len);
        offset += len;
        count++;
    } while (offset < total);
    return count;
}

/* a chunk's fields as netPhotoChunks wrote them (big-endian): 1, or 0 short or its len wrong */
static inline int netPhotoReadChunk(const uint8_t *c, uint32_t size, uint32_t *id, uint32_t *total, uint32_t *offset,
                                    uint8_t *halves, const uint8_t **bytes, uint32_t *len)
{
    if (size < NET_PHOTO_HEAD) return 0;
    *id = (uint32_t)c[0] << 24 | (uint32_t)c[1] << 16 | (uint32_t)c[2] << 8 | c[3];
    *total = (uint32_t)c[4] << 24 | (uint32_t)c[5] << 16 | (uint32_t)c[6] << 8 | c[7];
    *offset = (uint32_t)c[8] << 24 | (uint32_t)c[9] << 16 | (uint32_t)c[10] << 8 | c[11];
    *halves = c[12];
    *len = (uint32_t)c[13] << 8 | c[14];
    *bytes = c + NET_PHOTO_HEAD;
    return size == NET_PHOTO_HEAD + *len;
}
#endif

/*
 * GoldenEye's own HUD, menu and effect pictures, repainted from the XBLA
 * release's files/texture/<name>/default.rba as each image loads.
 *
 * DAB (adef1dc2, MIT; see port/licenses) draws these from his own front end
 * and HUD (gefolder.c geFolderMenuPicture, gehud.c, gexfront.c) and binds the
 * world ones at the loaded texture's address (geimpact.c, gehitpuff.c). This
 * port keeps GoldenEye's own draws, so every picture is bound at its image's
 * loaded address (texLoad, image.c) and the renderer uploads it in place of
 * the ROM's texels while Bean is on (gevrBeanRepaint, gfx_pc.cpp).
 *
 * Each row was matched against the cartridge's own texels: the release's
 * picture, shrunk to the ROM's size, correlates 0.77-1.00 with them in the
 * decoded row order and lower turned over (port/tests/test_bean_images.py).
 * The decoded rows are the ROM's memory order, so nothing is flipped here.
 * The monitors' pictures are the release's own redrawn art, which the check
 * cannot confirm, so they take DAB's table as it is (gemonitor.c g_GeMonBean,
 * files/new/texture/monitors/): the release runs GoldenEye's programmes over
 * them, its scrolling text a list of the release's staff where GoldenEye's is
 * dashes. Left out: the briefing folder's Bond photograph (gevr_bean_folder.c
 * owns 2602-2605), the skateboard's frames (DAB too: the release's are dark
 * photo stills, near black under the programme's green), the fire frames and
 * the bullet hole the check could not confirm.
 */
#include "gevr_bean_log.h"

#include <PR/ultratypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gevr_bean.h"
#include "gevr_bean_int.h"
#include "gevr_bean_ce.h"
#include "gevr_romlayout.h"
#include "gevr_mirror.h"

enum { WHOLE, UL, UR, LL, LR };

struct imagerow {
	u16 image;            /* GoldenEye's image id */
	const char *picture;  /* under texture/, "name#variant" for a made-over one */
	u8 crop;              /* a portrait is one picture over four tiles */
};

static const struct imagerow imageRows[] = {
	/* the menu cursor and the HUD sight: one image */
	{ 2236, "bg/sight", WHOLE },
	/* the HUD's ammunition */
	{ 2231, "bg/ammoicon9mm", WHOLE },
	{ 2232, "bg/ammoiconrifle", WHOLE },
	{ 2167, "bg/ammoiconshell", WHOLE },
	{ 2166, "bg/ammoiconknife", WHOLE },
	{ 2165, "bg/ammoicongrenade", WHOLE },
	{ 2161, "bg/ammoiconrocket", WHOLE },
	{ 2162, "bg/ammoiconmine", WHOLE },
	{ 2163, "bg/ammogrenadehand", WHOLE },
	{ 2164, "bg/ammoiconmagnum", WHOLE },
	{ 2233, "bg/ammoicon9mm#gold", WHOLE },
	{ 2234, "bg/ammoiconmine", WHOLE },
	{ 2238, "bg/ammoiconmine#yellow", WHOLE },
	{ 2235, "bg/ammoiconmine#green", WHOLE },
	{ 2464, "bg/ammoicontankshell", WHOLE },
	/* menu marks */
	{ 1, "attract/cross", WHOLE },
	{ 4, "attract/tick", WHOLE },
	{ 2631, "attract/sprocket", WHOLE },
	/* character portraits, four tiles of one picture */
	{ 2632, "characters/boris", UL },
	{ 2633, "characters/boris", UR },
	{ 2634, "characters/boris", LL },
	{ 2635, "characters/boris", LR },
	{ 2636, "characters/ourumov", UL },
	{ 2637, "characters/ourumov", UR },
	{ 2638, "characters/ourumov", LL },
	{ 2639, "characters/ourumov", LR },
	{ 2640, "characters/trevelyan", UL },
	{ 2641, "characters/trevelyan", UR },
	{ 2642, "characters/trevelyan", LL },
	{ 2643, "characters/trevelyan", LR },
	{ 2644, "characters/valentin", UL },
	{ 2645, "characters/valentin", UR },
	{ 2646, "characters/valentin", LL },
	{ 2647, "characters/valentin", LR },
	{ 2648, "characters/xenia", UL },
	{ 2649, "characters/xenia", UR },
	{ 2650, "characters/xenia", LL },
	{ 2651, "characters/xenia", LR },
	{ 2652, "characters/natalya", UL },
	{ 2653, "characters/natalya", UR },
	{ 2654, "characters/natalya", LL },
	{ 2655, "characters/natalya", LR },
	{ 2656, "characters/baron", UL },
	{ 2657, "characters/baron", UR },
	{ 2658, "characters/baron", LL },
	{ 2659, "characters/baron", LR },
	{ 2660, "characters/jaws", UL },
	{ 2661, "characters/jaws", UR },
	{ 2662, "characters/jaws", LL },
	{ 2663, "characters/jaws", LR },
	{ 2664, "characters/mayday", UL },
	{ 2665, "characters/mayday", UR },
	{ 2666, "characters/mayday", LL },
	{ 2667, "characters/mayday", LR },
	{ 2668, "characters/oddjob", UL },
	{ 2669, "characters/oddjob", UR },
	{ 2670, "characters/oddjob", LL },
	{ 2671, "characters/oddjob", LR },
	{ 2682, "characters/who", UL },
	{ 2683, "characters/who", UR },
	{ 2684, "characters/who", LL },
	{ 2685, "characters/who", LR },
	{ 2694, "characters/mishkin", UL },
	{ 2693, "characters/mishkin", UR },
	{ 2691, "characters/mishkin", LL },
	{ 2692, "characters/mishkin", LR },
	/* the stage pictures */
	{ 2578, "level/archicon", WHOLE },
	{ 2579, "level/arecicon", WHOLE },
	{ 2580, "level/arkicon", WHOLE },
	{ 2581, "level/azticon", WHOLE },
	{ 2582, "level/caveicon", WHOLE },
	{ 2583, "level/cradicon", WHOLE },
	{ 2584, "level/crypicon", WHOLE },
	{ 2585, "level/damicon", WHOLE },
	{ 2586, "level/depoicon", WHOLE },
	{ 2587, "level/desticon", WHOLE },
	{ 2588, "level/junicon", WHOLE },
	{ 2589, "level/peteicon", WHOLE },
	{ 2590, "level/runicon", WHOLE },
	{ 2591, "level/sevicon", WHOLE },
	{ 2592, "level/sevbicon", WHOLE },
	{ 2593, "level/sevxicon", WHOLE },
	{ 2594, "level/sevxbicon", WHOLE },
	{ 2595, "level/siloicon", WHOLE },
	{ 2596, "level/staticon", WHOLE },
	{ 2597, "level/traicon", WHOLE },
	{ 2686, "level/smptempleicon", WHOLE },
	{ 2687, "level/smplibicon", WHOLE },
	{ 2688, "level/smpcomplexicon", WHOLE },
	{ 2689, "level/smpcaveicon", WHOLE },
	{ 2695, "bg/where", WHOLE },
	/* bullet holes and impacts */
	{ 2168, "bulletholes/windowhit", WHOLE },
	{ 2169, "bulletholes/bullethit", WHOLE },
	{ 2170, "bulletholes/wallhit", WHOLE },
	{ 2171, "bulletholes/bullethole", WHOLE },   /* DAB geimpact.c GE_IMAGE_IMPACT4 */
	{ 206, "bulletholes/bulletholesplaster", WHOLE },
	{ 2172, "bulletholes/bulletholesplasterrgb", WHOLE },
	{ 1475, "bulletholes/wallhole1", WHOLE },
	{ 2173, "bulletholes/wallhole2", WHOLE },
	{ 1476, "bulletholes/wallhole3", WHOLE },
	{ 2174, "bulletholes/wallhole6", WHOLE },
	{ 2175, "bulletholes/wallhole7", WHOLE },
	{ 1478, "bulletholes/wallhole8", WHOLE },
	{ 1479, "bulletholes/wallhole9", WHOLE },
	/* hit puffs, the laser and its beam */
	{ 2176, "sfx/hit5", WHOLE },
	{ 2177, "sfx/hit10", WHOLE },
	{ 2178, "sfx/hit15", WHOLE },
	{ 2179, "sfx/hit20", WHOLE },
	{ 2180, "sfx/hit25", WHOLE },
	{ 2181, "sfx/hit30", WHOLE },
	{ 2182, "sfx/backhit6", WHOLE },
	{ 2183, "sfx/backhit12", WHOLE },
	{ 2184, "sfx/backhit18", WHOLE },
	{ 2185, "sfx/backhit24", WHOLE },
	{ 2186, "sfx/backhit30", WHOLE },
	{ 2128, "sfx/laser", WHOLE },
	{ 2135, "sfx/beam", WHOLE },
	{ 2134, "sfx/beamhead", WHOLE },
	{ 2136, "sfx/scorch", WHOLE },
	{ 654, "sfx/glass", WHOLE },
	{ 1015, "bg/debris", WHOLE },
	/* the monitors' programmes (DAB gemonitor.c g_GeMonBean): redrawn, not checked */
	{ 2187, "new/texture/monitors/bondlogo", WHOLE },   /* IMAGE_MONITOR_BOND */
	{ 2188, "new/texture/monitors/cyrlocation", WHOLE },   /* IMAGE_MONITOR_LOCATION */
	{ 2189, "new/texture/monitors/cyrweaponarmed", WHOLE },   /* IMAGE_MONITOR_BEGINARMING */
	{ 2190, "new/texture/monitors/cyrtarget", WHOLE },   /* IMAGE_MONITOR_TARGET */
	{ 2191, "new/texture/monitors/cyrsevernaya", WHOLE },   /* IMAGE_MONITOR_SEVERNAYA */
	{ 2192, "new/texture/monitors/cyrtimetotarget", WHOLE },   /* IMAGE_MONITOR_BREAKTARGET */
	{ 2193, "new/texture/monitors/cyrxhairspanel", WHOLE },   /* IMAGE_MONITOR_AIMER */
	{ 2194, "new/texture/monitors/screen1", WHOLE },   /* IMAGE_MONITOR_EARTH */
	{ 2195, "new/texture/monitors/screen2", WHOLE },   /* IMAGE_MONITOR_DESKTOPBANG */
	{ 2196, "new/texture/monitors/screen3", WHOLE },   /* IMAGE_MONITOR_HEATMAP */
	{ 2197, "new/texture/monitors/screen4", WHOLE },   /* IMAGE_MONITOR_3DMATH */
	{ 1185, "new/texture/monitors/screen5", WHOLE },   /* IMAGE_MONITOR_DESKTOPBARS */
	{ 2198, "new/texture/monitors/screen6", WHOLE },   /* IMAGE_MONITOR_2DMATH */
	{ 2199, "new/texture/monitors/screen7", WHOLE },   /* IMAGE_MONITOR_SATELLITE */
	{ 1186, "new/texture/monitors/screen8", WHOLE },   /* IMAGE_MONITOR_DESKTOP */
	{ 1187, "new/texture/monitors/screen9", WHOLE },   /* IMAGE_MONITOR_DESKTOPSTAGGERED */
	{ 2200, "new/texture/monitors/anim2.0", WHOLE },   /* IMAGE_MONITOR_CUBE1 */
	{ 582, "new/texture/monitors/drax1", WHOLE },   /* IMAGE_MONITOR_SHUTTLE1 */
	{ 583, "new/texture/monitors/drax2", WHOLE },   /* IMAGE_MONITOR_SHUTTLE2 */
	{ 584, "new/texture/monitors/drax3", WHOLE },   /* IMAGE_MONITOR_EARTHFULL1 */
	{ 2201, "new/texture/monitors/drax4", WHOLE },   /* IMAGE_MONITOR_EARTHFULL2 */
	{ 2202, "new/texture/monitors/drax5", WHOLE },   /* IMAGE_MONITOR_BLUESTARS */
	{ 2203, "new/texture/monitors/drax6", WHOLE },   /* IMAGE_MONITOR_GALAXY1 */
	{ 2204, "new/texture/monitors/drax7", WHOLE },   /* IMAGE_MONITOR_GALAXY2 */
	{ 581, "new/texture/monitors/drax10", WHOLE },   /* IMAGE_MONITOR_EARTHTEXT */
	{ 2205, "new/texture/monitors/drax11", WHOLE },   /* IMAGE_MONITOR_TARGETEARTH */
	{ 2206, "new/texture/monitors/drax12", WHOLE },   /* IMAGE_MONITOR_GALAXY3 */
	{ 2227, "new/texture/monitors/screenstatic", WHOLE },   /* IMAGE_MONITOR_STATIC */
	{ 2223, "new/texture/monitors/screennew1", WHOLE },   /* IMAGE_MONITOR_SINE */
	{ 2224, "new/texture/monitors/screennew2", WHOLE },   /* IMAGE_MONITOR_TEXT */
	{ 2225, "new/texture/monitors/screennew3", WHOLE },   /* IMAGE_MONITOR_BARS */
	{ 2226, "new/texture/monitors/screennew4", WHOLE },   /* IMAGE_MONITOR_SQUARES */
	{ 2219, "new/texture/monitors/anim4.1", WHOLE },   /* IMAGE_MONITOR_FIST1 */
	{ 2220, "new/texture/monitors/anim4.2", WHOLE },   /* IMAGE_MONITOR_FIST2 */
	{ 2221, "new/texture/monitors/anim4.3", WHOLE },   /* IMAGE_MONITOR_FIST3 */
	{ 2222, "new/texture/monitors/anim4.4", WHOLE },   /* IMAGE_MONITOR_FIST4 */
	{ 2210, "new/texture/monitors/anim3.1", WHOLE },   /* IMAGE_MONITOR_TALK1 */
	{ 2211, "new/texture/monitors/anim3.2", WHOLE },   /* IMAGE_MONITOR_TALK2 */
	{ 2212, "new/texture/monitors/anim3.3", WHOLE },   /* IMAGE_MONITOR_TALK3 */
	{ 2213, "new/texture/monitors/anim3.4", WHOLE },   /* IMAGE_MONITOR_TALK4 */
	{ 2214, "new/texture/monitors/earthmap", WHOLE },   /* IMAGE_MONITOR_WORLDMAP */
	{ 2215, "new/texture/monitors/anim2.1", WHOLE },   /* IMAGE_MONITOR_CUBE2 */
	{ 2216, "new/texture/monitors/anim2.2", WHOLE },   /* IMAGE_MONITOR_CUBE3 */
	{ 2217, "new/texture/monitors/anim2.3", WHOLE },   /* IMAGE_MONITOR_CUBE4 */
	{ 2263, "new/texture/monitors/animradar", WHOLE },   /* IMAGE_MONITOR_TRIANGLE */
	{ 837, "new/texture/monitors/keyboardkey", WHOLE },   /* IMAGE_MONITOR_KEYBOARDKEY */
	/* the sky's clouds and the sea. The Community Edition's sea pictures are
	 * 512x512 (new/texture/bg/water1 and water2) and draw its Frigate's sea dark
	 * blue with pale glints; the release's own blue one is GoldenEye's 32x32
	 * again, and it has no grey one (DAB gebeansky.c gebeanSkyWaterTile). On the
	 * sea's 32-texel tile, so the sea keeps GoldenEye's scale and shimmer. */
	{ 2228, "bg/clouds", WHOLE },
	{ 1508, "new/texture/bg/water1", WHOLE },   /* IMAGE_WATER_GRAYSCALE */
	{ 1509, "new/texture/bg/water2|bg/water2", WHOLE },   /* IMAGE_WATER_BLUE */
};

#define IMAGE_IDS 4096
#define NROWS ((int)(sizeof(imageRows) / sizeof(imageRows[0])))

static s16 rowOf[IMAGE_IDS];   /* image id -> row + 1 */
static u8 missing[NROWS];      /* the release's file is not on the device */
static int built;
static u8 reported[NROWS];

static void buildIndex(void)
{
	for (int i = 0; i < NROWS; i++) {
		if (imageRows[i].image < IMAGE_IDS) {
			rowOf[imageRows[i].image] = (s16)(i + 1);
		}
	}
	built = 1;
}

/* the texels a line holds: whole 64-bit lines (gevr_bean_folder.c) */
static int paddedWidth(int width, int depth)
{
	switch (depth) {
	case 3:  /* G_IM_SIZ_32b */
	case 2:  /* G_IM_SIZ_16b */
		return (width + 3) & ~3;
	case 1:  /* G_IM_SIZ_8b */
		return (width + 7) & ~7;
	default:
		return (width + 15) & ~15;
	}
}

/*
 * DAB's made-over ammunition (gefolder.c menuAmmoPicture): the golden gun's
 * round is the 9mm on a gold ramp; the timed and proximity mines are the mine
 * with its red lights turned yellow and green.
 */
static void ammoVariant(u8 *rgba, int count, const char *variant)
{
	for (int k = 0; k < count; k++) {
		u8 *px = rgba + (size_t)k * 4;

		if (strcmp(variant, "gold") == 0) {
			const float l = (px[0] * 0.30f + px[1] * 0.59f + px[2] * 0.11f) / 255.0f;
			static const float ramp[3][3] = { { 70, 45, 0 }, { 235, 180, 40 }, { 255, 245, 185 } };
			const int hi = l > 0.6f;
			const float t = hi ? (l - 0.6f) / 0.4f : l / 0.6f;

			for (int c = 0; c < 3; c++) {
				const float v = ramp[hi][c] + (ramp[hi + 1][c] - ramp[hi][c]) * (t > 1.0f ? 1.0f : t);
				px[c] = (u8)(v + 0.5f);
			}
		} else if (px[0] > px[1] + 48 && px[0] > px[2] + 48) {
			if (strcmp(variant, "yellow") == 0) {
				px[1] = (u8)(px[0] * 0.85f + px[1] * 0.15f);
			} else if (strcmp(variant, "green") == 0) {
				const u8 red = px[0];

				px[0] = px[1];
				px[1] = red;
			}
		}
	}
}

/* the picture last decoded: a portrait's four tiles load one after another */
static char lastName[64];
static u8 *lastRgba;
static int lastW, lastH;

/* where a picture may be, in the order it is looked for */
static int picturePlaces(const char *name, char (*places)[192])
{
	static const char *roots[] = { GEVR_BEAN_PACK_DIR "/files", "added-content/xbla/files", "xbla/files" };
	/* the release's pictures under texture/; its new ones (the monitors) by their own path */
	const char *under = strncmp(name, "new/", 4) == 0 ? "" : "texture/";
	int n = 0;

	// the Community Edition first (gevr_bean_ce.c)
	if (gevrBeanCeRoot()) {
		snprintf(places[n++], sizeof(places[0]), "%s/%s%s/default.rba", gevrBeanCeRoot(), under, name);
	}
	for (size_t i = 0; i < sizeof(roots) / sizeof(roots[0]); i++) {
		snprintf(places[n++], sizeof(places[0]), "%s/%s%s/default.rba", roots[i], under, name);
	}
	return n;
}

static const u8 *picture(const char *name, int *w, int *h)
{
	char places[4][192];
	long size = 0;
	u8 *bytes = NULL;
	struct gevrCaff caff;

	if (lastRgba && strcmp(lastName, name) == 0) {
		*w = lastW;
		*h = lastH;
		return lastRgba;
	}
	free(lastRgba);
	lastRgba = NULL;
	lastName[0] = 0;
	for (int i = 0, n = picturePlaces(name, places); i < n && !bytes; i++) {
		bytes = gevrBeanReadFile(places[i], 16 * 1024 * 1024, &size);
	}
	if (!bytes) {
		return NULL;
	}
	memset(&caff, 0, sizeof(caff));
	if (gevrCaffOpen(&caff, bytes, (uint32_t)size)) {
		for (uint32_t i = 0; i < caff.numfiles && !lastRgba; i++) {
			uint32_t n = 0;
			const uint8_t *b = gevrCaffBlob(&caff, (int)i, &n);

			if (b && n >= 8 && memcmp(b, "texture", 7) == 0 && b[7] == 0) {
				lastRgba = gevrBeanTexDecodeRgba(&caff, (int)i, &lastW, &lastH);
			}
		}
		gevrCaffClose(&caff);
	}
	free(bytes);
	if (!lastRgba) {
		return NULL;
	}
	snprintf(lastName, sizeof(lastName), "%s", name);
	*w = lastW;
	*h = lastH;
	return lastRgba;
}

/*
 * The release's picture for one tile, padded as the loaded block is: a whole
 * picture keeps its own scale and gains padding beside it; a portrait tile is
 * the tile's own size cut from the picture's corner (decoded rows are bottom
 * first, so the upper tiles are the last rows).
 */
static u8 *makeTile(const struct imagerow *row, int tw, int th, int depth, int *outw, int *outh)
{
	char name[64];
	char variant[16] = "";
	const u8 *src = NULL;
	int sw = 0, sh = 0, x0 = 0, y0 = 0, cw, ch, w;
	u8 *out;

	/* "a|b": the first of the pictures on the device */
	for (const char *alt = row->picture; alt && !src;) {
		const char *bar = strchr(alt, '|');
		snprintf(name, sizeof(name), "%.*s", bar ? (int)(bar - alt) : (int)strlen(alt), alt);
		variant[0] = 0;
		if (strchr(name, '#')) {
			snprintf(variant, sizeof(variant), "%s", strchr(name, '#') + 1);
			*strchr(name, '#') = 0;
		}
		src = picture(name, &sw, &sh);
		alt = bar ? bar + 1 : NULL;
	}
	if (!src) {
		return NULL;
	}
	if (row->crop == WHOLE) {
		cw = sw;
		ch = sh;
	} else {
		if (sw < tw || sh < th) {
			return NULL;
		}
		cw = tw;
		ch = th;
		x0 = row->crop == UR || row->crop == LR ? sw - tw : 0;
		y0 = row->crop == UL || row->crop == UR ? sh - th : 0;
	}
	w = (int)(((int64_t)cw * paddedWidth(tw, depth) + tw / 2) / tw);
	if (w < cw) {
		w = cw;
	}
	out = malloc((size_t)w * ch * 4);
	if (!out) {
		return NULL;
	}
	for (int y = 0; y < ch; y++) {
		const u8 *in = src + ((size_t)(y0 + y) * sw + x0) * 4;
		u8 *dst = out + (size_t)y * w * 4;

		memcpy(dst, in, (size_t)cw * 4);
		for (int x = cw; x < w; x++) {
			memcpy(dst + (size_t)x * 4, in + (size_t)(cw - 1) * 4, 4);
		}
	}
	if (*variant) {
		ammoVariant(out, w * ch, variant);
	}
	*outw = w;
	*outh = ch;
	return out;
}

/* every place a row's picture may be in, each of its alternatives' in turn; how many */
static int rowPlaces(const struct imagerow *row, char (*places)[192])
{
	char one[64];
	int n = 0;

	for (const char *alt = row->picture; alt && n + 4 <= GEVR_BEAN_PLACES; alt = strchr(alt, '|') ? strchr(alt, '|') + 1 : NULL) {
		snprintf(one, sizeof(one), "%.*s", (int)strcspn(alt, "|#"), alt);
		n += picturePlaces(one, places + n);
	}
	return n;
}

/* Pictures that were still on their way from the drive (gevr_bean_ahead.c) when their texture
 * loaded: the cartridge's is drawn until they are here, rather than the frame waiting */
#define LATE 64
static struct { const void *data; int image, width, height, depth; } s_late[LATE];
static int s_nlate;

static int rowHere(const struct imagerow *row)
{
	char places[GEVR_BEAN_PLACES][192];
	return rowPlaces(row, places) == 0 || gevrBeanAheadReady(places[0]);
}

/* once a frame: one that has come */
void gevrBeanImagesLate(void)
{
	for (int i = 0; i < s_nlate; i++) {
		if (!rowHere(&imageRows[rowOf[s_late[i].image] - 1])) continue;
		gevrBeanImageLoaded(s_late[i].image, s_late[i].data, s_late[i].width, s_late[i].height, s_late[i].depth);
		return;
	}
}

/* the textures they are for are gone (a level's end) */
void gevrBeanImagesForgetLate(void)
{
	s_nlate = 0;
}

void gevrBeanImageLoaded(int image, const void *data, int width, int height, int depth)
{
	const struct imagerow *row;
	u8 *rgba;
	int w = 0, h = 0, r;

	if (!data) {
		return;
	}
	/* whatever was painted at this address belonged to a texture that has gone */
	gevrBeanRepaintUnbind(data);
	for (int i = 0; i < s_nlate; i++) if (s_late[i].data == data) s_late[i--] = s_late[--s_nlate];
	if (image < 0 || image >= IMAGE_IDS || !gevrBeanIsAvailable() || !gevrRomRetailArt()) {
		return;
	}
	if (!built) {
		buildIndex();
	}
	r = rowOf[image] - 1;
	if (r < 0 || missing[r]) {
		return;
	}
	row = &imageRows[r];
	if (s_nlate < LATE && !rowHere(row)) {
		s_late[s_nlate].image = image;
		s_late[s_nlate].data = data;
		s_late[s_nlate].width = width;
		s_late[s_nlate].height = height;
		s_late[s_nlate++].depth = depth;
		return;
	}
	rgba = makeTile(row, width, height, depth, &w, &h);
	if (!rgba) {
		missing[r] = 1;
		GEVR_BEAN_LOG("gevr bean images: no %s for image %d", row->picture, image);
		return;
	}
	/* Mirror Mode turned this picture over (the stage pictures): so is the release's */
	if (gevrRomMirrored() && gevrMirrorImageFlipped(image))
		gevrMirrorRgbaX(rgba, w, h);
    if (!gevrBeanRepaintBind(GEVR_PAINT_IMAGE, data, rgba, w, h)) {
        GEVR_BEAN_LOG("gevr bean images: repaint capacity exhausted at image %d (%s)", image, row->picture);
    } else if (!reported[r]) {
        reported[r] = 1;
        GEVR_BEAN_LOG("gevr bean images: %d %s native %dx%d -> %dx%d", image, row->picture, width, height, w, h);
    }
}

/* The release's own button pictures (texture/attract/button<name>) for the
 * front end's hint and tabs on Bean's folder: a stand-in the renderer draws
 * the picture in, NULL without the picture */
const void *gevrBeanButtonTile(const char *button)
{
	char name[48], key[64];
	const void *tile;
	const u8 *rgba;
	u8 *copy;
	int w = 0, h = 0;
	if (!gevrBeanIsEnabled() || !button)
		return NULL;
	snprintf(key, sizeof(key), "gefront/button/%s", button);
	if ((tile = gevrBeanTexFind(key)) != NULL)
		return tile;
	snprintf(name, sizeof(name), "attract/button%s", button);
	rgba = picture(name, &w, &h);
	if (!rgba || w <= 0 || h <= 0 || !(copy = malloc((size_t)w * h * 4)))
		return NULL;
	/* decoded bottom row first; the front end's rectangle reads top down */
	for (int y = 0; y < h; y++)
		memcpy(copy + (size_t)y * w * 4, rgba + (size_t)(h - 1 - y) * w * 4, (size_t)w * 4);
	return gevrBeanTexBindRgba(key, copy, w, h);
}

/* The pictures play shows when it comes to them (a monitor's programme, a hole, a puff, an icon),
 * read behind the level's first moments (gevr_bean_ahead.c): not the menus' portraits and stages */
void gevrBeanImagesAhead(void)
{
	for (size_t r = 0; r < sizeof(imageRows) / sizeof(imageRows[0]); r++) {
		const char *name = imageRows[r].picture;
		char places[GEVR_BEAN_PLACES][192];

		if (strncmp(name, "characters/", 11) == 0 || strncmp(name, "level/", 6) == 0 || strncmp(name, "attract/", 8) == 0) {
			continue;
		}
		gevrBeanAheadFile(places, rowPlaces(&imageRows[r], places), 1);
	}
}

void gevrBeanImagesReset(void)
{
	free(lastRgba);
	lastRgba = NULL;
	lastName[0] = 0;
	memset(missing, 0, sizeof(missing));
	memset(reported, 0, sizeof(reported));
}

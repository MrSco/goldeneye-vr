#include <ultra64.h>
#include <memp.h>
#include "textrelated.h"
#include "gevr_romswap.h"
#ifdef GEVR
#include "gevr_bean.h"
#endif
#include "bondtypes.h"
#include "game/language.h"
#include "gevr_rom_segments.h"

#define SPACE_WIDTH 5

#define M_COLOR_R(x) (u8)(x >> 0x18)
#define M_COLOR_G(x) (u8)(x >> 0x10)
#define M_COLOR_B(x) (u8)(x >> 0x08)
#define M_COLOR_A(x) (u8)(x >> 0x00)

// data
s32 D_80040E80 = 0; // Unused
s32 text_spacing = 0;
s32 text_orientation = 0;
s32 text_wordwrap = 0;
s32 overlap_correction = -1;
s32 text_bilevel_filter = FALSE;
s32 text_x = 0;
s32 text_y = 0;
s32 text_s = 0;
s32 text_t = 0;
#ifdef GEVR
/* bondview2.c's weapon wheel: glyphs drawn this much smaller, about (text_scale_ox, text_scale_oy) */
f32 text_scale = 1.0f;
s32 text_scale_ox = 0;
s32 text_scale_oy = 0;
#endif
s32 g_JpnTextTlutNeedsLoad = 0;
struct font * ptrFontBankGothic = NULL;
struct fontchar * ptrFontBankGothicChars = NULL;
struct font * ptrFontZurichBold = NULL;
struct fontchar * ptrFontZurichBoldChars = NULL;

u16 g_JpnTextPalette0[16] = {
    0x0000, 0x5555, 0xaaaa, 0xffff,
    0x0000, 0x5555, 0xaaaa, 0xffff,
    0x0000, 0x5555, 0xaaaa, 0xffff,
    0x0000, 0x5555, 0xaaaa, 0xffff
};

u16 g_JpnTextPalette1[16] = {
    0x0000, 0x0000, 0x0000, 0x0000,
    0x5555, 0x5555, 0x5555, 0x5555,
    0xAAAA, 0xAAAA, 0xAAAA, 0xAAAA,
    0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF
};

// D_80040EFC
struct fontchar g_JpnGlyphDefaults = {0, 0, 12, 11};

// D_80040F14
struct fontchar g_JpnGlyphDefaultsOutlined = {0, 0, 12, 11};

// forward declarations

Gfx *textRenderGlyph(Gfx *gdl, s32 *x, s32 *y, struct fontchar *curchar, struct fontchar *prevchar,
		struct font *font, s32 clipX, s32 clipY, s32 clipWidth, s32 clipHeight, s32 yOffset);
Gfx *textRenderGlyphOutlined(Gfx *gdl, s32 *x, s32 *y, struct fontchar *curchar, 
                struct fontchar *prevchar, struct font *font, s32 clipX, s32 clipY, 
                u32 textColour, u32 outlineColour, s32 clipWidth, s32 clipHeight, 
                s32 yOffset);
Gfx *textDrawGlyphQuad(Gfx *gdl, s32 x, s32 y, struct fontchar *curchar, s32 clipX, s32 clipY, s32 clipWidth, s32 clipHeight);

// -------------------------------------------------------------------------------------------------

void textInit(void /*, char* asset */)
{
    #ifdef DEBUG
    if (asset == 0)
    {
        osSyncPrintf("\n--- ASSERTION FAULT - %s - %s, line %d\n\n", "textInitText: NULL void* asset", ".\\text.cpp", 0x38 );
    }
    #endif
}

void setTextSpacingInverted(s32 spacing) {
    text_spacing = -spacing;
}

void setTextOrientation(s32 orientation) {
    text_orientation = orientation;
}

void setTextWordWrap(s32 flag) {
    text_wordwrap = flag;
}

void setTextOverlapCorrection(s32 flag) {
    overlap_correction = flag;
}


void load_font_tables(void)
{
    u32 len;
	s32 i;
    
    text_spacing = 0;
    text_orientation = 0;
    text_wordwrap = 0;
    overlap_correction = -1;
    text_bilevel_filter = 0;
    text_x = 0;
    text_y = 0;
    text_s = 0;
    text_t = 0;

    /*
     * PORT: the cartridge font is big-endian and lays each fontchar out in 24
     * bytes, four of them a pixel-data offset. The host struct is 32 bytes with
     * an 8-byte pointer, so the bytes cannot be copied in place and the offsets
     * added, as the original did here; gevrRomSwapFont() builds the host layout
     * and resolves the pointers.
     */
    len = (u32)((uintptr_t)_fontbankgothicSegmentEnd - (uintptr_t)_fontbankgothicSegmentStart);
	ptrFontBankGothic = gevrRomSwapFont(_fontbankgothicSegmentRomStart, len, MEMPOOL_STAGE);
	ptrFontBankGothicChars = ptrFontBankGothic->chars;

    len = (u32)((uintptr_t)_fontzurichboldSegmentEnd - (uintptr_t)_fontzurichboldSegmentStart);
	ptrFontZurichBold = gevrRomSwapFont(_fontzurichboldSegmentRomStart, len, MEMPOOL_STAGE);
	ptrFontZurichBoldChars = ptrFontZurichBold->chars;
}

Gfx *microcode_constructor(Gfx *gdl) //fontGfxSetup
{
	gDPPipeSync(gdl++);
	gDPSetCycleType(gdl++, G_CYC_1CYCLE);
	gDPSetColorDither(gdl++, G_CD_DISABLE);
	gDPSetRenderMode(gdl++, G_RM_AA_XLU_SURF, G_RM_AA_XLU_SURF2);
	gDPSetCombineLERP(gdl++,
			0, 0, 0, PRIMITIVE, TEXEL0, 0, PRIMITIVE, 0,
			0, 0, 0, PRIMITIVE, TEXEL0, 0, PRIMITIVE, 0);
	gDPSetTexturePersp(gdl++, G_TP_NONE);
	gDPSetAlphaCompare(gdl++, G_AC_NONE);
	gDPSetTextureLOD(gdl++, G_TL_TILE);
	gDPSetTextureConvert(gdl++, G_TC_FILT);
	gDPSetTextureLUT(gdl++, G_TT_NONE);

	if (text_bilevel_filter) {
		gDPSetTextureFilter(gdl++, G_TF_AVERAGE);
	} else {
		gDPSetTextureFilter(gdl++, G_TF_BILERP);
	}

	return gdl;
}

Gfx *combiner_bayer_lod_perspective(Gfx *gdl)
{
	gDPPipeSync(gdl++);
	gDPSetColorDither(gdl++, G_CD_BAYER);
	gDPSetTexturePersp(gdl++, G_TP_PERSP);
	gDPSetTextureLOD(gdl++, G_TL_LOD);

	return gdl;
}

Gfx* draw_blackbox_to_screen(Gfx *glist, s32 *ulx, s32 *uly, s32 *lrx, s32 *lry)
{
    gDPSetRenderMode(glist++, G_RM_XLU_SURF, G_RM_XLU_SURF2);
    gDPSetCombineMode(glist++, G_CC_PRIMITIVE, G_CC_PRIMITIVE);
    gDPSetPrimColor(glist++, 0, 0, 0x00, 0x00, 0x00, 0x00);
    gDPFillRectangle(glist++, *ulx, *uly, *lrx, *lry);
    gDPSetRenderMode(glist++, G_RM_XLU_SURF, G_RM_XLU_SURF2);
    gDPSetCombineLERP(glist++, 0, 0, 0, PRIMITIVE, TEXEL0, 0, PRIMITIVE, 0, 0, 0, 0, PRIMITIVE, TEXEL0, 0, PRIMITIVE, 0);
    
    return glist;
}

Gfx * microcode_constructor_related_to_menus(Gfx *gdl, s32 ulx, s32 uly, s32 lrx, s32 lry, u32 color)
{
    u32 r = (u8)(color >> 0x18);
    u32 g = (u8)(color >> 0x10);
    u32 b = (u8)(color >> 0x8);
    u32 a = (u8)(color >> 0);
    gDPSetRenderMode(gdl++, G_RM_XLU_SURF, G_RM_XLU_SURF2);
    gDPSetCombineMode(gdl++, G_CC_PRIMITIVE, G_CC_PRIMITIVE);
    gDPSetPrimColor(gdl++, 0, 0, r, g, b, a);
    gDPFillRectangle(gdl++, ulx, uly, lrx, lry);
    gDPSetCombineLERP(gdl++, 0, 0, 0, PRIMITIVE, TEXEL0, 0, PRIMITIVE, 0, 0, 0, 0, PRIMITIVE, TEXEL0, 0, PRIMITIVE, 0);
    return gdl;
}

/**
 * Render a single character with no outline.
 */
#ifdef GEVR
/*
 * Bean's font at the release's own spacing (owner, 2026-12-16): a glyph is
 * drawn at the release's advance and offsets, scaled so its H is as tall as
 * GoldenEye's, with no kerning (the release has none). Measuring and wrapping
 * use the same advances, so a line still centres and breaks where it is drawn.
 * The pen keeps its fraction of a pixel along a line in text_bean_frac.
 */
static f32 text_bean_frac = 0.0f;
/* Bean glyphs drawn this much smaller than the page's text (front.c: the
 * release's tab words) */
f32 text_bean_size = 1.0f;

static s32 textFloor(f32 v)
{
    const s32 i = (s32)v;
    return v < (f32)i ? i - 1 : i;
}

static s32 textBeanGlyph(struct font *font, struct fontchar *curchar, s32 *ch, struct gevrBeanGlyph *g)
{
    if (j_text_trigger || !font || curchar < font->chars || curchar >= font->chars + 94 || curchar->index >= 0x80)
        return 0;
    *ch = (s32)(curchar - font->chars) + 0x21;
    return gevrBeanFontGlyph(font == ptrFontBankGothic, *ch, (f32)font->chars['H' - 0x21].height * text_bean_size, g);
}

static f32 textBeanSpace(struct font *font)
{
    if (j_text_trigger || !font)
        return 0.0f;
    return gevrBeanFontSpace(font == ptrFontBankGothic, (f32)font->chars['H' - 0x21].height * text_bean_size);
}

/* a space at the release's advance: 1 if Bean's font took it */
static s32 textBeanAdvanceSpace(struct font *font, s32 *x)
{
    const f32 space = textBeanSpace(font);
    f32 pen;
    if (space <= 0.0f)
        return 0;
    pen = *x + text_bean_frac + space;
    *x = textFloor(pen);
    text_bean_frac = pen - *x;
    return 1;
}

/* the glyph's box, its texels spread over it, clipped top and bottom */
static Gfx *textBeanQuad(Gfx *gdl, f32 xl, f32 yl, f32 w, f32 h, const struct fontchar *c, s32 clipY, s32 clipHeight)
{
    f32 sx = (f32)c->width / w, ty = (f32)c->height / h, t = 0.0f, yh;
    if (text_scale != 1.0f) {
        xl = text_scale_ox + (xl - text_scale_ox) * text_scale;
        yl = text_scale_oy + (yl - text_scale_oy) * text_scale;
        w *= text_scale;
        h *= text_scale;
        sx /= text_scale;
        ty /= text_scale;
        yh = yl + h;
    } else {
        yh = yl + h;
        if (yl < clipY) {
            t = (clipY - yl) * ty;
            yl = (f32)clipY;
        }
        if (yh > clipY + clipHeight)
            yh = (f32)(clipY + clipHeight);
        if (yh <= yl)
            return gdl;
    }
    gSPTextureRectangle(gdl++,
        /* xl */ (s32)(xl * 4) + text_x,
        /* yl */ (s32)(yl * 4) + text_y,
        /* xh */ (s32)((xl + w) * 4) + text_x,
        /* yh */ (s32)(yh * 4) + text_y,
        /* tile */ G_TX_RENDERTILE,
        /* s */ text_s,
        /* t */ (s32)(t * 32) + text_t,
        /* dsdx */ (s32)(sx * 0x400),
        /* dsdy */ (s32)(ty * 0x400));
    return gdl;
}

/* one glyph, plain or outlined (eight offsets in the outline's colour first) */
static Gfx *textRenderBeanGlyph(Gfx *gdl, s32 *x, s32 *y, struct fontchar *curchar, struct font *font, s32 ch,
        const struct gevrBeanGlyph *g, s32 clipX, s32 clipY, s32 clipWidth, s32 clipHeight, s32 yOffset,
        s32 outlined, u32 textColour, u32 outlineColour)
{
    const struct fontchar *capital = &font->chars['H' - 0x21];
    f32 pen = *x + text_bean_frac;   /* the release spaces its own (no text_spacing) */
    const f32 base = *y + yOffset + capital->baseline + capital->height;
    const f32 xl = pen + g->left, yl = base - g->top;

    if (text_orientation) {
        /* down a tab, turned a quarter clockwise as textRenderGlyph's flipped
         * rectangle turns it: the pen runs down the screen, the line's baseline
         * at drawY less the capital's depth, the glyph's top to its right. The
         * turned glyph is a picture of its own (gevrBeanFontTurnedTile) */
        const f32 depth = capital->baseline + capital->height;
        const f32 drawY = *y + yOffset;
        /* across the tab the release's words stand a third taller than its
         * glyphs' own shape (measured on its briefing in Xenia, 2026-12-16) */
        const f32 top = g->top * (4.0f / 3.0f), height = g->height * (4.0f / 3.0f);
        const f32 left = drawY - (depth - top + height), right = drawY - (depth - top);
        const f32 down = pen + g->left;
        const void *tile = gevrBeanFontTurnedTile(font == ptrFontBankGothic, ch);
        if (tile && right > left && g->width > 0.0f) {
            gDPSetTextureLUT(gdl++, G_TT_NONE);
            gDPLoadTextureBlock(gdl++, tile, G_IM_FMT_RGBA, G_IM_SIZ_16b, 16, 16, 0, G_TX_CLAMP, G_TX_CLAMP, 4, 4, G_TX_NOLOD, G_TX_NOLOD);
            gSPTextureRectangle(gdl++,
                /* xl */ (s32)(left * 4) + text_y,
                /* yl */ (s32)(down * 4) + text_x,
                /* xh */ (s32)(right * 4) + text_y,
                /* yh */ (s32)((down + g->width) * 4) + text_x,
                /* tile */ G_TX_RENDERTILE,
                /* s */ 0,
                /* t */ 0,
                /* dsdx */ (s32)(16.0f / (right - left) * 0x400),
                /* dsdy */ (s32)(16.0f / g->width * 0x400));
        }
        pen += g->advance;
        *x = textFloor(pen);
        text_bean_frac = pen - *x;
        return gdl;
    }
    if (curchar->width > 0 && curchar->height > 0 && xl > 0 && xl <= viGetX() && yl <= viGetY()
            && pen >= clipX - 1 && xl + g->width <= clipX + clipWidth + 1
            && yl + g->height >= clipY && yl <= clipY + clipHeight) {
        gevrBeanFontRepaint(curchar, font == ptrFontBankGothic, ch);
        gDPSetTextureLUT(gdl++, G_TT_NONE);
        gDPLoadTextureBlock(gdl++, curchar->pixeldata, G_IM_FMT_I, G_IM_SIZ_8b, ((curchar->width + 7) & 0xF8), curchar->height, 0, G_TX_NOMIRROR | G_TX_WRAP, G_TX_NOMIRROR | G_TX_WRAP, G_TX_NOMASK, G_TX_NOMASK, 0, 0);
        if (outlined) {
            gDPSetPrimColor(gdl++, 0, 0, M_COLOR_R(outlineColour), M_COLOR_G(outlineColour), M_COLOR_B(outlineColour), M_COLOR_A(outlineColour));
            for (s32 ox = -1; ox < 2; ox++)
                for (s32 oy = -1; oy < 2; oy++)
                    if (ox != 0 || oy != 0)
                        gdl = textBeanQuad(gdl, xl + ox, yl + oy, g->width, g->height, curchar, clipY, clipHeight);
            gDPSetPrimColor(gdl++, 0, 0, M_COLOR_R(textColour), M_COLOR_G(textColour), M_COLOR_B(textColour), M_COLOR_A(textColour));
        }
        gdl = textBeanQuad(gdl, xl, yl, g->width, g->height, curchar, clipY, clipHeight);
    }
    pen += g->advance;
    *x = textFloor(pen);
    text_bean_frac = pen - *x;
    return gdl;
}

/* textMeasure at the release's spacing: 1 if Bean's font took it */
static s32 textBeanMeasure(s32 *textheight, s32 *textwidth, char *text, struct font *font, s32 lineheight)
{
    struct gevrBeanGlyph g;
    const f32 space = textBeanSpace(font);
    f32 width = 0.0f, longest = 0.0f;
    s32 ch;
    if (space <= 0.0f)
        return 0;
    *textheight = 0;
    for (; *text != '\0'; text++) {
        if (*text == ' ') {
            if (text[1] != '\n')
                width += space;
        } else if (*text == '\n') {
            if (width > longest)
                longest = width;
            width = 0.0f;
            *textheight += lineheight;
        } else {
            struct fontchar *c = &font->chars[((u8)*text < '!' || (u8)*text > '~' ? '?' : *text) - 0x21];
            if (textBeanGlyph(font, c, &ch, &g))
                width += g.advance;
            else
                width += c->width - text_spacing;
        }
    }
    if (width < longest)
        width = longest;
    *textwidth = (s32)(width + 0.5f);
    return 1;
}

/* a space's width for wrapping */
static s32 textSpaceWidth(struct font *font)
{
    const f32 space = textBeanSpace(font);
    return space > 0.0f ? (s32)(space + 0.5f) : SPACE_WIDTH;
}
#endif

Gfx *textRenderGlyph(Gfx *gdl, s32 *x, s32 *y, struct fontchar *curchar, struct fontchar *prevchar,
		struct font *font, s32 clipX, s32 clipY, s32 clipWidth, s32 clipHeight, s32 yOffset)
{
    s32 stack;
    s32 stack2;
	s32 kerningOffset;
    s32 drawY;

#ifdef GEVR
    {
        struct gevrBeanGlyph bean;
        s32 ch;
        if (textBeanGlyph(font, curchar, &ch, &bean))
            return textRenderBeanGlyph(gdl, x, y, curchar, font, ch, &bean, clipX, clipY, clipWidth, clipHeight, yOffset, 0, 0, 0);
    }
#endif
	drawY = *y + yOffset;
	kerningOffset = font->kerning[prevchar->kerningindex * 13 + curchar->kerningindex] + text_spacing;
    *x -= (kerningOffset - 1);

    if (text_orientation || (*x > 0 && *x <= viGetX() && drawY + curchar->baseline <= viGetY()))
    {
        if (clipX + clipWidth >= *x
				&& clipY + clipHeight >= curchar->baseline + drawY
				&& *x >= clipX
				&& curchar->baseline + drawY + curchar->height >= clipY)
        {
            if (curchar->index < 0x80)
            {
                gDPSetTextureLUT(gdl++, G_TT_NONE);

                /*
                gDPSetTextureImage(gdl++, G_IM_FMT_I, G_IM_SIZ_16b, 1, curchar->pixeldata);
                gDPSetTile(gdl++, G_IM_FMT_I, G_IM_SIZ_16b, 0, 0x0000, G_TX_LOADTILE, 0, G_TX_NOMIRROR | G_TX_WRAP, G_TX_NOMASK, G_TX_NOLOD, G_TX_NOMIRROR | G_TX_WRAP, G_TX_NOMASK, G_TX_NOLOD);
                gDPLoadSync(gdl++);
                gDPLoadBlock(gdl++, G_TX_LOADTILE, 0, 0, (curchar->unkc * curchar->height), 0);
                gDPPipeSync(gdl++);                
                gDPSetTile(gdl++,G_IM_FMT_I,G_IM_SIZ_8b,0,0,G_TX_RENDERTILE,0,G_TX_NOMIRROR | G_TX_WRAP,G_TX_NOMASK,G_TX_NOLOD,G_TX_NOMIRROR | G_TX_WRAP,G_TX_NOMASK,G_TX_NOLOD);
                gDPSetTileSize(gdl++, G_TX_RENDERTILE, 0, 0, (curchar->unkc - 1) << 2, (curchar->height - 1) << 2);
                */
#ifdef GEVR
                gevrBeanFontRepaint(curchar, font == ptrFontBankGothic, (int)(curchar - font->chars) + 0x21);
#endif
                gDPLoadTextureBlock(gdl++, curchar->pixeldata, G_IM_FMT_I, G_IM_SIZ_8b, ((curchar->width + 7) & 0xF8), curchar->height, 0, G_TX_NOMIRROR | G_TX_WRAP, G_TX_NOMIRROR | G_TX_WRAP, G_TX_NOMASK, G_TX_NOMASK, 0, 0);
            }
            else
            {
                gDPPipeSync(gdl++);
                gDPSetTextureLUT(gdl++, G_TT_IA16);

                if (g_JpnTextTlutNeedsLoad)
                {
                    g_JpnTextTlutNeedsLoad = 0;
                    
                    // FD100000 --------: gDPSetTextureImage(gdl++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 1, osVirtualToPhysical(D_80040EBC));
                    // E8000000 00000000: gDPTileSync(gdl++);
                    // F5000100 07000000: gDPSetTile(gdl++, G_IM_FMT_RGBA, G_IM_SIZ_4b, 0, 0x0100, G_TX_LOADTILE, 0, G_TX_NOMIRROR | G_TX_WRAP, G_TX_NOMASK, G_TX_NOLOD, G_TX_NOMIRROR | G_TX_WRAP, G_TX_NOMASK, G_TX_NOLOD);
                    // E6000000 00000000: gDPLoadSync(gdl++);
                    // F0000000 0703C000: gDPLoadTLUTCmd(gdl++, G_TX_LOADTILE, 15);
                    // E7000000 00000000: gDPPipeSync(gdl++);
                    gDPLoadTLUT_pal16(gdl++, 0, osVirtualToPhysical(g_JpnTextPalette0));

                    gDPLoadTLUT_pal16(gdl++, 1, osVirtualToPhysical(&g_JpnTextPalette1));
                }

                // FD500000 00000000: gDPSetTextureImage(gdl++, G_IM_FMT_CI, G_IM_SIZ_16b, 1, 0x00000000);
                // F5500000 07000000: gDPSetTile(gdl++, G_IM_FMT_CI, G_IM_SIZ_16b, 0, 0x0000, G_TX_LOADTILE, 0, G_TX_NOMIRROR | G_TX_WRAP, G_TX_NOMASK, G_TX_NOLOD, G_TX_NOMIRROR | G_TX_WRAP, G_TX_NOMASK, G_TX_NOLOD);
                // E6000000 00000000: gDPLoadSync(gdl++);
                // F3000000 07000000: gDPLoadBlock(gdl++, G_TX_LOADTILE, 0, 0, 0, 0);
                // E7000000 00000000: gDPPipeSync(gdl++);
                // F5400200 00080000: gDPSetTile(gdl++, G_IM_FMT_CI, G_IM_SIZ_4b, 1, 0x0000, G_TX_RENDERTILE, 0, G_TX_NOMIRROR | G_TX_CLAMP, G_TX_NOMASK, G_TX_NOLOD, G_TX_NOMIRROR | G_TX_WRAP, G_TX_NOMASK, G_TX_NOLOD);
                // F2000000 0003C000: gDPSetTileSize(gdl++, G_TX_RENDERTILE, 0, 0, qu102(15), 0);
                //
                // is this a call to gDPLoadTextureBlock ???
                
                gDPSetTextureImage(gdl++, G_IM_FMT_CI, G_IM_SIZ_16b, 1,  osVirtualToPhysical((void *) curchar->pixeldata));
                gDPSetTile(gdl++, G_IM_FMT_CI, G_IM_SIZ_16b, 0, 0x0000, G_TX_LOADTILE, 0, G_TX_NOMIRROR | G_TX_WRAP, G_TX_NOMASK, G_TX_NOLOD, G_TX_NOMIRROR | G_TX_WRAP, G_TX_NOMASK, G_TX_NOLOD);
                gDPLoadSync(gdl++);
                gDPLoadBlock(gdl++, G_TX_LOADTILE, 0, 0, (curchar->height << 2) - 1, 0x800);
                gDPPipeSync(gdl++);
                gDPSetTile(gdl++, G_IM_FMT_CI, G_IM_SIZ_4b, 1, 0x0000, G_TX_RENDERTILE, (curchar->index & 1), G_TX_NOMIRROR | G_TX_CLAMP, G_TX_NOMASK, G_TX_NOLOD, 2, 0, 0);
                gDPSetTileSize(gdl++, G_TX_RENDERTILE, 0, 0, 0x3c, (curchar->height - 1) << 2);
            }

            if ((*x + curchar->width) <= clipX + clipWidth)
            {
				if (clipY <= curchar->baseline + drawY)
                {
					if (curchar->baseline + drawY + curchar->height <= clipY + clipHeight)
                    {
                        if (text_orientation)
                        {
                            // E5000000 --------:
                            // B4000000 --------:
                            // B3000000 0400FC00:
                            gSPTextureRectangleFlip(gdl++,
                                /* xl */ (((drawY - curchar->baseline) - curchar->height) * 4) + text_y,
                                /* yl */ ((*x * 4) + text_x),
                                /* xh */ ((drawY - curchar->baseline) * 4) + text_y,
                                /* yh */ ((*x + curchar->width) * 4) + text_x ,
                                /* tile */  G_TX_RENDERTILE,
                                /* s */ text_t,
                                /* t */ ((curchar->height - 1) << 5) + text_s,
                                /* dsdx */ 0x400,
                                /* dsdy */ 0xfc00);
                        }
#ifdef GEVR
                        else if (text_scale != 1.0f)
                        {
                            f32 sx = text_scale_ox + (*x - text_scale_ox) * text_scale;
                            f32 sy = text_scale_oy + (drawY + curchar->baseline - text_scale_oy) * text_scale;
                            s32 step = (s32) (0x400 / text_scale);

                            gSPTextureRectangle(gdl++,
                                /* xl */ (s32) (sx * 4) + text_x,
                                /* yl */ (s32) (sy * 4) + text_y,
                                /* xh */ (s32) ((sx + curchar->width * text_scale) * 4) + text_x,
                                /* yh */ (s32) ((sy + curchar->height * text_scale) * 4) + text_y,
                                /* tile */  G_TX_RENDERTILE,
                                /* s */ text_s,
                                /* t */ text_t,
                                /* dsdx */ step,
                                /* dsdy */ step);
                        }
#endif
                        else
                        {
                            // E4000000 --------:
                            // B4000000 --------:
                            // B3000000 04000400:
                            gSPTextureRectangle(gdl++,
                                /* xl */ ((*x * 4) + text_x),
                                /* yl */ ((drawY + curchar->baseline) * 4) + text_y,
                                /* xh */ ((*x + curchar->width) * 4) + text_x ,
                                /* yh */ ((curchar->baseline + drawY + curchar->height) * 4) + text_y,
                                /* tile */  G_TX_RENDERTILE,
                                /* s */ text_s,
                                /* t */ text_t,
                                /* dsdx */ 0x400,
                                /* dsdy */ 0x400);
                        }

                    }
                    else if (curchar->baseline + drawY <= clipY + clipHeight)
                    {
                        // E4000000 --------:
                        // B4000000 --------:
                        // B3000000 04000400:
                        gSPTextureRectangle(gdl++,
                            /* xl */ ((*x * 4) + text_x),
                            /* yl */ ((drawY + curchar->baseline) * 4) + text_y,
                            /* xh */ ((*x + curchar->width) * 4) + text_x ,
                            /* yh */ clipY + clipHeight + text_y,
                            /* tile */  G_TX_RENDERTILE,
                            /* s */ text_s,
                            /* t */ text_t,
                            /* dsdx */ 0x400,
                            /* dsdy */ 0x400);
                    }
                }
                else
                {
                    if (curchar->baseline + drawY + curchar->height >= clipY)
                    {
                        // E4000000 --------:
                        // B4000000 --------:
                        // B3000000 04000400:
                        gSPTextureRectangle(gdl++,
                            /* xl */ ((*x * 4) + text_x),
                            /* yl */ (clipY * 4) + text_y,
                            /* xh */ ((*x + curchar->width) * 4) + text_x ,
                            /* yh */ ((curchar->baseline + drawY + curchar->height) * 4) + text_y,
                            /* tile */  G_TX_RENDERTILE,
                            /* s */ text_s,
                            /* t */ (((clipY - drawY) - curchar->baseline) << 5) + text_t,
                            /* dsdx */ 0x400,
                            /* dsdy */ 0x400);
                    }
                }
            }
        }
    }
    
    *x += curchar->width;
    return gdl;
}

/**
 * Render plain text with no outline e.g. briefings and watch menu text.
 */
Gfx *textRender(Gfx *gdl, s32 *x, s32 *y, char *text,
                struct fontchar *chars, struct font *font, u32 colour,
                s32 width, s32 height, u32 yOffset, s32 lineheight)
{
    s32 savedx;
	s32 savedy;
    s32 prevchar;
    s32 stack = 1;
    s32 stack2;
    s32 stack3;
    s32 stack4;
    //s32 stack5;
    
    g_JpnTextTlutNeedsLoad = 1;

    savedx = *x;
	savedy = *y;
    prevchar = 'H';
#ifdef GEVR
    text_bean_frac = 0.0f;
#endif

	if (lineheight == 0) {
		lineheight = chars['['].height + chars['['].baseline;
	}

	if (j_text_trigger != 0 && lineheight < 14) {
		lineheight = 14;
	}

    stack = colour; // ????????????
    gDPSetPrimColor(gdl++, 0, 0, M_COLOR_R(colour), M_COLOR_G(colour), M_COLOR_B(colour), M_COLOR_A(colour));
    
    while (*text != '\0')
    {
		if (*text == ' ') {
#ifdef GEVR
			if (!textBeanAdvanceSpace(font, x))
#endif
			*x += 5;
			prevchar = 'H';
			text++;
		} else if (*text == '\n') {
			prevchar = 'H';

            if ((overlap_correction >= 0) && (savedx == *x))
            {
                *y += overlap_correction;
            }
            else
            {
                *y += lineheight;
            }
            
			text++;
			*x = savedx;
#ifdef GEVR
			text_bean_frac = 0.0f;
#endif
#ifdef GEVR
		} else if (!j_text_trigger && ((u8)*text < '!' || (u8)*text > '~')) {
			/* The English font has no glyph cache for high bytes or controls. */
			gdl = textRenderGlyph(gdl, x, y, &chars['?' - 0x21], &chars[prevchar - 0x21], font, savedx, savedy, width, height, yOffset);
			prevchar = '?';
			text++;
#endif
		} else if (*text < 0x80) {
			gdl = textRenderGlyph(gdl, x, y, &chars[*text - 0x21], &chars[prevchar - 0x21], font, savedx, savedy, width, height, yOffset);
			prevchar = *text;
			text++;
		} else {
			u16 codepoint = ((*text & 0x7f) << 7) | (text[1] & 0x7f);
			struct fontchar sp74 = g_JpnGlyphDefaults;

			if (codepoint & 0x2000) {
				sp74.width = 15;
				sp74.height = 16;
			}

            // perfect dark: 0x3c8
#if defined(VERSION_EU) || defined(VERSION_JP)
            if ((codepoint & 0x1fff) >= 0x3c8)
#else
			if ((codepoint & 0x1fff) >= 0x3c7)
#endif
            {
				codepoint = 2;
			}

			sp74.index = codepoint + 0x80;
			sp74.pixeldata = (void *)langGetJpnCharPixels(codepoint);

			gdl = textRenderGlyph(gdl, x, y, &sp74, &sp74, font, savedx, savedy, width, height, yOffset);

			text += 2;
		}
	}
    return gdl;
}

/**
 * Draw individual characters with an outline.
 */
Gfx *textRenderGlyphOutlined(Gfx *gdl, s32 *x, s32 *y, struct fontchar *curchar, 
                       /*sp70*/ struct fontchar *prevchar, struct font *font, s32 clipX, s32 clipY, 
                       /*sp80*/u32 textColour, u32 outlineColour, s32 clipWidth, s32 clipHeight, 
                       /*sp90*/ s32 yOffset)
{
    s32 offsetX;
    s32 offsetY;
    s32 kerningOffset;
    s32 drawY;
    s32 tmpx;
    s32 tmpy;
    u32 rgba;

#ifdef GEVR
    {
        struct gevrBeanGlyph bean;
        s32 ch;
        if (textBeanGlyph(font, curchar, &ch, &bean))
            return textRenderBeanGlyph(gdl, x, y, curchar, font, ch, &bean, clipX, clipY, clipWidth, clipHeight, yOffset, 1, textColour, outlineColour);
    }
#endif
    drawY = *y + yOffset;

    kerningOffset = font->kerning[prevchar->kerningindex * 13 + curchar->kerningindex] + text_spacing;
    *x -= (kerningOffset - 1);

    if (*x > 0
            && *x <= viGetX()
            && drawY + curchar->baseline <= viGetY()
            && *x <= clipX + clipWidth
            && drawY + curchar->baseline <= clipY + clipHeight
            && *x >= clipX
            && drawY + curchar->baseline + curchar->height >= clipY) {
        if (curchar->index < 0x80) {
            gDPSetTextureLUT(gdl++, G_TT_NONE);
#ifdef GEVR
            gevrBeanFontRepaint(curchar, font == ptrFontBankGothic, (int)(curchar - font->chars) + 0x21);
#endif
            gDPLoadTextureBlock(gdl++, curchar->pixeldata, G_IM_FMT_I, G_IM_SIZ_8b, ((curchar->width + 7) & 0xF8), curchar->height, 0, G_TX_NOMIRROR | G_TX_WRAP, G_TX_NOMIRROR | G_TX_WRAP, G_TX_NOMASK, G_TX_NOMASK, 0, 0);
        } else {
            gDPPipeSync(gdl++);
            gDPSetTextureLUT(gdl++, G_TT_IA16);

            if (g_JpnTextTlutNeedsLoad) {
                g_JpnTextTlutNeedsLoad = 0;

                gDPLoadTLUT_pal16(gdl++, 0, osVirtualToPhysical(&g_JpnTextPalette0));
                gDPLoadTLUT_pal16(gdl++, 1, osVirtualToPhysical(&g_JpnTextPalette1));
            }

            gDPSetTextureImage(gdl++, G_IM_FMT_CI, G_IM_SIZ_16b, 1,  osVirtualToPhysical((void *) curchar->pixeldata));
            gDPSetTile(gdl++, G_IM_FMT_CI, G_IM_SIZ_16b, 0, 0x0000, G_TX_LOADTILE, 0, G_TX_NOMIRROR | G_TX_WRAP, G_TX_NOMASK, G_TX_NOLOD, G_TX_NOMIRROR | G_TX_WRAP, G_TX_NOMASK, G_TX_NOLOD);
            gDPLoadSync(gdl++);
            gDPLoadBlock(gdl++, G_TX_LOADTILE, 0, 0, (curchar->height << 2) - 1, 0x800);
            gDPPipeSync(gdl++);
            gDPSetTile(gdl++, G_IM_FMT_CI, G_IM_SIZ_4b, 1, 0x0000, G_TX_RENDERTILE, (curchar->index & 1), G_TX_NOMIRROR | G_TX_CLAMP, G_TX_NOMASK, G_TX_NOLOD, 2, 0, 0);
            gDPSetTileSize(gdl++, G_TX_RENDERTILE, 0, 0, 0x3c, (curchar->height - 1) << 2);
        }

        /**
         * Render outlines.
         * This is done by rendering the character 8 times in diffent offsets around the origin:
         * left/right/up/down and the four diagonals.
         */
        rgba = outlineColour;
        gDPSetPrimColor(gdl++, 0, 0, M_COLOR_R(rgba), M_COLOR_G(rgba), M_COLOR_B(rgba), M_COLOR_A(rgba));

        for (offsetX = -1; offsetX < 2; offsetX++) {
            for (offsetY = -1; offsetY < 2; offsetY++) {
                tmpx = *x + offsetX;
                tmpy = drawY + offsetY;

                if (offsetX != 0 || offsetY != 0) { // Skip the center since that will be covered by the main character anyway.
                    gdl = textDrawGlyphQuad(gdl, tmpx, tmpy, curchar, clipX, clipY, clipWidth, clipHeight);
                }
            }
        }

        // Render main character.
        tmpx = *x;
        tmpy = drawY;
        rgba = textColour;
        gDPSetPrimColor(gdl++, 0, 0, M_COLOR_R(rgba), M_COLOR_G(rgba), M_COLOR_B(rgba), M_COLOR_A(rgba));
        gdl = textDrawGlyphQuad(gdl, tmpx, tmpy, curchar, clipX, clipY, clipWidth, clipHeight);
    }

    *x += curchar->width;

    return gdl;
}

/**
 * Draw a quad for the current glyph, clipping it inside the region defined by clipX, clipY, clipWidth, and clipHeight.
 */
Gfx *textDrawGlyphQuad(Gfx *gdl, s32 x, s32 y, struct fontchar *curchar, s32 clipX, s32 clipY, s32 clipWidth, s32 clipHeight)
{
    if (clipX + clipWidth >= curchar->width + x) // Check if the glyph's right edge is inside or touching the clipping rect's right edge.
    {
        if (curchar->baseline + y >= clipY) // Check if the glyph's top is below the clip top.
        {
            if (clipY + clipHeight >= curchar->baseline + y + curchar->height) // Check if the glyph's bottom is above the clip bottom.
            {
                if (text_orientation) // Check if vertical text. Not sure if ever used for outlined text?
                {
                    gSPTextureRectangleFlip(gdl++, 
                        /* xl */ ((y - curchar->baseline) - curchar->height) << 2, 
                        /* yl */ x << 2, 
                        /* xh */ (y - curchar->baseline) << 2, 
                        /* yh */ (x + curchar->width) << 2, 
                        /* tile */ G_TX_RENDERTILE, 
                        /* s */ 0, 
                        /* t */ (curchar->height - 1) << 5, 
                        /* dsdx */ 0x400, 
                        /* dsdy */ 0xFC00);
                }
                else
                {
                    gSPTextureRectangle(gdl++, 
                        /* xl */ x << 2, 
                        /* yl */ (y + curchar->baseline) << 2, 
                        /* xh */ (x + curchar->width << 2), 
                        /* yh */ (curchar->baseline + y + curchar->height) << 2, 
                        /* tile */ G_TX_RENDERTILE, 
                        /* s */ 0, 
                        /* t */ 0, 
                        /* dsdx */ 0x400, 
                        /* dsdy */ 0x400);
                }
            }
            else if (clipY + clipHeight >= curchar->baseline + y) // Glyph bottom is below the clipping rectangle.
            {
                // Bottom coordinates clipped to savedy + height.
                gSPTextureRectangle(gdl++, 
                    /* xl */ x << 2, 
                    /* yl */ (y + curchar->baseline) << 2, 
                    /* xh */ (x + curchar->width) << 2, 
                    /* yh */ (clipY + clipHeight << 2), 
                    /* tile */ G_TX_RENDERTILE, 
                    /* s */ 0, 
                    /* t */ 0, 
                    /* dsdx */ 0x400, 
                    /* dsdy */ 0x400); 
            }
        }
        else if (curchar->baseline + y + curchar->height >= clipY) // Glyph top is above the clipping rectangle.
        {
            gSPTextureRectangle(gdl++, // Top clipped to fit.
                /* xl */ x << 2, 
                /* yl */ clipY<< 2, 
                /* xh */ (x + curchar->width) << 2, 
                /* yh */ (curchar->baseline + y + curchar->height) << 2, 
                /* tile */ G_TX_RENDERTILE, 
                /* s */ 0, 
                /* t */ ((clipY - curchar->baseline) - y) << 5, 
                /* dsdx */ 0x400, 
                /* dsdy */ 0x400);
        }
    }

    return gdl;
}

/**
 * Draw strings of text with an outline.
 * Used for ammo counter, bottom left HUD messages, countdown timers.
 * Also used for rendering outlines on folder menu text in JP version.
 */
Gfx *textRenderOutlined(Gfx *gdl, s32 *x, s32 *y, 
                    char *text, struct fontchar *chars, struct font *font, 
                    u32 colour, u32 colour2, s32 width, s32 height, 
                    s32 yOffset, s32 lineheight)
{
    u16 codepoint;
	s32 savedy;
    s32 savedx;
    struct fontchar sp74;
    s32 prevchar;
    
    g_JpnTextTlutNeedsLoad = 1;

    savedx = *x;
	savedy = *y;
    prevchar = 'H';
#ifdef GEVR
    text_bean_frac = 0.0f;
#endif

	if (lineheight == 0) {
		lineheight = chars['['].height + chars['['].baseline;
	}

	if (j_text_trigger != 0 && lineheight < 14) {
		lineheight = 14;
	}
    
    while (*text != '\0')
    {
		if (*text == ' ') {
#ifdef GEVR
			if (!textBeanAdvanceSpace(font, x))
#endif
			*x += SPACE_WIDTH;
			prevchar = 'H';
			text++;
		} else if (*text == '\n') {
			prevchar = 'H';
			*x = savedx;
#ifdef GEVR
			text_bean_frac = 0.0f;
#endif
			*y += lineheight;
			text++;
#ifdef GEVR
		} else if (!j_text_trigger && ((u8)*text < '!' || (u8)*text > '~')) {
			gdl = textRenderGlyphOutlined(gdl, x, y, &chars['?' - 0x21], &chars[prevchar - 0x21], font, savedx, savedy, colour, colour2, width, height, yOffset);
			prevchar = '?';
			text++;
#endif
		} else if (*text < 0x80) {
            // Render individual characters with outline.
            gdl = textRenderGlyphOutlined(gdl, x, y, &chars[*text - 0x21], &chars[prevchar - 0x21], font, savedx, savedy, colour, colour2, width, height, yOffset);
			prevchar = *text;
			text++;
		} else {
            codepoint = ((*text & 0x7f) << 7) | (text[1] & 0x7f);
            sp74 = g_JpnGlyphDefaultsOutlined;

			if (codepoint & 0x2000) {
				sp74.width = 15;
				sp74.height = 16;
			}

#if defined(VERSION_EU) || defined(VERSION_JP)
            if ((codepoint & 0x1fff) >= 0x3c8)
#else
			if ((codepoint & 0x1fff) >= 0x3c7)
#endif
            {
				codepoint = 2;
			}

			sp74.index = codepoint + 0x80;
			sp74.pixeldata = (void *)langGetJpnCharPixels(codepoint);

            // Render Japanese characters with outline.
            gdl = textRenderGlyphOutlined(gdl, x, y, &sp74, &sp74, font, savedx, savedy, colour, colour2, width, height, yOffset);

			text += 2;
		}
	}

    return gdl;
}

void textMeasure(s32 *textheight, s32 *textwidth, char *text, struct fontchar *font1, struct font *font2, s32 lineheight)
{
    char prevchar;
	s32 longest;
	s32 tmp;

	prevchar = 'H';
    tmp = 0;
	longest = 0;
	*textheight = 0;
	*textwidth = 0;

    if (lineheight == 0)
    {
		lineheight = font1['['].baseline + font1['['].height;
    }
    
    if ((j_text_trigger) && (lineheight < 14))
    {
        lineheight = 14;
    }
#ifdef GEVR
    if (textBeanMeasure(textheight, textwidth, text, font2, lineheight))
        return;
#endif

    while (*text != '\0')
    {
        if (*text == ' ')
        {
            // Space
            if (text[1] != '\n') {
                *textwidth += SPACE_WIDTH;
            }

            prevchar = 'H';
            text++;
        }
        else if (*text == '\n')
        {
            // Line break
            if (*textwidth > longest) {
                longest = *textwidth;
            }

            *textwidth = 0;
            *textheight += lineheight;
            text++;
        }
#ifdef GEVR
        else if (!j_text_trigger && ((u8)*text < '!' || (u8)*text > '~'))
        {
            /* Match the replacement glyph used by the renderers above. */
            tmp = font2->kerning[font1[prevchar - 0x21].kerningindex * 13 + font1['?' - 0x21].kerningindex] + text_spacing - 1;
            *textwidth = font1['?' - 0x21].width + *textwidth - tmp;
            prevchar = '?';
            text++;
        }
#endif
        else if (*text < 0x80)
        {
            // Normal single-byte character
            tmp = font2->kerning[font1[prevchar - 0x21].kerningindex * 13 + font1[*text - 0x21].kerningindex] + text_spacing - 1;
            *textwidth = font1[*text - 0x21].width + *textwidth - tmp;

            prevchar = *text;
            text++;
        }
        else if (*text < 0xC0)
        {
            // Multi-byte character
            tmp = font2->kerning[0] + text_spacing - 1;
            *textwidth = *textwidth - tmp + 11;
            text += 2;
        }
        else
        {
            // Multi-byte character
            tmp = font2->kerning[0] + text_spacing - 1;
            *textwidth = *textwidth - tmp + 15;
            text += 2;
        }
    };
    
    if (*textwidth < longest)
    {
        *textwidth = longest;
    }
}

void textWrap(s32 wrapwidth, char *src, char *dst, struct fontchar *chars, struct font *font)
{
	s32 curlinewidth = 0;
	bool itfits;
	s32 wordlen;
	s32 wordwidth;
	s32 wordheight = 0;
	s32 more = 1;
	s32 v1;
	s32 i;
	u32 stack;
	char curword[32];

    while (more == 1) {
		// Load the next word
		wordwidth = 0;
		wordlen = 0;
		v1 = 0;

        // Read one word into the curword buffer.
        while (*src > ' ')
        {
            curword[wordlen] = *src;
			v1 += chars[*src - 0x21].width;
			src++;
			wordlen++;

            if (curword[wordlen - 1] >= 0x80)
            {
                curword[wordlen] = *src;
                v1 += chars[*src - 0x21].width;
                src++;
                wordlen++;
            }
        }
        
        // Null terminate the word
        curword[wordlen] = '\0';

        textMeasure(&wordheight, &wordwidth, curword, chars, font, 0);

        // Track the current line's pixel length
        curlinewidth += wordwidth;

        if (curlinewidth <= wrapwidth) {
            itfits = 1;
        } else {
            itfits = 0;
        }

        if (*src == '\n')
        {
            // Write a new line and indent
			if (!itfits) {
				*dst = '\n';
				dst++;

				for (i = 0; i < text_wordwrap; i++) {
					*dst = ' ';
					dst++;
				}
			}

			curlinewidth = 0;

			// Write the current word
			for (i = 0; i < wordlen; i++) {
				*dst = curword[i];
				dst++;
			}

			// Write the original new line that was in src
			*dst = '\n';
			dst++;
        }
        else if (*src == ' ')
        {
            if (!itfits)
            {
				// Write a new line and indent
				*dst = '\n';
				dst++;

				for (i = 0; i < text_wordwrap; i++)
                {
					*dst = ' ';
					dst++;
				}

#ifdef GEVR
				curlinewidth = text_wordwrap * textSpaceWidth(font) + wordwidth;
#else
				curlinewidth = text_wordwrap * SPACE_WIDTH + wordwidth;
#endif
			}

#ifdef GEVR
			curlinewidth += textSpaceWidth(font);
#else
			curlinewidth += SPACE_WIDTH;
#endif

			// Write the current word
			for (i = 0; i < wordlen; i++) {
				*dst = curword[i];
				dst++;
			}

			// Write the trailing space
			*dst = ' ';
			dst++;
        }
        else if (*src == '\0')
        {
            more = 0;

			if (!itfits) {
				// Write a new line and indent
				*dst = '\n';
				dst++;

				for (i = 0; i < text_wordwrap; i++) {
					*dst = ' ';
					dst++;
				}
			}

			// Write the current word
			for (i = 0; i < wordlen; i++) {
				*dst = curword[i];
				dst++;
			}

			// Write the null terminator
			*dst = '\0';
        }

        src++;
    }
}

// Unreferenced
void sub_GAME_7F0AEF0C(s32 arg0, s32 arg1, s32 arg2, s32 arg3) {

}

// Unreferenced
u32 sub_GAME_7F0AEF20(u32 param_1,u32 param_2){
  return param_1;
}

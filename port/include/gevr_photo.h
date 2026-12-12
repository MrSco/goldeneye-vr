#ifndef GEVR_PHOTO_INCLUDED
#define GEVR_PHOTO_INCLUDED
/* A player's photos (docs/in-game-launcher.md step 6b): a front and a side
 * picture of their face, lined up on the FACE page and kept per seat as one
 * 256 x 128 PNG in the save folder ($S/photos/player<N>.png): the front on
 * the left half, the side on the right; a half not set is clear (alpha 0).
 * The front is the seat's portrait; the head draws both (projected). */
#include <PR/ultratypes.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GEVR_PHOTO_SIZE 128            /* each half, square */
#define GEVR_PHOTO_W (GEVR_PHOTO_SIZE * 2)
#define GEVR_PHOTO_H GEVR_PHOTO_SIZE
#define GEVR_PHOTO_SEATS 4
#define GEVR_PHOTO_SOURCE_MAX 1024     /* a picked picture is scaled down to this on its long side */

enum { GEVR_PHOTO_FRONT = 0, GEVR_PHOTO_SIDE = 1 };

/* The face's oval in a photo (0..1 across and down): the line-up draws it, the
 * head takes the photo only inside it. The front's runs from the hairline to
 * the chin (nine tenths down), the eyes on its two-fifths line; the side's is
 * rounder, about the ear in the middle. */
#define GEVR_PHOTO_OVAL_CY 0.5f
#define GEVR_PHOTO_OVAL_RX 0.34f
#define GEVR_PHOTO_OVAL_RY 0.42f
#define GEVR_PHOTO_OVAL_SIDE_RX 0.44f
#define GEVR_PHOTO_OVAL_SIDE_RY 0.44f

typedef struct GevrImage {
    s32 w;
    s32 h;
    u8 *rgba;   /* w * h * 4, malloc'd */
} GevrImage;

/* any picture stb_image reads (JPEG, PNG, BMP, GIF, ...), turned upright by its
 * EXIF orientation (a phone's JPEG), scaled down to GEVR_PHOTO_SOURCE_MAX: 1, or
 * 0 (unreadable; *out cleared) */
s32 gevrPhotoDecodeFile(const char *path, GevrImage *out);
s32 gevrPhotoDecodeMem(const u8 *data, s32 size, GevrImage *out);
void gevrImageFree(GevrImage *img);

/* the line-up: the square of source pixels centred on (cx, cy), span across, into
 * dst (GEVR_PHOTO_SIZE square, RGBA, row pitch GEVR_PHOTO_W * 4 so it can be a
 * half of the seat's image); beyond the picture's edges, its edge pixels */
void gevrPhotoCrop(const GevrImage *src, f32 cx, f32 cy, f32 span, u8 *dst, s32 pitch);
/* where a picture starts on the line-up: centred, the square its short side */
void gevrPhotoFit(const GevrImage *src, f32 *cx, f32 *cy, f32 *span);

/* Others' photos (step 6c): a match slot's, as the match connection brought
 * them (net_core.c NET_MSG_LOBBY_PHOTO), never saved. Their ids follow the
 * seats' and the line-up's: every call below that takes a seat takes these too. */
#define GEVR_PHOTO_OTHERS 8                          /* net_protocol.h GEVR_MAX_PLAYERS */
#define GEVR_PHOTO_OTHER(slot) (GEVR_PHOTO_SEATS + 1 + (slot))
/* the line-up's live photos: the seat's with the half being lined up cut as it stands
 * (the FACE preview's head wears them while the page is up), never saved or sent */
#define GEVR_PHOTO_LIVE (GEVR_PHOTO_SEATS + 1 + GEVR_PHOTO_OTHERS)
#define GEVR_PHOTO_IDS (GEVR_PHOTO_LIVE + 1)
#define GEVR_PHOTO_IS_SEAT(id) ((id) >= 0 && (id) < GEVR_PHOTO_SEATS)
#define GEVR_PHOTO_IS_OTHER(id) ((id) > GEVR_PHOTO_SEATS && (id) < GEVR_PHOTO_LIVE)
#define GEVR_PHOTO_PACK_MAX (48 * 1024)              /* a packed photo's bytes at most */

/* the seat's photos (a seat 0..3, or GEVR_PHOTO_OTHER(slot)), GEVR_PHOTO_W x
 * GEVR_PHOTO_H RGBA (NULL: none set); the version changes with every change
 * (a texture's key) */
const u8 *gevrPhotoSeat(s32 seat);
u32 gevrPhotoVersion(s32 seat);
s32 gevrPhotoHas(s32 seat, s32 half);
/* a seat's photos as the match connection carries them: a JPEG of the whole
 * picture (malloc'd, at most GEVR_PHOTO_PACK_MAX) and the halves set (bit 0
 * the front, bit 1 the side). 1, or 0 with none set */
s32 gevrPhotoPack(s32 seat, u8 **data, s32 *size, u8 *halves);
/* the same of a picture file of GEVR_PHOTO_W x GEVR_PHOTO_H (a saved face's cut,
 * its halves set where opaque): 1, or 0 (unreadable, the wrong size, none set) */
s32 gevrPhotoPackFile(const char *path, u8 **data, s32 *size, u8 *halves);
/* a packed photo as gevrPhotoPack makes them, read from its header only (nothing
 * decoded): a JPEG of GEVR_PHOTO_W x GEVR_PHOTO_H, at most GEVR_PHOTO_PACK_MAX
 * bytes, halves 1..3. 1 or 0: a peer's that is not goes no further */
s32 gevrPhotoPackValid(const u8 *data, s32 size, u8 halves);
/* a slot's photos as they arrived (data NULL or size 0: none): 1 read, 0 not */
s32 gevrPhotoOtherSet(s32 slot, const u8 *data, s32 size, u8 halves);
/* every slot's gone (the match left) */
void gevrPhotoOthersClear(void);
/* sets a half from a line-up (pixels NULL clears it), saves, syncs: 1 or 0 */
s32 gevrPhotoSet(s32 seat, s32 half, const u8 *pixels, s32 pitch);
/* forgets what was read: the next ask reads the file again (a sync brought it) */
void gevrPhotoReload(void);

/* The saved faces (owner, 2026-12-05): up to GEVR_FACES, face i's cut in
 * $S/photos/face<i>.png (256 x 128: the front left, the side right) with its line-ups'
 * pictures and fits beside it, its name and look in the ini (Face<i>Name, Chr, Outfit,
 * Head: an empty name is a free place). Each seat wears one (MpFace, Guest2Face..
 * Guest4Face; -1 none) and its photos are that face's cut. The sync carries the cuts and
 * the keys; a match carries the worn cut alone (6c); the library is never sent. */
#define GEVR_FACES 10
#define GEVR_FACE_NAME 16                    /* a name's bytes, its end included */
s32 gevrFaceUsed(s32 face);
const char *gevrFaceName(s32 face);          /* "" for a free place */
/* the look the face wears: 1, or 0 for a free place */
s32 gevrFaceLook(s32 face, s32 *chr, s32 *outfit, s32 *head);
/* the hands the face wears (gevr_look.h GEVR_HANDS_*), 0 Auto or a free place */
s32 gevrFaceHands(s32 face);
/* the cut's full path: 1, or 0 when there is none (a free place, or no photo yet) */
s32 gevrFacePath(s32 face, char *out, s32 size);
s32 gevrFaceCount(void);                     /* the places used */
s32 gevrFaceOfSeat(s32 seat);                /* the face the seat wears, -1 none */
/* a new face in a free place: the seat's look and name (else "Face <n>"), worn by the
 * seat, no photos. Its place, or -1 when all GEVR_FACES are used. Saves the settings */
s32 gevrFaceNew(s32 seat);
/* the seat wears the face (-1: none), and the face's look goes on it. Saves */
void gevrFaceChoose(s32 seat, s32 face);
/* names it (spaces at the ends trimmed; an empty name changes nothing). Saves */
void gevrFaceRename(s32 face, const char *name);
/* gone: its files, its name and look; a seat that wore it wears none. Saves */
void gevrFaceDelete(s32 face);
/* the seat's look changed: the face it wears keeps it (the caller saves) */
void gevrFaceLookChanged(s32 seat);

/* A half's fit (GE32's LINE UP page): the square of its picture the cut is, turned
 * and mirrored. The points marked set it (gevrPhotoFitMarks); Size, Turn, Mirror and
 * the stick change it after. */
#define GEVR_PHOTO_MARKS 4               /* the front's: the eye on the left, on the right, the nose, the mouth */
#define GEVR_PHOTO_MARKS_SIDE 3          /* the side's: the ear, the nose tip, the chin */
#define GEVR_PHOTO_SIZE_MIN 20           /* Size: 100 the picture's height across the cut (the side's 1.15) */
#define GEVR_PHOTO_SIZE_MAX 800
#define GEVR_PHOTO_SIZE_STEP 1.04f       /* GE32's: a step of Size is 4% */
#define GEVR_PHOTO_TURN_STEP 2           /* and of Turn two degrees */
typedef struct GevrPhotoFit {
    f32 cx;          /* the cut's middle on the picture, its pixels */
    f32 cy;
    f32 span;        /* the cut's side, the picture's pixels */
    f32 turn;        /* degrees: the cut's across runs this far clockwise on the picture */
    s32 mirror;      /* left and right swapped (a side photo looking right) */
    s32 marks;       /* points marked */
    f32 mark[GEVR_PHOTO_MARKS][2];   /* each on the picture, 0..1 of its width and height */
} GevrPhotoFit;

/* a half's marks: how many, the one asked for ("the eye on the left", ...), and where
 * the cut puts each (0..1 across and down; the head's frame, gevr_photohead.c phPhotoAt) */
s32 gevrPhotoMarkCount(s32 half);
const char *gevrPhotoMarkName(s32 half, s32 i);
void gevrPhotoMarkTarget(s32 half, s32 i, f32 *u, f32 *v);
/* the fit the marks make: where, how big and turned (the side's mirrored when it looks
 * right); 1, or 0 (on top of each other: fit unchanged) */
s32 gevrPhotoFitMarks(const GevrImage *src, s32 half, GevrPhotoFit *fit);
/* a picture's first fit: centred, Size 100; the whole of it (Mark points' view) */
void gevrPhotoFitStart(const GevrImage *src, s32 half, GevrPhotoFit *fit);
void gevrPhotoFitWhole(const GevrImage *src, GevrPhotoFit *fit);
/* the cut a fit takes (GEVR_PHOTO_SIZE square into dst, row pitch bytes); quick: one
 * read a pixel (the live preview), else the full filter (what is kept) */
void gevrPhotoCropFit(const GevrImage *src, const GevrPhotoFit *fit, u8 *dst, s32 pitch, s32 quick);
/* Size and Turn as the page shows them, whole numbers; Size scaled by a factor */
s32 gevrPhotoFitSize(const GevrImage *src, s32 half, const GevrPhotoFit *fit);
void gevrPhotoFitScale(const GevrImage *src, s32 half, GevrPhotoFit *fit, f32 by);
s32 gevrPhotoFitTurn(const GevrPhotoFit *fit);
/* the fit kept beside a seat's half: as text (with the picture's size and a sum of
 * the cut it made), and back (1, or 0 unreadable) */
s32 gevrPhotoFitWrite(const GevrPhotoFit *fit, s32 w, s32 h, u32 cut, char *out, s32 size);
s32 gevrPhotoFitRead(const char *text, GevrPhotoFit *fit, s32 *w, s32 *h, u32 *cut);

/* The line-up page: a picture (picked, or the one kept beside the half) and its fit,
 * kept as a seat's half with the picture and the fit beside it
 * ($S/photos/player<N>-front.jpg and -front.txt; never synced or sent). */
/* whose half it is: first, before a picture opens */
void gevrPhotoLineupFor(s32 seat, s32 half);
/* a picked picture (a phone's JPEG turned upright): Size 100, centred */
s32 gevrPhotoLineupOpen(const char *path);
/* the seat's half as it was lined up: its kept picture and fit, else the cut itself
 * (another device's, or kept before pictures were); 1, or 0 none set */
s32 gevrPhotoLineupOpenKept(s32 seat, s32 half);
void gevrPhotoLineupClose(void);
s32 gevrPhotoLineupActive(void);
void gevrPhotoLineupPicture(s32 *w, s32 *h);
void gevrPhotoLineupGetFit(GevrPhotoFit *fit);
void gevrPhotoLineupSetFit(const GevrPhotoFit *fit);
/* Mark points' view: the whole picture in the box, no turn, no mirror */
void gevrPhotoLineupWhole(void);
/* dx, dy: the box's widths; positive moves the picture right and down in the box */
void gevrPhotoLineupMove(f32 dx, f32 dy);
/* by > 1 zooms in (a smaller square of the picture: Size up) */
void gevrPhotoLineupZoom(f32 by);
s32 gevrPhotoLineupSize(void);
s32 gevrPhotoLineupTurn(void);
void gevrPhotoLineupTurnBy(f32 degrees);
s32 gevrPhotoLineupMirror(void);
void gevrPhotoLineupSetMirror(s32 on);
/* mark i placed (u, v: 0..1 of the picture); the last one fits: 1 fitted */
s32 gevrPhotoLineupMark(s32 i, f32 u, f32 v);
/* a point of the box (the cut, 0..1 across and down) on the picture, 0..1, and back */
void gevrPhotoLineupCutToPicture(f32 cu, f32 cv, f32 *u, f32 *v);
void gevrPhotoLineupPictureToCut(f32 u, f32 v, f32 *cu, f32 *cv);
/* the box's view (GEVR_PHOTO_STANDIN_LINEUP) and the live photos made again if the
 * line-up changed (at most every other call): GEVR_PHOTO_LIVE, or -1 none */
s32 gevrPhotoLineupLive(void);
s32 gevrPhotoLineupKeep(s32 seat, s32 half);

/* Drawing them (fast3d, gfx_pc.cpp): a 16x16 stand-in a display list loads,
 * drawn as the picture behind it: 0..3 the seats' photos, 4 the line-up's
 * view (its cut, a checkerboard where the picture is not), then others'
 * (GEVR_PHOTO_OTHER) and the live ones (GEVR_PHOTO_LIVE). Its version changes with the picture and is part of fast3d's
 * texture key, so whatever draws it (the front end, a head) gets the new one
 * uploaded with nothing to say. */
#define GEVR_PHOTO_STANDIN_LINEUP GEVR_PHOTO_SEATS
const void *gevrPhotoStandin(s32 which);
u32 gevrPhotoStandinVersion(s32 which);
int gevrPhotoPicture(const void *addr, const u8 **rgba, int *w, int *h, u32 *version);
/* a triangle's texture coordinate on a stand-in, u 0..1 across (or down) the picture:
 * 10.5 texels of the stand-in's 16. fast3d adds half a texel to a filtered
 * triangle's (gfx_pc.cpp uvCentre), a texel of the stand-in being a sixteenth of
 * the picture: it is taken back here. */
static inline s16 gevrPhotoTexel(f32 u)
{
    const f32 s = u * 16.0f * 32.0f - 16.0f;
    return (s16)(s < -32000.0f ? -32000.0f : s > 32000.0f ? 32000.0f : s);
}

/* the platform's picker for a picture (vr_menus.cpp): 1 opened (or answered
 * at once), 0 none here; the poll: 0 still open, 1 chosen (path: the file to
 * read), -1 none chosen or it failed, -2 it could not open (a browser opens it
 * only after a click or a key on the page, not a pad's press) */
s32 gevrPhotoPickOpen(void);
s32 gevrPhotoPickPoll(char *path, s32 size);

/* the cut the seat wears, "photos/face<i>.png" (the save folder's relative name), or
 * NULL when it wears no face. Before the library a seat's were photos/player<N>.png:
 * the first ask makes each such file a face, which its seat wears */
const char *gevrPhotoFileName(s32 seat);
/* PNG, 8-bit RGBA: 1 or 0 */
s32 gevrPngWrite(const char *path, const u8 *rgba, s32 w, s32 h);

#ifdef __cplusplus
}
#endif
#endif

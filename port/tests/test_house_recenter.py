"""Your House through a recenter (owner 2026-12-07: "if I hold the right menu to recenter, it
screws up all the positioning of the space"). A recenter moves the play space, never the room.
The house now takes where the play space went from the scan's own entities, located again each
frame (port/vr/vr_openxr.cpp vr_house_anchor_*), not from the runtime's event alone.

The production functions are compiled against a mock runtime whose play space is moved the way
a recenter moves it, with no event at all; the frame math is port/src/gevr_house.c's own. A
lamp of the room must land where it did before, through two recenters, a lost anchor, and
tracking's own centimetre left alone. On the headset, data/gevr_recenter.txt makes the same
move for real (docs/house-mixed-reality.md).
"""
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[2]
engine = (root / 'port/vr/vr_openxr.cpp').read_text(encoding='utf-8').replace('\r\n', '\n')


def function(signature, source=engine):
    match = re.search(re.escape(signature) + r'\s*\{', source)
    assert match, signature
    end = match.end()
    depth = 1
    while depth:
        depth += (source[end] == '{') - (source[end] == '}')
        end += 1
    return source[match.start():end]


def span(start, stop, source=engine):
    a = source.index(start)
    return source[a:source.index(stop, a)]


FIXTURE = r'''
#include <openxr/openxr.h>
#include "gevr_house.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <utility>
#include <vector>
#define LOGI(...) (printf(__VA_ARGS__), printf("\n"))

static struct { XrSession session; XrSpace playSpace; } g_vrState;

/* the room: each anchor's pose in the world (the first play space) */
struct Pose { float q[4]; float p[3]; };
static Pose s_anchor[4];
static bool s_lost[4];
/* the play space now: its origin's yaw and spot in the world, as a recenter leaves it */
static float s_playYaw, s_playPos[3];

static void rotY(float deg, const float in[3], float out[3]) {
    const float a = deg * 0.017453292f, c = cosf(a), s = sinf(a);
    out[0] = c * in[0] + s * in[2]; out[1] = in[1]; out[2] = -s * in[0] + c * in[2];
}
static void qmul(const float a[4], const float b[4], float o[4]) {   /* x y z w */
    o[0] = a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1];
    o[1] = a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0];
    o[2] = a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3];
    o[3] = a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2];
}
static void worldToPlay(const float w[3], float out[3]) {
    const float d[3] = { w[0] - s_playPos[0], w[1] - s_playPos[1], w[2] - s_playPos[2] };
    rotY(-s_playYaw, d, out);
}

XrResult XRAPI_CALL xrLocateSpace(XrSpace space, XrSpace base, XrTime, XrSpaceLocation *loc) {
    const int i = (int)(uintptr_t)space - 1;
    if (base != g_vrState.playSpace || i < 0 || i >= 4) return XR_ERROR_HANDLE_INVALID;
    loc->locationFlags = s_lost[i] ? 0 : (XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_VALID_BIT);
    float p[3];
    worldToPlay(s_anchor[i].p, p);
    const float h = -s_playYaw * 0.017453292f * 0.5f;
    const float turn[4] = { 0.0f, sinf(h), 0.0f, cosf(h) };
    float q[4];
    qmul(turn, s_anchor[i].q, q);
    loc->pose.position = { p[0], p[1], p[2] };
    loc->pose.orientation = { q[0], q[1], q[2], q[3] };
    return XR_SUCCESS;
}

/* GLOBALS */

/* FUNCTIONS */

static int s_failed;
static void check(bool ok, const char *what) { if (!ok) { fprintf(stderr, "FAIL: %s\n", what); s_failed++; } }

/* a point of the room, seen in the play space now, put through the house's frame: the first
 * play space's spot for it, which must never change */
static bool lampHolds(const float lampWorld[3]) {
    float play[3], first[3];
    worldToPlay(lampWorld, play);
    gevrHouseFrameApply(gevrHousePlayFrame(), play, first);
    return fabsf(first[0] - lampWorld[0]) < 0.005f && fabsf(first[1] - lampWorld[1]) < 0.005f
        && fabsf(first[2] - lampWorld[2]) < 0.005f;
}

static void anchor(int i, float yawDeg, bool floorPlane, float x, float y, float z) {
    const float h = yawDeg * 0.017453292f * 0.5f;
    const float yaw[4] = { 0.0f, sinf(h), 0.0f, cosf(h) };
    /* a floor plane: its Z (the normal) stands up, a quarter turn about X */
    const float up[4] = { -0.70710678f, 0.0f, 0.0f, 0.70710678f };
    const float none[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
    qmul(yaw, floorPlane ? up : none, s_anchor[i].q);
    s_anchor[i].p[0] = x; s_anchor[i].p[1] = y; s_anchor[i].p[2] = z;
}

static void recenter(float yawDeg, float x, float y, float z) {
    /* the new origin at (yaw, x y z) in the old play space */
    const float step[3] = { x, y, z };
    float r[3];
    rotY(s_playYaw, step, r);
    s_playPos[0] += r[0]; s_playPos[1] += r[1]; s_playPos[2] += r[2];
    s_playYaw += yawDeg;
}

int main() {
    g_vrState.playSpace = (XrSpace)(uintptr_t)77;
    anchor(0, 20.0f, true, 1.5f, 0.0f, -2.5f);    /* the floor */
    anchor(1, 70.0f, false, -1.0f, 1.2f, -3.0f);  /* a wall */
    anchor(2, -35.0f, false, 2.0f, 0.4f, 1.0f);   /* a table */
    for (int i = 0; i < 3; i++) g_sceneChildSpaces.push_back((XrSpace)(uintptr_t)(i + 1));
    const float lamp[3] = { 0.8f, 1.6f, -1.9f }, door[3] = { -2.6f, 1.0f, 3.1f };

    vr_house_anchor_take(1);
    check(g_houseAnchors.size() == 3, "the scan's located entities become its anchors");
    check(vr_house_anchor_tick(2) && lampHolds(lamp), "nothing moved: the house stays");

    recenter(40.0f, 0.5f, 0.0f, -1.0f);
    check(!lampHolds(lamp), "the recenter moved the play space (the test moves something)");
    check(vr_house_anchor_tick(3), "an anchor decides the frame");
    check(lampHolds(lamp) && lampHolds(door), "a recenter with no event: the room's points stay where they were");

    recenter(-170.0f, -2.0f, 0.04f, 0.7f);
    vr_house_anchor_tick(4);
    check(lampHolds(lamp) && lampHolds(door), "a second recenter, through 180 degrees and a floor change");

    s_lost[0] = true;
    recenter(15.0f, 0.3f, 0.0f, 0.3f);
    check(vr_house_anchor_tick(5), "the floor lost: the wall decides");
    check(lampHolds(lamp) && lampHolds(door), "...and the room still holds");

    {
        const GevrHouseFrame before = *gevrHousePlayFrame();
        s_anchor[1].p[0] += 0.01f;   /* tracking's own centimetre */
        vr_house_anchor_tick(6);
        const GevrHouseFrame after = *gevrHousePlayFrame();
        check(before.yaw == after.yaw && before.x == after.x && before.z == after.z, "tracking's own centimetre moves nothing");
        s_anchor[1].p[0] -= 0.01f;
    }

    s_lost[1] = s_lost[2] = true;
    check(!vr_house_anchor_tick(7), "no anchor locates: the runtime's events decide");
    s_lost[0] = s_lost[1] = s_lost[2] = false;

    vr_scene_clear_spaces();
    check(g_houseAnchors.empty(), "the scan's spaces gone: no anchors left naming them");
    if (s_failed) return 1;
    puts("PASS: Your House holds the room through a recenter (anchors)");
    return 0;
}
'''


def main():
    globals_ = span('enum VrSceneState', 'static bool vr_scene_uuid_eq')
    functions = '\n\n'.join(function(s) for s in (
        'static void vr_scene_clear_spaces()',
        'static bool vr_house_anchor_locate(XrSpace sp, XrTime time, float pos[3], float* yaw, int* axis)',
        'static void vr_house_anchor_take(XrTime time)',
        'static bool vr_house_anchor_tick(XrTime time)'))
    functions = functions.replace('xrDestroySpace(sp)', '(void)sp')
    fixture = FIXTURE.replace('/* GLOBALS */', globals_).replace('/* FUNCTIONS */', functions)

    # how the frame takes them: the anchors after the scan is set live; the events only when
    # no anchor decides, so a recenter never moves the house twice
    extract = function('static void vr_scene_extract_surfaces(XrTime time)')
    if not re.search(r'gevrHouseSetLive(?:Turned)?\(&s_house(?:, \w+)?\);\s*vr_house_anchor_take\(time\);', extract):
        print('FAIL: the scan does not take its anchors as it goes live')
        return 1
    frame = engine[engine.index('const bool houseAnchored = vr_house_anchor_tick(t);'):]
    frame = frame[:frame.index('gevrHousePlaySpaceMoved(')]
    if not re.search(r'if \(houseAnchored\) \{[^}]*continue;', frame):
        print('FAIL: the runtime\'s event still moves a house its anchors placed')
        return 1

    # Online each player's MoveBond seats here: a teammate's tick (whose lock fails, it is not this
    # headset's) unseated Bond and every frame re-seated him, a teleport a tick (owner 2026-12-07,
    # a PC in his house round). The seat's state is the local player's alone.
    bondview = (root / 'src/game/bondview2.c').read_text(encoding='utf-8', errors='replace')
    seat = bondview[bondview.index('static void gevrHouseHeadSeat(void)'):]
    seat = seat[:seat.index('\n}\n')]
    guard = re.search(r'if \(netIsActive\(\) && get_cur_playernum\(\) != netGetLocalSlot\(\)\)\s*\{?\s*return;', seat)
    if not guard or guard.start() > seat.index('s_gevrHouseHeadSeated = FALSE'):
        print("FAIL: a teammate's tick unseats the house's Bond (gevrHouseHeadSeat runs for every player)")
        return 1

    compiler = shutil.which('g++') or 'g++'
    cc = shutil.which('gcc') or 'gcc'
    with tempfile.TemporaryDirectory(prefix='gevr-house-recenter-') as temp:
        temp = Path(temp)
        cpp = temp / 'house_recenter_native.cpp'
        cpp.write_text(fixture, encoding='utf-8')
        obj = temp / 'gevr_house.o'
        subprocess.run([cc, '-std=c11', '-O1', '-c', '-I' + str(root / 'port/include'),
                        str(root / 'port/src/gevr_house.c'), '-o', str(obj)], check=True)
        exe = temp / 'house_recenter_native.exe'
        subprocess.run([compiler, '-std=c++17', '-O1', '-Wall', '-Wno-unused-variable', '-Wno-unused-function', '-I' + str(root / 'OpenXR/Include'),
                        '-I' + str(root / 'port/include'), str(cpp), str(obj), '-o', str(exe)], check=True)
        subprocess.run([str(exe)], cwd=temp, check=True)
    return 0


if __name__ == '__main__':
    sys.exit(main())

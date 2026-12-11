"""The house's scene query (port/vr/vr_openxr.cpp), compiled from the production functions
against a mock runtime, as test_vr_display.py does.

A whole house holds more entities than one XrSpaceQueryInfoFB returns (its maxResultCount, 64):
the rooms' entities load in batches until every one is in, so no room is silently dropped
(review, 2026-12-05). And the re-scan row knows the headset can re-scan as soon as the instance
is made, not only once a scene query has run.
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
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <utility>
#include <vector>
#define LOGI(...) ((void)0)
typedef struct GevrHouseFrame { float yaw, x, y, z; } GevrHouseFrame;   /* gevr_house.h: the anchors' frame */

static struct { XrInstance instance; XrSession session; XrSpace playSpace; } g_vrState;
static bool g_sceneSupported = true, g_sceneStorageSupported = true;
static PFN_xrQuerySpacesFB pfnQuerySpacesFB;
static PFN_xrRetrieveSpaceQueryResultsFB pfnRetrieveSpaceQueryResultsFB;
static PFN_xrGetSpaceContainerFB pfnGetSpaceContainerFB;
static PFN_xrGetSpaceRoomLayoutFB pfnGetSpaceRoomLayoutFB;
static void vr_scene_destroy() {}
static void gevrHouseRequestScan() {}
static void vr_scene_enable_locatable(XrSpace) {}

/* GLOBALS */

/* the runtime: a query loads the asked uuids, at most its maxResultCount of them */
struct Query { std::vector<XrUuidEXT> uuids; uint32_t max; };
static std::vector<Query> s_queries;
static XrResult mockQuery(XrSession, const XrSpaceQueryInfoBaseHeaderFB *info, XrAsyncRequestIdFB *id) {
    const XrSpaceQueryInfoFB *q = reinterpret_cast<const XrSpaceQueryInfoFB *>(info);
    const XrSpaceUuidFilterInfoFB *f = reinterpret_cast<const XrSpaceUuidFilterInfoFB *>(q->filter);
    if (f->type != XR_TYPE_SPACE_UUID_FILTER_INFO_FB) return XR_ERROR_VALIDATION_FAILURE;
    s_queries.push_back({ std::vector<XrUuidEXT>(f->uuids, f->uuids + f->uuidCount), q->maxResultCount });
    *id = (XrAsyncRequestIdFB)s_queries.size();
    return XR_SUCCESS;
}
static XrResult mockRetrieve(XrSession, XrAsyncRequestIdFB id, XrSpaceQueryResultsFB *res) {
    const Query &q = s_queries[(size_t)id - 1];
    const uint32_t n = (uint32_t)(q.uuids.size() < q.max ? q.uuids.size() : q.max);
    res->resultCountOutput = n;
    if (res->resultCapacityInput == 0) return XR_SUCCESS;
    for (uint32_t i = 0; i < n && i < res->resultCapacityInput; i++) {
        res->results[i].space = (XrSpace)(uintptr_t)(1000 + i);
        res->results[i].uuid = q.uuids[i];
    }
    return XR_SUCCESS;
}

/* FUNCTIONS */

static void check(bool ok, const char *what) { if (!ok) { fprintf(stderr, "FAIL: %s\n", what); exit(1); } }

int main() {
    g_vrState.session = (XrSession)(uintptr_t)1;
    pfnQuerySpacesFB = mockQuery;
    pfnRetrieveSpaceQueryResultsFB = mockRetrieve;
    /* a house of 150 entities (walls, floors, ceilings, furniture of several rooms) */
    std::vector<XrUuidEXT> all(150);
    for (size_t i = 0; i < all.size(); i++) { memset(all[i].data, 0, sizeof all[i].data); all[i].data[0] = (uint8_t)i; all[i].data[1] = (uint8_t)(i >> 8); all[i].data[2] = 7; }
    vr_scene_query_children_or_volumes(all);
    int rounds = 0;
    while (g_sceneState == SCENE_QUERY_CHILDREN && rounds++ < 100) {
        XrEventDataSpaceQueryResultsAvailableFB avail{ XR_TYPE_EVENT_DATA_SPACE_QUERY_RESULTS_AVAILABLE_FB };
        avail.requestId = g_sceneReqId;
        vr_scene_on_event(reinterpret_cast<const XrEventDataBaseHeader *>(&avail));
        XrEventDataSpaceQueryCompleteFB done{ XR_TYPE_EVENT_DATA_SPACE_QUERY_COMPLETE_FB };
        done.requestId = g_sceneReqId;
        vr_scene_on_event(reinterpret_cast<const XrEventDataBaseHeader *>(&done));
    }
    check(g_sceneState == SCENE_LOCATE, "the rooms' entities load, then are located");
    bool capped = true;
    for (const Query &q : s_queries) capped = capped && q.uuids.size() <= 64 && q.max >= q.uuids.size();
    check(capped, "each query asks for no more than one query returns");
    check(g_sceneChildSpaces.size() == all.size() && g_sceneChildUuids.size() == all.size(),
          "every one of a whole house's 150 entities is loaded, none dropped");
    std::set<std::vector<uint8_t>> seen;
    for (const XrUuidEXT &u : g_sceneChildUuids) seen.insert(std::vector<uint8_t>(u.data, u.data + XR_UUID_SIZE_EXT));
    check(seen.size() == all.size(), "...each once");
    /* a small room: one query */
    vr_scene_clear_spaces();
    s_queries.clear();
    g_sceneState = SCENE_IDLE;
    std::vector<XrUuidEXT> few(all.begin(), all.begin() + 9);
    vr_scene_query_children_or_volumes(few);
    check(g_sceneState == SCENE_QUERY_CHILDREN && s_queries.size() == 1 && s_queries[0].uuids.size() == 9, "a small room: one query");
    puts("PASS: scene query (a whole house in batches)");
    /* a headset just woken lists no rooms yet (2026-12-07): asked again, 10 times, 3 s apart;
     * then done; rooms found reset the count */
    vr_scene_clear_spaces();
    g_vrState.playSpace = (XrSpace)(uintptr_t)5;
    for (int i = 1; i <= 10; i++) {
        g_sceneState = SCENE_LOCATE;
        g_sceneRetryFrames = 0;
        check(vr_scene_no_rooms_yet() && g_sceneState == SCENE_IDLE && g_sceneRetryFrames >= 300,
              "no rooms yet: the query is asked again a few seconds on");
    }
    g_sceneState = SCENE_LOCATE;
    check(vr_scene_no_rooms_yet() && g_sceneState == SCENE_DONE, "...ten times, then no Space Setup is taken as that");
    g_sceneChildSpaces.push_back((XrSpace)(uintptr_t)9);
    g_sceneState = SCENE_LOCATE;
    check(!vr_scene_no_rooms_yet() && g_sceneState == SCENE_LOCATE && g_sceneEmptyTries == 0, "rooms found: read, and the count starts again");
    puts("PASS: scene query (no rooms yet: asked again)");
    return 0;
}
'''


def main():
    globals_ = span('enum VrSceneState', 'static bool vr_scene_uuid_eq')
    functions = '\n\n'.join(function(s) for s in (
        'static void vr_scene_clear_spaces()',
        'static bool vr_scene_children_next()',
        'static void vr_scene_query_children_or_volumes(const std::vector<XrUuidEXT>& uuids)',
        'static void vr_scene_on_event(const XrEventDataBaseHeader* baseEvent)'))
    functions += '\n\n' + span('static int g_sceneEmptyTries', 'static bool vr_scene_no_rooms_yet')
    functions += function('static bool vr_scene_no_rooms_yet()')
    # clear_spaces also empties the Diorama's scene; the rest it does is the query's
    functions = functions.replace('xrDestroySpace(sp)', '(void)sp')
    fixture = FIXTURE.replace('/* GLOBALS */', globals_).replace('/* FUNCTIONS */', functions)
    compiler = shutil.which('g++') or 'g++'
    with tempfile.TemporaryDirectory(prefix='gevr-scene-query-') as temp:
        temp = Path(temp)
        cpp = temp / 'scene_query_native.cpp'
        cpp.write_text(fixture, encoding='utf-8')
        exe = temp / 'scene_query_native.exe'
        subprocess.run([compiler, '-std=c++17', '-O1', '-I' + str(root / 'OpenXR/Include'), str(cpp), '-o', str(exe)], check=True)
        subprocess.run([str(exe)], cwd=temp, check=True)

    # the re-scan row: the instance's own extension list says, right after it is made
    create = engine[engine.index('xrCreateInstance(&ci, &g_vrState.instance)'):]
    create = create[:create.index('\n}\n')]
    if 'gevrHouseSetRescanSupported(g_sceneCaptureSupported' not in create:
        print('FAIL: the re-scan row learns the headset can re-scan only once a scene query runs')
        return 1
    print('PASS: the re-scan row knows as the instance is made')
    return 0


if __name__ == '__main__':
    sys.exit(main())

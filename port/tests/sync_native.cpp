/*
 * Cross-platform sync (docs/cloud-sync.md), offline. Two parts:
 *
 *  - core: several simulated devices run gsync::sync (port/pc/gevr_sync_core.cpp)
 *    against one store, in this process, with their own clocks.
 *  - launch/push <saveFolder> <kind>: the real file glue (port/pc/gevr_sync.cpp)
 *    on one save folder, the store a folder named by GEVR_SYNC_DIR.
 *    port/tests/test_sync.py runs these as separate launches.
 */
#include "gevr_sync_core.h"
#include "gevr_sync.h"
#include "gevr_sync_keys.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#include <chrono>
#include <thread>

namespace gsync {
void launchAt(const std::string &root, const std::string &kind, const std::string &gameDir);
void pushForTest();
void fileSaved(const std::string &path);   // gevrSyncFileSaved's work (not in this build)
#ifdef GEVR_SYNC_DRIVE
std::string filesPassForTest();
#endif
}

using namespace gsync;

static int s_fail;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); s_fail++; } } while (0)

/* ------------------------------------------------------------ simulation */

typedef std::map<std::string, std::string> StoreMap;

struct Dev {
    std::string id, kind;
    long long offset = 0;   // its clock's error
    LocalState local;
    Baseline base;
    DeviceRecord mine;
    std::vector<std::string> messages;
    std::map<std::string, int> backups;
    Dev(const std::string &i, const std::string &k) : id(i), kind(k)
    {
        mine.id = id;
        mine.kind = kind;
        mine.name = "dev " + id;
    }
};

static std::string iniGet(const Dev &d, FileId f, const std::string &key)
{
    auto m = iniMap(f, d.local.text[f]);
    auto it = m.find(key);
    return it == m.end() ? std::string("<none>") : it->second;
}

static void iniSet(Dev &d, FileId f, const std::string &key, const std::string &value)
{
    d.local.text[f] = iniApply(f, d.local.text[f], { { key, value } });
    d.local.have[f] = true;
}

static Outcome launch(Dev &d, StoreMap &store, long long now)
{
    std::vector<DeviceRecord> others;
    for (const auto &kv : store) {
        DeviceRecord r;
        if (recordParse(kv.second, &r) && r.id != d.id) others.push_back(r);
    }
    Outcome o = sync(d.mine, others, d.local, d.base, now + d.offset, true);
    for (int f = 0; f < FILE_COUNT; f++) {
        if (o.fileChanged[f]) {
            d.local.text[f] = o.text[f];
            d.local.have[f] = true;
        }
    }
    for (const SaveWrite &w : o.saves) {
        if (w.backup) d.backups[w.name]++;
        d.local.saves[w.name] = w.data;
        d.local.saveTimes[w.name] = w.t;
    }
    for (const PhotoWrite &w : o.photos) {
        if (w.data.empty()) {
            d.local.photos.erase(w.name);
            d.local.photoTimes.erase(w.name);
        } else {
            d.local.photos[w.name] = w.data;
            d.local.photoTimes[w.name] = w.t;
        }
    }
    for (const std::string &m : o.messages) d.messages.push_back(m);
    d.base = o.base;
    d.mine = o.mine;
    store[recordName(d.id)] = recordText(d.mine);
    return o;
}

static void push(Dev &d, StoreMap &store, long long now)
{
    Outcome o = sync(d.mine, {}, d.local, d.base, now + d.offset, false);
    CHECK(o.saves.empty() && o.photos.empty() && !o.fileChanged[0] && !o.fileChanged[1]);
    d.base = o.base;
    if (o.mineChanged) {
        d.mine = o.mine;
        store[recordName(d.id)] = recordText(d.mine);
    }
}

static std::string blankSave() { return std::string(2048, '\0'); }

static std::string progressSave(unsigned char level)
{
    std::string s(2048, '\0');
    s[32 + 20] = (char)level;   // slot 0: a finished level's time
    return s;
}

static void writeSave(Dev &d, const std::string &name, const std::string &data, long long t)
{
    d.local.saves[name] = data;
    d.local.saveTimes[name] = t + d.offset;
}

/* a seat's photos file set (data) or removed ("") on the device */
static void writePhoto(Dev &d, const std::string &name, const std::string &data, long long t)
{
    if (data.empty()) {
        d.local.photos.erase(name);
        d.local.photoTimes.erase(name);
    } else {
        d.local.photos[name] = data;
        d.local.photoTimes[name] = t + d.offset;
    }
}

/* ------------------------------------------------------------- the cases */

static void testScopesAndJoining()
{
    StoreMap store;
    const long long T = 1764000000000LL;
    Dev a("aaaa", "quest"), b("bbbb", "quest"), c("cccc", "pc");
    iniSet(a, FILE_INI, "LookSpeed", "5");
    iniSet(a, FILE_INI, "FrameRate", "90");
    iniSet(a, FILE_INI, "ICloudSync", "1");
    iniSet(a, FILE_CFG, "Input.Player1.ControllerIndex", "2");
    iniSet(a, FILE_CFG, "Input.Player1.Binds.Fire", "MOUSE_LEFT");
    launch(a, store, T);
    DeviceRecord ra;
    CHECK(recordParse(store[recordName("aaaa")], &ra));
    CHECK(ra.files[FILE_INI].count("LookSpeed"));
    CHECK(ra.files[FILE_INI].count("FrameRate@quest"));
    CHECK(!ra.files[FILE_INI].count("FrameRate"));
    CHECK(!ra.files[FILE_INI].count("ICloudSync"));                       // this device's own
    CHECK(!ra.files[FILE_CFG].count("Input.Player1.ControllerIndex"));    // the pads in its room
    CHECK(ra.files[FILE_CFG].count("Input.Player1.Binds.Fire"));

    // a second Quest joins: the first one's values win, only what it lacks goes up
    iniSet(b, FILE_INI, "LookSpeed", "3");
    iniSet(b, FILE_INI, "FrameRate", "72");
    iniSet(b, FILE_INI, "Extra", "1");
    iniSet(b, FILE_CFG, "Input.Player1.ControllerIndex", "0");
    Outcome ob = launch(b, store, T + 1000);
    CHECK(iniGet(b, FILE_INI, "LookSpeed") == "5");
    CHECK(iniGet(b, FILE_INI, "FrameRate") == "90");
    CHECK(iniGet(b, FILE_INI, "Extra") == "1");
    CHECK(iniGet(b, FILE_CFG, "Input.Player1.ControllerIndex") == "0");   // its own stays
    CHECK(iniGet(b, FILE_CFG, "Input.Player1.Binds.Fire") == "MOUSE_LEFT");   // new section made
    CHECK(ob.settingsTaken == 3);
    DeviceRecord rb;
    CHECK(recordParse(store[recordName("bbbb")], &rb));
    CHECK(!rb.files[FILE_INI].count("LookSpeed"));
    CHECK(rb.files[FILE_INI].count("Extra"));

    // a PC joins: the Quests' frame rate is theirs, the look speed everyone's
    iniSet(c, FILE_INI, "FrameRate", "144");
    launch(c, store, T + 2000);
    CHECK(iniGet(c, FILE_INI, "FrameRate") == "144");
    CHECK(iniGet(c, FILE_INI, "LookSpeed") == "5");
    DeviceRecord rc;
    CHECK(recordParse(store[recordName("cccc")], &rc));
    CHECK(rc.files[FILE_INI].count("FrameRate@pc"));

    // A sees B's Extra and C nothing of its kind
    launch(a, store, T + 3000);
    CHECK(iniGet(a, FILE_INI, "Extra") == "1");
    CHECK(iniGet(a, FILE_INI, "FrameRate") == "90");
}

static void testChangesAndClocks()
{
    StoreMap store;
    const long long T = 1764000000000LL;
    Dev a("aaaa", "quest"), b("bbbb", "tv");
    iniSet(a, FILE_INI, "LookSpeed", "5");
    launch(a, store, T);
    launch(b, store, T + 10);
    CHECK(iniGet(b, FILE_INI, "LookSpeed") == "5");

    // B changes it while playing (pushed); A's next launch takes it
    iniSet(b, FILE_INI, "LookSpeed", "7");
    push(b, store, T + 20000);
    launch(a, store, T + 30000);
    CHECK(iniGet(a, FILE_INI, "LookSpeed") == "7");

    // both change it between syncs: the later one wins everywhere
    iniSet(a, FILE_INI, "LookSpeed", "1");
    push(a, store, T + 40000);
    iniSet(b, FILE_INI, "LookSpeed", "2");
    push(b, store, T + 50000);
    launch(a, store, T + 60000);
    launch(b, store, T + 61000);
    CHECK(iniGet(a, FILE_INI, "LookSpeed") == "2");
    CHECK(iniGet(b, FILE_INI, "LookSpeed") == "2");

    // a clock an hour slow: a change made after seeing B's still wins
    a.offset = -3600LL * 1000;
    iniSet(a, FILE_INI, "LookSpeed", "9");
    push(a, store, T + 70000);
    launch(b, store, T + 80000);
    CHECK(iniGet(b, FILE_INI, "LookSpeed") == "9");

    // set back to a value this device had set before: it still wins
    a.offset = 0;
    iniSet(b, FILE_INI, "Crosshair", "1");
    push(b, store, T + 90000);
    launch(a, store, T + 100000);
    CHECK(iniGet(a, FILE_INI, "Crosshair") == "1");
    iniSet(a, FILE_INI, "Crosshair", "0");
    push(a, store, T + 110000);
    launch(b, store, T + 115000);
    CHECK(iniGet(b, FILE_INI, "Crosshair") == "0");
    iniSet(b, FILE_INI, "Crosshair", "1");      // B sets it again
    push(b, store, T + 120000);
    launch(a, store, T + 130000);
    CHECK(iniGet(a, FILE_INI, "Crosshair") == "1");
    iniSet(a, FILE_INI, "Crosshair", "0");      // back to A's earlier value
    push(a, store, T + 140000);
    launch(b, store, T + 150000);
    CHECK(iniGet(b, FILE_INI, "Crosshair") == "0");

    // nothing changed: nothing to upload
    Outcome o = sync(a.mine, {}, a.local, a.base, T + 160000, false);
    CHECK(!o.mineChanged);
}

static void testKindSwitch()
{
    // a PC that plays flat and in VR keeps one frame rate for each
    StoreMap store;
    const long long T = 1764000000000LL;
    Dev pc("pc01", "pc"), other("vr02", "pcvr");
    iniSet(other, FILE_INI, "FrameRate", "90");
    launch(other, store, T);
    iniSet(pc, FILE_INI, "FrameRate", "144");
    launch(pc, store, T + 1000);
    CHECK(iniGet(pc, FILE_INI, "FrameRate") == "144");
    pc.kind = pc.mine.kind = "pcvr";
    launch(pc, store, T + 2000);
    CHECK(iniGet(pc, FILE_INI, "FrameRate") == "90");
    pc.kind = pc.mine.kind = "pc";
    launch(pc, store, T + 3000);
    CHECK(iniGet(pc, FILE_INI, "FrameRate") == "144");
}

static void testSaves()
{
    StoreMap store;
    const long long T = 1764000000000LL;
    Dev a("aaaa", "quest"), b("bbbb", "tv");
    writeSave(a, "eeprom.bin", progressSave(1), T);
    launch(a, store, T + 1000);

    // a new device's blank save never replaces progress, even written later
    writeSave(b, "eeprom.bin", blankSave(), T + 5000);
    Outcome ob = launch(b, store, T + 6000);
    CHECK(b.local.saves["eeprom.bin"] == progressSave(1));
    CHECK(b.backups["eeprom.bin"] == 1);
    CHECK(ob.messages.empty());
    CHECK(b.local.saveTimes["eeprom.bin"] >= T);

    // a later save with progress wins on the other device
    writeSave(b, "eeprom.bin", progressSave(2), T + 20000);
    push(b, store, T + 20000);
    launch(a, store, T + 30000);
    CHECK(a.local.saves["eeprom.bin"] == progressSave(2));
    CHECK(a.messages.empty());

    // unchanged since: nothing goes up, nothing comes down
    Outcome o = launch(a, store, T + 40000);
    CHECK(!o.mineChanged && o.saves.empty());

    // both play between syncs: the newer is kept, the other told and backed up
    writeSave(a, "eeprom.bin", progressSave(3), T + 50000);
    push(a, store, T + 50000);
    writeSave(b, "eeprom.bin", progressSave(4), T + 60000);
    push(b, store, T + 60000);
    launch(b, store, T + 70000);
    CHECK(b.local.saves["eeprom.bin"] == progressSave(4));
    CHECK(b.messages.empty());
    const int before = a.backups["eeprom.bin"];
    launch(a, store, T + 80000);
    CHECK(a.local.saves["eeprom.bin"] == progressSave(4));
    CHECK(a.backups["eeprom.bin"] == before + 1);
    CHECK(a.messages.size() == 1);

    // a device joining with progress of its own: the newer save wins, and it is told
    Dev c("cccc", "pc");
    writeSave(c, "eeprom.bin", progressSave(9), T + 1000);
    launch(c, store, T + 85000);
    CHECK(c.local.saves["eeprom.bin"] == progressSave(4));
    CHECK(c.backups["eeprom.bin"] == 1 && c.messages.size() == 1);

    // a save cut short (a crash mid-write): never uploaded, never wins, replaced by a whole one
    writeSave(a, "eeprom.bin", std::string(), T + 86000);
    Outcome cut = launch(a, store, T + 87000);
    CHECK(a.local.saves["eeprom.bin"] == progressSave(4));
    DeviceRecord ra;
    CHECK(recordParse(store[recordName("aaaa")], &ra) && ra.saves["eeprom.bin"].data != std::string());
    CHECK(!saveWhole(std::string(100, 'x')) && saveWhole(blankSave()));
    (void)cut;

    // a second save file (another EEPROM) travels too
    writeSave(b, "eeprom-hack1.bin", progressSave(5), T + 90000);
    push(b, store, T + 90000);
    launch(a, store, T + 100000);
    CHECK(a.local.saves["eeprom-hack1.bin"] == progressSave(5));
    CHECK(!a.backups.count("eeprom-hack1.bin"));
}

/* the saved faces' photos (docs/in-game-launcher.md 6b): the newest file wins, and a
 * removal travels as a change of its own */
static void testPhotos()
{
    StoreMap store;
    const long long T = 1764000000000LL;
    const std::string n = "photos/face0.png", n2 = "photos/face1.png";
    Dev a("aaaa", "quest"), b("bbbb", "pc");
    writePhoto(a, n, "front1", T);
    launch(a, store, T + 1000);
    launch(b, store, T + 2000);
    CHECK(b.local.photos[n] == "front1");

    // changed on b and pushed: a takes it at its next launch
    writePhoto(b, n, "front2", T + 3000);
    push(b, store, T + 3000);
    launch(a, store, T + 4000);
    CHECK(a.local.photos[n] == "front2");

    // unchanged since: nothing goes up, nothing comes down
    Outcome o = launch(a, store, T + 5000);
    CHECK(!o.mineChanged && o.photos.empty());

    // removed on a: it goes from b too, and b's older record never brings it back
    writePhoto(a, n, "", 0);
    push(a, store, T + 6000);
    launch(b, store, T + 7000);
    CHECK(!b.local.photos.count(n));
    Outcome again = launch(a, store, T + 8000);
    CHECK(!a.local.photos.count(n) && again.photos.empty());
    Outcome quiet = launch(b, store, T + 8500);
    CHECK(!quiet.mineChanged && quiet.photos.empty());

    // set again after the removal: the newer wins
    writePhoto(b, n, "front3", T + 9000);
    push(b, store, T + 9000);
    launch(a, store, T + 10000);
    CHECK(a.local.photos[n] == "front3");

    // a device joining with an older photo of its own takes the newer; one joining
    // with a photo nobody has gives it to the others
    Dev c("cccc", "tv");
    writePhoto(c, n, "old", T + 500);
    launch(c, store, T + 11000);
    CHECK(c.local.photos[n] == "front3");
    Dev d("dddd", "ios");
    writePhoto(d, n2, "second", T + 12000);
    launch(d, store, T + 12500);
    launch(a, store, T + 13000);
    CHECK(a.local.photos[n2] == "second" && a.local.photos[n] == "front3");

    // the record and the memory of the last sync, a removal among them
    DeviceRecord r;
    r.id = "x";
    r.photos[n] = PhotoRec{ 5, std::string("\0\x89PNG", 5) };
    r.photos[n2] = PhotoRec{ 6, std::string() };
    DeviceRecord p;
    CHECK(recordParse(recordText(r), &p));
    CHECK(p.photos[n].data == r.photos[n].data && p.photos[n].t == 5);
    CHECK(p.photos.count(n2) && p.photos[n2].data.empty() && p.photos[n2].t == 6);
    Baseline bl;
    bl.photoHash[n] = "-";
    bl.photoHash[n2] = hashText("x");
    Baseline q;
    CHECK(baselineParse(baselineText(bl), &q) && q.photoHash[n] == "-" && q.photoHash[n2] == hashText("x"));
    CHECK(isPhotoName(n) && isPhotoName("photos/face9.png") && !isPhotoName("photos/face10.png") &&
          !isPhotoName("face0.png") && !isPhotoName("photos/face0.png.sync-tmp") && !isPhotoName("photos/x/face0.png") &&
          !isPhotoName("photos/face0-front.jpg") && !isPhotoName("photos/face0-front.txt"));

    // an older build's seat photos (photos/player<N>.png, before the faces) are no names: a
    // device on the faces takes none from an older build's record, and when it made its own
    // a face (the file gone here, its hash still in the memory of the last sync) it sends no
    // removal that would take the older build's photo away
    const std::string old = "photos/player1.png";
    CHECK(!isPhotoName(old));
    StoreMap mixed;
    DeviceRecord oldBuild;
    oldBuild.id = "old1";
    oldBuild.kind = "ios";
    oldBuild.photos[old] = PhotoRec{ T, "seat" };
    mixed[recordName(oldBuild.id)] = recordText(oldBuild);
    Dev e("eeee", "pc");
    e.base.photoHash[old] = hashText("seat");
    writePhoto(e, n, "face", T + 100);
    Outcome mixedOut = launch(e, mixed, T + 1000);
    CHECK(!e.local.photos.count(old) && !e.mine.photos.count(old) && e.mine.photos.count(n));
    CHECK(mixed[recordName(oldBuild.id)] == recordText(oldBuild) && !mixedOut.base.photoHash.count(old));
    for (const PhotoWrite &w : mixedOut.photos) CHECK(w.name != old);
    Baseline withOld;
    withOld.photoHash[old] = "-";
    withOld.photoHash[n] = "-";
    Baseline readBack;
    CHECK(baselineParse(baselineText(withOld), &readBack) && !readBack.photoHash.count(old) && readBack.photoHash.count(n));
}

static void testRecordText()
{
    DeviceRecord r;
    r.id = "0123456789abcdef";
    r.name = "Den\tTV";
    r.kind = "tv";
    r.version = "0.5.27";
    r.seen = 42;
    r.files[FILE_INI]["Name"] = Entry{ "Bond\\James\nBond", 7 };
    r.files[FILE_CFG]["Input.Player1.Binds.Fire"] = Entry{ "A, B", 8 };
    SaveRec s;
    s.t = 9;
    s.progress = true;
    s.data = std::string("\0\1\2\377x", 5);
    s.based = 5;
    r.saves["eeprom.bin"] = s;
    DeviceRecord p;
    CHECK(recordParse(recordText(r) + "future\tline\n", &p));
    CHECK(p.id == r.id && p.name == r.name && p.kind == "tv" && p.version == "0.5.27" && p.seen == 42);
    CHECK(p.files[FILE_INI]["Name"].value == "Bond\\James\nBond" && p.files[FILE_INI]["Name"].t == 7);
    CHECK(p.files[FILE_CFG]["Input.Player1.Binds.Fire"].value == "A, B");
    CHECK(p.saves["eeprom.bin"].data == s.data && p.saves["eeprom.bin"].progress && p.saves["eeprom.bin"].t == 9 &&
          p.saves["eeprom.bin"].based == 5);
    CHECK(!recordParse("hello\n", &p));
    std::string id;
    CHECK(recordNameId(recordName("abc"), &id) && id == "abc");
    CHECK(!recordNameId("README.txt", &id));

    Baseline b;
    b.joined = true;
    b.clock = 99;
    b.saveT["eeprom.bin"] = 77;
    b.files[FILE_CFG]["Input.Player1.Binds.Fire"] = "A";
    b.saveHash["eeprom.bin"] = hashText("x");
    Baseline q;
    CHECK(baselineParse(baselineText(b), &q));
    CHECK(q.joined && q.clock == 99 && q.saveT["eeprom.bin"] == 77 && q.files[FILE_CFG]["Input.Player1.Binds.Fire"] == "A" &&
          q.saveHash["eeprom.bin"] == hashText("x"));

    std::string dec;
    for (const char *t : { "", "a", "ab", "abc", "abcd" }) {
        CHECK(base64Decode(base64Encode(t), &dec) && dec == t);
    }
    CHECK(saveHasProgress(progressSave(1)) && !saveHasProgress(blankSave()));
    CHECK(isSaveName("eeprom.bin") && isSaveName("eeprom-x.bin") && !isSaveName("eeprom.bin.before-sync-1") &&
          !isSaveName("goldeneye.ini"));
}

/* GEVR_SYNC_GAME_DIR: the game's folder when it isn't the save folder (the Quest's layout) */
static std::string gameDir()
{
    const char *g = getenv("GEVR_SYNC_GAME_DIR");
    return g ? g : "";
}

/* Achievements (docs/achievements.md) merge by value, not by time
 * (gevr_sync_keys.h iniMergeRule): an unlock keeps the earliest stamp,
 * progress the largest, whichever device synced last; AchScanned stays each
 * device's own. PR #424 review: a device behind took them back. */
static void testAchievementsMerge()
{
    StoreMap store;
    const long long T = 1765000000000LL;
    Dev a("aaaa", "quest"), b("bbbb", "pc");

    CHECK(gevrsync::iniMergeRule("AchP.kills", "90", "40") > 0);
    CHECK(gevrsync::iniMergeRule("AchP.kills", "40", "90") < 0);
    CHECK(gevrsync::iniMergeRule("Ach.m.dam", "1700", "1800") > 0);
    CHECK(gevrsync::iniMergeRule("Ach.m.dam", "0", "1800") < 0);
    CHECK(gevrsync::iniMergeRule("Ach.m.dam", "x", "1800") < 0);
    CHECK(gevrsync::iniMergeRule("LookSpeed", "1", "9") == 0);
    CHECK(gevrsync::iniKeyScope("AchScanned") == gevrsync::KEY_DEVICE);

    // A plays a lot, unlocks Dam first; B less, and Dam later
    iniSet(a, FILE_INI, "AchP.kills", "90");
    iniSet(a, FILE_INI, "AchP.matches", "6");
    iniSet(a, FILE_INI, "Ach.m.dam", "1765000100");
    iniSet(a, FILE_INI, "AchScanned", "1");
    launch(a, store, T);
    iniSet(b, FILE_INI, "AchScanned", "0");
    launch(b, store, T + 1000);
    CHECK(iniGet(b, FILE_INI, "AchP.kills") == "90");
    CHECK(iniGet(b, FILE_INI, "AchScanned") == "0");   // B's own saves are still to be credited

    // B, behind, writes smaller values later (it played without syncing): they lose
    iniSet(b, FILE_INI, "AchP.kills", "40");
    iniSet(b, FILE_INI, "AchP.matches", "9");
    iniSet(b, FILE_INI, "Ach.m.dam", "1765009999");
    push(b, store, T + 50000);
    launch(a, store, T + 60000);
    CHECK(iniGet(a, FILE_INI, "AchP.kills") == "90");
    CHECK(iniGet(a, FILE_INI, "AchP.matches") == "9");          // B's larger count comes over
    CHECK(iniGet(a, FILE_INI, "Ach.m.dam") == "1765000100");    // the earlier unlock stays
    launch(b, store, T + 70000);
    CHECK(iniGet(b, FILE_INI, "AchP.kills") == "90");
    CHECK(iniGet(b, FILE_INI, "Ach.m.dam") == "1765000100");
}

int main(int argc, char **argv)
{
    if (argc >= 2 && !strcmp(argv[1], "core")) {
        testRecordText();
        testScopesAndJoining();
        testChangesAndClocks();
        testKindSwitch();
        testSaves();
        testPhotos();
        testAchievementsMerge();
        if (s_fail) return 1;
        printf("sync core: ok\n");
        return 0;
    }
    // the game saved a file (gevrSyncFileSaved's work, as config.c and gevr_photo.c call it): its push follows
    if (argc >= 5 && !strcmp(argv[1], "saved")) {
        gsync::launchAt(argv[2], argv[3], gameDir());
        gsync::fileSaved(argv[4]);
        std::this_thread::sleep_for(std::chrono::milliseconds(3000));   // it gathers for 1.5 s, then uploads
        return 0;
    }
    if (argc >= 4 && (!strcmp(argv[1], "launch") || !strcmp(argv[1], "push"))) {
        gsync::launchAt(argv[2], argv[3], gameDir());
        if (!strcmp(argv[1], "push")) gsync::pushForTest();
        char line[256], msg[512];
        gevrSyncStatus(line, sizeof(line));
        printf("status=%s\n", line);
        if (gevrSyncTakeMessage(msg, sizeof(msg))) printf("message=%s\n", msg);
        printf("active=%d\n", gevrSyncActive());
        return 0;
    }
#ifdef GEVR_SYNC_DRIVE
    // ROMs and packs: a launch, then one files pass (GEVR_SYNC_NO_FILES_WORKER keeps the
    // worker out); "packs" turns Big packs too on first
    if (argc >= 4 && (!strcmp(argv[1], "files") || !strcmp(argv[1], "files-packs"))) {
        gsync::launchAt(argv[2], argv[3], gameDir());
        if (!strcmp(argv[1], "files-packs")) gevrSyncSetPacks(1);
        printf("files=%s\n", gsync::filesPassForTest().c_str());
        char msg[512];
        if (gevrSyncTakeMessage(msg, sizeof(msg))) printf("message=%s\n", msg);
        printf("rom=%d\n", gevrSyncTakeRomArrived());
        return 0;
    }
    // the save check at START: a launch, then (once <folder>/go exists: the test has
    // had another device save meanwhile) the check, as the launcher runs it
    if (argc >= 4 && !strcmp(argv[1], "savecheck")) {
        gsync::launchAt(argv[2], argv[3], gameDir());
        printf("launched=1\n");
        fflush(stdout);
        const std::string go = std::string(argv[2]) + "/go";
        for (int i = 0; i < 600; i++) {
            if (FILE *f = fopen(go.c_str(), "rb")) {
                fclose(f);
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        printf("needed=%d\n", gevrSyncSaveCheckNeeded());
        gevrSyncSaveCheckBegin();
        GevrSyncSaveCheck c;
        for (int i = 0; i < 200 && gevrSyncSaveCheckPoll(&c) == GEVR_SAVECHECK_CHECKING; i++) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        printf("state=%d\nfrom=%s\nwhen=%s\n", c.state, c.from, c.when);
        if (c.state == GEVR_SAVECHECK_NEWER && argc >= 5 && !strcmp(argv[4], "use")) gevrSyncSaveCheckUse();
        else gevrSyncSaveCheckDone();
        return 0;
    }
    // step 4: this device's name, and a save set aside used again
    if (argc >= 5 && !strcmp(argv[1], "name")) {
        gsync::launchAt(argv[2], argv[3], gameDir());
        gevrSyncSetDeviceName(argv[4]);
        std::this_thread::sleep_for(std::chrono::milliseconds(1500));   // its upload runs in the background
        char name[64];
        gevrSyncDeviceName(name, sizeof(name));
        printf("name=%s\n", name);
        return 0;
    }
    if (argc >= 4 && !strcmp(argv[1], "aside")) {
        gsync::launchAt(argv[2], argv[3], gameDir());
        char names[5][96];
        const int n = gevrSyncSavesAside(names, 5);
        for (int i = 0; i < n; i++) printf("aside=%s\n", names[i]);
        if (argc >= 5) gevrSyncUseSaveAside(argv[4]);
        char chosen[96];
        if (gevrSyncSaveChosen(chosen, sizeof(chosen))) printf("chosen=%s\n", chosen);
        return 0;
    }
    // Google Drive against test_sync.py's stand-in (GEVR_GOOGLE_*_URL)
    if (argc >= 4 && (!strcmp(argv[1], "drive-link") || !strcmp(argv[1], "drive-unlink"))) {
        gsync::launchAt(argv[2], argv[3], gameDir());
        GevrSyncDriveInfo d;
        if (!strcmp(argv[1], "drive-unlink")) {
            gevrSyncDriveUnlink();
            gevrSyncDrive(&d);
            printf("state=%d\n", d.state);
            return 0;
        }
        gevrSyncDriveLink();
        bool showed = false;
        const int waitTenths = argc >= 5 ? atoi(argv[4]) * 10 : 300;   // seconds to wait for the sign-in
        for (int i = 0; i < waitTenths; i++) {
            gevrSyncDrive(&d);
            if (d.state == GEVR_SYNC_DRIVE_WAITING && !showed) {
                printf("code=%s\nurl=%s\n", d.code, d.url);
                fflush(stdout);   // a person reads it while this waits
                showed = true;
            }
            if (d.state == GEVR_SYNC_DRIVE_LINKED || d.state == GEVR_SYNC_DRIVE_FAILED) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        printf("state=%d\naccount=%s\nnote=%s\nsyncing=%d\n", d.state, d.account, d.note, d.syncing);
        return 0;
    }
#endif
    fprintf(stderr, "usage: sync_test core | launch <folder> <kind> | push <folder> <kind>\n");
    return 2;
}

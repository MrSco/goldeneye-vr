package com.gevr.port;
import java.util.*;
/**
 * Desktop test of UpdateVersion (the launcher updater's version order and
 * release choice). From the repo root, with any JDK 11+:
 *
 *   javac -d build/updater_test android/app/src/main/java/com/gevr/port/UpdateVersion.java tools/updater_test/UpdateVersionTest.java
 *   java -cp build/updater_test com.gevr.port.UpdateVersionTest
 */
public class UpdateVersionTest {
  static int fails = 0, runs = 0;
  static void eq(Object got, Object want, String what) { runs++; if (!Objects.equals(got, want)) { fails++; System.out.println("FAIL " + what + ": got " + got + ", want " + want); } }
  static int sgn(int x) { return Integer.signum(x); }
  static UpdateVersion.Release rel(String tag, boolean pre, boolean draft, boolean apk) {
    UpdateVersion.Release r = new UpdateVersion.Release(); r.tag = tag; r.prerelease = pre; r.draft = draft; r.apkUrl = apk ? "https://x/" + tag + ".apk" : null; return r; }
  public static void main(String[] a) throws Exception {
    // ordering
    String[][] lt = { {"v0.1.12","v0.1.13"}, {"0.1.9","0.1.10"}, {"v0.1.12","0.2"}, {"0.1.13-test.1","0.1.13"}, {"0.1.13-test.1","0.1.13-test.2"},
      {"0.1.13-test.2","0.1.13-test.10"}, {"0.1.13-rc.1","0.1.13-test.1"}, {"0.1.13-1","0.1.13-alpha"}, {"0.1.13-test","0.1.13-test.1"}, {"0.1.12","0.1.13-test.1"},
      {"0.9","0.10"}, {"1.0.0","1.0.1"} };
    for (String[] p : lt) { eq(sgn(UpdateVersion.compare(p[0], p[1])), -1, p[0]+" < "+p[1]); eq(sgn(UpdateVersion.compare(p[1], p[0])), 1, p[1]+" > "+p[0]); }
    String[][] same = { {"v0.1.12","0.1.12"}, {"0.1","0.1.0"}, {"V1.2.3","1.2.3+build5"}, {" v0.1.12 ","0.1.12"} };
    for (String[] p : same) eq(UpdateVersion.compare(p[0], p[1]), 0, p[0]+" == "+p[1]);
    // pick
    List<UpdateVersion.Release> rs = Arrays.asList(
      rel("v0.1.14-test.1", true, false, true), rel("v0.1.15", false, true, true), rel("v0.1.13", false, false, true),
      rel("v0.1.12", false, false, true), rel("v0.1.16", false, false, false), null);
    eq(tag(UpdateVersion.pick(rs, "0.1.12", false)), "v0.1.13", "stable offer, draft and APK-less skipped");
    eq(tag(UpdateVersion.pick(rs, "0.1.12", true)), "v0.1.14-test.1", "test builds on");
    eq(tag(UpdateVersion.pick(rs, "0.1.13", false)), null, "up to date");
    eq(tag(UpdateVersion.pick(rs, "0.1.14-test.1", true)), null, "on the newest test build");
    eq(tag(UpdateVersion.pick(rs, "0.1.14-test.1", false)), null, "test build installed, test builds off, older stable");
    eq(tag(UpdateVersion.pick(Arrays.asList(rel("v0.1.14", false, false, true)), "0.1.14-test.1", false)), "v0.1.14", "stable of the test build");
    eq(tag(UpdateVersion.pick(new ArrayList<>(), "0.1.12", true)), null, "no releases");
    // which device's APK
    eq(UpdateVersion.apkDevice("GoldenEye-VR-v0.5.16.apk"), "quest", "Quest APK");
    eq(UpdateVersion.apkDevice("GoldenEye-VR-v0.5.16-test.3.apk"), "quest", "Quest test APK");
    eq(UpdateVersion.apkDevice("GoldenEye-VR-v0.5.16-frame.apk"), "frame", "Frame APK");
    eq(UpdateVersion.apkDevice("GoldenEye-VR-v0.5.16-test.3-Frame.APK"), "frame", "Frame APK, any case");
    eq(UpdateVersion.apkDevice("GoldenEye-VR-v0.5.16-android.apk"), "android", "phone APK");
    eq(UpdateVersion.deviceForFlavor("quest"), "quest", "quest flavor");
    eq(UpdateVersion.deviceForFlavor("mobile"), "android", "mobile flavor");
    eq(UpdateVersion.deviceForFlavor("frame"), "frame", "frame flavor");
    eq(UpdateVersion.isApkFor("GoldenEye-VR-v0.5.16-frame.apk", "quest"), false, "Quest skips the Frame's");
    eq(UpdateVersion.isApkFor("GoldenEye-VR-v0.5.16.apk", "frame"), false, "Frame skips the Quest's");
    eq(UpdateVersion.isApkFor("GoldenEye-VR-v0.5.16-frame.apk", "frame"), true, "Frame takes its own");
    eq(UpdateVersion.isApkFor("GoldenEye-VR-v0.5.16-frame.zip", "frame"), false, "not an APK");
    // the release names: an older Quest updater (no isApkFor) prefers "GoldenEye-VR*" alone
    eq(UpdateVersion.apkDevice("GoldenEyeVR-0.5.16-frame.apk"), "frame", "Frame release name");
    eq(UpdateVersion.apkDevice("GoldenEyeVR-0.5.16-android.apk"), "android", "phone release name");
    eq(UpdateVersion.isPreferredApk("GoldenEyeVR-0.5.16-frame.apk"), false, "older Quest updaters keep the Quest's");
    // 0.5.35's name (report ce009aee: a Quest 3S player took the Frame's APK): still the Frame's
    eq(UpdateVersion.apkDevice("GoldenEyeVR-0.5.35-steam-frame.apk"), "frame", "Steam Frame release name");
    eq(UpdateVersion.isApkFor("GoldenEyeVR-0.5.35-steam-frame.apk", "frame"), true, "an installed Frame build finds the new name");
    eq(UpdateVersion.isApkFor("GoldenEyeVR-0.5.35-steam-frame.apk", "quest"), false, "Quest skips the new name");
    eq(UpdateVersion.isPreferredApk("GoldenEyeVR-0.5.35-steam-frame.apk"), false, "older Quest updaters skip the new name");
    eq(UpdateVersion.isPreferredApk("GoldenEyeVR-0.5.16-android.apk"), false, "older Quest updaters keep the Quest's (phone)");
    // the Quest 1's (issue #403): its own APK, never the Quest's, and never taken by a Quest
    eq(UpdateVersion.apkDevice("GoldenEyeVR-0.6.0-quest1.apk"), "quest1", "Quest 1 release name");
    eq(UpdateVersion.apkDevice("GoldenEyeVR-0.6.0-test.2-Quest1.APK"), "quest1", "Quest 1 APK, any case");
    eq(UpdateVersion.deviceForFlavor("quest1"), "quest1", "quest1 flavor");
    eq(UpdateVersion.isApkFor("GoldenEyeVR-0.6.0-quest1.apk", "quest"), false, "Quest skips the Quest 1's");
    eq(UpdateVersion.isApkFor("GoldenEye-VR-v0.6.0.apk", "quest1"), false, "Quest 1 skips the Quest's");
    eq(UpdateVersion.isApkFor("GoldenEyeVR-0.6.0-quest1.apk", "quest1"), true, "Quest 1 takes its own");
    eq(UpdateVersion.isPreferredApk("GoldenEyeVR-0.6.0-quest1.apk"), false, "older Quest updaters keep the Quest's (Quest 1)");
    System.out.println(runs + " checks, " + fails + " failed");
    System.exit(fails == 0 ? 0 : 1);
  }
  static String tag(UpdateVersion.Release r) { return r == null ? null : r.tag; }
}

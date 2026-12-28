"""The Quest 1 APK (issue #403): the Quest's game with a device list the Quest 1 knows.

The Quest 1's runtime is frozen at a version older than the Quest 3. It reads
com.oculus.supportedDevices when OpenXR starts and aborts on a name it doesn't know
("Unknown device to support: quest3"), before the launcher appears. The "quest1"
flavor is the Quest's game, package and loader with only "quest|quest2|questpro"
(the list a player ran v0.5.34 with on a Quest 1). It updates from its own release
asset, GoldenEyeVR-X.Y.Z-quest1.apk, which no Quest updater may take.

  a. UpdateVersionTest: each device takes only its own APK, Quest 1's included
  b. the merged manifests (gradle's own merge): the Quest 1's device list holds only
     names its runtime knows; the Quest's still lists every newer headset; both keep
     one package, so the Quest 1's saves and settings sit where the Quest's do
     (Android 10 lets the Quest 1's game list Download itself: requestLegacyExternalStorage,
     read on a 10 emulator, in its APK alone, with the permission it goes with in both)
  c. the class: every flavor in build.gradle updates from its own release name,
     which an older Quest updater never prefers; every flavor on Meta's runtime
     packs Meta's OpenXR loader
  d. the updater asks for a downloaded APK's signer in a way Android 9 and 10 answer (the Quest 1
     runs 10): there getPackageArchiveInfo reads the certificates only for GET_SIGNATURES, and with
     GET_SIGNING_CERTIFICATES alone signingInfo is null, so the right update was refused as
     "signed with a different key" (report 215939e3; seen on an Android 10 emulator, 2026-12-22,
     with the v0.6.5 file: null with the one flag, its signer with both)
"""
from pathlib import Path
# gevr_run_tests: only with the Android SDK
import os
import re
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
ANDROID = ROOT / "android"
QUEST1_KNOWS = {"quest", "quest2", "questpro"}


def java_tool(name):
    for home in (os.environ.get("JAVA_HOME"), "C:/Program Files/Java/jdk-20"):
        if home:
            exe = Path(home) / "bin" / (name + (".exe" if os.name == "nt" else ""))
            if exe.is_file():
                return str(exe)
    found = shutil.which(name)
    assert found, f"no {name} (a JDK 11+: JAVA_HOME)"
    return found


def gradle_env():
    env = dict(os.environ)
    if not (ANDROID / "local.properties").is_file() and not env.get("ANDROID_HOME"):
        # a fresh worktree has no local.properties: the main checkout's SDK
        common = subprocess.check_output(["git", "rev-parse", "--path-format=absolute", "--git-common-dir"],
                                         cwd=ROOT, text=True).strip()
        props = Path(common).parent / "android" / "local.properties"
        m = re.search(r"^sdk\.dir=(.*)$", props.read_text(encoding="utf-8"), re.M) if props.is_file() else None
        assert m, "no Android SDK: android/local.properties or ANDROID_HOME"
        env["ANDROID_HOME"] = m.group(1).replace("\\:", ":").replace("\\\\", "\\")
    local = ANDROID / "local.properties"
    if os.name != "nt" and not env.get("ANDROID_HOME") and local.is_file() \
            and re.search(r"^sdk\.dir=[A-Za-z]\\?:", local.read_text(encoding="utf-8"), re.M):
        # a checkout shared with Windows (WSL): its sdk.dir is the Windows SDK, whose NDK has no
        # Linux tools; gradle takes ANDROID_HOME over a sdk.dir that is not there
        raise AssertionError("android/local.properties names a Windows SDK: set ANDROID_HOME to a Linux one")
    if not env.get("JAVA_HOME"):
        env["JAVA_HOME"] = str(Path(java_tool("java")).parent.parent)
    return env


def flavors():
    gradle = (ANDROID / "app/build.gradle").read_text(encoding="utf-8")
    block = gradle[gradle.index("productFlavors {"):]
    names, depth = [], 0
    for line in block.splitlines()[1:]:
        m = re.match(r"\s*(\w+)\s*\{", line)
        if depth == 0 and m:
            names.append(m.group(1))
        depth += line.count("{") - line.count("}")
        if depth < 0:
            break
    assert {"quest", "quest1", "frame", "mobile"} <= set(names), names
    return gradle, names


def run_updater_test(out):
    javac, java = java_tool("javac"), java_tool("java")
    probe = out / "Probe.java"
    probe.write_text("""package com.gevr.port;
public class Probe {
  public static void main(String[] a) {
    for (String f : a) {
      String d = UpdateVersion.deviceForFlavor(f);
      String asset = "quest".equals(d) ? "GoldenEye-VR-v1.2.3.apk" : "GoldenEyeVR-1.2.3-" + d + ".apk";
      System.out.println(f + " " + d + " " + asset + " " + UpdateVersion.apkDevice(asset) + " " + UpdateVersion.isPreferredApk(asset));
    }
  }
}
""", encoding="utf-8")
    subprocess.run([javac, "-d", str(out), str(ANDROID / "app/src/main/java/com/gevr/port/UpdateVersion.java"),
                    str(ROOT / "tools/updater_test/UpdateVersionTest.java"), str(probe)], check=True)
    r = subprocess.run([java, "-cp", str(out), "com.gevr.port.UpdateVersionTest"], capture_output=True, text=True)
    print("  " + r.stdout.strip().replace("\n", "\n  "))
    assert r.returncode == 0, "UpdateVersionTest failed"
    print("a. UpdateVersionTest: each device takes its own APK (Quest 1 included)")
    return java


def merged(flavor):
    path = ANDROID / f"app/build/intermediates/merged_manifest/{flavor}Release/AndroidManifest.xml"
    xml = path.read_text(encoding="utf-8")
    m = re.search(r'android:name="com\.oculus\.supportedDevices"\s+android:value="([^"]*)"', xml)
    pkg = re.search(r'\bpackage="([^"]+)"', xml)
    legacy = 'android:requestLegacyExternalStorage="true"' in xml
    assert '"android.permission.READ_EXTERNAL_STORAGE"' in xml, flavor
    return (set(m.group(1).split("|")) if m else None), (pkg.group(1) if pkg else None), legacy


def check_manifests():
    gradlew = str(ANDROID / ("gradlew.bat" if os.name == "nt" else "gradlew"))
    subprocess.run([gradlew, "processQuest1ReleaseMainManifest", "processQuestReleaseMainManifest", "--console=plain", "-q",
                    # no daemon left behind: it keeps this run's TEMP, which the runner deletes, and
                    # the next APK build on this machine failed in mergeQuestReleaseJavaResource
                    "--no-daemon"],
                   cwd=ANDROID, env=gradle_env(), check=True)
    q1, q1pkg, q1files = merged("quest1")
    q, qpkg, qfiles = merged("quest")
    assert q1files and not qfiles, f"the game's own file list: Quest 1 {q1files}, Quest {qfiles}"
    print(f"  quest1: {sorted(q1 or [])}  quest: {sorted(q or [])}")
    assert q1 and q1 <= QUEST1_KNOWS, f"the Quest 1's list has names its runtime aborts on: {sorted((q1 or set()) - QUEST1_KNOWS)}"
    assert "quest" in q1, "the Quest 1 itself is missing from its own list"
    assert q and {"quest3", "quest3s"} <= q, "the Quest's list lost the newer headsets"
    assert q1pkg == qpkg, f"the Quest 1's package {q1pkg} is not the Quest's {qpkg}"
    print("b. merged manifests: the Quest 1 lists only " + "|".join(sorted(q1)) + "; one package with the Quest's")


def check_class(java, out, gradle, names):
    r = subprocess.run([java, "-cp", str(out), "com.gevr.port.Probe", *names], capture_output=True, text=True, check=True)
    devices = {}
    for line in r.stdout.split("\n"):
        if not line.strip():
            continue
        flavor, device, asset, back, preferred = line.split()
        assert back == device, f"{flavor}: its release name {asset} reads as {back}, not {device}"
        if device != "quest":
            assert preferred == "false", f"{flavor}: an older Quest updater would take {asset}"
        assert device not in devices, f"{flavor} and {devices.get(device)} share the updates of {device}"
        devices[device] = flavor
    meta = re.search(r"sourceSets \{(.*?)\n    \}", gradle, re.S).group(1)
    for f in names:
        if f in ("mobile", "frame"):   # no OpenXR / Khronos's loader
            continue
        assert re.search(r"\b" + f + r" \{\s*jniLibs\.srcDirs = \['\.\./\.\./OpenXR/Libs/Android'\]", meta), \
            f"{f}: no Meta OpenXR loader (sourceSets)"
    print("c. every flavor updates from its own release name, never a Quest's; Meta flavors pack Meta's loader")


def check_signer_flags():
    java = (ANDROID / "app/src/main/java/com/gevr/port/UpdateChecker.java").read_text(encoding="utf-8")
    flags = re.search(r"int signingFlags\(\) \{\s*return ([^;]*);", java).group(1)
    always = flags.split("|")[0]
    assert "PackageManager.GET_SIGNATURES" in always and "?" not in always, f"GET_SIGNATURES is not always asked for: {flags}"
    assert "SDK_INT >= 28 ? PackageManager.GET_SIGNING_CERTIFICATES : 0" in flags, flags
    print("d. the updater reads a downloaded APK's signer on Android 9 and 10 too")


def main():
    check_signer_flags()
    gradle, names = flavors()
    with tempfile.TemporaryDirectory(prefix="quest1-flavor-") as d:
        out = Path(d)
        java = run_updater_test(out)
        check_manifests()
        check_class(java, out, gradle, names)


if __name__ == "__main__":
    main()

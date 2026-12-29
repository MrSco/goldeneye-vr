"""The Steam Frame's ROM (issue #445): a player could not give the game its ROM. Lepton, the
Frame's Android, opens the system's file window where nobody sees it, and the ROM page named the
Quest's folder. Its APK now has the game's own file list on the Frame's Downloads (/sdcard/Download).

  a. the merged manifests: the Frame's APK may read all files (Lepton grants it after an install), and
     no other flavor asks for that
  b. MainActivity.sharedStorageAccess gives the frame flavor the list (without the access and with
     nothing to see, the list's page that asks for it, and Allow opens the settings' page), and the
     list there offers no system window; the launcher also looks beside the APK, whose folder
     Lepton mounts whole
  c. the class: no text a player reads names an APK's folder by hand. Four APKs, three packages:
     it comes from the folder the game itself uses (vr_menus.cpp dataDirOverUsb)
The list itself: test_launcher_ui.py and test_file_list_play.py.
"""
# gevr_run_tests: only with the Android SDK
import os
import re
import subprocess
from pathlib import Path

from gevr_sources import repo_files
from test_quest1_flavor import ANDROID, ROOT, flavors, gradle_env

ALL_FILES = '"android.permission.MANAGE_EXTERNAL_STORAGE"'


def check_manifests(names):
    gradlew = str(ANDROID / ("gradlew.bat" if os.name == "nt" else "gradlew"))
    subprocess.run([gradlew, *(f"process{n[0].upper() + n[1:]}ReleaseMainManifest" for n in names),
                    "--console=plain", "-q", "--no-daemon"], cwd=ANDROID, env=gradle_env(), check=True)
    for n in names:
        xml = (ANDROID / f"app/build/intermediates/merged_manifest/{n}Release/AndroidManifest.xml").read_text(encoding="utf-8")
        assert (ALL_FILES in xml) == (n == "frame"), f"{n}: all-files access {'asked for' if ALL_FILES in xml else 'missing'}"
    print("a. only the Frame's APK asks to read all files, of " + ", ".join(names))


def check_list():
    java = (ANDROID / "app/src/main/java/com/gevr/port/MainActivity.java").read_text(encoding="utf-8")
    body = java[java.index("public int sharedStorageAccess() {"):]
    frame = body[body.index('if ("frame".equals(BuildConfig.FLAVOR)) {'):body.index("Build.VERSION.SDK_INT != 29")]
    # without the access Android still lists an app its own files and the folders: those, and the question under them
    assert re.search(r"return all \? 2 : seen != null && seen\.length > 0 \? 3 : 1;", frame), frame
    ask = body[body.index("public void askSharedStorage() {"):body.index("public void useFile(")]
    assert re.search(r'"frame"\.equals\(BuildConfig\.FLAVOR\).*ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION.*return;.*requestPermissions',
                     ask, re.S), ask
    menus = (ROOT / "port/vr/vr_menus.cpp").read_text(encoding="utf-8")
    assert re.search(r"#ifdef GEVR_FRAME\s+s_fileList\.systemLabel\.clear\(\);", menus)
    roms = menus[menus.index("std::vector<RomInfo> findRoms("):]
    assert re.search(r"#ifdef GEVR_FRAME\s+apkFolder\(\),\s+#endif", roms[:roms.index("return out;")])
    print("b. the Frame has the game's own list, no system window, and looks beside the APK")


def check_folder_texts():
    named = []
    for folder in ("port/vr", "port/src", "port/pc", "port/flat", "src/game", "android/app/src/main/java"):
        for path in repo_files(*(f"{folder}/**/*{kind}" for kind in (".c", ".cpp", ".h", ".java"))):
            text = path.read_text(encoding="utf-8", errors="replace")
            text = re.sub(r"/\*.*?\*/", lambda m: "\n" * m.group(0).count("\n"), text, flags=re.S)
            for i, line in enumerate(text.splitlines(), 1):
                # a path the program opens starts at the root; a player's starts at Android/data
                if re.search(r'"[^"/]*Android/data/com\.gevr', line):
                    named.append(f"{path.relative_to(ROOT)}:{i}")
    assert not named, "a folder's name written out by hand (each APK has its own): " + ", ".join(named)
    print("c. no player's text names one APK's folder by hand")


def main():
    check_list()
    check_folder_texts()
    check_manifests(flavors()[1])


if __name__ == "__main__":
    main()

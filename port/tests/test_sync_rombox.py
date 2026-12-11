"""Add your ROM has the sync again (docs/in-game-launcher.md, docs/cloud-sync.md): v0.5.34's
Play > Sync was there before a ROM, so a fresh device could get its first ROM through Google
Drive; the batch's Add your ROM had no sign-in (Options > Sync is reached only with a ROM).

sync_rombox_native.cpp drives the box itself (gevr_sync_ui.h gevrSyncRomBox, bundled ImGui):
Link Google Drive starts the sign-in, the code fits, Restart now once linked, nothing to restart
after a start that synced, nothing without Google. Here: the ROM screen draws it while there is
no good ROM (Apple's iCloud choice with it), and its restart opens Add your ROM again, where the
ROM that comes down is found."""
from pathlib import Path
import shutil
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
with tempfile.TemporaryDirectory(prefix='gevr-sync-rombox-') as temp:
    exe = Path(temp) / 'sync_rombox_native.exe'
    args = [shutil.which('g++') or 'g++', '-std=c++17', '-O1', '-Iport/vr', '-Iport/include', 'port/tests/sync_rombox_native.cpp']
    args += ['port/vr/imgui/' + s for s in ('imgui.cpp', 'imgui_draw.cpp', 'imgui_tables.cpp', 'imgui_widgets.cpp')]
    subprocess.run(args + ['-o', str(exe)], cwd=root, check=True)
    subprocess.run([str(exe)], cwd=root, check=True)

menus = (root / 'port/vr/vr_menus.cpp').read_text(encoding='utf-8')
screen = menus[menus.index('ImGui::TextColored(gold, "ADD YOUR ROM");'):menus.index('ImGui::Button("PLAY", size)')]
box = screen[screen.index('gevrSyncRomBox('):]
# every platform's call, not only Apple's (iCloud's choice in its own branch)
assert '#endif\n                restart = gevrSyncRomBox(gold, bad);' in screen, 'Add your ROM draws no sync box'
assert 'if (!romReady) {' in screen and screen.index('if (!romReady) {') < screen.index('gevrSyncRomBox('), \
    'the sync box is for a screen with no good ROM'
assert 'gevrRestartTo(GEVR_RESUME_ROM)' in box[:600], 'Restart now does not restart to Add your ROM: ' + box[:600]
assert 'gevrCloudAvailable()' in screen, "Apple's iCloud choice is not offered with it"
# the screen looks for the ROM the sync brings (its rescan on arrival)
assert 'if (gevrSyncTakeRomArrived()) scan();' in menus
print('PASS: Add your ROM signs in to Google Drive and restarts to bring the ROM down')

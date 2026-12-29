"""Headless checks against production launcher widgets and bundled ImGui."""
from pathlib import Path
import shutil, subprocess, tempfile
root=Path(__file__).resolve().parents[2]
out=Path(tempfile.gettempdir())/"gevr-launcher-ui-test.exe"
launcher=(root/'port/vr/vr_menus.cpp').read_text(encoding='utf-8')
fixture=(root/'port/tests/launcher_ui_native.cpp').read_text(encoding='utf-8')
generated=Path(tempfile.gettempdir())/'gevr-launcher-ui-test.cpp'
generated.write_text(fixture,encoding='utf-8')
args=[shutil.which("g++") or "g++","-std=c++17","-O2","-Iport/vr","-Iport/include",str(generated)]
args += ["port/vr/imgui/"+s for s in ("imgui.cpp","imgui_draw.cpp","imgui_tables.cpp","imgui_widgets.cpp")]
args += ["-o",str(out)]
subprocess.run(args,cwd=root,check=True)
subprocess.run([str(out)],cwd=root,check=True)

def function(signature):
    start=launcher.index(signature);opening=launcher.index('{',start);end=opening+1;depth=1
    while depth:
        depth+=(launcher[end]=='{')-(launcher[end]=='}');end+=1
    return launcher[start:end]

# no Online page before the game: the match is set up and hosted in the game's Multiplayer
# folder (docs/in-game-match-setup.md, docs/in-game-launcher.md), which calls the one helper
for gone in ('gevrMultiplayerPage', 'BeginTabItem("Match")', 'BeginTabItem("Lobby")', 'gevrLobbyRoster', '"Ready"',
             '"Start Hosting"', 'loadoutRows', 'gevrLauncherStartRow'):
    assert gone not in launcher, gone + ': the in-game setup replaced it'
assert 'gevrMpStartHosting();\n    gevrMpLaunch(startMatch);' in function('static void gevrMpHost(')
assert 'extern "C" void gevrOnlineHost(void) { gevrMpHost(s_onlineStart); }' in launcher
# Options > Mods' Base ROM: Change... restarts at Add your ROM (v0.5.34's ROM details offered it
# with a good ROM too), and that restart opens the ROM screen though the ROM is good
mods=launcher[launcher.index('    case GEVR_LTAB_MODS:'):]
mods=mods[:mods.index('break;')]
assert 'if (gevrBaseRomRow(gold, ' in mods and 'gevrRestartTo(GEVR_RESUME_ROM);' in mods, mods
# every picker takes the game's own file list on the Quest 1 (#403) and in PC VR, whose system
# windows are no use in the headset; both windows that hold pickers draw it; the chosen file goes
# to that picker's own code; and PLAY never waits for a picker once a ROM is in
assert launcher.count('gevrFileListDraw();\n') == 3 and 'gevrFileListDraw();' in function('void gevrOptionsDraw(float footerH)')
assert 'return gevrFileListBegin(method) || gevrOpenSystemPicker(method, nullptr);' in launcher
assert launcher.count('pcOpenPicker(method)') == 1 and launcher.count('pcPhotoPickOpen() != 0') == 1, 'a picker past gevrOpenPicker has no file list'
access=function('static int gevrFileListAccess()\n')
assert '#elif defined(GEVR_PCVR)\n    return GEVR_STORAGE_READ;' in access and access.rstrip('}\n ').splitlines()[-2].strip().startswith('return GEVR_STORAGE_NONE;')
assert 'if (pickerPending && !hadRom && activeInfo.good) {' in function('    void scan() {')
# the FACE page's photo too (drawn by the game: the list comes up in the panel, a notice), in a
# session as at the title; closed with Menu it is a cancel
photo=launcher[launcher.index('extern "C" s32 gevrPhotoPickOpen(void)'):]
photo=photo[:photo.index('extern "C" s32 gevrPhotoPickPoll(')]
assert 'if (!gevrFileListBegin("openPhotoPicker")) return gevrOpenSystemPicker("openPhotoPicker", nullptr);' in photo
assert 'gevrPhotoFilesAsk();' in photo
assert 'gevrPhotoFilesClosed();' in function('static void gevrSessionNoticeTick()\n')
assert 'gevrPhotoFilesClosed();' in function('extern "C" void gevrTitleNoticesTick(void)\n')
assert 'GEVR_NOTICE_HOUSE | GEVR_NOTICE_FILES' in function('extern "C" int gevrSessionNoticePending(void)')
main_activity=(root/'android/app/src/main/java/com/gevr/port/MainActivity.java').read_text(encoding='utf-8')
for method in ('useFile', 'askSharedStorage', 'sharedStorageAccess'):
    assert 'public ' in main_activity[:main_activity.index(method+'(')].rsplit('\n',1)[1], method
    assert f'"{method}"' in launcher, method
assert 'if (gevrResumeIs(GEVR_RESUME_ROM)) return true;' in function('    bool launcherWanted() {'), 'the ROM screen is skipped'
# the panel's B (Resume) goes by the frame before too: ImGui's own B has already closed a
# popup or combo inside NewFrame (launcher_ui_native.cpp testCancelInsideNewFrame), and that
# B must close only it, not the whole panel (the headset's pad, 2026-12-11)
pause=(root/'port/vr/vr_pause_menu.cpp').read_text(encoding='utf-8')
assert 'const bool popupWasOpen=popupLastFrame||ImGui::IsPopupOpen(' in pause
assert pause.index('popupLastFrame=ImGui::IsPopupOpen(') < pause.index('ImGui::Render();gevrTextInputShow(io);')
for key in ('ImGuiKey_GamepadFaceRight', 'ImGuiKey_Escape'):
    reads = [line for line in pause.splitlines() if f'IsKeyPressed({key}' in line]
    assert reads and all('!popupWasOpen&&' in line for line in reads), f'every {key} check skips a popup frame'

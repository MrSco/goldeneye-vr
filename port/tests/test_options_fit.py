"""Options in the in-game panel (gevrOptionsDraw, cut from vr_menus.cpp, with its
pages) and the real settings table (port/src/gevr_settings.c): every page fits, no
scrolling, and the bar under them stays in the panel."""
from pathlib import Path
import shutil, subprocess, tempfile
import settings_stub_dir
root = Path(__file__).resolve().parents[2]
source = (root / 'port/vr/vr_menus.cpp').read_text(encoding='utf-8')


def balanced(text, opening):
    end, depth = opening + 1, 1
    while depth:
        depth += (text[end] == '{') - (text[end] == '}')
        end += 1
    return end


def function(signature):
    start = source.index(signature)
    return source[start:balanced(source, source.index('{', start))]


def replace(text, old, new):
    assert text.count(old) == 1, old
    return text.replace(old, new)


# Options as the panel draws it, measured where the page and the bar end
draw = function('void gevrOptionsDraw(float footerH)')
draw = replace(draw, '    static GevrLauncherTabs tabs;', '    GevrLauncherTabs &tabs = launcherTabs;')
draw = replace(draw, '    if (!VrCampaignMod[0]) s_bootChoice.mod.clear();', '')
draw = replace(draw, 'const bool restart = gevrBootChoiceNow() != s_bootChoice || s_modsView.updatedActive;', 'const bool restart = s_testRestart;')
draw = replace(draw, '        gevrOptionsPage(tab, sub, SDL_GetTicks(), gold, good, bad);\n        ImGui::EndChild();',
               '        gevrOptionsPage(tab, sub, SDL_GetTicks(), gold, good, bad);\n'
               '        { ImGuiWindow *w = ImGui::GetCurrentWindow(); pageBottom = w->DC.CursorMaxPos.y; '
               'pageLimit = w->ClipRect.Max.y; pageRight = w->DC.CursorMaxPos.x; pageLimitX = w->ClipRect.Max.x; '
               'pageWidth = ImGui::GetContentRegionAvail().x; pageTab = tab; pageSub = sub; }\n'
               '        ImGui::EndChild();')
draw = replace(draw, '        gevrUpdateLine(gold, good, bad, debugX - st.ItemSpacing.x);',
               '        gevrUpdateLine(gold, good, bad, debugX - st.ItemSpacing.x);\n'
               '        updRight = ImGui::GetItemRectMax().x;')
draw = replace(draw, '        if (ImGui::SmallButton("Send debug log")) gevrDebugLogAsk();',
               '        if (ImGui::SmallButton("Send debug log")) gevrDebugLogAsk();\n'
               '        debugLeft = ImGui::GetItemRectMin().x;\n        barBottom = ImGui::GetItemRectMax().y;\n'
               '        barLimit = ImGui::GetCurrentWindow()->ClipRect.Max.y;')
# the pages (gevrOptionsPage); Play > Sync's Apple layout (Off / iCloud / Google Drive)
# behind a switch the fixture sets
options = function('static void gevrOptionsPage(')
icloud_guard = '#if defined(GEVR_IOS) && !defined(GEVR_HEADLESS)\n            if (gevrCloudAvailable()) {'
options = replace(options, icloud_guard, '#if 1\n            if (s_testICloud) {')
update = function('static void gevrUpdateLine(const ImVec4 &gold, const ImVec4 &good, const ImVec4 &bad, float right)\n{')
# Controls > Spectating, the headset's table of gestures (GEVR_FLAT is not defined here)
spectate = function('static void gevrSpectateRow(') + '\n' + function('static void gevrSpectateControlsPage(const ImVec4 &gold)\n{')
fixture = (root / 'port/tests/options_fit_native.cpp').read_text(encoding='utf-8')
fixture = replace(fixture, '/* SPECTATE */', spectate)
fixture = replace(fixture, '/* CHEATS */', options)
fixture = replace(fixture, '/* OPTIONS_DRAW */', update + '\n' + draw)
with tempfile.TemporaryDirectory(prefix='gevr-options-fit-') as temp:
    temp = Path(temp)
    table = settings_stub_dir.make(temp, root)
    generated = temp / 'options_fit.cpp'
    generated.write_text(fixture, encoding='utf-8')
    obj = temp / 'gevr_settings.o'
    subprocess.run([shutil.which('gcc') or 'gcc', '-std=gnu11', '-O1', '-I' + str(temp), '-Iport/include', '-c', str(table),
                    '-o', str(obj)], cwd=root, check=True)
    exe = temp / 'options_fit.exe'
    args = [shutil.which('g++') or 'g++', '-std=c++17', '-O1', '-I' + str(temp), '-Iport/vr', '-Iport/include', '-Iport/tests',
            str(generated), str(obj)]
    args += ['port/vr/imgui/' + s for s in ('imgui.cpp', 'imgui_draw.cpp', 'imgui_tables.cpp', 'imgui_widgets.cpp')]
    subprocess.run(args + ['-o', str(exe)], cwd=root, check=True)
    subprocess.run([str(exe)], cwd=root, check=True)

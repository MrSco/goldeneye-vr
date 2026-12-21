"""The update check's offer (owner, 2026-12-21): once a run, when the check finds a
newer release while the game is at the title, the in-game panel asks with OK
(Options' Update) and Cancel, and the file select's Options has a dot while an
update waits.

The notice's code is cut from port/vr/vr_menus.cpp (gevrUpdatePolled,
gevrUpdateWaiting, gevrUpdateOfferTick, gevrTitleNoticesTick, the notice page,
gevrUpdateLine) and driven by update_offer_native.cpp with a fake updater, one
scenario a run. The dot in front.c, the title-only tick, the server's stub and
the test runner's mock update URL are read from the sources."""
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
source = (root / 'port/vr/vr_menus.cpp').read_text(encoding='utf-8')


def balanced(text, opening):
    end, depth = opening + 1, 1
    while depth:
        depth += (text[end] == '{') - (text[end] == '}')
        end += 1
    return end


def block(signature, text=source):
    start = text.index(signature)
    return text[start:balanced(text, text.index('{', start))]


def between(start, end, text=source):
    a = text.index(start)
    return text[a:text.index(end, a)]


def test_ui(code):
    """the page's buttons and words through the fixture's recorders"""
    for old, new in (('ImGui::SmallButton(', 'testButton('), ('ImGui::Button(', 'testButton('),
                     ('ImGui::TextWrapped(', 'testText('), ('ImGui::TextDisabled(', 'testText('),
                     ('ImGui::TextColored(', 'testTextColored(')):
        code = code.replace(old, new)
    return code


def native():
    status = block('struct UpdateStatus {') + ';'
    notices = '\n'.join([
        block('enum {\n    GEVR_NOTICE_REPORT') + ';',
        'static unsigned s_notices;\nstatic bool s_noticeCrash;\nstatic bool s_noticeOpened;',
        block('static unsigned gevrNoticeFirst()'),
        block('static void gevrNoticeRaise(unsigned which)'),
        between('static void gevrUpdateLine(const ImVec4 &gold, const ImVec4 &good, const ImVec4 &bad, float right);',
                'static const UpdateStatus &gevrUpdatePolled()'),
        block('static const UpdateStatus &gevrUpdatePolled()'),
        block('extern "C" int gevrUpdateWaiting(void)\n{'),
        block('static void gevrUpdateOfferTick()'),
        block('extern "C" void gevrTitleNoticesTick(void)\n{'),
    ])
    draw = block('extern "C" int gevrTitleNoticeDraw(void)\n{')
    page = between('    } else if (first == GEVR_NOTICE_UPDATE) {', '    } else {\n        done = true;\n    }', draw)
    line = block('static void gevrUpdateLine(const ImVec4 &gold, const ImVec4 &good, const ImVec4 &bad, float right)\n{')
    fixture = (root / 'port/tests/update_offer_native.cpp').read_text(encoding='utf-8')
    for marker, code in (('/* UPDATE_STATUS */', status), ('/* NOTICES */', notices),
                         ('/* UPDATE_LINE */', test_ui(line)), ('/* UPDATE_PAGE */', test_ui(page))):
        assert fixture.count(marker) == 1, marker
        fixture = fixture.replace(marker, code)
    with tempfile.TemporaryDirectory(prefix='gevr-update-offer-') as temp:
        temp = Path(temp)
        generated = temp / 'update_offer.cpp'
        generated.write_text(fixture, encoding='utf-8')
        exe = temp / 'update_offer.exe'
        args = [shutil.which('g++') or 'g++', '-std=c++17', '-O1', '-Iport/vr', '-Iport/include', str(generated)]
        args += ['port/vr/imgui/' + s for s in ('imgui.cpp', 'imgui_draw.cpp', 'imgui_tables.cpp', 'imgui_widgets.cpp')]
        subprocess.run(args + ['-o', str(exe)], cwd=root, check=True)
        for scenario in ('badge', 'cancel', 'closed', 'ok', 'restarted'):
            subprocess.run([str(exe), scenario], cwd=root, check=True, stdout=None)


def sources():
    # the dot on the file select's Options, drawn with the word, only while an update waits
    front = (root / 'src/game/front.c').read_bytes().decode('utf-8', errors='replace')
    options = front[front.index('textMeasure(&h, &w, "Options"'):]
    options = options[:options.index('gevrTitleInfoLine')]
    assert re.search(r'if \(gevrUpdateWaiting\(\)\).{0,600}?microcode_constructor_related_to_menus', options, re.S), \
        "front.c: the file select's Options draws a dot while gevrUpdateWaiting()"
    assert 'extern int gevrUpdateWaiting(void);' in front, 'front.c declares gevrUpdateWaiting'
    # never mid-mission or in a session: the notices' tick is the title's alone
    assert re.search(r'if \(g_StageNum == LEVELID_TITLE && !netIsActive\(\)\) gevrTitleNoticesTick\(\);', source), \
        'vr_menus.cpp: gevrTitleNoticesTick runs only at the title, out of a session'
    assert source.count('gevrUpdateOfferTick();') == 1 and 'gevrUpdateOfferTick();' in block(
        'extern "C" void gevrTitleNoticesTick(void)\n{'), 'the offer is raised from the title tick only'
    # the dedicated server links front.c without port/vr
    online = (root / 'src/game/gevr_online.c').read_text(encoding='utf-8')
    assert 'int gevrUpdateWaiting(void) { return 0; }' in online, "gevr_online.c: the server's gevrUpdateWaiting stub"
    # a scripted game run never asks GitHub, so a newer release never pops the notice over a play test
    runner = (root / 'tools/gevr_run_tests.py').read_text(encoding='utf-8')
    assert 'env.setdefault("GEVR_UPDATES_URL"' in runner, 'gevr_run_tests.py: the mock update URL for every test'
    print('PASS: update offer sources: the Options dot, the title-only tick, the server stub, the runner\'s mock URL')


if __name__ == '__main__':
    sources()
    native()

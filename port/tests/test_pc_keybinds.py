"""Phase 2 tests: PC keybinds capture, save/load round-trip, defaults, duplicates,
and no-scroll multi-size layout fit for Keyboard & mouse and Gamepad pages."""
from pathlib import Path
import re, shutil, subprocess, tempfile

root = Path(__file__).resolve().parents[2]

# The class (found in review): a binds page's capture state ends with its page. Every
# GevrKeybindUiState a window keeps is given to gevrKeybindFrameEnd each frame (the native
# test plays it), and the panel's frame and its close path end Options' (vr_menus.cpp) too.
for name in ('port/vr/vr_menus.cpp', 'port/vr/vr_pause_menu.cpp'):
    text = (root / name).read_text(encoding='utf-8')
    for state in re.findall(r'^\s*(?:static\s+)?GevrKeybindUiState\s+(\w+)\s*;', text, re.M):
        assert f'gevrKeybindFrameEnd(gevrKeybindLive(), {state})' in text, f'{name}: {state} has no gevrKeybindFrameEnd'
pause = (root / 'port/vr/vr_pause_menu.cpp').read_text(encoding='utf-8')
render = pause[pause.index('extern "C" void gevrNativePauseRender(void)'):]
closed = render[:render.index('if(!open)return;')]   # the close path (53531afe split it from wasOpen=false)
drawn = render[:render.index('ImGui::Render();')]
assert 'gevrOptionsKeybindFrameEnd();' in closed, 'the panel closed: Options\' capture ends'
assert drawn.count('gevrOptionsKeybindFrameEnd();') == 2, 'each panel frame ends Options\' capture without its page'
with tempfile.TemporaryDirectory(prefix='gevr-pc-keybinds-') as temp:
    exe = Path(temp) / 'pc_keybinds.exe'
    args = [shutil.which('g++') or 'g++', '-std=c++17', '-O1', '-Iport/vr', '-Iport/include', '-Iport/tests',
            'port/tests/pc_keybinds_native.cpp']
    args += ['port/vr/imgui/' + s for s in ('imgui.cpp', 'imgui_draw.cpp', 'imgui_tables.cpp', 'imgui_widgets.cpp')]
    subprocess.run(args + ['-o', str(exe)], cwd=root, check=True)
    subprocess.run([str(exe)], cwd=root, check=True)

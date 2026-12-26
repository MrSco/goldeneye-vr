"""One d-pad tap moves a slider by one step of what it shows. Every SliderFloat and SliderInt of the
panel's sources is read out of them (its range and format) and played with a pad."""
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
rows, calls = [], 0
for path in sorted((root / 'port').rglob('*')):
    if path.suffix not in ('.cpp', '.h') or 'imgui' in path.parts or 'tests' in path.parts:
        continue
    text = path.read_text(encoding='utf-8', errors='replace')
    calls += len(re.findall(r'ImGui::Slider(?:Float|Int)\w*\(', text))
    for m in re.finditer(r'ImGui::Slider(Float|Int)\("(##\w+)", &[\w>-]+, ([^,]+), ([^,]+), ([^;{]+?)\)\s*(?:\{|\w)', text):
        kind, name, low, high, form = m.groups()
        where = f'{path.name} {name}'
        if 'positions' in high:   # gevr_settings_ui.h: a settings row's positions
            low, high, form = '0', '15', '"%d"'
        form = form.replace(', ImGuiSliderFlags_AlwaysClamp', '')
        for text_format in (re.findall(r'"([^"]*%[^"]*)"', form) or (['%.1f'] if form.rstrip(')') == 'fmt' else [])):
            rows.append(f'    {{ "{where}", {"true" if kind == "Float" else "false"}, {low}, {high}, "{text_format}" }},')
names = {row.split('"')[1] for row in rows}
assert len(names) == calls, f'{calls} sliders in the sources, {len(names)} read: {sorted(names)}'

source = (root / 'port/tests/slider_steps_native.cpp').read_text(encoding='utf-8').replace('/* SLIDERS */', '\n'.join(rows))
with tempfile.TemporaryDirectory(prefix='gevr-slider-steps-') as temp:
    main, exe = Path(temp) / 'slider_steps.cpp', Path(temp) / 'slider_steps.exe'
    main.write_text(source, encoding='utf-8')
    args = [shutil.which('g++') or 'g++', '-std=c++17', '-O1', '-Iport/vr/imgui', str(main)]
    args += ['port/vr/imgui/' + s for s in ('imgui.cpp', 'imgui_draw.cpp', 'imgui_tables.cpp', 'imgui_widgets.cpp')]
    subprocess.run(args + ['-o', str(exe)], cwd=root, check=True)
    subprocess.run([str(exe)], cwd=root, check=True)

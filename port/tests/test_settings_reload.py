"""Every setting goldeneye-vr.ini saves is read back in the form it is saved in (vr_settings.cpp).

The loader reads whole numbers and decimals in two chains: "Key=58" goes only to the first, "Key=58.0"
only to the second. ScreenCurve (saved "0.50") and the flat Diorama's zoom and tilt were read in the
first, from a decimal nothing had filled: a curved screen went flat at each launch, and the Diorama's
view was as low as it goes (owner, 2026-12-23: "Didn't know how to change the height of the diorama").

  a. a key saved with decimals is read in the decimals' chain (or by a parser of its own before both);
  b. a key saved whole is read in the whole numbers' chain (or by its own);
  d. the old ScreenCurved=1, saved beside a slight ScreenCurve for older builds, does not make it a full one.
  c. the whole numbers' chain never uses the decimal, nor the decimals' the whole number.
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
text = (ROOT / 'port/vr/vr_settings.cpp').read_text(encoding='utf-8').replace('\r\n', '\n')
load = text[text.index('while (fgets(line, sizeof(line), f))'):]
whole, dec = load.index('%63[^=]=%d'), load.index('%63[^=]=%f')
own, ints, decimals = load[:whole], load[whole:dec], load[dec:load.index('\n}\n', dec)]
bad = []


def named(chain, key):
    """the chain compares its key with this one, or with its start (strncmp: a numbered family)"""
    return f'"{key}"' in chain or any(key.startswith(p) for p in re.findall(r'strncmp\(\w+, "(\w+)"', chain))


def parsed_alone(key):
    """a line's own parser: its name, less a look's prefix (Gex*, Bean*), with or without the '='"""
    names = {key, re.sub(r'^(Gex|Bean)', '', key)}
    return any(f'"{n}' in own for n in names) or any(
        n.startswith(p) for n in names for p in re.findall(r'strncmp\(\w+, "(\w+)=?"', own))


seen = {}
for key, form in re.findall(r'(?:\\n|")([A-Za-z]\w*)=%([\d.]*[df])', text):
    seen.setdefault(key, form)
for key, form in seen.items():
    if parsed_alone(key):
        continue
    is_whole = form.endswith('d') or form == '.0f'
    if not named(ints if is_whole else decimals, key):
        bad.append(f'{key} is saved as %{form} and not read back in that form')
code = re.sub(r'//[^\n]*|/\*.*?\*/', '', ints, flags=re.S)
if re.search(r'\bfval\b', code.replace('&fval', '')):
    bad.append('the whole numbers\' chain uses the decimal')
code = re.sub(r'//[^\n]*|/\*.*?\*/', '', decimals, flags=re.S)
if re.search(r'\bival\b', code):
    bad.append('the decimals\' chain uses the whole number')
if not re.search(r'"ScreenCurved"\) == 0\) \{ if \(!curveRead\)', ints) or 'curveRead = true' not in decimals:
    bad.append('ScreenCurved is read over ScreenCurve')
assert len(seen) > 150, f'only {len(seen)} saved keys found: the save changed its form'
for b in bad:
    print('FAIL', b)
print(('FAIL' if bad else 'PASS') + f' {len(seen)} saved settings, {len(bad)} not read back')
sys.exit(bool(bad))

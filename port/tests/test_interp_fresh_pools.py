"""Every recycled pool that tags its draws for frames between ticks says when a
slot holds a new thing (docs/high-refresh.md, GEVR_INTERP_TAG_FRESH), so a slot
filled again is never slid from its last occupant's place to its new one.

Review of PR #394: flares, sparks, flecks, shards, prop slots and ragdoll bodies
were tagged by slot index, and a recycled slot whose old and new places were
within the plausibility limits streaked across the screen for a tick. This is
the class guard: any object tag sent by the game (props, effects, shards,
bodies, and any kind added later) must be followed by a FRESH send gated on a
shown mask (gevrInterpFirstShow); every such mask must be cleared where its
pool fills a slot; an effect quad's caller passes such a flag, or 0 with the
reason its part is never drawn on the tick its slot is filled.
Optional argument: another tree to scan (the code before the fix).
"""
from pathlib import Path
from gevr_sources import repo_files
import re
import sys

ROOT = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parents[2]
TAG = re.compile(r'gDPNoOpTag\(\s*[\w.>-]*gdl\+\+\s*,\s*GEVR_INTERP_TAG_(?!NONE\b|VIEW\b|MODEL\b|FRESH\b)(\w+)\(')
SHOW = re.compile(r'gevrInterpFirstShow\(\s*&\s*(\w+)\s*\[')
QUAD = re.compile(r'gevrEffectQuadBegin\(\s*gdl\s*,[^;]*,\s*(\w+)\s*\)\s*;(.*)')
REACH = 8   # lines after a tag in which its FRESH must follow

failures, tags, quads = [], 0, 0
files = repo_files('src/**/*.c', root=ROOT) + repo_files('port/src/**/*.c', root=ROOT)
for path in files:
    text = path.read_text(encoding='utf-8', errors='replace')
    if 'GEVR_INTERP_TAG_' not in text and 'gevrEffectQuadBegin' not in text:
        continue
    lines = text.splitlines()
    rel = path.relative_to(ROOT).as_posix()
    masks = set()
    for n, line in enumerate(lines):
        match = TAG.search(line)
        if match:
            tags += 1
            after = '\n'.join(lines[n:n + REACH])
            if 'GEVR_INTERP_TAG_FRESH' not in after:
                failures.append(f'{rel}:{n + 1}: GEVR_INTERP_TAG_{match.group(1)} with no FRESH send after it')
            elif 'gevrInterpFirstShow' not in after and not re.search(r'if\s*\(\s*fresh\s*\)', after):
                failures.append(f'{rel}:{n + 1}: GEVR_INTERP_TAG_{match.group(1)}: its FRESH is not gated on a shown mask')
        for mask in SHOW.findall(line):
            masks.add(mask)
        quad = QUAD.search(line)
        if quad and not line.lstrip().startswith(('Gfx', '*', '/*')):
            quads += 1
            arg, comment = quad.group(1), quad.group(2)
            if arg == '0':
                if 'never drawn on the tick its slot is filled' not in comment:
                    failures.append(f'{rel}:{n + 1}: an effect quad passes fresh 0 with no reason')
            else:
                before = '\n'.join(lines[max(0, n - REACH):n])
                if not re.search(re.escape(arg) + r'\s*=[^;]*gevrInterpFirstShow', before, re.S):
                    failures.append(f'{rel}:{n + 1}: an effect quad\'s fresh ({arg}) is not from a shown mask')
    for mask in sorted(masks):
        if not re.search(re.escape(mask) + r'\s*\[[^\]]*\]\s*=\s*0\s*;', text):
            failures.append(f'{rel}: shown mask {mask} is never cleared where its pool fills a slot')

assert not failures, '\n'.join(failures)
assert tags >= 5 and quads >= 3, f'found only {tags} object tags and {quads} effect quads: is the scan still looking at them?'
print(f'PASS: {tags} object tags and {quads} effect quads each say when their slot holds a new thing')

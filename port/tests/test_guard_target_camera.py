"""Guard code run as another player reads no camera it did not ask for (#410).

The co-op host runs each guard's AI and fire as the player it acts on
(chr.c chrTick: set_cur_player(target)). A camera getter there returns the
target's camera, which on the host is a remote player's copy: its view pass
(lv.c gevrViewPass) runs after the host's own, with a camera on that player's
gun barrel. #410: the torso aim (chrlvUpdateAimendsideback) took the rifle's
last matrices to the world with currentPlayerGetMatrix10EC(), the guest's
camera, while they had been placed by another view; the rifle's point jumped
each frame and a kneeling guard firing at the guest swung his torso about 90
degrees and back several times a second.

This reads the GEVR build of the guard AI and fire code (chraction.c, chrai.c)
and finds every camera getter in it. Each must be one this list allows, with
its reason; a new one fails here until someone decides which camera it means.
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
FILES = ('src/game/chraction.c', 'src/game/chrai.c')
GETTERS = ('currentPlayerGetMatrix10C4', 'currentPlayerGetMatrix10C8', 'currentPlayerGetProjectionMatrix',
           'currentPlayerGetProjectionMatrixF', 'get_BONDdata_field_10E0', 'camGetWorldToScreenMtxf',
           'currentPlayerGetMatrix10E8', 'currentPlayerGetViewToWorldMtxf', 'currentPlayerGetMatrix10EC',
           'sub_GAME_7F078474')
ALLOWED = {
    # the fire path's camera: g_gevrCoopGuardViewToWorld (chr.c), the host's, while it fires as
    # another player; outside that the current player's, whose view placed the matrices
    ('#define gevrGuardViewToWorld', 'currentPlayerGetViewToWorldMtxf'),
    # AI_IFImTargetedByBond: is the target aiming at me? Its own camera and its own crosshair
    # (crosshair_angle), both from its own view pass: one pair, whichever view that was
    ('sub_GAME_7F0333F8', 'camGetWorldToScreenMtxf'),
}


def gevr_build(text):
    """the text with the non-GEVR side of each #ifdef GEVR / #ifndef GEVR left blank"""
    out, stack = [], []   # each open #if: (its lines kept now, is it a GEVR one)
    for line in text.splitlines():
        s = line.strip()
        m = re.match(r'#\s*(ifdef|ifndef)\s+GEVR\b', s)
        if m:
            stack.append((m.group(1) == 'ifdef', True))
        elif re.match(r'#\s*if', s):
            stack.append((True, False))   # any other condition: both sides kept
        elif re.match(r'#\s*(else|elif)\b', s) and stack:
            kept, gevr = stack[-1]
            stack[-1] = (not kept if gevr else True, gevr)
        elif re.match(r'#\s*endif\b', s) and stack:
            stack.pop()
        else:
            out.append(line if all(k for k, _ in stack) else '')
            continue
        out.append('')
    return out


def calls(path):
    """(function or #define, getter, line number) for each camera getter in the GEVR build"""
    found, depth, head, func = [], 0, None, None
    text = (ROOT / path).read_text(errors='replace')
    # the comments blanked, their lines kept
    text = re.sub(r'/\*.*?\*/', lambda m: re.sub(r'[^\n]', ' ', m.group(0)), text, flags=re.S)
    for n, line in enumerate(gevr_build(text), 1):
        code = re.sub(r'"(\\.|[^"\\])*"', '""', line.split('//')[0])
        if depth == 0:
            m = re.match(r'[A-Za-z_][\w\s\*]*?\b(\w+)\s*\(', code)
            if m and not code.rstrip().endswith(';'):
                head = m.group(1)
        where = func if depth > 0 else head
        if code.lstrip().startswith('#define'):
            where = '#define ' + code.split()[1].split('(')[0]
        for g in GETTERS:
            if re.search(rf'\b{g}\b', code):
                found.append((where, g, n))
        for ch in code:
            if ch == '{':
                if depth == 0:
                    func = head
                depth += 1
            elif ch == '}':
                depth -= 1
    return found


def main():
    bad, seen = [], []
    for path in FILES:
        for where, getter, n in calls(path):
            seen.append((where, getter))
            if (where, getter) not in ALLOWED:
                bad.append(f'{path}:{n}: {where} reads {getter}()')
    for where, getter in sorted(ALLOWED):
        if (where, getter) not in seen:
            bad.append(f'the allowed {getter}() in {where} is gone: update this list')
    for b in bad:
        print('FAIL:', b)
    if bad:
        print('Guard AI and fire run as another player on the co-op host (chr.c set_cur_player(target)): '
              'a camera there is that player\'s, not the view that placed the matrices.')
        return 1
    print(f'PASS: {len(seen)} camera reads in the guard AI and fire code, each one allowed')
    return 0


if __name__ == '__main__':
    sys.exit(main())

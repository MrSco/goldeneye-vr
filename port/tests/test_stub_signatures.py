"""Every stand-in a build swaps in has the real function's signature.

The dedicated server (GEVR_HEADLESS), the browser (GEVR_WEB) and the flat
builds leave out port/vr, port/pc or whole pages and link stand-ins in their
place: a do-nothing body in an #ifdef GEVR_HEADLESS / GEVR_WEB block of the
file that has the real one, or port/server, port/flat, port/web and port/pc,
which answer for the headset, the renderer and the launcher. test_headless_links
and test_web_pc_stubs check a stand-in exists; nothing checked it matches.
The launcher batch's server stub of gevrOnlineFolderDraw (gevr_online.c) took
(Gfx *DL, s32 vx, s32 vy, s32 vw, s32 vh) after front.c's caller and the real
page had gone to (Gfx *DL): C links it anyway, and a call through the wrong
type is undefined behaviour (outside review of v0.6.0, finding 1).

Checked here: each function a stand-in defines has the same return type and
parameter types (typedefs folded: s32 is int) as every other non-static
prototype and definition of that name in the game and port sources, where
either side is C (C++ names carry their parameter types, so the linker
catches a C++-only mismatch).
"""
import re
from pathlib import Path
from gevr_sources import repo_files

ROOT = Path(__file__).resolve().parents[2]

# the project's own sources (third-party code and the tests' copies left out)
GLOBS = ['src/**/*.c', 'src/**/*.h', 'include/**/*.h',
         'port/**/*.c', 'port/**/*.h', 'port/**/*.cpp', 'port/**/*.hpp', 'port/**/*.m', 'port/**/*.mm']
SKIP = re.compile(r'^port/(tests|external|include/external|vr/imgui|watchos)/|/build/|/_deps/')
# whole folders a build links in place of another's (CMakeLists.txt)
STAND_IN_DIRS = ('port/server/', 'port/flat/', 'port/web/', 'port/pc/')
# an #if block for one of these builds holds stand-ins for the others' code
STAND_IN_MACROS = re.compile(r'\b(GEVR_HEADLESS|GEVR_WEB|__EMSCRIPTEN__)\b')

TYPEDEFS = {
    's8': 'signed char', 'u8': 'unsigned char', 's16': 'short', 'u16': 'unsigned short',
    's32': 'int', 'u32': 'unsigned int', 's64': 'long long', 'u64': 'unsigned long long',
    'f32': 'float', 'f64': 'double', 'int8_t': 'signed char', 'uint8_t': 'unsigned char',
    'int16_t': 'short', 'uint16_t': 'unsigned short', 'int32_t': 'int', 'uint32_t': 'unsigned int',
    'int64_t': 'long long', 'uint64_t': 'unsigned long long', 'unsigned': 'unsigned int',
    'signed': 'int', 'signed int': 'int', 'short int': 'short', 'long long int': 'long long',
    'unsigned short int': 'unsigned short', 'unsigned long long int': 'unsigned long long',
    'char unsigned': 'unsigned char', '_Bool': 'bool', 'GLuint': 'unsigned int', 'GLint': 'int',
    'GLenum': 'unsigned int',
    # the same thing by another name, on purpose: OpenXR's 32-bit result enum,
    # and mpmenu.c's copy of XrVector2f for the game's side (no OpenXR there)
    'XrResult': 'int', 'GevrVec2': 'XrVector2f',
}
QUALIFIERS = re.compile(r'\b(const|volatile|struct|enum|union|register|restrict|__restrict|extern|static|'
                        r'inline|__inline|__forceinline|EMSCRIPTEN_KEEPALIVE|GEVR_EXPORT|JNIEXPORT|JNICALL)\b')
KEYWORDS = {'return', 'else', 'case', 'goto', 'sizeof', 'if', 'while', 'for', 'switch', 'do', 'new',
            'delete', 'throw', 'typedef', 'define', 'defined', 'operator', 'decltype', 'alignof'}
TYPE_WORDS = {'int', 'char', 'long', 'short', 'float', 'double', 'void', 'bool', 'unsigned', 'signed'}
CPP_HEADER = re.compile(r'\bstd::|^\s*(class|namespace|template)\b', re.M)
NAME = re.compile(r'\b([A-Za-z_]\w*)\s*\(')


def strip_code(text):
    """Comments and string contents out, line count kept. A C++ raw string first: its
    contents (a GLSL shader's void main(), gevr_modoptic_render.inc.h) are no C."""
    text = re.sub(r'\bR"([^(\s]{0,16})\((.*?)\)\1"', lambda m: '""' + re.sub(r'[^\n]', '', m.group(2)), text, flags=re.S)
    text = re.sub(r'/\*.*?\*/', lambda m: re.sub(r'[^\n]', ' ', m.group(0)), text, flags=re.S)
    text = re.sub(r'//[^\n]*', '', text)
    text = re.sub(r'"(?:\\.|[^"\\\n])*"', '""', text)
    return re.sub(r"'(?:\\.|[^'\\\n])'", "''", text)


def stand_in_lines(text):
    """The lines inside an #if/#else block whose condition names a stand-in build."""
    marks, stack = [], []
    for line in text.split('\n'):
        s = line.strip()
        if re.match(r'#\s*if', s):
            stack.append(bool(STAND_IN_MACROS.search(s)))
        elif re.match(r'#\s*elif', s) and stack:
            stack[-1] = stack[-1] or bool(STAND_IN_MACROS.search(s))
        elif re.match(r'#\s*endif', s) and stack:
            stack.pop()
        marks.append(any(stack))
    return marks


def norm_type(t):
    t = QUALIFIERS.sub(' ', t)
    t = re.sub(r'\b__attribute__\s*\(\(.*?\)\)', ' ', t)
    t = t.replace('&', ' & ').replace('*', ' * ')
    words = t.split()
    stars = ''.join(w for w in words if w in ('*', '&'))
    base = ' '.join(w for w in words if w not in ('*', '&'))
    return TYPEDEFS.get(base, base) + stars


def norm_param(p):
    p = p.split('=')[0]                       # a C++ default
    if '(' in p:                              # a function pointer: its shape, no name
        return re.sub(r'\s+', '', re.sub(r'\(\s*\*\s*\w*\s*\)', '(*)', QUALIFIERS.sub(' ', p)))
    p = re.sub(r'\[[^\]]*\]', ' * ', p)       # an array parameter is a pointer
    p = QUALIFIERS.sub(' ', p).replace('*', ' * ').replace('&', ' & ')
    words = p.split()
    bare = [w for w in words if w not in ('*', '&')]
    if len(bare) >= 2 and bare[-1] not in TYPE_WORDS:
        words.remove(bare[-1])                # the parameter's name
    return norm_type(' '.join(words))


def split_params(s):
    s = re.sub(r'\s+', ' ', s).strip()
    if s in ('', 'void'):
        return ()
    out, depth, cur = [], 0, ''
    for ch in s:
        if ch == ',' and depth == 0:
            out.append(cur)
            cur = ''
            continue
        depth += ch in '(<'
        depth -= ch in ')>'
        cur += ch
    out.append(cur)
    return tuple(norm_param(x) for x in out)


def prototypes(rel, text):
    """(name, return type, params, is definition, static, line, in a stand-in block) for each
    function prototype or definition at file scope or in an extern block."""
    code = strip_code(text)
    marks = stand_in_lines(code)
    for m in NAME.finditer(code):
        name = m.group(1)
        if name in KEYWORDS or name.isupper():
            continue
        # the parameter list: balanced parentheses, then ; or {
        i, depth = m.end(), 1
        while i < len(code) and depth:
            depth += code[i] == '('
            depth -= code[i] == ')'
            i += 1
        if depth:
            continue
        rest = re.match(r'\s*(?:const\s*)?(?:noexcept\s*)?(?:__attribute__\s*\(\(.*?\)\)\s*)?([;{])', code[i:i + 200])
        if not rest:
            continue
        # the return type: back to the statement's start
        head_start = max(code.rfind(c, 0, m.start()) for c in ';{}\n#')
        line_start = code.rfind('\n', 0, m.start()) + 1
        head = code[max(head_start + 1, line_start):m.start()]
        if head.strip().startswith('#'):
            continue
        head = re.sub(r'extern\s*""', ' ', head)
        if not re.fullmatch(r'[\w\s\*]*', head):
            continue
        words = head.replace('*', ' * ').split()
        bare = [w for w in words if w != '*']
        if not bare or any(w in KEYWORDS for w in bare):
            continue
        if bare == ['static'] or bare == ['extern'] or bare[-1] in ('static', 'extern', 'inline'):
            continue
        params = code[m.end():i - 1]
        if '...' in params:
            continue
        line = code.count('\n', 0, m.start()) + 1
        yield (name, norm_type(head), split_params(params), rest.group(1) == '{',
               bool(re.search(r'\bstatic\b', head)), line, marks[line - 1])


def main():
    found = []
    for g in GLOBS:
        for path in repo_files(g):
            rel = path.relative_to(ROOT).as_posix()
            if SKIP.search(rel):
                continue
            text = path.read_text(encoding='utf-8', errors='replace')
            is_c = path.suffix in ('.c', '.m') or (path.suffix == '.h' and not CPP_HEADER.search(text))
            for name, ret, params, defn, static, line, marked in prototypes(rel, text):
                found.append((name, ret, params, defn, static, f'{rel}:{line}',
                              defn and not static and (marked or rel.startswith(STAND_IN_DIRS)), is_c))
    by_name = {}
    for f in found:
        if not f[4]:
            by_name.setdefault(f[0], []).append(f)
    stand_ins = [f for f in found if f[6]]
    assert len(stand_ins) > 100, f'only {len(stand_ins)} stand-ins found: has the scan broken?'
    assert any(f[0] == 'gevrOnlineFolderDraw' for f in stand_ins), 'gevr_online.c\'s server stubs not seen'

    def show(f):
        return f'{f[1]} {f[0]}({", ".join(f[2])}) at {f[5]}'

    bad = set()
    checked = 0
    for s in stand_ins:
        others = [o for o in by_name.get(s[0], []) if o[5] != s[5]]
        checked += any(s[7] or o[7] for o in others)
        for o in others:
            # C++ to C++ is the compiler's: a C++ name carries its parameters (and
            # pc_*.cpp's file-local helpers share names); C's carries nothing
            if not (s[7] or o[7]):
                continue
            if (o[1], o[2]) != (s[1], s[2]):
                bad.add(f'{s[0]}: the stand-in {show(s)}\n    differs from {show(o)}')
    assert not bad, '\n'.join(sorted(bad))
    print(f'PASS: {len(stand_ins)} stand-in functions, {checked} with another prototype, all the same signature')


if __name__ == '__main__':
    main()

"""The texture-pack reader (port/src/ext_tex.c), compiled as written, on a pack folder as an install leaves it:
its .gevr-pack marker (reports #53, #54: every Android phone with a pack crashed at start), a .nomedia, a readme,
pictures past their tables, a folder named f... that is no font, and a model with 40 pictures. The checks are in
port/tests/ext_tex_native.c; AddressSanitizer runs with it where the compiler has it."""
from pathlib import Path
import shutil, subprocess, sys, tempfile

root = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(Path(__file__).resolve().parent))
import gevr_testcc

compiler = shutil.which('gcc') or shutil.which('cc') or shutil.which('clang')
if compiler is None:
    raise SystemExit('SKIP: no C compiler')

# the game's headers ext_tex.c includes, as the few names it uses (the calls are in ext_tex_native.c)
STUBS = {
    'system.h': '#pragma once\n#include <PR/ultratypes.h>\nenum { LOG_INFO, LOG_NOTE, LOG_WARNING, LOG_ERROR };\n'
                'void sysLogPrintf(s32 level, const char *fmt, ...);\nvoid *sysMemAlloc(const u32 size);\n'
                'void *sysMemRealloc(void *ptr, const u32 newSize);\nvoid sysMemFree(void *ptr);\n',
    'fs.h': '#pragma once\n#include <PR/ultratypes.h>\n#define FS_MAXPATH 1024\nconst char *fsFullPath(const char *relPath);\n'
            's32 fsCreateDir(const char *path);\n',
    'romdata.h': '#pragma once\n#include <PR/ultratypes.h>\ns32 romdataFileGetNumForName(const char *name);\n'
                 'const char *romdataFileGetName(s32 fileNum);\n',
    'gevr_bean.h': '#pragma once\nint gevrBeanIsEnabled(void);\n',
    'video.h': '#pragma once\n',
    'menuimage.h': '#pragma once\n',
    'gbi_extension.h': '#pragma once\n',
    'PR/gbi.h': '#pragma once\n',
}


def pack(save):
    """texture-packs/hd as an install leaves it, with what the reader must leave out"""
    hd = save / 'texture-packs' / 'hd'
    (hd / 'fonthandelgothicsm' / 'outlines').mkdir(parents=True)
    (hd / 'fnotafont').mkdir()
    (hd / 'PtestZ').mkdir()
    (hd / 'PnotaromfileZ').mkdir()
    (hd / '.gevr-pack').write_text('2025.12.30\n')   # ModManager.java / pc_mods.cpp MARKER
    for name in ('.nomedia', 'readme.txt', '0a3b.png', '0A3C.jpeg', '0a3d.webp2', '2000.png',
                 'fonthandelgothicsm/10.png', 'fonthandelgothicsm/ff.png', 'fonthandelgothicsm/.gevr-pack',
                 'fonthandelgothicsm/outlines/11.png', 'fnotafont/01.png', 'PnotaromfileZ/00000.png'):
        (hd / name).write_bytes(b'')
    for i in range(40):
        (hd / 'PtestZ' / f'{i:05x}.png').write_bytes(b'')
    (hd / 'PtestZ' / '.gevr-pack').write_bytes(b'')


with tempfile.TemporaryDirectory(prefix='gevr-ext-tex-') as tmp:
    tmp = Path(tmp)
    for name, text in STUBS.items():
        (tmp / 'stubs' / name).parent.mkdir(parents=True, exist_ok=True)
        (tmp / 'stubs' / name).write_text(text)
    save = tmp / 'save'
    pack(save)
    exe = tmp / 'ext_tex.exe'
    flags = gevr_testcc.sanitize('-fsanitize=address,undefined', '-fno-sanitize-recover=all', cc=compiler)
    subprocess.run([compiler, '-std=gnu11', '-g', '-Wall', '-Wno-unused-function', '-Wno-unused-variable',
                    '-Wno-unused-but-set-variable', '-D_LANGUAGE_C', '-DVERSION=2', '-DVERSION_US=1', *flags,
                    '-I' + str(tmp / 'stubs'), '-I' + str(root / 'port/include'), '-I' + str(root / 'include'),
                    str(root / 'port/tests/ext_tex_native.c'), '-o', str(exe), '-lpthread', '-lm'], check=True)
    print('AddressSanitizer: ' + ('on' if flags else 'not in this compiler'))
    subprocess.run([str(exe), str(save)], check=True)

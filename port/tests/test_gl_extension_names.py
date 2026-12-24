"""A GL extension counts only by its full name, the one the shaders ask for.

Every two-view shader starts "#extension GL_OVR_multiview2 : require". The PC's check
(gfx_opengl_init_multiview) took strstr(list, "GL_OVR_multiview") as support, and the
GLES one accepted GL_OVR_multiview alone: a GPU listing only the shorter name got real
multiview, its first shader failed ("'GL_OVR_multiview2' is not supported", a fatal on
0.5.24), and what compiled drew into incomplete framebuffers (reports #58-#61,
2026-12-06). Such a GL now gets the one-pass-per-eye emulation.

  a. the production check, given each extension list, takes real multiview only when
     GL_OVR_multiview2 itself is listed
  b. every "#extension GL_OVR_multiview... : require" in port/ names GL_OVR_multiview2
  c. the class: no strstr over an extension list looks for a name that is the start of
     another GL name the code uses (it would match the longer one); the guard catches
     the old check
  d. every file with a two-view shader includes the emulation (gevr_mv_emu.h), so on such a
     GL its shaders and draws run per eye: vr_mr.cpp's Diorama shader did not (report
     f9350c94, 2026-12-07, a PC VR GPU without GL_OVR_multiview2)
"""
from pathlib import Path
from gevr_sources import repo_files
import re
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SOURCES = (".c", ".cc", ".cpp", ".h", ".hpp", ".mm", ".m")


def text(path):
    return path.read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


def port_files():
    for path in repo_files("port/**/*"):
        rel = path.relative_to(ROOT).as_posix()
        if path.suffix in SOURCES and not rel.startswith(("port/external/", "port/tests/")):
            yield rel, text(path)


def check_block():
    src = text(ROOT / "port/fast3d/gfx_opengl.cpp")
    m = re.search(r"void gfx_opengl_init_multiview\(\) \{.*?\n    bool found = false;\n(.*?)\n\n", src, re.S)
    assert m, "gfx_opengl_init_multiview's extension check"
    return "    bool found = false;\n" + m.group(1) + "\n"


def run_check():
    block = check_block()
    fixture = r"""
#include <cstdio>
#include <cstring>
typedef int GLint;
typedef unsigned int GLenum;
typedef unsigned char GLubyte;
#define GL_EXTENSIONS 0x1F03
#define GL_NUM_EXTENSIONS 0x821D
static bool gl_es;
static const char **s_list;
static int s_count;
static void glGetIntegerv(GLenum, GLint *v) { *v = s_count; }
static const GLubyte *glGetStringi(GLenum, GLint i) { return (const GLubyte *)s_list[i]; }
static const GLubyte *glGetString(GLenum) {   /* desktop GL's one string, if the check reads it */
    static char all[512]; all[0] = 0;
    for (int i = 0; i < s_count; i++) { if (i) strcat(all, " "); strcat(all, s_list[i]); }
    return (const GLubyte *)all;
}
static bool check() {
/* BLOCK */
    return found;
}
int main() {
    const char *only1[] = { "GL_ARB_texture_barrier", "GL_OVR_multiview", "GL_KHR_debug" };
    const char *both[] = { "GL_OVR_multiview", "GL_OVR_multiview2" };
    const char *only2[] = { "GL_OVR_multiview2" };
    const char *none[] = { "GL_ARB_texture_barrier" };
    struct { const char **l; int n; bool want; const char *what; } cases[] = {
        { only1, 3, false, "GL_OVR_multiview alone" },
        { both, 2, true, "both names" },
        { only2, 1, true, "GL_OVR_multiview2 alone" },
        { none, 1, false, "neither" },
    };
    int bad = 0;
    for (int es = 0; es < 2; es++) {
        gl_es = es;
        for (auto &c : cases) {
            s_list = c.l; s_count = c.n;
            bool got = check();
            printf("  %s, %s: %s\n", es ? "GLES" : "desktop GL", c.what, got ? "real multiview" : "emulated");
            bad += got != c.want;
        }
    }
    return bad;
}
""".replace("/* BLOCK */", block)
    cxx = shutil.which("g++") or shutil.which("clang++") or "c++"
    with tempfile.TemporaryDirectory(prefix="gl-ext-names-") as directory:
        out = Path(directory)
        (out / "fixture.cpp").write_text(fixture, encoding="utf-8")
        subprocess.run([cxx, "-std=c++17", "-O1", str(out / "fixture.cpp"), "-o", str(out / "fixture.exe")], check=True)
        r = subprocess.run([str(out / "fixture.exe")], capture_output=True, text=True)
        print(r.stdout, end="")
        assert r.returncode == 0, "the multiview check takes a list without GL_OVR_multiview2 as support"
    print("a. real multiview only where GL_OVR_multiview2 itself is listed (desktop GL and GLES)")


def check_shaders():
    found = []
    for rel, src in port_files():
        for m in re.finditer(r"#extension\s+(GL_OVR_multiview\w*)\s*:\s*require", src):
            if m.group(1) != "GL_OVR_multiview2":
                found.append(f"{rel}:{src.count(chr(10), 0, m.start()) + 1}: {m.group(1)}")
    assert not found, "shaders asking for another multiview name than the check's:\n  " + "\n  ".join(found)
    print("b. every multiview shader asks for GL_OVR_multiview2")


def prefix_searches(sources, names):
    """strstr(<anything>, "GL_X") where GL_X is the start of another GL name in names"""
    found = []
    for rel, src in sources:
        for m in re.finditer(r'strstr\s*\([^;]*?"(GL_[A-Za-z0-9_]+)"', src):
            name = m.group(1)
            longer = sorted(n for n in names if n != name and n.startswith(name))
            if longer:
                found.append(f"{rel}:{src.count(chr(10), 0, m.start()) + 1}: strstr \"{name}\" also matches {longer[0]}")
    return found


def check_class():
    sources = list(port_files())
    names = set()
    for _, src in sources:
        names.update(re.findall(r"\bGL_[A-Z0-9]+_[A-Za-z0-9_]+", src))
    found = prefix_searches(sources, names)
    assert not found, "extension searches that match a longer name:\n  " + "\n  ".join(found)
    # the guard itself: the old desktop check is caught, an exact name is not
    old = 'const char* e = (const char*)glGetString(GL_EXTENSIONS);\n    found = e && strstr(e, "GL_OVR_multiview");'
    assert prefix_searches([("x", old)], {"GL_OVR_multiview", "GL_OVR_multiview2"})
    assert not prefix_searches([("x", 'strstr(ext, "GL_EXT_sRGB_write_control")')],
                               {"GL_EXT_sRGB_write_control", "GL_OVR_multiview2"})
    print("c. no extension search in port/ matches a longer extension's name")


def check_emulated():
    files = list(port_files())

    def emulated(rel, src):
        """the file includes the emulation, or is #included (gevr_modoptic_render.inc.h)
        into a file after that file's own include of it: its calls go through it too"""
        if "gevr_mv_emu.h" in src:
            return True
        name = rel.rsplit("/", 1)[-1]
        for _, other in files:
            at = other.find(f'#include "{name}"')
            emu = other.find('#include "gevr_mv_emu.h"')
            if at >= 0 and 0 <= emu < at:
                return True
        return False

    missing = [rel for rel, src in files
               if re.search(r"#extension\s+GL_OVR_multiview2\s*:\s*require", src) and not emulated(rel, src)
               and not rel.startswith("port/fast3d/gevr_mv_emu")]
    assert not missing, "two-view shaders outside the emulation:\n  " + "\n  ".join(missing)
    print("d. every file with a two-view shader goes through the multiview emulation")


def main():
    run_check()
    check_shaders()
    check_class()
    check_emulated()


if __name__ == "__main__":
    main()

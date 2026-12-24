"""A thread is handed copies, never a pointer into the caller's memory.

std::thread and std::async keep each argument as it is given and convert it to the
function's parameter type on the new thread. A char pointer given for a std::string
parameter is read only when that thread runs: by then the caller may have returned and
its string be gone. gevr_texpack.cpp's start was handed gevrTexpackStartEarly's local
std::string's c_str(): on a loaded machine the indexer read the freed buffer, indexed
"", and the HD pack that fills Bean's gaps never came on (test_death_texture_memory
beside test_coop_playtest, 2026-12-04; a busy Quest the same).

  a. the production start(), given a string freed as soon as it returns, indexes that
     string, 300 times out of 300
  b. the class: no thread or async call in port/ is handed a char pointer (a string
     literal, a .c_str(), a ?: of them or a char * variable), as an argument or in a
     lambda's capture; a std::string(...) made on the caller's side is the fix
"""
from pathlib import Path
from gevr_sources import repo_files
import re
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SKIP_DIRS = ("port/external/",)


def text(path):
    return path.read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


def call_args(source, open_paren):
    """the top-level arguments of the call whose ( is at open_paren, and where it ends"""
    depth, args, start, i = 0, [], open_paren + 1, open_paren
    quote = None
    while i < len(source):
        c = source[i]
        if quote:
            if c == "\\":
                i += 1
            elif c == quote:
                quote = None
        elif c in "\"'":
            quote = c
        elif c in "([{":
            depth += 1
        elif c in ")]}":
            depth -= 1
            if depth == 0:
                args.append(source[start:i].strip())
                return args, i
        elif c == "," and depth == 1:
            args.append(source[start:i].strip())
            start = i + 1
        i += 1
    return args, i


def char_pointer(expr, before):
    """an argument that is (or may be) a char pointer: a literal, a .c_str(), or a name
    the code before declares as char *"""
    if expr.startswith("std::string(") or expr.startswith("std::string{"):
        return False
    if re.search(r'"|\.c_str\(\)|\.data\(\)', expr):
        return True
    for name in re.findall(r"[A-Za-z_]\w*", expr):
        if re.search(r"\bchar\s*\*\s*(const\s+)?" + re.escape(name) + r"\b", before):
            return True
    return False


def offenders(path, source):
    found = []
    for m in re.finditer(r"std::(thread|async)\s*\(", source):
        args, _ = call_args(source, m.end() - 1)
        if m.group(1) == "async" and args and args[0].startswith("std::launch"):
            args = args[1:]
        before = source[max(0, m.start() - 4000):m.start()]
        line = source.count("\n", 0, m.start()) + 1
        if args and args[0].startswith("["):   # a lambda: what it captures by copy
            captures = args[0][1:args[0].index("]")]
            for cap in (c.strip() for c in captures.split(",")):
                if cap and not cap.startswith("&") and cap not in ("=", "this") and "=" not in cap \
                        and char_pointer(cap, before):
                    found.append(f"{path}:{line}: the lambda captures char pointer {cap}")
            continue
        for a in args[1:]:
            if char_pointer(a, before):
                found.append(f"{path}:{line}: hands the thread char pointer {a}")
    return found


def check_class():
    found = []
    for path in repo_files("port/**/*"):
        rel = path.relative_to(ROOT).as_posix()
        if path.suffix not in (".cpp", ".cc", ".mm", ".h", ".hpp") or rel.startswith(SKIP_DIRS) \
                or rel.startswith("port/tests/"):
            continue
        found += offenders(rel, text(path))
    assert not found, "threads handed char pointers:\n  " + "\n  ".join(found)
    # the guard itself: the old texpack start and a lambda capturing a char * are caught,
    # the fixed start and a std::string capture are not
    assert offenders("x", 'void start(const char *dir, const char *beanDir) {\n'
                          '    std::thread(worker, dir ? dir : "", beanDir ? beanDir : "").detach();')
    assert offenders("x", 'void f(const char *name) {\n    std::thread([name] { use(name); }).detach();')
    assert offenders("x", 'void f(std::string s) {\n    auto r = std::async(std::launch::async, g, s.c_str());')
    assert not offenders("x", 'void start(const char *dir, const char *beanDir) {\n'
                              '    std::thread(worker, std::string(dir ? dir : ""), std::string(beanDir ? beanDir : "")).detach();')
    assert not offenders("x", 'void f(const std::string &dir) {\n    std::thread([dir] { use(dir); }).detach();')
    print("b. no thread or async call in port/ is handed a char pointer")


def run_start():
    pack = text(ROOT / "port/fast3d/gevr_texpack.cpp")
    m = re.search(r"void start\(const char \*dir, const char \*beanDir, const char \*modDir\) \{.*?\n\}\n", pack, re.S)
    assert m, "gevr_texpack.cpp start()"
    fixture = r"""
#include <atomic>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>

static std::atomic<bool> s_started{false};
static std::mutex mu;
static std::string seen;
static std::atomic<int> runs{0};

/* gevr_texpack.cpp's worker, its signature: what it was handed (a mod campaign's textures third) */
static void worker(std::string dir, std::string beanDir, std::string modDir) {
    std::lock_guard<std::mutex> lk(mu);
    seen = dir + "|" + beanDir + "|" + modDir;
    runs++;
}

/* START */

int main() {
    int wrong = 0;
    for (int i = 0; i < 300; i++) {
        s_started = false;
        const int before = runs;
        {
            /* gevrTexpackStartEarly: a local string, gone once start returns */
            std::string *normal = new std::string("C:/Users/x/AppData/Local/Temp/run/texture-packs/ge007-hd");
            start(normal->c_str(), nullptr, nullptr);
            memset(&(*normal)[0], 'X', normal->size());
            delete normal;
        }
        while (runs == before) std::this_thread::sleep_for(std::chrono::microseconds(50));
        std::lock_guard<std::mutex> lk(mu);
        wrong += seen != "C:/Users/x/AppData/Local/Temp/run/texture-packs/ge007-hd||";
    }
    printf("a. start() handed a string freed on return: %d of 300 indexed the wrong folder\n", wrong);
    return wrong != 0;
}
""".replace("/* START */", m.group(0))
    cxx = shutil.which("g++") or shutil.which("clang++") or "c++"
    with tempfile.TemporaryDirectory(prefix="thread-args-") as directory:
        out = Path(directory)
        (out / "fixture.cpp").write_text(fixture, encoding="utf-8")
        subprocess.run([cxx, "-std=c++17", "-O1", "-pthread", str(out / "fixture.cpp"), "-o", str(out / "fixture.exe")],
                       check=True)
        subprocess.run([str(out / "fixture.exe")], check=True)


def main():
    run_start()
    check_class()


if __name__ == "__main__":
    main()

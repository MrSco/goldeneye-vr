"""Browser crossplay over WebRTC: net_ice.cpp against a browser-like libdatachannel
peer, the game hosting and the game joining (net_ice_webrtc_native.cpp).

Needs a PC build with WebRTC (tools/build_pc.py; GEVR_BROWSER_CROSSPLAY is on by default): the
test compiles with net_ice.cpp's own command from that build and links its libraries.
The build folder: GEVR_PC_BUILD, else tools/build_pc.py's default, else build/pc-*.
"""
import glob
import json
import os
import shlex
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def build_dirs():
    given = os.environ.get("GEVR_PC_BUILD")
    if given:
        yield Path(given)
    sys.path.insert(0, str(ROOT / "tools"))
    try:
        import build_pc  # noqa: E402
        yield Path(build_pc.default_build_dir())
    except Exception:
        pass
    for d in sorted(glob.glob(str(ROOT / "build" / "pc-*")), key=os.path.getmtime, reverse=True):
        yield Path(d)


def cache_value(build, key):
    for line in (build / "CMakeCache.txt").read_text(encoding="utf-8", errors="replace").splitlines():
        if line.startswith(key + ":"):
            return line.split("=", 1)[1]
    return ""


def find_build():
    for d in build_dirs():
        if (d / "CMakeCache.txt").exists() and cache_value(d, "GEVR_BROWSER_CROSSPLAY") == "ON" \
                and list(d.glob("_deps/libdatachannel-build/*datachannel-static*")):
            return d
    return None


def main():
    build = find_build()
    if build is None:
        print("SKIP: no PC build with WebRTC (python tools/build_pc.py)")
        return 0
    ninja = cache_value(build, "CMAKE_MAKE_PROGRAM") or "ninja"
    compdb = json.loads(subprocess.run([ninja, "-C", str(build), "-t", "compdb"], capture_output=True,
                                       text=True, check=True).stdout)
    entry = next(e for e in compdb if e["file"].replace("\\", "/").endswith("port/src/net/net_ice.cpp"))
    if "arguments" in entry:
        args = entry["arguments"]
    else:   # Windows paths keep their backslashes: split without POSIX escapes, then unquote
        args = [a[1:-1] if len(a) > 1 and a[0] == a[-1] == '"' else a
                for a in shlex.split(entry["command"], posix=(os.name != "nt"))]
    cxx = args[0]
    out = Path(tempfile.mkdtemp(prefix="gevr-ice-"))
    obj, exe = out / "test.o", out / ("net_ice_webrtc" + (".exe" if os.name == "nt" else ""))
    compile_args, skip = [], False
    for a in args[1:]:
        if skip:
            skip = False
            continue
        if a in ("-o", "-MF", "-MT", "-MQ", "-c"):
            skip = True
            continue
        if a in ("-MD", "-MMD"):
            continue
        compile_args.append(a)
    test_src = ROOT / "port" / "tests" / "net_ice_webrtc_native.cpp"
    tools = Path(cxx).parent   # the toolchain's runtime DLLs; an Arm-hosted one keeps x64's apart
    env = dict(os.environ)
    env["PATH"] = os.pathsep.join([str(tools.parent / "x86_64-w64-mingw32" / "bin"), str(tools), env.get("PATH", "")])
    env["ASAN_OPTIONS"] = "detect_leaks=0"   # libdatachannel's threads outlive main (std::_Exit)
    asan = ["-fsanitize=address", "-fno-omit-frame-pointer"]   # a callback on a freed peer aborts the run
    if os.name == "nt":
        # AddressSanitizer stops in its own start under Windows on Arm's x64 translation
        # (asan_malloc_win.cpp's CHECK, 2026-12-24): if an empty program can't run with it, the
        # test runs without; the Linux run has it always
        empty, probe = out / "empty.cpp", out / "empty.exe"
        empty.write_text("int main() { return 0; }\n")
        target = [a for a in compile_args if a.startswith("--target=")]
        if subprocess.run([cxx, *target, *asan, str(empty), "-o", str(probe)], capture_output=True).returncode == 0 \
                and subprocess.run([str(probe)], capture_output=True, env=env).returncode != 0:
            print("AddressSanitizer does not start on this Windows: run without it")
            asan = []
    r = subprocess.run([cxx] + compile_args + asan + ["-I" + str(ROOT / "port" / "src" / "net"), "-c", str(test_src), "-o", str(obj)],
                       cwd=entry.get("directory", str(build)), capture_output=True, text=True)
    if r.returncode:
        print(r.stdout + r.stderr)
        print("FAIL: compile")
        return 1
    libs = []
    for pattern in ("_deps/libdatachannel-build/*datachannel-static.a", "_deps/libdatachannel-build/deps/usrsctp/usrsctplib/*usrsctp.a",
                    "_deps/mbedtls-build/library/*mbedtls.a", "_deps/mbedtls-build/library/*mbedx509.a",
                    "_deps/mbedtls-build/library/*mbedcrypto.a", "port/external/libjuice/*juice-static.a"):
        found = list(build.glob(pattern))
        if not found:
            print("FAIL: no " + pattern)
            return 1
        libs.append(str(found[0]))
    system = ["-lws2_32", "-lwinmm", "-lbcrypt", "-liphlpapi", "-lpthread"] if os.name == "nt" else ["-lpthread"]
    r = subprocess.run([cxx, str(obj)] + asan + libs + system + ["-o", str(exe)], capture_output=True, text=True)
    if r.returncode:
        print(r.stdout + r.stderr)
        print("FAIL: link")
        return 1
    r = subprocess.run([str(exe)], capture_output=True, text=True, env=env, timeout=180)
    print(r.stdout.strip() + r.stderr.strip())
    if r.returncode:
        print(f"FAIL: exit {r.returncode & 0xffffffff:#x}")   # 0xc0000135: a DLL of its is missing
    return r.returncode


if __name__ == "__main__":
    sys.exit(main())

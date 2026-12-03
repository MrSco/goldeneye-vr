"""Native tests for dynamic lights (issue #386)."""
from pathlib import Path
import shutil, subprocess, tempfile

root = Path(__file__).resolve().parents[2]
with tempfile.TemporaryDirectory(prefix='gevr-dlight-') as temp:
    exe = Path(temp) / 'dlight_native.exe'
    cc = shutil.which('gcc') or 'gcc'
    subprocess.run(
        [
            cc, '-std=gnu11', '-O2', '-Wall', '-Wextra', '-Werror=implicit-function-declaration',
            '-Iport/include',
            'port/src/gevr_dlight.c',
            'port/tests/dlight_native.c',
            '-lm', '-o', str(exe),
        ],
        cwd=root,
        check=True,
    )
    subprocess.run([str(exe)], cwd=root, check=True)

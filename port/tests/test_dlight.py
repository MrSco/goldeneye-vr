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

# #404: which held items light when they fire (src/game/gevr_dlights.c itself;
# the detonator glowed on the watch like a muzzle)
import sys
sys.path.insert(0, str(root / 'port/tests'))
from gevr_testcc import unused_stubs
with tempfile.TemporaryDirectory(prefix='gevr-dlight-items-') as temp:
    exe = Path(temp) / 'dlight_items_native.exe'
    args = [shutil.which('gcc') or 'gcc', '-std=gnu11', '-O2', '-fms-extensions',
            '-ffunction-sections', '-fdata-sections', '-Werror=implicit-function-declaration']
    args += ['-D' + flag for flag in ('GEVR=1', 'PLATFORM_64BIT=1', '_LANGUAGE_C=1',
                                     'VERSION=2', 'VERSION_US=1', 'LANG_US=1')]
    args += ['-I' + str(root / p) for p in ('.', 'port/include', 'include', 'src', 'src/game', 'port/src')]
    args += [str(root / p) for p in ('port/tests/dlight_items_native.c', 'src/game/gevr_dlights.c',
                                    'port/src/gevr_dlight.c')]
    # the views' and rooms' code, never run here
    args += unused_stubs(temp, functions=('bondviewGetCurrentPlayersPosition', 'camGetWorldToScreenMtxf',
                                          'explosionFeedDynamicLights', 'get_cur_playernum', 'getTileRoom',
                                          'currentPlayerGetViewToWorldMtxf', 'mtx4TransformVecInPlace',
                                          'netIsActive', 'netGetLocalSlot', 'gevrNetSlotIsLocalHuman'),
                         data=('g_viProjectionMatrixF', 'D_800364CC', 'room_data_float1', 'g_gevrExtraPass',
                               'g_BgPortals', 'g_CurrentPlayer', 'g_playerPointers'))
    result = subprocess.run(args + ['-Wl,--gc-sections', '-lm', '-o', str(exe)], capture_output=True, text=True)
    if result.returncode:
        raise RuntimeError(result.stderr)
    subprocess.run([str(exe)], cwd=root, check=True, timeout=30)

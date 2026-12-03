"""16/32-player feasibility: the Quest hosts deathmatch with N-1 bots, Bean, 90 Hz, Stereo VR.
usage: python bench32.py N [stage]   -> writes bench-N.txt (VrApi lines + game bot lines)"""
import os, re, subprocess, sys, time
HERE = os.path.dirname(os.path.abspath(__file__))
FILES = '/sdcard/Android/data/com.gevr.port/files'
env = dict(os.environ, MSYS_NO_PATHCONV='1')
N = int(sys.argv[1]); STAGE = sys.argv[2] if len(sys.argv) > 2 else '31'

def drive(*a):
    return subprocess.run([sys.executable, os.path.join(HERE, 'drive.py'), *a], capture_output=True, text=True, env=env).stdout.strip()
def adb(*a, timeout=120):
    r = subprocess.run(['adb', *a], capture_output=True, text=True, encoding='utf-8', errors='replace', env=env, timeout=timeout)
    return r.stdout + r.stderr

drive('stop')
drive('ini', 'PlayMode=1', 'MixedReality=0', 'DisplayHz=90', 'XblaVisualsMode=1', 'MpStage=' + STAGE,
      f'MpMaxPlayers={N}', 'MpBotMode=2', f'MpBotCount={N - 1}', 'MpLobby=0', 'MpWarmup=0', 'MpLength=0',
      'MpAllowSpectators=0', 'MpVisibility=1', 'ShowStats=0', 'MrWindowThirdPerson=0')
drive('launch')
time.sleep(12)
drive('cheat', 'invincible')   # (read in a level; harmless before)
# host: the launcher's Host button, straight into the match
local = os.path.join(HERE, '_net.txt'); open(local, 'wb').write(b'host deathmatch\n')
adb('push', local.replace('\\', '/'), f'{FILES}/gevr_net.txt'); adb('shell', 'chmod', '666', f'{FILES}/gevr_net.txt')
t0 = time.time()
while time.time() - t0 < 90:
    out = adb('logcat', '-d', '-s', 'GoldenEye:*', timeout=60)
    if re.search(r'stereo: on', out):
        break
    time.sleep(3)
print('in level after', int(time.time() - t0), 's', flush=True)
time.sleep(15)              # bots spread out, textures settle
drive('cheat', 'invincible')
open(os.path.join(HERE, f'setup-{N}.txt'),'w',encoding='utf-8').write(adb('logcat','-d',timeout=120))
adb('logcat', '-c')
time.sleep(35)              # standing still
drive('input', '0', '2100', '60')   # then slow full turns (60 = about 0.6 of a turn a second? 190 frames at 100 = 360)
time.sleep(35)
log = adb('logcat', '-d', timeout=120)
keep = [l for l in log.splitlines() if 'VrApi   : FPS=' in l or 'bots:' in l or 'Match launched' in l
        or 'FATAL' in l or 'F DEBUG' in l or ' E GoldenEye' in l or 'players' in l.lower() and 'GoldenEye' in l or 'dyn: stage' in l or 'xr-work:' in l or 'xr-timing:' in l]
open(os.path.join(HERE, f'bench-{N}.txt'), 'w', encoding='utf-8').write('\n'.join(keep) + '\n')
fps = [l for l in keep if 'FPS=' in l]
def stat(key):
    vals = [float(m.group(1)) for l in fps for m in [re.search(key + r'=([\d.]+)', l)] if m]
    return (min(vals), sum(vals) / len(vals), max(vals)) if vals else None
low = [l for l in fps if (m := re.search(r'FPS=(\d+)', l)) and int(m.group(1)) < 89]
peaks = [l for l in log.splitlines() if 'dyn: stage' in l and 'peak' in l]
print('seconds under 89 fps:', len(low), 'of', len(fps), '| last dyn peak:', peaks[-1].split('GoldenEye: ')[-1] if peaks else '-')
print(f'N={N} lines={len(fps)} FPS={stat("FPS")} App={stat("App")} CPU&GPU={stat("CPU&GPU")} GPU%={stat("GPU%")} CPU%={stat("CPU%")} Stale={stat("Stale")}')
pid = adb('shell', 'pidof', 'com.gevr.port').strip()
print('alive' if pid else 'NOT RUNNING (crash?)', pid)

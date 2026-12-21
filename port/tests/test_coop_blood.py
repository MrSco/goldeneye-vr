"""Host and guest both see each accepted wound, whoever shot the guard."""
# gevr_run_tests: only on windows (gevr_coop_playtest reads the hidden windows' titles)
# gevr_run_tests: hosts on the game's port
import os
from pathlib import Path
import subprocess
import sys

if __name__ == '__main__':
    tool = Path(__file__).resolve().parents[2] / 'tools/gevr_coop_playtest.py'
    subprocess.run([sys.executable, str(tool), os.environ['GEVR_PC_EXE_DIR'], '--scenario', 'blood',
                    '--ini', 'BloodPatch=1', '--ini', 'Ragdolls=1'], check=True)

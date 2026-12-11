"""Every gun lies on the floor as one model, in every Deathmatch weapon set (#404).

The US ROM's Remote Mines and Timed Mines sets put the AR33 down as the KF7
(PROP_CHRKALASH), which the JP/PAL revision fixed. The custom sets and the
loadouts take a gun's model from the first preset that has it
(mp_weapon.c mpPresetEntryForItem), so one stray entry showed the wrong gun
in every mode. This preprocesses mp_weapon.c as the game builds it and
checks each item names a single floor model across all the presets.
"""
from pathlib import Path
import re
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[2]
args = [shutil.which("gcc") or "gcc", "-E", "-P"]
args += ["-D" + flag for flag in ("GEVR=1", "BUGFIX_R0=1", "PLATFORM_64BIT=1", "_LANGUAGE_C=1",
                                 "VERSION=2", "VERSION_US=1", "LANG_US=1")]
args += ["-I" + str(ROOT / p) for p in (".", "port/include", "include", "src", "src/game", "port/src", "port/src/net")]
source = subprocess.run(args + [str(ROOT / "src/game/mp_weapon.c")], check=True,
                        capture_output=True, text=True).stdout

entries = re.findall(r"\{\s*\(s32\)\((ITEM_\w+)\),\s*\(s32\)\((PROP_\w+)\)", source)
assert len(entries) >= 8 * 10, f"only {len(entries)} preset entries found: the table format changed"
models = {}
for item, prop in entries:
    models.setdefault(item, set()).add(prop)
mixed = {item: sorted(props) for item, props in models.items() if len(props) > 1}
assert not mixed, f"a gun lies on the floor as different models in different sets: {mixed}"
assert models["ITEM_M16"] == {"PROP_CHRM16"}, models["ITEM_M16"]
print(f"PASS: {len(entries)} preset entries, {len(models)} items, each with one floor model (the AR33 as itself)")

# 16 and 32 players: the 2026-11-30 test (shelved)

The owner asked whether 16 or 32 players are feasible without a dedicated server, at
Bean 90 Hz. The answer was 16 in deathmatch yes, 32 no. The decision for now: keep 8
(deathmatch) and 4 (co-op, Horde). This page keeps the findings for later.

## How it was run

- [32-players.patch](32-players.patch) is the experiment. Apply it on top of the 0.5.34
  batch. It was never committed. It:
  - raises `GEVR_MAX_PLAYERS` and `MAX_PLAYER_COUNT` to 32;
  - widens dyn.c's tables and sizes its aux buffer by players squared;
  - adds a chr slot per player past 8;
  - doubles the game heap to 32 MB;
  - sets `NET_SPATIAL_SFX_FIRST` to 32;
  - raises the MpMaxPlayers and MpBotCount clamps;
  - turns on the `gevr_net.txt` host hook on Android, at its absolute path.
- [32-players-bench.py](32-players-bench.py) is the driver. It needs the session's
  drive.py: install, ini, launch, input, cheat, log.
  - It writes the ini: Stereo VR, DisplayHz=90, Bean, Complex, N-1 bots (Fixed),
    no lobby or warmup, private lobby.
  - It hosts deathmatch through the hook, waits 15 s, then logs VrApi for 35 s
    standing still and 35 s turning.
  - The Quest 3 was plugged in.

## Results

| Players | Average fps | Lowest fps | GPU busy | Game work between frames (avg / worst) |
|---|---|---|---|---|
| 8 | 90 | 86 | 86% | 3.2 / 6.7 ms |
| 16 | 90 | 88-89 | 89% (to 95) | 6.2 / 11 ms |
| 24 | 84 | 77 | 80% | - |
| 32 | 67-71 | 56 | 70-78% | 9.7 / 22 ms |

The 90 Hz budget is 11.1 ms. Past 16, the game's CPU work runs it over. Every peer runs
a whole player for every slot, and each player's view pass handles every other body.

## Limits a 32-slot build hits

- **The aux buffer.** dyn's per-frame matrices grow with players squared: 351 KB at 16,
  783 KB at 24, 1.39 MB at 32.
- **The heap.** The 16 MB game heap runs out at 32 in `init_player_BONDdata_stats`.
- **Chr slots.** A stage without guards gets 10 (`alloc_init_GUARDdata_entries`).
- **Voice.** The binaural slots stop at 8 (net_voice.c static assert).
- **Object owners.** The bits reach 8 (`RUNTIME_OWNER`, bondconstants.h), so 32 needs 5 bits.
- **Spawns.** Complex has 7 start pads and 7 ammo spots for spawns.
- **Mode caps.** Co-op and Horde are `NET_COOP_MAX_PLAYERS` 4.
- **Screens.** The pause roster shows 8 rows.

## Network (worked out from the code, not measured)

The host relays each `NET_MSG_PLAYER_STATE` (253 bytes) every tick to every other peer.
At 60 Hz the host's upload is:

| Players | Host upload |
|---|---|
| 8 | about 6 Mbit/s |
| 16 | about 28 Mbit/s |
| 32 | about 120 Mbit/s |

## If this comes back

- **16 in deathmatch** needs:
  - the limits above widened;
  - spawn points;
  - leaner updates for far players, or no relaying through one host;
  - the roster and scoreboard screens resized.
- **32** needs the dedicated server, with remote players drawn from their sent state
  instead of simulated as full players.

## Traps

- The host hook hosts with the player's MpVisibility. It listed a public lobby until the
  test set MpVisibility=1.
- Settings sync stamps test values. Restore the ini, then launch once.

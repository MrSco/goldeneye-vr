# Mod API v1: pack compatibility

Use this as a **standalone** `scripts/main.lua` on the candidate build. It checks
the v1 baseline below, not a particular pack's behaviour. It registers empty
handlers, so don't ship the probe in a mod. `port/tests/test_modapi.py` runs
this example against the production Lua bindings. See [the spec](mod-system.md#where-each-hook-sits)
for arguments, return values, ownership, limits and timing.

```lua
assert(mod.api >= 1, "API v1 required")
local calls = {
  root = "on hasEvent log note setting capabilities random",
  save = "read write remove",
  mission = "difficulty folder day complete",
  pads = "count get",
  weapon = "held loaded setLoaded stats setStats scope look model",
  inventory = "has give take",
  ammo = "get set max",
  pickups = "drop active",
  hands = "position pose grip anchor haptic",
  guards = "list get spawn giveWeapon patrol paths goTo face giveHat",
  player = "health setHealth setArmour setSpeed",
  audio = "count play playAt loadSample playSample",
  effect = "play blood",
  net = "send on role slot",
  ui = "page remove open close handPoint",
  attach = "add optic opticMode opticInfo remove show place action"
}
for area, names in pairs(calls) do
  local api = area == "root" and mod or mod[area]
  for name in names:gmatch("%S+") do
    assert(api and type(api[name]) == "function", area .. "." .. name)
  end
end
assert(type(mod.items) == "table")
local events = [[
  campaign_enter mission_prepare mission_start mission_end tick
  weapon_fire_attempt weapon_fire reload_attempt reload_start reload_end
  out_of_ammo weapon_drawn weapon_dropped pickup_spawning item_pickup pickup_removed
  grip release hand_near guard_spawning guard_spawned guard_alerted guard_killed
  corpse_retiring before_damage damage_applied player_downed player_revived
  player_died peer_ready ui_click ui_change
]]
for event in events:gmatch("%S+") do
  assert(mod.hasEvent(event), event)
  mod.on(event, function() end)
end
print("API v1 ready")
```

For optional functionality, check the function itself, or use
`if mod.hasEvent and mod.hasEvent("event_name") then ... end` before registering.
An older development build can report API 1 without `mod.hasEvent`,
`mod.pickups.active` or `mod.hands.pose`. Event support does not imply an event
will fire on this device: check `mod.capabilities()` and `mod.net.role()` too.
The network protocol is separate from the Lua API version. This branch still uses the v0.6.5 protocol number (36). Both peers need the mod build for script campaigns.

## Reading live state

- `mod.hands.grip(hand)` returns `held, taken` or nil without tracking.
  `taken` means the game claimed the gesture. Polling doesn't claim it.
- `mod.ui.handPoint(hand, width, height, side, up, forward)` tests the other
  grip's forward ray against a rectangle on the named grip's upper face.
  Dimensions are in cm (greater than 0, at most 100); optional local offsets
  default to zero and range from -100 to 100 cm. Returns horizontal and
  vertical fractions (0 to 1, forward edge at vertical 0) and distance in cm,
  or nil on a miss, back-facing ray or tracking loss. This draws nothing.
- `mod.guards.get(id)` can include `seenTicksAgo` and `heardTicksAgo` on the
  machine running guard AI. These are ages in 60 Hz ticks, not visibility
  flags. Missing means unknown; zero means this tick.
- `mod.attach.opticInfo(id, mode)` returns kind, folded, minimum and maximum
  zoom for a one-based mode without selecting it. Invalid modes and missing
  or unowned bindings return nil.

## Pack sound effects

Call `mod.audio.loadSample("cue")` during `mission_prepare` to read
`assets/audio/sfx_cue.wav` from your pack. Names are 1–63 ASCII letters,
digits, underscores or hyphens. Use a canonical 44-byte WAV header followed
by up to two seconds of mono 22050 Hz signed 16-bit little-endian PCM, with
no extra chunks. Check the boolean result before using the sample.

With a local player ready, `mod.audio.playSample("cue", 0.5)` queues a
non-positional sound locally. Volume defaults to 1 and ranges from 0 to 1,
scaled by the player's SFX setting. False means it wasn't queued. Limits
per mission: 32 uncached load attempts, 16 loaded samples and 8 simultaneous
voices. Reload samples for each mission; playback doesn't replicate.

## Porting checklist for the standalone release

For each requirement from #291, try the smallest pack that demonstrates it.
A passing probe only proves names and registration. A missing engine behaviour
needs a reproducible example, expected result and target platforms **before**
freezing the release. Do not count an unmerged PR as part of the API.

| Area | Available to a pack | Still needs proof or engine work |
|---|---|---|
| C1, C10 models | Pack meshes, authored mounts, visibility, placement, actions and remote attachments | Demonstrate variant and finish changes including a late join. Fitted hands and wrist binding in #366 are not merged. |
| C2 optics | Profiles, mode, zoom, folding and remote state | Verify switching on both headsets. Mode names alone do not provide full thermal rendering or a zeroing API. |
| C3 guards | Spawn, inspect, patrol, move and face; script role decisions | No general native cover or squad controller. Demonstrate the required behaviours with existing commands or identify the missing query. |
| C4 interaction | Grip and release notifications, torso-relative grip poses, body anchors, inventory and reload events | No takeover of a grip consumed by the game. Validate the interaction lifecycle, including cancellation and tracking loss. |
| C5 Workshop | Pages, choices, buttons, settings, saves and attachment changes | Presets and editor belong to the pack. Prove the layout works with the page controls; no arbitrary drawing. |
| C6, C7 effects and gestures | Built-in effects, damage events, positions and attachments | No generic swept-contact or mesh-cut API. Position samples alone do not establish contact. |
| C8 watch and gadgets | Body anchors, grip state, wrist hit-testing and in-game pages | Test alignment and tracking loss on device. Hit-testing does not render a wrist display. |
| C9 items and audio | Existing item IDs, local and shared drops, ROM sounds and local pack WAVs | No registration of new native item IDs. Verify existing IDs and non-positional samples suffice. |
| Practice and co-op | Campaign packs, host-decided shared drops, peer-ready and pack messages | Test the practice-stage flow and two-device contention, recycling and late joins. Pack-specific state and reconciliation stay in the pack. |

Report gaps against the exact candidate commit, with a minimal script or asset
and a description of what cannot be expressed. The release criterion is being
able to build against the public API without a patched executable, not shipping
a particular pack or putting its menus, balancing or progression in the engine.

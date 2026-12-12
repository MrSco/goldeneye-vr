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
  hands = "position anchor haptic",
  guards = "list get spawn giveWeapon patrol paths goTo face giveHat",
  player = "health setHealth setArmour setSpeed",
  audio = "count play playAt",
  effect = "play blood",
  net = "send on role slot",
  ui = "page remove open close",
  attach = "add optic opticMode remove show place action"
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
An older development build can report API 1 without the two new v1 calls
`mod.hasEvent` and `mod.pickups.active`. Event support does not imply an event
will fire on this device: check `mod.capabilities()` and `mod.net.role()` too.
Network protocol 34 is separate from the Lua API version.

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
| C4 interaction | Grip and release notifications, torso-relative positions, body anchors, inventory and reload events | No general hand orientation or takeover of a grip consumed by the game. Validate the interaction lifecycle, including cancellation. |
| C5 Workshop | Pages, choices, buttons, settings, saves and attachment changes | Presets and editor belong to the pack. Prove the layout works with the page controls; no arbitrary drawing. |
| C6, C7 effects and gestures | Built-in effects, damage events, positions and attachments | No generic swept-contact or mesh-cut API. Position samples alone do not establish contact. |
| C8 watch and gadgets | Body anchors, input notifications and in-game pages | No general interactive wrist surface. Test actual gadget and mission behaviour, not just visual placement. |
| C9 items and audio | Existing item IDs, local and shared drops, ROM sounds; custom state in Lua | No registration of new native item IDs or pack audio samples. Verify whether mapping onto existing IDs is sufficient. |
| Practice and co-op | Campaign packs, host-decided shared drops, peer-ready and pack messages | Test the practice-stage flow and two-device contention, recycling and late joins. Pack-specific state and reconciliation stay in the pack. |

Report gaps against the exact candidate commit, with a minimal script or asset
and a description of what cannot be expressed. The release criterion is being
able to build against the public API without a patched executable, not shipping
a particular pack or putting its menus, balancing or progression in the engine.

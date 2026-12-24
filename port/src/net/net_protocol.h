#ifndef _NET_PROTOCOL_H
#define _NET_PROTOCOL_H

#include <stdint.h>
#include <stdbool.h>
#include <math.h>
#include <ultra64.h>
#include "bondtypes.h"
#include "net/netbuf.h"
#include "net_rules.h"
#include "net_match.h"
#include "gevr_avatar_math.h"
#include "gevr_pull.h"

#define GEVR_NET_MAGIC           0x47455652  /* "GEVR" */
#define GEVR_NET_VERSION         37  /* 37: v0.6.6, a co-op guest hears guards' gunfire, cries and falls, a gun dropped with hand reload keeps its rounds, and a move carries a magazine's last shot; 36: v0.6.5, Co-op and Horde player-dropped weapons (NET_MSG_PLAYER_DROP 76) and the Drop weapon host rule (#409), host-confirmed guard wounds and blood spurts (NET_MSG_COOP_WOUND 77, NET_MSG_COOP_HIT's 3-byte wound offset), guards' tracers in the co-op guard state (NET_CHR_BEAM_*), each hand's grip and trigger in PLAYER_STATE for Floating arms (#423), and hack campaigns' playable map sets; 35: ROM pack identity in HELLO; 34: reserved for incompatible mod-system builds; 33: v0.6.1, the lobby slot's third look byte, the FACE page's Hands (#405); look requests grow to 11 bytes; 32: v0.6.0, the launcher batch: capture the flag and search and destroy (NET_MSG 71/72), the house MR host house to every peer, host migration rejoin, co-op guard equips and collected held objects replicated; 31: v0.5.34, browser crossplay (the lobby's transport field, JOINED's host transport), split-screen co-op fixes (#391), a player's request to watch from the next round (NetLobbySlot.watch_next, NET_MSG_LOBBY_WATCH, NetMatchConfig.spectators) and the batch's gameplay changes (throwing #384, dynamic lights #386); bumped to be safe at release; 30: a shot's hit node stays a pointer on 64-bit (chrpropAddBulletHit, PR #363), so a CCTV camera's glass takes the N64's 100x damage again and a door window's holes clear when it breaks: what peers simulate changed; 29: the pre-match lobby (NetMatchConfig.lobby and .warmup, the round settings' lobby byte: the party waits on the title stage until the host's START), per-player handicaps (NetLobbySlot.handicap, NET_MSG_LOBBY_HANDICAP, the round's latched handicaps) and the Handicaps host rule (NetMatchConfig.handicaps), and Horde's setup break (one more byte in NET_MSG_HORDE_STATE, HordeState.setup: a fresh run's first wave waits for the host's START WAVE), and the round notice's lobby flag (NET_MSG_ROUND_NOTICE flag 8: the host's RETURN TO LOBBY, which opens the Multiplayer Options folder); 28: online split screen (multi-slot peers, NET_MSG_LOCAL_GUEST, NetLobbySlot.owner_slot) and the No teleport host rule (NET_FUN_NO_TELEPORT); 27: the Community Edition's fixes to GoldenEye's own stage setups and tiles (gevr_romswap.c gevrRomFixData), which change what peers load; 26: force pull, catch and disarm (NET_MSG_FORCE_PULL); 25: Horde briefcase powers and consumable buys; 24: all gameplay maps in Horde and Deathmatch (older peers reject the expanded stage set); 23: bounded Horde ammo drops and pickup grants, the Horde map, starting wave and two-gun lists; 22: Horde and guard generations, tracked head/both wrists and torso yaw for multiplayer IK, the synchronized PvE companion (all peers must update); 21: host movement speed; 20: v0.4.14, the hit immunity rule's bits (NET_FUN_HIT_IMMUNITY, NET_FUN_HIT_EVERY), which v0.4.11-v0.4.13 refuse, and soft collision; 19: the No radar match rule (NET_FUN_NO_RADAR), which v0.4.11 rejects, and bots (the match config's bot fields, the lobby slot's is_bot); 18: v0.4.6, a match config may name Statue (22) and Cradle (41), which v0.4.5 rejects; 17: v0.4.0, the released form of 16 (16 named only unreleased test builds, whose packet layout changed under it); 16: eight player slots and the host's player count; co-op mode (mode, difficulty in the match config; guard, mission, menu and revive messages); 15: clock synchronization, timestamped shots, epoch/life IDs; 14: next-round fun settings; 13: team voice routing; 12: friendly fire and authoritative ammo transforms; 11: voice modes, pending/active teams, elimination, ping; 10: the owner's health, armour and death in PLAYER_STATE; 9: the match config, spectators, loadouts, the left hand; 8: votes, host migration; 7: gun aim, projectile/explosion/object events */
#define GEVR_DEFAULT_PORT        27007
#define GEVR_DISCOVERY_PORT      27008
#define GEVR_MAX_PLAYERS         8   /* protocol 16; every slot is a game player number (src/bondconstants.h MAX_PLAYER_COUNT) */
#define GEVR_MAX_LOCAL_PLAYERS   4   /* protocol 28: up to four local split-screen seats per flat machine */
#define GEVR_MAX_NAME_LEN        24
#define GEVR_VOIP_MAX_BYTES      200 /* a 20 ms Opus frame at 24 kb/s averages ~60 bytes; VBR peaks higher */

/* ENet Channels */
enum {
    NET_CHAN_RELIABLE = 0,      /* Match state, lobby, damage, weapon events */
    NET_CHAN_PLAYER_STATE = 1,   /* Unreliable sequenced player commands / transforms */
    NET_CHAN_VOIP = 2,          /* Voice chat audio packets */
    NET_CHAN_MAX
};

/* User command bitflags (adapted from Perfect Dark port-net) */
#define UCMD_FIRE           (1 << 0)
#define UCMD_ACTIVATE       (1 << 1)
#define UCMD_RELOAD         (1 << 2)
#define UCMD_AIMMODE        (1 << 3)
#define UCMD_DUCK           (1 << 4)
#define UCMD_CHOOSING       (1 << 5)    /* dropped in and choosing a character: frozen and unhurt (net_core.c netSetSlotChoosing) */
#define UCMD_PAUSED         (1 << 6)    /* co-op pause/watch menu open: third-person ANIM_bond_watch */
#define UCMD_SELECT         (1 << 7)
#define UCMD_SELECT_DUAL    (1 << 8)
#define UCMD_AIMVALID       (1 << 9)    /* aimorigin/aimdir hold the right gun's barrel */
#define UCMD_FIRE_LEFT      (1 << 10)   /* the left gun's trigger (dual wielding) */
#define UCMD_AIMVALID_LEFT  (1 << 11)   /* aimorigin_l/aimdir_l hold the left gun's barrel */

/* Packet Opcodes */
typedef enum {
    NET_MSG_NONE = 0,
    
    /* Handshake & Lobby */
    NET_MSG_HELLO = 1,          /* Client -> Server */
    NET_MSG_WELCOME = 2,        /* Server -> Client */
    NET_MSG_LOBBY_STATE = 3,    /* Server -> All */
    NET_MSG_LOBBY_READY = 4,    /* Client -> Server */
    NET_MSG_START_MATCH = 5,    /* Server -> All */
    NET_MSG_LOBBY_CHARACTER = 6, /* Client -> Server (change character without re-handshaking) */
    
    /* In-Match State */
    NET_MSG_PLAYER_STATE = 10,  /* Player -> Server / Peers */
    NET_MSG_FIRE_EVENT = 11,    /* Shooter -> Server / Peers */
    NET_MSG_HIT_REPORT = 12,    /* Shooter -> Server */
    NET_MSG_DAMAGE_EVENT = 13,  /* Server -> All */
    NET_MSG_RESPAWN = 14,       /* Respawning player -> host -> peers */
    NET_MSG_MATCH_END = 15,     /* Server -> All */
    NET_MSG_STAGE_READY = 16,   /* Loaded client -> host */
    NET_MSG_ROUND_RESET = 17,   /* Host -> all, reload stage */
    NET_MSG_ROUND_PHASE = 18,   /* Host -> all, warmup/active clock */
    NET_MSG_MATCH_SNAPSHOT = 19,/* Host -> loaded late joiner */
    
    /* Voice Chat */
    NET_MSG_VOIP_FRAME = 20,    /* Player -> Server / Peers */
    NET_MSG_WORLD_SNAPSHOT = 21,/* Host -> loaded late joiner: pickups and doors */
    NET_MSG_APP_VERSION = 22,   /* Player -> Host / Peers: app version string */

    /* What a player does to the world (owner -> host -> peers) */
    NET_MSG_PROJECTILE = 23,    /* a thrown or launched projectile: spawner, point, velocity */
    NET_MSG_EXPLOSION = 24,     /* a damaging explosion the player caused */
    NET_MSG_OBJECT_STATE = 25,  /* a pickup collected or a door used */
    NET_MSG_COUNTDOWN = 26,     /* Host -> all: the next round starts in N ms (0 cancels) */
    NET_MSG_VOTE = 27,          /* Player -> host: my vote (ballot kind, value; 0xFF none) */
    NET_MSG_VOTES = 28,         /* Host -> all: a ballot's votes, every slot */
    NET_MSG_LOBBY_HANDOFF = 29, /* Host -> client: lobby code, owner token, game name, max players (host migration) */
    NET_MSG_LOBBY_TEAM = 31,    /* Client -> host: pending team choice */
    NET_MSG_AMMO_IMPULSE = 32,  /* Shooter -> host: setup crate ID and world direction */
    NET_MSG_AMMO_STATE = 33,    /* Host -> peers: crate transforms and respawn state */
    NET_MSG_CLOCK = 34,        /* Host probe -> client reply, four-timestamp clock synchronization */
    NET_MSG_LOBBY_LOADOUT = 30, /* Client -> host: my four spawn guns */

    /* Co-op (protocol 16, #94) */
    NET_MSG_COOP_END = 35,      /* Host -> all: the mission ended (success, the next mission, the delay) */
    NET_MSG_CHR_STATE = 36,     /* Host -> all, unreliable: guards as the host runs them (NetChrState) */
    NET_MSG_CHR_SPAWN = 37,     /* Host -> all: a guard the host's AI spawned */
    NET_MSG_CHR_REMOVE = 38,    /* Host -> all: a guard the host removed */
    NET_MSG_COOP_DAMAGE = 39,   /* Host -> all: a guard hurt a player (the target slot, the damage, its direction) */
    NET_MSG_COOP_HIT = 40,      /* Client -> host: my player hit a guard (its host slot, the part, the gun, the direction, 3-byte wound offset) */
    NET_MSG_COOP_MISSION = 41,  /* Host -> all: the stage flags, the alarm and every objective's status */
    NET_MSG_COOP_EVENT = 42,    /* Client -> host: what my player did that the objectives count (NET_COOP_EVENT_*) */
    NET_MSG_COOP_TEXT = 43,     /* Host -> all: a mission script's message (top or bottom, the text id) */
    NET_MSG_CHR_AI = 44,        /* Host -> all, unreliable: each guard's and background list's AI state (a new host resumes it) */
    NET_MSG_CHR_REMAP = 45,     /* New host -> a returning player: the old host's guard slots -> the new host's */
    NET_MSG_COOP_JOIN = 46,     /* Host -> a joiner: start beside this teammate */
    NET_MSG_COOP_MENU = 47,     /* Host -> all, unreliable: the host's menu screen and choices (the others follow) */
    NET_MSG_COOP_CINEMA = 48,   /* Host -> all: a scripted cutscene's camera and fade, controls off (the others watch it) */
    /* Optional advisory extension of protocol 17; older clients ignore it.
     * No existing packet layout or gameplay authority changes. */
    NET_MSG_ROUND_NOTICE = 49,  /* Host -> all: ready/vote requests and remaining warmup time */
    NET_MSG_CLIENT_CAPS = 50,   /* Client -> host: optional feature support after WELCOME */
    /* Additive on protocol 18: an older build ignores the type and still joins. */
    NET_MSG_COOP_GRANT = 51,    /* Host -> all: a mission gadget every player now carries (s32 ITEM_IDS) */
    NET_MSG_COOP_TANK = 52,     /* Driver -> host -> all: the tank's pose (NET_COOP_TANK_*, position, hull and turret angles) */
    NET_MSG_HORDE_STATE = 53,   /* Host -> all: wave director snapshot */
    NET_MSG_COOP_ALLY = 54,     /* Host -> all: companion preferences and lifecycle, with epoch/revision */
    /* Additive on protocol 23: older builds ignore the clock and glass-break action. */
    NET_MSG_COOP_CLOCK = 55,    /* Host -> all: mission countdown and scripted blast sequence, with world epoch */
    NET_MSG_COOP_SCRIPT = 56,   /* Host -> all: one allowed world effect, referenced in the local mission's AI lists */
    /* Protocol 26 (docs/force-pull.md "Online") */
    NET_MSG_FORCE_PULL = 57,    /* Puller -> host -> peers: a pull, catch or throw (NetForcePull); host -> claimant: refused */
    NET_MSG_COOP_SHOT = 58,     /* Host -> all: a guard's grenade, rocket or launcher round in flight; clients fly a copy */
    /* Additive, no bump: an older host ignores the type. */
    NET_MSG_INPUT_CLASS = 59,   /* Client -> host: what I play with now (u8 NET_INPUT_*), when it changes after HELLO */
    NET_MSG_INPUT_CLASSES = 60, /* Host -> all: u8 n, then n x u8 NET_INPUT_* by slot (the roster's "Device" column) */
    /* Additive, no bump: only a Mario Characters party sends it, which older builds cannot join (NET_CONTENT_ROM). */
    NET_MSG_COOP_POKES = 61,    /* Host -> all: its level scripts' writes to the hack's memory, and the objectives' show/hide (gevr_footsteps.c) */
    /* Additive, no bump: an older build ignores the type and shows no device. */
    NET_MSG_PLATFORMS = 62,     /* Host -> all: u8 n, then n x u8 NET_PLATFORM_* by slot (the roster's "Device" column) */
    /* Additive, no bump: an older build ignores the type, sends none, and its row offers no Add. */
    NET_MSG_FRIEND_CODE = 63,   /* Player -> host -> all: str the slot's friend code, "" none (the roster's Add friend) */
    /* Additive, no bump: an older build ignores the type, and its row says nothing of its reload. */
    NET_MSG_RELOAD_MODE = 64,   /* Player -> host -> all: u8 the slot's reload, NET_RELOAD_* (the roster's Reload) */
    /* Protocol 28 (docs/online-split-screen.md): add/remove a local guest seat in lobby or mid-match */
    NET_MSG_LOCAL_GUEST = 65,   /* Client -> host request, host -> client reply (NET_GUEST_OP_*) */
    /* Protocol 29: a player's own health (front.c MP_handicap_table), NET_HANDICAP_* (net_rules.h) */
    NET_MSG_LOBBY_HANDICAP = 66, /* Client -> host: slot in the header, u8 the slot's own health (NetLobbySlot.handicap, never the host's mark) */
    /* Co-op (#374): a guard's dropped gun, one for the party, named by the guard's host slot and hand
     * (net_coop.c). Additive, no bump: a peer without it ignores it and keeps its own copy as before */
    NET_MSG_COOP_GUN = 67,      /* Host -> all: REST, FLY, KNOCKED; taker -> host -> all: TAKEN; shooter -> host: SHOT */
    /* Protocol 31: a player's WATCH NEXT ROUND, the reverse of a watcher's READY (docs/spectator.md) */
    NET_MSG_LOBBY_WATCH = 68,   /* Client -> host: slot in the header, u8 1 asks to watch from the next round, 0 withdraws (NetLobbySlot.watch_next) */
    /* Catch Oddjob (net_rules.h, gevr_catch.c): the host's round, on each change and every two seconds */
    NET_MSG_CATCH_STATE = 69,   /* Host -> all: u16 round, u8 Oddjob, u8 result, u8 catcher, u32 ms left, 8 x u8 escapes */
    /* Capture the flag (net_ctf.h, gevr_ctf.c): the host's flags and score, on each change and every two seconds */
    NET_MSG_CTF_STATE = 70,     /* Host -> all: u8 bases, 2 x f32[3] base, 2 x (u8 state, u8 carrier, f32[3] pos,
                                 * u32 ms to home), 2 x u16 captures, 8 x u8 own captures, u16 seq, u8 event, slot, flag */
    /* Search and destroy (net_snd.h, gevr_snd.c): the host's round, on each change and every two seconds; a
     * player's plant or defuse, held on its own machine, asked of the host */
    NET_MSG_SND_STATE = 71,     /* Host -> all: u16 round, u8 phase, u32 ms left, u8 sites, 2 x f32[3] site, u8 bomb site,
                                 * f32[3] bomb, u8 result, u8 winner, 2 x u16 wins, u16 seq, u8 event, u8 slot */
    NET_MSG_SND_ACT = 72,       /* Client -> host: slot in the header, u8 NET_SND_ACT_*, f32[3] where it was held */
    NET_MSG_LOBBY_LOOK = 73,    /* Client -> host: slot in the header, u8 outfit, u8 head, u8 hands (NetLobbySlot's look) */
    /* A player's photos (net_photo.h, step 6c): a client's own seats' up, the host's every slot's down, in chunks */
    NET_MSG_LOBBY_PHOTO = 74,   /* Both: slot in the header, u32 id, u32 total (0: removed), u32 offset, u8 halves, u16 len, bytes */
    /* "Your House" (docs/house-mixed-reality.md, step 8): the host's scan (gevr_house_pack.h), so every
     * joiner and spectator plays the round in the same house; net_photo.h's chunks, halves 0 */
    NET_MSG_HOUSE = 75,         /* Host -> all: u32 id, u32 total (0: no house round), u32 offset, u8 0, u16 len, bytes */
    /* Next protocol (#409): Co-op & Horde player-dropped weapons (gevr_weapondrop.c, net_coop.c) */
    NET_MSG_PLAYER_DROP = 76,   /* Client -> host: REQ, TAKE_REQ; host -> all: SPAWN, REST, TAKEN, LIES, LEFT */
    NET_MSG_COOP_WOUND = 77,   /* Host -> all: guard slot, generation, hit part, lethal, direction, 3-byte wound offset, cosmetic seed */
    /* Unreleased mod messages. Assign a new protocol at release. */
    /* Host -> a joiner it is turning away for its mod (NET_CONTENT_MOD), just before
     * the disconnect: str id, str title, str version of the host's mod campaign
     * ("" id: the host plays none), so the refusal can say which to install. */
    NET_MSG_MOD_REQUIRED = 78,
    /* A mod's own message (docs/mod-system.md, mod.net): u8 kind
     * (NET_MOD_*), u8 to (a slot, 0xFF everyone), str the mod's id, then
     * for NET_MOD_DATA str the channel, u16 n, n bytes (at most
     * NET_MOD_PAYLOAD_MAX). A player's goes to the host, which checks the
     * sender by its peer, then delivers it and relays it to everyone else,
     * or forwards it to the one it names; the host's (0xFF: a dedicated
     * server's) go out from there. A shared pickup's (mod.pickups.drop's
     * shared) carry NET_MOD_DROP_BYTES or NET_MOD_PICKUP_BYTES after the id,
     * read by gevr_modapi.c: NET_MOD_DROP and NET_MOD_GRANT the host's
     * alone, to everyone; NET_MOD_CLAIM a player's, to the host alone;
     * NET_MOD_GONE anyone's. NET_MOD_ATTACH (mod.attach on the other
     * players, #335): u16 n, n bytes (2 to NET_MOD_ATTACH_BYTES, laid out
     * in gevr_modattach_net.h: what the sender wears and its state, the
     * host's ask to send it to a player who just reached the stage); anyone's,
     * to everyone or to one, relayed as NET_MOD_DATA is. */
    NET_MSG_MOD = 79,
} NetMsgType;

enum {
    NET_MOD_DATA = 0,   /* mod.net.send's */
    NET_MOD_OFF = 1,    /* the mod stopped on the sender's headset: stop it everywhere */
    NET_MOD_DROP = 2,   /* the host dropped a shared pickup: every headset drops its copy */
    NET_MOD_CLAIM = 3,  /* a player would take one: the host decides */
    NET_MOD_GRANT = 4,  /* the host's decision: the winner takes it, the others' copies go */
    NET_MOD_GONE = 5,   /* gone without a taker (recycled, used up): every copy goes */
    NET_MOD_ATTACH = 6, /* the sender's attachments (mod.attach) and their state, for its copy on the others */
};
#define NET_MOD_DROP_BYTES 12
#define NET_MOD_PICKUP_BYTES 8
#define NET_MOD_PAYLOAD_MAX 1024
#define NET_MOD_CHANNEL_MAX 32
#define NET_MOD_ATTACH_BYTES 1024       /* a NET_MOD_ATTACH's records (GEVR_ATTNET_BYTES) */
#define NET_MOD_HOST_RELAY_A_SECOND 64   /* the host drops a player's past this, each second */

/* A player's look (src/game/gevr_look.c): an outfit and a head over their
 * character, 0 the character's own, else 1 + an index into the lists every
 * machine builds from the character table. The game ignores a value past its
 * lists' ends. */
#define NET_LOOK_MAX 64
/* the look's hands (#405): Auto and the game's five sleeves (gevr_look.h GEVR_HANDS_COUNT) */
#define NET_HANDS_MAX 5

#define NET_DISCONNECT_KICKED 0x47454b49u
#define NET_DISCONNECT_NO_ROOM 0x47454e52u  /* 'GENR': not enough open slots for all local players */
#define NET_DISCONNECT_NO_SPECTATORS 0x47454e53u  /* 'GENS': host has "Allow spectators" off */
/* 'GEP' | the turner-away's GEVR_NET_VERSION (its low byte): a peer on another
 * protocol (a different release). Additive, no bump: a build without it shows
 * nothing, as before; one with it tells its player whose game needs the update. */
#define NET_DISCONNECT_VERSION 0x47455000u

/* NetLobbySlot.spectator roles:
 *   0 = active player
 *   1 = late-join spectator (auto-promoted into next round / Horde break)
 *   2 = permanent voluntary spectator (never auto-promoted; 1st permanent spectator is Lead Director) */
#define NET_SPECTATOR_NONE      0u
#define NET_SPECTATOR_LATE_JOIN 1u
#define NET_SPECTATOR_PERMANENT 2u

/* Additive tail byte in NET_MSG_HELLO after split-screen guests (no protocol bump:
 * older joiners omit it -> 0; older hosts ignore trailing bytes). */
#define NET_HELLO_FLAG_SPECTATOR 1u

/* NET_MSG_LOCAL_GUEST ops & results (protocol 28) */
enum {
    NET_GUEST_OP_ADD = 1,       /* Client -> host: add a local split-screen guest seat */
    NET_GUEST_OP_REMOVE = 2,    /* Client -> host (or host -> client kick): remove one guest seat */
};
enum {
    NET_GUEST_RESULT_OK = 0,
    NET_GUEST_RESULT_FULL = 1,
    NET_GUEST_RESULT_DENIED = 2,
};

/*
 * The content check (docs/dedicated-server.md, decision 4). HELLO ends with
 * the slot byte (0xFF: none), then u8 n and n x (u8 part, u32 low, u32 high):
 * what decides the simulation, each part hashed apart so a refusal can name
 * the one that differs. A host turns a joiner whose part differs away with
 * NET_DISCONNECT_CONTENT | part. Missing or malformed blocks are refused.
 */
#define NET_CONTENT_ROM 1u              /* the cartridge's bytes (gevr_romload.c): the hack's in a hack campaign */
#define NET_CONTENT_CAMPAIGN 2u         /* the campaign + 1 (gevr_romlayout.h GEVR_CAMPAIGN_*): co-op in a hack */
/* The content check requires ROM and campaign in order. A mod campaign or ROM pack adds four
 * consecutive little-endian words of its SHA-256 content ID. */
#define NET_CONTENT_MOD 3u
#define NET_CONTENT_MOD_WORDS 4u
#define NET_CONTENT_MAX_PARTS 8
#define NET_DISCONNECT_CONTENT 0x47454300u   /* | part */
/* A joiner on another campaign: | the host's campaign. An older joiner sees an
 * unknown reason; its ROM part differs as well, which older hosts refuse. */
#define NET_DISCONNECT_CAMPAIGN 0x47454d00u

/*
 * Who is joining (docs/mobile-platforms.md, "VR players only"): after the
 * content block, HELLO carries u8 input class and u8 platform. A host with
 * "VR players only" (VrMpVrOnly) turns a joiner whose class is known and not
 * VR away with NET_DISCONNECT_VR_ONLY. Additive, without a protocol bump: an
 * older joiner sends neither and is let in, an older host reads past them.
 */
#define NET_INPUT_UNKNOWN 0xFFu
#define NET_INPUT_VR 0u                 /* tracked controllers in stereo VR */
#define NET_INPUT_MOUSE 1u              /* keyboard and mouse */
#define NET_INPUT_PAD 2u                /* a gamepad (or a headset's controllers on its flat screen) */
#define NET_INPUT_TOUCH 3u              /* a phone's or tablet's touch controls */
#define NET_PLATFORM_UNKNOWN 0u
#define NET_PLATFORM_QUEST 1u
#define NET_PLATFORM_PC 2u
#define NET_PLATFORM_ANDROID 3u
#define NET_PLATFORM_IOS 4u
#define NET_PLATFORM_SERVER 5u
/* Added after protocol 26 (the roster's "Device"); an older host logs them as numbers. */
#define NET_PLATFORM_TVOS 6u
#define NET_PLATFORM_VISIONOS 7u
#define NET_PLATFORM_FRAME 8u           /* the Steam Frame APK (GEVR_FRAME) */
#define NET_PLATFORM_WEB 9u             /* browser WASM/WebGL2 build (GEVR_WEB) */
#define NET_PLATFORM_MAX NET_PLATFORM_WEB
#define NET_DISCONNECT_VR_ONLY 0x47455652u   /* 'GEVR' */
/*
 * A mod made for some play modes (docs/mod-system.md, Play modes; manifest
 * "playModes"): a host whose mod campaign doesn't run in the joiner's (its
 * HELLO's input class: NET_INPUT_VR plays in VR, the others flat) turns it
 * away with this | the mod's GEVR_MOD_PLAY_* bits, after NET_MSG_MOD_REQUIRED
 * names the mod. An unknown class is let in, as for "VR players only".
 * Additive on protocol 32, which has no release before it.
 */
#define NET_DISCONNECT_MOD_PLAY 0x47455300u   /* 'GES' | GEVR_MOD_PLAY_* ('GEP' is main's NET_DISCONNECT_VERSION) */
/*
 * How each player reloads (the roster's Reload, the host's "Hand reload only", the Join
 * list's filter): by hand in VR (Hand reload on), or with the button. After the platform,
 * HELLO carries the joiner's u8: additive, without a protocol bump; an older joiner sends
 * none and is let in, an older host reads past it.
 */
#define NET_RELOAD_UNKNOWN 0u
#define NET_RELOAD_BUTTON 1u
#define NET_RELOAD_HAND 2u
#define NET_DISCONNECT_HAND_RELOAD 0x47454852u   /* 'GEHR': "Hand reload only", and the joiner reloads with the button */
/* 'GEHD': the host ends the session because its community ROM hack ran into data the
 * port can't play (gevr_modpack.h): each guest leaves too, puts its campaign back to
 * GoldenEye and says why. Additive, without a protocol bump: an older guest sees the
 * host leave, as before. */
#define NET_DISCONNECT_HACK_DATA 0x47454844u
#define NET_CLIENT_CAP_KICK 1u
/* The guest reads NET_FUN_NO_RADAR (protocol 19 has it). A guest that says otherwise
 * is removed while the rule is pending or live (net_core.c netHostRemoveOldForNoRadar). */
#define NET_CLIENT_CAP_NO_RADAR 2u

/*
 * A guard as the host runs it (co-op, #94): what a puppet on another headset
 * needs to stand, move, animate, aim and fire where the host's does. slot is
 * the guard's index in g_ChrSlots on the host. The animation is its offset
 * in the animation segment (ptr_animation_table), the same on every headset.
 */
enum {
    NET_CHR_HIDDEN = 1,         /* CHRFLAG_HIDDEN */
    NET_CHR_FIRE_RIGHT = 2,     /* its right gun's fire shows (weaponIsGunfireVisible) */
    NET_CHR_FIRE_LEFT = 4,
    NET_CHR_FLIP = 8,           /* the animation is mirrored (model gunhand) */
    NET_CHR_NO_TRANSLATE = 16,  /* CHRFLAG_IGNORE_ANIM_TRANSLATION */
    NET_CHR_INVINCIBLE = 32,    /* CHRFLAG_INVINCIBLE */
    NET_CHR_BEAM_RIGHT = 64,    /* its right gun's shot made a tracer since the last packet: beam[0] */
    NET_CHR_BEAM_LEFT = 128,    /* and the left's: beam[1] (protocol 36) */
};
enum {
    NET_COOP_EVENT_ROOM = 1,    /* s32 room: entered */
    NET_COOP_EVENT_DEPOSIT = 2, /* s32 item, s32 room: thrown or placed there */
    NET_COOP_EVENT_PHOTO = 3,   /* s32 tag: photographed */
    NET_COOP_EVENT_KEYCOPY = 4, /* the GoldenEye key copied */
    NET_COOP_EVENT_HELD = 5,    /* u8 count, s32 tags: the objective items my player holds */
    NET_COOP_EVENT_DOWNED = 6,  /* s32 0/1: my player is down (revive) or back up */
    NET_COOP_EVENT_ALARM = 7,   /* s32 0/1: my player switched the alarm off or on */
    NET_COOP_EVENT_GRANT = 8,   /* s32 item: a teammate collected a shared mission gadget */
    NET_COOP_EVENT_GADGET = 9,  /* s32 tag: a teammate used a gadget on this tagged object */
    NET_COOP_EVENT_MINE = 10,   /* s32 item, s32 tag: a thrown mine stuck (tag) or landed (-1) */
    NET_COOP_EVENT_ACTIVATE = 11, /* s32 tag: a teammate pressed this tagged object (a console, a switch) */
    NET_COOP_EVENT_SKIP = 12,   /* no args: a teammate pressed to end the mission's last scene (#379, new after
                                 * v0.5.32; an older host ignores it) */
};
#define NET_COOP_HELD_MAX 8
enum {
    NET_COOP_TANK_DRIVEN = 1,   /* the driver is still in it (clear: the last pose, it got out) */
    NET_COOP_TANK_FIRING = 2,   /* its gun's flash shows */
};
#define NET_COOP_TANK_BYTES 25  /* u8 flags, f32 x y z, hull yaw, turret yaw, turret pitch */
#define NET_CHR_NO_ANIM 0xFFFF
#define NET_CHR_STATE_BYTES 52      /* and 12 for each NET_CHR_BEAM_* hand */
#define NET_CHR_STATE_MAX_BYTES (NET_CHR_STATE_BYTES + 24)
#define NET_CHR_STATES_PER_PACKET 20
typedef struct {
    u16 slot;
    u64 generation;             /* Horde spawn identity, zero for campaign guards */
    u8 flags;                   /* NET_CHR_* */
    u8 actiontype;              /* ACT_TYPE */
    coord3d pos;                /* prop->pos */
    f32 ground;
    u16 yaw;                    /* the model's subroty, 0..65535 for 0..2 pi */
    u16 anim;                   /* the animation's offset, NET_CHR_NO_ANIM none */
    f32 frame;                  /* animframe1 */
    f32 speed;                  /* the model's speed (negative backwards) */
    s16 aim[4];                 /* aimendlshoulder, aimendrshoulder, aimendback, aimendsideback, x 10000 */
    u8 weapon[2];               /* the held guns' ITEM_IDS, 0 none */
    u8 fade;                    /* fadealpha */
    u8 damage;                  /* damage / maxdamage, x 100 (0 unhurt .. 100 dead) */
    coord3d beam[2];            /* NET_CHR_BEAM_*: where that tracer's shot went (its hit), on the wire only then */
} NetChrState;
static inline void netbufWriteChrState(struct netbuf *b, const NetChrState *c) {
    netbufWriteU16(b,c->slot);netbufWriteU64(b,c->generation);netbufWriteU8(b,c->flags);netbufWriteU8(b,c->actiontype);
    netbufWriteCoord(b,&c->pos);netbufWriteF32(b,c->ground);
    netbufWriteU16(b,c->yaw);netbufWriteU16(b,c->anim);
    netbufWriteF32(b,c->frame);netbufWriteF32(b,c->speed);
    for(int i=0;i<4;i++)netbufWriteS16(b,c->aim[i]);
    netbufWriteU8(b,c->weapon[0]);netbufWriteU8(b,c->weapon[1]);netbufWriteU8(b,c->fade);netbufWriteU8(b,c->damage);
    if(c->flags&NET_CHR_BEAM_RIGHT)netbufWriteCoord(b,&c->beam[0]);
    if(c->flags&NET_CHR_BEAM_LEFT)netbufWriteCoord(b,&c->beam[1]);
}
static inline int netbufReadChrState(struct netbuf *b, NetChrState *c) {
    c->slot=netbufReadU16(b);c->generation=netbufReadU64(b);c->flags=netbufReadU8(b);c->actiontype=netbufReadU8(b);
    netbufReadCoord(b,&c->pos);c->ground=netbufReadF32(b);
    c->yaw=netbufReadU16(b);c->anim=netbufReadU16(b);
    c->frame=netbufReadF32(b);c->speed=netbufReadF32(b);
    for(int i=0;i<4;i++)c->aim[i]=netbufReadS16(b);
    c->weapon[0]=netbufReadU8(b);c->weapon[1]=netbufReadU8(b);c->fade=netbufReadU8(b);c->damage=netbufReadU8(b);
    for(int i=0;i<2;i++){
        if(!(c->flags&(i?NET_CHR_BEAM_LEFT:NET_CHR_BEAM_RIGHT))){c->beam[i].x=c->beam[i].y=c->beam[i].z=0.0f;continue;}
        netbufReadCoord(b,&c->beam[i]);
        if(!isfinite(c->beam[i].x)||!isfinite(c->beam[i].y)||!isfinite(c->beam[i].z)||fabsf(c->beam[i].x)>=1.0e6f||
           fabsf(c->beam[i].y)>=1.0e6f||fabsf(c->beam[i].z)>=1.0e6f)return 0;
    }
    return !b->error && isfinite(c->pos.x) && isfinite(c->pos.y) && isfinite(c->pos.z) && fabsf(c->pos.x) < 1.0e6f &&
        fabsf(c->pos.y) < 1.0e6f && fabsf(c->pos.z) < 1.0e6f && isfinite(c->ground) && fabsf(c->ground) < 1.0e6f &&
        isfinite(c->frame) && fabsf(c->frame) < 1.0e5f && isfinite(c->speed) && fabsf(c->speed) < 100.0f &&
        c->weapon[0] < ITEM_IDS_MAX && c->weapon[1] < ITEM_IDS_MAX && c->damage <= 100;
}

/* Protocol 15 combat identity. Shot IDs identify one firing action; hit IDs
 * identify individual pellets/penetrations, so replay protection preserves them. */
typedef struct {
    uint64_t epoch, shot_us;
    uint32_t shooter_life, target_life, shot_id, hit_id;
    uint8_t target, weapon, part;
    float hx, hy, hz, damage;
} NetHitReport;
#define NET_HIT_REPORT_BYTES 51
static inline void netbufWriteHitReport(struct netbuf *b,const NetHitReport *h) {
    netbufWriteU64(b,h->epoch);netbufWriteU64(b,h->shot_us);
    netbufWriteU32(b,h->shooter_life);netbufWriteU32(b,h->target_life);
    netbufWriteU32(b,h->shot_id);netbufWriteU32(b,h->hit_id);
    netbufWriteU8(b,h->target);netbufWriteU8(b,h->weapon);netbufWriteU8(b,h->part);
    netbufWriteF32(b,h->hx);netbufWriteF32(b,h->hy);netbufWriteF32(b,h->hz);netbufWriteF32(b,h->damage);
}
static inline int netbufReadHitReport(struct netbuf *b,NetHitReport *h) {
    h->epoch=netbufReadU64(b);h->shot_us=netbufReadU64(b);
    h->shooter_life=netbufReadU32(b);h->target_life=netbufReadU32(b);
    h->shot_id=netbufReadU32(b);h->hit_id=netbufReadU32(b);
    h->target=netbufReadU8(b);h->weapon=netbufReadU8(b);h->part=netbufReadU8(b);
    h->hx=netbufReadF32(b);h->hy=netbufReadF32(b);h->hz=netbufReadF32(b);h->damage=netbufReadF32(b);
    return !b->error && h->epoch && h->shot_us && h->shooter_life && h->target_life && h->shot_id && h->hit_id
        && h->target<GEVR_MAX_PLAYERS && h->weapon<ITEM_IDS_MAX && isfinite(h->damage) && h->damage>0
        && isfinite(h->hx) && isfinite(h->hy) && isfinite(h->hz);
}
typedef struct { uint64_t epoch,t0,t1,t2;uint32_t nonce;uint8_t reply; } NetClockExchange;
#define NET_CLOCK_EXCHANGE_BYTES 37
static inline void netbufWriteClock(struct netbuf *b,const NetClockExchange *c) {
    netbufWriteU8(b,c->reply);netbufWriteU64(b,c->epoch);netbufWriteU32(b,c->nonce);
    netbufWriteU64(b,c->t0);netbufWriteU64(b,c->t1);netbufWriteU64(b,c->t2);
}
static inline int netbufReadClock(struct netbuf *b,NetClockExchange *c) {
    c->reply=netbufReadU8(b);c->epoch=netbufReadU64(b);c->nonce=netbufReadU32(b);
    c->t0=netbufReadU64(b);c->t1=netbufReadU64(b);c->t2=netbufReadU64(b);
    return !b->error && c->reply<=1 && c->epoch && c->nonce && c->t0
        && (c->reply ? c->t1 && c->t2>=c->t1 : !c->t1 && !c->t2);
}

/*
 * NET_MSG_FORCE_PULL (gevr_forcepull.c): phase is GEVR_PULL_NET_* (gevr_pull.h).
 * index names a setup object (netObjectIndex below 0x8000), else
 * GEVR_PULL_NET_NONE and the peers find their own copy of the dropped gun or
 * grenade by item near pos. hand is the puller's controller (0 the off hand,
 * 1 the gun hand). aux: DONE 1 absorbed, DISARM the guard's hand, REFUSED
 * the claimant's slot. guard: DISARM the guard's host slot.
 */
#define NET_FORCE_PULL_BYTES 41
typedef struct {
    uint8_t phase, hand, type, item;   /* type: the object's PROPDEF type; item: its ITEM_IDS, 0xFF none */
    uint16_t index, guard;
    uint8_t aux;
    coord3d pos, vel;                  /* world */
    float dur;                         /* FLY: seconds */
    int32_t timer;                     /* RELEASE: a grenade's fuse, -1 none */
} NetForcePull;
static inline void netbufWriteForcePull(struct netbuf *b, const NetForcePull *p) {
    netbufWriteU8(b,p->phase);netbufWriteU8(b,p->hand);netbufWriteU8(b,p->type);netbufWriteU8(b,p->item);
    netbufWriteU16(b,p->index);netbufWriteU16(b,p->guard);netbufWriteU8(b,p->aux);
    netbufWriteCoord(b,&p->pos);netbufWriteCoord(b,&p->vel);netbufWriteF32(b,p->dur);netbufWriteU32(b,(uint32_t)p->timer);
}
static inline int netbufReadForcePull(struct netbuf *b, NetForcePull *p) {
    p->phase=netbufReadU8(b);p->hand=netbufReadU8(b);p->type=netbufReadU8(b);p->item=netbufReadU8(b);
    p->index=netbufReadU16(b);p->guard=netbufReadU16(b);p->aux=netbufReadU8(b);
    netbufReadCoord(b,&p->pos);netbufReadCoord(b,&p->vel);p->dur=netbufReadF32(b);p->timer=(int32_t)netbufReadU32(b);
    return !b->error && p->phase >= 1 && p->phase < GEVR_PULL_NET_PHASES && p->hand <= 1
        && (p->item < ITEM_IDS_MAX || p->item == 0xFF)
        && isfinite(p->pos.x) && isfinite(p->pos.y) && isfinite(p->pos.z) && fabsf(p->pos.x) < 1.0e6f
        && fabsf(p->pos.y) < 1.0e6f && fabsf(p->pos.z) < 1.0e6f
        && isfinite(p->vel.x) && isfinite(p->vel.y) && isfinite(p->vel.z) && fabsf(p->vel.x) < 1.0e5f
        && fabsf(p->vel.y) < 1.0e5f && fabsf(p->vel.z) < 1.0e5f
        && isfinite(p->dur) && p->dur >= 0.0f && p->dur <= 2.0f && p->timer >= -1 && p->timer < 100000;
}

/* NET_MSG_OBJECT_STATE actions */
enum {
    NET_OBJECT_PICKUP = 1,      /* value: the collector's tick operation */
    NET_OBJECT_DOOR = 2,        /* value: the door's new DOORSTATE */
    NET_OBJECT_SPECIAL_TAKEN = 3, /* value: the item (the Golden Gun, the flag) the player now holds; index unused */
    NET_OBJECT_DOOR_LOCK = 4,   /* co-op, host -> all: value: the door's keyflags, as a mission script set them */
    NET_OBJECT_GLASS_BREAK = 5, /* co-op, host -> all: a setup glass pane shattered; value unused */
    NET_OBJECT_DOOR_HOLD = 7,   /* co-op (#379), host -> all: value 1: a locked door a list opened stays open
                                 * (its own timer would shut it) until the party is through; 0: it may shut.
                                 * New after v0.5.32; an older machine ignores the action */
    NET_OBJECT_DESTROYED = 6,   /* co-op (#374): a setup object reached its destroyed state (a drone gun, a crate,
                                 * a console); from the attacker's machine and from the host. value: the
                                 * attacker's slot, -1 the world's (the host only). v0.5.29 relays and ignores it */
};

/* NET_MSG_COOP_GUN: u8 op, s16 the guard's host slot, u8 the hand, then for REST (and LIES)
 * f32 x 3 where it lies and f32 x 9 its rotation (the object's matrix, rows 0-2);
 * for FLY and KNOCKED f32 x 27 (pos, orientation, speed, acceleration, spin), u32 flags,
 * f32 x 2; for SHOT f32 x 3, the shot's direction in the world. SHOT and KNOCKED are
 * v0.5.32's: an older machine drops them (their size is not its ops') */
enum {
    NET_COOP_GUN_REST = 1,      /* host: its copy came to rest here; every copy goes there */
    NET_COOP_GUN_TAKEN = 2,     /* the header's slot picked it up; every other copy goes */
    NET_COOP_GUN_FLY = 3,       /* host: its copy was thrown so; every copy flies from there (pos, orientation, speed,
                                 * acceleration, spin, projectile flags, two projectile floats) */
    NET_COOP_GUN_SHOT = 4,      /* the header's slot shot it, on its screen; the host knocks its copy */
    NET_COOP_GUN_KNOCKED = 5,   /* host: a shot knocked its copy so (as FLY); every copy flies from there,
                                 * wherever it lay or flew */
    NET_COOP_GUN_LIES = 6,      /* host -> a player who joined late (new after v0.5.32): REST, then u8 the
                                 * item; that player's copy lies there, made if its guard is gone there */
    NET_COOP_GUN_EQUIP = 7,     /* host -> all (protocol 32), always with NET_COOP_GUN_ITEM: a list gave a guard the
                                 * setup object (AI_ChrEquipObject); then s16 the guard's host slot, s8 its body,
                                 * s8 its head. A joiner's roster says it again while the guard holds it */
    NET_COOP_GUN_ITEM = 0x10,   /* or'd into REST, FLY, SHOT, KNOCKED (new after v0.5.32): not a guard's gun but a setup
                                 * object (a key a guard carried, a pickup a shot knocked); the s16 is its setup
                                 * index (NET_MSG_OBJECT_STATE's), the u8 its setup type. Taking it stays
                                 * NET_OBJECT_PICKUP's. An older machine drops these (no op of its own) */
};

/* NET_MSG_PLAYER_DROP (#409, next protocol): Co-op & Horde player-dropped weapons.
 * Every peer sees the tossed gun fly & rest in the same place, refuses dropper_slot its own
 * drop for 1.5 s and then until the host saw it leave the drop's reach once (LEFT), and
 * resolves pickup atomically through the host. */
enum {
    NET_PLAYER_DROP_REQ = 1,      /* client -> host: u8 item, s16 prop_id, u16 ammo, f32 pos[3], f32 vel[3] */
    NET_PLAYER_DROP_SPAWN = 2,    /* host -> all: u16 drop_id, u8 dropper_slot, u8 item, s16 prop_id, u16 ammo, f32 pos[3], f32 vel[3] */
    NET_PLAYER_DROP_REST = 3,     /* host -> all: u16 drop_id, f32 pos[3], f32 rot[9] */
    NET_PLAYER_DROP_TAKE_REQ = 4, /* client -> host: u16 drop_id */
    NET_PLAYER_DROP_TAKEN = 5,    /* host -> all: u16 drop_id, u8 taker_slot */
    NET_PLAYER_DROP_LIES = 6,     /* host -> joiner: u16 drop_id, u8 dropper_slot, u8 item, s16 prop_id, u16 ammo, f32 pos[3], f32 rot[9] */
    NET_PLAYER_DROP_LEFT = 7,     /* host -> all (a joiner after LIES): u16 drop_id; its dropper has been out of its reach */
};

/* The ballots of NET_MSG_VOTE / NET_MSG_VOTES */
enum {
    NET_BALLOT_STAGE = 0,       /* a stage index (net_match.c) */
    NET_BALLOT_WEAPONS = 1,     /* a weapon set */
    NET_BALLOT_COUNT
};

/*
 * The match as the host has set it: what every headset applies before each
 * stage load (net_core.c netApplyMatchConfig). In LOBBY_STATE, WELCOME and
 * START_MATCH.
 */
typedef struct {
    uint8_t stage;          /* LEVELID */
    uint8_t scenario;       /* MPSCENARIOS 0..7, then NET_SCENARIO_3V3/4V4 (net_rules.h) */
    uint8_t weapon_set;     /* 0..13 GoldenEye's, NET_WEAPON_SET_CUSTOM the host's own four */
    uint8_t game_length;    /* front.c multi_game_lengths index, 0..7 */
    uint8_t health;         /* front.c MP_handicap_table index, 0..10: the match's, a player's own unless set (NetLobbySlot.handicap) */
    uint8_t dual_wield;     /* NET_DUAL_OFF / DOUBLES / ANY */
    uint8_t loadouts;       /* 1: every player spawns with its own four guns */
    uint8_t next_round;     /* NET_NEXT_VOTE / SHUFFLE / PLAYLIST (the host's rows show it) */
    uint8_t friendly_fire;  /* host controlled, applies live; 1 preserves native damage */
    uint8_t voice_mode;     /* NET_VOICE_PROXIMITY / COUCH, applies live */
    uint8_t fun_flags;      /* NET_FUN_*: next round; co-op's NET_COOP_FAST_REINFORCEMENTS applies live */
    uint8_t gun_size;       /* NET_GUN_NORMAL / TINY / BIG: visuals only */
    uint8_t custom_set[4];  /* the custom set's guns, ITEM_IDS */
    uint8_t max_players;    /* the host's choice, 2..GEVR_MAX_PLAYERS on any stage; team scenarios take their own size */
    uint8_t mode;           /* NET_MODE_DEATHMATCH / NET_MODE_COOP (protocol 16) */
    uint8_t difficulty;     /* co-op: DIFFICULTY_AGENT .. DIFFICULTY_007 */
    uint8_t bot_mode;       /* NET_BOT_OFF / FILL / FIXED (net_match.h); deathmatch only */
    uint8_t bot_count;      /* NET_BOT_FIXED: 1..GEVR_MAX_PLAYERS-1 */
    uint8_t bot_difficulty; /* NET_BOT_MEAT .. NET_BOT_DARK */
    uint8_t movement_speed; /* NET_MOVE_*, live host rule */
    uint8_t horde_start_wave; /* Horde: the first wave, 1..NET_HORDE_MAX_START_WAVE; 0 elsewhere */
    uint8_t handicaps;      /* protocol 29: 1 lets each player pick their own health (NetLobbySlot.handicap); deathmatch only */
    uint8_t lobby;          /* protocol 29: 1 gathers the party in the pre-match lobby (the title stage) before each match; deathmatch only */
    uint8_t warmup;         /* protocol 29: NET_WARMUP_RULE_*: the practice after the lobby's START, before the match; deathmatch only */
    uint8_t spectators;     /* protocol 31: 1 = the host's Allow spectators (a join's Spectate, a player's WATCH NEXT ROUND): a client shows the row only then */
    uint8_t music;          /* after 0.5.34 (the release bumps the protocol): NET_MUSIC_OWN / RANDOM / FIRST_TRACK + a track (net_rules.h) */
    uint8_t faces_off;      /* after 0.5.34: 1 = the host's Faces rule is Off: no player's photo face is drawn on any
                             * screen in the room (gevr_photohead.c), applies live; 0 (the default) = On */
    uint8_t drop_weapon;    /* next protocol (#409): 1 = players may drop held weapons (default ON in Co-op & Horde, live; 0 in Deathmatch) */
} NetMatchConfig;

/* No native pointers or structure padding enter the wire format. */
#define NET_AMMO_STATE_BYTES 116
typedef struct {
    u16 index;
    coord3d pos, runtime_pos, speed;
    Mtxf mtx, rotation;
    u32 regen;
    u8 enabled, moving;
} NetAmmoState;
static inline int netAmmoStateValid(const NetAmmoState *s) {
    if (s->index >= 0x8000 || s->regen > 1200 || s->enabled > 1 || s->moving > 1) return 0;
    for (int i=0;i<3;i++) {
        if (!isfinite(s->pos.f[i]) || fabsf(s->pos.f[i]) > 1000000 ||
            !isfinite(s->runtime_pos.f[i]) || fabsf(s->runtime_pos.f[i]) > 1000000 ||
            !isfinite(s->speed.f[i]) || fabsf(s->speed.f[i]) > 1000) return 0;
        for(int j=0;j<3;j++) if (!isfinite(s->mtx.m[i][j]) || fabsf(s->mtx.m[i][j]) > 1000 ||
            !isfinite(s->rotation.m[i][j]) || fabsf(s->rotation.m[i][j]) > 2) return 0;
    }
    return 1;
}
static inline void netbufWriteAmmoState(struct netbuf *b, const NetAmmoState *s) {
    netbufWriteU16(b,s->index); netbufWriteU8(b,s->enabled); netbufWriteU8(b,s->moving);
    netbufWriteU32(b,s->regen);
    for(int i=0;i<3;i++) netbufWriteF32(b,s->pos.f[i]);
    for(int i=0;i<3;i++) netbufWriteF32(b,s->runtime_pos.f[i]);
    for(int i=0;i<3;i++) for(int j=0;j<3;j++) netbufWriteF32(b,s->mtx.m[i][j]);
    for(int i=0;i<3;i++) netbufWriteF32(b,s->speed.f[i]);
    for(int i=0;i<3;i++) for(int j=0;j<3;j++) netbufWriteF32(b,s->rotation.m[i][j]);
}
static inline int netbufReadAmmoState(struct netbuf *b, NetAmmoState *s) {
    *s = (NetAmmoState){0}; s->mtx.m[3][3] = s->rotation.m[3][3] = 1;
    s->index=netbufReadU16(b);s->enabled=netbufReadU8(b);s->moving=netbufReadU8(b);
    s->regen=netbufReadU32(b);
    for(int i=0;i<3;i++) s->pos.f[i]=netbufReadF32(b);
    for(int i=0;i<3;i++) s->runtime_pos.f[i]=netbufReadF32(b);
    for(int i=0;i<3;i++) for(int j=0;j<3;j++) s->mtx.m[i][j]=netbufReadF32(b);
    for(int i=0;i<3;i++) s->speed.f[i]=netbufReadF32(b);
    for(int i=0;i<3;i++) for(int j=0;j<3;j++) s->rotation.m[i][j]=netbufReadF32(b);
    return !b->error && netAmmoStateValid(s);
}

static inline int netMatchConfigValid(const NetMatchConfig *c) {
    if (!c || c->mode > NET_MODE_HORDE || c->movement_speed >= NET_MOVE_COUNT || c->handicaps > 1 ||
        c->lobby > 1 || c->warmup >= NET_WARMUP_RULE_COUNT || c->spectators > 1 || c->music >= NET_MUSIC_CHOICES ||
        c->faces_off > 1 || c->drop_weapon > 1) return 0;
    if (c->mode == NET_MODE_HORDE) {
        return netHordeStageValid(c->stage) && c->difficulty == 0
            && c->horde_start_wave >= 1 && c->horde_start_wave <= NET_HORDE_MAX_START_WAVE && c->bot_mode == NET_BOT_OFF
            && c->voice_mode <= NET_VOICE_COUCH && c->friendly_fire <= 1
            && c->gun_size <= NET_GUN_BIG && !(c->fun_flags & ~NET_FUN_MASK)
            && c->max_players == NET_COOP_MAX_PLAYERS;
    }
    if (c->mode == NET_MODE_COOP) {
        /* the deathmatch fields ride along unused; the mission and difficulty decide */
        if (!netCoopStageValid(c->stage) || c->difficulty >= NET_DIFFICULTY_COUNT ||
            c->voice_mode > NET_VOICE_COUCH || c->friendly_fire > 1 || c->gun_size > NET_GUN_BIG ||
            (c->fun_flags & ~NET_COOP_FUN_MASK) != 0) return 0;
        return 1;
    }
    if (netStageIndexOf(c->stage) < 0 || c->scenario >= netScenarioCount() ||
        c->weapon_set >= netWeaponSetCount() || c->game_length >= netGameLengthCount() ||
        c->health >= netHealthCount() || c->dual_wield > NET_DUAL_ANY || c->loadouts > 1 ||
        (c->fun_flags & ~NET_FUN_MASK) != 0 || c->gun_size > NET_GUN_BIG || c->friendly_fire > 1 || c->next_round > NET_NEXT_PLAYLIST || c->voice_mode > NET_VOICE_COUCH ||
        c->max_players < 2 || c->max_players > GEVR_MAX_PLAYERS ||
        c->bot_mode >= NET_BOT_MODE_COUNT || c->bot_count >= GEVR_MAX_PLAYERS || c->bot_difficulty >= NET_BOT_DIFF_COUNT) return 0;
    for(int k=0;k<4;k++) if(netItemIndexOf(c->custom_set[k]) < 0) return 0;
    return 1;
}

/* The players a match takes: the host's count, or a team scenario's own size.
 * Any stage takes any count; a stage with fewer start pads than players
 * stands the extra ones beside a pad (bondview_r.c gevrSpreadStartPad). */
static inline int netConfigMaxPlayers(const NetMatchConfig *c) {
    if (!c) return 0;
    /* a co-op party is the campaign's four, whatever the deathmatch fields say (#94) */
    if (c->mode == NET_MODE_HORDE) return netHordeStageValid(c->stage) ? NET_COOP_MAX_PLAYERS : 0;
    if (c->mode == NET_MODE_COOP) return netCoopStageValid(c->stage) ? NET_COOP_MAX_PLAYERS : 0;
    return netScenarioHasTeams(c->scenario) ? netTeamRequiredPlayers(c->scenario, c->max_players) : c->max_players;
}

static inline u32 netbufWriteMatchConfig(struct netbuf *buf, const NetMatchConfig *c) {
    netbufWriteU8(buf, c->stage);
    netbufWriteU8(buf, c->scenario);
    netbufWriteU8(buf, c->weapon_set);
    netbufWriteU8(buf, c->game_length);
    netbufWriteU8(buf, c->health);
    netbufWriteU8(buf, c->dual_wield);
    netbufWriteU8(buf, c->loadouts);
    netbufWriteU8(buf, c->next_round);
    netbufWriteU8(buf, c->friendly_fire);
    netbufWriteU8(buf, c->voice_mode);
    netbufWriteU8(buf, c->fun_flags);
    netbufWriteU8(buf, c->gun_size);
    for (int i = 0; i < 4; i++) netbufWriteU8(buf, c->custom_set[i]);
    netbufWriteU8(buf, c->max_players);
    netbufWriteU8(buf, c->mode);
    netbufWriteU8(buf, c->difficulty);
    netbufWriteU8(buf, c->bot_mode);
    netbufWriteU8(buf, c->bot_count);
    netbufWriteU8(buf, c->bot_difficulty);
    netbufWriteU8(buf, c->movement_speed);
    netbufWriteU8(buf, c->horde_start_wave);
    netbufWriteU8(buf, c->handicaps);
    netbufWriteU8(buf, c->lobby);
    netbufWriteU8(buf, c->warmup);
    netbufWriteU8(buf, c->spectators);
    netbufWriteU8(buf, c->music);
    netbufWriteU8(buf, c->faces_off);
    netbufWriteU8(buf, c->drop_weapon);
    return buf->error;
}

static inline u32 netbufReadMatchConfig(struct netbuf *buf, NetMatchConfig *c) {
    c->stage = netbufReadU8(buf);
    c->scenario = netbufReadU8(buf);
    c->weapon_set = netbufReadU8(buf);
    c->game_length = netbufReadU8(buf);
    c->health = netbufReadU8(buf);
    c->dual_wield = netbufReadU8(buf);
    c->loadouts = netbufReadU8(buf);
    c->next_round = netbufReadU8(buf);
    c->friendly_fire = netbufReadU8(buf);
    c->voice_mode = netbufReadU8(buf);
    c->fun_flags = netbufReadU8(buf);
    c->gun_size = netbufReadU8(buf);
    for (int i = 0; i < 4; i++) c->custom_set[i] = netbufReadU8(buf);
    c->max_players = netbufReadU8(buf);
    c->mode = netbufReadU8(buf);
    c->difficulty = netbufReadU8(buf);
    c->bot_mode = netbufReadU8(buf);
    c->bot_count = netbufReadU8(buf);
    c->bot_difficulty = netbufReadU8(buf);
    c->movement_speed = netbufReadU8(buf);
    c->horde_start_wave = netbufReadU8(buf);
    c->handicaps = netbufReadU8(buf);
    c->lobby = netbufReadU8(buf);
    c->warmup = netbufReadU8(buf);
    c->spectators = netbufReadU8(buf);
    c->music = netbufReadU8(buf);
    c->faces_off = netbufReadU8(buf);
    c->drop_weapon = netbufReadU8(buf);
    return buf->error;
}

/* Player movement & input command struct (serialized via netbuf) */
struct netplayermove {
    u32 tick;
    u64 epoch, clock_us, death_us;
    u32 life_id;
    u32 ucmd;
    f32 movespeed[2];   /* [0]: forward (-1..1), [1]: strafe (-1..1) */
    f32 angles[2];      /* [0]: theta (yaw), [1]: verta (pitch) */
    f32 crosspos[2];    /* crosshair pos */
    s8  weaponnum;      /* equipped weapon ITEM_* */
    s8  crouchpos;      /* 0: stand, 1: crouch */
    coord3d pos;        /* world position */
    coord3d handpos;    /* 6DoF hand aim position in world/view */
    coord3d handrot;    /* 6DoF hand aim rotation (pitch, yaw, roll) */
    coord3d aimorigin;  /* right gun's muzzle, world space (UCMD_AIMVALID) */
    coord3d aimdir;     /* right gun's barrel direction, world space, unit length */
    s8  weaponnum_left; /* the left hand's ITEM_*, ITEM_UNARMED when empty (dual wielding) */
    coord3d aimorigin_l;/* left gun's muzzle (UCMD_AIMVALID_LEFT) */
    coord3d aimdir_l;   /* left gun's barrel direction */
    /*
     * Protocol 10: the owner's own health, armour and death, which its
     * copies mirror (net_player_sync.c). Every headset applied the host's
     * damage events to its own accounting, and those drift (armour picked up
     * on one headset, the damage-flash gate): a client died on the host's
     * headset and stayed alive on its own, its corpse ignoring its moves
     * (playtest 2026-09-30). Perfect Dark's port-net sends SVC_PLAYER_STATS.
     */
    f32 health;         /* bondhealth, 0..1 */
    f32 armour;         /* bondarmour, 0..1 */
    u8  dead;           /* bonddead */
    GevrAvatarPose avatar; /* always serialized, flags=0 for flat players/bots */
};

/* Serialization for netplayermove */
static inline u32 netbufWritePlayerMove(struct netbuf *buf, const struct netplayermove *m) {
    netbufWriteU32(buf, m->tick);
    netbufWriteU64(buf,m->epoch);netbufWriteU64(buf,m->clock_us);netbufWriteU64(buf,m->death_us);netbufWriteU32(buf,m->life_id);
    netbufWriteU32(buf, m->ucmd);
    netbufWriteF32(buf, m->movespeed[0]);
    netbufWriteF32(buf, m->movespeed[1]);
    netbufWriteF32(buf, m->angles[0]);
    netbufWriteF32(buf, m->angles[1]);
    netbufWriteF32(buf, m->crosspos[0]);
    netbufWriteF32(buf, m->crosspos[1]);
    netbufWriteS8(buf, m->weaponnum);
    netbufWriteS8(buf, m->crouchpos);
    netbufWriteCoord(buf, &m->pos);
    netbufWriteCoord(buf, &m->handpos);
    netbufWriteCoord(buf, &m->handrot);
    netbufWriteCoord(buf, &m->aimorigin);
    netbufWriteCoord(buf, &m->aimdir);
    netbufWriteS8(buf, m->weaponnum_left);
    netbufWriteCoord(buf, &m->aimorigin_l);
    netbufWriteCoord(buf, &m->aimdir_l);
    netbufWriteF32(buf, m->health);
    netbufWriteF32(buf, m->armour);
    netbufWriteU8(buf, m->dead);
    netbufWriteU8(buf, m->avatar.flags);
    netbufWriteF32(buf, m->avatar.body_yaw);
    for (int j=0;j<3;j++) {
        const GevrTrackedPose *p=j?&m->avatar.hand[j-1]:&m->avatar.head;
        for(int k=0;k<3;k++)netbufWriteF32(buf,p->pos[k]);
        for(int k=0;k<4;k++)netbufWriteF32(buf,p->q[k]);
    }
    /* #423: each hand's grip and trigger (gevrPosePackGesture), two bytes more: the packet
     * changed, so the release that ships it bumps GEVR_NET_VERSION */
    netbufWriteU8(buf, m->avatar.hand_gesture[0]);
    netbufWriteU8(buf, m->avatar.hand_gesture[1]);
    return buf->error;
}

static inline u32 netbufReadPlayerMove(struct netbuf *buf, struct netplayermove *m) {
    m->tick = netbufReadU32(buf);
    m->epoch=netbufReadU64(buf);m->clock_us=netbufReadU64(buf);m->death_us=netbufReadU64(buf);m->life_id=netbufReadU32(buf);
    m->ucmd = netbufReadU32(buf);
    m->movespeed[0] = netbufReadF32(buf);
    m->movespeed[1] = netbufReadF32(buf);
    m->angles[0] = netbufReadF32(buf);
    m->angles[1] = netbufReadF32(buf);
    m->crosspos[0] = netbufReadF32(buf);
    m->crosspos[1] = netbufReadF32(buf);
    m->weaponnum = netbufReadS8(buf);
    m->crouchpos = netbufReadS8(buf);
    netbufReadCoord(buf, &m->pos);
    netbufReadCoord(buf, &m->handpos);
    netbufReadCoord(buf, &m->handrot);
    netbufReadCoord(buf, &m->aimorigin);
    netbufReadCoord(buf, &m->aimdir);
    m->weaponnum_left = netbufReadS8(buf);
    netbufReadCoord(buf, &m->aimorigin_l);
    netbufReadCoord(buf, &m->aimdir_l);
    m->health = netbufReadF32(buf);
    m->armour = netbufReadF32(buf);
    m->dead = netbufReadU8(buf);
    m->avatar.flags=netbufReadU8(buf);
    m->avatar.body_yaw=netbufReadF32(buf);
    for(int j=0;j<3;j++) {
        GevrTrackedPose *p=j?&m->avatar.hand[j-1]:&m->avatar.head;
        for(int k=0;k<3;k++)p->pos[k]=netbufReadF32(buf);
        for(int k=0;k<4;k++)p->q[k]=netbufReadF32(buf);
    }
    m->avatar.hand_gesture[0]=netbufReadU8(buf);
    m->avatar.hand_gesture[1]=netbufReadU8(buf);
    if(!buf->error && !gevrPoseValidate(&m->avatar))buf->error=1;
    return buf->error;
}
/*
 * NET_MSG_PLAYER_STATE on the wire: the 8-byte header (magic, version, type, slot) and the
 * move above. netSendOwnedMove writes it into NET_PLAYER_STATE_BUF bytes, which keeps room
 * for the move to grow (#423's gestures took it to 255 of a 256-byte buffer); the tests pin
 * the serializer to NET_PLAYER_MOVE_BYTES, so a new field changes the count here first and
 * net_core.c's assert checks the buffer still holds it.
 */
#define NET_PLAYER_MOVE_BYTES 247
#define NET_PLAYER_STATE_BYTES (8 + NET_PLAYER_MOVE_BYTES)
#define NET_PLAYER_STATE_BUF 512

#pragma pack(push, 1)

/* Common packet header */
typedef struct {
    uint32_t magic;     /* GEVR_NET_MAGIC */
    uint16_t version;   /* GEVR_NET_VERSION */
    uint8_t  msg_type;  /* NetMsgType */
    uint8_t  slot_id;   /* Sender player slot (0..GEVR_MAX_PLAYERS-1) */
} NetHeader;

/* Client hello */
typedef struct {
    NetHeader header;
    char      player_name[GEVR_MAX_NAME_LEN];
    uint8_t   requested_chr_id;
} NetMsgHello;

/* Server welcome (on the wire: assigned slot, the match config, the host's slot) */
typedef struct {
    NetHeader header;
    uint8_t   assigned_slot;
    NetMatchConfig config;
    uint8_t   host_slot;
} NetMsgWelcome;

/* Lobby Player Slot Info */
typedef struct {
    uint8_t   connected;
    uint8_t   ready;        /* consent to pending lobby choices */
    uint8_t   loaded;       /* active-stage acknowledgement, independent of consent */
    uint8_t   chr_id;       /* mp_chr_setup index, 0..63 */
    uint8_t   spectator;    /* NET_SPECTATOR_NONE (0), NET_SPECTATOR_LATE_JOIN (1), NET_SPECTATOR_PERMANENT (2) */
    uint8_t   loadout[4];   /* the player's four spawn guns (config.loadouts) */
    uint8_t   team;         /* pending team, NET_TEAM_NONE until chosen */
    uint8_t   eliminated;   /* cannot respawn until the next match */
    uint8_t   is_bot;       /* the host runs this slot with AI input (gevr_bot.c) */
    uint8_t   owner_slot;   /* protocol 28: primary slot (0..7) of the machine owning this slot, or 0xFF */
    uint8_t   handicap;     /* protocol 29: the player's own health: 0 the match's, else 1 + a table index (| NET_HANDICAP_HOST: the host's pick) */
    uint8_t   watch_next;   /* protocol 31: a player asks to watch from the next round (NET_MSG_LOBBY_WATCH, net_core.c netRetireWatchers) */
    uint8_t   outfit;       /* the look (NET_LOOK_MAX): 0 the character's own outfit */
    uint8_t   head;         /* the look: 0 the character's own head */
    uint8_t   hands;        /* the look: the first-person sleeves, GEVR_HANDS_* (gevr_look.h), 0 Auto */
    uint16_t  ping_ms;
    char      name[GEVR_MAX_NAME_LEN];
} NetLobbySlot;

/* Lobby State Broadcast (net_core.c netBroadcastLobbyState writes it, the
 * NET_MSG_LOBBY_STATE handler reads it: the one place each) */
typedef struct {
    NetHeader     header;
    NetMatchConfig config;
    uint8_t       countdown_secs;
    NetLobbySlot  slots[GEVR_MAX_PLAYERS];
} NetMsgLobbyState;

/* Match Launch (on the wire: round settings, seed, player count, phase) */
typedef struct {
    NetHeader header;
    NetMatchConfig config;
    uint32_t  random_seed;
} NetMsgStartMatch;

/* High-frequency player state */
typedef struct {
    NetHeader header;
    uint32_t  sequence;
    
    /* Position and movement */
    float     pos_x, pos_y, pos_z;
    float     vel_x, vel_y, vel_z;
    
    /* Head (HMD) orientation in degrees */
    float     head_yaw;
    float     head_pitch;
    
    /* Aim / Gun Hand pose */
    float     hand_yaw;
    float     hand_pitch;
    float     hand_roll;
    float     hand_x, hand_y, hand_z;
    
    /* Action / Stance */
    uint8_t   stance;        /* 0: stand, 1: crouch */
    uint8_t   weapon_id;     /* ITEM_* id */
    uint8_t   is_firing;     /* 1 if trigger pulled */
    uint8_t   pad;
} NetMsgPlayerState;

/* Hit report from local client to host */
typedef struct {
    NetHeader header;
    uint8_t   target_slot;
    uint8_t   weapon_id;
    uint8_t   hit_location;  /* Head, torso, limb */
    uint8_t   pad;
    float     hit_x, hit_y, hit_z;
    float     damage;
} NetMsgHitReport;

/* Damage & Death broadcast from host to all */
typedef struct {
    NetHeader header;
    uint8_t   target_slot;
    uint8_t   attacker_slot;
    uint8_t   weapon_id;
    uint8_t   is_dead;
    float     damage;
    float     vector_x, vector_z;
    float     new_health;
    float     new_armor;
} NetMsgDamageEvent;

/* VoIP voice packet */
typedef struct {
    NetHeader header;
    uint32_t  sequence;
    uint16_t  payload_size;
    uint8_t   payload[GEVR_VOIP_MAX_BYTES];
} NetMsgVoipFrame;

#pragma pack(pop)

#endif /* _NET_PROTOCOL_H */

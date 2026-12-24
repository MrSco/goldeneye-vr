/**
 * Definitions for the VR settings and runtime flags.
 *
 * port/vr/vr_settings.h declares these and port/vr/vr_settings.cpp reads and
 * writes them through goldeneye-vr.ini, but nothing in this tree defined them: in the
 * Perfect Dark VR port they live in Perfect Dark's own game sources (the header
 * still says "Defined in bondgun.c"), and those files have no counterpart here.
 * Without definitions the library does not link, so they are defined once, here,
 * on the GoldenEye side.
 *
 * The values are the neutral ones - no comfort mode on, world scale at 1:1,
 * player height mid-range - so that behaviour is whatever goldeneye-vr.ini says and
 * nothing is silently enabled. Ranges are the ones documented in vr_settings.h.
 */

#include <stdbool.h>
#include <PR/ultratypes.h>
#include "gevr_watch_status.h"
#include "vr_settings.h"
#include "gevr_modpack.h"

/* --- Comfort and control options ---------------------------------------- */

/* reload by gesture rather than automatically (int: game code reads it). On by default
 * since v0.5.26: it works on the original guns, GoldenEye X's and Bean's (owner, 2026-11-23). */
int  VrManualReloading    = 1;
int  VrMotionThrowing     = 1;      /* throw grenades, knives and mines by arm motion (int: game code reads it) */
float VrMotionThrowPitch  = 0.0f;   /* vertical pitch offset in degrees for motion throws */
float VrMotionThrowGazeAssist = 0.35f; /* 0..1 throw aim help toward where you look (#384, port/src/gevr_throw.c) */
float VrMotionThrowStrength = 1.0f;   /* throw speed / strength multiplier (0.5 .. 2.0) */
int  VrThrowGuide         = 0;      /* a trigger throw's guide line, flat or VR (int: game code reads it) */
bool VrSeatedMode         = false;  /* play seated; height is taken from the ini */
bool VrlaserDotForALL     = false;  /* laser dot on every weapon, not just the ones that have one */
bool VrTwoHandAim         = false;  /* two-handed weapons aim along the line between both controllers */
bool vr_grip_for_unarmed  = false;  /* the grip button still does something with no weapon held */

int  VrHideArms           = 0;      /* draw no arm models */
int  VrRemoteArms         = 0;      /* remote VR players' arms (#423): 0 = Character IK, 1 = Floating */
int  VrStickClickToCrouch = 0;      /* crouch on stick click instead of physically ducking */
int  VrAimNoLean          = 0;      /* aiming keeps the move stick moving: no lean, no duck (issue #81) */
int  VrAimSight           = 1;      /* stereo: the crosshair shows while a grip aims; 0 never (user) */
int  VrMicMuted           = 0;      /* persist multiplayer microphone mute */
int  VrVoiceTalk          = 0;      /* Options > Voice, Talk: 0 open mic, 1 push to talk, 2 toggle (net_voice.c) */
int  VrTalkGesture        = 0;      /* a headset's Talk: 0 the off hand at the mouth, 1 the gun hand, 2 either, 3 none */
int  VrMuteOthers         = 0;      /* Mute everyone (GE32's): the other players' voices silent here (net_voice.c) */
float VrMasterVolume      = 1.0f;   /* the whole output (0..1), under audio.c's fixed headroom */
float VrMusicVolume       = 1.0f;   /* music volume (0..1) */
float VrVoiceVolume       = 1.0f;   /* multiplayer voice chat volume (0..1) */
float VrSfxVolume         = 1.0f;   /* multiplayer sound effects volume (0..1) */
char VrPlayerName[16]     = "";     /* multiplayer name; the launcher makes one up when empty */
char VrGuestName[3][16]   = { "", "", "" }; /* online split-screen seats 2..4; empty -> "<PlayerName> (2)..(4)" */
int VrMpOutfit[4] = { 0 }, VrMpHead[4] = { 0 };
int VrMpHands[4] = { 0 };   /* FACE's Hands: 0 Auto (#405) */
char VrFaceName[VR_FACES][16];   /* the saved faces (gevr_photo.c): empty names are free places */
int VrFaceChr[VR_FACES], VrFaceOutfit[VR_FACES], VrFaceHead[VR_FACES];
int VrFaceHands[VR_FACES];
int VrSeatFace[4] = { -1, -1, -1, -1 };   /* the face each seat wears: none */
int VrOthersFaces = 1;   /* FACE's Others' faces: other players' photos drawn (step 6c; owner: Show by default) */
int VrGuestChr[3]         = { 1, 2, 3 };
int VrGuestLoadout[3][4]  = { { 4, 8, 15, 26 }, { 4, 8, 15, 26 }, { 4, 8, 15, 26 } };
/* The multiplayer page's choices (vr_settings.h): Bunker II, Power Weapons,
 * Bond, a public game, Normal, 10 minutes, normal health, no dual wielding,
 * no loadouts, votes; the Rockets set's guns as the custom set, a PP7, a
 * KF7, a shotgun and grenades as the loadout; no favorites. */
int VrMpStage = 27, VrMpWeaponSet = 4, VrMpChr = 0, VrMpVisibility = 0;
int VrMpVrOnly = 0;   /* host: "VR players only" (net_core.c turns flat joiners away) */
int VrMpHideFlat = 0; /* a VR player's public list: hide games with flat players in them */
int VrMpHandReloadOnly = 0;   /* host: "Hand reload only" (net_core.c turns button-reload joiners away) */
int VrMpHideButton = 0;       /* the Join list: hide games where someone reloads with the button */
int VrMpMusic = 0;            /* host: the match's music (NetMatchConfig.music, net_rules.h NET_MUSIC_*): the level's own */
int VrMpFaces = 1;            /* host: the Faces rule, players' photo faces drawn in the room (owner: On by default) */
int VrMpDropWeapon = 1;       /* host: allow dropping held weapons in Co-op & Horde (default on, #409) */
int VrMpAllowSpectators = 1;  /* host: "Allow spectators" (default on; net_core.c refuses permanent spectators when off) */
int VrMpServerFilter = 0;      /* the public list: 0 all games, 1 dedicated servers, 2 player-hosted, 3 a custom server */
char VrMpCustomServers[512] = "";   /* custom dedicated servers, "host[:port]" joined by ';', newest first */
int VrFriendsShowDetail = 1, VrFriendsAppearOffline = 0, VrFriendsRestoreNoted = 0, VrFriendsSidebar = 1, VrFriendsSearchable = 1;
int VrMpVoiceMode = 0;
int VrMpFriendlyFire = 1;
int VrHordeFriendlyFire = 0; /* independent Horde preference */
int VrHordeStage = 24;        /* Horde's map, a LEVELID (net_match.h netHordeStageValid) */
int VrHordeStartWave = 1;     /* Horde's first wave, 1..50 */
int VrPracticeMode = 0;       /* Practice's Mode: 0 against bots (NET_MODE_DEATHMATCH), 2 solo Horde (NET_MODE_HORDE) */
int VrHordeHouse = 0;         /* Horde in the scanned home, the map its theme (net_match.h NET_STAGE_HOUSE) */
int VrHouseDepth = 1;         /* the house: the headset's room depth hides the game behind people, pets, moved things (gevr_envdepth.h) */
int VrHouseStairs = 1;        /* the house: a glow where the real floor drops away ahead (gevr_house_drop.h) */
int VrHouseWarned = 0;        /* the house: its safety warning was read and accepted (shown before the first round) */
int VrHostEqualization = 1, VrHostLatencyCapMs = 50;
int VrMpFunFlags = 0, VrMpGunSize = 0;
int VrPracticeCheats = 0;   /* the Practice page's Cheats (net_rules.h NET_PRACTICE_CHEATS) */
int VrMpMaxPlayers = 4;
int VrMpBotMode = 0, VrMpBotCount = 3, VrMpBotDifficulty = 2;   /* off; three bots at Normal when on */
int VrMpBotFace = 0;   /* Bots' face: their own characters (net_core.c netHostSetBotsFace) */
int VrMpBotPersonality = 0;   /* All personalities: Normal (net_core.c netBotPersonality) */
int VrMpBotLook[7] = { 0 }, VrMpBotPers[7] = { 0 };   /* each bot as All looks and All personalities say */
int VrDetailedGuns = 1;     /* guards and other players hold the first-person gun models (gevr_heldgun.c) */
int VrGexGuns = 0;          /* GoldenEye X's first-person models: guns, items, hands and the watch arm, on the
                               screen and in the headset (gevr_gexmodel.c, gun.c); off, as the original */
char VrCampaignMod[GEVR_MOD_ID_MAX + 1] = "";   /* a mod campaign (docs/mod-system.md): its id; empty: none */
char VrCampaignModNext[GEVR_MOD_ID_MAX + 1] = "";   /* one chosen while the game runs (VrCampaignModNextSet) */
int VrCampaignModNextSet = 0;
int VrCampaign = 0;         /* 0 GoldenEye, 1 Goldfinger 64 (data/goldfinger64.z64), 2 Tomorrow Never Dies, 3 Mirror Mode, 4 Mario Characters (data/mario.z64) */
int VrCampaignNext = -1;    /* chosen in a running game (Options > Mods): the ini's Campaign, the running one stays (its ROM is loaded) */
int VrMpScenario = 0, VrMpLength = 2, VrMpHealth = 5, VrMpDual = 0, VrMpLoadouts = 0, VrMpNextRound = 0;
int VrMpLobby = 1;    /* the host's Lobby rule: the pre-match lobby before each match (docs/match-lobby.md); on */
int VrMpWarmup = 0;   /* the practice after the lobby's START: NET_WARMUP_RULE_*, off */
int VrMpHandicaps = 0;   /* the host's Handicaps rule: each player picks their own health (protocol 29); off */
int VrMpCustom[4] = { 6, 7, 8, 25 };    /* ITEM_TT33, ITEM_SKORPION, ITEM_AK47, ITEM_ROCKETLAUNCH */
int VrMpLoadout[4] = { 4, 8, 15, 26 };  /* ITEM_WPPK, ITEM_AK47, ITEM_SHOTGUN, ITEM_GRENADE */
unsigned long long VrMpFavStages = 0; /* a bit per stage list position (net_match.c) */
unsigned VrMpFavSets = 0;
int VrMpMode = 0, VrMpMission = 33, VrMpDifficulty = 0;   /* deathmatch; co-op: Dam, Agent */
int  vr_invert_hands      = 0;      /* swap which hand holds the weapon */

/* 0 turns snap turning off and uses smooth turning; otherwise the snap angle. */
float VrUseSnapTurn = 0.0f;
/* Smooth turning speed in degrees per second (GEVR PC vr443's turn speed;
 * 120 is PD VR's fixed VR_JOY_TURN_SPEED). */
int VrSmoothTurnSpeed = 120;
int VrMovementSpeed = 0, VrMpMovementSpeed = 0;

/* GEVR PC's grip gestures (CONTROLS.md, vr450..vr453), one toggle each. A
 * gesture claims a fresh grip press only with the hand in its zone; any other
 * press aims as before (port/src/input.c gevrGripArbiter). */
int VrGestureGripUse  = 1;   /* grip with the hand at a door or switch uses it (vr450, #90) */
int VrGestureMineGrab = 1;   /* grip at your own stuck mine takes it back (vr450.2) */
/* Force pull (docs/force-pull.md, src/game/gevr_forcepull.c): an empty hand
 * pointed at something out of reach and squeezed flies it to the hand, a
 * guard's gun included, with the target's halo and line. Off until chosen
 * (user, 2026-11-05; GEVR PC vr457 has it on): a squeeze at nothing in reach
 * pulled what the hand pointed at. One setting (owner, 2026-11-23): the disarm,
 * the visuals and walk-over pickup of guns are no longer settings of their own. */
int VrForcePull   = 0;
/* Body slots (port/include/gevr_bodyslot.h, src/game/gevr_bodyslots.c): the
 * wheel's categories on the body, pistols at the hips, long guns over the
 * shoulders, thrown on the chest, gadgets at the belt; off by default. */
int VrBodySlots    = 0;
int VrBodySlotShow = 1;      /* draw what the hips, chest and belt hold */
int VrBodySlotSize = 1;      /* zone size: 0 small, 1 normal, 2 large */
/* each slot's centre, cm below the eye, out to its side and ahead in the
 * torso's frame (Gun fit's Slots mode); 0 0 0 = the default for your height */
float VrBodySlotFit[GEVR_BODY_SLOTS][3];
/* PD VR's per-weapon recoil table instead of the one generic kick. */
int VrPerWeaponRecoil = 0;
/* Game rules GEVR PC changed; off keeps the original game's rule. */
int VrMinesStickToGuards = 0; /* thrown mines stick to guards (vr450.2) */
int VrBodiesStay = 0;         /* keep this many bodies (0, 12 or 24) instead of fading them */
int VrAlly = 0, VrAllyWeapon = 0, VrAllyAggression = 1;
int VrAllyHealth = 100, VrAllyDamage = 100, VrAllyInvincible = 0;
int VrFastReinforcements = 0; /* independent difficulty option; normal reinforcement timing by default */
int VrCoopFastReinforcements = 0; /* host-controlled co-op rule; clients follow the session, not their own preference */

/* GoldenEye: 1 = true stereo in first-person play, 0 = everything on the virtual
 * screen. See vr_settings.h. The flat PC game has no stereo view. */
#ifdef GEVR_FLAT
int VrPlayMode = 0;
#else
int VrPlayMode = 1;
#endif
int VrBeanModels = 1;
/* Bean's look: the pictures the release leaves at the cartridge's (the stage
 * pictures and the like) from the HD + AI or HD pack, when one is installed. */
int VrBeanFillTextures = 1;
/* Bean: the Community Edition over the player's copy, once its updater is
 * applied (gevr_bean_ce.c). */
int VrBeanCommunityEdition = 1;
/* Mods: Wreck's blood patch, off as the cartridge ships. */
int VrBloodPatch = 0;
/* Mods: Oddjob's hat, on when its file is there (gevr_oddjobhat.c) */
int VrOddjobHat = 1;
int VrRagdolls = 0;       /* optional Jolt death physics, every game mode */
int VrDismemberment = 0; /* independent preference; requires ragdolls */
/* CE's Ragdoll.RagdollDismemberDamage / RagdollDismemberChance (ragdoll.c:41).
 * CE's 2.0 is its magnum; GoldenEye's guns are 1.0 or less (KF7 1.0,
 * Skorpion 0.6), so 1.0 lets pistols and rifles cut (user, 2026-10-16). */
float VrDismemberDamage = 1.0f;
int VrDismemberChance = 40;
int VrWatchFaceStatus = GEVR_WATCH_FACE_ON;
int VrWatchGesturePause = 1;
/* The watch's Controls page: 0 draws the headset's own Touch controllers,
 * 1..4 Quest 1, Quest 2, Touch Plus, Touch Pro (src/game/gevr_touch.c). */
int VrTouchModel = 0;

/* GoldenEye: comfort vignette while moving in stereo, 0 = off .. 1. */
float VrComfortVignette = 0.0f;
/* Movement in the headset: 0 the stick walks, 1 it aims a teleport
 * (src/game/gevr_teleport.c, docs/teleport.md). */
int VrTeleport = 0;
/* Being hit in stereo (issue #95): no push (on: motion you didn't make),
 * hitstun kept, the red flash kept. */
int VrNoKnockback = 1;
int VrNoHitstun = 0;
int VrDamageFlash = 1;
/* Third person in the flat-screen mode (issue #230, gevr_thirdperson.c):
 * off by default; the camera's offset from the eye in world units (about
 * centimetres): back along the look, up, and to the right shoulder. */
int VrThirdPerson = 0;
int VrThirdPersonDist = 150;
int VrThirdPersonHeight = 20;
int VrThirdPersonSide = 35;
/* The speedrun timer (src/game/gevr_speedrun.c): the mission's time to the
 * hundredth in the lower left, GoldenEye's own clock as the debrief counts it. */
int VrSpeedrunTimer = 0;
/* The ghost race (src/game/gevr_ghost.c): your best run of the mission, replayed
 * as a see-through Bond, with the split against it beside the timer. */
int VrGhostRace = 0;
/* LiveSplit (port/src/gevr_livesplit.c): the mission clock to the runner's LiveSplit
 * through its TCP server (port 16834) at this address; empty is this computer
 * (a headset needs the PC's). */
int VrLiveSplit = 0;
char VrLiveSplitHost[64] = "";
/* The watch companion (port/src/gevr_companion.c, docs/apple-watch.md): health,
 * armor, radar, ammo and objectives to the GoldenEye VR app on an Apple Watch.
 * An iPhone talks to its own watch; everything else finds the iPhone app on
 * the LAN, so it is off there until asked for. */
#if defined(GEVR_IOS) && !defined(GEVR_TVOS) && !defined(GEVR_VISIONOS)
int VrWatchCompanion = 1;
#else
int VrWatchCompanion = 0;
#endif
/* The headset's display, as vr_openxr.cpp last read it (once a second): the actual
 * refresh rate and whether SpaceWarp is drawing; 0 in a flat game. For the debrief's
 * stamp (gevr_speedrun.c). */
float g_gevrDisplayHz = 0.0f;
int g_gevrSpaceWarpOn = 0;
/* Application SpaceWarp: the runtime makes every other displayed frame from
 * motion vectors and depth (vr_openxr.cpp). 1 on, 0 off, -1 (the default) on
 * while Bean is and the display runs at 120 Hz: the user's 2026-10-17 feel
 * test, Bean holds 120 Hz with it; at 90 Hz or less walking judders (user,
 * 2026-11-05, vr_spacewarp_setting_on). */
int VrSpaceWarp = -1;
/* The 2026-10-17 test build's launcher Resolution (goldeneye-vr.ini
 * RenderScale) was saved into the game config's Video.VRRenderScale; its key,
 * still in that build's ini, puts the scale back to 1 once (vr_openxr.cpp). */
int VrResetRenderScale = 0;
/* The launcher's Anti-aliasing: samples per pixel of the eye images (1 off,
 * 2), switched live (vr_openxr.cpp vr_attach_eye_fbo). 2x by default, and no
 * 4x any more: on
 * battery Quest caps the GPU, and 4x took the eye pass from 3.0 to 4.2 ms
 * with Bean for edges that look the same as 2x once Bean's pictures are
 * mipmapped and cutouts take alpha-to-coverage (2026-10-17). */
#ifdef GEVR_PCVR
int VrEyeMsaa = 4;   /* PC VR: a desktop GPU, no battery */
#else
int VrEyeMsaa = 2;
#endif
/* Resolution (goldeneye-vr.ini EyeResolution): the eye images' size over the
 * headset's recommendation, made as VR starts (vr_openxr.cpp
 * vr_configure_resolution), so a change waits for the next start. Above 1 is
 * supersampling. 0 = the game config's Video.VRRenderScale. Dropped from the
 * launcher on 2026-10-17 (1.5x slowed Bean at 120 Hz); back on 2026-11-22
 * after the renderer's optimizations, with a performance warning above 1x. */
/* 0 is Auto: this headset's (gevr_settings.c gevrAutoRenderScale: Quest 3 1.25x
 * at 90 Hz or less), else the game config's. */
float VrRenderScale = 0.0f;
/* Anisotropic filtering (goldeneye-vr.ini TextureAniso) of HD pack and Bean
 * pictures, the mipmapped ones (gfx_opengl.cpp upload_texture_hd), switched
 * live: 0 Auto (the default), 1 off, 2, 4, 8 or 16, held to the driver's
 * maximum. Auto is this headset's (gevr_settings.c gevrAutoAniso): 16x on
 * Quest 3 and a desktop, 4x on Quest 2 and Pro, 2x elsewhere (4x cost the
 * pack's big textures GPU time on Quest's outdoor levels, issue #52). */
int VrTextureAniso = 0;
/* Issue #249: 1 = world-anchored 3D volumetric smoke and explosions in all modes,
 * 0 = classic camera-facing flat sprites (default). Live-toggleable. */
int VrVolumetricExplosions = 0;
/* Issue #386: gunfire, explosions, sparks and lasers light the world round them
 * (gevr_dlight.h GEVR_DL_MODE_*): 0 off (default), 1 explosions only, 2 all. Live. */
int VrDynamicLights = 0;
/* Graphics -> Fog: 1 Original (default), each level's own fog (on the flat screen
 * as the cartridge draws it, gfx_pc.cpp gevr_n64_fog_tri); 0 Off, none in any mode. Live. */
int VrFog = 1;
/* The CPU performance level asked of the headset as each session begins
 * (XR_EXT_performance_settings): -1 none, 0 power savings, 1 sustained low,
 * 2 sustained high. Unplugged, Quest caps the CPU at the level its governor
 * picks from the game's load, which SpaceWarp keeps low; sustained high lifts
 * that cap from 1.38-1.65 to 1.92 GHz (2026-10-17). Plugged in, no change. */
int VrCpuLevel = 2;
/* Both hands on Bean's or GoldenEye's own rifle bat (gun.c gevrBeanBatPose):
 * 0 the gun wrist swings it with the hands together, the hands' line apart
 * (GoldenEye X's way); 1 the hands' line at every distance. Gun fit, both
 * hands on it: Y. */
int VrBatTwoHand = 0;
#ifdef ANDROID
int VrRefreshRate = 0;     /* Auto: this headset's (gevr_settings.c gevrAutoRefreshHz: Quest 3 90 Hz, Quest 2 and Pro 72 Hz), else no app preference. */
#else
int VrRefreshRate = 90;    /* Preserve the desktop default. Saved DisplayHz wins on either platform. */
#endif

/* --- Physical setup ------------------------------------------------------ */

/*
 * false: your own height carries into the game. true: you take the height of
 * the character being played. See vr_settings.h.
 */
bool VrMatchCharacterHeight = false;

/* Standing eye height in cm, PLAYERHEIGHT_MIN..PLAYERHEIGHT_MAX (130..200). */
float VrPlayerHeight = 170.0f;

/* WORLDSCALE_MIN..WORLDSCALE_MAX (0.50..1.50); 1.0 is life size. */
float VrSetWorldScale = 1.0f;

/* --- Hand and gun placement ---------------------------------------------- */

/*
 * vr_settings.h says these are "Defined in bondgun.c" - Perfect Dark's weapon
 * code. There is no GoldenEye counterpart yet, so they live here. There is
 * deliberately no menu UI for them; vrSettingsSave() writes them to goldeneye-vr.ini
 * with a comment each. The gun's trim is set in game with the launcher's
 * "Gun fit..." (port/src/input.c).
 *
 * The defaults were set with it in the headset (2026-09-26, user): the model's
 * hand sat about 12 cm behind the real one and its trigger missed the finger.
 * Z is back toward the player, so -12.35 is 12.35 cm forward. An ini holding
 * 0, 0, 0 - the old default, which every install wrote - keeps these
 * (vr_settings.cpp).
 */
float VrGunOffX = 2.74f;     /* grip fit trim in the controller frame, cm: right */
float VrGunOffY = 1.94f;     /* up */
float VrGunOffZ = -12.35f;   /* back */
/* Issue #35: the holding hand's trim for a two-handed hold, per class (0
 * handguns, 1 long guns): cm along the off hand's side, up and forward, then
 * degrees about the hand model's X, Y, Z (bondview2.c gevrStereoTwoHandMatrix).
 * Gun fit sets them while holding with both hands (port/src/input.c). The
 * defaults are the user's, set that way in the headset (2026-09-26). */
float VrGripTrim[2][6] = {
    { 0.21f, -5.14f, 3.36f, 22.0f, 0.0f, -11.3f },   /* handguns: under the gun hand */
    { 0.22f, -9.08f, 13.13f, 86.3f, 0.0f, 83.1f },   /* long guns: underhand below the fore-end (user, 2026-10-06) */
};
/* GoldenEye X's models (launcher MODS) sit differently in the hand, so Gun
 * fit keeps theirs apart (user). The gun's is the user's, fitted to the KF7
 * in the headset (2026-10-04); the grips start from GoldenEye's. */
float VrGexGunOff[3] = {3.580500f,1.361500f,-19.116900f};
float VrGexGripTrim[2][6] = {
    { 0.21f, -5.14f, 3.36f, 22.0f, 0.0f, -11.3f },
    { 2.45f, -3.24f, 7.60f, 92.9f, 0.0f, 83.1f },    /* the user's, on the GE-X KF7 (2026-10-04) */
};
/*
 * Hand reload's places, set with Gun fit's reload mode (user):
 *  - where the off hand takes a magazine, cm right, up and back from the
 *    gun hand's grip pose along its own axes, GoldenEye's guns [0] and
 *    GoldenEye X's [1] (8 ahead and 7 below was the guess for both);
 *  - the belt, cm below the eye, out to the hand's own side and ahead
 *    (the user's reaches, 2026-10-04: 45-75 below, 17-22 out, -10-0 ahead);
 *  - where GoldenEye X's off hand has its palm, empty or holding a
 *    magazine, cm right, up and back from the off hand's grip pose.
 * GoldenEye X's, the belt and the off hand are the user's, set in the
 * headset with Gun fit (2026-10-04).
 */
float VrReloadGrab[2][3] = { {0.0000f,-7.0000f,-8.0000f}, {-8.2100f,-11.7900f,-11.2800f} };
float VrReloadBelt[3] = { 66.65f, 19.86f, -18.68f };
float VrGexHeldMag[3] = {4.840000f,2.830000f,-2.880000f};   /* headset fit 2026-10-07 */
/* GoldenEye's watch on GE-X's left wrist (gun.c): cm ahead of the end of the
 * sleeve, up and out from its axis there, and its size (Gun fit's off hand
 * mode, holding the right grip). Over the wrist and a fifth larger, to go
 * round GE-X's sleeve (user; measured offline on the KF7). */
float VrGexWatch[4] = {4.410000f,1.370000f,-0.010000f,1.020000f};   /* headset fit 2026-10-07 */
float VrGexOffRot[3] = {5.2f,-12.6f,10.0f};   /* GE-X's empty off hand turned about its palm, degrees: headset fit 2026-10-07 */
/* where GE-X's left hand holds a gun with both hands, cm forward, up and out
 * along the gun from where its animation has it (Gun fit's grip mode) */
float VrGexForeHold[3] = { 0.0f, 0.0f, 0.0f };
/* The sniper rifle's butt held as a bat (gun.c gevrGexBatPose), apart from
 * the rifle's own fits (user: Gun fit could not move it): [0] the rifle on
 * the fist, cm right, up and back (down slides the fist toward the butt);
 * [1] and [2] the gun hand's place and turn on it, as GexFit<item>_7 and _8,
 * the rifle's own when both are all 0; [3] and [4] the off hand's
 * place and turn where it holds the rifle (both hands, Gun fit). Headset fit
 * 2026-11-08 (owner): the fist up the stock near the butt, the off hand on the
 * barrel below it. */
float VrGexBatFit[9][3] = {
    {-7.1910f, -37.9323f, -7.1733f},   /* GexBat */
    {-0.8665f, 0.1285f, -0.0136f},     /* GexBatHand */
    {0.0000f, -7.3751f, 0.0000f},      /* GexBatHandRot */
    {-2.2068f, -5.3252f, 1.1738f},     /* GexBatOff */
    {0.0000f, 0.0000f, 0.0000f},       /* GexBatOffRot */
    /* Bean's rifle through the PP7's glove (gun.c gevrBeanBatPose), as GexBat, and
     * GoldenEye's own rifle in its own PP7's hand: the owner's headset fits (2026-11-22,
     * evening), the fist about 18 and 21 cm up from the muzzle, a bat's grip */
    {0.0000f, -7.2620f, 0.0000f},      /* BeanBat */
    {0.2021f, -12.5484f, -0.2823f},    /* Bat */
    /* their end in the off hand with both hands on (bondview2.c gevrBatOffPalm), cm right,
     * up and back of the hand's measured centre: that centre is the palm's heel, and the
     * rifle sat against the watch strap (owner, 2026-11-22, headset), so it starts 3 cm
     * toward the fingers */
    {0.0000f, 0.0000f, -3.0000f},      /* BeanBatOff */
    {0.7863f, 0.0000f, 0.4873f},       /* BatOff: the owner's, 2026-11-22 */
};
/* PP7 and PP7 silenced share a model fit, separate from legacy KF7 values.
 * Grab is a cm delta from the actual magazine, not a guessed controller point. */
float VrGexPp7Grab[3] = {-9.690000f,-9.140000f,3.940000f};
float VrGexPp7Support[3] = {1.540000f,-0.110000f,6.130000f};
float VrGexPp7SupportRot[3] = {-14.300000f,-36.700000f,8.800000f};
/* Fire-frame-zero palm aligned with the already fitted KF7 shooting palm. */
float VrGexPp7GunOff[3] = { 0.478802f, 4.372890f, -9.395315f };
/* Held-magazine fit moves the mesh independently of the off hand and watch. */
float VrGexKf7MagOff[3] = { 0.0f, 0.0f, 0.0f };
float VrGexPp7MagOff[3] = {1.230000f,5.270000f,1.690000f};
float VrGexKf7WellOff[3] = { 0.0f, 0.0f, 0.0f };
float VrGexPp7WellOff[3] = { 0.0f, 0.0f, 0.0f };

/* Gun fit's scope trims (port/include/gevr_scope.h): GoldenEye X's KF7 sight
 * as the user fitted it (2026-10-04), the others none */
float VrScopeFit[2][4][4] = {
    { { 0 } },
    { { 0 }, { 0 }, { -2.86f, 4.01f, 2.76f, 0.59f }, { 0 } },
};
float VrArmElbowTuck  = 0.0f;  /* 0..1, how tightly the elbow is pinned to the body */
float VrArmBodyFollow = 0.02f; /* how fast the smoothed torso yaw chases the head (PD VR's VrBodyYaw; body slots) */
int   VrFistClench    = 1;     /* a free or unarmed GE-X hand closes while its grip is squeezed (PD VR's) */
int   VrAutoSwitchKeepMs = 800; /* the first cycle tap this soon after an out-of-ammo switch keeps its gun (bondview2.c) */
/*
 * Muzzle / barrel tip trim in cm, set with Gun fit's barrel tip mode (X):
 * cm right (side), up, forward along the gun from the default barrel tip.
 * [0] GoldenEye's guns, [1] GoldenEye X's. The KF7 default is the user's
 * headset calibration (2026-10-05). Saved INI fits override these defaults.
 */
float VrMuzzleTrim[2][GEVR_MAX_WEAPONS][3] = {
    [1] = { [8] = { 4.07f, 2.87f, -7.23f }, [5] = { 0.08f, 0.32f, -0.32f }, /* GE-X ITEM_AK47 / KF7 */
            [24] = { 0.15f, -0.23f, -2.39f } }, /* GE-X grenade launcher (2026-10-06) */
};
/*
 * Bean's models (MODS) keep Gun fit's own set too, as GoldenEye X's do (user,
 * 2026-10-12: the two-handed hold sat low on them): the gun, the two-handed
 * hold, the reload grab, the scope lenses and the barrel tips. The gun and
 * the holds are the user's, fitted in the headset on Bean's own holding arm
 * (2026-10-12); the reload grab, scopes and barrel tips start as GoldenEye's,
 * and an ini with none of them yet takes the player's GoldenEye ones
 * (vr_settings.cpp).
 */
float VrBeanGunOff[3] = { 2.9164f, -0.0594f, -13.1776f };
float VrBeanGripTrim[2][6] = {
    { 1.96f, -8.58f, -2.20f, -4.4f, 0.0f, -17.4f },   /* handguns */
    { 2.04f, 0.79f, 11.90f, 32.9f, 0.0f, 85.3f },     /* long guns */
};
float VrBeanReloadGrab[3] = { 0.0000f, -7.0000f, -8.0000f };
/* Bean guns' removable magazines (gun.c gevrBeanMagFit), by item: [0] the
 * magazine in the off hand (cm right, up, back of its grip), [1] the well's
 * mouth on the gun from where the mesh has it (unfitted: the mesh's own),
 * [2] the magazine in the primary hand, reloading a gun held in the other
 * with the primary hand bare (bondview2.c gevrReloadSupportGun): that hand
 * holds it differently, so it has its own. The held places are the hand's,
 * wherever the magazine is held from: the PP7's, headset fits 2026-11-18 (the
 * off hand) and 2026-11-22 (the primary hand), for every gun until its own
 * is fitted. GoldenEye's own models share these. */
#define BEAN_MAG_HELD { { 0.5470f, 6.2007f, -18.4547f }, { 0.0f, 0.0f, 0.0f }, { 1.4385f, 1.7183f, -9.3899f } }
/* the fits as they ship, kept apart so a save writes only the ones fitted
 * (vr_settings.cpp): an unfitted gun takes a later build's default */
#define BEAN_MAG_FITS { \
    [4] = BEAN_MAG_HELD,    /* PP7 (and the silenced, silver and gold ones) */ \
    [6] = BEAN_MAG_HELD,    /* DD44 */ \
    [7] = BEAN_MAG_HELD,    /* Klobb */ \
    [8] = BEAN_MAG_HELD,    /* KF7 */ \
    [9] = BEAN_MAG_HELD,    /* ZMG */ \
    [10] = BEAN_MAG_HELD,   /* D5K (and the silenced one) */ \
    [12] = BEAN_MAG_HELD,   /* Phantom */ \
    [13] = BEAN_MAG_HELD,   /* AR33 */ \
    [14] = BEAN_MAG_HELD,   /* RC-P90 */ \
    [15] = BEAN_MAG_HELD,   /* shotgun: a shell */ \
    [16] = BEAN_MAG_HELD,   /* automatic shotgun: a shell */ \
    [17] = BEAN_MAG_HELD,   /* sniper rifle */ \
    [18] = BEAN_MAG_HELD,   /* Cougar: its cylinder */ \
    [24] = BEAN_MAG_HELD,   /* grenade launcher: its drum */ \
    [25] = BEAN_MAG_HELD,   /* rocket launcher: a rocket */ \
}
float VrBeanMagFits[64][3][3] = BEAN_MAG_FITS;
const float VrBeanMagFitsDefault[64][3][3] = BEAN_MAG_FITS;
#undef BEAN_MAG_FITS
#undef BEAN_MAG_HELD
float VrBeanScopeFit[4][4];
float VrBeanMuzzleTrim[GEVR_MAX_WEAPONS][3];
/* Where the off hand takes a gun to rack it (gevr_rack.h; Gun fit's reload mode, the left
 * grip): cm right, up and back of the gun hand's grip, by Gun fit's look (GoldenEye's,
 * GoldenEye X's, Bean's) and item; all zero: not set, the guess (bondview2.c gevrRackPlace). */
float VrRackFit[3][64][3];
/* each gun's own place in the hand and two-handed hold, once Gun fit moves
 * them: [0] GoldenEye's models, [1] Bean's (port/include/gevr_scope.h).
 * Bean's start as the user's, fitted in the headset (2026-10-12), by item:
 * the PP7 4 (its silenced, gold and silver kin share it), DD44 6, Klobb 7,
 * KF7 8, ZMG 9, D5K 10 (and its silenced), Phantom 12, AR33 13, RCP90 14,
 * shotgun 15, automatic shotgun 16, sniper rifle 17, Cougar 18, golden gun
 * 19, Moonraker laser 22, grenade launcher 24. The unarmed hand (1, the fist)
 * is the user's too, both looks, fitted in the headset 2026-11-22 for the
 * primary hand reloading a gun held in the other (ini GunFitFist). */
float VrGunOffPer[2][GEVR_MAX_WEAPONS][3] = {
    [0] = {
        [1] = { 1.2f, -0.4f, -5.8f },
    },
    [1] = {
        [1] = { 1.6901f, -1.3318f, -5.8809f },
        [4] = { 2.9164f, -0.1001f, -13.1776f },
        [8] = { 2.9164f, -0.0594f, -13.1352f },
        [17] = { 2.9818f, 0.0549f, -20.5970f },
    },
};
float VrGripTrimPer[2][GEVR_MAX_WEAPONS][6] = {
    [1] = {
        [4] = { 2.17f, -9.12f, -3.11f, 2.3f, 29.2f, 12.9f },
        [6] = { 3.02f, -9.03f, -2.23f, 6.1f, 24.4f, 12.7f },
        [7] = { 1.90f, -4.27f, 8.81f, 46.8f, -1.6f, 78.4f },
        [8] = { 2.60f, -5.26f, 8.35f, 42.1f, 2.8f, 73.7f },
        [9] = { 0.88f, -7.64f, 1.04f, 54.5f, 17.0f, 79.4f },
        [10] = { 2.47f, -7.89f, -0.17f, 28.6f, 33.9f, 39.9f },
        [12] = { 2.82f, -11.31f, 12.86f, 2.2f, 42.5f, 16.4f },
        [13] = { 3.07f, -3.92f, 9.47f, 44.2f, -4.7f, 78.2f },
        [14] = { 1.13f, -8.83f, -1.76f, 41.6f, 21.2f, 69.3f },
        [15] = { 2.53f, -7.22f, 10.84f, 40.8f, 0.0f, 85.3f },
        [16] = { 2.26f, -7.70f, 11.32f, 37.8f, 0.0f, 85.3f },
        [17] = { 1.97f, -3.21f, -0.58f, 53.7f, 3.4f, 102.3f },
        [18] = { 2.82f, -8.99f, -0.57f, 7.5f, 24.2f, 15.4f },
        [19] = { 2.50f, -8.91f, -2.04f, 8.1f, 24.8f, 17.7f },
        [22] = { 3.28f, -4.40f, 7.33f, 42.3f, 8.9f, 80.0f },
        [24] = { 2.04f, -7.76f, 11.90f, 52.9f, 0.0f, 85.3f },
    },
};
unsigned char VrGunOffPerSet[2][GEVR_MAX_WEAPONS] = {
    [0] = { [1] = 1 },
    [1] = { [1] = 1, [4] = 1, [8] = 1, [17] = 1 },
};
unsigned char VrGripTrimPerSet[2][GEVR_MAX_WEAPONS] = {
    [1] = {
        [4] = 1, [6] = 1, [7] = 1, [8] = 1, [9] = 1, [10] = 1, [12] = 1, [13] = 1,
        [14] = 1, [15] = 1, [16] = 1, [17] = 1, [18] = 1, [19] = 1, [22] = 1, [24] = 1,
    },
};
int gevrMuzzleFitting = 0;
int gevrGunHandFitting = 0;   /* Gun fit moves GE-X's own gun hand on the gun (X), for bondview2.c and gun.c */

/* --- Runtime state ------------------------------------------------------- */

bool vr_init_done      = false;  /* set once the VR subsystem has come up */
bool vr_leftHasWeapon  = false;  /* the off hand is currently holding the weapon */
int  weaponnum         = 0;      /* weapon currently held, as the VR code sees it */

/*
 * Perfect Dark's extended options menu tracks which player's settings are being
 * edited. vr_settings.cpp reads it; the menu itself (port/src/optionsmenu.c) is
 * Perfect Dark's and is excluded from the build, so this stays at player one.
 */
int g_ExtMenuPlayer = 0;

/*
 * Whether the weapon is held with both hands.
 *
 * Perfect Dark's port answers this from its own weapon ids. GoldenEye has a
 * different weapon set, so the mapping has to be written against GoldenEye's
 * ids rather than renamed - the same work the recoil table in vr_input.cpp is
 * waiting on. Until then no weapon is two-handed, which is the behaviour the
 * one-handed path already handles.
 */
bool VrTwoHandsGun(int weaponnum)
{
	(void)weaponnum;
	return false;
}

/*
 * Entry point for Perfect Dark's extended options menu, called from video.c.
 * That menu is built on Perfect Dark's menu system and is excluded from the
 * build; GoldenEye needs its own before there is anything to initialise.
 */
void optionsMenuInit(void)
{
}

/* Model-specific fits; D5K silenced shares item 10. Missing INI keys keep these defaults. */
float VrGexWeaponFits[64][10][3] = {
    [1] = {{4.6000f,2.4000f,-8.5000f},{0.0000f,0.0000f,0.0000f},{0.0000f,0.0000f,0.0000f},{0.0000f,0.0000f,0.0000f},{0.0000f,0.0000f,0.0000f},{0.0000f,0.0000f,0.0000f},{0.0000f,0.0000f,0.0000f},{2.3500f,1.0328f,-1.6496f},{-162.3683f,155.4807f,178.0168f}}, /* fist: headset gun hand fit 2026-10-07 (evening) */
    [23] = {{-11.9871f,2.0760f,-16.7449f},{0.0000f,0.0000f,0.0000f},{0.0000f,0.0000f,0.0000f},{0.0000f,0.0000f,0.0000f},{0.0000f,0.0000f,0.0000f},{0.0000f,0.0000f,0.0000f},{0.0000f,0.0000f,0.0000f},{2.0238f,0.6595f,-3.4466f}}, /* watch items: the right palm on the fitted PP7's; gun hand headset fit 2026-10-07 */
    [2] = {{3.4710f,1.1003f,3.5348f}}, /* knives: palm aligned to the fitted KF7's, initial */
    [26] = {{4.2795f,1.3928f,4.5162f},{0.0000f,0.0000f,0.0000f},{0.0000f,0.0000f,0.0000f},{0.0000f,0.0000f,0.0000f},{0.0000f,0.0000f,0.0000f},{0.0000f,0.0000f,0.0000f},{0.0000f,0.0000f,0.0000f},{-0.5229f,1.1656f,0.4464f},{2.3233f,-3.7653f,2.3402f},{-0.0077f,0.0000f,0.0000f}}, /* grenade: headset item fit 2026-10-07 */
    [27] = {{1.4880f,2.6146f,-7.3449f}}, /* timed mine, initial */
    [28] = {{1.4880f,2.6146f,-7.3449f}}, /* proximity mine, initial */
    [29] = {{-1.8157f,3.5317f,-9.2842f},{0.0000f,0.0000f,0.0000f},{-3.4768f,-0.5425f,-1.3033f},{-67.3056f,23.6638f,-8.4990f}}, /* remote mine; its detonator watch in the off hand (support rows): headset fit 2026-10-07 */
    [34] = {{1.4880f,2.6146f,-7.3449f}}, /* plastique: the timed mine's, initial */
    [31] = {{1.9638f,0.7885f,-6.0305f}}, /* taser: palm aligned to the fitted KF7's, initial */
    [6] = {{0.4788f,4.3729f,-9.3953f},{-8.8699f,-13.2398f,7.5154f},{1.5400f,-0.1100f,6.1300f},{-14.3000f,-36.7000f,8.8000f},{1.2300f,5.2700f,1.6900f},{0.0000f,0.0000f,0.0000f},{0.0858f,-1.5527f,1.1315f}}, /* DD44: installed magazine headset fit 2026-11-15 (base below the grip) */
    [4] = {{0.0000f,0.0000f,0.0000f},{0.0000f,0.0000f,0.0000f},{0.0000f,0.0000f,0.0000f},{0.0000f,0.0000f,0.0000f},{0.0000f,0.0000f,0.0000f},{0.0000f,0.0000f,0.0000f},{0.3627f,-1.5315f,0.9290f}}, /* PP7 family: installed magazine headset fit 2026-11-15 (base below the grip); its other fits are VrGexPp7* */
    [7] = {{2.4745f,2.6738f,-8.4976f},{-12.1534f,-6.8046f,3.6830f},{17.8745f,2.4844f,5.5687f},{24.3048f,-12.4422f,-76.1620f},{0.2536f,3.4809f,1.9681f},{-0.2045f,0.5283f,0.5684f},{0.0000f,0.0000f,0.0000f}},
    [8] = {{0.0000f,0.0000f,0.0000f},{0.0000f,0.0000f,0.0000f},{0.0000f,0.0000f,0.0000f},{0.0000f,0.0000f,0.0000f},{0.0000f,0.0000f,0.0000f},{0.0000f,0.0000f,0.0000f}},
    [9] = {{1.9459f,2.3827f,-8.3047f},{-8.8925f,-10.5493f,4.2224f},{10.2462f,0.5458f,5.9836f},{0.5295f,-29.1067f,-42.9358f},{0.0028f,0.0000f,1.7100f},{-0.1512f,-1.9467f,0.0415f},{0.0000f,0.0000f,0.0000f}},
    [10] = {{3.0861f,1.3847f,-19.4238f},{-8.9007f,-9.7985f,4.6520f},{0.0000f,0.0000f,0.0000f},{0.0000f,0.0000f,0.0000f},{0.0000f,0.0000f,0.0000f},{0.0000f,0.0000f,0.0000f}},
    [12] = {{3.6020f,1.2565f,-19.2300f},{-9.4191f,-10.0058f,6.3455f},{0.0000f,0.0000f,0.0000f},{0.0000f,0.0000f,0.0000f},{0.0000f,0.0000f,0.0000f},{-2.0765f,1.9985f,0.5825f},{-2.1285f,1.0949f,0.8763f}},
    [13] = {{3.6147f,1.3828f,-19.1331f},{-9.4418f,-9.0044f,6.4789f},{4.4486f,-0.1748f,-0.1474f},{0.0000f,0.0000f,0.0000f},{-5.6976f,4.9249f,6.2176f},{0.6024f,-0.1363f,0.6389f},{0.0000f,0.0000f,0.0000f}},
    [14] = {{2.426499f,-0.191122f,-17.002609f},{-11.7789f,-0.8653f,13.1938f},{0,0,0},{0,0,0},{1.2670f,8.2710f,-8.3611f}},
    [17] = {{6.1709f,2.5385f,-15.5216f},{-9.9295f,-10.7048f,0.8858f},{0.0000f,0.0000f,0.0000f},{0.0000f,0.0000f,0.0000f},{-1.3083f,5.2604f,2.8389f},{0.0000f,0.0000f,0.0000f},{0.0000f,0.0000f,0.0000f}},
    [22] = {{0.1611f,3.6073f,-8.5647f},{0.0000f,0.0000f,0.0000f},{0.5847f,-0.1097f,6.3322f},{-1.1813f,-40.9310f,-0.4716f},{0.0000f,0.0000f,0.0000f},{0.0000f,0.0000f,0.0000f},{0.0000f,0.0000f,0.0000f}},
    [15] = {{2.307075f,2.768407f,-20.009436f}},
    [16] = {{2.307075f,2.768407f,-20.009436f}},
    [25] = {{1.3591f,-0.3056f,-17.8129f},{-11.1379f,-2.7505f,36.0274f},{23.8084f,5.1718f,9.5193f},{-2.3728f,-17.0255f,-15.0149f},{1.6822f,12.4943f,-0.1565f},{0.0577f,0.2809f,10.2066f},{0.0000f,0.0000f,0.0000f}},
    [18] = {{0.9652f,3.4521f,-8.4026f},{-10.8169f,1.0130f,-12.8773f},{2.6120f,0.7110f,8.2267f},{5.4308f,-36.9894f,-0.4886f},{-0.0235f,0.8383f,-0.3653f},{0.0000f,0.0000f,0.0000f},{0.0000f,0.0000f,0.0000f}}, /* Cougar: headset fit 2026-10-06 */
    [24] = {{-0.3676f,2.1240f,-14.2586f},{-10.1756f,-5.2829f,-8.0162f},{30.5425f,-1.9693f,5.9495f},{41.8603f,-36.9894f,-75.5737f},{0.1039f,0.4432f,-1.9243f},{-4.2139f,2.0370f,-0.6997f},{0.0000f,0.0000f,0.0000f},{0.0000f,1.9950f,9.3500f},{0.0000f,0.0000f,0.0000f}}, /* grenade launcher: headset fit 2026-10-06, gun hand included */
    [19] = {{0.1611f,3.6073f,-8.5647f},{0.0000f,0.0000f,0.0000f},{-2.2736f,0.8682f,6.7402f},{5.4308f,-36.9894f,-0.4886f},{0.0000f,0.0000f,0.0000f},{0.0000f,0.0000f,0.0000f},{0.0000f,0.0000f,0.0000f}},
};

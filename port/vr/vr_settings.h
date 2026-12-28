
#define VR_INI_PATH "goldeneye-vr.ini"
#include "gevr_watch_status.h"
#include "gevr_bodyslot.h"
extern int VrManualReloading;
extern float VrBeanMagFits[64][3][3];   /* Bean guns' magazines (gun.c gevrBeanMagFit) */
extern const float VrBeanMagFitsDefault[64][3][3];   /* ... as they ship: a save writes the others only */
extern bool VrlaserDotForALL;
extern bool inputRumbleSupported(int playernum);
extern int g_ExtMenuPlayer;
extern float XrFov;
extern float VrStereoCrosshair;
#define HUD_STEREO_DEPTH_MIN 0.0f
#define HUD_STEREO_DEPTH_MAX 4.0f
extern bool VrSeatedMode;
extern int VrMotionThrowing;
extern float VrMotionThrowPitch;
extern float VrMotionThrowGazeAssist;
extern float VrMotionThrowStrength;
extern bool VrWeaponRecoil;
#define WORLDSCALE_MIN    0.50f
#define WORLDSCALE_MAX    1.50f
extern float VrSetWorldScale;
extern int VrPauseHub;

// GoldenEye: how gameplay is shown. 0 = always on the virtual screen (flat),
// 1 = true stereo in first-person play; menus, cutscenes and the watch stay on
// the screen either way. Hold the right stick click to switch in game.
#define VR_PLAYMODE_SCREEN 0
#define VR_PLAYMODE_STEREO 1
extern int VrPlayMode;
/* 1 = Project Bean characters, guns, rooms and skies when those files are installed.
 * Saved as XblaVisualsMode. Hold one grip and the right stick click to switch. */
extern int VrBeanModels;
/* With Bean on, the pictures Bean leaves at the cartridge's come from the HD + AI
 * (or HD) pack when one is installed. Saved as BeanFillTextures. */
extern int VrBeanFillTextures;
/* With Bean on, the Community Edition's files are read before the release's, once
 * the player has applied its updater (gevr_bean_ce.c). Saved as BeanCommunityEdition. */
extern int VrBeanCommunityEdition;
/* Mods: Wreck's blood patch - a guard's hit puffs are the red sparks Rare left
 * in the game (chr.c chrCreateHitPuffs). Saved as BloodPatch. */
extern int VrBloodPatch;
/* Mods: Oddjob's hat in place of the throwing knife, from the player's own
 * Nightfire capture (port/src/gevr_oddjobhat.c). Saved as OddjobHat. */
extern int VrOddjobHat;
extern int VrRagdolls;
extern int VrDismemberment;
extern float VrDismemberDamage;
extern int VrDismemberChance;
extern int VrMicMuted;
extern int VrVoiceTalk;        // Talk: 0 open mic, 1 push to talk, 2 toggle (net_voice.c)
extern int VrTalkGesture;      // a headset's Talk: 0 the off hand at the mouth, 1 the gun hand, 2 either, 3 none
extern int VrMuteOthers;       // Mute everyone: the other players' voices silent here (net_voice.c)
extern float VrMasterVolume;   // the whole output, 0..1, under audio.c's fixed headroom
extern float VrMusicVolume;
extern float VrVoiceVolume;
extern float VrSfxVolume;
extern int VrMenuSounds;       // the menus' clicks and beeps, the watch's too (gevr_menusound.h)
extern char VrPlayerName[16];  // multiplayer name, up to 15 characters (launcher "Your name")
extern char VrGuestName[3][16]; // online split-screen guest names (seats 2..4)
extern int VrMpOutfit[4], VrMpHead[4];   // the look over each seat's character (gevr_look.c): 0 its own, else 1 + a list index
extern int VrMpHands[4];   // each seat's first-person sleeves (gevr_look.h GEVR_HANDS_*): 0 Auto, the outfit's else the mission's (#405)
#define VR_FACES 10                       // the saved faces (gevr_photo.h GEVR_FACES)
extern char VrFaceName[VR_FACES][16];     // each saved face's name; empty: a free place
extern int VrFaceChr[VR_FACES], VrFaceOutfit[VR_FACES], VrFaceHead[VR_FACES];   // the look it wears
extern int VrFaceHands[VR_FACES];   // ... and the hands
extern int VrSeatFace[4];                 // the face each seat wears (MpFace, Guest2Face..), -1 none
extern int VrOthersFaces;                // FACE's Others' faces: other players' photos drawn (step 6c), 1 by default
extern int VrGuestChr[3];       // online split-screen guest characters (seats 2..4)
extern int VrGuestLoadout[3][4]; // online split-screen guest loadouts (seats 2..4)
#ifdef __cplusplus
extern "C"
#endif
void vrSyncGuestSeatConfigs(void);   // the guests' names, characters and kits to the seats (also the Names page, gevr_online.c)
// The multiplayer page's choices, kept between runs (the launcher restarts the app).
// Stage is a LEVELID; sets, scenario, length, health are net_match.c indices;
// the guns are ITEM_IDS values; the favorites are bitmasks over net_match.c's lists.
// VrMpVisibility: 0 public, 1 private, 2 friends only (listed to the host's friends).
extern int VrMpStage, VrMpWeaponSet, VrMpChr, VrMpVisibility, VrMpVrOnly, VrMpHideFlat;
extern int VrMpHandReloadOnly, VrMpHideButton;   // the host's "Hand reload only"; the Join list's filter
extern int VrMpFaces;                            // host: the Faces rule, players' photo faces drawn (default on)
extern int VrMpDropWeapon;                       // host: allow dropping held weapons in Co-op & Horde (default on)
extern int VrMpAllowSpectators;                  // host: allow permanent voluntary spectators (default on)
extern int VrMpMusic;                            // host: the match's music (net_rules.h NET_MUSIC_*), the Practice page's too
// The Join page's server choice (0 all games, 1 dedicated servers, 2 player-hosted,
// 3 a custom server) and the custom servers typed there, "host[:port]" joined by ';'.
extern int VrMpServerFilter;
extern char VrMpCustomServers[512];
// Friends page (vr_friends.cpp): what friends see, and whether the restore code was noted.
extern int VrFriendsShowDetail, VrFriendsAppearOffline, VrFriendsRestoreNoted;
extern int VrFriendsSidebar;
extern int VrFriendsSearchable;   // "Show me in search": others find this player by name   // the launcher's friends sidebar open (1) or folded to a strip (0)
extern int VrMpVoiceMode;
extern int VrMpFriendlyFire;
extern int VrHordeFriendlyFire;
extern int VrHordeStage;
extern int VrHordeStartWave;
extern int VrPracticeMode;
extern int VrHordeHouse;
extern int VrHouseDepth;   /* the house's Depth occlusion (vr_openxr.cpp vr_envdepth_frame, gevr_envdepth.h) */
extern int VrHouseStairs;  /* the house's stairs warning (gevr_house_drop.h) */
extern int VrHouseWarned;  /* the house's safety warning accepted */
extern int VrHostEqualization, VrHostLatencyCapMs;
extern int VrMpFunFlags, VrMpGunSize;
extern int VrPracticeCheats;   /* the Practice page's Cheats: NET_FUN_DK/PAINTBALL/NO_RADAR, NET_PRACTICE_TURBO */
extern int VrMpMaxPlayers; // the host's player count, 2..8 on any stage
extern int VrMpBotMode, VrMpBotCount, VrMpBotDifficulty; // bots: NET_BOT_OFF/FILL/FIXED, 1..7, NET_BOT_MEAT..DARK
extern int VrMpBotFace;                  // Bots' face: 0 their own characters, else every bot in saved face N - 1
extern int VrMpBotPersonality;           // All personalities: NET_PERS_NORMAL..NET_PERS_VENGEFUL (net_game.h)
extern int VrMpBotLook[7], VrMpBotPers[7]; // bot N's own: 0 All looks/All personalities; a look 1 + a face or 100 + a character; 1 + a personality
extern int VrDetailedGuns;   // guards and other players hold the first-person gun models (#95); 0 = the game's own
extern int VrGexGuns;        // GoldenEye X's first-person models (guns, items, hands, the watch arm) from data/gex.z64
extern int VrCampaign;       // 0 GoldenEye, 1 Goldfinger 64, 2 Tomorrow Never Dies, 3 Mirror Mode, 4 Mario Characters. The retail ROM stays put.
extern char VrCampaignMod[33]; // a mod campaign's id (gevr_modpack.h), played on VrCampaign's cartridge; empty: none
extern char VrCampaignModNext[33];   // with VrCampaignModNextSet: the mod chosen while the game runs ("" none),
extern int VrCampaignModNextSet;     // saved as CampaignMod, played from the next start (as VrCampaignNext)
extern int VrCampaignNext;   // one chosen while the game runs (-1 none): saved as Campaign, played from the next start
extern int VrMpScenario, VrMpLength, VrMpHealth, VrMpDual, VrMpLoadouts, VrMpNextRound;
extern int VrMpHandicaps;       // the host's Handicaps rule: each player picks their own health
extern int VrMpLobby;           // the host's Lobby rule: the pre-match lobby before each match
extern int VrMpWarmup;          // the practice after the lobby's START (NET_WARMUP_RULE_*)
extern int VrMpCustom[4];       // the host's custom set
// Co-op (NET_MODE_COOP): the mode, the mission's LEVELID and the solo difficulty (0..3).
extern int VrMpMode, VrMpMission, VrMpDifficulty;
extern int VrMpLoadout[4];      // this player's spawn guns
extern unsigned long long VrMpFavStages;
extern unsigned VrMpFavSets;
// GoldenEye comfort vignette strength while moving in stereo, 0 = off .. 1.
extern float VrComfortVignette;
// Movement in the headset: 0 the stick walks, 1 it aims a teleport (gevr_teleport.c).
extern int VrTeleport;
// Being hit in stereo (issue #95). VrNoKnockback: 1 = a hit doesn't push you
// (the default). VrNoHitstun: 1 = the trigger still fires while the hit
// shows. VrDamageFlash: 0 = no red flash.
extern int VrNoKnockback, VrNoHitstun, VrDamageFlash;
// Third person in the flat-screen mode (issue #230): on/off, and the camera's
// offset from the eye in world units: back, up, right shoulder.
extern int VrThirdPerson, VrThirdPersonDist, VrThirdPersonHeight, VrThirdPersonSide;
#define THIRDPERSON_DIST_MIN 60
#define THIRDPERSON_DIST_MAX 300
#define THIRDPERSON_HEIGHT_MIN -40
#define THIRDPERSON_HEIGHT_MAX 80
#define THIRDPERSON_SIDE_MIN -80
#define THIRDPERSON_SIDE_MAX 80
// Preferred display refresh rate in Hz; 0 = Auto (no app preference).
extern int VrRefreshRate;

// Your standing EYE height in cm -- where your eyes are off the floor, roughly
// 13 cm below the top of your head, not your stature. That is what the headset
// reports and what the game's own vv_eyeheight means. It is the reference
// physical crouching is measured against, and in character-height mode it maps
// your stand onto the character's stand.
#define PLAYERHEIGHT_MIN  130.0f
#define PLAYERHEIGHT_MAX  200.0f
extern float VrPlayerHeight;

// false: your real height carries into the game -- your eyes sit where your own
// eyes are whatever body you are wearing. true: you take the height of the
// character you are playing, so Elvis is short and Mr Blonde towers.
extern bool VrMatchCharacterHeight;
extern float VrUseSnapTurn;
// Smooth turning, degrees per second (GEVR PC vr443's turn speed).
#define SMOOTHTURN_MIN  45
#define SMOOTHTURN_MAX  240
#define SMOOTHTURN_STEP 15
extern int VrSmoothTurnSpeed;
// NET_MOVE_* indices, independent solo and host preferences; 0 = 100%.
extern int VrMovementSpeed, VrMpMovementSpeed;
// GEVR PC's grip gestures, one toggle each (vr_settings_defaults.c). Grabbing within
// reach is always on; the hip holster gave way to body slots (test.22).
extern int VrGestureGripUse, VrGestureMineGrab;
// Force pull (docs/force-pull.md): the pull, a guard's gun included, with its halo and line.
extern int VrForcePull;
// Body slots (gevr_bodyslot.h): on/off, draw what they hold, zone size 0..2,
// and each slot's fitted centre (cm below the eye, out, ahead; 0 0 0 default).
extern int VrBodySlots, VrBodySlotShow, VrBodySlotSize;
extern float VrBodySlotFit[GEVR_BODY_SLOTS][3];
extern int VrPerWeaponRecoil;   // PD VR's per-weapon recoil table
extern int VrMinesStickToGuards; // thrown mines stick to guards (GEVR PC vr450.2)
extern int VrBodiesStay;        // bodies kept: 0 (original fade), 12 or 24
// GoldenEye solo/PvE host companion; next mission or Horde retry. Weapon 0..9,
// aggression 0 cautious / 1 normal / 2 aggressive; health/damage in percent.
extern int VrAlly, VrAllyWeapon, VrAllyAggression, VrAllyHealth, VrAllyDamage, VrAllyInvincible;
extern int VrFastReinforcements; // solo difficulty preference; off by default
extern int VrCoopFastReinforcements; // host's co-op preference; off by default, separate from solo
extern bool VrTwoHandAim;       // two-handed weapons aim along the line between both controllers
extern int VrStickClickToCrouch;
extern int VrAimNoLean;         // aiming keeps the move stick moving: no lean, no duck (issue #81)
extern int VrAimSight;          // stereo: crosshair while a grip aims (1) or never (0)
extern int VrLeftHandedMode;
extern int VrSwapJoysticks;
extern int VrAimSteady;         // gun-hand steadying: 0 off, 1 low, 2 high (issue #7)
extern int VrTouchModel;        // watch Controls page: 0 the headset's controllers, 1..4 Quest 1, 2, Touch Plus, Pro
extern int VrShowStats;         // troubleshooting readout in game
extern int VrSpeedrunTimer;     // the mission time on the HUD, to the hundredth (gevr_speedrun.c)
extern int VrGhostRace;         // race your best run of the mission as a see-through Bond (gevr_ghost.c)
extern int VrLiveSplit;         // the mission clock to LiveSplit's TCP server (gevr_livesplit.c)
extern char VrLiveSplitHost[64]; // its computer's address; empty: this one
extern int VrWatchCompanion;    // the HUD to the Apple Watch app, itself or through an iPhone (gevr_companion.c)
extern int VrSpaceWarp;         // Application SpaceWarp: 1 on, 0 off, -1 on while Bean is, at 120 Hz
extern int VrResetRenderScale;  // the test build's RenderScale key was read: scale back to 1
extern int VrEyeMsaa;           // eye images' anti-aliasing: 1 off, 2 samples (live)
extern float VrRenderScale;     // Resolution: eye images over the headset's size, next start; 0 = the config's
extern int VrTextureAniso;      // anisotropic filtering of HD pack and Bean pictures: 1 off, 2..16 (live)
extern int VrVolumetricExplosions; // 1 = analytical 3D volumetric smoke and explosions, 0 = classic flat sprites (live)
extern int VrDynamicLights;     // #386: 0 off, 1 explosions light the world, 2 all light sources (live)
extern int VrFog;               // 1 the levels' own fog (default), 0 none (live)
extern int VrCpuLevel;          // CPU performance level asked at session start: -1 none, 0..2
extern int VrBatTwoHand;        // the glove-held rifle bat with both hands: 0 wrist together/line apart, 1 the line
extern unsigned long long VrCheatMask; // launcher cheats: bit n = CHEAT_IDS n
extern int VrGunSizeCheat;      // VR fun cheat: 0 normal, 1 tiny, 2 big guns
extern int VrUnlockAll;         // every mission, 007 mode and every cheat unlocked (issue #54)
extern int VrGunFitArmed;       // launcher "Gun fit...": fit the gun in the next level (not saved)
extern int VrHideArms;
extern int VrRemoteArms;   // remote VR players' arms (#423): 0 = Character IK (default), 1 = Floating

extern float VrHudDistance;
#define HUD_DISTANCE_MIN 0.30f
#define HUD_DISTANCE_MAX 2.0f

// VR hand/gun placement. Defined in bondgun.c. These are the only values still worth varying per
// player -- everything else about the placement is measured and baked. There is deliberately no
// menu UI for them; they live in goldeneye-vr.ini and vrSettingsSave() documents each one.
extern float VrGunOffX;         // grip fit trim in the controller frame, game units
extern float VrGunOffY;
extern float VrGunOffZ;
extern float VrGripTrim[2][6];  // two-handed hold's hand trim: [handgun, long gun][dx dy dz rx ry rz]
extern float VrGexGunOff[3];    // the same two for GoldenEye X's models, which sit differently
extern float VrGexGripTrim[2][6];
extern float VrBeanGunOff[3];      // and for Bean's models (scope and barrel tip: gevr_scope.h)
extern float VrBeanGripTrim[2][6];
extern float VrBeanReloadGrab[3];
extern float VrReloadGrab[2][3];   // Hand reload: the magazine from the gun hand's grip, GE / GE-X
extern float VrReloadBelt[3];      // the belt: below the eye, out, ahead
extern float VrGexHeldMag[3];      // a GE-X magazine's palm from the off hand's grip
extern float VrGexWatch[4];        // the watch on GE-X's left wrist: cm ahead, up, out; its size
extern float VrGexOffRot[3];       // GE-X's off hand turned about its palm: degrees about the grip's x, y, z
extern float VrGexForeHold[3];     // GE-X's two-handed hold on the gun: cm forward, up, out
extern float VrGexBatFit[9][3];    // the rifle butt as a bat: the rifle on the fist, the hand's place, its turn, the off hand's place, its turn; [5] Bean's rifle on the fist, [6] GoldenEye's own; [7], [8] their end in the off hand
extern float VrGexWeaponFits[64][10][3];
extern float VrGexPp7Grab[3], VrGexPp7Support[3]; // shared by both PP7 variants
extern float VrGexPp7GunOff[3];
extern float VrGexPp7SupportRot[3]; // pitch, yaw, roll in degrees about the supporting palm
extern float VrGexKf7MagOff[3], VrGexPp7MagOff[3]; // held magazine only: cm right, up, back
extern float VrGexKf7WellOff[3], VrGexPp7WellOff[3]; // well target only: cm right, up, back on gun
extern float VrArmElbowTuck;    // 0..1, how tightly the elbow is pinned toward the body
extern float VrArmBodyFollow;   // how fast the smoothed torso yaw chases the head (spin comfort)
extern int   VrFistClench;      // a free or unarmed GE-X hand closes while its grip is squeezed (gun.c)
extern int   VrAutoSwitchKeepMs; // ms after an out-of-ammo switch that a cycle tap keeps its gun, 0 = off (bondview2.c)
extern float VrFistClenchAmt;   // runtime 0..1 clench amount of the off hand (not persisted)
#ifndef GEVR_MAX_WEAPONS
#define GEVR_MAX_WEAPONS 64
#endif
#ifdef __cplusplus
extern "C" {
#endif
extern float VrMuzzleTrim[2][GEVR_MAX_WEAPONS][3]; // Muzzle / barrel tip trim in cm: [0 = GE, 1 = GE-X][item][side, up, forward]
extern int   gevrMuzzleFitting; // Live Gun Fit mode for barrel tip (not persisted)
#ifdef __cplusplus
}
#endif

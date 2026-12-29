<p align="center">
  <img src="docs/art/banner_dam.png" alt="GoldenEye VR: the classic, now in VR" width="100%">
</p>

<p align="center">
  <img src="docs/art/wordmark.png" alt="GoldenEye VR logo" width="360">
</p>

<h1 align="center">GoldenEye VR</h1>

<p align="center">
  <b>GoldenEye 007, running natively on your Meta Quest, your PC, your phone and more.</b><br>
  No streaming, no emulator: a from-source port built on the GoldenEye decompilation.
</p>

<p align="center">
  <a href="https://goldeneyevr.com"><img alt="Website: goldeneyevr.com" src="https://img.shields.io/badge/website-goldeneyevr.com-d4a017?style=for-the-badge"></a>
  <a href="https://github.com/MrSco/goldeneye-vr/releases/latest"><img alt="Latest release" src="https://img.shields.io/github/v/release/MrSco/goldeneye-vr?style=for-the-badge&color=d4a017"></a>
  <a href="https://github.com/MrSco/goldeneye-vr/releases"><img alt="Downloads" src="https://img.shields.io/github/downloads/MrSco/goldeneye-vr/total?style=for-the-badge&color=8a6d1f"></a>
  <img alt="Meta Quest 2 / 3 / 3S / Pro" src="https://img.shields.io/badge/Meta%20Quest-2%20%7C%203%20%7C%203S%20%7C%20Pro-1c1c1c?style=for-the-badge">
  <img alt="Windows, Linux, Android, iOS, Steam Frame" src="https://img.shields.io/badge/also-Windows%20%7C%20Linux%20%7C%20Android%20%7C%20iOS%20%7C%20Steam%20Frame-1c1c1c?style=for-the-badge">
  <a href="LICENSE"><img alt="MIT" src="https://img.shields.io/badge/license-MIT-2f2f2f?style=for-the-badge"></a>
</p>

<p align="center">
  <a href="#-features-at-a-glance">Features</a> ·
  <a href="#-install-it-in-5-steps">Install</a> ·
  <a href="#-other-platforms-from-v0515">Other platforms</a> ·
  <a href="#%EF%B8%8F-speedrunning">Speedrunning</a> ·
  <a href="#-goldeneye-x-optional-wip">GE-X</a> ·
  <a href="#-controls">Controls</a> ·
  <a href="#-troubleshooting">Troubleshooting</a> ·
  <a href="#-building-from-source">Build</a> ·
  <a href="#-credits">Credits</a>
</p>

---

> [!IMPORTANT]
> **Bring your own game.** This download contains **no** GoldenEye 007 game data:
> no ROM, graphics, sound, music, text or levels. You need a ROM of the
> **USA (NTSC-U)** cartridge that you own. The app reads everything it needs from that
> file on your headset. Please don't ask for ROMs, and don't share them in Issues.

> [!NOTE]
> **New in v0.5.16: speedrunning.** A mission timer to the hundredth, a ghost
> of your best run to race, online ghost boards, LiveSplit from the headset
> and a debrief stamp for run videos. It plays online with v0.5.15. See
> [the v0.5.16 notes](docs/releases/v0.5.16.md).

## ✨ Features at a glance

| Platform | How you play | Status |
|---|---|---|
| 🥽 **Meta Quest** 2, 3, 3S, Pro | Stereo VR, or a big flat or curved virtual screen | ✅ Main target |
| 🖥️ **Windows PC** | On your monitor (mouse and keyboard or a pad), or PC VR through Quest Link, Virtual Desktop or SteamVR | ✅ Released |
| 🐧 **Linux PC** | Flat and PC VR, laid out like Windows | 🧪 Experimental |
| 📱 **Android** phones and tablets | Touch controls, gyro aim or a pad | 🧪 Experimental |
| 🍎 **iPhone and iPad** | Touch controls, an iPad's mouse and keyboard (SideStore) | 🧪 Experimental |
| 🎮 **Steam Frame** | The Quest's game with the standard OpenXR loader | 🧪 Experimental |

Every platform runs the same game from **your own ROM**, with the same launcher, and joins the same online games.

**🎯 Real VR GoldenEye**
- Aim with your hand, look and lean with your head, a 3D sight and the ammo on the gun
- Bond's sleeve and watch on your arm: health, armour, radar, and the watch laser
- Gadgets, mines and knives in your hand, thrown with your arm
- Working scopes, two-handed guns, melee with either hand, shell casings
- Optional **force pull**: tug a gun out of a guard's hand or catch a grenade
- Smooth or snap turning, comfort vignette, optional teleport movement, left-handed mode, seated play

**🌐 Online, together**
- Deathmatch for up to **eight**, with **bots** for empty slots
- **Co-op campaign** and endless **Horde** for up to four, with an optional **AI ally**
- Internet lobbies (no IP addresses, no router setup), LAN, voice chat, host migration
- **Friends and invites**, optionally through **Discord**, with join links
- **Crossplay**: VR, mouse, pad and touch players together, or "VR players only"
- **Dedicated servers** with a one-line setup

**⏱️ Speedrunning**
- A **timer** to the hundredth: the game's own mission clock
- **Race your ghost**: your best run as a see-through Bond, with a live split
- **Ghost boards**: top-100 leaderboards; download anyone's run and race it
- **LiveSplit** on your PC, driven from the headset; a **debrief stamp** for run videos

**🎨 Make it look new**
- **HD textures** and an **HD + AI** upscale pack, downloaded in the launcher
- **Project Bean** visuals from the XBLA remaster (from your own copy)
- **GoldenEye X** guns, hands and hand reloading (from your own patched ROM)
- Optional **ragdolls** and dismemberment, **3D sound**, 16:9 and third person

**🗺️ More to play**
- **[Community ROM hacks](docs/rom-hack-converter.md#install-a-hack-in-the-game)** for solo and online campaign co-op. Choose a patch, hacked ROM or archive (ZIP, plus RAR and 7z on Quest and PC) in Options > Mods > Campaigns > ROM Hacks > Install from file, then select it under Campaign.
- **Goldfinger 64**, **Tomorrow Never Dies 64** and **Mirror Mode** as separate campaigns (your own patched ROMs)
- The classic **cheats**, tiny or big guns, and **unlock everything**

**🧰 Easy to live with**
- An in-VR **launcher** with everything on tabs, and an in-game panel
- **Updates in the headset** and in the PC launcher, no computer needed
- **Send a debug log** from the launcher; crash reports reach us

## 🥽 In the headset

**Two ways to play. Pick one at launch, and switch any time in game.**

| 🥽 Stereo VR | 📺 Big virtual screen |
|---|---|
| Real 3D first-person play. Look around with your head, lean and step with your body. | The whole game on a cinema-sized screen floating in front of you. |
| Aim the gun with your **right hand**. Shots leave the muzzle and go where the barrel points. | **Flat or curved** screen, any size and distance. |
| A 3D sight where your shot will land. Your ammo counter sits on the gun. | **Grab the screen** with both grips to move it anywhere. |
| Your **left arm** is Bond's own suit sleeve with his watch, keeping mission time and showing live health, armor, and multiplayer radar. The launcher offers **Off / On / Only** for wrist status and a separate **Watch gesture** toggle. | The classic experience, with no motion at all. |
| Gadgets are **in your hand**: mines, the covert modem, cameras and more, thrown from where you hold them. | **Third person** (optional, solo): tick it on the launcher's **Play** tab and the camera follows behind Bond. Aiming, the watch and the tank go back to first person. |
| The **sniper rifle's scope** shows the zoomed view in its lens, 4.4x up to 25x, with a red sight when you aim. The **Moonraker laser** has a 3x scope, and the **KF7** and **AR33** carry a magnifier at the back of their sights. | |
| **Melee with either hand**: swing your hand, a gun, the knife or the sniper rifle's butt at a guard. Sneak up on one and chop him. Hold the rifle butt with both hands and it hits twice as hard. | |
| **Force pull** (optional, WIP): point an empty hand at a gun or item up to 3.5 m away, squeeze to lock it, flick to pull it in, and grip to catch it. Pull a gun out of a guard's hand, or catch a live grenade and throw it back. A disarmed guard runs for another gun, or comes at you with his fists. | |
| The **watch laser** fires when you bring your gun hand to the watch and grip it, as Bond does in the original. | |
| Hold any gun with **both hands**: put your left hand on it and squeeze the grip. A rifle then aims along the line between your hands. | |
| Spent **shell casings** fly from the ejection port. | |
| Smooth or snap turning, and an optional **comfort vignette** for motion sickness. | |
| Optional **teleport** movement for players the stick makes ill: aim an arc with the move stick, let go to jump, flick to hop. It goes only where you could walk and is no faster than running, online too. See [teleport](docs/teleport.md). | |

Also:
- An **in-VR launcher** with **Play**, **Ghosts**, **Multiplayer**, **Controls** (**Hands**, **Gestures**, **Throwing**, **Haptics**), **Comfort**, **Screen**, **Rules** (**Game rules**, **AI ally**) and **Mods** tabs: ROM check, display mode, screen shape and size, turning, comfort, **display rate** (Auto and the headset's supported rates), **aim steadying**, a **left-handed** mode, **swap sticks**, **gun fit** (set where the gun sits in your hand), an in-game **stats** readout for troubleshooting. Cheats are in the game's own **Cheat Options** (every classic cheat, tiny or big guns, and **unlock all missions and cheats**), which Multiplayer's Host Options and Practice open for their rules too.
- **HD textures**: the launcher's **Mods** page downloads a fan-made texture pack on request and installs it in the headset:
  - *GoldenEye 007 HD* by intermissionfb and GhostlyDark (evilgames.eu, 129 MB).
  - *GoldenEye 007 HD + AI* (251 MB), our [fork](https://github.com/MrSco/GoldenEye-007-HD). It adds AI upscales of the game's own textures for the ones the pack doesn't cover yet: guards, weapons, parts of levels.

  Nothing of theirs ships with the app. New pack releases show up on the Mods page as updates.

  In game, hold **both grips + the right-stick click** to open the in-game panel, then switch **VR settings → Mods and fun → HD textures** to compare.
- **Multiplayer** (experimental): deathmatch for up to eight players, with **bots** to fill the empty slots or to play against on your own, endless Horde waves on any map for one to four, or the campaign in co-op for up to four, each in their own headset, over the internet or your Wi-Fi: browse public games, share a private code or invite your friends. See [Multiplayer](#-multiplayer-experimental).
- **Friends and invites**: the **Friends** panel beside the launcher and the in-game panel shows which friends are online and what they're playing. Find friends by name or friend code, invite them into your lobby, or join theirs. **Link Discord** there to add your Discord friends, show what you're playing on Discord, and send and take invites through it. A lobby's `goldeneyevr.com/join` link shows its code and an **Open in GoldenEye VR** button. See [Friends and invites](docs/friends-and-invites.md).
- **Optional ragdolls and limb dismemberment** (experimental): Ragdolls and Dismemberment on **Rules → Game rules**. Off by default; works in every mode, with the body count set to fade, 12 or 24. Physics and cuts are local to each headset. See [setup, limits and testing](docs/ragdolls.md).
- **3D sound**: gunfire, explosions, doors and the game's other sounds come from where they happen, through the same Steam Audio 3D audio as voice chat. A fight in the next room sounds like it's round the corner, not through the wall.
- **GoldenEye X** (optional, WIP): models and animations for every GoldenEye weapon and item, with magazines, single rounds
  and speedloaders reloaded by hand in VR, one-handed remote mines, and its arms wearing the watch, loaded from your own patched Perfect Dark ROM.
  See [GE-X setup](#-goldeneye-x-optional-wip).
- **Project Bean visuals** (optional, experimental): characters, weapons, props,
  rooms and skies downloaded from the launcher's Mods page or loaded from your
  own extracted Bean files. Select Bean alongside HD / AI; switch during play
  in the in-game panel (**both grips + hold the right-stick click**) or with one grip + right-stick click. GE-X keeps
  its first-person gear. See
  [Project Bean setup and checks](docs/project-bean.md).
- **Updates in the headset**: the launcher offers each new release, no computer needed.
- **Laser-pointer menus**: point a controller at the file and mission folders and pull the trigger.
- Menus, briefings and cutscenes play on the virtual screen in both modes.

## 🚀 Install it in 5 steps

No Developer Mode, and no computer needed. You'll need:
- your Quest, on Wi-Fi
- your GoldenEye 007 (USA) ROM file: `.z64`, `.v64` or `.n64`, 12 MB

Already set up with Developer Mode and SideQuest on your computer? See
[Install from a computer](#install-from-a-computer) instead.

### 1. Install SideQuest in your headset

SideQuest is the most popular free store for apps outside the Meta Store, and it now
installs straight from the headset.

1. In the headset, open the **Browser** and go to **`sdq.st/go`**. The SideQuest app downloads.
2. Open the browser's downloads, press the **three dots** next to the file, choose **Export**,
   and follow the prompts to install SideQuest.

SideQuest's own [video walkthrough](https://www.youtube.com/watch?v=ByWjKGKMUfM) shows each step.

### 2. Install GoldenEye VR

1. Open **SideQuest** in the headset. The first time, it's in **Library** under **Unknown Sources**.
2. Search for **GoldenEye VR** ([its SideQuest page](https://sidequestvr.com/app/62675/goldeneye-vr))
   and install it.
3. Optional: let SideQuest add GoldenEye VR to your main **Library**, so you don't have to look
   under Unknown Sources.

### 3. Copy your ROM to the headset

Put the ROM in the headset's **Download** folder:
- **From a computer:** plug the headset in with a USB-C cable (the charging cable works), put it on,
  and accept **"Allow access to data"**. On Windows, open File Explorer and go to **This PC** →
  **Quest** → **Internal shared storage** → **Download**, then drop the ROM in. On a Mac, use an
  Android file transfer (MTP) app.
- **Without a computer:** in the headset's browser, download the ROM from your own cloud storage.
  Browser downloads land in **Download**.

### 4. Start GoldenEye VR

In the headset, open **Library**, change the filter to **Unknown Sources** (or use the shortcut
SideQuest added), and start **GoldenEye VR**. The launcher opens and shows
**"No ROM yet."** That's expected.

### 5. Choose your ROM, then play

1. Press **Choose ROM file...**, open **Download**, and pick your ROM. The app copies it into its
   own folder, and the ROM line turns green: **GoldenEye 007 (USA) - OK**.
2. Pick your options and press **START**. Enjoy, 007. 🍸

> [!NOTE]
> **Don't create the app's folder yourself.** The app makes `Android/data/com.gevr.port/files/data`
> the first time it starts. A folder made by hand (or by `adb`) can belong to someone else, and the
> app then can't use it. The headset's own file browser can't see inside `Android/data` either,
> which is why **Choose ROM file...** starts from **Download**.
>
> Prefer copying straight into the app's folder? Start the app once first, then copy the ROM into
> `Android/data/com.gevr.port/files/data` from your computer and press **Look again**.
> Any file name works: the launcher recognizes the ROM and renames it for you.

### Install from a computer

The older way, with SideQuest's desktop app over a USB cable. It needs Developer Mode, a
USB-C cable (the charging cable works) and a Windows PC or Mac.

1. **Turn on Developer Mode** (one time only). Meta only lets a computer install apps once it's on.
   1. Go to **[developers.meta.com/horizon](https://developers.meta.com/horizon/)** and sign in
      with the same Meta account your headset uses.
   2. Create an **organization**. It's free: any name works, then accept the agreement. If
      Meta asks you to verify your account, do that as well.
   3. On your phone, open the **Meta Horizon** app.
   4. Go to **Devices**, pick your headset, then **Headset settings** → **Developer mode**, and turn it **on**.
   5. **Restart** the headset.
2. **Install SideQuest on your computer.** Download the desktop app from
   **[sidequestvr.com/setup-howto](https://sidequestvr.com/setup-howto)** and install it like any
   other program.
3. **Connect your Quest.** Plug the headset into your computer and **put it on**. A window asks
   **"Allow USB debugging?"**. Tick **"Always allow from this computer"** and press **Allow**.
   In SideQuest, the dot at the top-left turns **green** and shows your headset's name.
   If it stays red or orange, unplug and replug the cable, and look inside the headset for the
   prompt again.
4. **Install GoldenEye VR.** Download **`GoldenEye-VR-vX.Y.Z.apk`** from the
   **[latest release](https://github.com/MrSco/goldeneye-vr/releases/latest)**. In SideQuest, click
   the **"Install APK file from folder on computer"** icon (a box with an arrow, top right), choose
   the APK, and wait for **"All tasks completed"**. Dragging the APK onto the SideQuest window
   works too.
5. **Copy your ROM** into the headset's **Download** folder, as in [step 3](#3-copy-your-rom-to-the-headset).
   On any computer, SideQuest's **folder** icon (Manage files on the headset) works too: open
   **Download** and upload the ROM. Then carry on from [step 4](#4-start-goldeneye-vr).

> [!TIP]
> Comfortable with the command line? You can skip SideQuest:
> ```bash
> adb install GoldenEye-VR-vX.Y.Z.apk
> ```
> Start the app once so it creates its folder (a folder made by `adb` belongs to the
> USB shell, and the app then can't save its settings), then push the ROM:
> ```bash
> adb push "GoldenEye 007 (USA).z64" /sdcard/Android/data/com.gevr.port/files/data/ge.z64
> ```

### Updating

From v0.1.13 on, the launcher checks GitHub for a newer version each time it opens. When one
is out, a line above **START** says **Update available** with an **Update** button. Press it and
confirm in the window that opens. The first time, a settings window asks first: turn on **Allow from this source** and the
game comes back by itself. Your ROM and settings stay.

Coming from v0.1.12 or older, or if you'd rather not update in the headset: install the new APK
the same way as the first time. Your ROM and settings stay where they are.
**Don't uninstall first:** uninstalling deletes the app's folder, ROM included.

## 💻 Other platforms (from v0.5.15)

The same game and the same online matches outside the Quest. Each
[release](https://github.com/MrSco/goldeneye-vr/releases/latest) has the downloads. Bring your own
ROM, as on the Quest.

- **Windows PC:** `GoldenEyeVR-X.Y.Z-windows-x64.zip`. Unzip it somewhere you can write to (not
  Program Files) and put your ROM in the folder. `GoldenEyeVR.exe` plays on the screen with
  keyboard and mouse or a gamepad (F10 or the pad's Back button for the in-game panel; the zip's
  README.txt lists the keys). `Play VR.cmd` plays in a PC VR headset through your OpenXR runtime
  (Quest Link, Virtual Desktop), `Play SteamVR.cmd` through SteamVR. The PC launcher updates
  itself.
- **Experimental** (built from the same code, not yet tried on real hardware, so please
  [tell us](https://github.com/MrSco/goldeneye-vr/issues) how they run):
  - **Linux PC:** `GoldenEyeVR-X.Y.Z-linux-x64.zip`, laid out like Windows' (`play-vr.sh`,
    `play-steamvr.sh`).
  - **Android phones and tablets:** `GoldenEyeVR-X.Y.Z-android.apk` (Android 7 or newer,
    64-bit): touch controls, gyro aim or a gamepad. Hold the on-screen START for the panel.
  - **Steam Frame:** `GoldenEyeVR-X.Y.Z-steam-frame.apk` (up to 0.5.34 `-frame.apk`), the Quest's
    game for the Frame. Put your ROM in the Frame's **Downloads** folder, or beside the APK, and
    the game lists it (since 0.6.8). Not for a Quest: on a Meta headset it says so and does not
    start.
  - **Quest 1 (unsupported):** `GoldenEyeVR-X.Y.Z-quest1.apk`, the Quest's game for the
    first Quest, whose system update stopped before the Quest 3 (the Quest's APK closes at
    once there). A player ran the launcher and levels on one, but it has less power than the
    Quest 2 and isn't tested here, so it may not hold its frame rate. Bugs that happen only on it
    may not be fixed. It updates itself to the next Quest 1 APK.
  - **iPhone and iPad:** `GoldenEyeVR-X.Y.Z-ios.ipa`, unsigned: install it with
    [SideStore](https://sidestore.io/).
- **Crossplay:** flat players (mouse, pad, touch) can join VR players. A host can tick
  **VR players only**, and VR players can tick **Hide games with flat players** on the Join page.
- **Reload mode:** the lobby's Reload column shows who reloads by hand and who uses the button.
  A host can tick **Hand reload only**, and anyone can tick **Hide games with button reload** on
  the Join page. Both are off by default, so every game is listed.
- **Split screen** (from v0.5.22): GoldenEye's own 2 to 4 player split on one screen (Windows,
  Linux, Apple TV, phones and tablets), offline. Choose **Multiplayer**, then each player presses
  to join (A or Start on a pad, Enter on the keyboard); the order is the player numbers. The
  keyboard and mouse count as one player, each pad as another; the Siri Remote doesn't join.
  A pad that didn't join can **drop in mid-match** with Start: the screen splits again and they
  play at once, and stay for the next match.
- **Couch co-op** (flat builds): the campaign together on one screen. Choose **Co-op** on the
  Multiplayer screen (Multiplayer, then Co-op); one player is enough to start, and more drop in
  during a mission with Start.
  Player 1 picks the missions. It runs on your machine only and isn't listed online.

## Mirrored missions (optional)

Wreck's **Mirror Mode** is available as a separate solo campaign. Apply the
August 2017 [Mirror Mode patch](https://n64vault.com/ge-levels:mirror-mode) to your
own GoldenEye 007 (USA) ROM, then choose **Add Mirror Mode ROM...** in the
campaign dropdown beside **START**. Select **Mirror Mode (Wreck)** there to play.
Your original ROM stays installed, and Mirror Mode has its own progress save.
Online play and GoldenEye X are off for this campaign; Bean and HD packs work,
flipped with it.
See [optional campaigns](docs/rom-hacks.md) for preparation and supported versions.

## 🧩 GoldenEye X (optional, WIP)

GoldenEye X is a ROM hack of Perfect Dark. This port can read its models and animations
for **every GoldenEye weapon and item**, and its **hands, arms and watch**, as optional
replacements while you play GoldenEye:
- every gun, from the PP7 to the Golden Gun;
- the Cougar Magnum and grenade launcher;
- the knives, grenades, mines and taser.

GE-X's campaign and maps are not imported.

Keep your usual GoldenEye 007 (USA) ROM installed. For GE-X, you also need your own
**legally obtained Perfect Dark USA v1.1 / Rev 1 ROM**, in big-endian `.z64` format
(33,554,432 bytes; MD5 `e03b088b6ac9e0080440efed07c1e40f`), and the **GE-X 6a** patch
from [Wreck's N64 Vault page](https://n64vault.com/pd-multi-levels:goldeneye-x).

1. On your computer, apply `GE-X_6a_01-19-25.xdelta` to a **clean Perfect Dark v1.1**
   ROM and save the result as `gex.z64`. Preserve the original. The
   [full preparation guide](docs/gex-setup.md) covers byte-order conversion, patching
   with a GUI or Python, and checking the result.
2. Copy `gex.z64` into the Quest's **Download** folder using USB or SideQuest.
3. Open the launcher's **Mods** tab. Under **GOLDENEYE X**, press
   **Choose ROM...** and select the patched file. Look for **GoldenEye X ROM chosen.**
   The app stores it as `Android/data/com.gevr.port/files/data/gex.z64`.
4. Tick **GE-X guns, hands and watch**. It's off by default. During a mission
   you can switch it in the in-game panel (**both grips + hold the right-stick click**): **VR settings → Mods and fun → GoldenEye X**.

On the virtual screen, GE-X's own fire and reload animations play. In stereo VR you
reload by hand: **Hand reload** on **Controls → Gestures**, on by default from v0.5.26.
It works with GoldenEye X's guns, Bean's ([details](docs/project-bean.md#removable-magazines-hand-reload-wip))
and GoldenEye's own ([details](docs/hand-reload-original.md)).
- **Magazine guns.** Pull the magazine with your off hand, grip a replacement at your
  belt, and seat it in the gun.
  - B/Y drops the magazine. A removed magazine keeps its rounds until you put it back or drop it.
  - The RC-P90's magazine lifts off the top.
  - The pistols (PP7s, DD44) are not pulled: their magazine is inside the grip. B/Y drops
    it, then push a fresh one from the belt up into the grip. A grip under a pistol is support.
  - **Rack it.** A pistol, a submachine gun or a rifle that you fired dry needs a third step
    after its magazine: grip the rear of the slide (or the bolt handle) with your off hand,
    where the ring is, pull back and let go. Change the magazine before it runs dry and there
    is nothing to rack. Touching the gun to your belt skips it. Gun fit's reload page moves the
    ring: squeeze the off hand's grip where you want it. See [racking](docs/hand-reload-rack.md).
- **Shotguns, rocket launcher, Golden Gun and grenade launcher.** Grip one round at your
  belt and insert it at the gun's port. Release the grip before taking another.
  - With Bean's models a shotgun's shells are taken from the gun itself: grip the shells it
    carries (the ring), not the belt, so the hip holster is never in the way.
  - The pump shotgun is pumped for every shot: slide the hand that holds its fore-end back
    and forward. The automatic shotgun cycles itself, and is pumped once after running dry.
  - While a gun waits to be racked or pumped, the two-handed hold lets go so your front hand
    can slide; it takes the gun again by itself afterwards.
- **Cougar Magnum.** A belt grab takes a speedloader with up to six rounds. The cylinder
  swings open while you hold it, and inserting seats them all.
- **Empty guns.** Bring an empty gun to your belt to reload it directly.

See [reload and fit controls](docs/gex-setup.md#reload-and-fit-controls).

**Remote mines.** With GoldenEye X on, remote mines and their detonator are one weapon:
- Your gun hand's trigger throws or places a mine.
- With your off hand empty, pull its **trigger** to set off every remote mine you've
  placed, in the headset or on the screen.
- The Detonator leaves the weapon cycle, the wheel and the watch's list.
- Your gun hand stays on the mines while any are out.
- GE-X's left hand wears the detonator watch, which shows your health, armor and radar.

Some mission-specific items may still need their fit adjusted in the headset
(**Gun fit**, below).

No Perfect Dark ROM, patched ROM or GE-X assets ship with the app. The app imports
the file you prepare; it does not apply the patch for you. Use the Mods picker for
GE-X and the ROM section's **Choose ROM file...** for your GoldenEye ROM.

## 🎮 Controls

### Stereo VR

| Control | Action |
|---|---|
| **Right trigger** | Fire (the gun in your right hand) |
| **Left trigger** | Fire (or throw) what your left hand holds; nothing when it's empty. The right grip aims |
| **Right grip** | Aim / zoom, and shows the 3D sight. Steadies a gun with a scope |
| **Left grip** | Dual-wielding: shows the left gun's sight (blue) |
| **Left hand on the gun** + **left grip** | Hold it with both hands |
| **Hand at a body slot** + **grip** | With **Body slots WIP** on (off by default): take that slot's weapon. Pistols sit at the hips, rifles and heavy guns over the shoulders, thrown weapons on the chest, gadgets at the belt. See [body slots](docs/body-slots.md) |
| **Hand at a door, switch or console** + **grip** | Use it, as B does |
| **Hand at a gun on the floor** + **grip** | That gun goes into that hand, even one still falling from a guard. Walking over guns still picks them up |
| **Hand at your own stuck mine** + **grip** | Take it back (remote mines, and proximity mines still arming; single player and the co-op host) |
| **Point an empty hand** at a gun or item + **grip**, then **flick** | With **Force pull WIP** on (off by default): the grip locks it, a flick of the wrist or a pull of the hand back flies it over, and a fresh squeeze catches it. See [force pull](docs/force-pull.md) |
| **Grip** a throwable, swing, **release** the grip | Throw it from your hand: throwing knives, grenades, mines (**Motion throw**, on by default). The trigger cooks a grenade meanwhile |
| **Left stick** | Walk and strafe. With **Movement: Teleport** (Comfort, off by default): forward aims an arc from that hand, letting go jumps there; a flick back or sideways hops a metre. See [teleport](docs/teleport.md) |
| **Right stick** | Turn: smooth (with its speed) or snap, set in the launcher |
| **Left stick click** | Crouch (toggle) |
| **Left stick up/down** (aiming the sniper rifle) | Zoom the scope (the stick doesn't strafe then) |
| **Swing either hand** at a guard | Melee: chop, punch, pistol-whip, stab or club |
| **Gun hand at the watch** + **right trigger** | Fire the watch laser (or the Detonator, without GoldenEye X) |
| **Left trigger**, with GE-X remote mines in your gun hand and the left hand empty | Set off all the remote mines you've placed |
| **A** | Next weapon for your gun hand |
| **Right grip** + **A** | Previous weapon |
| **X** | Next item for your left hand: empty, or something you carry that it can hold |
| **Left grip** + **X** | Previous item for your left hand |
| **Hold A** | Weapon wheel above your gun hand: push the other stick toward a category (pistols top, rifles upper right, heavy lower right, gadgets lower left, thrown upper left), pull a trigger to step through the guns in it (gun hand forward, other hand back), let go of A to equip (dual-wield pairs included) |
| **Hold X** | Left-hand wheel: anything you carry for your left hand, guns, knives, grenades and mines included (not the watch laser, Detonator or tank shells). Point with the right stick, step with the triggers, let go to equip. In multiplayer, only when the host's **Dual wield** rule isn't Off |
| **B** / **Y** | Action: doors and switches take priority; dual wielding, reload the gun in that button's hand. With one gun, either button reloads it (not with **Hand reload** on) |
| **☰ Menu** (left controller) | Pause / Bond's watch (in multiplayer: the pause menu) |
| **☰ Menu** + **A** | Gun fit on or off (single player) |
| **☰ Menu** + **B** | Mute or unmute your microphone (multiplayer) |
| **Both grips + hold right-stick click** (1 s) | The in-game panel: VR settings (HD textures under **Mods and fun**), Friends and **Back to launcher** (in multiplayer: the pause menu's **Settings** tab) |
| **Raise left wrist to your face** | Open Bond's watch when **Watch gesture** is on |
| **Both grips + hold left-stick click** (1 s) | Restart the mission from its intro (solo, offline, with the Speedrun timer, Ghost race or LiveSplit on): a speedrunner's reset |
| **Both stick clicks** | Recenter the view |
| **Hold right stick click** (1 s) | The next view: Stereo VR, the Diorama (solo, co-op and Horde), the virtual screen. On a flat screen with a pad: the Diorama and back (on a keyboard, **V**) |
| **Right grip + hold B** (0.45 s) | Drop your gun for a teammate (co-op and Horde, the host's **Drop weapon** rule); **left grip + hold Y** the left hand's, but not in the Diorama. On a flat screen: a tap of the right stick click, or **G** |

Real-world movement works too: lean around corners, duck, and step. Ducking behind cover hides you from guards.
Aiming with the grip stops you walking, unless **Aim: no lean** is on.

A tap of **A** or **X** skips guns with no ammo left; the weapon wheel still lists them. Just
after the game switches you off an empty gun, your first tap keeps the gun it picked.

The launcher's **Controls → Gestures** tab turns grip gestures on or off: **Watch gesture**,
**Body slots WIP**, **Grip use** (doors and switches), **Mine re-grab** and **Force pull WIP**
(it also takes a guard's gun, and shows a glow and a line on what it points at). Anywhere else
the grip aims as before. Walking over a gun always picks it up.
**Grip use** stays on while **Hand reload** is on, since B/Y then eject magazines. The 25 cm grab of a gun on the floor is always on. **Hand reload** is there
too, on by default from v0.5.26 with every model set (GoldenEye's own, GoldenEye X's and Bean's). Guns stop reloading themselves, and B/Y stop
reloading. You reload by hand as described under [GoldenEye X](#-goldeneye-x-optional-wip),
including when dual-wielding.

**Controls → Throwing** holds **Motion throw** with its power, pitch and gaze, and **Gun
recoil**: **Per gun** gives each gun Perfect Dark VR's recoil.

**Rules → AI ally** has an optional [AI ally](docs/ai-ally.md)
for solo GoldenEye, campaign co-op and Horde: one extra Natalya companion with
weapon, aggression, damage, health and invincibility choices. The host chooses;
changes apply next mission or Horde retry. It also works with Fast reinforcements.
Missions with their own Natalya (Bunker II, Train, Jungle, Control) keep only her.

**Rules → Game rules** has other optional rules, off by default:
mines stick to guards (solo), bodies stay (the newest 12 or 24, solo), and
**Fast reinforcements**. Fast reinforcements increases difficulty by letting
alerted guards call more reinforcements while earlier ones are still alive. It
works with any body count, including Off. In co-op, the host controls Fast
reinforcements for the mission. Turn it off for normal spawning.
Keeping bodies alone preserves the original reinforcement behavior across all
levels and no longer causes the reported enemy surge. See
[body retention and reinforcements](docs/body-retention-reinforcements.md).

Hold **both grips + the right-stick click** for a second, in a mission or online, to open the **in-game panel** on the
room screen (a solo mission pauses under it; tap Menu or press B to close it). It has
**Back to launcher**, your **Friends** (see
[Friends and invites](docs/friends-and-invites.md)), and the **VR settings**, which change settings
mid-mission in seven sections (online, the pause menu's **Settings** tab has the same): **Comfort**, **Controls**, **Gestures**, **Weapons**,
**Display**, **Game rules**, and **Mods and fun**. These include left-handed mode,
stick swapping, gun fit, watch and grip gestures, reloads, recoil, motion throwing,
screen size/distance/curve/passthrough, stats, the GoldenEye X toggle and gun size. **Display →
Refresh** requests the supported rate immediately. Texture-pack selection and play
mode stay outside these sections; switch play mode by holding the right stick click.

The watch's **Control** page shows your Touch controllers (Quest 1, Quest 2, Touch Plus or
Touch Pro, picked from the headset; the panel's **VR settings → Controls → Controllers** picks them by
hand), each above a list of what its controls do in your play mode and handedness. A
control you press lights up on the model and in the list. See
[docs/touch-controllers.md](docs/touch-controllers.md).

**Left-handed?** Tick **Left-handed** in the launcher. The gun goes in your left hand and the watch on your right wrist, and the sticks and face buttons swap sides. The **☰ Menu** button stays on the left controller: the right one is Meta's system button.
To walk with the left stick anyway, tick **Swap sticks** as well.

**Watch face** is on the launcher's **Controls → Hands** tab: **Off** keeps the standard
displays, **On** (the default) shows both wrist and standard status, and **Only** shows
wrist status during stereo gameplay. Holster the offhand to see the watch; its clock
hands still show mission time. Pause-menu status stays visible in every setting,
and virtual-screen mode keeps its standard displays. Turn off **Watch gesture** (on **Controls → Gestures**)
to read your wrist without opening the pause menu; the Menu button still pauses.

### Virtual screen (flat play, menus and cutscenes)

| Control | Action |
|---|---|
| **Either trigger** | Fire (in menus: select) |
| **A** or **X** / **B** or **Y** | The game's A / B buttons |
| **Grips** | Aim / zoom |
| **Left stick** | Walk and strafe (in menus: move the cursor) |
| **Right stick** | Look and turn (in menus: move the cursor) |
| **Point a controller** | Laser pointer for the file and mission folders |
| **Hold both grips and move your hands** | Carry the screen somewhere else |
| **Hold both grips and use the right stick** | Up/down: nearer/farther. Left/right: smaller/bigger |
| **Left stick click** | Crouch (toggle) |
| **Both stick clicks** | Recenter the view and the screen |
| **☰ Menu** | Pause (the in-game panel: both grips + hold the right-stick click) |
| **Hold left stick click** (1 s) | Bring the screen back in front of you |
| **Both grips + hold left-stick click** (1 s) | Restart the mission (solo, offline, speedrun features on) |
| **Hold right stick click** (1 s) | Switch to stereo VR |
| **Grips** (in Bond's watch) | Turn the watch pages |

## ⏱️ Speedrunning

All of it is on the launcher's **Play** and **Ghosts** tabs. See
[docs/speedrun.md](docs/speedrun.md) for how it works.

- **Speedrun timer** (Play): the mission time in the lower left, to the
  hundredth. It is the debrief's own clock, stopped in cutscenes and on the
  watch, so it reads what GoldenEye's boards time.
- **Ghost race** (Play): your best run of each mission and difficulty is kept
  when you finish faster, and replayed as a see-through Bond. The split beside
  the timer says how far ahead (green) or behind (red) you are.
- **Ghost boards** (Ghosts tab): the top 100 of each mission and difficulty,
  all runs or VR or flat only. **Race** downloads someone's run and makes it
  your ghost; **Upload** sends yours under your Friends name. Boards rank the
  original rules (no force pull, AI ally or changed speed).
- **LiveSplit** (Play): tick it, enter your PC's address, and in LiveSplit
  choose **Control > Start TCP Server**. It starts with Bond's first step,
  splits at each completed mission and keeps the debrief's time as Game Time.
- **Debrief stamp:** with any of these on, the debrief lists the version,
  platform, VR or flat, rules, frame steps, auto-aim, turning and display
  rate, for anyone checking a run's video.
- **Restart:** **Backspace** on PC (rebind it under **Controls**), **both grips +
  hold the left-stick click** for a second in VR. The mission starts again from
  its intro as a fresh load: guards, doors, ammo and the clock, with LiveSplit
  reset on a run's first mission. Solo and offline only, and only with the
  Speedrun timer, Ghost race or LiveSplit on, so a stray key never costs you
  a mission.
- **Strafe running** works as on the N64, with every controller.

## 🌐 Multiplayer (experimental)

Host a deathmatch alone or play with up to eight players, each in their own headset, on any of the 26 campaign maps and multiplayer arenas. Or play the campaign together: up to four players in co-op, the host picking the missions.
It's still experimental: expect rough edges, and please report what you find.

**Everyone needs the same version of GoldenEye VR**, and each player their own ROM.

**Host a game.** In the launcher open the **Multiplayer** tab, stay on **Host**, and pick (across its **Lobby**, **Match** and **Fun** tabs, and the **Player** tab beside Host):
- the **Mode**: **Deathmatch**, **Horde** for endless armed guard waves on any map (solo or up to four), or **Co-op mission** for the campaign (each player picks their own save folder, then the host picks missions, difficulty and briefings for everyone).
- **Public** to appear in the internet browser, **Friends** to stay unlisted but show up on your friends' Friends panel, or **Private** to share a join code or invite.
- for Deathmatch, a **stage** and how many **players** it takes, from 2 to 8 on any stage.
- your **character** (on the **Player** tab).
- the **weapons**: the game's own sets, from Slappers only to the Golden Gun, proximity mines included.
- **bots**, to fill empty slots (see below).
- the **Fun** tab's rules, among them **No radar** and **Hit immunity**, which sets how long
  a deathmatch hit is ignored after the last one: **Short** (the default, a quarter second, so a
  fast gun lands about four hits a second), **None** (every hit counts, as in Perfect Dark) or
  **GoldenEye** (the original half second to a second). Solo and co-op keep GoldenEye's rule.

Then press **Start Hosting**, and **Launch** once everyone connected shows **Ready**. You can launch alone. In Deathmatch, the host can explore in warmup without running the round clock or score. When a guest has loaded the map, the stage and equipment reset and the timed round begins together. If the last guest leaves, the host returns to warmup.

**Horde.** Pick any campaign map or multiplayer arena under **Host > Match > Map**,
including Statue. Clear increasingly large waves of regular GoldenEye guards,
with 15-second breaks between them. Hits and kills earn points (more for headshots):
spend them at the **Mystery Box** for a random weapon or at **Wall Buys** for a
weapon, its ammo at half price, or body armour (grip or press B at a station).
Revive downed teammates by standing beside them. Everyone down ends the run; open
the pause menu for results and **Retry Horde**. You can launch alone. Every player
needs the same version. See [Horde mode](docs/horde-mode.md).

**Join a game.** Open the **Multiplayer** tab and choose **Join**. Pick a public internet game
(**Public**), enter a code (**Private**), or select a game discovered on your Wi-Fi (**LAN**).
**Direct IP** remains available as a fallback. A friend's game, or an invite, can be joined
from the **Friends** panel. Then choose your character on the **Player** tab and
tick **Ready**. Open spots can be joined during warmup or an active round. Joining a deathmatch round
in progress, you watch until the next round starts, unless you take a bot's place; co-op joiners drop
straight in. Reconnecting doesn't restore a previous score.

**Bots.** In deathmatch, the host's **Match** tab has a **Bots:** setting: **Off**,
**Fill empty slots**, or **Fixed count** with 1 to 7 bots, plus a **Bot difficulty:**
from Perfect Dark's six levels (Meat, Easy, Normal, Hard, Perfect, Dark). The same
settings are on the pause menu's **Rules** tab as **Bots**, **Bot count** and
**Bot difficulty**. They can be changed in the lobby and in warmup, and apply from the next round.
- **Full players.** Bots score, can win, and play as GoldenEye's characters
  ("Natalya (Bot)"). They use Perfect Dark's simulant brain, so they hunt by line of
  sight, react after a moment, and aim worse when they've just spotted you.
- **Behaviour.** Bots find their way round the level, open doors as GoldenEye's guards
  do, pick up guns and ammo, and go for the flag in Flag Tag and the gun in The Man with
  the Golden Gun.
- **Hosting alone.** A host on their own can start a match with only bots.
- **Joining and kicking.** A player who joins a full match takes the lowest-scoring bot's
  place straight away. The host can **Kick** a bot from the pause menu's roster.
- **Host migration.** If the host leaves, the next host takes over the bots and the
  match goes on.

**In a match.** **☰ Menu** (or the watch gesture) opens the pause menu on its **Match** tab;
both grips + the right-stick click open it on **Settings**. Its tabs are **Match** (scores, map and votes),
**Rules** (the host's; a guest sees them greyed, **Host's choice**), **Player**, **Audio**
and **Settings** (the in-game panel's VR settings).
The match goes on while it's open.
- **Navigating.** Point and pull a trigger, or use either stick. A or X selects; B or Y
  goes back, and B resumes.
- **Buttons:** **Ready up** / **Unready**, **Request votes**, **Return to lobby** and
  **Leave match...** (in co-op, **Leave party...**).
- **Host only:** **Start match**, **Kick**, and in co-op **End mission...**.

Online, players don't block each other: overlapping players are pushed gently apart and
slowed, so nobody can pin you in a corner. Walls and guards still stop you.

While you spectate, the gun hand's **A** follows the next player and **B** the previous one.
In co-op, stand beside a downed teammate for 3 seconds to revive them.

**Force pull** works online too: the others see what you pull fly to your hand. Another player's gun can't be pulled from their hand.
In co-op and Horde, guards' grenades and rockets fly on every headset, so you can catch a
grenade and throw it back. In co-op, you can also disarm guards.

**Voice chat.** Allow microphone access to talk. Everyone can hear each other in the lobby;
in a match, voices come from the speaker's direction, like the game's own sounds. Teammates
are always at full volume: your team in team battles, and everyone in Horde and co-op. The
host's **Voice mode** applies to free-for-all opponents: **Proximity** gets quieter with
distance, **Couch** stays at full volume. Mute with **Mute mic** on the launcher's
**Multiplayer → Audio** tab or the pause menu's **Audio** tab, or with **Menu + B**. Your mute choice is saved.
If you deny microphone access, you can still hear other players.

**Over the internet.** No IP addresses and no router setup: headsets connect directly when they can,
and through a Cloudflare relay when they can't. The game list and private codes come from our lobby
service at [lobbies.goldeneyevr.com](https://lobbies.goldeneyevr.com/), which shows public activity and keeps a game's listing and connection details (including
IP addresses) only while the game is open. Games on your Wi-Fi still work without it (UDP 27008).

Other players' heads and arms follow their headset and controllers. See
[tracked avatars](docs/multiplayer-ik.md).

In co-op, every headset sees the tank move on Runway and Streets. Its engine sound still
plays only for the driver. The reported invisible Bunker ending cutscene remains under
investigation.

## ⚙️ Settings

Launcher settings are saved for next time. Finer settings live in
`Android/data/com.gevr.port/files/data/goldeneye-vr.ini`, which explains each line: gun
position in your hand, HUD distance, player height and more. Edit it on your
computer while the headset is plugged in.

The ROM section collapses after validation succeeds and opens when a ROM is missing
or selection fails. Expand it to change files.

**Display rate.** **Refresh** on the **Screen** tab. **Auto** leaves the refresh rate to the headset and external profiles.
New Quest settings default to Auto; existing saved choices remain selected. The launcher
offers the rates supported by your headset, including 80 Hz where available. Explicit
choices request a rate; **Show stats** reports the rate actually in use.

**SpaceWarp.** Beside **Refresh** on the **Screen** tab. The game draws half the
frames and the headset makes the ones between from motion and depth, so Bean holds
120 Hz while turning, with a little more latency. On by default only with Bean at
120 Hz: at 90 Hz or less, walking judders with it.
Tick or untick it to choose for yourself.

**Anti-aliasing.** **Off** or **2x** (the default) on the **Screen** tab smooths
jagged edges and changes right away. It costs GPU time, which is short on battery.

**Render resolution.** Quest uses the render dimensions recommended by its OpenXR runtime
when the app starts. These can differ from the panel's physical resolution. The
`Video.VRRenderScale` line in `goldeneye.ini` multiplies those dimensions, so an external
resolution profile and a saved scale compound: a 2400×2600 recommendation at scale 2
requests 4800×5200 per eye. Use scale 1 when checking an external profile. Device limits
can reduce the actual size without changing your saved scale; **Show stats** reports the
actual eye-buffer size. Restart the app after changing an external resolution profile.

Actual QGO profile behavior is awaiting the [device comparison](docs/quest_display_validation.md).

**Gun fit** (on **Controls → Hands**) sets where the gun sits in your hand, in the headset.
Turn it on, start a mission in stereo with a gun, and move the gun with the sticks until its grip
is in your hand. Hold the gun with both hands to fit the holding hand as well. **A** saves,
**B** undoes back to the last save; the fit stays on for the next gun or gadget. In single
player, **Menu + A** starts and ends it during play, so you can leave it, switch weapons and
come back.

**X** steps through the fit modes the gun has. Left-handed, that's the A button.
The modes are:
- **gun** and **scope**
- **reload**: with hand reload on, the **left trigger** marks the magazine grab point,
  and **Y** marks your belt with the off hand
- GE-X modes:
  - **off hand**: moves the palm. Hold the left grip to turn it, and the right grip
    to move and size the watch.
  - **held magazine**
  - **magazine well**: the **left trigger** marks the well
  - **installed magazine**
  - **gun hand**
- **barrel tip**

GE-X fits are saved separately from GoldenEye's. Holding a GE-X gun with both hands
fits its supporting hand and grab point. See
[the fit guide](docs/gex-setup.md#reload-and-fit-controls) for the full controls.

With a gadget in hand instead (a mine, keycard, key analyzer, document and so on), the same
fit moves that gadget: the move stick forward and sideways, the turn stick up and down and
(sideways) its size. Hold the right grip and the sticks turn it. **A** saves every gadget's fit
to `files/gevr_itempose.txt` on the headset. **Send debug log** includes it and
`goldeneye-vr.ini` (the gun fit), so fits can be made the defaults.

The launcher's first line shows the build, for example `Build 4526b62 built 2026-09-23 15:10`.
Mention it when you report a bug.

## 🛟 Troubleshooting

<details>
<summary><b>I can't find the app in my Library</b></summary>

Change the Library filter (top of the Library window) from **All** to **Unknown Sources**.
Or let SideQuest add GoldenEye VR to your main Library.
</details>

<details>
<summary><b>"No ROM yet" after I copied it</b></summary>

- Easiest fix: copy the ROM to the headset's **Download** folder and use **Choose ROM file...**
  in the launcher.
- If you copied it into the app's folder, it must be in `Android/data/com.gevr.port/files/data`,
  the `data` folder *inside* `files`, and the app must have created that folder itself (start the
  app once before copying; delete a folder you made by hand, then start the app again).
- Press **Look again**, or restart the app.
- The ROM must be the **USA** cartridge and exactly **12 MB** (12,582,912 bytes).
  European (PAL) and Japanese versions aren't supported yet. The launcher says what's wrong
  with a file it found.
</details>

<details>
<summary><b>GE-X won't load, or I don't see the new options</b></summary>

Use v0.4.7 or later (see [release notes](docs/releases/v0.4.7.md)).
Prepare **GE-X 6a** from **Perfect Dark USA v1.1**, check its byte order and checksum,
then import it through **Mods → GOLDENEYE X → Choose ROM...**. The
[setup guide](docs/gex-setup.md#troubleshooting) explains the error messages and restart steps.
</details>

<details>
<summary><b>The Quest shows no files in Windows Explorer</b></summary>

Put the headset on and accept **Allow access to data**, then reopen the Quest in File Explorer.
Or, with Developer Mode on, use the SideQuest desktop app's file manager instead.
</details>

<details>
<summary><b>SideQuest on my computer says the device is unauthorized, or the dot is red</b></summary>

The desktop app needs Developer Mode on (see [Install from a computer](#install-from-a-computer)).
SideQuest in the headset doesn't. Put the headset on while it's plugged in and accept
**Allow USB debugging**. Try another cable or port if it still won't connect: some cables only charge.
</details>

<details>
<summary><b>The install fails with a "signatures do not match" error</b></summary>

You have a build signed by someone else installed (for example one you built yourself).
Back up your ROM and `goldeneye-vr.ini` from the app folder, uninstall the old app, install
the release, then copy them back.
</details>

<details>
<summary><b>Moving around makes me queasy</b></summary>

On the launcher's **Comfort** tab, raise **Vignette** (darkens the edges while you move) and try
**Snap** turning. If walking with the stick is the trouble, set **Movement** to **Teleport**: you point
where to go and the view blinks there, with no slide ([teleport](docs/teleport.md)). Or play on the
virtual screen, which has no artificial motion at all.
</details>

<details>
<summary><b>The sound turns crunchy or echoes</b></summary>

The cause ([#229](https://github.com/MrSco/goldeneye-vr/issues/229)) is fixed, and the **Reset sound** button that
worked around it is gone since v0.5.26. If it happens again, restart the app and
[tell us](https://github.com/MrSco/goldeneye-vr/issues).
</details>

<details>
<summary><b>Facility crashed or flickered green on Quest 2</b></summary>

The current source fixes a frame-buffer overrun reported in v0.4.6 during Facility
combat. Use a build containing PR #118 and include the build line and debug log if
it happens again. Sustained combat on Quest 2 with the heaviest settings still needs
headset verification; see [the investigation](docs/crash-4bde84c2.md).
</details>

## 🧭 Status

The whole campaign plays in stereo VR and on the screen, on the Quest and the PC, with
Goldfinger 64, Tomorrow Never Dies 64 and Mirror Mode beside it. Multiplayer and the
Linux, Android, Steam Frame and iPhone/iPad builds are still experimental, and each
release lists what needs testing under "Help wanted".
Found a bug? Open an [Issue](https://github.com/MrSco/goldeneye-vr/issues) with:
- the build line from the launcher
- your headset model
- the level
- what happened

For the engineering side, see [STATUS.md](STATUS.md) (short, kept current) and the archived session log in [docs/archive/HANDOFF.md](docs/archive/HANDOFF.md).

## 🛠 Building from source

<details>
<summary><b>Requirements and steps</b></summary>

| | |
|---|---|
| Host | Windows (the build scripts assume it) |
| Target | Android / Horizon OS, `arm64-v8a` |
| NDK | `25.1.8937393` (Clang) |
| CMake | 3.22.1 |
| Device | Quest 2 / Pro / 3 / 3S with Developer Mode on |

The application targets Android/Meta Quest only. The root `CMakeLists.txt` builds
`libgevr.so`, and the Gradle project in `android/` packages it. Desktop game targets
are disabled; native regression tests under `port/tests/` compile independently.
The first configure fetches **SDL2** and **zlib** with CMake `FetchContent`, so it needs network
access. The OpenXR loader is vendored under `OpenXR/`.

Point `android/local.properties` at your SDK (Android Studio writes it for you):

```text
sdk.dir=C\:\\Users\\<you>\\AppData\\Local\\Android\\Sdk
```

Then build:

```bash
cd android && ./gradlew.bat assembleDebug
```

The APK lands in `android/app/build/outputs/apk/debug/`.
`powershell -File tools\gevr_boot_test.ps1` builds, installs, launches and captures a boot log in one go.

> Clone to a short path on Windows. The NDK nests object files deeply, and a long path
> ends in `ninja: error: manifest 'build.ninja' still dirty after 100 tries`.

**About `assets/`:** the repository keeps only the decompilation's tables the code
compiles against: file and image indexes, model headers, weapon stats, render-state
lists. None of Rare's content is here. Animations, textures, models, levels, text,
fonts, music and the Rareware logo are all read from the player's ROM at runtime.
Some developer tools under `tools/` expect the full `assets/` tree of
[n64decomp/007](https://github.com/n64decomp/007) next to a ROM you own.
</details>

<details>
<summary><b>Where things live</b></summary>

| Path | What |
|------|------|
| `src/` | GoldenEye engine and game code from the decomp |
| `port/src/`, `port/include/` | Host layer: platform, ROM loading, soft audio mixer |
| `port/fast3d/` | N64 display lists to OpenGL ES |
| `port/vr/` | OpenXR session, stereo, controllers, the in-VR launcher |
| `assets/` | Decompiled tables the code compiles against (no game content) |
| `android/` | Gradle project and `MainActivity` |
| `tools/` | Build, probe and generator scripts |
| `docs/` | Deep dives on specific subsystems |
</details>

## 🙏 Credits

Built on the shoulders of:
- **[n64decomp/007](https://github.com/n64decomp/007)**: the GoldenEye decompilation, our `src/`.
- **[Perfect Dark PC port](https://github.com/fgsfdsfgs/perfect_dark)**: our host layer.
- **[Dab's Mod](https://github.com/DabDavis/perfect-dark-dabs-mod)** by Dab / DabDavis:
  XBLA / Project Bean import and rendering reference and adapted code, including
  model mappings, rig fits, materials and GPU skinning.
- **[Perfect Dark VR](https://github.com/Alex-LeTux/perfect_dark_VR)** by Alex-LeTux: our VR layer.
- **[GoldenEye PC port](https://github.com/jkdansereau/goldeneye-pc-port)**: 64-bit porting findings.
- **[GEVR](https://github.com/no6969el/GEVR)**: the PC VR project that inspired this one.
- **[GoldenEye X](https://n64vault.com/pd-multi-levels:goldeneye-x)** by Wreck and
  collaborators, including Carnivorous's weapon animations and SubDrag's tools:
  the optional models and animations you supply through your own patched ROM.

[CREDITS.md](CREDITS.md) says exactly what each project contributed.

This project's own code is **MIT** licensed ([LICENSE](LICENSE)). Vendored components keep their own notices:

| Path | Upstream | Notice |
|------|----------|--------|
| `port/` | Perfect Dark PC port | [`port/LICENSE`](port/LICENSE) |
| Bean adaptations in `port/` | Dab / DabDavis, Dab's Mod | MIT, [`port/licenses/dabs-mod.txt`](port/licenses/dabs-mod.txt) |
| `port/vr/` | perfect_dark_VR | [`port/vr/LICENSE`](port/vr/LICENSE) |
| `src/` | n64decomp/007 | upstream ships no licence file |
| `port/vr/imgui/` | Dear ImGui | `port/vr/imgui/LICENSE.txt` |
| `port/fast3d/` | n64-fast3d-engine | `port/fast3d/LICENSE.txt` |
| `OpenXR/` | Khronos OpenXR loader | Apache-2.0 |
| `port/external/steamaudio/` | Steam Audio (Valve) | Apache-2.0, [`LICENSE.md`](port/external/steamaudio/LICENSE.md) |

The app icon and banner art were made for this project.

Texture packs on the Mods page belong to their authors and are downloaded when you
ask: *GoldenEye 007 HD* by **intermissionfb** and **GhostlyDark**
([evilgames.eu](https://evilgames.eu/texture-packs/ge007-hd.htm)). Our fork,
*GoldenEye 007 HD + AI* ([MrSco/GoldenEye-007-HD](https://github.com/MrSco/GoldenEye-007-HD)),
is their pack plus AI upscales, made with `tools/texai`, for the textures it doesn't have yet.

## ⭐ Star History

<a href="https://www.star-history.com/?repos=MrSco%2Fgoldeneye-vr&type=timeline&legend=bottom-right">
 <picture>
   <source media="(prefers-color-scheme: dark)" srcset="https://api.star-history.com/chart?repos=MrSco/goldeneye-vr&type=timeline&theme=dark&legend=bottom-right" />
   <source media="(prefers-color-scheme: light)" srcset="https://api.star-history.com/chart?repos=MrSco/goldeneye-vr&type=timeline&legend=bottom-right" />
   <img alt="Star History Chart" src="https://api.star-history.com/chart?repos=MrSco/goldeneye-vr&type=timeline&legend=bottom-right" />
 </picture>
</a>

---

<sub>GoldenEye VR is a non-commercial fan project. It is not affiliated with, endorsed by or
sponsored by Nintendo, Rare, Microsoft, MGM, Danjaq or Eon Productions. GoldenEye 007, James Bond and 007 are
trademarks of their respective owners. No copyrighted game content is distributed with this
project; you must supply a ROM of a cartridge you own.</sub>

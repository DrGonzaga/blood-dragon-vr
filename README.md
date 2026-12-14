# Blood Dragon VR

A VR mod for **Far Cry 3 Blood Dragon** (Steam or Ubisoft Connect version) for PC VR headsets: full 6DoF head tracking
through OpenXR, motion-controlled guns, VR hands and arms, two-handed aiming, rifle scopes, bow and
arrows, throwing, holsters on your body, the cyber-eye, slow motion, a synthwave VR settings menu and
plenty more.

**Version 0.75.1 BETA** (mod build bd184). Beta, like its author.

Vibe coded with Claude by the submissive lab-rat DrGonzaga.

- [Requirements](#requirements)
- [Install (download)](#install-download)
- [Install a build you compiled yourself](#install-a-build-you-compiled-yourself)
- [Building from source](#building-from-source)
- [Playing](#playing)
- [Uninstall](#uninstall)
- [Troubleshooting](#troubleshooting)
- [What the mod and Setup do to your PC](#what-the-mod-and-setup-do-to-your-pc)
- [Repository layout](#repository-layout)

## Requirements

- **Far Cry 3 Blood Dragon on Steam or Ubisoft Connect**, fully updated (it no longer needs starting once without the mod first). The mod
  finds the game's code by its exact bytes in `FC3_d3d11.dll`: the Steam build of 17 Oct 2019 (28,693,672 bytes)
  or the Ubisoft Connect build of 7 Dec 2021 (28,687,360 bytes; the same code linked in another order, so the mod
  translates its addresses with `mod/src/gamever_ubi.inc`). GOG or older patches are untested and will most likely
  not work.
- **A PC VR headset with a 32-bit OpenXR runtime** (the game is 32-bit). Developed and tested on a
  Quest 3 with Virtual Desktop, using Virtual Desktop's own runtime, **VDXR**. Other headsets and
  runtimes should work if their runtime supports 32-bit apps, but are untested.
- Windows 10 or 11. A strong GPU helps: the mod renders at your headset's recommended size (VR menu, Graphics, Render scale).

## Install (download)

Download `BloodDragonVR-v0.75.1-BETA.zip` from [Releases](https://github.com/DrGonzaga/blood-dragon-vr/releases) or Nexus Mods and unzip it.

**With Setup (easiest)**

1. Close the game.
2. Run `BloodDragonVR-Setup-v0.75.1-BETA.exe`. It is not code-signed, so Windows may say
   "Windows protected your PC": click **More info**, then **Run anyway**, then **Yes** on the
   administrator prompt.
3. Choose **Install**, check the game folder it found (it asks Steam), and press **INSTALL NOW**.
   Mouse or keyboard both work.
4. Setup then runs **Check my PC**: it lists anything still to do (NVIDIA setting, headset runtime, overlays...)
   and fixes what it can. Then start the game from the new desktop shortcut. Run Check my PC again from the
   main menu any time, for example after a game run that went wrong.

Setup backs up everything it changes into `<game>\BloodDragonVR\backup`. To update, run a newer Setup
and choose Install; tick **Keep my current settings** to keep your `fc3vr.ini`.

**By hand**

Copy everything inside the zip's `Manual install\bin` folder into the game's `bin` folder, usually
`C:\Program Files (x86)\Steam\steamapps\common\Far Cry 3 Blood Dragon\bin` (or `<your Steam library>\steamapps\common\Far Cry 3 Blood Dragon\bin`).
Then follow steps 2 to 4 of the next section.

## Install a build you compiled yourself

After [building](#building-from-source) you have `mod/build/fc3vr.dll` (and, if you built it,
`installer/out/BloodDragonVR-Setup-<name>.exe`, which you can simply run as above).

1. Close the game. Open the game's `bin` folder (in Steam: right-click the game, **Manage**,
   **Browse local files**, then open `bin`).
2. Copy `mod/build/fc3vr.dll` into `bin` and rename it to **`dinput8.dll`** (or `version.dll`; dinput8 always loads).
   If that name is already there from another mod, move it somewhere safe first, or use the other name.
3. Copy `installer/src/default-fc3vr.ini` into `bin` as **`fc3vr.ini`** (the tuned default settings;
   without it the mod starts from its built-in defaults).
4. Copy the folder `installer/pictures` into `bin` as **`bdvr-pictures`** (the VR menu's font and the
   controls pictures).
5. Recommended: give the game 4 GB of memory by setting the large-address-aware flag on
   `bin\fc3_blooddragon_d3d11.exe` (Setup does this for you; by hand use any "4GB patch" tool, and
   keep a copy of the original exe).
6. Start `bin\fc3_blooddragon_d3d11.exe` directly (not through the Steam or Ubisoft launchers) with the
   headset connected.

Your `bin` folder should then contain, next to the game's own files:

    dinput8.dll
    fc3vr.ini
    bdvr-pictures\menu-font.ttf, menu-font-licence.txt, controls-*.png

## Building from source

Both the mod and the installer cross-compile with MinGW-w64 on Linux. On Windows, use **WSL**
(Windows Subsystem for Linux) with Ubuntu: it is the same as the Linux steps.

### 1. Get a Linux shell (Windows users)

Open PowerShell as administrator and run `wsl --install -d Ubuntu`, restart if asked, then open
**Ubuntu** from the Start menu and create a user. Your Windows drives are under `/mnt/c`, `/mnt/d`...

### 2. Install the tools

    sudo apt-get update
    sudo apt-get install -y git make g++-mingw-w64-i686-posix python3 python3-pil python3-pip zip
    pip install img2pdf        # only needed for the installer's controls PDF
                               # (on newer Ubuntu: pip install --break-system-packages img2pdf, or use a venv)

### 3. Get the source

    git clone https://github.com/DrGonzaga/blood-dragon-vr.git
    cd blood-dragon-vr

### 4. Build the mod

    cd mod
    make NAME=my-build -j8 CXX=i686-w64-mingw32-g++-posix
    cd ..

Output: `mod/build/fc3vr.dll` (about 4 MB). `NAME` is just the name written on the first line of the
mod's log, so you can tell builds apart. `make clean` starts again from scratch.

To reproduce the released v0.75.1 BETA exactly, use `NAME=bd184-padslot1`: the result is byte-for-byte
identical to the released `dinput8.dll` except the link timestamps in the PE headers.

### 5. Build the installer (optional)

    cd installer
    sh build.sh my-build ../mod/build/fc3vr.dll src/default-fc3vr.ini pictures "my build"
    sh make_release.sh my-build
    cd ..

Output: `installer/out/BloodDragonVR-Setup-my-build.exe` and the release zip
`installer/release/BloodDragonVR-my-build.zip`. The release itself was built with:

    sh build.sh v0.75.1-BETA ../mod/build/fc3vr.dll src/default-fc3vr.ini pictures "v0.75.1 BETA (bd184)"
    sh make_release.sh v0.75.1-BETA bd184

`build.sh` embeds the DLL, the default settings (`src/default-fc3vr.ini` with the forced values in
`src/shipped-overrides.txt`, applied by `make_ini.py`), every file in `pictures/`, the VR prompt texts (`prompts/bdvr-prompts.txt`) and a PDF made from
the controls pictures (`make_pdf.py`) into the exe. `make_art.py` draws the icon. More detail in
[BUILD.md](BUILD.md).

### 6. Copy it to Windows

From WSL, for example: `cp mod/build/fc3vr.dll "/mnt/c/Program Files (x86)/Steam/steamapps/common/Far Cry 3 Blood Dragon/bin/version.dll"`
(close the game first), or install it as described in
[Install a build you compiled yourself](#install-a-build-you-compiled-yourself).

## Playing

1. NVIDIA users: in NVIDIA Control Panel, Manage 3D settings, Program Settings, add
   `fc3_blooddragon_d3d11.exe` and set **Threaded optimization** to **Off**.
2. Turn off overlays for the game (Steam, Ubisoft Connect, NVIDIA, Discord).
3. Connect the headset (Virtual Desktop: OpenXR runtime set to VDXR), then start the game.
4. **Click both thumbsticks together** to open the VR menu (Insert on the keyboard). Its Controls page
   has every button, a body map of the holsters, and a tutorial page. The same pictures are in
   `Blood Dragon VR controls.pdf` in the download.
5. The picture starts at your headset's recommended size. For a sharper picture (costs GPU time), open
   the VR menu's **Graphics** page, raise **Render scale**, press **Save for next start** and restart
   the game. **Automatic size from the headset** goes back to the recommended size.

## Uninstall

Run Setup and choose **Uninstall**, or use Windows Settings, Apps, **Blood Dragon VR**. By hand: delete
`bin\dinput8.dll` (or `bin\version.dll` from versions before 0.74), `bin\fc3vr.ini`,
`bin\fc3vr.log`, `bin\fc3vr-state.ini`, `bin\bdvr-prompts.txt` and the `bin\bdvr-pictures` folder, and put back
the original exe if you 4 GB-patched it.

## Troubleshooting

### Won't start, stays flat or crashes at start-up

Quickest start: run Setup and choose **Check my PC**. It checks most of the steps below, says what is left, fixes what it can (the NVIDIA setting included) and shows how the last game run went. Otherwise go through these in order and stop at the first one that fixes it.

1. Read the red note. When VR can't start, the mod puts a red note on your desktop saying why (no headset found, wrong OpenXR runtime, another copy of the mod...). Do what it says. With no headset found, the mod keeps trying, so just connect the headset.
2. Check the headset side. Virtual Desktop connected, with its OpenXR runtime set to VDXR. Setup's main menu shows your OpenXR runtime: it must not say 64-BIT ONLY (Pimax and some others: set SteamVR as the OpenXR runtime instead).
3. Is there a log? Look for `bin\fc3vr.log` (or `%localappdata%\BloodDragonVR\fc3vr.log` if the game folder can't be written). No log at all means the mod never loaded: usually antivirus. Open Windows Security, Virus & threat protection, Protection history. If Blood Dragon VR is there, choose Actions, Allow (or Restore). Then run Setup again and choose Install (it uses dinput8.dll). Game installed under C:\Program Files (the Ubisoft Connect default): Check my PC can let the game save its settings and log there. Windows Security's Controlled folder access (ransomware protection) can block the game's saves: Check my PC tells you how to allow the game.
4. Turn off overlays and recorders: RivaTuner / MSI Afterburner, Discord, the Steam, Ubisoft Connect and NVIDIA overlays, OBS game capture, ReShade. They hook the same graphics as the mod.
5. NVIDIA cards: Threaded optimization Off for `fc3_blooddragon_d3d11.exe`. Check my PC can set it for you (or see Setup tips, NVIDIA CONTROL PANEL).
6. Does the game start without the mod? Open `bin\fc3vr.ini` and under `[bd]` set `Engine=0` (flat picture, VR hooks off). If it still crashes, the cause is the game or the PC, not the mod: check overlays again, and in Steam or Ubisoft Connect verify the game files, then run Setup again. Set `Engine=1` afterwards.
7. Steam copy stuck at the Ubisoft splash screen or "Game installation not found": run Setup and choose Repair Steam registration.
8. Still stuck? Tell us. Run Setup and choose Make a problem report: it puts one text file on your desktop with your PC, headset runtime and the end of the log. Open [New issue](https://github.com/DrGonzaga/blood-dragon-vr/issues/new/choose), pick the bug report, and drag that file (and `bin\fc3vr.log`, zipped if it is big) into the form. A GitHub account is free.

### Ask an AI assistant to walk you through it

An AI assistant (ChatGPT, Claude, Copilot, Gemini...) can take you through the steps above one at a time. Run Setup and choose **Ask an AI for help**: it copies this question for you. Or copy it from here. Paste it into the assistant, fill in the parts in [square brackets] and attach your problem report (Setup > Make a problem report). AI assistants can be wrong: never turn off your antivirus completely and never paste commands it gives you.

```text
I'm trying to get the Blood Dragon VR mod working on my Windows PC. It's a free VR mod for the game Far Cry 3 Blood Dragon: https://github.com/DrGonzaga/blood-dragon-vr
I'm not a technical person, so please keep it simple.

What happens: [the game won't start / it starts but stays flat on the monitor / it crashes at start-up / something else: describe it]
My headset: [e.g. Quest 3], connected with [e.g. Virtual Desktop / Quest Link / SteamVR]
My copy of the game is on: [Steam / Ubisoft Connect]
I've attached my problem report (Setup > Make a problem report puts it on my desktop) and any screenshots of error messages.

Please:
1. Read my report and the mod's troubleshooting steps here: https://github.com/DrGonzaga/blood-dragon-vr#wont-start-stays-flat-or-crashes-at-start-up. Then tell me the most likely cause in one or two sentences.
2. Walk me through the fix one step at a time: exactly where to click and what to type. Wait for me to say "done" or send a screenshot before giving the next step.
3. Use the mod's own Setup first (Check my PC, Install, Repair Steam registration) before any manual change.
4. Keep my PC safe. Don't have me turn off my antivirus, Windows Security or the firewall altogether; only allow the one Blood Dragon VR file if it was blocked. Only download the mod from its GitHub Releases page. Don't give me scripts or commands to paste. For every change, tell me how to undo it.
5. If we can't fix it, help me write a short bug report for https://github.com/DrGonzaga/blood-dragon-vr/issues/new/choose with my problem report attached.
```

### Playing offline (Ubisoft Connect)

The game's online services are closed, but Ubisoft Connect can still get in the way (sign-in windows, its overlay, waiting for the internet). First sign in to Ubisoft Connect once while online and tick "Remember me". Every offline method needs that one sign-in.
* Nothing to do for the game itself: the mod answers the game's own internet calls with "no internet", and the desktop shortcut starts the game with its own `-offline` switch (an option when you install).
* Easiest: in Ubisoft Connect, open the menu (three lines, top left) and choose Go Offline. It restarts offline. Steam copies: you can also set Steam to Offline Mode. To undo, choose Go Online in the same menu.
* Advanced, settings file: close Ubisoft Connect completely (also from the system tray). Press Win+R, type `%localappdata%\Ubisoft Game Launcher` and press Enter. Open `settings.yml` in Notepad, change `offline: false` to `offline: true` and save. Optional: right-click the file, Properties, tick Read-only, so Connect can't change it back. To undo, untick Read-only and set it back to false. Connect updates can ignore this.
* Advanced, firewall: open "Windows Defender Firewall with Advanced Security", then Outbound Rules, New Rule, Program. Pick `UbisoftConnect.exe` in the Ubisoft Game Launcher folder (usually `C:\Program Files (x86)\Ubisoft\Ubisoft Game Launcher`), then Block the connection, all profiles, and give it a name. Do the same for `upc.exe`. Connect then always starts offline. To undo, delete the two rules. This blocks Connect for all your Ubisoft games.
* While offline, cloud saves don't sync (your saves stay on your PC) and Ubisoft's store and challenges are off.

### Other problems

- **Settings:** `bin\fc3vr.ini`. **Log:** `bin\fc3vr.log`. Please attach the log to bug reports.
- **Reporting a bug or giving feedback:** check the [Known issues](https://github.com/DrGonzaga/blood-dragon-vr/issues?q=is%3Aissue+label%3Aknown-issue)
  first, then use [New issue](https://github.com/DrGonzaga/blood-dragon-vr/issues/new/choose). The bug form asks for your headset,
  runtime and log, which saves a lot of back and forth.
- **Settings in a mess:** run Setup, Install, and untick **Keep my current settings** (your old file
  is backed up), or copy `installer/src/default-fc3vr.ini` over it.
- **Steam updated the game, or you verified the files:** run Setup again and choose Install.
- **Blurry picture:** the mod starts at your headset's recommended size. Raise **Render scale** on the VR
  menu's Graphics page, press **Save for next start** and restart. With Virtual Desktop, its own quality and
  bitrate settings matter too.
- **Game crashes at start-up on a CPU with 32 or more threads:** that is a bug in the game itself.
  From v0.70 the mod works around it, so you don't need Windows' compatibility fix. If you already set
  that fix up, Setup installs the mod as `dinput8.dll` instead, because the fix stops `version.dll` loading.
- **Button prompts:** the game's on-screen prompts use the VR controls from `bin\bdvr-prompts.txt`. In another game language the mod uses `bin\bdvr-prompts-<Language>.txt` (`[hud] PromptLanguage` in `fc3vr.ini` forces one).
  You can edit that file (it's plain text) while the game runs; changes show within a second.

## What the mod and Setup do to your PC

- **`bin\dinput8.dll`** (or `bin\version.dll`) is loaded by the game in place of Windows' own DLL of that name. It forwards
  every real call to the system copy (`mod/src/proxy.cpp`, `mod/src/proxy.def`), then
  hooks the game's Direct3D 11 rendering and some game functions in memory to render in stereo
  through the headset's OpenXR runtime and read the motion controllers.
- It reads and writes only its own files next to the game: `fc3vr.ini`, `fc3vr.log`, `fc3vr-state.ini`,
  `fc3vr_bowstring.bin`, `bdvr-prompts.txt` and `bdvr-pictures\`, and sets the game's own GamerProfile options it needs
  (windowed, multithreaded rendering off; on a PC where the game never ran it writes the game's own first-run file, windowed).
- It makes **no network connections**. It does the opposite: the game's own online calls (Ubisoft's
  servers for this game are closed) are answered with "no connection" (`mod/src/online.cpp`;
  `[online] Block=0` turns that off).
- The game's files on disk are not changed by the mod; all patches are in memory while it runs.
- **Setup** (`installer/src/setup.cpp`, one file) finds the game through Steam's library list, backs
  up what it changes to `<game>\BloodDragonVR\backup`, copies the mod files into `bin\`, and
  optionally sets the large-address-aware flag in the game exe, marks Steam's `appmanifest` for the
  game read-only so an update can't undo the mod, and adds a desktop shortcut and an uninstall entry
  in Windows' Apps list. Uninstall reverses each step. It makes no network connections.

## Repository layout

| Path | What it is |
|---|---|
| `mod/src/` | The mod (C++17): `proxy.cpp` (version.dll forwarding), `hook.cpp` (start-up), `xr.cpp` (OpenXR), `engine.cpp`/`stereo.cpp` (camera and stereo), `menu.cpp` + `synth.inc` (VR menu), `hands.cpp`, `bow.cpp`, `scope.cpp` and the other features, one file each. |
| `mod/third_party/` | Dear ImGui, SMAA, OpenXR SDK headers. |
| `mod/Makefile` | Build of `fc3vr.dll`. |
| `installer/src/` | `setup.cpp` (the installer), its resources, the default `fc3vr.ini`, Setup tips. |
| `installer/pictures/` | Menu font and controls pictures installed to `bin\bdvr-pictures`. |
| `installer/prompts/` | `bdvr-prompts.txt`, the VR wording for the game's button prompts, installed to `bin\`; `lang/bdvr-prompts-<Language>.txt` for Italian, French, German, Spanish, Russian and Polish. |
| `installer/release-docs/` | README and notices that go into the release zip. |

No game files are included. Far Cry 3 Blood Dragon is (c) Ubisoft; this project is not affiliated
with Ubisoft.

## Third-party code

Dear ImGui (MIT), SMAA (MIT-style), OpenXR SDK headers (Apache 2.0), Audiowide font (SIL OFL 1.1).
Their licences are in `mod/third_party/*/` and `installer/pictures/menu-font-licence.txt`.

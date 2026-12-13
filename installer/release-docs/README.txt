BLOOD DRAGON VR  -  version <version>
(mod build <bd>. Beta, like its author.)
A full VR mod for Far Cry 3 Blood Dragon: 6DoF head tracking, motion-controlled guns, VR hands,
bow, throwing, a synthwave VR menu and lots more.

WHAT YOU NEED
* Far Cry 3 Blood Dragon on Steam or Ubisoft Connect, updated. (You no longer need to start it once
  without the mod: Setup writes the game's settings file for you.)
  Other versions (GOG, old patches) are untested; Setup warns you if yours differs.
* A PC VR headset with a 32-bit OpenXR runtime. Tested on Quest 3 with Virtual Desktop
  (set Virtual Desktop's OpenXR runtime to VDXR).
* Windows 10 or 11.

INSTALL (EASY WAY)
1. Close the game.
2. Run BloodDragonVR-Setup-<version>.exe. If Windows says "Windows protected your PC",
   click More info, then Run anyway (the program isn't signed). Click Yes on the admin prompt.
3. Choose 1 Install, check the game folder, and press Enter on INSTALL NOW.
4. Setup then runs Check my PC: it lists anything still to do (NVIDIA setting, headset runtime,
   overlays...) and fixes what it can. Then start the game from the new desktop shortcut.
   Run Check my PC again from Setup's main menu any time, also after a game run that went wrong.

Setup backs up every file it changes into the game's BloodDragonVR\backup folder.
To update, run a newer Setup and choose Install (tick "Keep my current settings" to keep yours).

INSTALL (BY HAND)
Copy everything in the "Manual install\bin" folder into the game's bin folder
(...\steamapps\common\Far Cry 3 Blood Dragon\bin). Optional but recommended: apply a
4 GB (large address aware) patch to bin\fc3_blooddragon_d3d11.exe. Start that exe directly.

UNINSTALL
Run Setup and choose Uninstall, or use Windows Settings > Apps > Blood Dragon VR.
By hand: delete bin\dinput8.dll (or bin\version.dll from versions before 0.74), bin\fc3vr.ini,
bin\fc3vr.log, bin\fc3vr-state.ini, bin\bdvr-prompts.txt, bin\openxr_loader.dll and the bin\bdvr-pictures folder.

IN THE GAME
* Click both thumbsticks together to open the VR menu. Its Controls page shows every button.
* "Blood Dragon VR controls.pdf" has the same controls pictures to read before you play.
* The game's button prompts show the VR controls. Their wording is in bin\bdvr-prompts.txt (plain text, editable).
* Settings live in bin\fc3vr.ini. The log is bin\fc3vr.log: please include it with bug reports.

WON'T START, STAYS FLAT OR CRASHES AT START-UP
Quickest start: run Setup and choose Check my PC. It checks most of the steps below, says what
is left, fixes what it can and shows how the last game run went. Otherwise go through these in
order and stop at the first one that fixes it.
1. Read the red note. When VR can't start, the mod puts a red note on your desktop saying why
   (no headset found, wrong OpenXR runtime, another copy of the mod...). Do what it says. With
   no headset found, the mod keeps trying, so just connect the headset.
2. Check the headset side. Virtual Desktop connected, with its OpenXR runtime set to VDXR.
   Setup's main menu shows your OpenXR runtime: it must not say 64-BIT ONLY (Pimax and some
   others: set SteamVR as the OpenXR runtime instead).
3. Is there a log? Look for bin\fc3vr.log (or %localappdata%\BloodDragonVR\fc3vr.log if the game
   folder can't be written). No log at all means the mod never loaded: usually antivirus. Open
   Windows Security, Virus & threat protection, Protection history. If Blood Dragon VR is there,
   choose Actions, Allow (or Restore). Then run Setup again and choose Install (it uses
   dinput8.dll). Game under C:\Program Files (the Ubisoft Connect default): Check my PC can
   let the game save its settings and log there. Controlled folder access (ransomware protection)
   can block the game's saves: Check my PC tells you how to allow the game.
4. Turn off overlays and recorders: RivaTuner / MSI Afterburner, Discord, the Steam, Ubisoft
   Connect and NVIDIA overlays, OBS game capture, ReShade. They hook the same graphics as the
   mod.
5. NVIDIA cards: Threaded optimization Off for fc3_blooddragon_d3d11.exe. Check my PC can set
   it for you (or see Setup's tips, NVIDIA CONTROL PANEL).
6. Does the game start without the mod? Open bin\fc3vr.ini and under [bd] set Engine=0 (flat
   picture, VR hooks off). If it still crashes, the cause is the game or the PC, not the mod:
   check overlays again, and in Steam or Ubisoft Connect verify the game files, then run Setup
   again. Set Engine=1 afterwards.
7. Steam copy stuck at the Ubisoft splash screen or "Game installation not found": run Setup and
   choose Repair Steam registration.
8. Still stuck? Tell us. Run Setup and choose Make a problem report: it puts one text file on
   your desktop with your PC, headset runtime and the end of the log. Open
   github.com/DrGonzaga/blood-dragon-vr/issues/new/choose, pick the bug report, and drag that
   file (and bin\fc3vr.log, zipped if it is big) into the form. A GitHub account is free.

ASK AN AI ASSISTANT TO WALK YOU THROUGH IT
An AI assistant (ChatGPT, Claude, Copilot, Gemini...) can take you through the steps above one
at a time. Run Setup and choose 7 Ask an AI for help: it copies this question for you. Paste it
into the assistant, fill in the parts in [square brackets] and attach your problem report
(Setup, Make a problem report). AI assistants can be wrong: never turn off your antivirus
completely and never paste commands it gives you. The question:

  I'm trying to get the Blood Dragon VR mod working on my Windows PC. It's a free VR mod for
     the game Far Cry 3 Blood Dragon: https://github.com/DrGonzaga/blood-dragon-vr
  I'm not a technical person, so please keep it simple.

  What happens: [the game won't start / it starts but stays flat on the monitor / it crashes at
     start-up / something else: describe it]
  My headset: [e.g. Quest 3], connected with [e.g. Virtual Desktop / Quest Link / SteamVR]
  My copy of the game is on: [Steam / Ubisoft Connect]
  I've attached my problem report (Setup > Make a problem report puts it on my desktop) and any
     screenshots of error messages.

  Please:
  1. Read my report and the mod's troubleshooting steps here:
     https://github.com/DrGonzaga/blood-dragon-vr#wont-start-stays-flat-or-crashes-at-start-up.
     Then tell me the most likely cause in one or two sentences.
  2. Walk me through the fix one step at a time: exactly where to click and what to type. Wait
     for me to say "done" or send a screenshot before giving the next step.
  3. Use the mod's own Setup first (Check my PC, Install, Repair Steam registration) before any
     manual change.
  4. Keep my PC safe. Don't have me turn off my antivirus, Windows Security or the firewall
     altogether; only allow the one Blood Dragon VR file if it was blocked. Only download the
     mod from its GitHub Releases page. Don't give me scripts or commands to paste. For every
     change, tell me how to undo it.
  5. If we can't fix it, help me write a short bug report for
     https://github.com/DrGonzaga/blood-dragon-vr/issues/new/choose with my problem report
     attached.

PLAYING OFFLINE (UBISOFT CONNECT)
The game's online services are closed, but Ubisoft Connect can still get in the way (sign-in
windows, its overlay, waiting for the internet). First sign in to Ubisoft Connect once while
online and tick "Remember me". Every offline method needs that one sign-in.
* Nothing to do for the game itself: the mod answers the game's own internet calls with "no
  internet", and the desktop shortcut starts the game with its own -offline switch (an option
  when you install).
* Easiest: in Ubisoft Connect, open the menu (three lines, top left) and choose Go Offline. It
  restarts offline. Steam copies: you can also set Steam to Offline Mode. To undo, choose Go
  Online in the same menu.
* Advanced, settings file: close Ubisoft Connect completely (also from the system tray). Press
  Win+R, type %localappdata%\Ubisoft Game Launcher and press Enter. Open settings.yml in
  Notepad, change offline: false to offline: true and save. Optional: right-click the file,
  Properties, tick Read-only, so Connect can't change it back. To undo, untick Read-only and set
  it back to false. Connect updates can ignore this.
* Advanced, firewall: open "Windows Defender Firewall with Advanced Security", then Outbound
  Rules, New Rule, Program. Pick UbisoftConnect.exe in the Ubisoft Game Launcher folder (usually
  C:\Program Files (x86)\Ubisoft\Ubisoft Game Launcher), then Block the connection, all
  profiles, and give it a name. Do the same for upc.exe. Connect then always starts offline. To
  undo, delete the two rules. This blocks Connect for all your Ubisoft games.
* While offline, cloud saves don't sync (your saves stay on your PC) and Ubisoft's store and
  challenges are off.

KNOWN LIMITS
* Made and tested on one PC (Quest 3, Virtual Desktop, NVIDIA). Other headsets should work but are
  untested. The picture starts at your headset's recommended size; for a sharper one raise
  Render scale on the VR menu's Graphics page (Save for next start, then restart).
* The game's online features are switched off by the mod (Ubisoft's servers for this game are closed).

CREDITS
Vibe coded with Claude by the submissive lab-rat DrGonzaga
Far Cry 3 Blood Dragon is (c) Ubisoft. This mod contains no game files.
Third-party code and the menu font: see THIRD-PARTY-NOTICES.txt.

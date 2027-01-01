Local split screen for GoldenEye: Source: up to 8 players on one PC, each with their own controller, on one or two monitors.

![8 players over 2 displays](https://raw.githubusercontent.com/T3chnobone/Goldeneye-Source-Modded-with-8-Player-Splitscreen/ges-splitscreen/docs/screenshots/02-8-players-2-displays.png)

## Install

1. Download **GES-SplitScreenMod-Setup.exe** below and run it. It asks GitHub for the latest release and downloads that (checked against the published SHA-256). No internet on the gaming PC? Use **GES-SplitScreenMod-Setup-0.4.0.exe**, which has the files inside.
2. Start the game from the desktop shortcut. It runs **GoldenEyeSource.exe** in the mod folder, which starts the game without opening the Steam library (Steam still has to be installed and signed in).

The setup checks for Steam, Source SDK Base 2013 Multiplayer and GoldenEye: Source 5.0.6, backs up every file it replaces and adds an uninstaller that puts the originals back. Running it again updates the mod. Windows may say "Windows protected your PC" because the setup isn't code-signed: click **More info > Run anyway**.

## What's new since v0.1

### Menus and controllers
- **Press START, Player One**: the menus open on a Press START screen; the controller that presses START is player 1 and picks their profile on the Profiles page, then accepts it with **A**. Guests accept theirs with A too, and the match starts once everyone has.
- Player 1's controller drives the game's own menus and dialogs with the right stick (cursor) and right trigger (click); the menu cursor appears where it's needed, also in drop-down lists.
- Player 1's profile name is the name used in the match.
- Button prompts match each player's controller (Xbox, PS4, PS5, Switch); PS4 / PS5 light bars and player lights show each player's colour and number.
- The lobby's Players list shows a picture of each player's controller.
- **Pad Hub** support: share the lobby, profiles, scores and menu control with the Pad Hub tray app, and controllers from the last game join as the same players.
- The map is picked from pictures, with **GoldenEye** and **Half-Life 2** tabs.
- "Split Screen mod by" credit and the mod's version on the main menu, with a check for a newer release on GitHub.
- INVITE FRIENDS opens the Steam friends list; every profile can join (no Invited setting).

### In a match
- **New START menu Scores page**: Play / Pause game side by side, your rank and the placings. **Pause game** pauses the match for everyone, and every other view says so.
- **Hold reload to open doors** (like the N64 game): tap X / Square to reload, hold it to use.
- **Play Again / Return to Menu** after a match, one match report, team games with one player per team.
- Teams come from the game mode; team icons and weapon zoom work for every player; each player's zoom only changes their own gun.
- 4 second respawn delay; the radar shows the other team and sits right in tall views (5-8 players).
- **Custom characters**: import a head (OBJ / MDL) and pick a texture image for it, wrapped around the head.

### Cheats page
- **Jump height** (Normal, High, Moon) and **Turbo mode** (Slow to Light speed), **No Radar**.
- **Health Display**: a small copy of your health and armour dials in the corner of your view.
- **Laptop Gun**: everyone spawns with a Laptop Gun; its secondary fire throws it down as a sentry gun.

### Half-Life 2: Deathmatch (if you own it)
- Import HL2DM's **characters**, **maps** and **weapons** (SMG grenades, shotgun double shot, crossbow that pins bodies to walls, laser guided RPG, SLAM, gravity gun and more). Nothing of Valve's is shipped: it's read from your own install.
- HL2DM maps get GoldenEye weapon spawns, team spawns and map pictures; the airboat works for every split screen player.

### Fixes
- Create Server no longer crashes when you press Play.
- No crash when a guest's ragdoll is made.
- Shotgun shells refresh properly.
- Refracting glass (Complex's light covers) draws right in split screen.
- Web setup backs up files correctly on short temp paths and touches nothing until the download is good.

Full details: [SPLITSCREEN.md](https://github.com/T3chnobone/Goldeneye-Source-Modded-with-8-Player-Splitscreen/blob/ges-splitscreen/SPLITSCREEN.md)

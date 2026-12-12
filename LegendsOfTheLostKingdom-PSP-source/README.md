# Legends of the Lost Kingdom: Echoes of Aerthal

An original 3D open-world action-adventure for the **Sony PSP**, written in C on the open-source PSPSDK (sceGu/sceGum hardware 3D).
It runs at the native 480×272 resolution, is frame-locked to 30 FPS, works fully offline, and plays in **PPSSPP on Android**.

All characters, world, story, creatures, models, music and art are original.

---

## The game

A century ago **Morvakar, the Hollow King** seized the Sky Citadel above the Kingdom of Aerthal. You are **Kael**, the last Dawnwarden. Lumen, the shrine spirit, wakes you from a long sleep. Restore the three temple seals, break the barrier, ride the Skywell winds and end the Hollow King's reign.

**World (≈290 × 290 m, seamless)**
- Brindlehollow village with 7 NPCs: an elder, a merchant, a smith, a hunter, a sage, a bard and a child
- Western forest, the red eastern badlands, snowy northern peaks, Mirror Lake (with an islet) and a cliff waterfall
- Ancient ruins with arches and pillars, 12 hidden chests and 12 Sky Feathers to collect
- Five floating islands, reached with the Skywell updraft, and the Sky Citadel
- Day/night cycle (24-minute day) and dynamic weather: clear, cloudy, fog, rain and thunderstorms
- Glimmer Cave, an underground dungeon

**Hero abilities**
- Walk, run, jump, **climb any cliff or wall** (stamina-based, slippery in rain), swim, dodge-roll
- **Windcloak glider**: press X in mid-air
- Sword-and-shield combat with a 3-hit combo, blocking, **perfect guard** that reflects projectiles, and lock-on targeting
- Bow and arrows with an over-the-shoulder aim mode
- Three magic abilities, one earned in each temple:
  - **Gale Burst**: wind gust that spins windmills, shoves blocks and knocks flyers down; use it while gliding for a boost
  - **Ember Rune**: fireballs that light braziers and burn brambles
  - **Stone Lift**: raises stone pillars from rune stones, or anywhere in the overworld
- Gathering: chop trees for wood, mine ore and crystals, pick herbs, take monster parts
- Crafting at the village cauldron: Healing Draughts, Stamina Tonics and arrows
- Weapon and shield upgrades at the smith (3 levels each), plus a shop
- Heart containers; every 4 Sky Feathers raise max stamina

**Dungeons and bosses**

| Dungeon | Puzzle | Boss |
|---|---|---|
| Temple of Winds (west forest) | Push blocks onto plates, spin windmills | Tempest Warden (flying; knock it down with Gale) |
| Temple of Embers (east crags) | Burn brambles, light 3 braziers | Cinder Wyrm (burrows; strike when it surfaces) |
| Temple of Stone (north peaks) | Raise pillars, strike crystal switches on ledges | Stone Colossus (jump its shockwave; hit the core) |
| Glimmer Cave (south-east) | Exploration, crystals, a lost item | — |
| Sky Citadel | Combat gauntlet | **Morvakar, the Hollow King** (2 phases) |

**Quests:** the main story plus 3 side quests (Pip's Lantern, Hunter's Bounty, Tobb's Crystals), with NPC dialogue throughout.

**Enemies:** Bramblings, Hollow Knights (stronger at night) and Wisps (ranged).

**Presentation:** stylised low-poly 3D, flat-shaded terrain with baked lighting, distance fog, a sun and moon, stars, clouds, rain streaks, lightning, particle effects, and a procedurally synthesised original soundtrack (title, field, night, village, temple, cave, boss, final battle, ending) with sound effects.

**Menus:** title screen, story intro, pause menu (map with markers, inventory, quests, system), settings (music and SFX volume, camera speed, invert camera, minimap), save/load, game over, and ending credits.

---

## Controls

| Button | Action |
|---|---|
| Analog stick | Move |
| X | Jump / Interact / Glide (in air) / Climb-jump |
| Square | Attack (sword) / Shoot (bow) |
| Circle | Dodge roll / Let go while climbing / Swim dash |
| Triangle | Use magic ability |
| L | Lock-on to enemy (tap with no enemy nearby to re-centre the camera) |
| R | Block with shield (sword) / Aim (bow; the stick aims) |
| D-pad Left/Right | Rotate camera |
| D-pad Up | Switch Sword ↔ Bow |
| D-pad Down | Drink a Healing Draught |
| SELECT | Switch magic ability |
| START | Pause menu: map, inventory, quests, save/load, settings |

Tip: walk into a cliff and keep pushing to start climbing. Glide into the Skywell column (north of the Dawn Shrine) to soar to the floating islands.

---

## Building the ISO

The game compiles with the free [PSPDEV toolchain](https://pspdev.github.io). Choose one of these three methods.

### A) GitHub (no install needed, easiest)
1. Create a new GitHub repository and upload this whole folder, including the hidden `.github` folder.
2. Open the **Actions** tab. The *Build PSP game* workflow runs automatically, or start it with **Run workflow**.
3. When it finishes (about 2 minutes), download the **LegendsOfTheLostKingdom-PSP** artifact. It contains:
   - `LegendsOfTheLostKingdom.iso`
   - `PSP/GAME/LOTLK/EBOOT.PBP`

### B) Any PC with Docker
```sh
sh build.sh
```

### C) Native PSPDEV install
```sh
make
sh tools/build_iso.sh      # needs python3 + genisoimage/mkisofs/xorriso
```

---

## Installing on Android (PPSSPP)

1. Install **PPSSPP** (free) from the Google Play Store.
2. Copy `LegendsOfTheLostKingdom.iso` to your phone, for example to `Download/` or a `PSP/` folder, using a USB cable or cloud storage.
3. Open PPSSPP, tap **Games**, browse to the folder and tap the game. That's it.
   - *Alternative:* copy the `PSP/GAME/LOTLK/` folder into PPSSPP's memory-stick folder (`PSP/GAME/`) and the game appears in the list.
4. Recommended PPSSPP settings: **Rendering resolution 2× or higher**, **Frame skipping off**, **Backend: Vulkan** (or OpenGL if Vulkan has glitches).
5. Save in-game from **START → SYSTEM → Save Journey**. Saves go to PPSSPP's memory stick (`PSP/SAVEDATA/LOTLK00001`). PPSSPP save states also work.

The game also runs on real PSP hardware with custom firmware: copy the ISO to `ISO/`, or the EBOOT folder to `PSP/GAME/`.

---

## Source layout
```
src/game.c      main loop, story, NPCs, quests, menus, HUD, sky & weather, save/load
src/world.c     procedural terrain, landmarks, objects, dungeon maps, puzzles
src/entities.c  player controller, combat, enemies, bosses, projectiles, particles, models
src/gfx.c       GU renderer: primitives, billboards, fonts, 2D UI
src/audio.c     synthesiser: 9 original music themes + sound effects
tools/          PARAM.SFO generator + ISO packager
```

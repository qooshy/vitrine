# Vitrine in detail

A light, read-only Windows viewer for League of Legends champion skins: models, animations and effects.
It reads the League install on this PC, ships none of Riot's art, and never writes to the game folder,
touches the game process or exports files.

Run `dist\Vitrine.exe`. If League isn't found: `Vitrine.exe --league "D:\Games\League of Legends"`.

## Use

- **Left:** champions and skins with their folder ids (`1` Annie, `1001` Goth Annie), chromas under the open skin. Just type to search a name or an id; Enter loads the first match.
- **Right:** Animations (a dot means it carries effects), Effects (click to play one alone, again to stop), Parts, Forms (ult, buffs and skin upgrades), and Models (pets, summons, other forms).
- **View:** drag to turn, right-drag to move, wheel to zoom. Space plays or pauses, up and down change skin, Esc clears the search.
- **Background:** the round swatch next to the time goes through dark, green screen, blue screen, white and grey. The floor grid hides on flat colours.
- **EN / FR** switches the names. French needs the French client files.

## Figures

i5-9600K, RTX 4060, 2560x1440 at 240 Hz, patch 16.24, 31 December 2026:

| | |
|---|---|
| Exe | one file, about 1.2 MB, no runtime to install |
| Process start to first frame | 0.24 to 0.38 s |
| Idle, paused or minimised | 0.00% CPU, nothing is drawn |
| Playing | 2% to 6% of one core |
| Memory | 44 to 57 MB working set, 114 to 145 MB private, mostly the graphics driver |

Drawing is capped at about 60 frames a second on any display.

## What was checked

`check\check.ps1` runs the app's own code on every skin without a window; [CHECKING.md](CHECKING.md) explains how. On patch 16.24:

- 9,328 of 9,328 skins and chromas load.
- 20,401 model loads including extra bodies, 12,653 form switches, 280,701 attack and spell animations, and every animation and effect of each. Two animations are empty in the game's own files, and one skin (11116) names 2 files the game doesn't have.

That proves files load and effects run, not that each one looks right. About 130 skins and effects were checked by eye, without a side-by-side against the game.

## Forms

In game, many auras, body parts, textures and colours depend on a condition: the ult is active, a buff has stacks, an upgrade is chosen, an animation plays. Vitrine reads those conditions and lists each buff and upgrade a skin reacts to. An ability's form also switches on by itself while one of its animations plays. Conditions about a real match (enemies, grass, damage taken) count as false.

## Spells

The buttons under the champion play whole abilities. Vitrine builds them for each champion from three sources, in this order: the names of the animations, the champion's spell records, and the animation tree.

- **The tree:** many spells are a sequence (windup, loop, winddown), layers over parts of the body, a pick of variants, or a choice by state. Vitrine plays these as the game does, with a short blend between steps, and includes the effects hung on the whole sequence. A loop is held for about two seconds. The same tree makes the combined animations in the list.
- **Order:** `Spell1` to `Spell4` are usually Q W E R, but not for all: Cho'Gath's Q is `Spell4`. The records say so, and some of them are leftovers, so Vitrine follows a swap only if it fits with the others and the sounds and effects the animations start don't name another ability.
- **Variants:** animations such as `Spell1_Dash` or `Spell3B` become further clicks on the same button. Turns, runs and one-clip-per-angle versions are left out. The names are Riot's own, so some variants are odd ones.
- **Attacks:** A has one step per attack animation, plain ones first, then the critical hit, then those for ults, passives and towers. A champion without an animation for it (Jinx, Yasuo) swings as usual with the critical hit's own effects; one without either has no critical step.
- **Emotes** follow the game's keys, Ctrl+1 to Ctrl+4. About 20 older champions have no joke animation. The fifth is the `Toggle` or `Transform` animation of skins such as Revenant Reign Viego and Immortalized Legend Ahri; whether `Transform` is on Ctrl+5 in the game isn't in the files.
- **Charged spells** go off when they are let go, others with the cast.
- **No animation:** some abilities have none (Garen's W), so the champion stands while the effects play.

The game starts most of a spell's effects from its spell code, not from the animation. Vitrine puts them back when you play an attack or spell:

- The champion's spell records name the missile and hit effect, the cast time, speed and hand it leaves from.
- The other layers (cast, ground marker, beam, impact, area) are matched by name, such as `Ezreal_Base_R_cas`, one of each kind. That includes what a spell leaves standing for a while, like Syndra's spheres. A clip's own effects are never doubled.
- Spells the records call aimed at an area land ahead, even when their only effect is named after the cast.
- Missiles fly along their own axis, and rings, orbits and meshes turn with them. One that has a ground marker, a fixed flight time and no hand to leave from drops from the sky; that rule is a guess. A beam on a missile leads back to the hand that threw it.
- The timeline runs on until the last effect ends, with the skin back in its idle pose, and the camera moves ahead to keep it in view.

Layers that coat the target's body are left out, since there is no target. The Effects button turns all of it off.

## Custom skins

A mod's files are laid over the game's: Vitrine asks the mod first, then the champion's archive, the shared ones, and last the interface and Summoner's Rift archives, which mods may lean on because a match loads them.

- **`.fantome`**: loose files (`WAD/Annie.wad.client/...`, by path or by hash) and whole archives, stored or compressed. When both hold a file, the loose one counts.
- **`.modpkg`**: format version 1, base layer only.
- The skin shown is the lowest one the mod defines anew; if it defines several, they are listed under it. A mod that only swaps files is matched to the first skin made of those files.
- **Not shown:** edits to game data (`game_data`), optional layers, Zip64 and password-protected zips. Vitrine says so, and names files that are missing or can't be read.
- Mods that change no champion (maps, interface, sounds) open with a line saying what they change.

`--mod FILE` opens one, `--mods REPORT` tries the whole library, `--magnolia FOLDER` looks for Magnolia's folder elsewhere.

## Shading

Special skin materials are drawn by the game's own compiled shaders, read from the install at run time. A material names its shader and switches, those pick one of thousands of prebuilt variants, and the compiled code still names its inputs, so textures and values go where the game puts them. Nothing of Riot's is copied into Vitrine. If a shader can't be loaded, a built-in imitation takes its place.

Ordinary parts use the same formula as the game's own skin shader, including the reflection image, gloss map, glow map and rim light a skin can carry. Metal and other shiny materials reflect the probe image that Summoner's Rift itself uses, and the sun comes from the map's own settings. Parts are drawn in the order the skin asks for, with each material's culling and depth rules.

Particles use Vitrine's own shaders, with the dissolve, edge glow, reflection and soft-edge formulas the game uses.

## Doesn't match the game

- **Light and glow strength are estimated.** The sun's direction and the reflections are the map's own, but the ambient light is a fixed bright spot (the map's light grid wasn't found) and how strongly the glow spreads is a judgement by eye.
- **No target:** beams between two bones are drawn between them. Everything aimed at an enemy goes to a spot up to 550 units ahead, because nothing is being hit. A missile picked from the effect list stays in place.
- **Spells are staged, not simulated:** see below. Some champions name their effects unusually, so a spell can miss a layer or show one from another variant; every effect is still in the list.
- **Unknown meaning:** `miscRenderFlags` (on 43% of emitters) is ignored; nobody has documented it and its effect isn't clear from the data. `uvMode` 1 is read as "pinned to the screen" and 2 as "fixed outline, moving picture", from usage and the game's shaders; 3 and 4 are rare and ignored.
- **Estimated:** the unit of particle spin curves (radians per second), scroll direction on tiled beams, blend modes 0, 2, 3 and 5, stencil modes, colour lookups, emission by speed, noise and orbit fields, and which effects show at rest.
- **Left out:** following terrain, scaling to the size of a target, spectator rules, texture transitions, ground projection fading, colour along beams.
- **Animations:** single clips only. Blends, sequences and random picks made by the game aren't. Some names are file names or, for new clips, a hash such as `0x5e9b0000`.
- No sound.

## Build

Needs [Blood](https://github.com/anomalyco/blood) 0.0.28, Clang 16+ with `lld-link`, the MSVC build tools and a Windows SDK.

```powershell
.\build.ps1
```

It looks for the toolchain in `%USERPROFILE%\.blood` (`toolchain\bin`, `llvm\bin`), or uses `PATH`. Blood is pre-alpha, so a newer version may refuse this code. The exe needs a CPU with AVX2.

| Path | Contents |
|---|---|
| `src/data.blood` | Archives and property files |
| `src/model.blood` | Meshes, skeletons, textures, animations |
| `src/mods.blood` | Custom skins: reading `.fantome` and `.modpkg`, Magnolia's list |
| `src/real.blood` | Loading and running the game's shaders |
| `src/material.blood` | Material inputs, and the fallback imitation |
| `src/mood.blood` | Forms: conditions, auras, upgrades |
| `src/fx.blood` | Particle engine |
| `src/scene.blood` | Loading a skin, playback, drawing |
| `src/ui.blood`, `src/main.blood` | Interface, input, command line |
| `native/` | Window and Direct3D 11 layer in C, shaders, name list |
| `tools/` | Python scripts behind `names.zst` (clip names, from CommunityDragon's public hash lists, which state no licence) |
| `tools/icon.ps1` | Draws the icon |

Other options: `--skins FOLDER` (a LeagueSkins collection, for this run only), `--skin ID`, `--body NAME`, `--anim NAME`, `--cast Q2` (an ability and variant), `--fx NAME`, `--time S`, `--shot FILE.bmp`, `--mods FILE`, `--bench FILE`.

The file readers were written for this project; no parser code was copied. Vitrine isn't endorsed by Riot Games.

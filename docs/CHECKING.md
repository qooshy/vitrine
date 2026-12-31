# Checking a change

`check\check.ps1` runs the app's own code on real skins from the installed game and compares what each one would put on screen with a reference. It names the skins that changed and what about them changed.

| Command | When |
|---|---|
| `check\check.ps1` | after every edit: the quick set |
| `check\check.ps1 -Full` | every skin: before a release, after a League patch, or after changing how archives or property files are read |
| add `-Accept` | keep this run as the reference, once its changes are the ones you wanted |
| `check\check.ps1 -Pick` | choose the quick set anew, after adding a feature or after a patch; then `-Full -Accept` |
| `check\check.ps1 -Prove` | plant the bugs of `check\bugs.ps1`, one at a time, and see that the quick set finds each |
| `check\check.ps1 -Prove -Random 20 -Seed 3` | the same with random slips |

## How it works

- **A stand-in for the graphics card.** The app reaches the screen only through the `Win` service. The checker is the app's source with `check/win.blood` in its place: a Blood layer that draws nothing and hashes all it is given. A picture or mesh gets a handle made from its content, so results don't depend on loading order.
- **Fingerprints, not counts.** Each skin and each of its bodies has thirteen: model, pictures, body, materials, standing effects, animations (every clip at four moments), forms, spells (played to the end), effects, names, messages, the fallback materials, and the ability buttons. Every spell and effect starts from the same clock and random seed.
- **A quick set that covers everything seen.** `-Pick` compiles the checker so that every branch of the app's code leaves a mark, adds the kinds of data each skin holds in fields the source mentions, and picks greedily the cheapest skins that together show every trait. Skins that broke in the past are always in, and so are the side panels, the catalogue, the mods in Magnolia's library and damaged copies of one of them.
- **Workers** take one champion at a time, longest first, at idle priority with one core left free. They pause while a match is on, which is read from the list of running programs; nothing is attached to the game.

The reference holds ids, hashes and counts only. `check/quick.txt` is in the repository; `full.txt` (3 MB) and `mods.txt` (your own mods) stay on your PC. A skin whose champion archive changed is marked as such, so a patch isn't mistaken for a bug. After a patch, run `-Full -Accept` from a version you trust before editing.

None of this is in `Vitrine.exe`.

## What it can't tell

- Whether a skin looks right next to the game. It finds what changed, not what was wrong from the start.
- What the shaders and Direct3D do with the data (`native/shaders.hlsl`, `native/win.c`), the window, the mouse and the real fonts.
- Data that no skin on this PC has, and what the quick set doesn't reach with the right values: only a full run covers every skin.
- Speed and memory use.

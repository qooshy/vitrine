# Changelog

Versions are `major.minor.patch`, by what a release means to someone using Vitrine:

- **Major:** the way you use it, or what it shows for most skins, changes in a big way.
- **Minor:** something new you can do; the rest stays as it was.
- **Patch:** fixes, small improvements to what is there, or new League patches supported.

The biggest change decides. Changes nobody sees while using it (tests, tools, documents) don't make a release by themselves.

## 2.1.0 (1 January 2027)

- New: an A button plays basic attacks and the critical hit with their effects.
- New: an emote button goes through joke, taunt, dance and laugh, and a fifth emote on skins that have one, such as Revenant Reign Viego.
- New: the letters in the lists also mark attacks and critical hits.
- Fixed: critical hits use their own effects where the skin has them.
- Fixed: attacks no longer borrow effects from abilities or other skins, and steps from an attack into a walk no longer launch one.

## 2.0.1 (31 December 2026)

- Fixed: abilities of eight champions whose animations are numbered in another order played each other's: Cho'Gath, Malphite, Zilean, Singed, Bard, Vi, Naafiri and Xerath.
- Fixed: some spells aimed at the ground went off on the champion, such as Cho'Gath's spikes, Veigar's cage and Trundle's pillar.

## 2.0.0 (31 December 2026)

Abilities play whole, and most champions' spells look different from before.

- New: Q W E R buttons play an ability from windup to release with its effects, with variants on further clicks; P plays the passive.
- New: combined animations (sequences, layers, variants) are read, with the effects hung on them. Before, about a sixth of all animations were left out.
- New: a letter on each animation and effect says which ability it belongs to.
- Fixed: rings and orbits on missiles stood upright instead of lying flat.
- Fixed: beams made of a mesh were flat strips, such as Karthus's wall and Blitzcrank's cable.
- Fixed: what a spell left on screen stayed when another one was chosen.

## 1.3.0 (31 December 2026)

- New: custom skins, from Magnolia's library or a `.fantome` or `.modpkg` file.
- Removed: the `--check` option; `check\check.ps1` replaces it for those who build Vitrine.

## 1.2.0 (31 December 2026)

- New: choose the LeagueSkins folder; Vitrine remembers it. By the rule above this was a patch, 1.1.1.

## 1.1.0 (31 December 2026)

- New: the skin number opens that skin's LeagueSkins file in File Explorer.

## 1.0.0 (31 December 2026)

- First public release.

# Vitrine

A small Windows viewer for League of Legends champion skins: models, animations, forms and spell effects. One exe of about 1 MB, written in [Blood](https://github.com/anomalyco/blood) with a thin C and Direct3D 11 layer.

It is a viewer only. It reads the League install already on your PC, never writes to the game folder, never touches the running game, and doesn't export anything.

## Use

Download `Vitrine.exe` from the [latest release](https://github.com/qooshy/vitrine/releases/latest) and run it; there is nothing to install. You need 64-bit Windows 10 or 11, League of Legends, a CPU with AVX2 and Microsoft's [Visual C++ runtime](https://aka.ms/vs/17/release/vc_redist.x64.exe), which most PCs already have.

The exe isn't code-signed, so Windows may warn about it. [SECURITY.md](SECURITY.md) shows how to check its hash. To build it yourself, see [docs/DETAILS.md](docs/DETAILS.md#build).

- **Left:** champions and skins. Type a name or an id to search.
- **Custom skins:** the second tab on the left lists the mods in Magnolia's library, by champion; a dot marks the ones switched on. You can also open or drop any `.fantome` or `.modpkg` file. Vitrine only looks at them: it never changes, installs or exports a mod.
- **Q W E R:** the buttons play each ability from start to end with its effects: windup, hold and release. Dots under a letter are variants; click again for the next one. P is the passive.
- **A:** basic attacks, then the critical hit, with their missile and hit.
- **Smiley:** emotes. Each click plays the next one: joke, taunt, dance, laugh, and a fifth on the few skins that have one.
- **Right:** animations, effects, parts, forms (ults, buffs, upgrades) and extra models. The letter on a row is the ability or attack it belongs to.
- **Skin number:** if you have a copy of [LeagueSkins](https://github.com/Alban1911/LeagueSkins), click the number next to the name to show that skin's file in File Explorer. Vitrine looks for the folder in Documents, Downloads and on the desktop. To choose another one, click the "LeagueSkins" line under the name; it remembers your choice.
- **Mouse:** drag to turn, right-drag to move, wheel to zoom. Space plays or pauses.

It doesn't match the game exactly. What is estimated or missing is listed in [docs/DETAILS.md](docs/DETAILS.md#doesnt-match-the-game).

## Based on

- **Riot Games:** every model, texture, animation, effect and shader shown comes from Riot's League of Legends, read from your own install. None of it is in this repository.
- **[Alban](https://github.com/Alban1911):** the project started from the [LeagueSkins](https://github.com/Alban1911/LeagueSkins) collection, and Vitrine sorts champions and skins by the same ids (`1` Annie, `1001` Goth Annie). No code or files were copied from it.
- **[CommunityDragon](https://www.communitydragon.org/):** its public hash lists give the animations their names.

## Licence

Vitrine's own code is under the [MIT licence](LICENSE). What that doesn't cover, and the licences of what is built in, is in [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md).

Vitrine isn't endorsed by Riot Games and doesn't reflect the views or opinions of Riot Games or anyone officially involved in producing or managing Riot Games properties. Riot Games and all associated properties are trademarks or registered trademarks of Riot Games, Inc.

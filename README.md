# Vitrine

A small Windows viewer for League of Legends champion skins: models, animations, forms and spell effects. One exe of about 1 MB, written in [Blood](https://github.com/anomalyco/blood) with a thin C and Direct3D 11 layer.

It is a viewer only. It reads the League install already on your PC, never writes to the game folder, never touches the running game, and doesn't export anything.

## Use

You need Windows, League of Legends installed, and a CPU with AVX2. Build it with `.\build.ps1` (requirements are in [docs/DETAILS.md](docs/DETAILS.md#build)), then run `dist\Vitrine.exe`.

- **Left:** champions and skins. Type a name or an id to search.
- **Right:** animations, effects, parts, forms (ults, buffs, upgrades) and extra models.
- **Mouse:** drag to turn, right-drag to move, wheel to zoom. Space plays or pauses.

It doesn't match the game exactly. What is estimated or missing is listed in [docs/DETAILS.md](docs/DETAILS.md#doesnt-match-the-game).

## Based on

- **Riot Games:** every model, texture, animation, effect and shader shown comes from Riot's League of Legends, read from your own install. None of it is in this repository.
- **[Alban](https://github.com/Alban1911):** the project started from the [LeagueSkins](https://github.com/Alban1911/LeagueSkins) collection, and Vitrine sorts champions and skins by the same ids (`1` Annie, `1001` Goth Annie). No code or files were copied from it.
- **[CommunityDragon](https://www.communitydragon.org/):** its public hash lists give the animations their names.

Vitrine isn't endorsed by Riot Games and doesn't reflect the views or opinions of Riot Games or anyone officially involved in producing or managing Riot Games properties. Riot Games and all associated properties are trademarks or registered trademarks of Riot Games, Inc.

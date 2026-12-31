# Security

## What Vitrine does

- Opens League of Legends files for reading only. It never writes to the game folder.
- Doesn't open, read or change the game's process, and doesn't touch Riot Vanguard.
- Makes no network connections. The exe does list `WS2_32.dll`, because Blood's standard library links it, but Vitrine's code never uses it.
- Keeps one setting, the LeagueSkins folder you choose, in `%LOCALAPPDATA%\Vitrine\leagueskins.txt`. Delete that file to forget it.
- Reads Magnolia's library and mod files when you open the Custom skins tab or a mod. It never writes to them.
- Writes other files only when you ask on the command line, with `--shot`, `--check`, `--bench`, `--list` or `--startup`.
- Starts one other program, File Explorer, and only when you click a skin's number. It shows the file in your own LeagueSkins folder and never opens or changes it.
- Doesn't need administrator rights.

## Check your download

Get the exe only from this repository's [releases](https://github.com/qooshy/vitrine/releases). Each one lists a SHA-256 hash. Compare it with yours:

```powershell
Get-FileHash .\Vitrine.exe -Algorithm SHA256
```

The exe isn't code-signed, so Windows may warn that the publisher is unknown. You don't have to trust it: build the tagged source with `.\build.ps1` instead. With the same tool versions the result was byte-for-byte the same as the released exe.

## Report a problem

Please use [private reporting](https://github.com/qooshy/vitrine/security/advisories/new) rather than a public issue. Only the latest release gets fixes.

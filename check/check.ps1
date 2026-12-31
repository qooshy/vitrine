# Checks the app against a reference: every skin's shapes, poses, materials, effects and spells, as fingerprints.
#   check\check.ps1            the quick set, after an edit
#   check\check.ps1 -Full      every skin: before a release, after a League patch, or after changing how files are read
#   check\check.ps1 -Accept    keep this run's result as the reference (with or without -Full)
#   check\check.ps1 -Pick      choose the quick set anew from what each skin exercises
#   check\check.ps1 -Prove     plant known bugs in a copy of the source and see that the quick set finds each
#   check\check.ps1 -Prove -Random 20    the same with small random changes instead of the known bugs
param([switch]$Full, [switch]$Accept, [switch]$Pick, [switch]$Prove, [int]$Random = 0, [int]$Seed = 1, [string]$Bugs = '', [int]$Workers = 0, [string]$Only = '', [string]$Mods = '', [string]$Toolchain = "$env:USERPROFILE\.blood")
$ErrorActionPreference = 'Stop'
$here = $PSScriptRoot; $root = Split-Path $here; $tmp = "$root\tmp\check"
if (Test-Path "$Toolchain\toolchain\bin\blood.exe") {
  $env:PATH = "$Toolchain\toolchain\bin;$Toolchain\llvm\bin;$env:PATH"
  $env:BLOOD_CC = "$Toolchain\llvm\bin\clang.exe"; $env:BLOOD_CACHE_DIR = "$Toolchain\cache"
}
if (-not $env:BLOOD_JOBS) { $env:BLOOD_JOBS = '4' }
$utf8 = New-Object Text.UTF8Encoding $false

# The checker is the app's own source with another graphics layer and another start.
function Copy-Source([string]$to) {
  New-Item -ItemType Directory -Force "$to\src", "$to\native" | Out-Null
  Copy-Item "$root\src\*.blood" "$to\src"; Copy-Item "$here\win.blood", "$here\check.blood" "$to\src"
  Copy-Item "$root\native\*" "$to\native" -Exclude *.tmp; Copy-Item "$here\help.c" "$to\native"
  $main = [IO.File]::ReadAllText("$to\src\main.blood")
  $cut = $main.IndexOf('pub fn main() -> u8 {'); $end = $main.IndexOf("`n}", $cut) + 2
  if ($cut -lt 0) { throw 'main.blood has no main any more' }
  [IO.File]::WriteAllText("$to\src\main.blood", $main.Remove($cut, $end - $cut), $utf8)
  Copy-Item "$here\package.blood" $to
}
function Build([string]$at, [string]$exe) {
  Push-Location $at
  try { blood build vitrine.main --opt 2 -o $exe | Out-Null; if ($LASTEXITCODE) { throw 'the checker does not build' } } finally { Pop-Location }
}
# The same program compiled so that every branch leaves a mark.
function Build-Cover([string]$at, [string]$exe) {
  Push-Location $at
  try {
    if (Test-Path ir) { Remove-Item ir -Recurse }
    blood build vitrine.main --emit ir -o ir | Out-Null; if ($LASTEXITCODE) { throw 'the checker does not build' }
    $clang = "$Toolchain\llvm\bin\clang.exe"
    $jobs = foreach ($f in Get-ChildItem ir\*.ll) {
      $mark = if ($f.Name -match '_std_|const|glue|entry') { @() } else { @('-fsanitize-coverage=inline-8bit-counters') }
      while (@(Get-Process clang -ErrorAction SilentlyContinue).Count -ge 6) { Start-Sleep -Milliseconds 50 }
      Start-Process $clang (@('-O2', '-ffunction-sections', '-Wno-override-module', '-c', "`"$($f.FullName)`"", '-o', "`"$($f.FullName).obj`"") + $mark) -NoNewWindow -PassThru
    }
    $jobs | Wait-Process
    $libs = 'd3d11 dxgi dxguid dwmapi user32 gdi32 ole32 shell32 uuid kernel32 ntdll synchronization ws2_32 bcrypt advapi32'.Split() | ForEach-Object { "-l$_" }
    & $clang -std=c23 -O2 -DWIN32_LEAN_AND_MEAN -DNOMINMAX -DUNICODE -DCOBJMACROS -Wno-override-module (Get-ChildItem ir\*.obj).FullName native\win.c native\help.c -o $exe $libs
    if ($LASTEXITCODE) { throw 'the coverage build failed' }
  } finally { Pop-Location }
}
function Run([string]$exe, [string]$mode, [string[]]$more, [switch]$Quiet) {
  $work = "$tmp\run"; New-Item -ItemType Directory -Force $work | Out-Null
  Get-ChildItem $work -File | Remove-Item
  $words = Get-Content "$root\src\*.blood" -Encoding UTF8 | Select-String '"([A-Za-z_][A-Za-z0-9_]+)"' -AllMatches | ForEach-Object { $_.Matches } | ForEach-Object { $_.Groups[1].Value } | Sort-Object -Unique
  [IO.File]::WriteAllLines("$work\words.txt", $words, $utf8)
  $a = @('--mode', $mode, '--dir', $work.Replace('\', '/'), '--refs', $here.Replace('\', '/')) + $more
  if ($Workers) { $a += '--workers', $Workers }; if ($Only) { $a += '--only', $Only }; if ($Mods) { $a += '--mods', $Mods.Replace('\', '/') }
  $script:said = & $exe @a | ForEach-Object { if (-not $Quiet) { Write-Host $_ }; $_ }
  $LASTEXITCODE
}
# Small random slips in the code that decides what a skin looks like; text and comments are left alone.
function Get-Slips([int]$n, [int]$seed) {
  $swap = @((' + ', ' - '), (' - ', ' + '), (' * ', ' / '), (' < ', ' <= '), (' > ', ' >= '), (' == ', ' != '), (' && ', ' || '), (' || ', ' && '), ('.x', '.y'), ('.y', '.z'), ('.z', '.x'), ('0.0', '1.0'), ('1.0', '0.0'), (' 1)', ' 2)'), ('true', 'false'))
  $dice = New-Object Random $seed; $spots = @()
  foreach ($f in 'model', 'scene', 'fx', 'mood', 'material', 'real', 'stage', 'data', 'math') {
    $lines = [IO.File]::ReadAllLines("$root\src\$f.blood")
    for ($i = 0; $i -lt $lines.Count; $i++) { if ($lines[$i] -notmatch '^\s*(//|@|pub struct|namespace)') { foreach ($s in $swap) { $at = $lines[$i].IndexOf($s[0]); while ($at -ge 0) { $spots += ,@("$f.blood", $i, $at, $s[0], $s[1]); $at = $lines[$i].IndexOf($s[0], $at + 1) } } } }
  }
  for ($k = 0; $k -lt $n; $k++) { ,$spots[$dice.Next($spots.Count)] }
}
if ($Prove) {
  $found = 0; $tried = 0
  $list = if ($Random) { Get-Slips $Random $Seed } else { & $(if ($Bugs) { $Bugs } else { "$here\bugs.ps1" }) }
  if ($list[0] -is [string]) { $list = ,$list }  # a list of one bug arrives unwrapped
  foreach ($b in $list) {
    Copy-Source $tmp
    $file = "$tmp\src\$($b[0])"
    if ($Random) {
      $l = [IO.File]::ReadAllLines($file); $was = $l[$b[1]]
      $l[$b[1]] = $was.Substring(0, $b[2]) + $b[4] + $was.Substring($b[2] + $b[3].Length); [IO.File]::WriteAllLines($file, $l, $utf8)
      $name = "$($b[0]):$($b[1] + 1) '$($b[3])' -> '$($b[4])' in: $($was.Trim())"; if ($name.Length -gt 170) { $name = $name.Substring(0, 170) }
    } else {
      $file = "$tmp\src\$($b[1])"; $t = [IO.File]::ReadAllText($file); $name = $b[0]
      if ($t.IndexOf($b[2]) -lt 0) { "GONE    $name (this code is no longer there: update bugs.ps1)"; continue }
      $at = $t.IndexOf($b[2]); [IO.File]::WriteAllText($file, $t.Remove($at, $b[2].Length).Insert($at, $b[3]), $utf8)
    }
    try { Build $tmp check.exe 2>$null } catch { "NOBUILD $name"; continue }
    $tried++; $clock = [Diagnostics.Stopwatch]::StartNew()
    $code = Run "$tmp\check.exe" quick @() -Quiet
    if ($code) { $found++; "CAUGHT  $name ($([int]$clock.Elapsed.TotalSeconds) s; $(($script:said | Select-String '^CHANGED') -replace 'CHANGED: '))" } else { "MISSED  $name" }
  }
  "$found of $tried caught"
  Copy-Source $tmp
  exit ($found -ne $tried)
}
Copy-Source $tmp
if ($Pick) { Build-Cover $tmp cover.exe; exit (Run "$tmp\cover.exe" pick @()) }
Build $tmp check.exe
$mode = if ($Full) { 'full' } else { 'quick' }
exit (Run "$tmp\check.exe" $mode $(if ($Accept) { @('--accept', '1') } else { @() }))

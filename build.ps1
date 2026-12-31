# Builds dist\Vitrine.exe. Needs Blood 0.0.28, Clang 16+ with lld-link, the MSVC build tools and a Windows 10/11 SDK.
param([string]$Toolchain = "$env:USERPROFILE\.blood", [switch]$Dev)
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
if (Test-Path "$Toolchain\toolchain\bin\blood.exe") {
  $env:PATH = "$Toolchain\toolchain\bin;$Toolchain\llvm\bin;$env:PATH"
  $env:BLOOD_CC = "$Toolchain\llvm\bin\clang.exe"
  $env:BLOOD_CACHE_DIR = "$Toolchain\cache"
}
if (-not $env:BLOOD_JOBS) { $env:BLOOD_JOBS = '4' }
$fxc = Get-ChildItem "${env:ProgramFiles(x86)}\Windows Kits\10\bin\*\x64\fxc.exe" | Sort-Object FullName | Select-Object -Last 1
$inc = "$root\native\shaders.inc"
if (-not (Test-Path $inc) -or (Get-Item $inc).LastWriteTime -lt (Get-Item "$root\native\shaders.hlsl").LastWriteTime) {
  $out = ''
  foreach ($e in 'VSModel','PSModel','PSMat','PSAspect','VSQuad','VSMesh','VSSkinFx','PSFx','VSGrid','PSGrid','VSUi','PSUi','VSFull','PSDown','PSUp') {
    $var = $e.Substring(0,2).ToLower() + $e.Substring(2); $tmp = "$root\native\$var.tmp"
    & $fxc.FullName /nologo /O3 /Qstrip_reflect /Qstrip_debug /T "$($e.Substring(0,2).ToLower())_5_0" /E $e /Vn "${var}_cso" /Fh $tmp "$root\native\shaders.hlsl" | Out-Null
    if ($LASTEXITCODE) { throw "shader $e failed" }
    $out += (Get-Content $tmp -Raw); Remove-Item $tmp
  }
  [IO.File]::WriteAllText($inc, $out)
}
New-Item -ItemType Directory -Force "$root\dist" | Out-Null
Push-Location $root
try {
  if ($Dev) { blood build vitrine.main --dev -o dist\Vitrine-dev.exe } else { blood build vitrine.main --opt s --lto full -o dist\new.exe }
  if ($LASTEXITCODE) { throw 'blood build failed' }
  Copy-Item native\vitrine.ico dist\glass-case.ico
  if (-not $Dev) {
    # A running copy can't be overwritten, but it can be renamed; it goes away on the next build.
    Remove-Item dist\old-*.exe -ErrorAction SilentlyContinue
    if (Test-Path dist\Vitrine.exe) { try { Remove-Item dist\Vitrine.exe -ErrorAction Stop } catch { Rename-Item dist\Vitrine.exe "old-$(Get-Random).exe"; 'Vitrine is open: restart it to get this version.' } }
    Rename-Item dist\new.exe Vitrine.exe
  }
} finally { Pop-Location }

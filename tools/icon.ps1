# Draws Vitrine's icon (a glass case with a glowing gem, on transparency) and writes native\vitrine.ico and native\icon48.png.
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
$native = Join-Path (Split-Path $PSScriptRoot) 'native'
function C($a, $hex) { [Drawing.Color]::FromArgb($a, [Convert]::ToInt32($hex.Substring(0,2),16), [Convert]::ToInt32($hex.Substring(2,2),16), [Convert]::ToInt32($hex.Substring(4,2),16)) }
function P([float[]]$v) { $o = New-Object 'Drawing.PointF[]' ($v.Count / 2); for ($i = 0; $i -lt $o.Count; $i++) { $o[$i] = New-Object Drawing.PointF $v[2*$i], $v[2*$i+1] }; ,$o }
function Rounded($x, $y, $w, $h, $r) { $p = New-Object Drawing.Drawing2D.GraphicsPath; $p.AddArc($x,$y,2*$r,2*$r,180,90); $p.AddArc($x+$w-2*$r,$y,2*$r,2*$r,270,90); $p.AddArc($x+$w-2*$r,$y+$h-2*$r,2*$r,2*$r,0,90); $p.AddArc($x,$y+$h-2*$r,2*$r,2*$r,90,90); $p.CloseFigure(); $p }
function Glow($g, $x, $y, $r, $c) { $p = New-Object Drawing.Drawing2D.GraphicsPath; $p.AddEllipse($x-$r, $y-$r, 2*$r, 2*$r); $b = New-Object Drawing.Drawing2D.PathGradientBrush $p; $b.CenterColor = $c; $b.SurroundColors = @([Drawing.Color]::FromArgb(0, $c)); $g.FillPath($b, $p) }
function Grad($x0,$y0,$x1,$y1,$a,$b) { New-Object Drawing.Drawing2D.LinearGradientBrush (New-Object Drawing.PointF $x0,$y0), (New-Object Drawing.PointF $x1,$y1), $a, $b }
function Draw([int]$size) {
  $b = New-Object Drawing.Bitmap $size, $size; $g = [Drawing.Graphics]::FromImage($b); $g.SmoothingMode = 'AntiAlias'; $g.PixelOffsetMode = 'HighQuality'; $g.ScaleTransform($size / 256, $size / 256)
  $small = $size -le 32
  # The glass case is the whole silhouette: nothing is drawn behind it.
  $dome = New-Object Drawing.Drawing2D.GraphicsPath; $dome.AddArc(32, 8, 192, 192, 180, 180); $dome.AddLine(224, 104, 224, 212); $dome.AddLine(224, 212, 32, 212); $dome.CloseFigure()
  $g.FillPath((Grad 32 8 224 212 (C 120 'a88bff') (C 70 '3f2a80')), $dome)
  $g.SetClip($dome); Glow $g 128 122 104 (C 215 'ffb347'); $g.ResetClip()
  # Gem
  $f = @( @((66,96,94,62,104,96),'ffe2a8'), @((94,62,162,62,152,96,104,96),'fff6dd'), @((162,62,190,96,152,96),'ffcf7d'), @((66,96,104,96,128,184),'f2a02c'), @((104,96,152,96,128,184),'ffc957'), @((152,96,190,96,128,184),'c06f14') )
  foreach ($q in $f) { $g.FillPolygon((New-Object Drawing.SolidBrush (C 255 $q[1])), (P $q[0])) }
  # Glass edge: dark outside, bright inside, so it holds on any wallpaper
  $w = if ($small) { 26 } else { 14 }; $g.DrawPath((New-Object Drawing.Pen (C 255 '35236b'), $w), $dome)
  $w = if ($small) { 13 } else { 7 }; $g.DrawPath((New-Object Drawing.Pen (C 255 'cdbcff'), $w), $dome)
  if (-not $small) { $pen = New-Object Drawing.Pen (C 215 'ffffff'), 11; $pen.StartCap = 'Round'; $pen.EndCap = 'Round'; $g.DrawArc($pen, 54, 30, 148, 148, 192, 46); foreach ($s in @(@(190,50,17), @(62,166,10))) { $x,$y,$r = $s; $g.FillPolygon([Drawing.Brushes]::White, (P @($x,($y-$r),($x+$r*.22),($y-$r*.22),($x+$r),$y,($x+$r*.22),($y+$r*.22),$x,($y+$r),($x-$r*.22),($y+$r*.22),($x-$r),$y,($x-$r*.22),($y-$r*.22)))) } }
  # Gold stand
  $g.FillPath((New-Object Drawing.SolidBrush (C 255 '6b3a0c')), (Rounded 6 204 244 46 16))
  $g.FillPath((Grad 0 208 0 246 (C 255 'ffe09a') (C 255 'c47a22')), (Rounded 11 209 234 36 12))
  $g.Dispose(); $b
}
$sizes = 256, 128, 64, 48, 32, 24, 16; $png = @()
foreach ($s in $sizes) { $m = New-Object IO.MemoryStream; $i = Draw $s; $i.Save($m, [Drawing.Imaging.ImageFormat]::Png); $png += ,$m.ToArray(); if ($s -eq 48) { [IO.File]::WriteAllBytes("$native\icon48.png", $m.ToArray()) } }
$o = New-Object IO.MemoryStream; $w = New-Object IO.BinaryWriter $o; $w.Write([uint16]0); $w.Write([uint16]1); $w.Write([uint16]$sizes.Count); $at = 6 + 16 * $sizes.Count
for ($k = 0; $k -lt $sizes.Count; $k++) { $d = [byte]($sizes[$k] % 256); $w.Write($d); $w.Write($d); $w.Write([uint16]0); $w.Write([uint16]1); $w.Write([uint16]32); $w.Write([uint32]$png[$k].Length); $w.Write([uint32]$at); $at += $png[$k].Length }
foreach ($p in $png) { $w.Write([byte[]]$p) }
[IO.File]::WriteAllBytes("$native\vitrine.ico", $o.ToArray())
if ($args[0]) { $s = New-Object Drawing.Bitmap 480, 524; $g = [Drawing.Graphics]::FromImage($s); $g.Clear((C 255 '16181d')); $g.FillRectangle([Drawing.Brushes]::WhiteSmoke, 0, 262, 480, 262); $x = 2; foreach ($z in 256,64,48,32,16) { $g.DrawImage((Draw $z), $x, 2, $z, $z); $g.DrawImage((Draw $z), $x, 264, $z, $z); $x += $z + 8 }; $s.Save($args[0]) }

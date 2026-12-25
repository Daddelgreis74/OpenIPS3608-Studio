$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing

$outPath = 'c:\Users\dadde\Documents\GitHub\fnirsi-ips3608-studio\firmware\src\ui_fonts.h'

function Quantize-Alpha([int]$lum) {
  if ($lum -lt 40) { return 0 }
  if ($lum -lt 120) { return 1 }
  if ($lum -lt 196) { return 2 }
  return 3
}

function Render-GlyphRows {
  param(
    [string]$Ch,
    [System.Drawing.Font]$Font,
    [int]$CellW,
    [int]$CellH,
    [int]$BaselineOffsetY = 0,
    [switch]$BoostContrast
  )
  # Render on a slightly larger canvas first, measure ink bounds, then center nicely
  $tmpW = [int]($CellW * 2)
  $tmpH = [int]($CellH * 2)
  $bmp = New-Object System.Drawing.Bitmap($tmpW, $tmpH, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
  $g = [System.Drawing.Graphics]::FromImage($bmp)
  $g.Clear([System.Drawing.Color]::Black)
  $g.TextRenderingHint = [System.Drawing.Text.TextRenderingHint]::AntiAliasGridFit
  $sf = [System.Drawing.StringFormat]::GenericTypographic
  $sf.FormatFlags = $sf.FormatFlags -bor [System.Drawing.StringFormatFlags]::MeasureTrailingSpaces

  $drawX = [float]($CellW / 2)
  $drawY = [float]($CellH / 2)
  $g.DrawString($Ch, $Font, [System.Drawing.Brushes]::White, $drawX, $drawY, $sf)
  $g.Dispose()

  # Find tight bounding box across this glyph (only for horizontal centering; vertical uses font reference)
  $minX = $tmpW; $maxX = -1; $minY = $tmpH; $maxY = -1
  for ($y = 0; $y -lt $tmpH; $y++) {
    for ($x = 0; $x -lt $tmpW; $x++) {
      $c = $bmp.GetPixel($x, $y)
      if ($c.R -ge 16) {
        if ($x -lt $minX) { $minX = $x }
        if ($x -gt $maxX) { $maxX = $x }
        if ($y -lt $minY) { $minY = $y }
        if ($y -gt $maxY) { $maxY = $y }
      }
    }
  }

  $bytesPerRow = [int]($CellW / 4)
  $out = New-Object byte[] ($bytesPerRow * $CellH)

  if ($maxX -lt 0) {
    $bmp.Dispose()
    return ,$out
  }

  $inkW = $maxX - $minX + 1
  $srcStartX = $minX - [int][Math]::Floor(($CellW - $inkW) / 2.0)
  $srcStartY = [int]($CellH / 2) + $BaselineOffsetY

  for ($dy = 0; $dy -lt $CellH; $dy++) {
    $sy = $srcStartY + $dy
    for ($bx = 0; $bx -lt $bytesPerRow; $bx++) {
      $byteVal = 0
      for ($p = 0; $p -lt 4; $p++) {
        $dx = $bx * 4 + $p
        $sx = $srcStartX + $dx
        $lum = 0
        if ($sx -ge 0 -and $sx -lt $tmpW -and $sy -ge 0 -and $sy -lt $tmpH) {
          $lum = $bmp.GetPixel($sx, $sy).R
        }
        $a = if ($BoostContrast) {
          if ($lum -lt 28) { 0 } elseif ($lum -lt 85) { 1 } elseif ($lum -lt 140) { 2 } else { 3 }
        } else {
          Quantize-Alpha $lum
        }
        $byteVal = ($byteVal -shl 2) -bor $a
      }
      $out[$dy * $bytesPerRow + $bx] = [byte]$byteVal
    }
  }

  $bmp.Dispose()
  return ,$out
}

function Calibrate-YOffset {
  param(
    [System.Drawing.Font]$Font,
    [int]$CellW,
    [int]$CellH,
    [string]$RefGlyph = 'H'
  )
  $tmpW = [int]($CellW * 2)
  $tmpH = [int]($CellH * 2)
  $bmp = New-Object System.Drawing.Bitmap($tmpW, $tmpH, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
  $g = [System.Drawing.Graphics]::FromImage($bmp)
  $g.Clear([System.Drawing.Color]::Black)
  $g.TextRenderingHint = [System.Drawing.Text.TextRenderingHint]::AntiAliasGridFit
  $sf = [System.Drawing.StringFormat]::GenericTypographic
  $g.DrawString($RefGlyph, $Font, [System.Drawing.Brushes]::White, [float]($CellW / 2), [float]($CellH / 2), $sf)
  $g.Dispose()

  $minY = $tmpH; $maxY = -1
  for ($y = 0; $y -lt $tmpH; $y++) {
    for ($x = 0; $x -lt $tmpW; $x++) {
      if ($bmp.GetPixel($x, $y).R -ge 40) {
        if ($y -lt $minY) { $minY = $y }
        if ($y -gt $maxY) { $maxY = $y }
      }
    }
  }
  $bmp.Dispose()
  $inkH = $maxY - $minY + 1
  $targetTop = [int][Math]::Floor(($CellH - $inkH) / 2.0)
  $srcStartY = $minY - $targetTop
  $offset = $srcStartY - [int]($CellH / 2)
  Write-Host ("Calibrated '{0}' cell={1}x{2} inkH={3} targetTop={4} offset={5}" -f $RefGlyph, $CellW, $CellH, $inkH, $targetTop, $offset)
  return $offset
}

function Print-Preview {
  param([byte[]]$Data, [int]$CellW, [int]$CellH, [string]$Label)
  Write-Host "--- $Label ($CellW x $CellH) ---"
  $bpr = [int]($CellW / 4)
  $chars = @(' ', '.', ':', '#')
  for ($y = 0; $y -lt $CellH; $y++) {
    $line = ''
    for ($bx = 0; $bx -lt $bpr; $bx++) {
      $b = $Data[$y * $bpr + $bx]
      for ($s = 6; $s -ge 0; $s -= 2) {
        $a = ($b -shr $s) -band 3
        $line += $chars[$a]
      }
    }
    Write-Host "|$line|"
  }
}

function Format-GlyphArray {
  param([string]$Name, [byte[][]]$Glyphs, [int]$BytesPerGlyph, [string[]]$Labels)
  $sb = New-Object System.Text.StringBuilder
  [void]$sb.AppendLine("static const uint8_t $Name[$($Glyphs.Count)][$BytesPerGlyph] = {")
  for ($i = 0; $i -lt $Glyphs.Count; $i++) {
    $hex = ($Glyphs[$i] | ForEach-Object { "0x{0:X2}" -f $_ }) -join ','
    $lbl = $Labels[$i].Replace('\', '\\').Replace('*/', '')
    [void]$sb.AppendLine("  {$hex}, /* $lbl */")
  }
  [void]$sb.AppendLine("};")
  return $sb.ToString()
}

# 1. k_font_big (24x32): Bahnschrift Bold digits
$fontBig = New-Object System.Drawing.Font('Bahnschrift', 35, [System.Drawing.FontStyle]::Bold, [System.Drawing.GraphicsUnit]::Pixel)
$offBig = Calibrate-YOffset -Font $fontBig -CellW 24 -CellH 32 -RefGlyph '8'
$bigChars = @('0','1','2','3','4','5','6','7','8','9','-',' ')
$bigGlyphs = @()
$bigLabels = @()
foreach ($ch in $bigChars) {
  $bigGlyphs += ,(Render-GlyphRows -Ch $ch -Font $fontBig -CellW 24 -CellH 32 -BaselineOffsetY $offBig)
  $bigLabels += "'$ch'"
}
Print-Preview -Data $bigGlyphs[0] -CellW 24 -CellH 32 -Label "BIG '0'"
Print-Preview -Data $bigGlyphs[5] -CellW 24 -CellH 32 -Label "BIG '5'"
Print-Preview -Data $bigGlyphs[8] -CellW 24 -CellH 32 -Label "BIG '8'"
$fontBig.Dispose()

# 2. k_font_med (12x16): Bahnschrift Bold ASCII 0x20..0x7E + 0x7F ('°')
$fontMed = New-Object System.Drawing.Font('Bahnschrift', 15, [System.Drawing.FontStyle]::Bold, [System.Drawing.GraphicsUnit]::Pixel)
$offMed = Calibrate-YOffset -Font $fontMed -CellW 12 -CellH 16 -RefGlyph 'H'
$medGlyphs = @()
$medLabels = @()
for ($code = 0x20; $code -le 0x7F; $code++) {
  $ch = if ($code -eq 0x7F) { [char]0x00B0 } else { [char]$code }
  $medGlyphs += ,(Render-GlyphRows -Ch ([string]$ch) -Font $fontMed -CellW 12 -CellH 16 -BaselineOffsetY $offMed)
  $medLabels += ("0x{0:X2}" -f $code)
}
Print-Preview -Data $medGlyphs[0x56 - 0x20] -CellW 12 -CellH 16 -Label "MED 'V'"
Print-Preview -Data $medGlyphs[0x57 - 0x20] -CellW 12 -CellH 16 -Label "MED 'W'"
Print-Preview -Data $medGlyphs[0x7F - 0x20] -CellW 12 -CellH 16 -Label "MED 'deg'"
$fontMed.Dispose()

# 3. k_font_ui (8x11): Bahnschrift Bold ASCII 0x20..0x7E + 0x7F ('°') with contrast boost
$fontUi = New-Object System.Drawing.Font('Bahnschrift', 11, [System.Drawing.FontStyle]::Bold, [System.Drawing.GraphicsUnit]::Pixel)
$offUi = Calibrate-YOffset -Font $fontUi -CellW 8 -CellH 11 -RefGlyph 'H'
$uiGlyphs = @()
$uiLabels = @()
for ($code = 0x20; $code -le 0x7F; $code++) {
  $ch = if ($code -eq 0x7F) { [char]0x00B0 } else { [char]$code }
  $uiGlyphs += ,(Render-GlyphRows -Ch ([string]$ch) -Font $fontUi -CellW 8 -CellH 11 -BaselineOffsetY $offUi -BoostContrast)
  $uiLabels += ("0x{0:X2}" -f $code)
}
Print-Preview -Data $uiGlyphs[0x55 - 0x20] -CellW 8 -CellH 11 -Label "UI 'U'"
Print-Preview -Data $uiGlyphs[0x30 - 0x20] -CellW 8 -CellH 11 -Label "UI '0'"
Print-Preview -Data $uiGlyphs[0x4D - 0x20] -CellW 8 -CellH 11 -Label "UI 'M'"
$fontUi.Dispose()

$header = @"
#ifndef UI_FONTS_H
#define UI_FONTS_H

#include <stdint.h>

/* Generated by firmware/scripts/gen_fonts.ps1 — 2-bit anti-aliased packed MSB-first */

/* 24x32 Bahnschrift Bold: '0'..'9', '-', ' ' (6 bytes/row, 192 bytes/glyph) */
$(Format-GlyphArray -Name 'k_font_big' -Glyphs $bigGlyphs -BytesPerGlyph 192 -Labels $bigLabels)
/* 12x16 Bahnschrift Bold: ASCII 0x20..0x7E + 0x7F=degree (3 bytes/row, 48 bytes/glyph) */
$(Format-GlyphArray -Name 'k_font_med' -Glyphs $medGlyphs -BytesPerGlyph 48 -Labels $medLabels)
/* 8x11 Consolas Bold: ASCII 0x20..0x7E + 0x7F=degree (2 bytes/row, 22 bytes/glyph) */
$(Format-GlyphArray -Name 'k_font_ui' -Glyphs $uiGlyphs -BytesPerGlyph 22 -Labels $uiLabels)
#endif /* UI_FONTS_H */
"@

[System.IO.File]::WriteAllText($outPath, $header, (New-Object System.Text.UTF8Encoding($false)))
Write-Host "Wrote $outPath ($((Get-Item $outPath).Length) bytes)"

# SPDX-License-Identifier: GPL-3.0-or-later
# Adapt the existing YT Music Radio tile, retaining the original skyline,
# sunset, silhouettes, radio waves and palette. No new third-party assets.
param([Parameter(Mandatory=$true)][string]$AssetDirectory)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
$original = [Drawing.Image]::FromFile((Join-Path $AssetDirectory 'YTMusicRadio.png'))
$tile = [Drawing.Bitmap]::new(512,512)
$graphics = [Drawing.Graphics]::FromImage($tile)
$graphics.SmoothingMode = [Drawing.Drawing2D.SmoothingMode]::AntiAlias
$graphics.InterpolationMode = [Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
$cream = [Drawing.Color]::FromArgb(255,253,233,190)
$dark = [Drawing.Color]::FromArgb(255,32,4,43)
$pink = [Drawing.Color]::FromArgb(255,255,36,112)
$ink = [Drawing.SolidBrush]::new($cream)
$accent = [Drawing.SolidBrush]::new($pink)
$outline = [Drawing.Pen]::new($dark,10)
$outline.LineJoin = [Drawing.Drawing2D.LineJoin]::Round
function Draw-Title([string]$text,[float]$top,[float]$maxWidth,[float]$height,[Drawing.Brush]$brush) {
    $path = [Drawing.Drawing2D.GraphicsPath]::new()
    $matrix = [Drawing.Drawing2D.Matrix]::new()
    try {
        $family = [Drawing.FontFamily]::new('Arial')
        try {
            $style = [int]([Drawing.FontStyle]::Bold -bor [Drawing.FontStyle]::Italic)
            $path.AddString($text,$family,$style,100,[Drawing.PointF]::new(0,0),[Drawing.StringFormat]::GenericTypographic)
        } finally {$family.Dispose()}
        $bounds = $path.GetBounds()
        $sx = $maxWidth / $bounds.Width
        $sy = $height / $bounds.Height
        $matrix.Translate((512-$maxWidth)/2,$top)
        $matrix.Scale($sx,$sy)
        $matrix.Translate(-$bounds.X,-$bounds.Y)
        $path.Transform($matrix)
        $graphics.DrawPath($outline,$path)
        $graphics.FillPath($brush,$path)
    } finally {$matrix.Dispose();$path.Dispose()}
}
try {
    $graphics.DrawImage($original,0,0,512,512)
    # Repaint just the existing round red logo interior; retain its cream rim.
    $logo = [Drawing.Rectangle]::new(188,167,136,136)
    $gradient = [Drawing.Drawing2D.LinearGradientBrush]::new($logo,
        [Drawing.Color]::FromArgb(255,255,67,113),
        [Drawing.Color]::FromArgb(255,219,9,58),90)
    try {$graphics.FillEllipse($gradient,$logo)} finally {$gradient.Dispose()}
    # Custom cream music-note mark, not the official Apple app logo.
    $points = [Drawing.PointF[]]@(
        [Drawing.PointF]::new(244,205),[Drawing.PointF]::new(292,193),
        [Drawing.PointF]::new(292,251),[Drawing.PointF]::new(280,251),
        [Drawing.PointF]::new(280,212),[Drawing.PointF]::new(256,218),
        [Drawing.PointF]::new(256,263),[Drawing.PointF]::new(244,263))
    $graphics.FillPolygon($ink,$points)
    $graphics.FillEllipse($ink,221,251,35,25)
    $graphics.FillEllipse($ink,257,239,35,25)
    # Keep the original sunset and lower silhouettes at the top of the title.
    $background = [Drawing.SolidBrush]::new($dark)
    try {$graphics.FillRectangle($background,0,327,512,185)} finally {$background.Dispose()}
    Draw-Title 'APPLE MUSIC' 341 438 76 $ink
    Draw-Title 'R A D I O' 434 264 34 $accent
    $graphics.FillRectangle($accent,61,449,42,7)
    $graphics.FillRectangle($accent,409,449,42,7)
    $tile.Save((Join-Path $AssetDirectory 'AppleMusicRadio.png'),[Drawing.Imaging.ImageFormat]::Png)
    $small = [Drawing.Bitmap]::new(256,256,[Drawing.Imaging.PixelFormat]::Format24bppRgb)
    $g = [Drawing.Graphics]::FromImage($small)
    try {
        $g.InterpolationMode = [Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
        $g.DrawImage($tile,0,0,256,256)
    } finally {$g.Dispose()}
    try {
        $raw = New-Object byte[] (256*256*3)
        $i=0
        for($y=0;$y -lt 256;$y++) {
            for($x=0;$x -lt 256;$x++) {
                $pixel=$small.GetPixel($x,$y)
                $raw[$i++]=$pixel.R
                $raw[$i++]=$pixel.G
                $raw[$i++]=$pixel.B
            }
        }
        [IO.File]::WriteAllBytes((Join-Path $AssetDirectory 'AppleMusicRadio.rgb'),$raw)
    } finally {$small.Dispose()}
} finally {
    $outline.Dispose();$accent.Dispose();$ink.Dispose()
    $graphics.Dispose();$tile.Dispose();$original.Dispose()
}

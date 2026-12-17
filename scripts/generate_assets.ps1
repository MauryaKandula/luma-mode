$ErrorActionPreference = "Stop"

Add-Type -AssemblyName System.Drawing

$rootDir = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$assetsDir = Join-Path $rootDir "assets"
$launchersDir = Join-Path $rootDir "launchers"
$ghDir = Join-Path $rootDir ".github\workflows"
$srcDir = Join-Path $rootDir "src"

foreach ($d in @($assetsDir, $launchersDir, $ghDir, $srcDir)) {
    if (-not (Test-Path $d)) {
        New-Item -ItemType Directory -Path $d -Force | Out-Null
    }
}

function New-RoundedRectPath {
    param([float]$x, [float]$y, [float]$w, [float]$h, [float]$r)
    $path = New-Object System.Drawing.Drawing2D.GraphicsPath
    $d = $r * 2.0
    $path.AddArc($x, $y, $d, $d, 180, 90)
    $path.AddArc($x + $w - $d, $y, $d, $d, 270, 90)
    $path.AddArc($x + $w - $d, $y + $h - $d, $d, $d, 0, 90)
    $path.AddArc($x, $y + $h - $d, $d, $d, 90, 90)
    $path.CloseFigure()
    return $path
}

function Draw-LumaModeEmblem {
    param([System.Drawing.Graphics]$g, [float]$cx, [float]$cy, [float]$radius, [bool]$drawCardBg)

    $g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
    $g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
    $g.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality

    if ($drawCardBg) {
        $bgSize = $radius * 2.35
        $bx = $cx - $bgSize / 2.0
        $by = $cy - $bgSize / 2.0
        $bgPath = New-RoundedRectPath -x $bx -y $by -w $bgSize -h $bgSize -r ($bgSize * 0.24)
        $bgBrush = New-Object System.Drawing.Drawing2D.LinearGradientBrush(
            [System.Drawing.PointF]::new($bx, $by),
            [System.Drawing.PointF]::new($bx + $bgSize, $by + $bgSize),
            [System.Drawing.Color]::FromArgb(255, 16, 21, 32),
            [System.Drawing.Color]::FromArgb(255, 9, 12, 18)
        )
        $g.FillPath($bgBrush, $bgPath)

        $ringPen = New-Object System.Drawing.Pen([System.Drawing.Color]::FromArgb(140, 56, 189, 248), [Math]::Max(1.2, $bgSize * 0.025))
        $g.DrawPath($ringPen, $bgPath)
        $ringPen.Dispose()
        $bgBrush.Dispose()
        $bgPath.Dispose()
    }

    # Outer cyan/amber corona rays (8 crisp rays)
    $rayPenWidth = [Math]::Max(1.4, $radius * 0.14)
    $rayPen = New-Object System.Drawing.Pen([System.Drawing.Color]::FromArgb(255, 245, 184, 65), $rayPenWidth)
    $rayPen.StartCap = [System.Drawing.Drawing2D.LineCap]::Round
    $rayPen.EndCap = [System.Drawing.Drawing2D.LineCap]::Round

    for ($i = 0; $i -lt 8; $i++) {
        $ang = $i * [Math]::PI / 4.0
        $r1 = $radius * 0.72
        $r2 = $radius * 0.98
        $x1 = $cx + [Math]::Cos($ang) * $r1
        $y1 = $cy + [Math]::Sin($ang) * $r1
        $x2 = $cx + [Math]::Cos($ang) * $r2
        $y2 = $cy + [Math]::Sin($ang) * $r2
        if ($i % 2 -eq 1) {
            $rayPen.Color = [System.Drawing.Color]::FromArgb(230, 56, 189, 248)
        } else {
            $rayPen.Color = [System.Drawing.Color]::FromArgb(255, 245, 184, 65)
        }
        $g.DrawLine($rayPen, [float]$x1, [float]$y1, [float]$x2, [float]$y2)
    }
    $rayPen.Dispose()

    # Sun core gradient
    $coreR = $radius * 0.56
    $coreRect = New-Object System.Drawing.RectangleF(($cx - $coreR), ($cy - $coreR), ($coreR * 2.0), ($coreR * 2.0))
    $coreBrush = New-Object System.Drawing.Drawing2D.LinearGradientBrush(
        $coreRect,
        [System.Drawing.Color]::FromArgb(255, 255, 224, 125),
        [System.Drawing.Color]::FromArgb(255, 245, 158, 11),
        45.0
    )
    $g.FillEllipse($coreBrush, $coreRect)
    $coreBrush.Dispose()

    # Dark eclipse crescent cutout (dual nature: HDR sun + NightVeil eclipse)
    $cutR = $coreR * 0.72
    $cutRect = New-Object System.Drawing.RectangleF(($cx - $coreR * 0.12), ($cy - $coreR * 0.85), ($cutR * 2.0), ($cutR * 2.0))
    $cutBrush = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(255, 13, 17, 26))
    $g.FillEllipse($cutBrush, $cutRect)
    $cutBrush.Dispose()

    # Crisp cyan rim highlight around core
    $rimPen = New-Object System.Drawing.Pen([System.Drawing.Color]::FromArgb(180, 186, 230, 253), [Math]::Max(1.0, $radius * 0.06))
    $g.DrawEllipse($rimPen, $coreRect)
    $rimPen.Dispose()
}

# 1. Generate 256x256 PNG icon
$iconPngPath = Join-Path $assetsDir "lumamode-icon.png"
$bmp256 = New-Object System.Drawing.Bitmap(256, 256, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
$g256 = [System.Drawing.Graphics]::FromImage($bmp256)
$g256.Clear([System.Drawing.Color]::Transparent)
Draw-LumaModeEmblem -g $g256 -cx 128.0 -cy 128.0 -radius 94.0 -drawCardBg $true
$g256.Dispose()
$bmp256.Save($iconPngPath, [System.Drawing.Imaging.ImageFormat]::Png)
$bmp256.Dispose()

# 2. Generate multi-resolution LumaMode.ico (16, 32, 48 DIB + 256 PNG)
$icoPath = Join-Path $assetsDir "LumaMode.ico"
$frames = New-Object System.Collections.ArrayList

foreach ($sz in @(16, 32, 48)) {
    $b = New-Object System.Drawing.Bitmap($sz, $sz, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $gr = [System.Drawing.Graphics]::FromImage($b)
    $gr.Clear([System.Drawing.Color]::Transparent)
    Draw-LumaModeEmblem -g $gr -cx ($sz / 2.0) -cy ($sz / 2.0) -radius ($sz * 0.37) -drawCardBg $true
    $gr.Dispose()

    $ms = New-Object System.IO.MemoryStream
    $bw = New-Object System.IO.BinaryWriter($ms)
    # BITMAPINFOHEADER (40 bytes)
    $bw.Write([uint32]40)
    $bw.Write([int32]$sz)
    $bw.Write([int32]($sz * 2))
    $bw.Write([uint16]1)
    $bw.Write([uint16]32)
    $bw.Write([uint32]0)
    $bw.Write([uint32]($sz * $sz * 4))
    $bw.Write([int32]0)
    $bw.Write([int32]0)
    $bw.Write([uint32]0)
    $bw.Write([uint32]0)

    # Bottom-up BGRA pixels
    for ($y = $sz - 1; $y -ge 0; $y--) {
        for ($x = 0; $x -lt $sz; $x++) {
            $c = $b.GetPixel($x, $y)
            $bw.Write([byte]$c.B)
            $bw.Write([byte]$c.G)
            $bw.Write([byte]$c.R)
            $bw.Write([byte]$c.A)
        }
    }

    # 1bpp AND mask (all zeros since 32bpp alpha handles transparency)
    $rowBytes = [int]((($sz + 31) / 32)) * 4
    $maskBytes = New-Object byte[] ($rowBytes * $sz)
    $bw.Write($maskBytes)
    $bw.Flush()
    $b.Dispose()

    [void]$frames.Add(@{ Size = $sz; Data = $ms.ToArray() })
    $bw.Dispose()
    $ms.Dispose()
}

$pngBytes256 = [System.IO.File]::ReadAllBytes($iconPngPath)
[void]$frames.Add(@{ Size = 256; Data = $pngBytes256 })

$icoMs = New-Object System.IO.MemoryStream
$icoBw = New-Object System.IO.BinaryWriter($icoMs)
$icoBw.Write([uint16]0) # Reserved
$icoBw.Write([uint16]1) # Icon type
$icoBw.Write([uint16]$frames.Count)

$offset = 6 + ($frames.Count * 16)
foreach ($f in $frames) {
    $szByte = if ($f.Size -ge 256) { [byte]0 } else { [byte]$f.Size }
    $icoBw.Write($szByte)
    $icoBw.Write($szByte)
    $icoBw.Write([byte]0)
    $icoBw.Write([byte]0)
    $icoBw.Write([uint16]1)
    $icoBw.Write([uint16]32)
    $icoBw.Write([uint32]$f.Data.Length)
    $icoBw.Write([uint32]$offset)
    $offset += $f.Data.Length
}
foreach ($f in $frames) {
    $icoBw.Write($f.Data)
}
$icoBw.Flush()
[System.IO.File]::WriteAllBytes($icoPath, $icoMs.ToArray())
$icoBw.Dispose()
$icoMs.Dispose()

# 3. Generate 1280x400 Hero Banner (lumamode-banner.png)
$bannerPath = Join-Path $assetsDir "lumamode-banner.png"
$banner = New-Object System.Drawing.Bitmap(1280, 400, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
$gb = [System.Drawing.Graphics]::FromImage($banner)
$gb.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
$gb.TextRenderingHint = [System.Drawing.Text.TextRenderingHint]::AntiAliasGridFit

$bgGrad = New-Object System.Drawing.Drawing2D.LinearGradientBrush(
    [System.Drawing.Point]::new(0, 0),
    [System.Drawing.Point]::new(1280, 400),
    [System.Drawing.Color]::FromArgb(255, 9, 12, 19),
    [System.Drawing.Color]::FromArgb(255, 19, 24, 38)
)
$gb.FillRectangle($bgGrad, 0, 0, 1280, 400)
$bgGrad.Dispose()

# Subtle grid lines
$gridPen = New-Object System.Drawing.Pen([System.Drawing.Color]::FromArgb(16, 148, 163, 184), 1)
for ($gx = 40; $gx -lt 1280; $gx += 40) { $gb.DrawLine($gridPen, $gx, 0, $gx, 400) }
for ($gy = 40; $gy -lt 400; $gy += 40) { $gb.DrawLine($gridPen, 0, $gy, 1280, $gy) }
$gridPen.Dispose()

# Soft radial amber & cyan ambient glows
$amberPath = New-Object System.Drawing.Drawing2D.GraphicsPath
$amberPath.AddEllipse(60, 40, 340, 340)
$amberGlow = New-Object System.Drawing.Drawing2D.PathGradientBrush($amberPath)
$amberGlow.CenterColor = [System.Drawing.Color]::FromArgb(65, 245, 184, 65)
$amberGlow.SurroundColors = @([System.Drawing.Color]::FromArgb(0, 245, 184, 65))
$gb.FillPath($amberGlow, $amberPath)
$amberGlow.Dispose(); $amberPath.Dispose()

$cyanPath = New-Object System.Drawing.Drawing2D.GraphicsPath
$cyanPath.AddEllipse(920, -40, 420, 420)
$cyanGlow = New-Object System.Drawing.Drawing2D.PathGradientBrush($cyanPath)
$cyanGlow.CenterColor = [System.Drawing.Color]::FromArgb(55, 56, 189, 248)
$cyanGlow.SurroundColors = @([System.Drawing.Color]::FromArgb(0, 56, 189, 248))
$gb.FillPath($cyanGlow, $cyanPath)
$cyanGlow.Dispose(); $cyanPath.Dispose()

# Outer card frame accent
$framePen = New-Object System.Drawing.Pen([System.Drawing.Color]::FromArgb(75, 56, 189, 248), 2)
$gb.DrawRectangle($framePen, 16, 16, 1248, 368)
$framePen.Dispose()

# Left emblem
Draw-LumaModeEmblem -g $gb -cx 210.0 -cy 200.0 -radius 92.0 -drawCardBg $true

# Title & tagline
$fTitle = New-Object System.Drawing.Font("Segoe UI", 52, [System.Drawing.FontStyle]::Bold)
$fSub   = New-Object System.Drawing.Font("Segoe UI", 18, [System.Drawing.FontStyle]::Regular)
$fPill  = New-Object System.Drawing.Font("Segoe UI Semibold", 11.5, [System.Drawing.FontStyle]::Bold)
$fTag   = New-Object System.Drawing.Font("Consolas", 11.5, [System.Drawing.FontStyle]::Bold)

$bWhite = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(255, 244, 247, 252))
$bAmber = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(255, 245, 184, 65))
$bMuted = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(255, 180, 192, 212))
$bCyan  = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(255, 56, 189, 248))

$gb.DrawString("LUMA", $fTitle, $bWhite, 370, 92)
$gb.DrawString("MODE", $fTitle, $bAmber, 588, 92)
$gb.DrawString("v2.0  |  WINDOWS 10 / 11 NATIVE ENGINE", $fTag, $bCyan, 376, 72)
$gb.DrawString("HDR10, DDC/CI Brightness, 8 Viewing Modes & Stealth Blackout", $fSub, $bMuted, 376, 188)

# 4 Feature Pills
$pills = @(
    @{ Text = "8 Viewing Modes"; Color = [System.Drawing.Color]::FromArgb(255, 245, 184, 65) },
    @{ Text = "HDR10 + DDC/CI"; Color = [System.Drawing.Color]::FromArgb(255, 56, 189, 248) },
    @{ Text = "OLED Gamma LUT"; Color = [System.Drawing.Color]::FromArgb(255, 52, 211, 153) },
    @{ Text = "Stealth Blackout"; Color = [System.Drawing.Color]::FromArgb(255, 192, 132, 252) }
)

$px = 376
foreach ($p in $pills) {
    $szText = $gb.MeasureString($p.Text, $fPill)
    $pw = [float]($szText.Width + 28)
    $ph = 36.0
    $pp = New-RoundedRectPath -x $px -y 258 -w $pw -h $ph -r 10
    $pFill = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(220, 22, 28, 42))
    $pPen  = New-Object System.Drawing.Pen([System.Drawing.Color]::FromArgb(180, $p.Color.R, $p.Color.G, $p.Color.B), 1.5)
    $pBrush = New-Object System.Drawing.SolidBrush($p.Color)
    $gb.FillPath($pFill, $pp)
    $gb.DrawPath($pPen, $pp)
    $gb.DrawString($p.Text, $fPill, $pBrush, ($px + 14), 266)
    $pFill.Dispose(); $pPen.Dispose(); $pBrush.Dispose(); $pp.Dispose()
    $px += [int]$pw + 14
}

$fTitle.Dispose(); $fSub.Dispose(); $fPill.Dispose(); $fTag.Dispose()
$bWhite.Dispose(); $bAmber.Dispose(); $bMuted.Dispose(); $bCyan.Dispose()
$gb.Dispose()
$banner.Save($bannerPath, [System.Drawing.Imaging.ImageFormat]::Png)
$banner.Dispose()

Get-ChildItem $assetsDir | Select-Object Name, Length

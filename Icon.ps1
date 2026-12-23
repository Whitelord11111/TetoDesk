# Render the flat geometric Teto Desk 2.0 studio mark as a multiresolution ICO.
Add-Type -AssemblyName System.Drawing
$ico = [IO.BinaryWriter]::new([IO.File]::Create((Join-Path $PSScriptRoot 'Art\Teto.ico')))
$sizes = 16,20,24,32,40,48,64,96,128,256
$ico.Write([uint16]0); $ico.Write([uint16]1); $ico.Write([uint16]$sizes.Count)
$parts = [Collections.ArrayList]::new()
$start = 6 + 16 * $sizes.Count
foreach ($s in $sizes) {
    $bmp = [Drawing.Bitmap]::new($s, $s, [Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = [Drawing.Drawing2D.SmoothingMode]::AntiAlias
    $g.PixelOffsetMode = [Drawing.Drawing2D.PixelOffsetMode]::HighQuality
    $g.Clear([Drawing.Color]::Transparent)

    $pad = $s * 0.06
    $w = $s - 2 * $pad
    $r = $w * 0.24
    $path = [Drawing.Drawing2D.GraphicsPath]::new()
    $d = $r * 2
    $path.AddArc($pad, $pad, $d, $d, 180, 90)
    $path.AddArc($pad + $w - $d, $pad, $d, $d, 270, 90)
    $path.AddArc($pad + $w - $d, $pad + $w - $d, $d, $d, 0, 90)
    $path.AddArc($pad, $pad + $w - $d, $d, $d, 90, 90)
    $path.CloseFigure()

    $bgBrush = [Drawing.SolidBrush]::new([Drawing.Color]::FromArgb(255, 20, 20, 21))
    $g.FillPath($bgBrush, $path)
    $pen = [Drawing.Pen]::new([Drawing.Color]::FromArgb(40, 255, 255, 255), [Math]::Max(1.0, $s * 0.03))
    $g.DrawPath($pen, $path)

    $crimson = [Drawing.SolidBrush]::new([Drawing.Color]::FromArgb(255, 229, 57, 83))
    $white = [Drawing.SolidBrush]::new([Drawing.Color]::FromArgb(255, 237, 237, 237))

    # Flat geometric slanted twin-bar mark + studio tally dot (matches brandMark in Studio.hpp)
    $p1 = [Drawing.PointF[]]@(
        [Drawing.PointF]::new($s * 0.27, $s * 0.72),
        [Drawing.PointF]::new($s * 0.37, $s * 0.28),
        [Drawing.PointF]::new($s * 0.48, $s * 0.28),
        [Drawing.PointF]::new($s * 0.38, $s * 0.72)
    )
    $p2 = [Drawing.PointF[]]@(
        [Drawing.PointF]::new($s * 0.50, $s * 0.72),
        [Drawing.PointF]::new($s * 0.60, $s * 0.28),
        [Drawing.PointF]::new($s * 0.71, $s * 0.28),
        [Drawing.PointF]::new($s * 0.61, $s * 0.72)
    )
    $g.FillPolygon($crimson, $p1)
    $g.FillPolygon($crimson, $p2)
    $dotR = [Math]::Max(1.2, $s * 0.065)
    $g.FillEllipse($white, $s * 0.75 - $dotR, $s * 0.66 - $dotR, 2 * $dotR, 2 * $dotR)

    $ms = [IO.MemoryStream]::new()
    $bmp.Save($ms, [Drawing.Imaging.ImageFormat]::Png)
    $bytes = $ms.ToArray()
    [void]$parts.Add($bytes)
    $ico.Write([byte]($s % 256)); $ico.Write([byte]($s % 256)); $ico.Write([uint16]0)
    $ico.Write([uint16]1); $ico.Write([uint16]32); $ico.Write([int]$bytes.Length); $ico.Write([int]$start)
    $start += $bytes.Length

    $bgBrush.Dispose(); $pen.Dispose(); $crimson.Dispose(); $white.Dispose(); $path.Dispose(); $g.Dispose(); $bmp.Dispose(); $ms.Dispose()
}
foreach ($bytes in $parts) { $ico.Write([byte[]]$bytes) }
$ico.Dispose()
Write-Output "Generated Art\Teto.ico"

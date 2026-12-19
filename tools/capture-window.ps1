param(
    [string]$OutFile = "shot.png",
    [int]$MaxH = 1080,
    [string]$ProcessName = "param_panel"
)

Add-Type -AssemblyName System.Drawing
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public struct WRECT2 { public int L, T, R, B; }
public struct WPOINT { public int X, Y; }
public class WinCap2 {
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
    [DllImport("user32.dll")] public static extern bool BringWindowToTop(IntPtr h);
    [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out WRECT2 r);
    [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref WPOINT p);
    [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h, IntPtr after, int x, int y, int cx, int cy, uint flags);
}
'@

$proc = Get-Process $ProcessName -ErrorAction SilentlyContinue
if (-not $proc) { Write-Error "$ProcessName 未运行"; exit 1 }

$h = $proc.MainWindowHandle
[WinCap2]::SetWindowPos($h, [IntPtr]::Zero, 0, 0, 0, 0, 0x0001 -bor 0x0004) | Out-Null
[WinCap2]::SetForegroundWindow($h) | Out-Null
[WinCap2]::BringWindowToTop($h) | Out-Null
Start-Sleep -Milliseconds 700

$cr = New-Object WRECT2
[WinCap2]::GetClientRect($h, [ref]$cr) | Out-Null
$pt = New-Object WPOINT
$pt.X = 0; $pt.Y = 0
[WinCap2]::ClientToScreen($h, [ref]$pt) | Out-Null

$w = $cr.R - $cr.L
$ht = $cr.B - $cr.T
if ($ht -gt $MaxH) { $ht = $MaxH }

$bmp = New-Object System.Drawing.Bitmap $w, $ht
$g = [System.Drawing.Graphics]::FromImage($bmp)
$g.CopyFromScreen($pt.X, $pt.Y, 0, 0, $bmp.Size)
$g.Dispose()

$dir = Split-Path -Parent $OutFile
if (-not (Test-Path $dir)) { New-Item -ItemType Directory -Force -Path $dir | Out-Null }
$bmp.Save($OutFile, [System.Drawing.Imaging.ImageFormat]::Png)
$bmp.Dispose()

"已保存 $OutFile (客户区 $w x $ht @ $($pt.X),$($pt.Y))"

param([Parameter(Mandatory)][string]$OutputDirectory)
$ErrorActionPreference = 'Stop'
if (!('AwqatWindows' -as [type])) { Add-Type -Path "$PSScriptRoot/AwqatWindows.cs" }
Add-Type -AssemblyName System.Drawing
[AwqatWindows]::SetProcessDpiAwarenessContext([intptr](-4)) | Out-Null
$exe = Join-Path (Split-Path $PSScriptRoot) 'dist/Awqat.exe'
New-Item -ItemType Directory -Force -Path $OutputDirectory | Out-Null

function Send($window, $message, $w = 0, $l = 0) {
    if (!$window -or ![AwqatWindows]::PostMessage($window, $message, [intptr]$w, [intptr]$l)) { throw 'Could not send test message.' }
}

function ClickButton($button, $x) {
    $bounds = New-Object AwqatWindows+Rect
    [AwqatWindows]::GetClientRect($button,[ref]$bounds)|Out-Null
    $xy = (($bounds.Bottom - 35) -shl 16) -bor $x
    Send $button 0x201 1 $xy
    Send $button 0x202 0 $xy
}

function Capture($window, [switch]$PrintClient) {
    $bounds = New-Object AwqatWindows+Rect
    $origin = New-Object AwqatWindows+Point
    if (![AwqatWindows]::IsWindowVisible($window) -or ![AwqatWindows]::GetClientRect($window,[ref]$bounds) -or
        ![AwqatWindows]::ClientToScreen($window,[ref]$origin)) { throw 'Test window is unavailable.' }
    $bitmap = [Drawing.Bitmap]::new($bounds.Right, $bounds.Bottom)
    $graphics = [Drawing.Graphics]::FromImage($bitmap)
    try {
        if ($PrintClient) {
            $dc = $graphics.GetHdc()
            try {
                if (![AwqatWindows]::PrintWindow($window, $dc, 1)) { throw 'Could not render the panel client.' }
            } finally { $graphics.ReleaseHdc($dc) }
        } else { $graphics.CopyFromScreen($origin.X,$origin.Y,0,0,$bitmap.Size) }
    }
    finally { $graphics.Dispose() }
    return $bitmap
}

function Scale($dip, $dpi) { [int][Math]::Floor(($dip * $dpi + 48) / 96) }

function Check-Verse($bitmap, $dpi, $background) {
    $outer = Scale 14 $dpi
    $right = Scale 346 $dpi
    $guard = Scale 2 $dpi
    foreach ($row in @(@(491,540), @(540,589))) {
        $top = Scale $row[0] $dpi
        $bottom = Scale $row[1] $dpi
        $ink = 0
        for ($y = $top; $y -lt $bottom; ++$y) {
            for ($x = 0; $x -lt $bitmap.Width; ++$x) {
                if ($bitmap.GetPixel($x,$y).ToArgb() -eq $background.ToArgb()) { continue }
                ++$ink
                if ($x -lt $outer + $guard -or $x -ge $right - $guard -or
                    $y -lt $top + $guard -or $y -ge $bottom - $guard) {
                    throw "Verse ink touches a guard band at $x,$y (DPI $dpi)."
                }
            }
        }
        if ($ink -lt 100) { throw 'A verse line is missing.' }
    }
}

foreach ($language in 'ar','en') {
    foreach ($theme in 'dark','light') {
        $fixture = "$language-$theme-test"
        $process = Start-Process $exe -ArgumentList "--preview $fixture" -PassThru -Environment @{AWQAT_TEST_WAV=$null}
        $hostWindow = 0
        try {
            Start-Sleep -Milliseconds 800
            $hostWindow = [AwqatWindows]::Find('AwqatBlood.Host',$process.Id)
            $widget = [AwqatWindows]::Find('AwqatBlood.Widget',$process.Id)
            $background = if ($theme -eq 'dark') {[Drawing.Color]::FromArgb(23,33,54)} else {[Drawing.Color]::FromArgb(246,249,253)}
            foreach ($dpi in 96,120,144,192) {
                Send $hostWindow 0x800B $dpi
                Send $widget 0x202
                Start-Sleep -Milliseconds 260
                $panel = [AwqatWindows]::Find('AwqatBlood.Panel',$process.Id)
                $bitmap = Capture $panel -PrintClient
                try {
                    if ($bitmap.Width -ne (Scale 360 $dpi) -or $bitmap.Height -ne (Scale 632 $dpi)) {
                        throw 'The display work area must fit the unshrunk 200% panel for this test.'
                    }
                    Check-Verse $bitmap $dpi $background
                    $percent = $dpi * 100 / 96
                    $bitmap.Save((Join-Path $OutputDirectory "panel-$language-$theme-$percent.png"))
                    $y = Scale 491 $dpi
                    $height = (Scale 589 $dpi) - $y
                    $zoom = [Drawing.Bitmap]::new($bitmap.Width * 3, $height * 3)
                    $graphics = [Drawing.Graphics]::FromImage($zoom)
                    try {
                        $graphics.InterpolationMode = 'NearestNeighbor'
                        $graphics.PixelOffsetMode = 'Half'
                        $graphics.DrawImage($bitmap,[Drawing.Rectangle]::new(0,0,$zoom.Width,$zoom.Height),
                            [Drawing.Rectangle]::new(0,$y,$bitmap.Width,$height),[Drawing.GraphicsUnit]::Pixel)
                        $zoom.Save((Join-Path $OutputDirectory "verse-$language-$theme-$percent.png"))
                    } finally { $graphics.Dispose(); $zoom.Dispose() }
                } finally { $bitmap.Dispose() }
                Send $panel 0x10
                Start-Sleep -Milliseconds 100
            }
            Send $hostWindow 0x800B 96
            Start-Sleep -Milliseconds 150
            $foreground = [AwqatWindows]::GetForegroundWindow()
            Send $hostWindow 0x800A 1 3
            Start-Sleep -Milliseconds 300
            $card = [AwqatWindows]::Find('AwqatBlood.Reminder',$process.Id)
            if ([AwqatWindows]::GetForegroundWindow() -ne $foreground) { throw 'Reminder took foreground focus.' }
            $bitmap = Capture $card
            try { $bitmap.Save((Join-Path $OutputDirectory "card-$language-$theme.png")) }
            finally { $bitmap.Dispose() }
            ClickButton $card $(if ($language -eq "ar") { 90 } else { 320 })
            Start-Sleep -Milliseconds 180
            if ([AwqatWindows]::IsWindowVisible($card)) { throw 'The styled Snooze button did not hide the card.' }
            Send $hostWindow 0x800A 2 300
            Start-Sleep -Milliseconds 220
            if (![AwqatWindows]::IsWindowVisible($card)) { throw 'Card did not return after the snooze.' }
            ClickButton $card $(if ($language -eq "ar") { 300 } else { 120 })
            Start-Sleep -Milliseconds 180
            if ([AwqatWindows]::IsWindowVisible($card)) { throw 'The styled Going button did not dismiss the card.' }
            Send $hostWindow ([AwqatWindows]::RegisterWindowMessage('TaskbarCreated'))
            Start-Sleep -Milliseconds 220
            Send $hostWindow 0x800A 3 1
            Send $hostWindow 0x800A 1 3
            Start-Sleep -Milliseconds 180
            if ([AwqatWindows]::IsWindowVisible($card)) {throw 'Card appeared during a presentation.'}
            if ([AwqatWindows]::GetProp($hostWindow,'NoticeAccepted') -eq [intptr]::Zero) {
                throw 'Explorer did not accept the quiet notice after TaskbarCreated.'
            }
            Send $hostWindow 0x800A 3 0
            Start-Sleep -Milliseconds 230
            if (![AwqatWindows]::IsWindowVisible($card)) {throw 'Card was not restored after a presentation.'}
            Send $card 0x111 301
            "Verse and card passed: $language $theme"
        } finally {
            if (!$process.HasExited) {
                if ($hostWindow) { Send $hostWindow 0x10 }
                if (!$process.WaitForExit(3000)) { Stop-Process -Id $process.Id }
            }
        }
    }
}

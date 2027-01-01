param([Parameter(Mandatory)][string]$OutputDirectory)
$ErrorActionPreference='Stop'
if (!('AwqatWindows' -as [type])) { Add-Type -Path "$PSScriptRoot/AwqatWindows.cs" }
Add-Type -AssemblyName System.Drawing
[AwqatWindows]::SetProcessDpiAwarenessContext([intptr](-4))|Out-Null
$exe=Join-Path (Split-Path $PSScriptRoot) 'dist/Awqat.exe'
New-Item -ItemType Directory -Force $OutputDirectory|Out-Null
function Send($h,$m,$w=0,$l=0) {
    if(!$h -or ![AwqatWindows]::PostMessage($h,$m,[intptr]$w,[intptr]$l)) {throw 'Test message failed'}
}
function Scale($dp,$dpi) {[int][Math]::Floor(($dp*$dpi+48)/96)}
foreach($lang in 'ar','en') {
    $p=Start-Process $exe -ArgumentList "--preview $lang-dark-test" -PassThru -Environment @{AWQAT_TEST_WAV=$null}
    $hostWindow=0
    try {
        Start-Sleep -Milliseconds 750
        $hostWindow=[AwqatWindows]::Find('AwqatBlood.Host',$p.Id)
        foreach($dpi in 96,120,144,192) {
            Send $hostWindow 0x800B $dpi
            foreach($i in 0..4) {
                Send $hostWindow 0x800A 1 (10+$i)
                Start-Sleep -Milliseconds 175
                $card=[AwqatWindows]::Find('AwqatBlood.Reminder',$p.Id)
                if(![AwqatWindows]::IsWindowVisible($card)) {throw 'Card not visible'}
                $bounds=New-Object AwqatWindows+Rect
                [AwqatWindows]::GetClientRect($card,[ref]$bounds)|Out-Null
                $buttonY=$bounds.Bottom-(Scale 58 $dpi)
                $bitmap=[Drawing.Bitmap]::new($bounds.Right,$bounds.Bottom)
                $graphics=[Drawing.Graphics]::FromImage($bitmap)
                try {
                    $dc=$graphics.GetHdc()
                    try {if(![AwqatWindows]::PrintWindow($card,$dc,1)){throw 'Card print failed'}}
                    finally {$graphics.ReleaseHdc($dc)}
                    $background=[Drawing.Color]::FromArgb(23,33,54).ToArgb()
                    $top=Scale 137 $dpi
                    $source=$buttonY-(Scale 32 $dpi)
                    $ink=0
                    for($y=$top-2;$y -lt $source-1;++$y) {
                        for($x=(Scale 12 $dpi);$x -lt $bitmap.Width-(Scale 12 $dpi);++$x) {
                            if($bitmap.GetPixel($x,$y).ToArgb() -eq $background) {continue}
                            ++$ink
                            if($y -lt $top -or $y -ge $source-(Scale 2 $dpi) -or
                               $x -lt (Scale 19 $dpi) -or $x -ge $bitmap.Width-(Scale 19 $dpi)) {
                                throw "Hadith ink crosses the guard band ($lang $dpi entry $i at $x,$y)."
                            }
                        }
                    }
                    if($ink -lt 100) {throw "Missing rendered hadith $i"}
                    $citationInk=0
                    for($y=$source;$y -lt $buttonY-2;++$y) {
                        for($x=(Scale 18 $dpi);$x -lt $bitmap.Width-(Scale 18 $dpi);++$x) {
                            if($bitmap.GetPixel($x,$y).ToArgb() -eq $background) {continue}
                            if($y -ge $buttonY-(Scale 5 $dpi)) {throw 'Source touches the action area.'}
                            ++$citationInk
                        }
                    }
                    if($citationInk -lt 25) {throw 'Missing rendered citation.'}
                    $bitmap.Save((Join-Path $OutputDirectory "hadith-$i-$lang-$($dpi*100/96).png"))
                } finally {$graphics.Dispose();$bitmap.Dispose()}
                Send $card 0x111 301
            }
        }
        "Five hadiths passed at four scales in $lang."
    } finally {
        if(!$p.HasExited) {
            if($hostWindow){Send $hostWindow 0x10}
            if(!$p.WaitForExit(3000)){Stop-Process -Id $p.Id}
        }
    }
}

param([Parameter(Mandatory)][string]$OutputDirectory,[ValidateSet('ar','en')][string[]]$Language=@('ar','en'))
$ErrorActionPreference='Stop'
if (!('AwqatWindows' -as [type])) { Add-Type -Path "$PSScriptRoot/AwqatWindows.cs" }
Add-Type -AssemblyName System.Drawing
[AwqatWindows]::SetProcessDpiAwarenessContext([intptr](-4))|Out-Null
$exe=Join-Path (Split-Path $PSScriptRoot) 'dist/Awqat.exe'
New-Item -ItemType Directory -Force $OutputDirectory|Out-Null
function Send($h,$m,$w=0,$l=0){
    if(!$h -or ![AwqatWindows]::PostMessage($h,$m,[intptr]$w,[intptr]$l)){throw "Test message $m failed for window $h"}
}
function Scale($v,$density){[int][math]::Floor(($v*$density+48)/96)}
function Print($h){
    $r=New-Object AwqatWindows+Rect
    if(![AwqatWindows]::GetClientRect($h,[ref]$r) -or $r.Right -lt 1 -or $r.Bottom -lt 1){
        throw 'Settings client is unavailable.'
    }
    $bitmap=[Drawing.Bitmap]::new($r.Right,$r.Bottom)
    $g=[Drawing.Graphics]::FromImage($bitmap)
    try {
        $dc=$g.GetHdc()
        try {if(![AwqatWindows]::PrintWindow($h,$dc,1)){throw 'PrintWindow failed'}}
        finally {$g.ReleaseHdc($dc)}
    } finally {$g.Dispose()}
    return $bitmap
}
function Save($h,$name){
    $image=Print $h
    try {$image.Save((Join-Path $OutputDirectory "$name.png"))}
    finally {$image.Dispose()}
}
foreach($lang in $Language){
    $p=Start-Process $exe -ArgumentList "--preview $lang-dark-prefs" -PassThru
    $hostWindow=0
    try {
        Start-Sleep -Milliseconds 900
        $hostWindow=[AwqatWindows]::Find('AwqatBlood.Host',$p.Id)
        $places=@(if($lang -eq 'ar'){'الجلفة','قسنطينة','برج باجي مختار'}else{'Huntingdon Valley'})
        foreach($density in 96,120,144,192){
            Send $hostWindow 0x800B $density
            Start-Sleep -Milliseconds 330
            for($wait=0;$wait -lt 15;++$wait){
                $form=[AwqatWindows]::Find('AwqatBlood.Settings',$p.Id)
                if($form -ne [intptr]::Zero -and [AwqatWindows]::IsWindowVisible($form)){break}
                Start-Sleep -Milliseconds 100
            }
            foreach($i in 0..($places.Count-1)){
                Send $form 0x800E 4 $(if($lang -eq 'ar'){$i}else{3})
                Start-Sleep -Milliseconds 180
                $bitmap=Print $form
                try {
                    $background=[Drawing.Color]::FromArgb(32,45,71).ToArgb()
                    $ink=0
                    $left=if($lang -eq 'ar'){330}else{224}
                    $right=if($lang -eq 'ar'){530}else{440}
                    for($y=(Scale 84 $density);$y -lt (Scale 125 $density);++$y){
                        for($x=(Scale $left $density);$x -lt (Scale $right $density);++$x){
                            if($bitmap.GetPixel($x,$y).ToArgb() -eq $background){continue}
                            ++$ink
                            if($y -lt (Scale 86 $density) -or $y -ge (Scale 123 $density)){
                                throw "Place name touches vertical guard at $density DPI."
                            }
                        }
                    }
                    if($ink -lt 80){throw 'Place name is missing'}
                } finally {$bitmap.Dispose()}
                Save $form "place-$lang-$i-$($density*100/96)"
            }
        }
        Send $hostWindow 0x800B 96
        Start-Sleep -Milliseconds 330
        $form=[AwqatWindows]::Find('AwqatBlood.Settings',$p.Id)
        $x=if($lang -eq 'ar'){240}else{380}
        Send $form 0x200 0 ((247 -shl 16) -bor $x)
        Start-Sleep -Milliseconds 180
        Save $form "cities-$lang"
        Send $form 0x800E 3 1
        Start-Sleep -Milliseconds 260
        Save $form "reminders-$lang"
        "Place, city list and reminder rendering passed: $lang."
    } finally {
        if(!$p.HasExited){
            if($hostWindow){Send $hostWindow 0x10}
            if(!$p.WaitForExit(3000)){Stop-Process -Id $p.Id}
        }
    }
}

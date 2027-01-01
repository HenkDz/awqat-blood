param(
    [Parameter(Mandatory)][string]$Exe,
    [Parameter(Mandatory)][string]$OutputDirectory,
    [switch]$RealMinute
)
$ErrorActionPreference='Stop'
Add-Type -Path "$PSScriptRoot/AwqatWindows.cs"
Add-Type -AssemblyName System.Drawing
Add-Type @'
using System.Runtime.InteropServices;
public static class AnimationSetting {
    [DllImport("user32.dll", EntryPoint="SystemParametersInfoW")]
    public static extern bool Read(uint action, uint parameter, out int enabled, uint update);
}
'@
[AwqatWindows]::SetProcessDpiAwarenessContext(-4)|Out-Null
$enabled=0
$animations=[AnimationSetting]::Read(0x1042,0,[ref]$enabled,0) -and $enabled -ne 0
$exe=(Resolve-Path $Exe).Path
$out=(New-Item -ItemType Directory -Force $OutputDirectory).FullName

function Seconds([string]$iso) { [long]([DateTimeOffset]::Parse($iso).ToFileTime()/10000000) }
function Wait-For($check) {
    $end=[DateTime]::UtcNow.AddSeconds(7)
    do {
        $value=& $check
        if($value) { return $value }
        Start-Sleep -Milliseconds 50
    } while([DateTime]::UtcNow -lt $end)
    throw "Timed out: $check"
}
function Window($kind) { [AwqatWindows]::Find("AwqatBlood.$kind",$app.Id) }
function Send($window,$message,$w=0,$l=0) {
    if($window -eq [intptr]::Zero -or ![AwqatWindows]::PostMessage($window,$message,[intptr]$w,[intptr]$l)) {
        throw "Could not post $message"
    }
}
function Card { $h=Window Reminder; if([AwqatWindows]::IsWindowVisible($h)){ $h } }
function Minutes { $h=Card; if($h){[long][AwqatWindows]::GetProp($h,'EarlyMinutes')}else{-1} }
function Pulse { [AwqatWindows]::GetProp((Window Widget),'EarlyPulse') -ne [intptr]::Zero }
function Snap($window,$name) {
    $rect=New-Object AwqatWindows+Rect
    [AwqatWindows]::GetClientRect($window,[ref]$rect)|Out-Null
    $image=[Drawing.Bitmap]::new($rect.Right,$rect.Bottom)
    $g=[Drawing.Graphics]::FromImage($image)
    try {
        $dc=$g.GetHdc()
        try {if(![AwqatWindows]::PrintWindow($window,$dc,1)){throw "Capture failed: $name"}}
        finally {$g.ReleaseHdc($dc)}
        $image.Save("$out/$name.png")
    } finally { $g.Dispose(); $image.Dispose() }
}
function With-Preview($profile,$clock,$variant,$run,$check) {
    New-Item -ItemType Directory -Force "$out/$profile/AwqatBlood"|Out-Null
    $app=Start-Process $exe -PassThru -ArgumentList "--preview $variant-test" -Environment @{
        LOCALAPPDATA="$out/$profile"; AWQAT_TEST_CLOCK=[string]$clock
        AWQAT_TEST_CLOCK_RUN=$(if($run){'1'}else{$null}); AWQAT_TEST_WAV=$null
    }
    try {
        $owner=Wait-For { $h=Window Host; if($h -ne [intptr]::Zero){$h} }
        & $check
    } finally {
        if(!$app.HasExited) {
            $h=Window Host
            if($h -ne [intptr]::Zero){Send $h 0x10}
            if(!$app.WaitForExit(4000)){Stop-Process -Id $app.Id; $app.WaitForExit()}
        }
    }
}

$at=Seconds '2027-01-21T16:30:00Z'
$profile='profile-'+[guid]::NewGuid().ToString('N')
With-Preview $profile ($at-660) ar-dark $false {
    Start-Sleep -Milliseconds 300
    if(Card){throw 'Early card appeared before the lead window'}
    $focus=[AwqatWindows]::GetForegroundWindow()
    Send $owner 0x800A 4 ($at-600)
    Wait-For {(Minutes) -eq 10}|Out-Null
    if([AwqatWindows]::GetForegroundWindow() -ne $focus){throw 'Early card took focus'}
    if((Pulse) -ne $animations){throw 'Pulse did not follow the Windows animation preference'}
    Snap (Card) 'early-ar-dark'
    $widget=Window Widget
    if(Pulse) {
        Snap $widget 'pulse-bright'
        Start-Sleep -Milliseconds 420
        Snap $widget 'pulse-fade'
    }
    Send $owner 0x800A 5 4
    Wait-For {(Minutes) -eq 10}|Out-Null
    Send $owner 0x800A 4 ($at-444)
    Send $owner 0x218 7
    Wait-For {(Minutes) -eq 8}|Out-Null
    Send $owner 0x800A 6 1
    Send $owner 0x001E
    Wait-For {(Minutes) -eq 8}|Out-Null
    Send $widget 0x202
    Wait-For {!(Pulse)}|Out-Null
    Send (Card) 0x111 301
    Wait-For {!(Card)}|Out-Null
    Send $owner 0x800A 4 ($at-590)
    Start-Sleep -Milliseconds 200
    if(Card){throw 'Clock change repeated the dismissed reminder'}
}
With-Preview $profile ($at-330) en-light $false {
    Start-Sleep -Milliseconds 280
    if(Card){throw 'Restart repeated the dismissed reminder'}
}

With-Preview "$profile-catchup" ($at-330) en-light $false {
    Wait-For {(Minutes) -eq 6}|Out-Null
    Snap (Card) 'early-en-light'
    Send $owner 0x800A 4 $at
    Wait-For {(Minutes) -eq 0}|Out-Null
    Snap (Card) 'prayer-time-en-light'
    Send (Card) 0x111 301
    Send $owner 0x800A 4 ($at-300)
    Start-Sleep -Milliseconds 240
    if(Card){throw 'Moving back across prayer time repeated the completed early reminder'}
}

$friday=Seconds '2027-01-22T11:35:00Z'
With-Preview "$profile-friday" $friday ar-dark $false {
    Start-Sleep -Milliseconds 270
    if(Card){throw 'Friday reminder appeared too early'}
    Send $owner 0x800A 3 1
    Send $owner 0x800A 4 ($friday+900)
    Wait-For {[AwqatWindows]::GetProp($owner,'NoticeAccepted') -ne [intptr]::Zero}|Out-Null
    if((Card) -or (Pulse)){throw 'Card or pulse appeared during presentation'}
    Send $owner 0x800A 3 0
    Wait-For { (Minutes) -gt 10 -and (Minutes) -le 30 }|Out-Null
    Snap (Card) 'early-friday-ar'
    Send $owner 0x800A 7 0
    Wait-For {!(Pulse)}|Out-Null
}

if($RealMinute) {
    With-Preview "$profile-minute" ($at-571) ar-dark $true {
        Wait-For {(Minutes) -eq 10}|Out-Null
        $timer=[Diagnostics.Stopwatch]::StartNew()
        Snap (Card) 'early-real-start'
        while($timer.Elapsed.TotalSeconds -lt 65) {
            Start-Sleep -Milliseconds 500
            if(!(Card)){throw 'Early card vanished during the real minute'}
            if($timer.Elapsed.TotalSeconds -gt 13 -and (Pulse)){throw 'Pulse timer ran past 12 seconds'}
        }
        if((Minutes) -ne 9){throw 'Early countdown did not update across a real minute'}
        Snap (Card) 'early-real-65-seconds'
    }
}
Write-Host 'Early reminder: lead, catch-up, clock/zone/power change, dismissal, restart, presentation, Friday and handoff passed.'

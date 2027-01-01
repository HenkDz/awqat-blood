$ErrorActionPreference='Stop'
if (!('AwqatWindows' -as [type])) { Add-Type -Path "$PSScriptRoot/AwqatWindows.cs" }
$exe=Join-Path (Split-Path $PSScriptRoot) 'dist/Awqat.exe'
function Send($h,$m,$w=0,$l=0) {
    if(!$h -or ![AwqatWindows]::PostMessage($h,$m,[intptr]$w,[intptr]$l)) {throw 'Test message failed'}
}
$p=Start-Process $exe -ArgumentList '--preview ar-dark-prefs' -PassThru
$hostWindow=0
try {
    Start-Sleep -Milliseconds 1000
    $hostWindow=[AwqatWindows]::Find('AwqatBlood.Host',$p.Id)
    $settings=[AwqatWindows]::Find('AwqatBlood.Settings',$p.Id)
    $widget=[AwqatWindows]::Find('AwqatBlood.Widget',$p.Id)
    if (![AwqatWindows]::IsWindowVisible($settings)) {throw 'Settings did not open'}
    Send $settings 0x800E 1
    Send $settings 0x800E 2 160
    Start-Sleep -Milliseconds 250
    $before=[AwqatWindows]::Caption($widget)
    Send $settings 0x800D 203
    Start-Sleep -Milliseconds 120
    $latitude=[AwqatWindows]::GetDlgItem($settings,203)
    if (!$latitude) {throw 'Latitude editor did not activate'}
    [AwqatWindows]::SendMessage($latitude,0xC,0,'91')|Out-Null
    Send $latitude 0x100 9
    Send $settings 0x800E 2 0
    Start-Sleep -Milliseconds 180
    Send $settings 0x800D 209
    if ([AwqatWindows]::Caption($widget) -ne $before) {throw 'Invalid schedule changed widget'}
    Send $settings 0x800E 2 160
    Start-Sleep -Milliseconds 150
    Send $settings 0x800D 203
    Start-Sleep -Milliseconds 150
    $latitude=[AwqatWindows]::GetDlgItem($settings,203)
    if (!$latitude) {throw 'Latitude editor did not reopen'}
    [AwqatWindows]::SendMessage($latitude,0xC,0,'0')|Out-Null
    if ([AwqatWindows]::Caption($widget) -ne $before) {throw 'Draft changed widget'}
    Send $latitude 0x100 9
    Send $settings 0x800E 2 0
    Start-Sleep -Milliseconds 150
    Send $settings 0x800D 209
    Start-Sleep -Milliseconds 180
    if ([AwqatWindows]::Caption($widget) -eq $before) {throw 'Apply did not update widget'}
    Send $settings 0x800E 3 2
    Start-Sleep -Milliseconds 250
    $rowPoint=(236 -shl 16) -bor 280
    Send $settings 0x201 1 $rowPoint
    Send $settings 0x202 0 $rowPoint
    Start-Sleep -Milliseconds 200
    if ([AwqatWindows]::Caption($widget).Contains('·')) {throw 'Countdown did not apply immediately'}
    'Settings draft, invalid inputs, Apply, and immediate countdown passed.'
} finally {
    if (!$p.HasExited) {
        if ($hostWindow) {Send $hostWindow 0x10}
        if (!$p.WaitForExit(3000)) {Stop-Process -Id $p.Id}
    }
}

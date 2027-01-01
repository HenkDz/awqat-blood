$ErrorActionPreference='Stop'
if (!('AwqatWindows' -as [type])) { Add-Type -Path "$PSScriptRoot/AwqatWindows.cs" }
$exe=Join-Path (Split-Path $PSScriptRoot) 'dist/Awqat.exe'
function Send($h,$m,$w=0,$l=0) {
    if(!$h -or ![AwqatWindows]::PostMessage($h,$m,[intptr]$w,[intptr]$l)) {throw 'Test message failed'}
}
function Key([int]$key) {
    $focused=[AwqatWindows]::GetDlgItem($form,201)
    if ($focused -eq [intptr]::Zero) { $focused=$form }
    Send $focused 0x100 $key
    Send $focused 0x101 $key ([int64]3221225473)
    Start-Sleep -Milliseconds 80
}
foreach($fixture in @(@('ar','وهران'),@('en','oran'))) {
    $p=Start-Process $exe -ArgumentList "--preview $($fixture[0])-dark-setup" -PassThru
    $h=0
    try {
        Start-Sleep -Milliseconds 950
        $h=[AwqatWindows]::Find('AwqatBlood.Host',$p.Id)
        $form=[AwqatWindows]::Find('AwqatBlood.Settings',$p.Id)
        1..5 | ForEach-Object {Key 9}
        Key 13
        $field=[AwqatWindows]::GetDlgItem($form,201)
        if($field -eq [intptr]::Zero){throw 'Keyboard did not reach city search.'}
        foreach($ch in $fixture[1].ToCharArray()){Send $field 0x102 ([int]$ch)}
        Start-Sleep -Milliseconds 120
        if([AwqatWindows]::ControlText($field) -ne $fixture[1]){throw "Expected $($fixture[1]); got $([AwqatWindows]::ControlText($field))."}
        Key 9
        Key 13
        Key 9
        Key 9
        Key 13
        for($wait=0;$wait -lt 10 -and [AwqatWindows]::IsWindowVisible($form);++$wait){Start-Sleep -Milliseconds 100}
        if([AwqatWindows]::IsWindowVisible($form)){throw 'Keyboard did not finish city setup.'}
        "Keyboard passed: $($fixture[0]) city search, result and Apply."
    } finally {
        if (!$p.HasExited) {
            if($h){Send $h 0x10}
            if(!$p.WaitForExit(3000)){Stop-Process -Id $p.Id}
        }
    }
}
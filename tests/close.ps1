$ErrorActionPreference='Stop'
if (!('AwqatWindows' -as [type])) { Add-Type -Path "$PSScriptRoot/AwqatWindows.cs" }
$exe=Join-Path (Split-Path $PSScriptRoot) 'dist/Awqat.exe'
function Send($h,$m,$w=0){
    if(!$h -or ![AwqatWindows]::PostMessage($h,$m,[intptr]$w,0)){throw 'Test message failed'}
}
foreach($target in 'Widget','Host','SignOut'){
    $p=Start-Process $exe -ArgumentList '--preview en-light-prefs' -PassThru
    $hostWindow=0
    try {
        Start-Sleep -Milliseconds 900
        $hostWindow=[AwqatWindows]::Find('AwqatBlood.Host',$p.Id)
        $widget=[AwqatWindows]::Find('AwqatBlood.Widget',$p.Id)
        $form=[AwqatWindows]::Find('AwqatBlood.Settings',$p.Id)
        if(!$hostWindow -or !$widget -or !$form){throw 'Preview windows missing'}
        Send $form 0x10
        Start-Sleep -Milliseconds 180
        if($p.HasExited -or ![AwqatWindows]::Find('AwqatBlood.Widget',$p.Id)){throw 'Closing Settings stopped the widget'}
        if($target -eq 'SignOut'){
            if([AwqatWindows]::SendMessage($hostWindow,0x11,0,$null) -ne [intptr]1){throw 'Query end-session was rejected'}
            Send $widget 0x16
            Start-Sleep -Milliseconds 180
            if($p.HasExited){throw 'Cancelled end-session quit'}
            Send $widget 0x16 1
        } else {
            Send $(if($target -eq 'Widget'){$widget}else{$hostWindow}) 0x10
        }
        if(!$p.WaitForExit(3000) -or $p.ExitCode){throw "Clean exit failed: $target"}
        "Clean exit passed: $target"
    } finally {
        if(!$p.HasExited){
            if($hostWindow){Send $hostWindow 0x10}
            if(!$p.WaitForExit(3000)){Stop-Process -Id $p.Id}
        }
    }
}

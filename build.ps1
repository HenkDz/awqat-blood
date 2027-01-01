param(
    [string]$Blood = 'blood.exe',
    [string]$Clang = $env:BLOOD_CC,
    [switch]$UpdateTest,
    [switch]$UpdateCandidate,
    [switch]$UpdateFollowup,
    [string]$OutputDirectory = 'dist'
)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
Set-Location $PSScriptRoot
$pin = (Get-Content .blood-version -Raw).Trim()
if ((& $Blood --version) -notmatch "^blood $([regex]::Escape($pin))\b") {
    throw "This project requires BLOOD $pin."
}
if ($Clang) { $env:BLOOD_CC = $Clang }
$env:BLOOD_JOBS = '2'
$linkFlags = $env:LINK
try {
    $env:LINK = "$linkFlags /nodefaultlib:msvcrt.lib /nodefaultlib:vcruntime.lib /nodefaultlib:libucrt.lib /nodefaultlib:msvcprt.lib libcmt.lib libvcruntime.lib libcpmt.lib ucrt.lib"
    & $Blood check
    & $Blood test --release
    New-Item -ItemType Directory -Force $OutputDirectory | Out-Null
    $exe = Join-Path $OutputDirectory 'Awqat.exe'
    $res = Join-Path $OutputDirectory 'Awqat.res'
    if (($UpdateCandidate -or $UpdateFollowup) -and !$UpdateTest) { throw 'Test candidate requires -UpdateTest.' }
    $defines = @()
    if ($UpdateTest) { $defines += '/dAWQAT_TEST' }
    if ($UpdateCandidate) { $defines += '/dAWQAT_NEW' }
    if ($UpdateFollowup) { $defines += '/dAWQAT_NEXT' }
    & rc.exe /nologo @defines /fo $res resources.rc
    $resource = (Resolve-Path $res).Path
    $env:LINK = "$env:LINK `"$resource`""
    & $Blood build awqat.main --release --offline -o $exe
    & editbin.exe /nologo /subsystem:windows $exe
    Remove-Item -LiteralPath $res
} finally {
    $env:LINK = $linkFlags
}

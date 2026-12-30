param([switch]$Test,[switch]$Reference)
$ErrorActionPreference = 'Stop'
$fx = Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319'
$compiler = Join-Path $fx 'csc.exe'
$flags = @('/nologo','/optimize+','/codepage:65001','/r:System.Web.Extensions.dll','/r:System.Xaml.dll',
    "/r:$fx\WPF\PresentationFramework.dll","/r:$fx\WPF\PresentationCore.dll","/r:$fx\WPF\WindowsBase.dll",
    "/resource:$PSScriptRoot\Studio.xaml,Studio.xaml")
$files = @("$PSScriptRoot\Catalog.cs","$PSScriptRoot\Sources.cs","$PSScriptRoot\Comments.cs","$PSScriptRoot\Codex.cs","$PSScriptRoot\Studio.cs","$PSScriptRoot\Player.cs")
$files += "$PSScriptRoot\ForkWorkspace.cs","$PSScriptRoot\ArtCheck.cs","$PSScriptRoot\Sessions.cs"
if ($Test -or $Reference) {
    $out = Join-Path ([System.IO.Path]::GetTempPath()) "Morgenhain-Tests-$PID.exe"
    try {
        & $compiler @flags /target:exe /main:Morgenhain.Tests "/out:$out" @files "$PSScriptRoot\Tests.cs"
        if ($LASTEXITCODE) {throw 'Testbuild fehlgeschlagen'}
        $root = (Resolve-Path "$PSScriptRoot\..\..").Path
        if ($Reference) {& $out $root --reference} else {& $out $root}
        if ($LASTEXITCODE) {throw 'Tests fehlgeschlagen'}
    } finally {if (Test-Path -LiteralPath $out) {Remove-Item -LiteralPath $out}}
} else {
    & $compiler @flags /target:winexe "/out:$PSScriptRoot\Morgenhain-Animationen.exe" @files
    if ($LASTEXITCODE) {throw 'Build fehlgeschlagen'}
}

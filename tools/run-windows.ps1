$ErrorActionPreference = 'Stop'
Push-Location (Split-Path -Parent $PSScriptRoot)
try {
    & cmake --preset windows-native
    if ($LASTEXITCODE) { exit $LASTEXITCODE }

    & cmake --build --preset windows-native
    if ($LASTEXITCODE) { exit $LASTEXITCODE }

    $exe = Join-Path (Get-Location) 'cmake-build-release/windows-native/Release/Das Kraftwerk.exe'
    $game = Start-Process -FilePath $exe -WorkingDirectory (Split-Path -Parent $exe) -PassThru
    $game.WaitForExit()
    exit $game.ExitCode
} finally {
    Pop-Location
}

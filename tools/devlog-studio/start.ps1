$ErrorActionPreference = 'Stop'
& py -3 (Join-Path $PSScriptRoot 'app.py')
exit $LASTEXITCODE

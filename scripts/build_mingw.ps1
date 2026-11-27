$ErrorActionPreference = 'Stop'

try {
    Set-Location (Resolve-Path (Join-Path $PSScriptRoot '..'))

    if (-not $env:QT_DIR) { throw "QT_DIR is not set" }
    if (-not $env:MINGW_DIR) { throw "MINGW_DIR is not set" }
    $env:PATH = "$env:QT_DIR\bin;$env:MINGW_DIR\bin;$env:PATH"

    Write-Host '[1/4] Configure...'
    cmake --preset mingw-release
    if ($LASTEXITCODE -ne 0) { throw 'Configure failed' }

    Write-Host "`n[2/4] Build..."
    cmake --build --preset mingw-release --parallel
    if ($LASTEXITCODE -ne 0) { throw 'Build failed' }

    Write-Host "`n[3/4] Tests..."
    ctest --preset mingw-release
    if ($LASTEXITCODE -ne 0) { throw 'Tests failed' }

    Write-Host "`n[4/4] Deploy..."
    $distDir = 'dist\AS_MED'
    if (Test-Path $distDir) {
        Remove-Item -Path $distDir -Recurse -Force
    }
    New-Item -ItemType Directory -Path $distDir -Force | Out-Null

    Copy-Item -Path 'build\AS_MED.exe' -Destination $distDir -Force
    windeployqt --release --compiler-runtime --dir $distDir "$distDir\AS_MED.exe"
    if ($LASTEXITCODE -ne 0) { throw 'windeployqt failed' }

    if (Test-Path 'examples') {
        Copy-Item -Path 'examples' -Destination $distDir -Recurse -Force
    }

    Write-Host "`nDone: $distDir\AS_MED.exe"
    Start-Process "$distDir\AS_MED.exe"
    exit 0
}
catch {
    Write-Host "`nBUILD FAILED" -ForegroundColor Red
    Read-Host 'Press Enter to exit'
    exit 1
}

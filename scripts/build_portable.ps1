# Build single-file portable exe (true portable — one .exe, config in ./data)
$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot
Set-Location $Root

$Python = $env:PRO_CLICCARE_PYTHON
if (-not $Python) {
    $cmd = Get-Command py -ErrorAction SilentlyContinue
    if ($cmd) { $Python = "py" } else { $Python = "python" }
}
$PyArgs = @()
if ($Python -eq "py") { $PyArgs = @("-3") }

Write-Host "==> Using: $Python $($PyArgs -join ' ')"
Write-Host "==> Installing build deps..."
& $Python @PyArgs -m pip install -r requirements-build.txt

Write-Host "==> PyInstaller onefile..."
& $Python @PyArgs -m PyInstaller --noconfirm --clean pro_cliccare_onefile.spec

$OneFile = Join-Path $Root "dist\ProCliccare-Portable.exe"
if (-not (Test-Path $OneFile)) {
    throw "One-file build not found: $OneFile"
}

Write-Host "==> Portable ready:"
Write-Host "    Single exe: $OneFile"
Write-Host "    Config/logs: .\data\ next to the exe on first run"

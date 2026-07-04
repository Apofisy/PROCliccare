# Build onedir (no portable.flag) + Inno Setup installer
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

Write-Host "==> PyInstaller..."
& $Python @PyArgs -m PyInstaller --noconfirm --clean pro_cliccare.spec

$Dist = Join-Path $Root "dist\ProCliccare"
if (-not (Test-Path $Dist)) {
    throw "Build output not found: $Dist"
}

# Installer payload (no portable.flag) — keep portable folder intact for zip builds
$InstallDist = Join-Path $Root "dist\ProCliccare-install"
if (Test-Path $InstallDist) { Remove-Item $InstallDist -Recurse -Force }
Copy-Item -Path $Dist -Destination $InstallDist -Recurse
$Flag = Join-Path $InstallDist "portable.flag"
if (Test-Path $Flag) { Remove-Item $Flag -Force }
# PyInstaller overwrites onedir; restore portable marker on the portable folder
Set-Content -Path (Join-Path $Dist "portable.flag") -Value "portable" -Encoding ascii


$IsccCandidates = @(
    "ISCC.exe",
    "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe",
    "$env:ProgramFiles\Inno Setup 6\ISCC.exe",
    "${env:LocalAppData}\Programs\Inno Setup 6\ISCC.exe"
)
$Iscc = $null
foreach ($c in $IsccCandidates) {
    if ($c -eq "ISCC.exe") {
        $cmd = Get-Command ISCC.exe -ErrorAction SilentlyContinue
        if ($cmd) { $Iscc = $cmd.Source; break }
    } elseif (Test-Path $c) {
        $Iscc = $c
        break
    }
}

if (-not $Iscc) {
    Write-Warning "Inno Setup (ISCC.exe) not found. Installer payload is ready at:"
    Write-Warning "  $InstallDist"
    Write-Warning "Install Inno Setup 6, then re-run this script to produce Setup.exe."
    exit 0
}

Write-Host "==> Compiling installer with $Iscc"
& $Iscc (Join-Path $Root "installer\ProCliccare.iss")
if ($LASTEXITCODE -ne 0) { throw "ISCC failed with exit code $LASTEXITCODE" }

Write-Host "==> Installer ready: dist\ProCliccare-Setup-v1.0.exe"

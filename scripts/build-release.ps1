param(
    [switch]$Zip,
    [switch]$StopRunning
)

$ErrorActionPreference = "Stop"

$repoRoot = Split-Path -Parent $PSScriptRoot
$win32Dir = Join-Path $repoRoot "Sources\AthKey\win32"
$uiWebDir = Join-Path $win32Dir "ui-web"
$solutionPath = Join-Path $win32Dir "AthKey\AthKey.sln"
$releaseDir = Join-Path $win32Dir "AthKey\x64\Release"
$releaseUiDistDir = Join-Path $releaseDir "ui-dist"
$outputDir = Join-Path $repoRoot "dist\AthKey-Windows-x64"
$outputAppDir = Join-Path $outputDir "app"
$outputUiDistDir = Join-Path $outputAppDir "ui-dist"
$archivePath = Join-Path $repoRoot "dist\AthKey-Windows-x64.zip"

Write-Host "[1/4] Building frontend..."
Push-Location $uiWebDir
try {
    if (-not (Test-Path (Join-Path $uiWebDir "node_modules"))) {
        npm ci
        if ($LASTEXITCODE -ne 0) {
            throw "npm ci failed with exit code $LASTEXITCODE"
        }
    }
    npm run build
    if ($LASTEXITCODE -ne 0) {
        throw "npm run build failed with exit code $LASTEXITCODE"
    }
} finally {
    Pop-Location
}

Write-Host "[2/4] Locating MSBuild..."
$vswherePath = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
if (-not (Test-Path $vswherePath)) {
    throw "vswhere.exe not found at $vswherePath"
}
$msbuildPath = & $vswherePath -all -products * -find "MSBuild\**\Bin\MSBuild.exe" | Select-Object -First 1
if (-not $msbuildPath -or -not (Test-Path $msbuildPath)) {
    throw "MSBuild.exe not found via vswhere"
}
Write-Host "Using MSBuild: $msbuildPath"

if ($StopRunning) {
    Stop-Process -Name "AthKeyUI" -ErrorAction SilentlyContinue
    Stop-Process -Name "AthKey" -ErrorAction SilentlyContinue
    Stop-Process -Name "OpenKeyUI" -ErrorAction SilentlyContinue
    Stop-Process -Name "OpenKeyCore" -ErrorAction SilentlyContinue
    Start-Sleep -Milliseconds 400
}

Write-Host "[3/4] Building AthKey and AthKeyUI (Release|x64)..."
& $msbuildPath $solutionPath /t:AthKey,AthKeyUI /p:Configuration=Release /p:Platform=x64 /m /v:minimal
if ($LASTEXITCODE -ne 0) {
    throw "MSBuild failed with exit code $LASTEXITCODE. If a binary is locked, re-run with -StopRunning."
}

function Test-FileLocked {
    param([string]$Path)
    if (-not (Test-Path -LiteralPath $Path)) {
        return $false
    }
    try {
        $stream = [System.IO.File]::Open(
            $Path,
            [System.IO.FileMode]::Open,
            [System.IO.FileAccess]::ReadWrite,
            [System.IO.FileShare]::None
        )
        $stream.Close()
        return $false
    } catch [System.IO.IOException] {
        return $true
    } catch [System.UnauthorizedAccessException] {
        return $true
    }
}

Write-Host "[4/4] Assembling dist\AthKey-Windows-x64..."
$webDistDir = Join-Path $uiWebDir "dist"
$coreExe = Join-Path $releaseDir "AthKey.exe"
$uiExe = Join-Path $releaseDir "AthKeyUI.exe"
if (-not (Test-Path $coreExe)) {
    throw "Missing build output: $coreExe"
}
if (-not (Test-Path $uiExe)) {
    throw "Missing build output: $uiExe"
}

if (Test-Path $releaseUiDistDir) {
    Remove-Item -Path (Join-Path $releaseUiDistDir "*") -Recurse -Force
} else {
    New-Item -ItemType Directory -Path $releaseUiDistDir -Force | Out-Null
}
Copy-Item -Path (Join-Path $webDistDir "*") -Destination $releaseUiDistDir -Recurse -Force

$stagingDir = Join-Path $repoRoot "dist\.staging-AthKey-Windows-x64"
$stagingAppDir = Join-Path $stagingDir "app"
$stagingUiDistDir = Join-Path $stagingAppDir "ui-dist"

try {
    if (Test-Path $stagingDir) {
        Remove-Item -Path $stagingDir -Recurse -Force
    }
    New-Item -ItemType Directory -Path $stagingUiDistDir -Force | Out-Null

    Copy-Item -Path $coreExe -Destination $stagingDir -Force
    Copy-Item -Path $uiExe -Destination $stagingAppDir -Force
    Copy-Item -Path (Join-Path $webDistDir "*") -Destination $stagingUiDistDir -Recurse -Force

    $lockedPaths = @()
    foreach ($targetExe in @(
        (Join-Path $outputDir "AthKey.exe"),
        (Join-Path $outputAppDir "AthKeyUI.exe")
    )) {
        if (Test-FileLocked -Path $targetExe) {
            $lockedPaths += $targetExe
        }
    }

    if ($lockedPaths.Count -gt 0) {
        $list = $lockedPaths -join ", "
        throw "Output binary is locked ($list). Existing dist folder was left untouched. Close AthKey or re-run with -StopRunning."
    }

    if (Test-Path $outputDir) {
        Remove-Item -Path $outputDir -Recurse -Force
    }
    Move-Item -Path $stagingDir -Destination $outputDir -Force
} finally {
    if (Test-Path $stagingDir) {
        Remove-Item -Path $stagingDir -Recurse -Force -ErrorAction SilentlyContinue
    }
}

if ($Zip) {
    if (Test-Path $archivePath) {
        Remove-Item -Path $archivePath -Force
    }
    Compress-Archive -Path (Join-Path $outputDir "*") -DestinationPath $archivePath -Force
    Write-Host "Backup archive created: $archivePath"
}

Write-Host "Build completed: $outputDir"
Get-ChildItem -Path $outputDir | Select-Object Name,Length,LastWriteTime
Get-ChildItem -Path $outputAppDir | Select-Object Name,Length,LastWriteTime

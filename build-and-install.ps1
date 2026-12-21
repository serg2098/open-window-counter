$ErrorActionPreference = "Stop"

$ModDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$GdModsDir = "F:\Steam\steamapps\common\Geometry Dash\geode\mods"

if (-not (Get-Command geode -ErrorAction SilentlyContinue)) {
    Write-Error "Geode CLI ('geode') is not installed or not in PATH. Install Geode CLI and Geode SDK v6.1.0+ first."
}

if (-not $env:GEODE_SDK) {
    Write-Error "GEODE_SDK environment variable is not set. Point it to your Geode SDK v6.1.0+ directory."
}

if (-not (Get-Command cmake -ErrorAction SilentlyContinue)) {
    Write-Error "CMake is not installed or not in PATH."
}

Push-Location $ModDir
try {
    $hasClang = $null -ne (Get-Command clang++ -ErrorAction SilentlyContinue)
    $hasNinja = $null -ne (Get-Command ninja -ErrorAction SilentlyContinue)

    if ($hasClang -and $hasNinja) {
        Write-Host "Building with Clang + Ninja..."
        geode build --ninja -- -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++
    }
    else {
        Write-Host "Building with default Geode toolchain (tip: install LLVM + Ninja for Geode v6.1.0 on Windows)..."
        geode build
    }
    if ($LASTEXITCODE -ne 0) {
        throw "geode build failed with exit code $LASTEXITCODE"
    }

    $builtPackage = Get-ChildItem -Path $ModDir -Recurse -Filter "*.geode" |
        Sort-Object LastWriteTime -Descending |
        Select-Object -First 1

    if (-not $builtPackage) {
        throw "Build completed, but no .geode package was found."
    }

    if (-not (Test-Path $GdModsDir)) {
        throw "Geometry Dash mods directory not found: $GdModsDir"
    }

    $targetPath = Join-Path $GdModsDir $builtPackage.Name
    Copy-Item -Path $builtPackage.FullName -Destination $targetPath -Force
    Write-Host "Installed $($builtPackage.Name) -> $targetPath"
}
finally {
    Pop-Location
}

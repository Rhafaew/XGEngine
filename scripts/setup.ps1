[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
$toolsRoot = Join-Path $projectRoot '.tools'
$downloads = Join-Path $toolsRoot 'downloads'
New-Item -ItemType Directory -Path $downloads -Force | Out-Null

# Versoes e hashes fixos: todas as ferramentas ficam apenas neste projeto.
$packages = @(
    @{
        Name = 'CMake'; Archive = 'cmake-4.5.0-windows-x86_64.zip'
        Url = 'https://github.com/Kitware/CMake/releases/download/v4.5.0/cmake-4.5.0-windows-x86_64.zip'
        Hash = '301b1728317ccd84e984b02e366a8293735bc5ac618757d3d8f58b578f062411'
        Destination = $toolsRoot; Executable = 'cmake-4.5.0-windows-x86_64/bin/cmake.exe'
    },
    @{
        Name = 'LLVM-MinGW'; Archive = 'llvm-mingw-20261104-ucrt-x86_64.zip'
        Url = 'https://github.com/mstorsjo/llvm-mingw/releases/download/20261104/llvm-mingw-20261104-ucrt-x86_64.zip'
        Hash = '552191b5754c49a5a20723276a6fc56541ea1922c4c50b7b669022333fc1b40f'
        Destination = $toolsRoot; Executable = 'llvm-mingw-20261104-ucrt-x86_64/bin/clang++.exe'
    },
    @{
        Name = 'Ninja'; Archive = 'ninja-win.zip'
        Url = 'https://github.com/ninja-build/ninja/releases/download/v1.13.2/ninja-win.zip'
        Hash = '07fc8261b42b20e71d1720b39068c2e14ffcee6396b76fb7a795fb460b78dc65'
        Destination = (Join-Path $toolsRoot 'ninja'); Executable = 'ninja/ninja.exe'
    }
)

foreach ($package in $packages) {
    if (Test-Path -LiteralPath (Join-Path $toolsRoot $package.Executable)) {
        Write-Host "$($package.Name) ja disponivel."
        continue
    }
    $archivePath = Join-Path $downloads $package.Archive
    if (-not (Test-Path -LiteralPath $archivePath)) {
        Write-Host "Baixando $($package.Name)..."
        Invoke-WebRequest -Uri $package.Url -OutFile $archivePath
    }
    $actualHash = (Get-FileHash -LiteralPath $archivePath -Algorithm SHA256).Hash
    if ($actualHash -ne $package.Hash) {
        throw "Hash invalido em $archivePath. Remova esse arquivo e execute o setup novamente."
    }
    Write-Host "Extraindo $($package.Name)..."
    Expand-Archive -LiteralPath $archivePath -DestinationPath $package.Destination -Force
    if (-not (Test-Path -LiteralPath (Join-Path $toolsRoot $package.Executable))) {
        throw "A extracao de $($package.Name) nao produziu o executavel esperado."
    }
}

Write-Host 'Ferramentas prontas. Execute: .\scripts\build.ps1 -Action Run'

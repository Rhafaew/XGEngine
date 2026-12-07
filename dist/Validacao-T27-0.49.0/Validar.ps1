$ErrorActionPreference='Stop'
& (Join-Path $PSScriptRoot 'Test-GamePackage.ps1') -Package (Join-Path $PSScriptRoot 'Jogo')

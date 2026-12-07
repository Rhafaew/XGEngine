param([Parameter(Mandatory)][string]$Executable)
$ErrorActionPreference='Stop'
$root=Join-Path ([IO.Path]::GetTempPath()) ('engine-consolidation-'+[Guid]::NewGuid().ToString('N'))
$junction=Join-Path $root 'junction/project/Assets/Audio'
try {
    New-Item -ItemType Directory -Path (Join-Path $root 'junction/project/Assets'),(Join-Path $root 'junction/outside') -Force | Out-Null
    New-Item -ItemType Junction -Path $junction -Target (Join-Path $root 'junction/outside') | Out-Null
    & $Executable $root
    if($LASTEXITCODE -ne 0){throw 'As regressoes da consolidacao falharam.'}
} finally {
    $resolved=[IO.Path]::GetFullPath($root)
    $temp=[IO.Path]::GetFullPath([IO.Path]::GetTempPath())
    if(-not $resolved.StartsWith($temp,[StringComparison]::OrdinalIgnoreCase) -or [IO.Path]::GetFileName($resolved) -notlike 'engine-consolidation-*'){throw 'Limpeza recusada: pasta fora do ensaio.'}
    if(Test-Path -LiteralPath $junction){Remove-Item -LiteralPath $junction -Force}
    if(Test-Path -LiteralPath $root){Remove-Item -LiteralPath $root -Recurse -Force}
}

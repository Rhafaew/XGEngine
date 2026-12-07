$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot '../scripts/Publish-EngineFileSet.ps1')
$root=Join-Path ([IO.Path]::GetTempPath()) ('engine-publication-'+[Guid]::NewGuid().ToString('N'))
$cases=0
function Check([bool]$ok,[string]$message){if(-not $ok){throw $message}}
function New-Fixture([string]$name){
    $dir=Join-Path $root $name
    [IO.Directory]::CreateDirectory($dir)|Out-Null
    $items=@()
    foreach($n in 0..2){
        $source=Join-Path $dir "source-$n"
        $target=Join-Path $dir "target-$n.exe"
        [IO.File]::WriteAllText($source,"new-$n")
        [IO.File]::WriteAllText($target,"old-$n")
        $items+=@{Source=$source;Target=$target}
    }
    return ,$items
}
function Check-Old($items){foreach($n in 0..2){Check ([IO.File]::ReadAllText($items[$n].Target) -eq "old-$n") 'Publicacao deixou versoes misturadas.'}}
try{
    $items=New-Fixture 'success'
    Publish-EngineFileSet -Files $items -LockFile (Join-Path $root 'lease')
    foreach($n in 0..2){Check ([IO.File]::ReadAllText($items[$n].Target) -eq "new-$n") 'Publicacao incompleta.'}
    $cases++;Write-Output '[OK] publicacao conjunta'
    $items=New-Fixture 'locked'
    $handle=[IO.File]::Open($items[1].Target,[IO.FileMode]::Open,[IO.FileAccess]::Read,[IO.FileShare]::Read)
    $failed=$false
    try{Publish-EngineFileSet -Files $items -LockFile (Join-Path $root 'lease')}catch{$failed=$true}finally{$handle.Dispose()}
    Check $failed 'Publicou sobre destino bloqueado.';Check-Old $items
    $cases++;Write-Output '[OK] destino bloqueado preserva conjunto'
    $items=New-Fixture 'rollback'
    $failed=$false
    try{Publish-EngineFileSet -Files $items -LockFile (Join-Path $root 'lease') -BeforeReplace {param($index,$target) if($index -eq 1){throw 'Falha simulada depois da primeira substituicao.'}}}catch{$failed=$true}
    Check $failed 'Falha simulada ignorada.';Check-Old $items
    $cases++;Write-Output '[OK] rollback apos substituicao parcial'
    $items=New-Fixture 'missing'
    [IO.File]::Delete($items[2].Source)
    $failed=$false
    try{Publish-EngineFileSet -Files $items -LockFile (Join-Path $root 'lease')}catch{$failed=$true}
    Check $failed 'Resultado ausente aceito.';Check-Old $items
    $cases++;Write-Output '[OK] preparacao incompleta preserva destinos'
    $items=New-Fixture 'concurrent'
    $lease=[IO.File]::Open((Join-Path $root 'lease'),[IO.FileMode]::OpenOrCreate,[IO.FileAccess]::ReadWrite,[IO.FileShare]::None)
    $failed=$false
    try{Publish-EngineFileSet -Files $items -LockFile (Join-Path $root 'lease')}catch{$failed=$true}finally{$lease.Dispose()}
    Check $failed 'Publicacao ignorou exclusividade.';Check-Old $items
    $cases++;Write-Output '[OK] publicacoes concorrentes sao recusadas'
    $items=New-Fixture 'created'
    [IO.File]::Delete($items[0].Target)
    $failed=$false
    try{Publish-EngineFileSet -Files $items -LockFile (Join-Path $root 'lease') -BeforeReplace {param($index,$target) if($index -eq 1){throw 'Falha depois de novo destino.'}}}catch{$failed=$true}
    Check ($failed -and -not [IO.File]::Exists($items[0].Target)) 'Rollback deixou novo destino.'
    $cases++;Write-Output '[OK] rollback remove somente destinos criados'
    $temps=Get-ChildItem -LiteralPath $root -Recurse -Filter '.publish-*'
    Check (@($temps).Count -eq 0) 'Temporarios ou backups abandonados.'
    $items=New-Fixture 'recovery-map'
    $script:rollbackHandle=$null
    $failed=$false
    $diagnostic=''
    try {
        Publish-EngineFileSet -Files $items -LockFile (Join-Path $root 'lease') -BeforeReplace {
            param($index,$target)
            if($index -eq 1){
                $script:rollbackHandle=[IO.File]::Open($items[0].Target,[IO.FileMode]::Open,[IO.FileAccess]::Read,[IO.FileShare]::Read)
                throw 'Falha simulada com destino bloqueado durante rollback.'
            }
        }
    } catch {$failed=$true;$diagnostic=$_.Exception.Message}
    finally {if($script:rollbackHandle){$script:rollbackHandle.Dispose();$script:rollbackHandle=$null}}
    $journals=@(Get-ChildItem -LiteralPath $root -Filter '.publication-recovery-*.json')
    Check ($failed -and $diagnostic.Contains('mapa de restauracao') -and $journals.Count -eq 1) 'Falha de rollback nao preservou mapa.'
    $map=Get-Content -LiteralPath $journals[0].FullName -Raw | ConvertFrom-Json
    Check ($map[0].Target -eq $items[0].Target -and [IO.File]::ReadAllText($map[0].Backup) -eq 'old-0') 'Mapa nao identifica copia anterior.'
    $cases++;Write-Output '[OK] rollback bloqueado preserva copias e mapa de restauracao'
    Write-Output "$cases/$cases verificacoes de publicacao passaram."
}finally{
    $resolved=[IO.Path]::GetFullPath($root)
    $temp=[IO.Path]::GetFullPath([IO.Path]::GetTempPath())
    if(-not $resolved.StartsWith($temp,[StringComparison]::OrdinalIgnoreCase) -or [IO.Path]::GetFileName($resolved) -notlike 'engine-publication-*'){throw 'Limpeza recusada: fora do ensaio.'}
    if(Test-Path -LiteralPath $root){Remove-Item -LiteralPath $root -Recurse -Force}
}


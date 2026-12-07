param(
    [Parameter(Mandatory)][string]$Workflow,
    [Parameter(Mandatory)][string]$Journey,
    [Parameter(Mandatory)][string]$PackageCheck,
    [string]$EvidenceDirectory
)
$ErrorActionPreference='Stop'
$root=if($EvidenceDirectory){[IO.Path]::GetFullPath($EvidenceDirectory)}else{Join-Path ([IO.Path]::GetTempPath()) ('engine-integrated-'+[Guid]::NewGuid().ToString('N'))}
if(Test-Path -LiteralPath $root){throw 'O diretorio do ensaio precisa ser novo.'}
[IO.Directory]::CreateDirectory($root)|Out-Null
$previousFilter=$env:FIRST_ENGINE_WORKFLOW_FILTER
function Invoke-Checked([string]$Name,[string]$Executable,[string[]]$Arguments) {
    $process=Start-Process -FilePath $Executable -ArgumentList $Arguments -WorkingDirectory $root -WindowStyle Hidden -PassThru -RedirectStandardOutput (Join-Path $root "$Name.log") -RedirectStandardError (Join-Path $root "$Name.stderr.log")
    $null=$process.Handle
    if(-not $process.WaitForExit(120000)){$process.Kill();$process.WaitForExit();throw "$Name excedeu o tempo limite."}
    $process.Refresh()
    if($process.ExitCode -ne 0){Get-Content -LiteralPath (Join-Path $root "$Name.log") -Tail 35;Get-Content -LiteralPath (Join-Path $root "$Name.stderr.log");throw "$Name terminou com codigo $($process.ExitCode)."}
    Write-Output "[OK] $Name"
}
try {
    $env:FIRST_ENGINE_WORKFLOW_FILTER='T27 ciclo integrado'
    Invoke-Checked 'editor-authoring' $Workflow @(('"'+(Join-Path $root 'EditorEvidence')+'"'))
    $info=Get-Content -LiteralPath (Join-Path $root 'EditorEvidence/Integrated/result.json') -Raw | ConvertFrom-Json
    $source=Split-Path -Parent $info.project
    # These are freshly generated test paths, checked before each recursive move.
    foreach($path in @($source,$info.package)){
        $resolved=[IO.Path]::GetFullPath($path)
        if(-not $resolved.StartsWith($root.TrimEnd('\','/')+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase)){throw 'Movimento fora do ensaio recusado.'}
    }
    $moved=Join-Path $root 'Jogo movido-探索'
    Move-Item -LiteralPath $info.package -Destination $moved
    Move-Item -LiteralPath $source -Destination (Join-Path $root 'Autoria fora do caminho original')
    $proof=Join-Path $root 'journey.json';$saves=Join-Path $root 'IsolatedSaves'
    $common=@(('"'+$moved+'"'),('"'+$saves+'"'),('"'+$proof+'"'))
    Invoke-Checked 'write-process' $Journey (@('write')+$common)
    $evidence=Get-Content -LiteralPath $proof -Raw | ConvertFrom-Json
    $save=Join-Path (Join-Path (Join-Path $saves $evidence.project_id) 'Saves') ($evidence.slot+'.json')
    if(-not (Test-Path -LiteralPath $save)){
        # The library's directory convention is an implementation detail: locate by unique slot ID.
        $saveMatches=@(Get-ChildItem -LiteralPath $saves -Recurse -File | Where-Object {$_.Name -eq ($evidence.slot+'.json')})
        if($saveMatches.Count -ne 1){throw 'Partida do ensaio nao foi encontrada.'};$save=$saveMatches[0].FullName
    }
    $original=[IO.File]::ReadAllBytes($save)
    try {
        [IO.File]::WriteAllText($save,'{ invalid')
        Invoke-Checked 'reject-process' $Journey (@('reject')+$common)
        if([IO.File]::ReadAllText($save) -ne '{ invalid'){throw 'Leitura modificou save invalido.'}
    } finally {[IO.File]::WriteAllBytes($save,$original)}
    # Restore the save from a second installation path, including its animated character.
    $restoredPackage = Join-Path $root 'Outra instalacao'
    Copy-Item -LiteralPath $moved -Destination $restoredPackage -Recurse
    $common[0] = '"' + $restoredPackage + '"'
    Invoke-Checked 'read-process' $Journey (@('read')+$common)
    & $PackageCheck -Package $moved -ReportDirectory (Join-Path $root 'PackageReport')
    Write-Output '[OK] moved-package-independent-runtime'
    $report=Get-Content -LiteralPath (Join-Path $root 'PackageReport/result.json') -Raw | ConvertFrom-Json
    if(-not $report.passed -or @($report.renderer).Count -lt 2){throw 'Relatorio nao registrou resultado/GPU.'}
    $license=Join-Path $moved 'Licenses/raylib.txt'
    $licenseBytes=[IO.File]::ReadAllBytes($license)
    try {
        [IO.File]::AppendAllText($license,'modified QA fixture')
        $rejected=$false
        try {& $PackageCheck -Package $moved -ReportDirectory (Join-Path $root 'CorruptPackageReport')}
        catch {$rejected=$true}
        $badReport=Get-Content -LiteralPath (Join-Path $root 'CorruptPackageReport/result.json') -Raw | ConvertFrom-Json
        if(-not $rejected -or $badReport.passed -or -not $badReport.error){throw 'Ferramenta aprovou licenca alterada ou perdeu diagnostico.'}
    } finally {[IO.File]::WriteAllBytes($license,$licenseBytes)}
    $previousReport=[IO.File]::ReadAllText((Join-Path $root 'PackageReport/result.json'))
    $rejected=$false
    try {& $PackageCheck -Package $moved -ReportDirectory (Join-Path $root 'PackageReport')}
    catch {$rejected=$true}
    if(-not $rejected -or [IO.File]::ReadAllText((Join-Path $root 'PackageReport/result.json')) -ne $previousReport){throw 'Relatorio anterior foi substituido.'}
    Write-Output '[OK] package-check rejects altered license and preserves existing report'
    Write-Output '6/6 etapas de integracao entre processos passaram.'
} finally {
    $env:FIRST_ENGINE_WORKFLOW_FILTER=$previousFilter
    if(-not $EvidenceDirectory){
        $resolved=[IO.Path]::GetFullPath($root);$temp=[IO.Path]::GetFullPath([IO.Path]::GetTempPath()).TrimEnd('\','/')+[IO.Path]::DirectorySeparatorChar
        if(-not $resolved.StartsWith($temp,[StringComparison]::OrdinalIgnoreCase) -or [IO.Path]::GetFileName($resolved) -notlike 'engine-integrated-*'){throw 'Limpeza fora do ensaio recusada.'}
        Remove-Item -LiteralPath $resolved -Recurse -Force
    }
}

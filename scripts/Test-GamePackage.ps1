[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Package,
    [string]$ReportDirectory = (Join-Path ([IO.Path]::GetTempPath()) ('FirstEngine-PackageCheck-'+[Guid]::NewGuid().ToString('N'))),
    [ValidateRange(12,3600)][int]$Frames=240
)
$ErrorActionPreference='Stop'
function Get-PackageHash([string]$File) {
    $sha=[Security.Cryptography.SHA256]::Create()
    $stream=$null
    try {
        $stream=[IO.File]::OpenRead($File)
        return [BitConverter]::ToString($sha.ComputeHash($stream)).Replace('-','').ToLowerInvariant()
    } finally {if($stream){$stream.Dispose()};$sha.Dispose()}
}
$packageRoot=[IO.Path]::GetFullPath($Package)
$reportRoot=[IO.Path]::GetFullPath($ReportDirectory)
if(Test-Path -LiteralPath $reportRoot){throw 'A pasta do relatorio precisa ser nova.'}
if(-not (Test-Path -LiteralPath (Join-Path $packageRoot 'Jogar.exe'))){throw 'Jogar.exe ausente no pacote.'}
$prefix=$packageRoot.TrimEnd('\','/')+[IO.Path]::DirectorySeparatorChar
if($reportRoot.Equals($packageRoot,[StringComparison]::OrdinalIgnoreCase) -or $reportRoot.StartsWith($prefix,[StringComparison]::OrdinalIgnoreCase)){throw 'Escolha uma pasta de relatorio fora do pacote.'}
[IO.Directory]::CreateDirectory($reportRoot)|Out-Null
$result=[ordered]@{type='first-engine-package-check';version=1;passed=$false;package=$packageRoot;utc=[DateTime]::UtcNow.ToString('o');os=[Environment]::OSVersion.VersionString;machine=$env:COMPUTERNAME;architecture=$env:PROCESSOR_ARCHITECTURE;frames=$Frames;scope='Local package smoke; not proof of a clean Windows installation or human acceptance.';error=''}
$previousPath=$env:PATH
try {
    $contract=Get-Content -LiteralPath (Join-Path $packageRoot 'Jogar.exe.manifest.json') -Raw | ConvertFrom-Json
    if($contract.type -ne 'first-engine-runtime' -or $contract.version -ne 1){throw 'Contrato do runtime invalido.'}
    $result.engine=$contract.engine_version
    $sha=Get-PackageHash (Join-Path $packageRoot 'Jogar.exe')
    if($sha -ne $contract.sha256){throw 'Hash do executavel diverge do contrato.'}
    $names=@('Jolt-MIT.txt','miniaudio.txt','json-MIT.txt','raylib.txt','Mixamo-personagem.md','Demo-audio.md')
    foreach($name in $names){
        $hash=Get-PackageHash (Join-Path $packageRoot ('Licenses/'+$name))
        if($hash -ne $contract.licenses.$name){throw "Licenca ausente/divergente: $name"}
    }
    $env:PATH="$env:SystemRoot\System32;$env:SystemRoot"
    $csv=Join-Path $reportRoot 'frames.csv'
    $arguments=@('--smoke-frames',"$Frames",'--performance-csv',('"'+$csv+'"'),'--saves-dir',('"'+(Join-Path $reportRoot 'IsolatedSaves')+'"'),'--screenshot',('"'+(Join-Path $reportRoot 'game.png')+'"'))
    $process=Start-Process -FilePath (Join-Path $packageRoot 'Jogar.exe') -ArgumentList $arguments -WorkingDirectory $reportRoot -WindowStyle Hidden -PassThru -RedirectStandardOutput (Join-Path $reportRoot 'runtime.log') -RedirectStandardError (Join-Path $reportRoot 'runtime.stderr.log')
    # Windows PowerShell 5.1 can lose ExitCode unless the handle is retained before waiting.
    $null=$process.Handle
    if(-not $process.WaitForExit(120000)){$process.Kill();$process.WaitForExit();throw 'Runtime excedeu 120 segundos.'}
    $process.Refresh()
    if($process.ExitCode -ne 0){throw "Runtime terminou com codigo $($process.ExitCode)."}
    $log=Get-Content -LiteralPath (Join-Path $reportRoot 'runtime.log') -Raw
    if($log -notmatch "EXPORTED_GAME_SMOKE_OK: $Frames frames"){throw 'Runtime nao confirmou todos os quadros.'}
    $rows=@(Import-Csv -LiteralPath $csv)
    if($rows.Count -ne $Frames){throw 'Quantidade de amostras CSV incorreta.'}
    foreach($row in $rows){foreach($field in @('wall_ms','update_cpu_ms','draw_submission_cpu_ms','present_wait_ms')){
        $value=[double]::Parse($row.$field,[Globalization.CultureInfo]::InvariantCulture)
        if([double]::IsNaN($value) -or [double]::IsInfinity($value) -or $value -lt 0){throw 'Amostra de tempo invalida.'}
    }}
    $result.renderer=@($log -split "`r?`n" | Where-Object {$_ -match '> (Vendor|Renderer|Version):'})
    $result.passed=$true
} catch {$result.error=$_.Exception.Message}
finally {
    $env:PATH=$previousPath
    $result | ConvertTo-Json -Depth 10 | Set-Content -LiteralPath (Join-Path $reportRoot 'result.json') -Encoding utf8
}
if(-not $result.passed){throw "Validacao falhou: $($result.error) Relatorio: $reportRoot"}
Write-Output "PACKAGE_CHECK_OK: $reportRoot"

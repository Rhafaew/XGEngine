if (-not ('EnginePublicationNative' -as [type])) {
    Add-Type -TypeDefinition @"
using System.Runtime.InteropServices;
public static class EnginePublicationNative {
    [DllImport("kernel32.dll", CharSet=CharSet.Unicode, SetLastError=true)]
    public static extern bool MoveFileEx(string source, string target, uint flags);
}
"@
}
function Move-PublishedFile([string]$Source,[string]$Target) {
    if(-not [EnginePublicationNative]::MoveFileEx($Source,$Target,9)) {
        throw [ComponentModel.Win32Exception]::new([Runtime.InteropServices.Marshal]::GetLastWin32Error())
    }
}
# Publish a prepared set under one lease, retaining rollback copies until all replacements succeed.
# BeforeReplace is a deterministic fault-injection seam used only by fixture tests.
function Publish-EngineFileSet {
    [CmdletBinding()]
    param([Parameter(Mandatory)][array]$Files,
          [Parameter(Mandatory)][string]$LockFile,
          [scriptblock]$BeforeReplace)
    $ErrorActionPreference = 'Stop'
    $lease = $null
    $checks = [System.Collections.Generic.List[System.IO.FileStream]]::new()
    $prepared = [System.Collections.Generic.List[object]]::new()
    $changed = [System.Collections.Generic.List[object]]::new()
    $publicationId = [Guid]::NewGuid().ToString('N')
    $keepRecovery = $false
    $journal = Join-Path ([IO.Path]::GetDirectoryName($LockFile)) ".publication-recovery-$publicationId.json"
    try {
        [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($LockFile)) | Out-Null
        $lease = [IO.File]::Open($LockFile, [IO.FileMode]::OpenOrCreate, [IO.FileAccess]::ReadWrite, [IO.FileShare]::None)
        $targets = @{}
        foreach ($entry in $Files) {
            $source = [IO.Path]::GetFullPath($entry.Source)
            $target = [IO.Path]::GetFullPath($entry.Target)
            if ($targets.ContainsKey($target)) { throw "Destino repetido: $target" }
            $targets[$target] = $true
            if (-not [IO.File]::Exists($source)) { throw "Resultado de compilacao ausente: $source" }
            $folder = [IO.Path]::GetDirectoryName($target)
            [IO.Directory]::CreateDirectory($folder) | Out-Null
            # Same-volume stages make each rename atomic; random names never become public entries.
            $stage = Join-Path $folder ".publish-$publicationId-$($prepared.Count).tmp"
            $backup = Join-Path $folder ".publish-$publicationId-$($prepared.Count).bak"
            $item = [pscustomobject]@{ Target=$target; Stage=$stage; Backup=$backup; Existed=[IO.File]::Exists($target); Hash=''; PreviousHash='' }
            $prepared.Add($item)
            [IO.File]::Copy($source, $stage, $false)
            $item.Hash = (Get-FileHash -LiteralPath $source -Algorithm SHA256).Hash
            if ((Get-FileHash -LiteralPath $stage -Algorithm SHA256).Hash -ne $item.Hash) { throw 'A compilacao mudou durante a preparacao.' }
            if ($item.Existed) {
                # Refuse running/locked executables before publishing any member of the set.
                $checks.Add([IO.File]::Open($target, [IO.FileMode]::Open, [IO.FileAccess]::ReadWrite, [IO.FileShare]::None))
                # Read through the lease: another reader would be denied by FileShare.None.
                $stream=$checks[$checks.Count-1]
                $backupStream=[IO.File]::Open($backup,[IO.FileMode]::CreateNew,[IO.FileAccess]::Write,[IO.FileShare]::None)
                try { $stream.CopyTo($backupStream); $backupStream.Flush($true) }
                finally { $backupStream.Dispose(); $stream.Position=0 }
                $sha=[Security.Cryptography.SHA256]::Create()
                try { $item.PreviousHash=[BitConverter]::ToString($sha.ComputeHash($stream)).Replace('-','') }
                finally { $sha.Dispose(); $stream.Position=0 }
            }
        }
        # A process interruption can leave these copies; keep an explicit mapping for recovery.
        $prepared | Select-Object Target,Backup,Existed,Hash,PreviousHash | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath $journal -Encoding UTF8
        foreach ($stream in $checks) { $stream.Dispose() }
        $checks.Clear()
        foreach ($item in $prepared) {
            if ($BeforeReplace) { & $BeforeReplace $changed.Count $item.Target }
            if ($item.Existed) {
                if ((Get-FileHash -LiteralPath $item.Target -Algorithm SHA256).Hash -ne $item.PreviousHash) { throw "Destino mudou durante a publicacao: $($item.Target)" }
                Move-PublishedFile $item.Stage $item.Target
            } else { [IO.File]::Move($item.Stage, $item.Target) }
            $changed.Add($item)
            if ((Get-FileHash -LiteralPath $item.Target -Algorithm SHA256).Hash -ne $item.Hash) { throw 'Falha de integridade na publicacao.' }
        }
    }
    catch {
        $cause=$_.Exception.Message
        foreach ($stream in $checks) { $stream.Dispose() }
        $checks.Clear()
        for ($index=$changed.Count-1; $index -ge 0; $index--) {
            $item=$changed[$index]
            try {
                if ((Get-FileHash -LiteralPath $item.Target -Algorithm SHA256).Hash -ne $item.Hash) { throw 'Destino alterado por outro processo.' }
                if ($item.Existed) { Move-PublishedFile $item.Backup $item.Target }
                else { [IO.File]::Delete($item.Target) }
            } catch { $keepRecovery=$true }
        }
        if ($keepRecovery) { throw "Publicacao interrompida; restauracao exige verificacao. Copias preservadas; mapa de restauracao: $journal. $cause" }
        throw "Publicacao cancelada; conjunto anterior preservado. Feche editor/jogo se estiverem abertos e tente novamente. $cause"
    }
    finally {
        foreach ($stream in $checks) { $stream.Dispose() }
        foreach ($item in $prepared) {
            if ([IO.File]::Exists($item.Stage)) { [IO.File]::Delete($item.Stage) }
            if (-not $keepRecovery -and [IO.File]::Exists($item.Backup)) { [IO.File]::Delete($item.Backup) }
        }
        if (-not $keepRecovery -and [IO.File]::Exists($journal)) { [IO.File]::Delete($journal) }
        if ($lease) { $lease.Dispose() }
    }
}

[CmdletBinding()]
param(
    [ValidateSet('Build', 'Run', 'Test', 'SmokeTest')]
    [string]$Action = 'Build',
    [ValidateSet('Debug', 'Release')]
    [string]$Configuration = 'Debug'
)

$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
$toolsRoot = Join-Path $projectRoot '.tools'
$cmake = Join-Path $toolsRoot 'cmake-4.5.0-windows-x86_64/bin/cmake.exe'
$ctest = Join-Path $toolsRoot 'cmake-4.5.0-windows-x86_64/bin/ctest.exe'
$compilerBin = Join-Path $toolsRoot 'llvm-mingw-20261104-ucrt-x86_64/bin'
$ninja = Join-Path $toolsRoot 'ninja/ninja.exe'
$buildDirectory = Join-Path $projectRoot "build/$Configuration"

foreach ($tool in @($cmake, $ninja, (Join-Path $compilerBin 'clang++.exe'))) {
    if (-not (Test-Path -LiteralPath $tool)) {
        throw 'Ferramentas ausentes. Execute primeiro: .\scripts\setup.ps1'
    }
}

# O PATH muda somente durante este script, nunca no Windows ou no perfil.
$previousPath = $env:PATH
$buildLease = $null
try {
    $leaseFolder = Join-Path $projectRoot '.cache'
    [IO.Directory]::CreateDirectory($leaseFolder) | Out-Null
    $buildLease = [IO.File]::Open((Join-Path $leaseFolder "build-$Configuration.lock"), [IO.FileMode]::OpenOrCreate, [IO.FileAccess]::ReadWrite, [IO.FileShare]::None)
    $env:PATH = "$compilerBin;$previousPath"
    & $cmake -S $projectRoot -B $buildDirectory -G Ninja `
        "-DCMAKE_MAKE_PROGRAM=$ninja" `
        "-DCMAKE_C_COMPILER=$compilerBin/clang.exe" `
        "-DCMAKE_CXX_COMPILER=$compilerBin/clang++.exe" `
        "-DCMAKE_BUILD_TYPE=$Configuration" -DBUILD_TESTING=ON
    if ($LASTEXITCODE -ne 0) { throw 'Falha ao configurar o projeto.' }

    & $cmake --build $buildDirectory --parallel
    if ($LASTEXITCODE -ne 0) { throw 'Falha ao compilar o projeto.' }

    . (Join-Path $PSScriptRoot 'Publish-EngineFileSet.ps1')
    $playExecutable = Join-Path $projectRoot 'Editor.exe'
    $runtimeFolder = Join-Path $projectRoot 'tools/runtime'
    $files = @(
        @{ Source=(Join-Path $buildDirectory 'bin/engine_editor.exe'); Target=(Join-Path $projectRoot 'Editor.exe') },
        @{ Source=(Join-Path $buildDirectory 'bin/game_runtime.exe'); Target=(Join-Path $runtimeFolder 'Jogo.exe') },
        @{ Source=(Join-Path $buildDirectory 'bin/game_runtime.exe.manifest.json'); Target=(Join-Path $runtimeFolder 'Jogo.exe.manifest.json') }
    )
    foreach ($license in @('Jolt-MIT.txt','miniaudio.txt','json-MIT.txt','raylib.txt','Mixamo-personagem.md','Demo-audio.md')) {
        $files += @{ Source=(Join-Path $buildDirectory "bin/Licenses/$license"); Target=(Join-Path $runtimeFolder "Licenses/$license") }
    }
    Publish-EngineFileSet -Files $files -LockFile (Join-Path $projectRoot '.cache/publication.lock')
    $obsoleteGame = Join-Path $projectRoot 'Jogar.exe'
    if (Test-Path -LiteralPath $obsoleteGame) {
        Remove-Item -LiteralPath $obsoleteGame -Force
    }
    $obsoleteBuildGame = Join-Path $buildDirectory 'bin/sandbox.exe'
    if (Test-Path -LiteralPath $obsoleteBuildGame) {
        Remove-Item -LiteralPath $obsoleteBuildGame -Force
    }
    # Remove o nome alternativo das compilacoes antigas somente depois de
    # publicar com sucesso a versao principal, mantendo uma unica entrada.
    $obsoleteExecutable = Join-Path $projectRoot 'Jogar-atualizado.exe'
    if (Test-Path -LiteralPath $obsoleteExecutable) {
        Remove-Item -LiteralPath $obsoleteExecutable -Force
    }
    Write-Host "Atualizados: Editor.exe e runtime de exportacao."

    switch ($Action) {
        'Test' {
            & $ctest --test-dir $buildDirectory --output-on-failure
            if ($LASTEXITCODE -ne 0) { throw 'Os testes falharam.' }
        }
        'Run' {
            $gameProcess = Start-Process -FilePath $playExecutable -WorkingDirectory $projectRoot -WindowStyle Hidden -PassThru -Wait
            if ($gameProcess.ExitCode -ne 0) { throw 'O jogo encerrou com erro.' }
        }
        'SmokeTest' {
            $gameProcess = Start-Process -FilePath $playExecutable -ArgumentList '--smoke-frames 12' `
                -WorkingDirectory $projectRoot -WindowStyle Hidden -PassThru -Wait
            if ($gameProcess.ExitCode -ne 0) { throw 'O teste de inicializacao falhou.' }
            Write-Host 'Teste grafico concluido: 12 frames.'
        }
    }
}
finally {
    $env:PATH = $previousPath
    if ($buildLease) { $buildLease.Dispose() }
}

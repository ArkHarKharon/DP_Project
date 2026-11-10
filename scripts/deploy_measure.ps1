<#
.SYNOPSIS
    Сборка и прошивка шаблона с замером времени каждого этапа.

.DESCRIPTION
    Выполняет полный цикл развёртывания и замеряет длительность каждого этапа:
      1. frontend build    — npm run build (Vite, обновляет version.json)
      2. firmware build    — pio run
      3. firmware upload   — pio run --target upload
      4. filesystem build  — pio run --target buildfs
      5. filesystem upload — pio run --target uploadfs

    Время снимается Stopwatch вокруг каждого шага, вывод шага пишется в отдельный
    лог. По завершении формируется:
      - сводная таблица в консоли;
      - timings.json — машинночитаемый отчёт;
      - timings.md   — сводка в Markdown;
      - deploy.log   — полный транскрипт запуска.

    Побочные действия PlatformIO (патчи библиотек, gzip ассетов, копирование
    бинарников) выполняются как pre/post-action внутри целей pio и входят
    в длительность соответствующего этапа.

    Скрипт не стирает flash и не меняет конфигурацию NVS.

.PARAMETER UploadPort
    COM-порт для загрузки. По умолчанию COM5; передаётся как --upload-port.

.PARAMETER NoUpload
    Только сборка: этапы firmware upload и filesystem upload пропускаются.

.PARAMETER SkipFrontend
    Пропустить сборку frontend и использовать текущее содержимое data/.

.PARAMETER OutDir
    Каталог для отчётов. По умолчанию tmp/deploy.

.EXAMPLE
    powershell -ExecutionPolicy Bypass -File .\scripts\deploy_measure.ps1

.EXAMPLE
    powershell -ExecutionPolicy Bypass -File .\scripts\deploy_measure.ps1 -NoUpload

.EXAMPLE
    powershell -ExecutionPolicy Bypass -File .\scripts\deploy_measure.ps1 -UploadPort COM7 -SkipFrontend
#>
param(
    [string]$UploadPort = "COM5",
    [switch]$NoUpload,
    [switch]$SkipFrontend,
    [string]$OutDir = "tmp/deploy"
)

$ErrorActionPreference = "Continue"
$projectRoot = Split-Path -Parent $PSScriptRoot
Set-Location $projectRoot

$runStamp = Get-Date -Format "yyyyMMdd-HHmmss"
if ([System.IO.Path]::IsPathRooted($OutDir)) {
    $runDir = Join-Path $OutDir $runStamp
} else {
    $runDir = Join-Path $projectRoot (Join-Path $OutDir $runStamp)
}
New-Item -ItemType Directory -Force -Path $runDir | Out-Null

$transcriptPath = Join-Path $runDir "deploy.log"
$timingsJsonPath = Join-Path $runDir "timings.json"
$timingsMdPath = Join-Path $runDir "timings.md"

# --- Разрешение исполняемых файлов -------------------------------------------
$pioExe = $null
$pioCmd = Get-Command pio -ErrorAction SilentlyContinue
if ($pioCmd) {
    $pioExe = $pioCmd.Source
} else {
    $fallback = Join-Path $env:USERPROFILE ".platformio\penv\Scripts\platformio.exe"
    if (Test-Path -LiteralPath $fallback) { $pioExe = $fallback }
}
if (-not $pioExe) { throw "PlatformIO не найден: ни в PATH, ни в $env:USERPROFILE\.platformio\penv\Scripts" }

$npmExe = $null
$npmCmd = Get-Command npm.cmd -ErrorAction SilentlyContinue
if ($npmCmd) {
    $npmExe = $npmCmd.Source
} else {
    $npmCmd = Get-Command npm -ErrorAction SilentlyContinue
    if ($npmCmd) { $npmExe = $npmCmd.Source }
}
if (-not $npmExe) { throw "npm не найден в PATH" }

$script:Results = New-Object System.Collections.Generic.List[object]
$total = [System.Diagnostics.Stopwatch]::StartNew()

function Invoke-MeasuredStage {
    param(
        [string]$Name,
        [string]$Key,
        [scriptblock]$Action,
        [bool]$Skip = $false
    )

    $startedAt = Get-Date
    if ($Skip) {
        Write-Host ""
        Write-Host "===== $Name SKIPPED ($($startedAt.ToString('HH:mm:ss'))) ====="
        $script:Results.Add([pscustomobject]@{
            Name        = $Name
            Key         = $Key
            StartedAt   = $startedAt.ToString("yyyy-MM-dd HH:mm:ss")
            FinishedAt  = $startedAt.ToString("yyyy-MM-dd HH:mm:ss")
            DurationMs  = 0
            DurationSec = 0
            ExitCode    = 0
            Status      = "skipped"
            LogFile     = ""
        })
        return $true
    }

    $stageLog = Join-Path $runDir ("{0}.log" -f $Key)
    Write-Host ""
    Write-Host "===== $Name START ($($startedAt.ToString('HH:mm:ss'))) ====="

    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    $code = 0
    try {
        & $Action 2>&1 | Tee-Object -FilePath $stageLog | ForEach-Object { Write-Host $_ }
        if ($null -ne $LASTEXITCODE) { $code = $LASTEXITCODE }
    } catch {
        $code = 1
        Write-Host "STAGE ERROR: $($_.Exception.Message)"
        Add-Content -LiteralPath $stageLog -Value "STAGE ERROR: $($_.Exception.Message)" -Encoding UTF8
    }
    $sw.Stop()

    $finishedAt = Get-Date
    $status = if ($code -eq 0) { "ok" } else { "failed" }
    Write-Host "===== $Name EXIT=$code ($($finishedAt.ToString('HH:mm:ss')), $([math]::Round($sw.Elapsed.TotalSeconds, 2)) s) ====="

    $script:Results.Add([pscustomobject]@{
        Name        = $Name
        Key         = $Key
        StartedAt   = $startedAt.ToString("yyyy-MM-dd HH:mm:ss")
        FinishedAt  = $finishedAt.ToString("yyyy-MM-dd HH:mm:ss")
        DurationMs  = [math]::Round($sw.Elapsed.TotalMilliseconds)
        DurationSec = [math]::Round($sw.Elapsed.TotalSeconds, 2)
        ExitCode    = $code
        Status      = $status
        LogFile     = $stageLog
    })

    return ($code -eq 0)
}

# --- Метаданные запуска -------------------------------------------------------
$version = "unknown"
$versionPath = Join-Path (Get-Location) "data/config/version.json"
if (Test-Path -LiteralPath $versionPath) {
    try {
        $version = (Get-Content -LiteralPath $versionPath -Raw | ConvertFrom-Json).version
    } catch {
        $version = "unreadable"
    }
}
$pioVersion = (& $pioExe --version 2>&1 | Out-String).Trim()

$meta = [pscustomobject]@{
    StartedAt   = (Get-Date).ToString("yyyy-MM-dd HH:mm:ss")
    RunDir      = (Resolve-Path -LiteralPath $runDir).Path
    UploadPort  = $UploadPort
    NoUpload    = [bool]$NoUpload
    SkipFrontend = [bool]$SkipFrontend
    VersionBefore = $version
    PlatformIO  = $pioVersion
    PioExe      = $pioExe
    Notes       = "Патчи библиотек, gzip ассетов и копирование бинарников выполняются как pre/post-action внутри целей pio и входят в длительность соответствующего этапа."
}

$exitCode = 0
$failure = $null
try {
    try { Start-Transcript -LiteralPath $transcriptPath -Force | Out-Null } catch { Write-Host "Transcript disabled: $($_.Exception.Message)" }

    Write-Host "=============================================================="
    Write-Host "Замер этапов сборки и прошивки"
    Write-Host "Порт: $UploadPort | OutDir: $runDir"
    Write-Host "PlatformIO: $pioExe"
    Write-Host "=============================================================="

    # 1. Frontend
    $ok = Invoke-MeasuredStage -Name "frontend build" -Key "01_frontend_build" -Skip:$SkipFrontend -Action {
        Push-Location "frontend"
        try { & $npmExe run build } finally { Pop-Location }
    }
    if (-not $ok) { throw "frontend build failed" }

    # 2. Прошивка — сборка
    $ok = Invoke-MeasuredStage -Name "firmware build" -Key "02_firmware_build" -Action {
        & $pioExe run
    }
    if (-not $ok) { throw "firmware build failed" }

    # 3. Прошивка — загрузка
    $ok = Invoke-MeasuredStage -Name "firmware upload" -Key "03_firmware_upload" -Skip:$NoUpload -Action {
        & $pioExe run --target upload --upload-port $UploadPort
    }
    if (-not $ok) { throw "firmware upload failed" }

    # 4. Файловая система — сборка
    $ok = Invoke-MeasuredStage -Name "filesystem build" -Key "04_filesystem_build" -Action {
        & $pioExe run --target buildfs
    }
    if (-not $ok) { throw "filesystem build failed" }

    # 5. Файловая система — загрузка
    $ok = Invoke-MeasuredStage -Name "filesystem upload" -Key "05_filesystem_upload" -Skip:$NoUpload -Action {
        & $pioExe run --target uploadfs --upload-port $UploadPort
    }
    if (-not $ok) { throw "filesystem upload failed" }
}
catch {
    $exitCode = 1
    $failure = $_.Exception.Message
    Write-Host ""
    Write-Host "DEPLOY FAILED: $failure"
}
finally {
    $total.Stop()

    $versionAfter = $version
    try {
        if (Test-Path -LiteralPath $versionPath) {
            $versionAfter = (Get-Content -LiteralPath $versionPath -Raw | ConvertFrom-Json).version
        }
    } catch { }

    $stageSumSec = 0.0
    foreach ($r in $script:Results) { $stageSumSec += [double]$r.DurationSec }

    $summary = [pscustomobject]@{
        StartedAt        = $meta.StartedAt
        FinishedAt       = (Get-Date).ToString("yyyy-MM-dd HH:mm:ss")
        UploadPort       = $UploadPort
        VersionBefore    = $meta.VersionBefore
        VersionAfter     = $versionAfter
        TotalWallSec     = [math]::Round($total.Elapsed.TotalSeconds, 2)
        StageSumSec      = [math]::Round($stageSumSec, 2)
        ExitCode         = $exitCode
        Failure          = $failure
        Stages           = $script:Results.ToArray()
    }

    $summary | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath $timingsJsonPath -Encoding UTF8

    # --- Markdown-сводка ---
    $md = New-Object System.Collections.Generic.List[string]
    $md.Add("# Замер времени этапов сборки и прошивки")
    $md.Add("")
    $md.Add("- Старт: ``$($summary.StartedAt)``")
    $md.Add("- Финиш: ``$($summary.FinishedAt)``")
    $md.Add("- Порт: ``$UploadPort``")
    $md.Add("- Версия до сборки: ``$($meta.VersionBefore)``, после: ``$versionAfter``")
    $md.Add("- Суммарное время по этапам: **$($summary.StageSumSec) с**")
    $md.Add("- Полное время запуска: **$($summary.TotalWallSec) с**")
    $md.Add("- Итог: ``EXIT=$exitCode``" + $(if ($failure) { " (``$failure``)" } else { "" }))
    $md.Add("")
    $md.Add("| Этап | Начало | Конец | Длительность, с | Код | Статус |")
    $md.Add("|---|---|---|---:|---:|---|")
    foreach ($r in $script:Results) {
        $md.Add("| $($r.Name) | $($r.StartedAt.Substring(11)) | $($r.FinishedAt.Substring(11)) | $($r.DurationSec) | $($r.ExitCode) | $($r.Status) |")
    }
    $md.Add("")
    $md.Add("Логи этапов и полный транскрипт — в ``$($meta.RunDir)``.")
    Set-Content -LiteralPath $timingsMdPath -Value $md -Encoding UTF8

    Write-Host ""
    Write-Host "=============================================================="
    Write-Host "СВОДКА ПО ЭТАПАМ"
    Write-Host "=============================================================="
    $script:Results | Format-Table Name, StartedAt, FinishedAt, DurationSec, ExitCode, Status -AutoSize | Out-String | Write-Host
    Write-Host "Суммарное время по этапам: $($summary.StageSumSec) с"
    Write-Host "Полное время запуска:      $($summary.TotalWallSec) с"
    Write-Host "Отчёты: $timingsJsonPath"
    Write-Host "        $timingsMdPath"
    Write-Host "Лог:    $transcriptPath"
    Write-Host "Итог:   EXIT=$exitCode"

    try { Stop-Transcript | Out-Null } catch { }
}

exit $exitCode

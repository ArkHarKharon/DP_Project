<#
.SYNOPSIS
    Smoke-тест HTTP API проекта DP Project.

.DESCRIPTION
    Последовательно проверяет SystemAPI, ObjectsAPI, TestingAPI и TransportAPI.
    Пишет отчёт в консоль и в лог-файл. Скрипт можно запускать с любого ПК,
    который видит плату по сети.

.PARAMETER BaseUrl
    Базовый URL устройства. По умолчанию http://192.168.4.1 (режим AP).

.PARAMETER OutputFile
    Путь к лог-файлу. По умолчанию api_smoke_test_<timestamp>.log в текущей папке.

.EXAMPLE
    powershell -ExecutionPolicy Bypass -File .\scripts\api_smoke_test.ps1

.EXAMPLE
    powershell -ExecutionPolicy Bypass -File .\scripts\api_smoke_test.ps1 -BaseUrl http://192.168.1.55
#>
param(
    [string]$BaseUrl = "http://192.168.4.1",
    [string]$OutputFile = "api_smoke_test_$(Get-Date -Format 'yyyyMMdd_HHmmss').log"
)

$ErrorActionPreference = "Continue"
$script:Pass = 0
$script:Fail = 0
$script:Lines = New-Object System.Collections.Generic.List[string]

function Protect-Secrets {
    param([string]$Text)
    if ([string]::IsNullOrEmpty($Text)) { return $Text }

    # Маскируем значения секретных полей в JSON, чтобы пароли не попадали в лог.
    return ($Text -replace '("(?:password|apPassword|token|apiKey)"\s*:\s*")[^"]*(")', '$1***$2')
}

function Write-Log {
    param([string]$Text)
    $safeText = Protect-Secrets $Text
    Write-Host $safeText
    $script:Lines.Add($safeText)
}

function Invoke-ApiTest {
    param(
        [string]$Name,
        [string]$Method,
        [string]$Path,
        [object]$Body = $null,
        [int[]]$ExpectedStatus = @(200),
        [string]$RawBody = $null
    )

    $url = "$BaseUrl$Path"
    $headers = @{ "Accept" = "application/json" }
    $bodyText = $null
    if (-not [string]::IsNullOrEmpty($RawBody)) {
        # Сырое тело: нужно для негативных тестов с \uXXXX (кириллица в JSON).
        $bodyText = $RawBody
        $headers["Content-Type"] = "application/json; charset=utf-8"
    } elseif ($null -ne $Body) {
        # -InputObject, а не пайп: в PS 5.1 пайп [object]-параметра с Hashtable
        # в ConvertTo-Json даёт пустой результат, и POST уходит без тела (501).
        $bodyText = ConvertTo-Json -InputObject $Body -Compress -Depth 10
        $headers["Content-Type"] = "application/json"
    }

    Write-Log ""
    Write-Log "=== $Name"
    Write-Log "$Method $url"
    if ($bodyText) { Write-Log "Body: $bodyText" }

    try {
        $params = @{
            Uri             = $url
            Method          = $Method
            Headers         = $headers
            TimeoutSec      = 15
            UseBasicParsing = $true
        }
        if ($bodyText) { $params["Body"] = $bodyText }

        $resp = Invoke-WebRequest @params
        $code = [int]$resp.StatusCode
        $content = $resp.Content
        Write-Log "Status: $code"
        Write-Log "Response: $content"

        if ($ExpectedStatus -contains $code) {
            $script:Pass++
            Write-Log "Result: PASS"
        } else {
            $script:Fail++
            Write-Log "Result: FAIL (expected $($ExpectedStatus -join ', '))"
        }
    } catch {
        $code = $null
        $content = $null
        if ($_.Exception.Response) {
            $code = [int]$_.Exception.Response.StatusCode
            try {
                $reader = New-Object System.IO.StreamReader($_.Exception.Response.GetResponseStream())
                $content = $reader.ReadToEnd()
                $reader.Close()
            } catch { }
        }
        if (-not $content -and $_.ErrorDetails) { $content = $_.ErrorDetails.Message }
        if (-not $content) { $content = $_.Exception.Message }

        Write-Log "Status: $(if ($code) { $code } else { 'NO RESPONSE' })"
        Write-Log "Response: $content"

        if ($null -ne $code -and $ExpectedStatus -contains $code) {
            $script:Pass++
            Write-Log "Result: PASS"
        } else {
            $script:Fail++
            Write-Log "Result: FAIL"
        }
    }
}

function Invoke-VariableAssertion {
    param(
        [string]$Name,
        [scriptblock]$Check,
        [int[]]$ExpectedStatus = @(200)
    )

    $url = "$BaseUrl/api/nocode/variables"
    Write-Log ""
    Write-Log "=== $Name"
    Write-Log "GET $url"

    try {
        $resp = Invoke-WebRequest -Uri $url -Method GET -Headers @{ "Accept" = "application/json" } -TimeoutSec 15 -UseBasicParsing
        $code = [int]$resp.StatusCode
        $content = $resp.Content
        Write-Log "Status: $code"
        Write-Log "Response: $content"

        $ok = $false
        if ($ExpectedStatus -contains $code) {
            try {
                $vars = $content | ConvertFrom-Json
                $ok = [bool](& $Check $vars)
            } catch {
                Write-Log "Assertion error: $($_.Exception.Message)"
                $ok = $false
            }
        }

        if ($ok) {
            $script:Pass++
            Write-Log "Result: PASS"
        } else {
            $script:Fail++
            Write-Log "Result: FAIL (assertion failed)"
        }
    } catch {
        $code = $null
        $content = $null
        if ($_.Exception.Response) {
            $code = [int]$_.Exception.Response.StatusCode
            try {
                $reader = New-Object System.IO.StreamReader($_.Exception.Response.GetResponseStream())
                $content = $reader.ReadToEnd()
                $reader.Close()
            } catch { }
        }
        if (-not $content -and $_.ErrorDetails) { $content = $_.ErrorDetails.Message }
        if (-not $content) { $content = $_.Exception.Message }

        Write-Log "Status: $(if ($code) { $code } else { 'NO RESPONSE' })"
        Write-Log "Response: $content"
        $script:Fail++
        Write-Log "Result: FAIL"
    }
}

Write-Log "API smoke test"
Write-Log "Started: $(Get-Date -Format 'yyyy-MM-dd HH:mm:ss')"
Write-Log "Base URL: $BaseUrl"

# 1. System
Invoke-ApiTest -Name "System status" -Method GET -Path "/api/system/status"
Invoke-ApiTest -Name "LittleFS files" -Method GET -Path "/api/system/files"

# 1a. История измерений (раздел telemetry, прошивка 0.4.14+)
Invoke-ApiTest -Name "Telemetry info" -Method GET -Path "/api/telemetry/info"
Invoke-ApiTest -Name "Telemetry tail (ndjson)" -Method GET -Path "/api/telemetry?tail=3"

# 1b. Часы платы (0.4.16+): ручная установка времени. Проверяем только
# валидацию (epoch=1 → 400): валидное значение перевело бы source в "client"
# до следующей синхронизации NTP.
Invoke-ApiTest -Name "System time rejects garbage" -Method POST -Path "/api/system/time" `
    -Body @{ epoch = 1 } -ExpectedStatus @(400)

# 2. Configuration sections (read-only)
foreach ($section in @("wifi", "device", "timeouts", "telemetry", "integrations", "hardware")) {
    Invoke-ApiTest -Name "Config section: $section" -Method GET -Path "/api/config?section=$section"
}
# По реализации SystemAPI неизвестная секция возвращает HTTP 200 с телом {"status":"error","msg":"unknown section"}
Invoke-ApiTest -Name "Unknown config section" -Method GET -Path "/api/config?section=unknown" -ExpectedStatus @(200)

# 3. Objects and variables
Invoke-ApiTest -Name "Objects list" -Method GET -Path "/api/nocode/objects"
Invoke-ApiTest -Name "Object types" -Method GET -Path "/api/nocode/object-types"
Invoke-ApiTest -Name "Variables snapshot" -Method GET -Path "/api/nocode/variables"

# 4. Variable writes and restore
# В поставляемом objects.json остался только датчик освещённости (тестовые relay1 и
# temp1 убраны в 0.4.9), поэтому для проверки записи, моков и payload создаём
# временные var_float/var_bool, а в конце раздела удаляем их.
Invoke-ApiTest -Name "Cleanup tmp_float (pre)" -Method POST -Path "/api/nocode/objects/delete" `
    -ExpectedStatus @(200, 404) -Body @{ id = "tmp_float" }
Invoke-ApiTest -Name "Cleanup tmp_bool (pre)" -Method POST -Path "/api/nocode/objects/delete" `
    -ExpectedStatus @(200, 404) -Body @{ id = "tmp_bool" }
Invoke-ApiTest -Name "Add temp float for smoke" -Method POST -Path "/api/nocode/objects/add" -Body @{
    id = "tmp_float"; name = "Smoke Float"; type = "var_float"; variable = "tmp_float"; enabled = $true;
    config = @{ initial = 25.0; unit = "C"; description = "smoke test float" }
}
Invoke-ApiTest -Name "Add temp bool for smoke" -Method POST -Path "/api/nocode/objects/add" -Body @{
    id = "tmp_bool"; name = "Smoke Bool"; type = "var_bool"; variable = "tmp_bool"; enabled = $true;
    config = @{ initial = $false; description = "smoke test bool" }
}

Invoke-ApiTest -Name "Set tmp_bool = true" -Method POST -Path "/api/nocode/variables/set" -Body @{ variable = "tmp_bool"; value = $true }
Invoke-ApiTest -Name "Set tmp_float = 42.5" -Method POST -Path "/api/nocode/variables/set" -Body @{ variable = "tmp_float"; value = 42.5 }
Invoke-ApiTest -Name "Variables after writes" -Method GET -Path "/api/nocode/variables"
Invoke-ApiTest -Name "Restore tmp_bool = false" -Method POST -Path "/api/nocode/variables/set" -Body @{ variable = "tmp_bool"; value = $false }
Invoke-ApiTest -Name "Restore tmp_float = 25.0" -Method POST -Path "/api/nocode/variables/set" -Body @{ variable = "tmp_float"; value = 25.0 }

# 5. Testing API
Invoke-ApiTest -Name "Mock tmp_float = 99.9" -Method POST -Path "/api/testing/mock" -Body @{ key = "tmp_float"; value = "99.9" }
Invoke-VariableAssertion -Name "Variables after mock" -Check {
    param($vars)
    $t = $vars | Where-Object { $_.variable -eq "tmp_float" } | Select-Object -First 1
    return ($null -ne $t) -and ($t.isMocked -eq $true) -and ([math]::Abs([double]$t.value - 99.9) -lt 0.001)
}
Invoke-ApiTest -Name "Clear tmp_float mock" -Method POST -Path "/api/testing/mock/clear" -Body @{ key = "tmp_float" }
Invoke-VariableAssertion -Name "Variables after clear" -Check {
    param($vars)
    $t = $vars | Where-Object { $_.variable -eq "tmp_float" } | Select-Object -First 1
    return ($null -ne $t) -and ($t.isMocked -eq $false) -and ([math]::Abs([double]$t.value - 25.0) -lt 0.001)
}

Invoke-ApiTest -Name "Override payload mode (read)" -Method GET -Path "/api/testing/overrided-payload/mode"
Invoke-ApiTest -Name "Override payload mode on" -Method POST -Path "/api/testing/overrided-payload/mode" -Body @{ mode = $true }
Invoke-ApiTest -Name "Override payload mode off" -Method POST -Path "/api/testing/overrided-payload/mode" -Body @{ mode = $false }
Invoke-ApiTest -Name "Override payload file (read)" -Method GET -Path "/api/testing/overrided-payload" -ExpectedStatus @(200, 404)
Invoke-ApiTest -Name "Override payload file (write)" -Method POST -Path "/api/testing/overrided-payload" -Body @{ tmp_float = 12.3 }
Invoke-ApiTest -Name "Override payload file (read after write)" -Method GET -Path "/api/testing/overrided-payload"

# Временные объекты больше не нужны
Invoke-ApiTest -Name "Delete temp float (smoke)" -Method POST -Path "/api/nocode/objects/delete" -Body @{ id = "tmp_float" }
Invoke-ApiTest -Name "Delete temp bool (smoke)" -Method POST -Path "/api/nocode/objects/delete" -Body @{ id = "tmp_bool" }

# 6. Transport (expected 503 when no integration server is configured)
Invoke-ApiTest -Name "Transport send" -Method POST -Path "/api/transport/send" -Body @{ transport = "http" } -ExpectedStatus @(200, 503)

# 7. Unknown route
Invoke-ApiTest -Name "Unknown API route" -Method GET -Path "/api/does-not-exist" -ExpectedStatus @(404)

# 8. Валидация имён объектов (только латиница)
Invoke-ApiTest -Name "Cleanup tmp_cyr (pre)" -Method POST -Path "/api/nocode/objects/delete" `
    -ExpectedStatus @(200, 404) -Body @{ id = "tmp_cyr" }
Invoke-ApiTest -Name "Cleanup tmp_lat (pre)" -Method POST -Path "/api/nocode/objects/delete" `
    -ExpectedStatus @(200, 404) -Body @{ id = "tmp_lat" }
Invoke-ApiTest -Name "Add object: cyrillic name rejected" -Method POST `
    -Path "/api/nocode/objects/add" -ExpectedStatus @(400) `
    -RawBody '{"id":"tmp_cyr","name":"\u0422\u0435\u043c\u043f\u0435\u0440\u0430\u0442\u0443\u0440\u0430","type":"var_float","variable":"tmp_cyr","enabled":true,"config":{"initial":0,"unit":"C","description":"negative test"}}'
Invoke-ApiTest -Name "Add object: latin name accepted" -Method POST `
    -Path "/api/nocode/objects/add" -ExpectedStatus @(200) -Body @{
        id = "tmp_lat"; name = "Test Temp"; type = "var_float";
        variable = "tmp_lat"; enabled = $true;
        config = @{ initial = 0; unit = "C"; description = "positive test" }
    }
Invoke-ApiTest -Name "Delete temp object" -Method POST `
    -Path "/api/nocode/objects/delete" -ExpectedStatus @(200) -Body @{ id = "tmp_lat" }

# 9. Web interface assets
Invoke-ApiTest -Name "Web UI index" -Method GET -Path "/" -ExpectedStatus @(200)
Invoke-ApiTest -Name "Web UI style" -Method GET -Path "/style.css" -ExpectedStatus @(200)

Write-Log ""
Write-Log "Finished: $(Get-Date -Format 'yyyy-MM-dd HH:mm:ss')"
Write-Log "Summary: PASS=$script:Pass FAIL=$script:Fail"
$script:Lines | Set-Content -Path $OutputFile -Encoding UTF8
Write-Host "Log saved to: $(Resolve-Path $OutputFile)"

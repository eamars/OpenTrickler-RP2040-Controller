# Puts ESP-IDF on the path for an ESP32 board's build and tools (ADR-007): the version toolchain.env names (ESP_IDF).
# Dot-source it, as configure_env.ps1:  . .\configure_idf.ps1  (or -ToolsPath <ESP-IDF's tools folder>)
#
# ESP-IDF is installed by Espressif's own installer (EIM), which puts its tools in one folder (IDF_TOOLS_PATH: python_env,
# the compilers) and its frameworks beside them. That folder is looked for in turn: -ToolsPath, IDF_TOOLS_PATH,
# ESP-IDF's default (%USERPROFILE%\.espressif) and EIM's (C:\Espressif\tools). The framework is the one of that
# version its installer recorded (idf-env.json), or IDF_PATH if it is that version. Nothing found: it stops and says
# what it looked for.

param([string]$ToolsPath = "")

$V = @{}
foreach ($line in Get-Content (Join-Path $PSScriptRoot 'toolchain.env')) {
    if ($line -match '^([A-Z_]+)=(.+)$') { $V[$Matches[1]] = $Matches[2].Trim() }
}
$Want = $V.ESP_IDF -replace '^v', ''    # 6.1
if ($Want -notmatch '^\d+\.\d+(\.\d+)?$') { throw "toolchain.env's ESP_IDF is not a version: $($V.ESP_IDF)" }
$WantFull = if ($Want -match '^\d+\.\d+$') { "$Want.0" } else { $Want }

# The version a framework folder says it is (tools/cmake/version.cmake)
function Get-IdfVersion($Path) {
    $file = Join-Path $Path 'tools\cmake\version.cmake'
    if (-not (Test-Path $file)) { return $null }
    $text = Get-Content $file -Raw
    $parts = foreach ($n in 'MAJOR', 'MINOR', 'PATCH') { if ($text -match "IDF_VERSION_$n (\d+)") { $Matches[1] } }
    return ($parts -join '.')
}

$Tried = @()
$Tools = $null
$Framework = $null
foreach ($root in @($ToolsPath, $env:IDF_TOOLS_PATH, "$env:USERPROFILE\.espressif", 'C:\Espressif\tools')) {
    if (-not $root) { continue }
    $Tried += $root
    if (-not (Test-Path (Join-Path $root 'python_env'))) { continue }
    $paths = @()
    if ($env:IDF_PATH) { $paths += $env:IDF_PATH }
    $record = Join-Path $root 'idf-env.json'
    if (Test-Path $record) {
        $installed = (Get-Content $record -Raw | ConvertFrom-Json).idfInstalled
        foreach ($entry in $installed.PSObject.Properties) { $paths += $entry.Value.path }
    }
    $paths += Get-ChildItem (Join-Path (Split-Path $root) 'frameworks') -Directory -ErrorAction SilentlyContinue |
              ForEach-Object { $_.FullName }
    foreach ($path in $paths) {
        if ((Get-IdfVersion $path) -eq $WantFull) { $Tools = $root; $Framework = $path; break }
    }
    if ($Framework) { break }
}
if (-not $Framework) {
    throw "No ESP-IDF $($V.ESP_IDF) found (looked in: $($Tried -join ', ')). Install it with Espressif's installer, " +
          "then give its tools folder: . .\configure_idf.ps1 -ToolsPath <folder>"
}

# Its Python environment, the one its installer made for this version (export.ps1 names it by the Python it finds on
# the path, which may be another)
$MajorMinor = ($WantFull -split '\.')[0..1] -join '.'
$PythonEnv = Get-ChildItem (Join-Path $Tools 'python_env') -Directory -Filter "idf$($MajorMinor)_py*_env" |
             Select-Object -First 1
if (-not $PythonEnv) { throw "ESP-IDF $Want's Python environment is not in $Tools\python_env: run its installer again" }

$env:IDF_TOOLS_PATH = $Tools
$env:IDF_PATH = $Framework
$env:IDF_PYTHON_ENV_PATH = $PythonEnv.FullName
. (Join-Path $Framework 'export.ps1') *> $null
if (-not (Get-Command idf.py -ErrorAction SilentlyContinue)) { throw "ESP-IDF's export.ps1 did not put idf.py on the path" }
Write-Host "ESP-IDF $WantFull from $Framework"

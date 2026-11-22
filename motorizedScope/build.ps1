param(
    [string]$Board = 'esp32:esp32:esp32',
    [string]$BuildPath = (Join-Path $env:TEMP 'motorizedScope-canon-build'),
    [string]$ArduinoCli = 'arduino-cli',
    [string]$ConfigFile = ''
)

$ErrorActionPreference = 'Stop'
if (-not (Get-Command $ArduinoCli -ErrorAction SilentlyContinue)) {
    $bundledCli = Join-Path $env:LOCALAPPDATA 'Programs\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe'
    if (-not (Test-Path -LiteralPath $bundledCli)) {
        throw 'Arduino CLI not found. Pass -ArduinoCli with the full path to arduino-cli.exe.'
    }
    $ArduinoCli = $bundledCli
}
if (-not $ConfigFile) {
    $ideConfig = Join-Path $env:USERPROFILE '.arduinoIDE\arduino-cli.yaml'
    if (Test-Path -LiteralPath $ideConfig) { $ConfigFile = $ideConfig }
}

$cliArgs = @('compile', '--fqbn', $Board, '--warnings', 'default', '--build-path', $BuildPath)
if ($ConfigFile) { $cliArgs += @('--config-file', $ConfigFile) }
$cliArgs += $PSScriptRoot
& $ArduinoCli @cliArgs
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
Write-Host "Build artifacts: $BuildPath"

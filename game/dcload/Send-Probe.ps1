# Run from a workstation on the Dreamcast LAN.
param(
    [Parameter(Mandatory=$true)][ipaddress]$Dreamcast,
    [string]$DreamSDK = $env:DREAMSDK
)
$ErrorActionPreference = 'Stop'
if ($Dreamcast.AddressFamily -ne [Net.Sockets.AddressFamily]::InterNetwork) {
    throw 'Enter the Dreamcast IPv4 address shown on the TV.'
}
$probe = Join-Path $PSScriptRoot 'probe.bin'
$sha = [Security.Cryptography.SHA256]::Create()
try {
    $hash = [BitConverter]::ToString($sha.ComputeHash([IO.File]::ReadAllBytes($probe))).Replace('-', '').ToLowerInvariant()
} finally {
    $sha.Dispose()
}
if ($hash -ne 'f51ee1d432648a046239c9b59ff249ca9ffa99605ba97d68e6adef4bb12e48d9') {
    throw 'Probe does not match this hardware test kit.'
}
$originalPath = $env:Path
try {
    if ($DreamSDK) {
        $env:Path = "$DreamSDK\opt\toolchains\dc\bin;$DreamSDK\usr\bin;$DreamSDK\mingw64\bin;$env:Path"
    }
    $tool = Get-Command dc-tool-ip.exe -CommandType Application -ErrorAction SilentlyContinue
    if (!$tool) { throw 'Supply -DreamSDK with your DreamSDK installation directory.' }
    & $tool.Source -t $Dreamcast.IPAddressToString -n -x $probe
    if ($LASTEXITCODE -ne 0) { throw "dc-tool-ip exited with $LASTEXITCODE" }
    Write-Host 'Check the TV for PASS - HOMEBREW RUNNING.'
} finally {
    $env:Path = $originalPath
}

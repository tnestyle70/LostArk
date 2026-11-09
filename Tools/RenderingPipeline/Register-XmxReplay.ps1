[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Generator,
    [string]$ModelSample,
    [string]$Python = 'python'
)

$ErrorActionPreference = 'Stop'
$generatorExe = (Resolve-Path -LiteralPath $Generator).Path
$sample = if ($ModelSample) { (Resolve-Path -LiteralPath $ModelSample).Path } else { '' }
$runner = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot 'replay_temporal_pair.py')).Path
$interpreter = (& $Python -c 'import sys, cv2, numpy, PIL; print(sys.executable)' | Select-Object -Last 1)
if ($LASTEXITCODE -ne 0 -or -not (Test-Path -LiteralPath $interpreter -PathType Leaf)) {
    throw 'The Python interpreter needs numpy, opencv-python and Pillow.'
}
if ($sample) { foreach ($file in 'dimensions.txt','0.rgba','1.rgba','0.r32','1.r32','0.rg16','1.rg16','0.projection','1.projection') {
    if (-not (Test-Path -LiteralPath (Join-Path $sample $file) -PathType Leaf)) { throw "Missing model input: $file" }
} }
$target = Join-Path $env:LOCALAPPDATA 'LostArk/Graphics/XmxReplay'
[IO.Directory]::CreateDirectory($target) | Out-Null
$provider = Split-Path -Parent $generatorExe
$manifest = Get-Content -LiteralPath (Join-Path $provider 'provider.json') -Raw | ConvertFrom-Json
$liveBridge = ''
$liveSha = ''
if ($manifest.'LostArkLiveXmx.dll') {
    $liveBridge = Join-Path $provider 'LostArkLiveXmx.dll'
    $liveSha = (Get-FileHash -LiteralPath $liveBridge).Hash.ToLowerInvariant()
    if ($liveSha -ne $manifest.'LostArkLiveXmx.dll') { throw 'Live XMX provider hash mismatch.' }
}
$file = Join-Path $target 'settings.ini'
$stage = "$file.$([Guid]::NewGuid().ToString('N')).new"
try {
    [IO.File]::WriteAllText($stage, "[Replay]`r`nPython=$interpreter`r`nScript=$runner`r`nGenerator=$generatorExe`r`nSample=$sample`r`nLiveBridge=$liveBridge`r`nLiveBridgeSha256=$liveSha`r`n", [Text.Encoding]::Unicode)
    if (Test-Path -LiteralPath $file) { [IO.File]::Replace($stage, $file, [System.Management.Automation.Language.NullString]::Value) }
    else { [IO.File]::Move($stage, $file) }
} finally { [IO.File]::Delete($stage) }
Write-Output "Registered offline replay provider at $file"

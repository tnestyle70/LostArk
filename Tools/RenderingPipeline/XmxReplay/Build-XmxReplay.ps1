[CmdletBinding()]
param(
    [Parameter(Mandatory, ParameterSetName='Directory')][string]$SourceRoot,
    [Parameter(Mandatory, ParameterSetName='Archive')][string]$SourceArchive,
    [Parameter(Mandatory)][string]$Addon,
    [Parameter(Mandatory)][string]$IntelDirectory,
    [Parameter(Mandatory)][string]$OutputDirectory,
    [string]$Python = 'python'
)
$ErrorActionPreference = 'Stop'
$addonFile = (Resolve-Path -LiteralPath $Addon).Path
$intel = (Resolve-Path -LiteralPath $IntelDirectory).Path
$destination = [IO.Path]::GetFullPath($OutputDirectory)
if (Test-Path -LiteralPath $destination) { throw 'Use a new output directory.' }
$pins = [ordered]@{
    'renodx-mfgunlock.addon64'='05e83998d98b5fcc888aab6036a3ed37cc077857eb86b6544781921a959cea3a'
    'libxess_fg.dll'='ec5e0c65e075570c6ede72618bb666d0be0c2e10b2ea9762c0fe8cb8e375ab27'
    'libxell.dll'='d2030dcd694fda8f2ec7e044b13e6db8f0b56d4ba9113a5efad334e3f3ded8c7'
}
$stage = "$destination.partial-$([guid]::NewGuid().ToString('N'))"
[IO.Directory]::CreateDirectory($stage) | Out-Null
if ($PSCmdlet.ParameterSetName -eq 'Archive') {
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $archiveRoot = Join-Path $stage 'source'
    $archive = [IO.Compression.ZipFile]::OpenRead((Resolve-Path -LiteralPath $SourceArchive).Path)
    try {
        $target = 'src/addons/mfgunlock/xmx_generator.hpp'
        $matches = @($archive.Entries | Where-Object { $_.FullName.EndsWith($target, [StringComparison]::Ordinal) })
        if ($matches.Count -ne 1) { throw 'Cannot identify the release root in this ZIP.' }
        $prefix = $matches[0].FullName.Substring(0, $matches[0].FullName.Length - $target.Length)
        $manifest = Get-Content (Join-Path $PSScriptRoot 'source-sha256.json') -Raw | ConvertFrom-Json
        $sourceFiles = @($manifest.PSObject.Properties.Name) +
            @('xemfg/vendor/LICENSE.dashdogy.txt','xemfg/vendor/XEFG-PROGRAMS-NOTICE.txt')
        $files = @($sourceFiles | ForEach-Object { "src/addons/mfgunlock/$_" })
        $files += @($archive.Entries | Where-Object {
            $_.FullName.StartsWith($prefix) -and $_.FullName.Substring($prefix.Length) -match '^LICENSE[.a-zA-Z0-9_-]*$'
        } | ForEach-Object { $_.FullName.Substring($prefix.Length) })
        foreach ($relative in $files) {
            $entry = $archive.GetEntry("$prefix$relative")
            if (-not $entry) { throw "Release archive missing $relative" }
            $dst = Join-Path $archiveRoot $relative
            [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($dst)) | Out-Null
            [IO.Compression.ZipFileExtensions]::ExtractToFile($entry, $dst)
        }
    } finally { $archive.Dispose() }
    $source = $archiveRoot
} else {
    $source = (Resolve-Path -LiteralPath $SourceRoot).Path
}
foreach ($name in $pins.Keys) {
    $origin = if ($name -eq 'renodx-mfgunlock.addon64') { $addonFile } else { Join-Path $intel $name }
    $file = Join-Path $stage $name
    [IO.File]::Copy($origin, $file)
    if ((Get-FileHash -LiteralPath $file).Hash -ne $pins[$name]) { throw "Release SHA-256 mismatch: $name" }
}
# 독립 연구 폴더에만 runtime 파일·라이선스와 자체 실행 파일을 둔다. Client나 원본 게임의 배포 경로를 사용하지 않는다.
Get-ChildItem -LiteralPath $intel -File | Where-Object Name -Match '(?i)license|third.party' |
    ForEach-Object { Copy-Item -LiteralPath $_.FullName -Destination $stage }
$src = Join-Path $source 'src/addons/mfgunlock'
$vendor = Join-Path $src 'xemfg/vendor'
Copy-Item -LiteralPath (Join-Path $vendor 'LICENSE.dashdogy.txt') -Destination $stage
Copy-Item -LiteralPath (Join-Path $vendor 'XEFG-PROGRAMS-NOTICE.txt') -Destination $stage
Get-ChildItem -LiteralPath $source -File | Where-Object Name -Match '^LICENSE' |
    ForEach-Object { Copy-Item -LiteralPath $_.FullName -Destination $stage }
$work = Join-Path $stage 'build'
& $Python (Join-Path $PSScriptRoot 'prepare_resources.py') --addon (Join-Path $stage 'renodx-mfgunlock.addon64') --vendor $vendor --output $work
if ($LASTEXITCODE) { throw 'Could not verify embedded program table.' }
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
$vs = (& $vswhere -latest -prerelease -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath | Select-Object -First 1)
if (-not $vs) { throw 'Visual Studio x64 C++ tools are required.' }
Import-Module (Join-Path $vs 'Common7/Tools/Microsoft.VisualStudio.DevShell.dll')
Enter-VsDevShell -VsInstallPath $vs -SkipAutomaticLocation -DevCmdArguments '-arch=x64 -host_arch=x64' | Out-Null
Push-Location -LiteralPath $work
try {
    & cl.exe /nologo /EHsc /O2 /std:c++20 /MD /utf-8 /DNOMINMAX /DUNICODE /D_UNICODE "/I$work" "/I$src" "/I$vendor" (Join-Path $PSScriptRoot 'XmxReplayHost.cpp') (Join-Path $vendor 'runtime_payload.cpp') (Join-Path $vendor 'host_unlock.cpp') "/Fe:$stage/XmxReplayHost.exe" /link bcrypt.lib user32.lib d3d12.lib dxgi.lib psapi.lib
    if ($LASTEXITCODE) { throw 'External generator compilation failed.' }
    & cl.exe /nologo /EHsc /O2 /std:c++20 /MD /LD /utf-8 /DNOMINMAX /DUNICODE /D_UNICODE "/I$work" "/I$src" "/I$vendor" (Join-Path $PSScriptRoot 'LiveXmxBridge.cpp') runtime_payload.obj host_unlock.obj /link "/OUT:$stage/LostArkLiveXmx.dll" bcrypt.lib user32.lib d3d12.lib dxgi.lib psapi.lib
    if ($LASTEXITCODE) { throw 'Live XMX provider compilation failed.' }
} finally { Pop-Location }
$pins['LostArkLiveXmx.dll'] = (Get-FileHash -LiteralPath (Join-Path $stage 'LostArkLiveXmx.dll')).Hash.ToLowerInvariant()
$pins['XmxReplayHost.exe'] = (Get-FileHash -LiteralPath (Join-Path $stage 'XmxReplayHost.exe')).Hash.ToLowerInvariant()
[IO.File]::WriteAllText((Join-Path $stage 'provider.json'), ($pins | ConvertTo-Json), [Text.UTF8Encoding]::new($false))
[IO.Directory]::Move($stage, $destination)
Write-Output "Built $destination/XmxReplayHost.exe"

[CmdletBinding()]
param([Parameter(Mandatory)][string]$SdkRoot, [Parameter(Mandatory)][string]$OutputDirectory)
$ErrorActionPreference = 'Stop'
$sdk = (Resolve-Path -LiteralPath $SdkRoot).Path
$feature = Join-Path $sdk 'lib/Windows_x86_64/rel/nvngx_dlss.dll'
$library = Join-Path $sdk 'lib/Windows_x86_64/x64/nvsdk_ngx_d.lib'
$signer = Get-AuthenticodeSignature -LiteralPath $feature
if ($signer.Status -ne 'Valid' -or $signer.SignerCertificate.Subject -notmatch '(?:^|, )CN=NVIDIA Corporation(?:,|$)') {
    throw 'The SDK must contain a valid NVIDIA-signed nvngx_dlss.dll.'
}
$target = [IO.Path]::GetFullPath($OutputDirectory)
if (Test-Path -LiteralPath $target) { throw 'Choose a new output directory.' }
$stage = "$target.partial-$([guid]::NewGuid().ToString('N'))"
[IO.Directory]::CreateDirectory($stage) | Out-Null
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
$vs = & $vswhere -latest -prerelease -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath | Select-Object -First 1
if (!$vs) { throw 'Visual Studio x64 C++ tools are required.' }
Import-Module (Join-Path $vs 'Common7/Tools/Microsoft.VisualStudio.DevShell.dll')
Enter-VsDevShell -VsInstallPath $vs -SkipAutomaticLocation -DevCmdArguments '-arch=x64 -host_arch=x64' | Out-Null
Push-Location -LiteralPath $stage
try {
    & cl.exe /nologo /EHsc /O2 /MD /std:c++20 /utf-8 /DNOMINMAX "/I$(Join-Path $sdk 'include')" (Join-Path $PSScriptRoot 'NgxCaptureReplay.cpp') /link /OUT:NgxCaptureReplay.exe $library d3d12.lib dxgi.lib advapi32.lib wintrust.lib crypt32.lib shell32.lib shlwapi.lib version.lib ole32.lib user32.lib
    if ($LASTEXITCODE -ne 0) { throw 'NGX capture replay compilation failed.' }
    $meta = [ordered]@{
        featureDirectory = (Split-Path $feature -Parent)
        featureSha256 = (Get-FileHash -LiteralPath $feature).Hash.ToLowerInvariant()
        executableSha256 = (Get-FileHash -LiteralPath 'NgxCaptureReplay.exe').Hash.ToLowerInvariant()
    }
    [IO.File]::WriteAllText((Join-Path $stage 'provider.json'), ($meta | ConvertTo-Json), [Text.UTF8Encoding]::new($false))
    [IO.File]::Delete((Join-Path $stage 'NgxCaptureReplay.obj'))
} finally { Pop-Location }
[IO.Directory]::Move($stage, $target)
Write-Output "Built $target/NgxCaptureReplay.exe"

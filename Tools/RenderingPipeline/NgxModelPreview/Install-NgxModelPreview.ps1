[CmdletBinding()]
param([Parameter(Mandatory)][string]$SdkRoot)

$ErrorActionPreference = 'Stop'
$sdk = (Resolve-Path -LiteralPath $SdkRoot).Path
$featureDir = Join-Path $sdk 'lib/Windows_x86_64/rel'
$library = Join-Path $sdk 'lib/Windows_x86_64/x64/nvsdk_ngx_d.lib'
$feature = Join-Path $featureDir 'nvngx_dlss.dll'
$signer = Get-AuthenticodeSignature -LiteralPath $feature
if ($signer.Status -ne 'Valid' -or $signer.SignerCertificate.Subject -notmatch '(?:^|, )CN=NVIDIA Corporation(?:,|$)') {
    throw 'A valid NVIDIA-signed nvngx_dlss.dll from the official Windows x64 SDK is required.'
}
if (-not (Test-Path -LiteralPath $library)) { throw "NGX import library missing: $library" }
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
$vs = (& $vswhere -latest -prerelease -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath | Select-Object -First 1)
if (-not $vs) { throw 'Visual Studio x64 C++ tools are required.' }
Import-Module (Join-Path $vs 'Common7/Tools/Microsoft.VisualStudio.DevShell.dll')
Enter-VsDevShell -VsInstallPath $vs -SkipAutomaticLocation -DevCmdArguments '-arch=x64 -host_arch=x64' | Out-Null
$install = Join-Path $env:LOCALAPPDATA 'LostArk/Graphics/NgxPreview'
$work = Join-Path ([System.IO.Path]::GetTempPath()) ('LostArkNgxPreview_' + [Guid]::NewGuid().ToString('N'))
[IO.Directory]::CreateDirectory($work) | Out-Null
[IO.Directory]::CreateDirectory($install) | Out-Null
Push-Location -LiteralPath $work
try {
    & cl.exe /nologo /EHsc /O2 /MD /std:c++20 /utf-8 /DNOMINMAX /LD "/I$(Join-Path $sdk 'include')" (Join-Path $PSScriptRoot 'NgxModelPreview.cpp') /link /OUT:LostArkNgxPreview.dll /IMPLIB:LostArkNgxPreview.lib $library d3d11.lib d3dcompiler.lib dxgi.lib advapi32.lib wintrust.lib crypt32.lib shell32.lib shlwapi.lib version.lib ole32.lib user32.lib
    if ($LASTEXITCODE) { throw "NGX preview build failed ($LASTEXITCODE)" }
    [IO.File]::WriteAllText((Join-Path $work 'settings.ini'), "[SDK]`r`nFeatureDirectory=$featureDir`r`n", [Text.Encoding]::Unicode)
    foreach ($name in 'settings.ini', 'LostArkNgxPreview.dll') {
        $target = Join-Path $install $name
        $stage = "$target.$([Guid]::NewGuid().ToString('N')).new"
        [IO.File]::Copy((Join-Path $work $name), $stage)
        try {
            if (Test-Path -LiteralPath $target) { [IO.File]::Replace($stage, $target, [System.Management.Automation.Language.NullString]::Value) }
            else { [IO.File]::Move($stage, $target) }
        } finally { [IO.File]::Delete($stage) }
    }
    Write-Output "Installed optional static-mesh preview: $install"
} finally {
    Pop-Location
    # cl이 이 실행에서 만든 파일만 정리한다.
    foreach ($name in 'LostArkNgxPreview.dll','LostArkNgxPreview.lib','LostArkNgxPreview.exp','NgxModelPreview.obj','settings.ini') {
        [IO.File]::Delete((Join-Path $work $name))
    }
    if ((Get-ChildItem -LiteralPath $work -Force | Measure-Object).Count -eq 0) { [IO.Directory]::Delete($work) }
}

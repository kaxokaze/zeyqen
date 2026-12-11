# Dot-source this into a PowerShell session to expose MSVC and the Windows SDK:
#   . .\tools\scripts\msvc-env.ps1
# It imports the environment produced by vcvars64.bat from the newest
# Visual Studio / Build Tools installation found by vswhere.

$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if (-not (Test-Path $vswhere)) { throw 'vswhere.exe not found; is Visual Studio or Build Tools installed?' }
$install = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $install) { throw 'no Visual Studio installation with the C++ toolset found' }
$vcvars = Join-Path $install 'VC\Auxiliary\Build\vcvars64.bat'
if (-not (Test-Path $vcvars)) { throw "vcvars64.bat not found at $vcvars" }

$lines = & cmd /c "`"$vcvars`" >nul && set"
foreach ($line in $lines) {
    if ($line -match '^([^=]+)=(.*)$') {
        Set-Item -Path "env:$($matches[1])" -Value $matches[2]
    }
}
Write-Host "MSVC environment loaded from $install"

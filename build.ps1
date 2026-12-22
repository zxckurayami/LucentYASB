#Requires -Version 5.1
$ErrorActionPreference = 'Stop'
$finder = Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) 'Microsoft Visual Studio\Installer\vswhere.exe'
if (!(Test-Path -LiteralPath $finder)) { throw 'Visual Studio Build Tools with MSVC and a Windows SDK are required.' }
$vs = & $finder -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (!$vs) { throw 'Install the Visual C++ x64 build tools.' }
Import-Module (Join-Path $vs 'Common7\Tools\Microsoft.VisualStudio.DevShell.dll')
Enter-VsDevShell -VsInstallPath $vs -SkipAutomaticLocation -DevCmdArguments '-arch=x64 -host_arch=x64' | Out-Null
Push-Location -LiteralPath $PSScriptRoot
try {
    $null = New-Item -ItemType Directory -Path bin,build -Force
    & rc.exe /nologo /fo build\LucentYASB.res src\LucentYASB.rc
    if ($LASTEXITCODE) { throw 'Resource compilation failed.' }
    & cl.exe /nologo /std:c++20 /utf-8 /O2 /MT /W4 /EHsc /guard:cf /D_WIN32_WINNT=0x0A00 /DWINRT_NO_SOURCE_LOCATION /Fo:build\DesktopGlass.obj /Fe:bin\YasbDesktopGlass.exe src\DesktopGlass.cpp build\LucentYASB.res /link /SUBSYSTEM:WINDOWS /DYNAMICBASE /NXCOMPAT /Brepro user32.lib gdi32.lib dwmapi.lib
    if ($LASTEXITCODE) { throw 'Desktop Glass compilation failed.' }
    Get-FileHash -Algorithm SHA256 -LiteralPath bin\YasbDesktopGlass.exe
} finally { Pop-Location }

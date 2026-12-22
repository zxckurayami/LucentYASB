#Requires -Version 5.1
[CmdletBinding(SupportsShouldProcess)]
param(
    [ValidateSet('ru', 'en')]
    [string]$Language = $(if ([Globalization.CultureInfo]::CurrentUICulture.TwoLetterISOLanguageName -eq 'ru') { 'ru' } else { 'en' })
)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'Setup.Common.ps1')
if ($PSCmdlet.ShouldProcess("$env:USERPROFILE\.config\yasb", 'Restore the configuration saved before LucentYASB')) {
    Invoke-LucentSetup -Language $Language -Restore
}

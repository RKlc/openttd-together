# Checks install.ps1 against Windows PowerShell 5.1 with Microsoft's PSScriptAnalyzer: its syntax, and every command and
# type it uses, against the list taken from a real Windows with 5.1. Runs in PowerShell 7 on Linux.
param([string]$Script = '/opt/px/package/in/install.ps1')
if (-not (Get-Module -ListAvailable PSScriptAnalyzer)) { Set-PSRepository PSGallery -InstallationPolicy Trusted; Install-Module PSScriptAnalyzer -Scope CurrentUser -Force }
Import-Module PSScriptAnalyzer
$windows = 'win-48_x64_10.0.17763.0_5.1.17763.316_x64_4.0.30319.42000_framework'
$rules = @{ Rules = @{
    PSUseCompatibleSyntax   = @{ Enable = $true; TargetVersions = @('5.1') }
    PSUseCompatibleCommands = @{ Enable = $true; TargetProfiles = @($windows) }
    PSUseCompatibleTypes    = @{ Enable = $true; TargetProfiles = @($windows) } } }
'version ' + (Get-Module PSScriptAnalyzer).Version
$found = @(Invoke-ScriptAnalyzer -Path $Script -Settings $rules)
$compat = @($found | Where-Object RuleName -like 'PSUseCompatible*'); "$($compat.Count) things that 5.1 does not have"
$compat | ForEach-Object { '  line {0}: {1}' -f $_.Line, $_.Message }
# the check itself must work: this line uses three things that 5.1 lacks
$bad = Join-Path ([IO.Path]::GetTempPath()) 'bad.ps1'; Set-Content $bad '$a = $null ?? 1; Get-Error; [System.Text.Json.JsonSerializer]::Serialize(1)'
"control: finds $(@(Invoke-ScriptAnalyzer -Path $bad -Settings $rules | Where-Object RuleName -like 'PSUseCompatible*').Count) in a line made of such things"
@(Invoke-ScriptAnalyzer -Path $Script -Severity Error, Warning) | ForEach-Object { '  note, line {0}: {1}: {2}' -f $_.Line, $_.RuleName, $_.Message } | Select-Object -First 12

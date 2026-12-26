# Builds the editor target and runs every Hollowlight automation test headless; prints a summary.
param([switch]$NoBuild)
$ErrorActionPreference = 'Stop'
$engine = if ($env:UE_ROOT) { $env:UE_ROOT } else { 'C:\Program Files\Epic Games\UE_5.8' }
$root = Resolve-Path "$PSScriptRoot\..\.."
$project = Join-Path $root 'Hollowlight.uproject'
if (-not $NoBuild) {
    & "$engine\Engine\Build\BatchFiles\Build.bat" HollowlightEditor Win64 Development -project="$project" -waitmutex | Out-Host
    if ($LASTEXITCODE -ne 0) { throw 'build failed' }
}
# Three independent editors, each with its own log. The slow groups are named; everything else found in the
# sources goes in the last one, so a new test can never be left out.
$all = Select-String -Path (Join-Path $root 'Source\Hollowlight\Private\Tests\*.cpp') -Pattern 'IMPLEMENT_SIMPLE_AUTOMATION_TEST\(\w+,\s*"([^"]+)"' |
    ForEach-Object { $_.Matches[0].Groups[1].Value } | Sort-Object -Unique
$groups = @(
    @($all | Where-Object { $_ -like 'Hollowlight.Levels.*' }),
    @($all | Where-Object { $_ -like 'Hollowlight.Difficulty.*' -or $_ -like 'Hollowlight.Medals.*' }),
    @($all | Where-Object { $_ -notlike 'Hollowlight.Levels.*' -and $_ -notlike 'Hollowlight.Difficulty.*' -and $_ -notlike 'Hollowlight.Medals.*' }))
$logs = @(); $procs = @()
for ($i = 0; $i -lt $groups.Count; $i++) {
    if ($groups[$i].Count -eq 0) { continue }
    $log = Join-Path $root "Saved\Logs\Tests$i.log"
    if (Test-Path $log) { Remove-Item $log }
    $logs += $log
    $procs += Start-Process "$engine\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" -PassThru -WindowStyle Hidden -ArgumentList `
        "`"$project`" -nullrhi -unattended -nosplash -nopause `"-abslog=$log`" -ExecCmds=`"Automation RunTests $($groups[$i] -join '+'); Quit`" -TestExit=`"Automation Test Queue Empty`""
}
$procs | Wait-Process
$seen = @(); $fail = 0
foreach ($r in Select-String -Path $logs -Pattern 'Test Completed\. Result=\{(\w+)\} Name=\{(\w+)\} Path=\{([^}]+)\}') {
    $ok = $r.Matches[0].Groups[1].Value -eq 'Success'
    if (-not $ok) { $fail++ }
    $seen += $r.Matches[0].Groups[3].Value
    '{0}  {1}' -f ($(if ($ok) { 'PASS' } else { 'FAIL' })), $r.Matches[0].Groups[3].Value
}
Select-String -Path $logs -Pattern 'LogAutomationController: Error: (?!Test Completed)(.*)' | ForEach-Object { '      ' + $_.Matches[0].Groups[1].Value }
$missing = @($all | Where-Object { $seen -notcontains $_ })
foreach ($m in $missing) { 'MISSING  ' + $m }
"{0} passed, {1} failed, {2} did not report" -f ($seen.Count - $fail), $fail, $missing.Count
exit ($fail + $missing.Count)

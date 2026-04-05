param(
    [Parameter(Mandatory = $false)]
    [string]$BuildDir = (Join-Path $PSScriptRoot "..\\out\\build\\Release")
)

$resolvedBuildDir = (Resolve-Path $BuildDir).Path
$launcherPath = Join-Path $resolvedBuildDir "gcmd.exe"
$mainAppPath = Join-Path $resolvedBuildDir "ASCIITerminal.exe"

if (-not (Test-Path $launcherPath)) {
    throw "Could not find gcmd.exe in '$resolvedBuildDir'. Build the project first."
}

if (-not (Test-Path $mainAppPath)) {
    throw "Could not find ASCIITerminal.exe in '$resolvedBuildDir'. Build the project first."
}

$appPathsKey = "HKCU:\Software\Microsoft\Windows\CurrentVersion\App Paths\gcmd.exe"
New-Item -Path $appPathsKey -Force | Out-Null
Set-ItemProperty -Path $appPathsKey -Name "(default)" -Value $launcherPath
Set-ItemProperty -Path $appPathsKey -Name "Path" -Value $resolvedBuildDir

$programsDir = Join-Path $env:APPDATA "Microsoft\Windows\Start Menu\Programs"
$shortcutPath = Join-Path $programsDir "gcmd.lnk"

$shell = New-Object -ComObject WScript.Shell
$shortcut = $shell.CreateShortcut($shortcutPath)
$shortcut.TargetPath = $launcherPath
$shortcut.WorkingDirectory = $resolvedBuildDir
$shortcut.Description = "Graphics Command Prompt"
$shortcut.IconLocation = $mainAppPath
$shortcut.Save()

Write-Host "Registered gcmd for the current user."
Write-Host "Launcher: $launcherPath"
Write-Host "Shortcut: $shortcutPath"

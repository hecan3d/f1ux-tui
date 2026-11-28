$ErrorActionPreference = "Stop"

Write-Host @"
  ███████╗ ██╗ ██╗   ██╗ ██╗  ██╗
  ██╔════╝███║ ██║   ██║ ╚██╗██╔╝
  █████╗  ╚██║ ██║   ██║  ╚███╔╝ 
  ██╔══╝   ██║ ██║   ██║  ██╔██╗ 
  ██║      ██║ ╚██████╔╝ ██╔╝ ██╗
  ╚═╝      ╚═╝  ╚═════╝  ╚═╝  ╚═╝
        f1ux-tui installer
"@ -ForegroundColor DarkYellow
Write-Host ""

$Repo = "hecan3d/f1ux-tui"
$Asset = "f1ux-tui-windows-x86_64.exe"
$Url = "https://github.com/$Repo/releases/latest/download/$Asset"

$InstallDir = Join-Path $env:LOCALAPPDATA "f1ux-tui"
New-Item -ItemType Directory -Force -Path $InstallDir | Out-Null
$Target = Join-Path $InstallDir "f1ux-tui.exe"

Write-Host "Downloading $Asset from $Url ..."
Invoke-WebRequest -Uri $Url -OutFile $Target -UseBasicParsing

$UserPath = [Environment]::GetEnvironmentVariable("Path", "User")
if (-not $UserPath) { $UserPath = "" }
$Parts = $UserPath -split ";" | Where-Object { $_ -ne "" }
if ($Parts -notcontains $InstallDir) {
    $NewPath = ($Parts + $InstallDir) -join ";"
    [Environment]::SetEnvironmentVariable("Path", $NewPath, "User")
    Write-Host "Added $InstallDir to User PATH."
}
if (($env:Path -split ";") -notcontains $InstallDir) {
    $env:Path = "$env:Path;$InstallDir"
}

Write-Host "Installed to: $Target"
Write-Host "Run: f1ux-tui"

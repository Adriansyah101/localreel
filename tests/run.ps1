# Builds the program from ..\src in a temporary folder and tests it there on made-up files.
# It opens no browser and no window, needs no FFmpeg, and never runs a program from the repository.
#
#   powershell -ExecutionPolicy Bypass -File tests\run.ps1 [-Only REGEX] [-Old FOLDER] [-Keep] [-Parts N]
#
# -Only runs the tests whose name matches. -Old is a folder with the v1.1.1 sources (src and localreel.html) for the
# compatibility tests, for example made with: git worktree add FOLDER v1.1.1. -Keep does not delete the temporary folder.
# -Parts is the number of processes that share the tests. -Part and -Bin are only for those processes.
param([string]$Only = '', [string]$Old = '', [switch]$Keep, [int]$Parts = 4, [int]$Part = -1, [string]$Bin = '')

$ErrorActionPreference = 'Stop'
$script:Only = $Only
$script:Repo = Split-Path $PSScriptRoot -Parent
. "$PSScriptRoot\lib.ps1"

if ($Part -ge 0) {
  $script:Work = (New-Item -ItemType Directory "$Bin\p$Part").FullName
  $script:New = "$Bin\new\localreel.exe"
  $script:Unit = "$Bin\unit\unit.exe"
  $script:OldExe = if ($Old) { "$Bin\old\localreel.exe" } else { '' }
  foreach ($f in 'cases', 'names', 'previews', 'open', 'sub', 'unit') { . "$PSScriptRoot\$f.ps1" }
  exit 0
}

$work = Join-Path ([IO.Path]::GetTempPath()) ('localreel-tests-' + [guid]::NewGuid().ToString('N').Substring(0, 8))
$work = (New-Item -ItemType Directory $work).FullName
$builds = @((Start-TestBuild $script:Repo "$work\new"), (Start-TestBuild $script:Repo "$work\unit" -Unit))
if ($Old) { $builds += Start-TestBuild (Resolve-Path $Old).Path "$work\old" }
foreach ($b in $builds) { [void](Wait-TestBuild $b) }

$running = foreach ($k in 0..($Parts - 1)) {
  $info = New-Object Diagnostics.ProcessStartInfo 'powershell.exe'
  $info.Arguments = "-NoProfile -ExecutionPolicy Bypass -File `"$PSCommandPath`" -Parts $Parts -Part $k -Bin `"$work`" -Old `"$Old`" -Only `"$Only`""
  $info.UseShellExecute = $false; $info.CreateNoWindow = $true; $info.RedirectStandardOutput = $true; $info.RedirectStandardError = $true
  $p = [Diagnostics.Process]::Start($info)
  [pscustomobject]@{ Process = $p; Out = $p.StandardOutput.ReadToEndAsync(); Err = $p.StandardError.ReadToEndAsync() }
}
$count = @{}
$broken = $false
foreach ($r in $running) {
  $r.Process.WaitForExit()
  foreach ($line in $r.Out.Result.TrimEnd() -split "`r?`n") {
    Write-Host $line
    if ($line -cmatch '^(PASS|FAIL|KNOWN BUG|SKIPPED) ') { $count[$Matches[1]]++ }
  }
  if ($r.Process.ExitCode -or $r.Err.Result.Trim()) { $broken = $true; Write-Host "A test process broke off: $($r.Err.Result)" }
}
Write-Host ''
Write-Host (($count.Keys | Sort-Object | ForEach-Object { "$($_): $($count[$_])" }) -join ', ')
if ($count['FAIL'] -or $broken) { exit 1 }
if (-not $Keep) { Remove-Item -LiteralPath $work -Recurse -Force }

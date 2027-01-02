# scan --dry-run, and the previews that FFmpeg makes (here a stand-in, see fake_tool.cs).

# What the folder looks like after the renames of a dry run, done one by one on the list of names.
function Get-NamesAfter([string[]]$Names, [string]$DryRun) {
  $now = New-Object System.Collections.Generic.List[string] (, $Names)
  $count = 0
  foreach ($line in $DryRun -split "`r?`n" | Where-Object { $_ -match '^(.+) -> (.+)$' }) {
    [void]($line -match '^(.+) -> (.+)$')
    $from = $Matches[1].Replace('/', '\'); $to = $Matches[2].Replace('/', '\')
    Assert ($now.Contains($from)) "$from exists at that moment"
    Assert (-not $now.Contains($to)) "$to does not exist at that moment"
    for ($i = 0; $i -lt $now.Count; $i++) {
      if ($now[$i] -ceq $from) { $now[$i] = $to }
      elseif ($from.EndsWith('\') -and $now[$i].StartsWith($from, [StringComparison]::Ordinal)) { $now[$i] = $to + $now[$i].Substring($from.Length) }
    }
    $count++
  }
  [pscustomobject]@{ Names = $now; Count = $count }
}

$unicode = "$([char]0x6620)$([char]0x753B)/$([char]0x4E00) & [1] 'x'.webm"
foreach ($options in '', '--disguise none', "--disguise $all", '--disguise mp4,folders') {
  Test "dry run $options".Trim() {
    param($dir)
    New-Collection $dir ($mixed + $unicode + '_backup_asli/Old.webm' + 'Plain/readme.txt')
    Copy-Item $script:New "$dir\localreel.exe"
    $names = Get-Names $dir
    $before = Get-Snapshot $dir -All
    $out = Invoke-Reel $script:New $dir "scan --dry-run $options".Trim()
    Assert-Same $before (Get-Snapshot $dir -All) 'The folder after the dry run'
    Assert-Same @() @(Get-Noted $dir) 'Notes'
    Assert ($out -notmatch '\[TEST\]') 'no browser'
    $after = Get-NamesAfter $names $out
    [void](Invoke-Reel $script:New $dir "scan $options".Trim())
    Assert-Same ($after.Names | Sort-Object) (Get-Names $dir | Sort-Object) 'The names that the dry run told and the names after the scan'
    if ($options -match 'none') { Assert ($after.Count -eq 0) 'nothing is listed' } else { Assert ($after.Count -gt 0) 'there is a list' }

    # The same again in a folder that was scanned before, with new files and a clash.
    Write-Text "$dir\Series 2\New.webm" 'new'
    Write-Text "$dir\First film.webm" 'same name as a disguised one'
    $names = Get-Names $dir
    $before = Get-Snapshot $dir -All
    $out = Invoke-Reel $script:New $dir "scan --disguise $all --dry-run"
    Assert-Same $before (Get-Snapshot $dir -All) 'The folder after the second dry run'
    $after = Get-NamesAfter $names $out
    [void](Invoke-Reel $script:New $dir "scan --disguise $all")
    Assert-Same ($after.Names | Sort-Object) (Get-Names $dir | Sort-Object) 'The names after the second scan'
  }
}

Test 'dry run uses the saved options and names from the files' {
  param($dir)
  New-Collection $dir $mixed
  [void](Invoke-Reel $script:New $dir 'scan --disguise mp4')
  Remove-Item "$dir\.thumbnails\manifest.json"
  $before = Get-Snapshot $dir -All
  $out = Invoke-Reel $script:New $dir 'scan --dry-run'
  Assert ($out -match 'Disguise options: mp4' -and $out -match 'would rename 0 media files, 0 Artist-main images and 0 folders') 'nothing new'
  Assert-Same $before (Get-Snapshot $dir -All) 'The folder'
}

Test 'dry run stops for unknown names, a running command and wrong options' {
  param($dir)
  New-Collection $dir $mixed
  [void](Invoke-Reel $script:New $dir 'scan')
  $lock = New-Object IO.FileStream "$dir\.thumbnails\sub.lock", 'OpenOrCreate', 'Write', 'None', 8, 'DeleteOnClose'
  try { Assert ((Invoke-Reel $script:New $dir 'scan --dry-run' 1) -match 'Another scan, restore or sub is running') 'the running command is seen' }
  finally { $lock.Close() }
  foreach ($bad in '--disguise', '--disguise x', '--jobs', '--jobs 0', '--jobs 3', '--jobs 1 --jobs 2', '--dry-run --jobs 2', '--dry-run --dry-run', '--other') {
    $before = Get-Snapshot $dir -All
    Assert ((Invoke-Reel $script:New $dir "scan $bad" 1) -match '\[ERROR\]') "scan $bad is refused"
    Assert-Same $before (Get-Snapshot $dir -All) "The folder after scan $bad"
  }
  Remove-Notes $dir
  Remove-Item "$dir\.thumbnails" -Recurse
  $before = Get-Snapshot $dir -All
  Assert ((Invoke-Reel $script:New $dir 'scan --dry-run' 1) -match 'Original names unknown: 5') 'the message about unknown names'
  Assert-Same $before (Get-Snapshot $dir -All) 'The folder'
}

function New-Videos([string]$Dir, [string[]]$Kinds) {
  New-Collection $Dir @(1..$Kinds.Count | ForEach-Object { 'V{0:00}.webm' -f $_ })
  for ($i = 1; $i -le $Kinds.Count; $i++) {
    $f = '{0}\V{1:00}.webm' -f $Dir, $i
    [IO.File]::AppendAllText($f, $Kinds[$i - 1])
    [IO.File]::SetLastWriteTimeUtc($f, ([datetime]'2020-01-01').AddDays($i))
  }
  Copy-FakeTool "$Dir\ffmpeg.exe"
  New-Item -ItemType Directory "$Dir\fake-log" | Out-Null
}

function Get-FakeRuns([string]$Dir) {
  foreach ($f in Get-ChildItem "$Dir\fake-log") { $p = (Read-Text $f.FullName).Split('|'); [pscustomobject]@{ From = [long]$p[0]; To = [long]$p[1]; Kind = $p[2] } }
  Remove-Item "$Dir\fake-log\*"
}

Test 'a video without a preview is tried 3 times' {
  param($dir)
  New-Videos $dir @('', 'BROKEN', 'PARTLY', '', 'BROKEN')
  foreach ($i in 1, 2, 3) {
    $out = Invoke-Reel $script:New $dir 'scan'
    $text = if ($i -lt 3) { 'it will be retried on the next run' } else { 'it failed 3 times and is not tried again' }
    Assert ([regex]::Matches($out, $text).Count -eq 2) "scan $i says: $text"
    Assert ($out -notmatch 'Skipped the previews') "scan $i skips nothing"
  }
  Assert ($out -notmatch 'V03' -and (Get-Page $dir).files.Where({ $_.sprite }).Count -eq 3) 'the other three have a preview'
  [void](Get-FakeRuns $dir)
  $index = Read-Text "$dir\.thumbnails\index.json"
  foreach ($i in 1, 2) {
    $out = Invoke-Reel $script:New $dir 'scan'
    Assert ([regex]::Matches($out, 'Skipped the previews of 2 videos that failed 3 times').Count -eq 1) 'one line with the number'
    Assert ($out -notmatch 'Building') 'no work'
    Assert (@(Get-FakeRuns $dir).Count -eq 0) 'FFmpeg is not started'
  }
  Assert ($index -ceq (Read-Text "$dir\.thumbnails\index.json")) 'index.json is the same'

  $v2 = "$dir\$(Get-Hash16 'V02.webm').bin"
  [IO.File]::SetLastWriteTimeUtc($v2, [datetime]'2021-01-01')
  $out = Invoke-Reel $script:New $dir 'scan'
  Assert ($out -match 'Skipped the previews of 1 videos' -and [regex]::Matches($out, 'retried on the next run').Count -eq 1) 'a changed video is tried again and counted from 1'
  Write-Text $v2 'repaired'
  $out = Invoke-Reel $script:New $dir 'scan'
  Assert ((Get-Page $dir).files.Where({ $_.sprite }).Count -eq 4) 'the repaired video has a preview'
  [IO.File]::SetLastWriteTimeUtc("$dir\ffmpeg.exe", [datetime]'2021-01-01')
  Assert ((Invoke-Reel $script:New $dir 'scan') -match 'retried on the next run') 'another FFmpeg is tried'
  Remove-Item "$dir\$(Get-Hash16 'V05.webm').bin"
  [void](Invoke-Reel $script:New $dir 'scan')
  Assert (-not (Test-Path "$dir\.thumbnails\sprite_failures.json")) 'the record is gone with the last video in it'
}

Test '--jobs 2 makes the same as --jobs 1, two at a time' {
  param($dir)
  $kinds = @('SLOW', 'BROKEN', '', 'SLOW', 'PARTLY', 'SLOW', 'SLOW', '', 'BROKEN SLOW', 'SLOW')
  $result = @{}
  foreach ($jobs in 1, 2) {
    $d = "$dir\Videos$jobs\Same"
    New-Item -ItemType Directory $d | Out-Null
    New-Videos $d $kinds
    # A second copy of one disguised file shares its preview with the first.
    [void](Invoke-Reel $script:New $d "scan --jobs $jobs")
    $runs = @(Get-FakeRuns $d)
    $most = 0
    foreach ($r in $runs) { $most = [Math]::Max($most, @($runs | Where-Object { $_.From -le $r.From -and $_.To -gt $r.From }).Count) }
    Assert ($most -eq $jobs) "with --jobs $jobs at most $jobs FFmpeg at a time, seen: $most"
    New-Item -ItemType Directory "$d\Copy" | Out-Null
    Copy-Item "$d\$(Get-Hash16 'V01.webm').bin" "$d\Copy"
    Remove-Item "$d\.thumbnails\index.json", "$d\.thumbnails\*.dat"
    $out = Invoke-Reel $script:New $d "scan --jobs $jobs"
    $page = Get-Page $d
    $result[$jobs] = @($out, (Read-Text "$d\.thumbnails\index.json"), (Read-Text "$d\.thumbnails\sprite_failures.json"), ($page.files | ConvertTo-Json -Depth 5)) +
      (Get-ChildItem "$d\.thumbnails" -Filter *.dat | ForEach-Object { "$($_.Name) $((Get-FileHash $_.FullName).Hash)" })
    Assert (@($page.files).Count -eq 11 -and @($page.files | Where-Object sprite).Count -eq 9) '9 of 11 videos have a preview'
    Assert (-not (Get-ChildItem "$d\.thumbnails" -Filter *.part)) 'no temporary files are left'
  }
  foreach ($jobs in 1, 2) { $result[$jobs][0] = ($result[$jobs][0] -replace 'Videos[12]', 'Videos') -split "`r?`n" }
  Assert-Same $result[1][0] $result[2][0] 'Output'
  for ($i = 0; $i -lt $result[1][0].Count; $i++) { Assert ($result[1][0][$i] -ceq $result[2][0][$i]) "line $i of the output is in the same place" }
  Assert-Same $result[1][1..99] $result[2][1..99] 'Index, failures, page and previews'
}

Test 'stopping the job also stops both FFmpeg' {
  param($dir)
  New-Videos $dir @('HANG', 'HANG', 'HANG')
  $run = Start-Reel $script:New $dir 'scan --jobs 2'
  $job = Join-Job $run
  $mine = { @(Get-Process ffmpeg -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq "$dir\ffmpeg.exe" }) }
  for ($i = 0; $i -lt 100 -and (& $mine).Count -lt 2; $i++) { Start-Sleep -Milliseconds 100 }
  Assert ((& $mine).Count -eq 2) 'two FFmpeg run'
  Assert ([LocalReel.Native]::TerminateJobObject($job, 1)) 'the job is ended'
  $run.Process.WaitForExit()
  for ($i = 0; $i -lt 50 -and (& $mine).Count; $i++) { Start-Sleep -Milliseconds 100 }
  Assert ((& $mine).Count -eq 0) 'no FFmpeg is left'
}

foreach ($jobs in 1, 2) {
  Test "a stopped scan keeps its finished previews, --jobs $jobs" {
    param($dir)
    New-Videos $dir (@('') * 7 + 'BROKEN' + @('') * 4 + 'HANG' + '')
    $run = Start-Reel $script:New $dir "scan --disguise none --jobs $jobs"
    $job = Join-Job $run
    Wait-Until { @(Get-ChildItem "$dir\.thumbnails" -Filter *.dat -ErrorAction SilentlyContinue).Count -ge 11 } 'The eleven previews before the video that hangs'
    Start-Sleep -Milliseconds 300
    Assert ([LocalReel.Native]::TerminateJobObject($job, 1)) 'the job is ended'
    $run.Process.WaitForExit()
    Assert (((Read-Text "$dir\.thumbnails\index.json" | ConvertFrom-Json).PSObject.Properties | Where-Object { $_.Value.v -eq 4 }).Count -ge 9) 'the record has them'
    Assert ((Read-Text "$dir\.thumbnails\sprite_failures.json") -match '"count": 1') 'the failure is counted'
    $hang = [IO.File]::ReadAllText("$dir\V13.webm").Replace('HANG', '')
    Write-Text "$dir\V13.webm" $hang
    $out = Invoke-Reel $script:New $dir "scan --disguise none --jobs $jobs"
    # V08 is broken, V11 and V12 came after the last save, V13 was running and V14 had not been recorded.
    Assert-Same @('08', '11', '12', '13', '14' | ForEach-Object { Get-Hash16 "V$_.webm" } | Sort-Object) ([regex]::Matches($out, '([0-9a-f]{16}) - Building') | ForEach-Object { $_.Groups[1].Value } | Sort-Object) 'What the next scan makes'
    Assert ((Get-Page $dir).files.Where({ $_.sprite }).Count -eq 13) 'all but the broken one have a preview'
  }
}

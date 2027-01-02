# Files that another program has open, above all the phone server.

foreach ($command in 'scan', 'restore') {
  Test "page that cannot be replaced: $command changes nothing" {
    param($dir)
    New-Collection $dir $mixed
    [void](Invoke-Reel $script:New $dir 'scan --disguise webm')
    Write-Text "$dir\New film.webm" 'new'
    $before = Get-Snapshot $dir -All
    $f = Open-File "$dir\localreel-active.html" 'ReadWrite'
    try { $out = Invoke-Reel $script:New $dir $(if ($command -eq 'scan') { "scan --disguise $all" } else { $command }) 1 } finally { $f.Close() }
    Assert ($out -match "\[ERROR\] localreel-active\.html is open in another program" -and $out -match "then start $command again") 'the message'
    Assert-Same $before (Get-Snapshot $dir -All) 'The folder'
    (Get-Item "$dir\localreel-active.html").IsReadOnly = $true
    try { Assert ((Invoke-Reel $script:New $dir $command 1) -match 'or read-only') 'a read-only page' } finally { (Get-Item "$dir\localreel-active.html").IsReadOnly = $false }
    Assert-Same $before (Get-Snapshot $dir -All) 'The folder with a read-only page'
    [void](Invoke-Reel $script:New $dir $command)
  }
}

Test 'page open in the phone server is replaced, and the phone still gets the old one to its end' {
  param($dir)
  New-Collection $dir $mixed
  [void](Invoke-Reel $script:New $dir 'scan --disguise none')
  $old = Read-Text "$dir\localreel-active.html"
  $f = Open-File "$dir\localreel-active.html" 'ReadWrite, Delete'
  try {
    [void](Invoke-Reel $script:New $dir "scan --disguise $all")
    $reader = New-Object IO.StreamReader $f, ([Text.Encoding]::UTF8)
    Assert ($reader.ReadToEnd() -ceq $old) 'the open page is the old one'
  } finally { $f.Close() }
  foreach ($v in (Get-Page $dir).files) { Assert (Test-Path "$dir\$($v.relPath)") "$($v.relPath) on the new page exists" }
  Assert (-not (Get-ChildItem $dir -Filter *.part)) 'no temporary files are left'
}

Test 'page that gets locked after the check: every renamed file is recorded' {
  param($dir)
  New-Collection $dir $mixed
  foreach ($f in Get-ChildItem $dir -Recurse -Include *.webm, *.mp4, *.mkv) { [IO.File]::AppendAllText($f.FullName, 'SLOW') }
  $before = Get-Snapshot $dir
  [void](Invoke-Reel $script:New $dir 'scan --disguise none')
  Copy-FakeTool "$dir\ffmpeg.exe"
  $page = Read-Text "$dir\localreel-active.html"
  $run = Start-Reel $script:New $dir "scan --disguise $all"
  Wait-Until { Test-Path "$dir\.thumbnails\*.dat" } 'The first preview'
  $f = Open-File "$dir\localreel-active.html" 'ReadWrite'
  try { $out = Wait-Reel $run 1 } finally { $f.Close() }
  Assert ($out -match 'still shows what was there before. The names and subtitles are saved') 'the message'
  Assert ($page -ceq (Read-Text "$dir\localreel-active.html")) 'the page is whole'
  $m = Get-Manifest $dir
  $known = @($m.files.PSObject.Properties.Name) + @($m.artistFiles.PSObject.Properties.Name) + @($m.folders.PSObject.Properties.Name | ForEach-Object { "$_/" })
  $disguised = Get-Names $dir | ForEach-Object { $_.Replace('\', '/') } | Where-Object { $_ -match '(^|/)[0-9a-f]{16}(\.bin|/)$' }
  Assert ($disguised.Count -eq 13) "8 files and 5 folders are disguised, seen: $($disguised.Count)"
  Assert-Same ($disguised | Sort-Object) ($known | Sort-Object) 'What is disguised and what manifest.json knows'
  Assert (@(Get-Noted $dir).Count -eq 13) 'every one has its note'
  [void](Invoke-Reel $script:New $dir 'scan')
  foreach ($v in (Get-Page $dir).files) { Assert (Test-Path "$dir\$($v.relPath)") "$($v.relPath) is there after the next scan" }
  [void](Invoke-Reel $script:New $dir 'restore')
  Assert-Same $before (Get-Snapshot $dir) 'Names, content or times after restore'
}

Test 'video that a phone plays is disguised; its folder follows with the next scan' {
  param($dir)
  New-Collection $dir @('A.webm', 'Box/B.webm')
  $before = Get-Snapshot $dir
  $a = Open-File "$dir\A.webm" 'ReadWrite, Delete'; $b = Open-File "$dir\Box\B.webm" 'ReadWrite, Delete'
  try { $out = Invoke-Reel $script:New $dir 'scan --disguise webm,folders' } finally { $a.Close(); $b.Close() }
  Assert ($out -match 'Disguised: 2 media files' -and $out -match 'Folder disguise failed for Box') 'the files, and a warning about the folder'
  Assert-Same @("$(Get-Hash16 'A.webm').bin", 'Box\', "Box\$(Get-Hash16 'Box/B.webm').bin") (Get-Names $dir) 'Names'
  [void](Invoke-Reel $script:New $dir 'scan')
  Assert-Same @("$(Get-Hash16 'A.webm').bin", "$(Get-Hash16 'dir:Box')\", "$(Get-Hash16 'dir:Box')\$(Get-Hash16 'Box/B.webm').bin") (Get-Names $dir) 'Names after the next scan'
  [void](Invoke-Reel $script:New $dir 'restore')
  Assert-Same $before (Get-Snapshot $dir) 'Names, content or times after restore'
}

Test 'file that is locked for a moment is waited for, many locked files only once' {
  param($dir)
  New-Collection $dir @(1..12 | ForEach-Object { "$_.webm" })
  $f = Open-File "$dir\1.webm" 'ReadWrite'
  $run = Start-Reel $script:New $dir 'scan'
  Start-Sleep -Milliseconds 1200
  $f.Close()
  Assert ((Wait-Reel $run) -match 'Disguised: 12 media files') 'all files'
  [void](Invoke-Reel $script:New $dir 'restore')
  $open = 1..12 | ForEach-Object { Open-File "$dir\$_.webm" 'ReadWrite' }
  $clock = [Diagnostics.Stopwatch]::StartNew()
  try { $out = Invoke-Reel $script:New $dir 'scan' } finally { $open | ForEach-Object { $_.Close() } }
  Assert ([regex]::Matches($out, 'Disguise failed for').Count -eq 12 -and $clock.Elapsed.TotalSeconds -lt 10) 'twelve warnings after one wait'
}

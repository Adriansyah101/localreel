# Original names when manifest.json is lost: the notes on the files, and what happens without them.

Test 'deleted .thumbnails: scan reads the names from the files' {
  param($dir)
  New-Collection $dir $mixed
  [void](Invoke-Reel $script:New $dir "scan --disguise $all")
  $names = Get-Snapshot $dir
  $manifest = Read-Text "$dir\.thumbnails\manifest.json"
  $files = (Get-Page $dir).files | ConvertTo-Json -Depth 5
  Remove-Item "$dir\.thumbnails" -Recurse -Force
  $out = Invoke-Reel $script:New $dir 'scan'
  Assert ($out -match 'were read from the files: 8 files and 5 folders') 'the number of names'
  Assert-Same $names (Get-Snapshot $dir) 'Files'
  Assert ($manifest -ceq (Read-Text "$dir\.thumbnails\manifest.json")) 'manifest.json is the same as before'
  Assert ($files -ceq ((Get-Page $dir).files | ConvertTo-Json -Depth 5)) 'the videos on the page are the same'
}

foreach ($gone in 'manifest.json', 'the whole .thumbnails folder') {
  Test "missing ${gone}: restore gives back every name" {
    param($dir)
    New-Collection $dir ($mixed + 'Artist-main/Empty/about.txt' + "$([char]0x6620)$([char]0x753B)/$([char]0x4E00) & 'x'.webm")
    $before = Get-Snapshot $dir
    [void](Invoke-Reel $script:New $dir "scan --disguise $all")
    Assert (-not ((Get-Names $dir) -match 'webm|mp4|jpg|Artist|Series|Empty')) 'everything is disguised'
    Remove-Item $(if ($gone -eq 'manifest.json') { "$dir\.thumbnails\manifest.json*" } else { "$dir\.thumbnails" }) -Recurse -Force
    [void](Invoke-Reel $script:New $dir 'restore')
    Assert-Same $before (Get-Snapshot $dir) 'Names, content or times'
    Assert-Same @() @(Get-Noted $dir) 'Notes after restoring'
  }
}

Test 'notes: written for files and folders, times stay' {
  param($dir)
  New-Collection $dir $mixed
  [void](Invoke-Reel $script:New $dir 'scan')
  $disguised = Get-Names $dir | ForEach-Object { $_.TrimEnd('\') } | Where-Object { (Split-Path $_ -Leaf) -match '^[0-9a-f]{16}(\.bin)?$' }
  Assert ($disguised.Count -eq 7) '5 files and 2 folders are disguised'
  Assert-Same ($disguised | Sort-Object) (Get-Noted $dir | Sort-Object) 'What has a note'
  $note = Get-Note "$dir\$(Get-Hash16 'First film.webm').bin" | ConvertFrom-Json
  Assert ($note.origName -eq 'First film.webm' -and $note.origRelPath -eq 'First film.webm' -and $note.mime -eq 'video/webm') 'name, path and type are in the note'
  Remove-Notes $dir
  $files = Get-ChildItem $dir -Recurse -Force | Where-Object { $_.FullName -notlike '*\.thumbnails*' -and $_.Name -notlike 'localreel*' }
  foreach ($f in $files) { $f.LastWriteTimeUtc = ([datetime]'2019-05-06T07:08:09Z').ToUniversalTime().AddTicks(1234567) }
  $before = $files | ForEach-Object { $_.Refresh(); "$($_.FullName) $($_.LastWriteTimeUtc.Ticks)" }
  [void](Invoke-Reel $script:New $dir 'scan')
  Assert (@(Get-Noted $dir).Count -eq 7) 'a scan adds the missing notes'
  Assert-Same $before ($files | ForEach-Object { $_.Refresh(); "$($_.FullName) $($_.LastWriteTimeUtc.Ticks)" }) 'Times of files and folders'
}

Test 'notes: folder names from the files inside' {
  param($dir)
  New-Collection $dir @('Box/Deep/A.webm', 'Box/B.webm', 'Other/C.webm', 'Other/D.webm')
  $before = Get-Snapshot $dir
  [void](Invoke-Reel $script:New $dir "scan --disguise $all")
  Remove-Notes $dir -FoldersOnly
  Remove-Item "$dir\.thumbnails" -Recurse -Force
  [void](Invoke-Reel $script:New $dir 'restore')
  Assert-Same $before (Get-Snapshot $dir) 'Names, content or times'
}

Test 'notes: a disguised file that was moved' {
  param($dir)
  New-Collection $dir @('A.webm', 'Box/B.webm')
  [void](Invoke-Reel $script:New $dir 'scan')
  Move-Item "$dir\$(Get-Hash16 'A.webm').bin" "$dir\Box"
  Remove-Item "$dir\.thumbnails" -Recurse -Force
  [void](Invoke-Reel $script:New $dir 'restore')
  Assert-Same @('Box\', 'Box\A.webm', 'Box\B.webm') (Get-Names $dir | Sort-Object) 'Names'
}

Test 'notes: what does not fit the file is ignored' {
  param($dir)
  New-Collection $dir @('Keep.webm')
  [void](Invoke-Reel $script:New $dir 'scan')
  # Every one of these sits on a file whose name is the right hash of the path in the note.
  $bad = @(
    @('../z.webm', '../z.webm', 'video/webm'), @('x.webm', '../x.webm', 'video/webm'), @('x.webm', 'a/../x.webm', 'video/webm'),
    @('x.webm', '/x.webm', 'video/webm'), @('x.webm', 'C:/x.webm', 'video/webm'), @('x.exe', 'x.exe', 'video/webm'), @('x', 'x', 'video/webm'),
    @('y.webm', 'x.webm', 'video/webm'), @('b.webm', 'b.webm', 'text/html'), @('x.webm ', 'x.webm ', 'video/webm'),
    @("x`ty.webm", "x`ty.webm", 'video/webm'), @('x.jpg', 'x.jpg', 'image/jpeg'), @('a\b.webm', 'a\b.webm', 'video/webm'))
  foreach ($b in $bad) {
    $file = "$dir\$(Get-Hash16 $b[1]).bin"
    Write-Text $file 'bad'
    Set-Note $file (@{ origName = $b[0]; origRelPath = $b[1]; mime = $b[2] } | ConvertTo-Json)
  }
  $right = '{"origName":"ok.webm","origRelPath":"ok.webm","mime":"video/webm"}'
  foreach ($n in @('1', '{'), @('2', '[]'), @('3', ''), @('4', ('{"origName":"' + 'a' * 300000 + '"}')), @('5', $right)) {
    Write-Text "$dir\$($n[0] * 16).bin" 'bad'
    Set-Note "$dir\$($n[0] * 16).bin" $n[1]
  }
  $folder = "$dir\$(Get-Hash16 'dir:../up')"
  New-Item -ItemType Directory $folder | Out-Null
  Set-Note $folder '{"origName":"up","origRelPath":"../up"}'
  $before = Get-Snapshot $dir
  $out = Invoke-Reel $script:New $dir 'scan'
  Assert ($out -match "Original names unknown: $($bad.Count + 5) disguised files") 'every one of them stays unknown'
  Assert-Same $before (Get-Snapshot $dir | Where-Object { $_ -notlike 'localreel-active-*' }) 'Files'
  [void](Invoke-Reel $script:New $dir 'restore')
  $expected = @($before | ForEach-Object { $_.Split('|')[0] } | Where-Object { $_ -ne "$(Get-Hash16 'Keep.webm').bin" }) + 'Keep.webm'
  Assert-Same ($expected | Sort-Object) (Get-Names $dir | Where-Object { $_ -notlike 'localreel-active-*' } | Sort-Object) 'Names after restore'
}

Test 'notes: read-only files give one warning and the scan goes on' {
  param($dir)
  New-Collection $dir @('A.webm', 'B.webm', 'C.webm')
  $before = Get-Snapshot $dir
  foreach ($f in 'A.webm', 'B.webm') { (Get-Item "$dir\$f").IsReadOnly = $true }
  try {
    $out = Invoke-Reel $script:New $dir 'scan'
    Assert ([regex]::Matches($out, '\[WARN\]').Count -eq 2) 'one warning besides the one about the xlsx file'
    Assert ($out -match 'could not be saved with 2 files or folders') 'the number of files'
    Assert ((Get-Names $dir).Count -eq 3 -and -not ((Get-Names $dir) -match 'webm')) 'all three are disguised'
    [void](Invoke-Reel $script:New $dir 'restore')
    Assert-Same $before (Get-Snapshot $dir) 'Names, content or times'
  } finally { foreach ($f in Get-ChildItem $dir -File) { $f.IsReadOnly = $false } }
}

foreach ($state in 'folder missing', 'file missing', 'empty') {
  Test "unknown names, manifest.json ($state): nothing is changed" {
    param($dir)
    New-Collection $dir $mixed
    [void](Invoke-Reel $script:New $dir "scan --disguise $all")
    Remove-Notes $dir
    if ($state -eq 'folder missing') { Remove-Item "$dir\.thumbnails" -Recurse -Force }
    elseif ($state -eq 'file missing') { Move-Item "$dir\.thumbnails\manifest.json" "$dir\.thumbnails\manifest.json.bak" -Force }
    else { Write-Text "$dir\.thumbnails\manifest.json" '{"folders": {}, "files": {}, "artistFiles": {}}' }
    Write-Text "$dir\New film.webm" 'new'
    $before = Get-Snapshot $dir -All
    foreach ($command in 'scan', 'scan --disguise none', 'restore') {
      $out = Invoke-Reel $script:New $dir $command 1
      Assert ($out -match '\[ERROR\] Original names unknown: 8 disguised files') "$command gives the number"
      Assert ($out -match 'Put back the \.thumbnails folder' -and $out -match 'Keep localreel-active\.html') "$command tells what to do"
      Assert ($out -notmatch '\[TEST\]') "$command opens nothing"
      if ($state -eq 'file missing') { Assert ($out -match 'manifest\.json\.bak') 'the older manifest.json is named' }
      Assert-Same $before (Get-Snapshot $dir -All) "The folder after $command"
    }
    if ($state -ne 'file missing') { return }
    Copy-Item "$dir\.thumbnails\manifest.json.bak" "$dir\.thumbnails\manifest.json"
    [void](Invoke-Reel $script:New $dir 'restore')
    $expected = ($mixed + 'New film.webm') | ForEach-Object { $_.Replace('/', '\') }
    Assert-Same ($expected | Sort-Object) (Get-Names $dir | Where-Object { $_ -notlike '*\' } | Sort-Object) 'Names after following the advice'
  }
}

foreach ($command in 'scan', 'restore') {
  Test "some unknown names: $command goes on and keeps the old page" {
    param($dir)
    New-Collection $dir @('A.webm', 'Box/B.webm', 'Box/C.webm')
    [void](Invoke-Reel $script:New $dir "scan --disguise $all")
    $page = Read-Text "$dir\localreel-active.html"
    $box = Get-Hash16 'dir:Box'; $b = "$(Get-Hash16 'Box/B.webm').bin"
    $m = Get-Manifest $dir
    $m.files.PSObject.Properties.Remove("$box/$b")
    Write-Text "$dir\.thumbnails\manifest.json" ($m | ConvertTo-Json -Depth 5)
    Assert ([LocalReel.Native]::DeleteFileW("$dir\$box\$b`:localreel")) 'the note is deleted'
    $out = Invoke-Reel $script:New $dir $command
    Assert ($out -match '\[WARN\] Original names unknown: 1 disguised files') 'a warning with the number'
    $copies = @(Get-ChildItem $dir -Filter 'localreel-active-*.html')
    Assert ($copies.Count -eq 1 -and $copies[0].Name -match '^localreel-active-\d{8}-\d{6}\.html$') 'one copy with the time in its name'
    Assert ((Read-Text $copies[0].FullName) -ceq $page) 'the copy is the old page'
    Assert-Same @('A.webm', 'Box/C.webm') ((Get-Page $dir).files.origRelPath | Sort-Object) 'Videos on the new page'
    Start-Sleep -Milliseconds 1100
    # Restoring gave back all known names, so now manifest.json is gone and the next run stops.
    [void](Invoke-Reel $script:New $dir $command $(if ($command -eq 'restore') { 1 } else { 0 }))
    Assert (@(Get-ChildItem $dir -Filter 'localreel-active-*.html').Count -eq 1) 'the next run adds no copy, because its page tells nothing about the file'
    $place = if ($command -eq 'restore') { 'Box' } else { $box }
    Assert (Test-Path "$dir\$place\$b") 'the unknown file keeps its name'
  }
}

if (-not $script:OldExe) { Skip 'notes for files that v1.1.1 disguised' 'needs -Old' }
else {
  Test 'notes for files that v1.1.1 disguised' {
    param($dir)
    New-Collection $dir $mixed
    $before = Get-Snapshot $dir
    [void](Invoke-Reel $script:OldExe $dir "scan --disguise $all")
    Assert-Same @() @(Get-Noted $dir) 'Notes after v1.1.1'
    [void](Invoke-Reel $script:New $dir 'scan')
    Remove-Item "$dir\.thumbnails" -Recurse -Force
    [void](Invoke-Reel $script:New $dir 'restore')
    Assert-Same $before (Get-Snapshot $dir) 'Names, content or times'
  }
}

# Each of these ends with a new catalog page. The plain run gets stand-ins for FFmpeg and Whisper and a model that only has the right name.
$id = Get-Hash16 'First film.webm'
foreach ($command in 'sub', 'sub --refilter', 'sub --recover', "sub --undo $id", "sub --restore-regen $id", 'sub --regenerate all --yes', "sub --redo $id --lang en") {
  Test "unknown names: $($command -replace $id, 'ID') stops and keeps the page" {
    param($dir)
    New-Collection $dir $mixed
    [void](Invoke-Reel $script:New $dir "scan --disguise $all")
    Copy-FakeTool "$dir\ffmpeg.exe"
    Copy-FakeTool "$dir\whisper\whisper-cli.exe"
    Write-Text "$dir\whisper\ggml-small-q8_0.bin" ('x' * 1000)
    Remove-Notes $dir
    Remove-Item "$dir\.thumbnails\manifest.json*"
    Write-Text "$dir\.thumbnails\$id.orig.vtt" "WEBVTT`n`n00:00:01.000 --> 00:00:02.000`n...`n"
    $before = Get-Snapshot $dir -All
    $out = Invoke-Reel $script:New $dir $command 1
    Assert ($out -match '\[ERROR\] Original names unknown: 8 disguised files') "the message, got: $out"
    Assert ($out -match 'then start sub again') 'the message names the command'
    Assert-Same $before (Get-Snapshot $dir -All) 'The folder'
  }
}

Test 'unknown names: sub without a .thumbnails folder leaves none behind' {
  param($dir)
  New-Collection $dir $mixed
  [void](Invoke-Reel $script:New $dir "scan --disguise $all")
  Copy-FakeTool "$dir\ffmpeg.exe"
  Copy-FakeTool "$dir\whisper\whisper-cli.exe"
  Write-Text "$dir\whisper\ggml-small-q8_0.bin" ('x' * 1000)
  Remove-Notes $dir
  Remove-Item "$dir\.thumbnails" -Recurse -Force
  $before = Get-Snapshot $dir -All
  Assert ((Invoke-Reel $script:New $dir 'sub' 1) -match 'Original names unknown: 8') 'the message'
  Assert-Same $before (Get-Snapshot $dir -All) 'The folder'
}

Test 'missing manifest.json: sub reads the names from the files' {
  param($dir)
  New-Collection $dir $mixed
  [void](Invoke-Reel $script:New $dir "scan --disguise $all")
  $manifest = Read-Text "$dir\.thumbnails\manifest.json"
  $files = (Get-Page $dir).files.origRelPath
  Remove-Item "$dir\.thumbnails\manifest.json*"
  Write-Text "$dir\.thumbnails\$id.orig.vtt" "WEBVTT`n`n00:00:01.000 --> 00:00:02.000`n...`n`n00:00:03.000 --> 00:00:04.000`nHello`n"
  $out = Invoke-Reel $script:New $dir 'sub --refilter'
  Assert ($out -match 'Removed 1 cues' -and $out -match 'were read from the files: 8 files and 5 folders') 'the names and the cleaned track'
  Assert ($manifest -ceq (Read-Text "$dir\.thumbnails\manifest.json")) 'manifest.json is the same as before'
  Assert-Same $files (Get-Page $dir).files.origRelPath 'Videos on the page'
}

Test 'notes: progress lines while many are written, none when they are there' {
  param($dir)
  New-Collection $dir @(1..520 | ForEach-Object { "F$($_ % 4)/Film $_.webm" })
  $line = '\[PROGRESS\] Original names saved: (\d+) of (\d+) \((\d+)%\)'
  $seen = { param($out) @([regex]::Matches($out, $line) | ForEach-Object { $_.Value -replace $line, '$1 $2 $3' }) }
  $out = Invoke-Reel $script:New $dir 'scan --disguise webm,folders'
  Assert ([regex]::Matches($out, 'Saving the original names with 524 files and folders').Count -eq 1) 'one line at the start'
  Assert-Same @('250 524 47', '500 524 95') (& $seen $out) 'Progress of the first scan'
  $out = Invoke-Reel $script:New $dir 'scan'
  Assert ($out -notmatch 'PROGRESS|Saving the original names') 'the next scan has nothing to save'
  # As after v1.1.1, which writes no notes.
  Remove-Notes $dir
  $out = Invoke-Reel $script:New $dir 'scan'
  Assert-Same @('250 524 47', '500 524 95') (& $seen $out) 'Progress for files that were disguised before'
  Assert (@(Get-Noted $dir).Count -eq 524) 'all notes are there'
}

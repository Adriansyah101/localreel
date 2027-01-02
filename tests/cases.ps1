$all = 'webm,mp4,other-video,audio,folders,artist'
$mixed = @('First film.webm', 'Second film.mp4', 'Series/Part one.webm', 'Series/Part two.mkv', 'Series/Deep/Part three.webm',
  'Music/Song.mp3', 'Artist-main/Some Artist.jpg', 'Artist-main/Group/Other Artist.png', 'notes.txt', 'Papers/list.txt')

Test 'scan' {
  param($dir)
  New-Collection $dir $mixed
  Copy-Item "$script:Repo\src\sample_video_list.xlsx" "$dir\video_list.xlsx"
  $before = Get-Snapshot $dir
  $out = Invoke-Reel $script:New $dir 'scan'
  Assert ($out -match '\[TEST\] not opened: .*localreel-active\.html') 'scan asks for the page to be opened at the end'
  $names = Get-Names $dir
  foreach ($f in 'First film.webm', 'Series/Part one.webm', 'Series/Deep/Part three.webm', 'Artist-main/Some Artist.jpg', 'Artist-main/Group/Other Artist.png') {
    Assert ($names -notcontains $f.Replace('/', '\')) "$f is disguised"
  }
  Assert ($names -contains "$(Get-Hash16 'First film.webm').bin") 'the new name is the hash of the original path'
  foreach ($f in 'Second film.mp4', 'Series\Part two.mkv', 'Music\Song.mp3', 'notes.txt', 'Papers\list.txt') {
    Assert ($names -contains $f) "$f keeps its name with the default options"
  }
  Assert-Same ($before | ForEach-Object { $_.Split('|', 2)[1] } | Sort-Object) (Get-Snapshot $dir | ForEach-Object { $_.Split('|', 2)[1] } | Sort-Object) 'Content and times'
  $page = Get-Page $dir
  Assert ($page.files.Count -eq 5) 'the page lists the 5 videos'
  Assert-Same ($mixed -match '\.(webm|mp4|mkv)$' | Sort-Object) ($page.files.origRelPath | Sort-Object) 'Original paths on the page'
  Assert ($page.artistAssets.Count -eq 2) 'the page lists the 2 artist photos'
  Assert ($page.catalog.Count -gt 0) 'the page has the titles of the xlsx file'
}

Test 'scan again changes nothing' {
  param($dir)
  New-Collection $dir $mixed
  [void](Invoke-Reel $script:New $dir "scan --disguise $all")
  $names = Get-Snapshot $dir
  $manifest = Read-Text "$dir\.thumbnails\manifest.json"
  $page = Get-Page $dir
  [void](Invoke-Reel $script:New $dir 'scan')
  Assert-Same $names (Get-Snapshot $dir) 'Files'
  Assert ($manifest -ceq (Read-Text "$dir\.thumbnails\manifest.json")) 'manifest.json is the same'
  Assert (($page.files | ConvertTo-Json -Depth 5) -ceq ((Get-Page $dir).files | ConvertTo-Json -Depth 5)) 'the videos on the page are the same'
}

Test 'restore' {
  param($dir)
  New-Collection $dir $mixed
  $before = Get-Snapshot $dir
  [void](Invoke-Reel $script:New $dir 'scan')
  $out = Invoke-Reel $script:New $dir 'restore'
  Assert ($out -notmatch '\[TEST\]') 'restore opens nothing'
  Assert-Same $before (Get-Snapshot $dir) 'Names, content or times'
  Assert (-not (Test-Path "$dir\.thumbnails\manifest.json")) 'manifest.json is gone when nothing is disguised'
  Assert ((Get-Page $dir).files.Count -eq 5) 'the page still lists the 5 videos'
}

Test 'folders and artist photos are disguised and restored' {
  param($dir)
  New-Collection $dir $mixed
  $before = Get-Snapshot $dir
  [void](Invoke-Reel $script:New $dir "scan --disguise $all")
  $names = Get-Names $dir
  foreach ($n in $names) {
    if ($n -eq 'notes.txt' -or $n -like 'Papers\*' -or $n -eq 'Papers') { continue }
    foreach ($part in $n.TrimEnd('\').Split('\')) { Assert ($part -cmatch '^[0-9a-f]{16}(\.bin)?$') "$n shows no original name" }
  }
  $m = Get-Manifest $dir
  Assert-Same @('Artist-main', 'Artist-main/Group', 'Music', 'Series', 'Series/Deep') ($m.folders.PSObject.Properties.Value.origRelPath | Sort-Object) 'Folders in manifest.json'
  Assert ((Read-Text "$dir\.thumbnails\options.json" | ConvertFrom-Json).disguise -eq $all) 'the options are saved'
  $page = Get-Page $dir
  Assert-Same @('Other Artist', 'Some Artist') ($page.artistAssets.name | Sort-Object) 'Artists on the page'
  Assert (($page.files | Where-Object origRelPath -eq 'Series/Deep/Part three.webm').folder -eq 'Deep') 'the page shows the original folder name'
  [void](Invoke-Reel $script:New $dir 'restore')
  Assert-Same $before (Get-Snapshot $dir) 'Names, content or times'
}

Test 'name clash when restoring' {
  param($dir)
  New-Collection $dir @('A.webm', 'B.webm', 'Box/C.webm')
  [void](Invoke-Reel $script:New $dir "scan --disguise $all")
  Write-Text "$dir\A.webm" 'a new file of the user'
  Write-Text "$dir\Box\mine.txt" 'a new folder of the user'
  $out = Invoke-Reel $script:New $dir 'restore'
  Assert ($out -match 'Restore skipped, target name already exists: A\.webm') 'a warning about A.webm'
  Assert ($out -match 'Restore skipped, target name already exists: Box') 'a warning about Box'
  Assert ((Read-Text "$dir\A.webm") -eq 'a new file of the user') 'the new file is not overwritten'
  Assert ((Get-Names $dir) -contains 'B.webm') 'the other file is restored'
  Assert ((Get-Manifest $dir).files.PSObject.Properties.Value.origName -eq 'A.webm') 'the original name stays in manifest.json'
  Remove-Item "$dir\A.webm", "$dir\Box" -Recurse
  [void](Invoke-Reel $script:New $dir 'restore')
  Assert-Same @('A.webm', 'B.webm', 'Box\', 'Box\C.webm') (Get-Names $dir | Sort-Object) 'Names after the clash is gone'
}

Test 'name clash when disguising' {
  param($dir)
  New-Collection $dir @('A.webm', 'B.webm')
  [void](Invoke-Reel $script:New $dir 'scan')
  Write-Text "$dir\A.webm" 'a second file with the same name'
  $out = Invoke-Reel $script:New $dir 'scan'
  Assert ($out -match "Disguise skipped, $(Get-Hash16 'A.webm')\.bin already exists for A\.webm") 'a warning about A.webm'
  Assert ((Read-Text "$dir\A.webm") -eq 'a second file with the same name') 'the second file stays'
  Assert ((Get-Names $dir).Count -eq 3) 'no file is lost'
}

foreach ($case in @(
    @('not JSON', '{"folders": {'), @('empty', ''), @('wrong type', '[1,2]'),
    @('entry without a name', '{"folders":{},"files":{"0123456789abcdef.bin":{"origName":""}},"artistFiles":{}}'),
    @('name with a path', '{"folders":{},"files":{"0123456789abcdef.bin":{"origName":"../x.webm","origRelPath":"../x.webm","thumbHash":"0123456789abcdef"}},"artistFiles":{}}'))) {
  Test "damaged manifest.json: $($case[0])" {
    param($dir)
    New-Collection $dir @('A.webm', 'Box/B.webm')
    [void](Invoke-Reel $script:New $dir 'scan')
    Write-Text "$dir\.thumbnails\manifest.json" $case[1]
    Write-Text "$dir\C.webm" 'new'
    $before = Get-Snapshot $dir -All
    foreach ($command in 'scan', 'restore') {
      $out = Invoke-Reel $script:New $dir $command 1
      Assert ($out -match '\[ERROR\] manifest\.json') "$command names manifest.json"
      Assert-Same $before (Get-Snapshot $dir -All) "The folder after $command"
    }
  }
}

Test 'Unicode names' {
  param($dir)
  $emoji = [char]::ConvertFromUtf32(0x1F3AC)
  $names = @("$([char]0x6620)$([char]0x753B) $([char]0x4E00).webm", "$emoji film.webm", "Caf$([char]0xE9).webm", "Cafe$([char]0x301).webm",
    "$([char]0x641)$([char]0x64A)$([char]0x644)$([char]0x645).webm", "$([char]0x0424)$([char]0x0438)$([char]0x043B)$([char]0x044C)$([char]0x043C)/$([char]0x0427) & 'x' [1] #%20 {a}.webm",
    "Artist-main/$([char]0xD55C)$([char]0xAD6D).jpg")
  New-Collection $dir $names
  $before = Get-Snapshot $dir
  [void](Invoke-Reel $script:New $dir "scan --disguise $all")
  Assert-Same ($names -match 'webm$' | Sort-Object) ((Get-Page $dir).files.origRelPath | Sort-Object) 'Original paths on the page'
  [void](Invoke-Reel $script:New $dir 'restore')
  Assert-Same $before (Get-Snapshot $dir) 'Names, content or times'
}

Test 'locked file' {
  param($dir)
  New-Collection $dir @('A.webm', 'Box/B.webm', 'Box/C.webm', 'D.webm')
  $before = Get-Snapshot $dir
  $lock = [IO.File]::Open("$dir\Box\B.webm", 'Open', 'Read', 'None')
  try { $out = Invoke-Reel $script:New $dir "scan --disguise $all" } finally { $lock.Close() }
  Assert ($out -match 'Disguise failed for Box/B\.webm') 'a warning about the file'
  Assert ((Get-Names $dir) -notcontains 'A.webm') 'the other files are disguised'
  Assert ((Get-Page $dir).files.origRelPath -contains 'Box/B.webm') 'the locked video is on the page'
  $kept = Get-ChildItem $dir -Recurse -Filter 'B.webm'
  Assert ($kept -and $null -eq (Get-Note $kept.FullName)) 'the file that kept its name has no note'
  [void](Invoke-Reel $script:New $dir 'scan')
  Assert (-not ((Get-Names $dir) -match 'webm|Box')) 'the next scan disguises the rest'
  $lock = [IO.File]::Open("$dir\$(Get-Hash16 'A.webm').bin", 'Open', 'Read', 'None')
  try { $out = Invoke-Reel $script:New $dir 'restore' } finally { $lock.Close() }
  Assert ($out -match 'Restore failed for ') 'a warning when restoring'
  Assert ((Get-Manifest $dir).files.PSObject.Properties.Value.origName -eq 'A.webm') 'the locked file stays in manifest.json'
  [void](Invoke-Reel $script:New $dir 'restore')
  Assert-Same $before (Get-Snapshot $dir) 'Names, content or times'
}

Test 'cleanup of old files' {
  param($dir)
  New-Collection $dir @('A.webm', 'B.webm')
  $a = Get-Hash16 'A.webm'; $b = Get-Hash16 'B.webm'; $gone = '00000000000000aa'
  $t = "$dir\.thumbnails"
  $times = (1..15) -join ','
  Write-Text "$t\index.json" "{`"$a`":{`"d`":20,`"v`":4,`"t`":[$times]},`"$gone`":{`"d`":5,`"v`":1,`"t`":[]}}"
  Write-Webp "$t\$a.dat"
  $old = @("$($a)_p.dat", "$($a)_P2.DAT", "$a.dur", "$($a)_r01.dat", "$($a)_r15.dat", "$gone.dat", "$gone.orig.vtt", "$b.dat.part")
  $keep = @("$($b)_p.dat", "$b.orig.vtt", 'mine.txt')
  foreach ($f in $old + $keep) { Write-Text "$t\$f" "WEBVTT`n" }
  [void](Invoke-Reel $script:New $dir 'scan')
  foreach ($f in $old) { Assert (-not (Test-Path "$t\$f")) "$f is removed" }
  foreach ($f in $keep + "$a.dat") { Assert (Test-Path "$t\$f") "$f is kept" }
  $index = Read-Text "$t\index.json" | ConvertFrom-Json
  Assert-Same (@($a, $b) | Sort-Object) ($index.PSObject.Properties.Name | Sort-Object) 'Videos in index.json'
  $file = (Get-Page $dir).files | Where-Object origRelPath -eq 'A.webm'
  Assert ($file.sprite -and $file.duration -eq 20 -and $file.times.Count -eq 15) 'the page uses the existing sprite'
}

foreach ($case in @(@('old', 'new', 'new'), @('new', 'old', 'old'), @('old', 'new', 'old'), @('new', 'old', 'new'), @('old', '', 'new'), @('new', '', 'old'))) {
  $middle = if ($case[1]) { ", scan with $($case[1])" } else { '' }
  $name = "compatible with v1.1.1: scan with $($case[0])$middle, restore with $($case[2])"
  if (-not $script:OldExe) { Skip $name 'needs -Old'; continue }
  Test $name {
    param($dir)
    $exe = @{ old = $script:OldExe; new = $script:New }
    New-Collection $dir ($mixed + "$([char]0x6620)$([char]0x753B)/$([char]0x4E00).webm")
    $before = Get-Snapshot $dir
    [void](Invoke-Reel $exe[$case[0]] $dir "scan --disguise $all")
    if ($case[1]) {
      $names = Get-Names $dir
      $files = (Get-Page $dir).files | ConvertTo-Json -Depth 5
      $manifest = Read-Text "$dir\.thumbnails\manifest.json"
      $index = Read-Text "$dir\.thumbnails\index.json"
      [void](Invoke-Reel $exe[$case[1]] $dir 'scan')
      Assert-Same $names (Get-Names $dir) 'Disguised names'
      Assert ($files -ceq ((Get-Page $dir).files | ConvertTo-Json -Depth 5)) 'the videos on the page are the same'
      Assert ($manifest -ceq (Read-Text "$dir\.thumbnails\manifest.json")) 'manifest.json is the same'
      Assert ($index -ceq (Read-Text "$dir\.thumbnails\index.json")) 'index.json is the same'
    }
    [void](Invoke-Reel $exe[$case[2]] $dir 'restore')
    Assert-Same $before (Get-Snapshot $dir) 'Names, content or times'
  }
}

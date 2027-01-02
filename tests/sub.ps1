# Automatic subtitles with stand-ins for nvidia-smi, FFmpeg, Whisper and Ollama, see fake_tool.cs. None of the real ones is used.

function Set-Gpu([string]$Dir, [string]$Answer) {
  Copy-FakeTool "$Dir\gpu\nvidia-smi.exe"
  Write-Text "$Dir\gpu\nvidia-smi.txt" $Answer
}

Test 'nvidia-smi: its answer is read, and one that hangs is given up after 10 s' {
  param($dir)
  New-Collection $dir @('A.webm')
  Set-Gpu $dir "8188, 7000, 570.10, Made-up GPU`r`n"
  $out = Wait-Reel (Start-Reel $script:New $dir 'sub --check' "$dir\gpu") 1
  Assert ($out -match 'Made-up GPU' -and $out -match '8188') "the made-up GPU, got: $out"
  Set-Gpu $dir "8188, 7000, 570.10, HANG`r`n"
  $clock = [Diagnostics.Stopwatch]::StartNew()
  $out = Wait-Reel (Start-Reel $script:New $dir 'sub --check' "$dir\gpu") 1
  Assert ($clock.Elapsed.TotalSeconds -ge 9 -and $clock.Elapsed.TotalSeconds -lt 20) "about 10 s, took $($clock.Elapsed.TotalSeconds)"
  Assert ($out -match 'nvidia-smi did not answer within 10 s' -and $out -notmatch 'Made-up|HANG') "the reason, got: $out"
  Assert (@(Get-Process nvidia-smi -ErrorAction SilentlyContinue | Where-Object { $_.Path -like "$dir\*" }).Count -eq 0) 'it was ended'
}

# What sub needs to start: a made-up FFmpeg, Whisper and model. The real ones are never used.
function Set-Whisper([string]$Dir) {
  Copy-FakeTool "$Dir\ffmpeg.exe"
  Copy-FakeTool "$Dir\whisper\whisper-cli.exe"
  Write-Text "$Dir\whisper\ggml-small-q8_0.bin" 'made-up model'
}

function Write-Track([string]$Path, [string[]]$Lines, [string]$Head = '') {
  $i = 0
  $cues = foreach ($l in $Lines) { '00:{0:00}:{1:00}.000 --> 00:{0:00}:{1:00}.900' -f [Math]::Floor($i / 60), ($i % 60); "$l`n"; $i++ }
  Write-Text $Path ("WEBVTT`nLanguage: en`n$Head`n" + ($cues -join "`n") + "`n")
}

function Get-TrackLines([string]$Path) { (Read-Text $Path) -split "`n" | Where-Object { $_ -match '^T? ?Sentence' } }

$ollamaTest = 'Ollama (stand-in): a failing line is tried again, the work done is kept, and an older translation stays until the new one is done'
if (Get-NetTCPConnection -LocalPort 11434 -State Listen -ErrorAction SilentlyContinue) {
  Skip $ollamaTest 'port 11434 is in use, perhaps by the real Ollama'
} else {
  Test $ollamaTest {
    param($dir)
    Add-Type -Path "$PSScriptRoot\fake_ollama.cs"
    New-Collection $dir @('A.webm')
    Set-Whisper $dir
    $id = Get-Hash16 'A.webm'
    $thumbs = "$dir\.thumbnails"; $orig = "$thumbs\$id.orig.vtt"; $track = "$thumbs\$id.id.vtt"; $partial = "$thumbs\$id.id.partial"
    $words = 1..60 | ForEach-Object { "Sentence number $_ of the made-up video." }
    Write-Track $orig $words
    $before = (Get-FileHash $orig).Hash
    $arguments = 'sub --translate id --ollama-model fake:1'
    $want = $words | ForEach-Object { "T $_" }
    $ollama = New-Object FakeOllama
    try {
      # Two failures of one line: tried again after 1 s and 4 s.
      $ollama.FailText = 'number 30 '; $ollama.FailCount = 2
      $out = Invoke-Reel $script:New $dir $arguments
      Assert ($out -match 'made-up error. Trying this line again in 1 s' -and $out -match 'again in 4 s') "two more tries, got: $out"
      Assert-Same $want (Get-TrackLines $track) 'the translation'
      Assert ($ollama.Asked.Count -eq 62) "62 requests, got $($ollama.Asked.Count)"
      Assert (-not (Test-Path $partial)) 'no unfinished translation is left'

      # An outdated translation stays as it is when the new one fails, and the next run goes on.
      $old = (Get-FileHash $track).Hash
      $words[59] = 'Sentence that is new in the original.'
      Write-Track $orig $words
      $before = (Get-FileHash $orig).Hash
      $ollama.Asked.Clear(); $ollama.FailCount = 99; $ollama.FailCode = 0
      $out = Invoke-Reel $script:New $dir "$arguments --outdated" 1
      Assert ($ollama.Asked.Count -eq 32 -and $out -match '29 translated lines are kept') "29 lines and 3 tries, got $($ollama.Asked.Count): $out"
      Assert ((Get-FileHash $track).Hash -eq $old) 'the older translation is unchanged'
      $ollama.Asked.Clear(); $ollama.FailCount = 0
      $out = Invoke-Reel $script:New $dir $arguments
      Assert ($ollama.Asked.Count -eq 31 -and $out -match '29 lines are done') "the other 31 lines, got $($ollama.Asked.Count): $out"
      Assert-Same ($words | ForEach-Object { "T $_" }) (Get-TrackLines $track) 'the new translation'
      Assert (-not (Test-Path $partial)) 'no unfinished translation is left'

      # Stop in the middle.
      Remove-Item -LiteralPath $track
      $ollama.Asked.Clear(); $ollama.DelayMs = 30
      $run = Start-Reel $script:New $dir $arguments
      $job = Join-Job $run
      Wait-Until { $ollama.Asked.Count -ge 45 } '45 lines'
      Assert ([LocalReel.Native]::TerminateJobObject($job, 1)) 'Stop'
      [void](Wait-Reel $run 1)
      Assert (-not (Test-Path $track)) 'no half translation'
      $ollama.Asked.Clear(); $ollama.DelayMs = 0
      $out = Invoke-Reel $script:New $dir $arguments
      Assert ($ollama.Asked.Count -eq 20) "the 20 lines after the last saved 40, got $($ollama.Asked.Count): $out"
      Assert-Same ($words | ForEach-Object { "T $_" }) (Get-TrackLines $track) 'the translation after Stop'

      # An error of the request itself is not repeated, and a done translation is left alone.
      $old = (Get-FileHash $track).Hash
      $ollama.Asked.Clear()
      [void](Invoke-Reel $script:New $dir $arguments)
      Assert ($ollama.Asked.Count -eq 0 -and (Get-FileHash $track).Hash -eq $old) 'nothing to do'

      # --force makes a new original, and the older translation still stays until Ollama is done.
      $ollama.FailText = 'third'; $ollama.FailCount = 99; $ollama.FailCode = 500
      $out = Invoke-Reel $script:New $dir "sub --force --lang en --translate id --ollama-model fake:1" 1
      Assert ((Get-TrackLines $orig)[0] -eq 'Sentence first of A.webm.') "a new original, got: $out"
      Assert ((Get-FileHash $track).Hash -eq $old) 'the older translation is unchanged'
      $ollama.FailCount = 0
      $ollama.Asked.Clear()
      $out = Invoke-Reel $script:New $dir $arguments
      Assert ($ollama.Asked.Count -eq 1) "only the third line, got $($ollama.Asked.Count): $out"
      Assert-Same @('first', 'second', 'third' | ForEach-Object { "T Sentence $_ of A.webm." }) (Get-TrackLines $track) 'the new translation'
      $before = (Get-FileHash $orig).Hash; $old = (Get-FileHash $track).Hash; $ollama.Asked.Clear()

      $ollama.FailText = ' first '; $ollama.FailCount = 99; $ollama.FailCode = 404
      [void](Invoke-Reel $script:New $dir $arguments.Replace(' id ', ' fr ') 1)
      Assert ($ollama.Asked.Count -eq 1) "one try, got $($ollama.Asked.Count)"
      Assert ((Get-FileHash $orig).Hash -eq $before -and (Get-FileHash $track).Hash -eq $old) 'the other subtitles are unchanged'
    } finally { $ollama.Dispose() }

    # The unfinished file goes with its video.
    Assert (Test-Path "$thumbs\$id.fr.partial") 'the unfinished French translation'
    Move-Item "$dir\A.webm" "$dir\B.webm"
    [void](Invoke-Reel $script:New $dir 'scan')
    Assert (-not (Test-Path "$thumbs\$id.fr.partial")) 'it is removed'
  }
}
# The tracks of a collection by the name of the video, without the version of Whisper.
function Get-Tracks([string]$Dir, [string[]]$Videos) {
  foreach ($v in $Videos) {
    foreach ($f in Get-ChildItem "$Dir\.thumbnails" -Filter "$(Get-Hash16 $v).*" | Where-Object { $_.Extension -in '.vtt', '.skip' }) {
      "$v $($f.Name.Substring(17)) $((Read-Text $f.FullName).Replace("`n", '/'))"
    }
  }
}

$videos = 1..6 | ForEach-Object { "V$_.webm" }
Test 'GPU batch (stand-in Whisper): Stop keeps the finished videos, and the end result is the same' {
  param($dir)
  New-Collection $dir $videos
  Set-Whisper $dir
  Write-Text "$dir\whisper\ggml-cuda.dll" ''
  Set-Gpu $dir "8188, 7000, 570.10, Made-up GPU`r`n"
  $log = "$dir\whisper\fake-whisper.log"; $thumbs = "$dir\.thumbnails"
  $start = { param($a) $run = Start-Reel $script:New $dir $a "$dir\gpu"; [pscustomobject]@{ Run = $run; Job = Join-Job $run } }
  $stop = { param($s) Assert ([LocalReel.Native]::TerminateJobObject($s.Job, 1)) 'Stop'; [void](Wait-Reel $s.Run 1) }
  [void](Invoke-Reel $script:New $dir 'scan')

  # The same run without Stop, done by v1.1.1 when it is there.
  $exe = if ($script:OldExe) { $script:OldExe } else { $script:New }
  [void](Wait-Reel (Start-Reel $exe $dir 'sub --lang de --translate en' "$dir\gpu"))
  $want = Get-Tracks $dir $videos
  Assert ($want.Count -eq 12) "two tracks for each video, got $($want.Count)"
  Assert-Same @('transcribe 6', 'translate 6') ([IO.File]::ReadAllLines($log)) 'one Whisper run for all videos'
  Get-ChildItem $thumbs -Filter '*.vtt' | Remove-Item
  Remove-Item $log

  Write-Text "$dir\whisper\fake.txt" "track 500`n"
  $s = & $start 'sub --lang de --translate en'
  Wait-Until { @(Get-ChildItem $thumbs -Filter '*.orig.vtt').Count -ge 2 } 'two tracks during the batch'
  Assert (@([IO.File]::ReadAllLines($log)).Count -eq 1) 'the batch was still running'
  & $stop $s
  $kept = Get-Tracks $dir $videos
  Assert ($kept.Count -ge 2 -and $kept.Count -lt 6) "some tracks, got $($kept.Count)"
  Assert-Same @() @($kept | Where-Object { $want -cnotcontains $_ }) 'the finished tracks'
  Remove-Item $log
  Write-Text "$dir\whisper\fake.txt" "track 0`n"
  [void](Wait-Reel (Start-Reel $script:New $dir 'sub --lang de --translate en' "$dir\gpu"))
  Assert-Same $want (Get-Tracks $dir $videos) 'the tracks after the second run'
  Assert-Same @("transcribe $(6 - $kept.Count)", 'translate 6') ([IO.File]::ReadAllLines($log)) 'only the rest was done'

  # Stop during --force leaves every older track as it is.
  foreach ($f in Get-ChildItem $thumbs -Filter '*.orig.vtt') { Write-Text $f.FullName (Read-Text $f.FullName).Replace('first', 'typed') }
  $older = Get-Tracks $dir $videos
  Remove-Item $log
  Write-Text "$dir\whisper\fake.txt" "track 400`n"
  $s = & $start 'sub --force --lang de --translate en'
  Wait-Until { (Test-Path $log) -and @(Get-ChildItem $thumbs -Filter 'sub-*.vtt').Count -ge 3 } 'three results'
  Start-Sleep -Milliseconds 300
  & $stop $s
  Assert-Same $older (Get-Tracks $dir $videos) 'the older tracks'
}

Test 'GPU batch (stand-in Whisper): a failed batch keeps what is proven, and a dropped file never shifts the results' {
  param($dir)
  New-Collection $dir ($videos + 'V7.webm')
  Write-Text "$dir\V7.webm" 'dummy SILENT'
  Set-Whisper $dir
  Write-Text "$dir\whisper\ggml-cuda.dll" ''
  Set-Gpu $dir "8188, 7000, 570.10, Made-up GPU`r`n"
  $log = "$dir\whisper\fake-whisper.log"; $thumbs = "$dir\.thumbnails"
  $sentences = { foreach ($v in $videos) { "$v " + ((Get-TrackLines "$thumbs\$(Get-Hash16 $v).orig.vtt") -join '/') } }
  $want = foreach ($v in $videos) { "$v Sentence first of $v./Sentence second of $v./Sentence third of $v." }

  Write-Text "$dir\whisper\fake.txt" "track 300`nstopAfter 4`n"
  $out = Wait-Reel (Start-Reel $script:New $dir 'sub --lang en' "$dir\gpu")
  Assert-Same $want (& $sentences) 'the tracks after a failed batch'
  Assert ($out -match 'The 3 results that were already saved stay' -and $out -match '6 files written') "three stay, got: $out"
  Assert-Same (@('transcribe 6') + @('transcribe 1') * 3) ([IO.File]::ReadAllLines($log)) 'the other three were done on their own'

  foreach ($drop in 1, 3) {
    Get-ChildItem $thumbs -Filter '*.vtt' | Remove-Item
    Remove-Item $log
    Write-Text "$dir\whisper\fake.txt" "track 300`ndrop $drop`n"
    $out = Wait-Reel (Start-Reel $script:New $dir 'sub --lang en' "$dir\gpu")
    Assert-Same $want (& $sentences) "the tracks when file $drop is dropped"
  }
}

# The made-up sound is silent, so the language check finds no speech and Whisper is not even started for it.
Test 'language check without speech: no language is guessed, the video is checked once, and a chosen language still works' {
  param($dir)
  New-Collection $dir @('A.webm', 'B.webm')
  Set-Whisper $dir
  $log = "$dir\whisper\fake-whisper.log"; $thumbs = "$dir\.thumbnails"
  $a = Get-Hash16 'A.webm'; $b = Get-Hash16 'B.webm'
  [void](Invoke-Reel $script:New $dir 'scan')
  Write-Track "$thumbs\$b.orig.vtt" @('Sentence typed by hand.')
  $typed = (Get-FileHash "$thumbs\$b.orig.vtt").Hash

  $out = Invoke-Reel $script:New $dir 'sub'
  Assert ((Test-Path "$thumbs\$a.orig.skip") -and -not (Test-Path "$thumbs\$a.orig.vtt")) "a mark and no subtitles, got: $out"
  Assert ($out -match "no language was guessed:\s+$a  A\.webm\s" -and $out -match 'choose the spoken language in Source language') "the advice, got: $out"
  Assert (-not (Test-Path $log)) 'Whisper made nothing'
  $out = Invoke-Reel $script:New $dir 'sub'
  Assert ($out -match 'an earlier language check found no speech' -and $out -match '0 of 2 videos need work' -and $out -notmatch 'language check, ') "no second check, got: $out"
  if ($script:OldExe) {
    $out = Invoke-Reel $script:OldExe $dir 'sub'
    Assert ($out -match 'marked as no speech') "v1.1.1 knows the mark, got: $out"
  }

  # Older subtitles are never lost to a check that finds nothing.
  $out = Invoke-Reel $script:New $dir "sub --redo $b --lang auto" 1
  Assert ($out -match 'The subtitles it already has are kept' -and (Get-FileHash "$thumbs\$b.orig.vtt").Hash -eq $typed) "the older track stays, got: $out"
  Assert (-not (Test-Path "$thumbs\$b.orig.skip")) 'and gets no mark'

  $out = Invoke-Reel $script:New $dir 'sub --lang de'
  Assert-Same @('first', 'second', 'third' | ForEach-Object { "Sentence $_ of A.webm." }) (Get-TrackLines "$thumbs\$a.orig.vtt") 'the subtitles in the chosen language'
  Assert (-not (Test-Path "$thumbs\$a.orig.skip")) 'the mark is gone'
  Assert ((Get-FileHash "$thumbs\$b.orig.vtt").Hash -eq $typed) 'the other video is unchanged'

  # An empty mark means that Whisper already ran, so a language is no reason to run it again.
  Remove-Item "$thumbs\$a.orig.vtt", $log
  Write-Text "$thumbs\$a.orig.skip" ''
  $out = Invoke-Reel $script:New $dir 'sub --lang de'
  Assert ($out -match 'skipped \(marked as no speech\)' -and -not (Test-Path $log)) "still skipped, got: $out"
}

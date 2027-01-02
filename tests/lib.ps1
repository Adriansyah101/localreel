# Helpers for the tests. Every test works on made-up files in its own temporary folder.

$script:Results = New-Object System.Collections.ArrayList

function Assert([bool]$Condition, [string]$Message) {
  if (-not $Condition) { throw "Expected: $Message" }
}

function Assert-Same($Expected, $Actual, [string]$What) {
  $diff = @(Compare-Object @($Expected) @($Actual) -CaseSensitive)
  if ($diff.Count) {
    $lines = $diff | Select-Object -First 8 | ForEach-Object { "$($_.SideIndicator) $($_.InputObject)" }
    throw "$What differs:`n      $($lines -join "`n      ")"
  }
}

# The processes that share the tests go through the same list, and each takes every $Parts-th one.
$script:Seen = 0
function Test-Mine([string]$Name) {
  if ($script:Only -and $Name -notmatch $script:Only) { return $false }
  ($script:Seen++ % $Parts) -eq $Part
}

# -Known marks a bug that is expected in the program under test: it is shown, but it does not fail the run.
function Test([string]$Name, [scriptblock]$Body, [string]$Known = '') {
  if (-not (Test-Mine $Name)) { return }
  $dir = Join-Path $script:Work ('t{0:00}' -f $script:Results.Count)
  New-Item -ItemType Directory $dir | Out-Null
  $clock = [Diagnostics.Stopwatch]::StartNew()
  $status = 'PASS'; $detail = ''
  try { & $Body $dir }
  catch { $status = if ($Known) { 'KNOWN BUG' } else { 'FAIL' }; $detail = "$($_.Exception.Message)" }
  if ($Known -and $status -eq 'PASS') { $status = 'FAIL'; $detail = "The known bug did not appear: $Known" }
  [void]$script:Results.Add([pscustomobject]@{ Name = $Name; Status = $status })
  Write-Host ('{0,-9} {1} ({2:0.0} s)' -f $status, $Name, $clock.Elapsed.TotalSeconds)
  if ($Known) { Write-Host "          $Known" }
  if ($detail) { Write-Host "          $detail"; if ($status -eq 'FAIL') { Write-Host "          Files: $dir" } }
}

function Skip([string]$Name, [string]$Reason) {
  if (-not (Test-Mine $Name)) { return }
  [void]$script:Results.Add([pscustomobject]@{ Name = $Name; Status = 'SKIPPED' })
  Write-Host ('{0,-9} {1}: {2}' -f 'SKIPPED', $Name, $Reason)
}

# Copies the sources, makes os::open_target print instead of opening a program, and starts the normal build.bat on the copy.
# The program in the repository is not changed and has no switch for this. -Unit builds the unit tests instead, see unit.hpp.
function Start-TestBuild([string]$Source, [string]$Target, [switch]$Unit) {
  New-Item -ItemType Directory $Target, "$Target\temp" | Out-Null
  Copy-Item "$Source\src" "$Target\src" -Recurse
  Copy-Item "$Source\localreel.html" $Target
  $file = "$Target\src\os_win.cpp"
  $text = [IO.File]::ReadAllText($file)
  $pattern = '(?s)void open_target\(const std::string& target\) \{.*?\r?\n\}'
  if ([regex]::Matches($text, $pattern).Count -ne 1) { throw "os::open_target was not found once in $file" }
  $stub = "void open_target(const std::string& target) {`n  std::printf(`"[TEST] not opened: %s\n`", target.c_str());`n}"
  $text = [regex]::Replace($text, $pattern, $stub.Replace('$', '$$'))
  if ($text -match 'ShellExecuteW\(') { throw "$file still opens programs" }
  [IO.File]::WriteAllText($file, $text)
  if ($Unit) {
    New-Item -ItemType Directory "$Target\tests" | Out-Null
    Copy-Item "$PSScriptRoot\unit*.?pp" "$Target\tests"
    $bat = Read-Text "$Target\src\build.bat"
    foreach ($change in @(' main.cpp ', ' /MP ..\tests\unit_main.cpp ..\tests\unit_gui.cpp ..\tests\unit_server.cpp ..\tests\unit_sub.cpp '),
      @(' subtitle.cpp server.cpp ', ' '), @(' gui_win.cpp ', ' '), @(' /GL ', ' '), @(' /O1 ', ' /Od '), @('/LTCG /OPT:REF /OPT:ICF', ''), @('\localreel.exe', '\unit.exe')) {
      if (-not $bat.Contains($change[0])) { throw "build.bat has no '$($change[0])'" }
      $bat = $bat.Replace($change[0], $change[1])
    }
    Write-Text "$Target\src\build.bat" $bat
  }
  $info = New-Object Diagnostics.ProcessStartInfo "$env:SystemRoot\System32\cmd.exe", "/d /c `"`"$Target\src\build.bat`" > `"$Target\build.log`" 2>&1`""
  $info.UseShellExecute = $false
  $info.CreateNoWindow = $true
  $info.EnvironmentVariables['TEMP'] = "$Target\temp"
  $info.EnvironmentVariables['TMP'] = "$Target\temp"
  [pscustomobject]@{ Process = [Diagnostics.Process]::Start($info); Target = $Target }
}

function Wait-TestBuild($Build) {
  $Build.Process.WaitForExit()
  if ($Build.Process.ExitCode -ne 0) { throw "Build failed:`n$([IO.File]::ReadAllText("$($Build.Target)\build.log"))" }
  (Get-ChildItem "$($Build.Target)\*.exe").FullName
}

function Write-Text([string]$Path, [string]$Text) {
  [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($Path))
  [IO.File]::WriteAllText($Path, $Text, (New-Object Text.UTF8Encoding $false))
}

function Read-Text([string]$Path) { [IO.File]::ReadAllText($Path, [Text.Encoding]::UTF8) }

# Made-up media: every file has its own content and its own old time.
function New-Collection([string]$Dir, [string[]]$Files) {
  Copy-Item "$script:Repo\localreel.html" $Dir
  $i = 0
  foreach ($f in $Files) {
    $i++
    $path = [IO.Path]::Combine($Dir, $f.Replace('/', '\'))
    Write-Text $path ("dummy $i $f " * (10 + $i))
    [IO.File]::SetLastWriteTimeUtc($path, ([datetime]'2020-01-01T03:04:05Z').ToUniversalTime().AddDays($i))
  }
}

# Runs a test build inside the test folder. No FFmpeg is found unless the test puts one into that folder.
function Invoke-Reel([string]$Exe, [string]$Dir, [string]$Arguments, [int]$ExitCode = 0) {
  Wait-Reel (Start-Reel $Exe $Dir $Arguments) $ExitCode
}

# -Path is a folder whose programs are found before those of Windows, for a made-up nvidia-smi.
function Start-Reel([string]$Exe, [string]$Dir, [string]$Arguments, [string]$Path = '') {
  $copy = Join-Path $Dir 'localreel.exe'
  Copy-Item -LiteralPath $Exe $copy -Force
  if ((Get-Item -LiteralPath $Dir).FullName -notlike "$script:Work\*") { throw "Not a test folder: $Dir" }
  $temp = Join-Path $script:Work 'temp'
  [void][IO.Directory]::CreateDirectory($temp)
  $info = New-Object Diagnostics.ProcessStartInfo $copy, $Arguments
  $info.UseShellExecute = $false
  $info.CreateNoWindow = $true
  $info.RedirectStandardOutput = $true
  $info.StandardOutputEncoding = New-Object Text.UTF8Encoding $false
  $info.WorkingDirectory = $Dir
  $info.EnvironmentVariables['PATH'] = "$Path;$env:SystemRoot\System32"
  $info.EnvironmentVariables['TEMP'] = $temp
  $info.EnvironmentVariables['TMP'] = $temp
  $p = [Diagnostics.Process]::Start($info)
  [pscustomobject]@{ Process = $p; Read = $p.StandardOutput.ReadToEndAsync(); Arguments = $Arguments }
}

function Wait-Reel($Run, [int]$ExitCode = 0) {
  $p = $Run.Process
  if (-not $p.WaitForExit(60000)) { $p.Kill(); throw "localreel $($Run.Arguments) did not finish in 60 s" }
  $p.WaitForExit()
  $out = $Run.Read.Result
  if ($p.ExitCode -ne $ExitCode) { throw "localreel $($Run.Arguments) ended with $($p.ExitCode), expected $ExitCode`n$out" }
  $out
}

# As the window does it: the program runs in a job object, and Stop ends the job.
function Join-Job($Run) {
  $job = [LocalReel.Native]::CreateJobObjectW([IntPtr]::Zero, $null)
  Assert ([LocalReel.Native]::AssignProcessToJobObject($job, $Run.Process.Handle)) 'the program is in the job'
  $job
}

# Opens a file as another program does. The phone server shares it for 'ReadWrite, Delete', the one of v1.1.1 only for 'ReadWrite'.
function Open-File([string]$Path, [string]$Share) { New-Object IO.FileStream $Path, 'Open', 'Read', $Share }

function Wait-Until([scriptblock]$Condition, [string]$What) {
  for ($i = 0; $i -lt 400; $i++) { if (& $Condition) { return }; Start-Sleep -Milliseconds 25 }
  throw "$What did not happen in 10 s"
}

# Path, content and time of everything that belongs to the user.
function Get-Snapshot([string]$Dir, [switch]$All) {
  $own = 'localreel.exe', 'localreel.html', 'localreel-active.html', 'ffmpeg.exe', 'whisper', 'fake-log'
  foreach ($e in Get-ChildItem -LiteralPath $Dir -Recurse -Force) {
    $rel = $e.FullName.Substring($Dir.Length + 1)
    if (-not $All -and ($own -contains $rel -or $rel -eq '.thumbnails' -or $rel -like '.thumbnails\*' -or $rel -like 'whisper\*' -or $rel -like 'fake-log\*')) { continue }
    if ($e.PSIsContainer) { "$rel\" }
    else { "$rel|$((Get-FileHash -LiteralPath $e.FullName).Hash)|$($e.LastWriteTimeUtc.Ticks)" }
  }
}

# A program that plays ffmpeg.exe and whisper-cli.exe, see fake_tool.cs.
function Copy-FakeTool([string]$Target) {
  $fake = Join-Path $script:Work 'fake_tool.exe'
  if (-not (Test-Path $fake)) { Add-Type -Path "$PSScriptRoot\fake_tool.cs" -OutputAssembly $fake -OutputType ConsoleApplication }
  [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($Target))
  Copy-Item $fake $Target
}

function Get-Names([string]$Dir) { Get-Snapshot $Dir | ForEach-Object { $_.Split('|')[0] } }

function Get-Manifest([string]$Dir) { Read-Text "$Dir\.thumbnails\manifest.json" | ConvertFrom-Json }

# The data that the program put into localreel-active.html.
function Get-Page([string]$Dir) {
  $parts = [regex]::Split((Read-Text "$Dir\localreel.html"), [regex]::Escape('/*__PRELOADED_SCAN__*/null/*__END_PRELOADED__*/'))
  Assert ($parts.Count -eq 2) 'one marker in localreel.html'
  $page = Read-Text "$Dir\localreel-active.html"
  Assert ($page.StartsWith($parts[0]) -and $page.EndsWith($parts[1])) 'localreel-active.html is the template with data'
  $page.Substring($parts[0].Length, $page.Length - $parts[0].Length - $parts[1].Length) | ConvertFrom-Json
}

function Get-Hash16([string]$Text) {
  $sha = [Security.Cryptography.SHA256]::Create()
  -join ($sha.ComputeHash([Text.Encoding]::UTF8.GetBytes($Text))[0..7] | ForEach-Object { $_.ToString('x2') })
}

function Write-Webp([string]$Path) {
  Write-Text $Path ('RIFF0000WEBP' + 'x' * 200)
}

# The notes with the original name, in the NTFS stream ":localreel". PowerShell 5.1 cannot reach the streams of a folder itself.
Add-Type -Namespace LocalReel -Name Native -MemberDefinition @'
[DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
public static extern Microsoft.Win32.SafeHandles.SafeFileHandle CreateFileW(string name, uint access, uint share, IntPtr security, uint mode, uint flags, IntPtr template);
[DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
public static extern bool DeleteFileW(string name);
[DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
public static extern IntPtr CreateJobObjectW(IntPtr security, string name);
[DllImport("kernel32.dll", SetLastError = true)]
public static extern bool AssignProcessToJobObject(IntPtr job, IntPtr process);
[DllImport("kernel32.dll", SetLastError = true)]
public static extern bool TerminateJobObject(IntPtr job, uint code);
'@

function Get-Note([string]$Path) {
  $h = [LocalReel.Native]::CreateFileW("$Path`:localreel", 2147483648L, 7, [IntPtr]::Zero, 3, 0x02000000, [IntPtr]::Zero)
  if ($h.IsInvalid) { return $null }
  $reader = New-Object IO.StreamReader (New-Object IO.FileStream $h, ([IO.FileAccess]::Read)), ([Text.Encoding]::UTF8)
  try { $reader.ReadToEnd() } finally { $reader.Close() }
}

function Set-Note([string]$Path, [string]$Text) {
  $h = [LocalReel.Native]::CreateFileW("$Path`:localreel", 1073741824L, 7, [IntPtr]::Zero, 2, 0x02000000, [IntPtr]::Zero)
  if ($h.IsInvalid) { throw "No note can be written to $Path" }
  $stream = New-Object IO.FileStream $h, ([IO.FileAccess]::Write)
  $bytes = [Text.Encoding]::UTF8.GetBytes($Text)
  try { $stream.Write($bytes, 0, $bytes.Length) } finally { $stream.Close() }
}

function Get-Noted([string]$Dir) {
  Get-ChildItem -LiteralPath $Dir -Recurse -Force | Where-Object { $null -ne (Get-Note $_.FullName) } | ForEach-Object { $_.FullName.Substring($Dir.Length + 1) }
}

function Remove-Notes([string]$Dir, [switch]$FoldersOnly) {
  foreach ($rel in @(Get-Noted $Dir)) {
    if ($FoldersOnly -and -not (Test-Path -LiteralPath "$Dir\$rel" -PathType Container)) { continue }
    Assert ([LocalReel.Native]::DeleteFileW("$Dir\$rel`:localreel")) "the note of $rel is deleted"
  }
}

# The tests in unit_*.cpp, each in its own process and folder.
foreach ($name in & $script:Unit) {
  Test $name {
    param($dir)
    $info = New-Object Diagnostics.ProcessStartInfo $script:Unit, "`"$name`" `"$dir`""
    $info.UseShellExecute = $false; $info.CreateNoWindow = $true; $info.RedirectStandardOutput = $true
    $p = [Diagnostics.Process]::Start($info)
    $read = $p.StandardOutput.ReadToEndAsync()
    if (-not $p.WaitForExit(60000)) { $p.Kill(); throw 'it did not finish in 60 s' }
    if ($p.ExitCode) { throw $read.Result.Trim() }
  }
}

# The build share (S112 ADMITSTALL; docs\agents\admit.md): how many compiles a build starts, from the memory that is free WHEN IT STARTS.
# No queue, no holds, no waiting on other builds. The admission queue it replaces (admit.exe) made builds wait up to 30 min with 0 holders: its rule
# admitted an ask only when a quarter of its want fitted above the floor, the memory short was held by processes outside any build, and a waiter older
# than 30 s made every younger ask give way to it (docs\research\s112\ADMITSTALL.md).
#   . (Join-Path $PSScriptRoot '..\admit\Admit.ps1'); try { $srcs | ForEach-Object -ThrottleLimit (Request-BuildParallel -Want 16) -Parallel {
#     ...
#   } } finally { Release-BuildParallel }
# This file has NO top-level statements, only functions (dot-sourcing it runs nothing and adds no variable to the caller's scope).
# The same rule in Python: tools\admit\admit_py.py (hold / size / share).
#
# Request-BuildParallel -Want N [-Kind K] -> the compiles the caller may run at once, answered at once:
#   1. $env:WWE_BUILD_PARALLEL = M (a manual override; nothing sets it automatically): min(N, M).
#   2. $env:WWE_NO_ADMIT = 1: N.
#   3. an alone run's live pause (tools\runlock.ps1 -Alone, the byte-0 lock of its pause file held and its `until` not passed): waits until it ends.
#   4. else min(N, max(1, floor((free - floor) / each))) in physical memory and in commit, the smaller: `each` = the kind's measured per-compile peak and
#      `floor` = the memory kept free for everything else (tools\admit\admit.json; $env:WWE_ADMIT_CONFIG names another file). `free` is what the PC has
#      free now LESS what the compilers already running still have to reach (Get-AdmitLiveUnreached, S112 ADMITGUARD): a build that started seconds
#      ago has not reached its peak, and is counted at it. Never below 1: a build always makes progress. One line says the count and the memory it read.
#   -Min / -TimeoutS / -Interactive are accepted for the callers' signatures and not used.
# Release-BuildParallel: nothing is held, so nothing is released (kept so the callers' finally blocks stay as they are).
# Known limit: a build that has its answer but has not spawned a compiler yet (cmake configuring) is invisible to the next ask; a unit whose peak is above
# its name's kind (admit.json live_compilers) is counted at that kind's peak until its real use passes it.
# Test hooks: $env:WWE_ADMIT_FAKE_MEM = '<physical GB> <commit GB>' stands in for the memory reading, and then the live scan looks only at the process
# names in $env:WWE_ADMIT_LIVE_NAMES (comma list; none = no scan), never at the PC's real compilers (tools\admit\share_test.py).

function Get-AdmitCfg {
  # tools\admit\admit.json (or $env:WWE_ADMIT_CONFIG) as an object; $null when it cannot be read
  try {
    $f = if ($env:WWE_ADMIT_CONFIG) { $env:WWE_ADMIT_CONFIG } else { Join-Path $PSScriptRoot 'admit.json' }
    return (Get-Content -Raw -LiteralPath $f | ConvertFrom-Json)
  } catch { return $null }
}

function Get-AdmitKindRow($Cfg, [string]$Kind) {
  # the kind's row of admit.json (its per-compile peak, its max_slots), else the default kind's; $null when neither is there
  try {
    $p = $Cfg.kinds.PSObject.Properties[$Kind]
    if (-not $p) { $p = $Cfg.kinds.PSObject.Properties["$($Cfg.default_kind)"] }
    if ($p) { return $p.Value }
  } catch { }
  return $null
}

function Get-AdmitKindSlots([string]$Kind) {
  # the kind's max_slots in admit.json; 0 = not known (tools\harness\thread_share.ps1 Request-ShareJobs caps a build's want here)
  try {
    $v = (Get-AdmitKindRow (Get-AdmitCfg) $Kind).max_slots
    if ($null -ne $v -and [int]$v -gt 0) { return [int]$v }
  } catch { }
  return 0
}

function Get-AdmitLiveUnreached($Cfg) {
  # S112 ADMITGUARD: the compilers already running on this PC that have not reached their peak yet -> @(count, physical GB still to come, commit GB
  # still to come). One process scan: no files, no holds, no waits. Each process named in admit.json live_compilers is priced at its kind's measured
  # per-process peak minus what it uses now (working set / private bytes), floored at 0. Under $env:WWE_ADMIT_FAKE_MEM (a test) only the names in
  # $env:WWE_ADMIT_LIVE_NAMES are scanned (priced at default_kind), so a test never counts this PC's real compiles.
  $names = @{}
  try {
    if ($env:WWE_ADMIT_FAKE_MEM) {
      foreach ($x in ("$($env:WWE_ADMIT_LIVE_NAMES)" -split ',')) { if ($x.Trim()) { $names[$x.Trim()] = "$($Cfg.default_kind)" } }
    } elseif ($Cfg.live_compilers) {
      foreach ($p in $Cfg.live_compilers.PSObject.Properties) { $names[$p.Name] = "$($p.Value)" }
    }
  } catch { }
  $n = 0; $up = 0.0; $uc = 0.0
  if ($names.Count -eq 0) { return @(0, 0.0, 0.0) }
  foreach ($pr in @(Get-Process -Name @($names.Keys) -ErrorAction SilentlyContinue)) {
    try {
      $row = Get-AdmitKindRow $Cfg $names[$pr.ProcessName]
      if (-not $row) { continue }
      $dp = [Math]::Max(0.0, [double]$row.reserve_phys_gb - $pr.WorkingSet64 / 1GB)
      $dc = [Math]::Max(0.0, [double]$row.reserve_commit_gb - $pr.PrivateMemorySize64 / 1GB)
      $n++; $up += $dp; $uc += $dc
    } catch { }
  }
  return @($n, $up, $uc)
}

function Get-AdmitFreeGb($Cfg = $null) {
  # -> @(available physical GB, commit GB left, live compiles, commit GB they still have to reach) of this PC now, the first two LESS what the live
  # compiles still have to reach (Get-AdmitLiveUnreached, S112 ADMITGUARD); $null when the memory cannot be read. $env:WWE_ADMIT_FAKE_MEM stands in
  # for the reading (the units).
  $fake = $env:WWE_ADMIT_FAKE_MEM
  if ($fake) {
    $p = "$fake".Trim() -split '\s+'
    $mem = @([double]$p[0], [double]$p[1])
  } else {
    try {
      $os = Get-CimInstance -ClassName Win32_OperatingSystem -ErrorAction Stop
      $mem = @(([double]$os.FreePhysicalMemory / 1MB), ([double]$os.FreeVirtualMemory / 1MB))   # (both in KB: KB / 2^20 = GB)
    } catch { return $null }
  }
  $live = Get-AdmitLiveUnreached $Cfg
  return @(($mem[0] - $live[1]), ($mem[1] - $live[2]), $live[0], $live[2])
}

function Get-AdmitShare([int]$Want, [double]$EachPhys, [double]$EachCommit, [double]$FreePhys, [double]$FreeCommit, [double]$FloorPhys, [double]$FloorCommit) {
  # The rule, pure: as many of the Want as fit above the floor in physical memory and in commit, at least one
  $n = [double]$Want
  if ($EachPhys -gt 0) { $n = [Math]::Min($n, [Math]::Floor(($FreePhys - $FloorPhys) / $EachPhys + 1e-9)) }
  if ($EachCommit -gt 0) { $n = [Math]::Min($n, [Math]::Floor(($FreeCommit - $FloorCommit) / $EachCommit + 1e-9)) }
  return [int][Math]::Max(1, $n)   # a build always makes progress: never wait for memory
}

function Get-AdmitPausePath {
  # S106 C5: the alone run's pause file (tools\runlock.ps1 -Alone): $env:WWE_ALONE_FILE (tests), else <main checkout>\out\harness\runlock\alone.lock, the main
  # checkout found through git's common dir. One git call per process.
  if ($env:WWE_ALONE_FILE) { return $env:WWE_ALONE_FILE }
  $c = [AppDomain]::CurrentDomain.GetData('WWE_ALONE_FILE_PATH')
  if ($null -ne $c) { return [string]$c }
  $saved = Get-Variable -Name LASTEXITCODE -Scope Global -ValueOnly -ErrorAction SilentlyContinue
  $path = ''
  try {
    $common = (& git -C $PSScriptRoot rev-parse --path-format=absolute --git-common-dir 2>$null)
    if ($common) { $path = Join-Path (Split-Path ([string]$common).Trim() -Parent) ('{0}\harness\runlock\alone.lock' -f 'out') }
  } catch { } finally { $global:LASTEXITCODE = $saved }
  [AppDomain]::CurrentDomain.SetData('WWE_ALONE_FILE_PATH', $path)
  return $path
}

function Get-AdmitPauseLeft {
  # S106 C5: seconds a LIVE alone pause has left (0 = none, expired, or this process's own tree). Liveness = the OS lock on byte 0 (FileStream.Lock: the same
  # Win32 lock python's msvcrt takes), never the record. A live pause with no readable `until` counts as 900 s.
  $f = Get-AdmitPausePath
  if (-not $f -or -not [System.IO.File]::Exists($f)) { return 0.0 }
  $fs = $null
  try {
    $fs = [System.IO.FileStream]::new($f, [System.IO.FileMode]::Open, [System.IO.FileAccess]::ReadWrite, [System.IO.FileShare]::ReadWrite -bor [System.IO.FileShare]::Delete, 1)
  } catch { return 0.0 }
  try {
    try { $fs.Lock(0, 1); $fs.Unlock(0, 1); return 0.0 } catch [System.IO.IOException] { }   # held: a live pause
    $rec = $null
    try {
      $fs.Position = 1
      $buf = New-Object byte[] 8192
      $n = $fs.Read($buf, 0, 8192)
      if ($n -gt 0) { $rec = [System.Text.Encoding]::UTF8.GetString($buf, 0, $n) | ConvertFrom-Json }
    } catch { }
    if ($rec -and $rec.token -and (("$($rec.token)" -eq $env:WWE2K14_RUNLOCK_TOKEN) -or ("$($rec.token)" -eq $env:WWE_ALONE_TOKEN))) { return 0.0 }   # S106 C5F note 3: WWE_ALONE_TOKEN = the alone run's dedicated token
    $until = 0.0
    if ($rec -and $rec.until) { $until = [double]$rec.until }
    if ($until -gt 0) { return [Math]::Max(0.0, $until - [DateTimeOffset]::UtcNow.ToUnixTimeMilliseconds() / 1000.0) }
    return 900.0
  } finally { $fs.Dispose() }
}

function Wait-AdmitPause([string]$Kind) {
  # an alone run measures with nothing else compiling: a build that starts during its pause waits for the pause to end (one line says so)
  $said = $false
  while ($true) {
    $left = Get-AdmitPauseLeft
    if ($left -le 0) { return }
    if (-not $said) { Write-Host ("[admit] {0}: an alone run's pause holds compiles off (about {1:N0} s left); this build starts when it ends" -f $Kind, $left); $said = $true }
    Start-Sleep -Milliseconds 1000
  }
}

function Request-BuildParallel {
  param([Parameter(Mandatory = $true)][int]$Want, [string]$Kind = 'cc.tool', [int]$TimeoutS = 0, [switch]$Interactive, [int]$Min = 0)
  if ($Want -lt 1) { $Want = 1 }
  $g = $env:WWE_BUILD_PARALLEL
  if ($g) {
    $n = 0
    if ([int]::TryParse($g, [ref]$n) -and $n -ge 1) {
      $r = [Math]::Min($Want, $n)
      Write-Host "[admit] $r compiles at once (WWE_BUILD_PARALLEL=$g, a manual override; this build asks $Want)"
      return $r
    }
    Write-Host "[admit] WWE_BUILD_PARALLEL='$g' is not a count of 1 or more: ignored"
  }
  if ($env:WWE_NO_ADMIT -eq '1') { return $Want }
  Wait-AdmitPause $Kind
  $cfg = Get-AdmitCfg
  $row = if ($cfg) { Get-AdmitKindRow $cfg $Kind } else { $null }
  $mem = Get-AdmitFreeGb $cfg
  if (-not $row -or -not $mem) {
    Write-Host "[admit] $Want compiles at once (${Kind}: the free memory or tools\admit\admit.json could not be read)"
    return $Want
  }
  $fp = 4.0; $fc = 4.0
  try { if ($null -ne $cfg.floor_phys_gb) { $fp = [double]$cfg.floor_phys_gb }; if ($null -ne $cfg.floor_commit_gb) { $fc = [double]$cfg.floor_commit_gb } } catch { }
  $ep = 0.0; $ec = 0.0
  try { $ep = [double]$row.reserve_phys_gb; $ec = [double]$row.reserve_commit_gb } catch { }
  $n = Get-AdmitShare $Want $ep $ec $mem[0] $mem[1] $fp $fc
  $liveTxt = if ($mem[2] -gt 0) { " (after $($mem[2]) live compiles' {0:N1} GB still to come)" -f $mem[3] } else { '' }
  Write-Host ("[admit] {0} compiles at once ({1}: {2} asked; {3:N1} GB free, commit left {4:N1} GB{7}; {5:N1} GB each above a {6:N1} GB floor; no queue)" -f $n, $Kind, $Want, $mem[0], $mem[1], $ep, $fp, $liveTxt)
  return $n
}

function Release-BuildParallel {
  # nothing is held (S112 ADMITSTALL): kept so the callers' try / finally blocks stay as they are
}

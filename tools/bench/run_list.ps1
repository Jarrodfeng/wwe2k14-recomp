# Runs each input script in order on a fresh copy of the frozen user data (-Data userdata_frozen | userdata_coldcache),
# timeline on for timed runs only, extra flags as ONE string (-Extra); prints "script -> run log, exit, failures" per script. Session 6.
# Usage (in-process, so the -Extra string isn't split):
#   & C:\Users\Jarrod\wwe2k14-recomp\tools\bench\run_list.ps1 -Scripts @('a.txt','b.txt') -Extra '--x=1 --y=2'
# Session 8: holds the run lock (tools\runlock.ps1) for the whole list, so no other run or build lands between its
# runs; a run still going after -WaitSeconds (720) is killed (-NoKill keeps the old behaviour). -Exe runs another
# build's exe. The failure column matches real failure lines only (it used to match 'vulkan_gpu_crash_diagnostics').
# Session 8 (task C): a failed run (failure column, no EXITED-with-exit-code-0 line, STILL RUNNING / KILLED / ABORT,
# no log) is triaged at once, still inside the lock so no relink lands first: py tools\triage\triage.py NNN --json.
# Its verdict goes on the end of the run's line as "  [triage] CLASS (confidence C), culprit X, saved PATH" (host
# offsets resolved against the build that ran). PATH = out\harness\triage\run_NNN.json for the default build, or
# out\harness\triage\<tag>_run_NNN.json for any other -Exe (tag = its folder relative to the repo, non-word runs '_',
# lower case: bisect snapshots, sdk_rebase scratch exes and the coverage build number their runs from 001 too).
# Not saved ("NOT saved (...)") when the verdict is in_progress or the run is still going (-NoKill), so a provisional
# verdict is never reused later. Clean runs skip triage; a triage error or timeout (300 s, longer than triage's own
# 120 s event-log limit) is printed in the same place and never fails the list. The part never contains '->'.
# -NoTriage turns it off.
# Session 8 (task 0): the lock is SHARED by default: up to 3 run_list / run_and_triage holders run games at once
# (ordinary untimed runs: selftests, routes, probes). -Exclusive = timed run (perf, fps, clips, A/B): no other game
# alongside. Inside a caller's hold (regress, bisect, ...) it re-enters that hold: exclusive stays exclusive. Each
# shared slot N gets its own user data copy, out\bench\userdata_work_sN (exclusive keeps out\bench\userdata_work),
# mirrored from -Data before each run; userdata_frozen is only read. Log numbers, frames/timeline CSVs and captures
# stay per run: run_and_triage serializes launches and identifies its own log (tools\runlock.ps1 header).
# Fixer: an -Exe that does not log "run log number" runs exclusive; a script whose slot's user data a game still runs
# on (-NoKill) is skipped with "ABORT: ..."; a log whose recorded number differs from its file name shows as a failure
# ("run log number MISMATCH"); a shared run's triage line says GPU-reset matching is unreliable for overlapping runs.
# Session 8 (task L1, parallel lists):
#   -Parallel N (1..3; default 1 = one at a time, exactly the behaviour above) runs the list N at a time, each in its
#   own SHARED slot: run_list starts N worker processes (this same script, -WorkerDir/-WorkerId, internal), and each
#   worker takes one shared slot (so its own out\bench\userdata_work_sN, mirrored before each run) and keeps it while
#   there is work: worker k starts with script k (reserved for it before any worker starts, so a worker never waits for
#   a slot with nothing to do and never takes another worker's first script), then takes the next script nobody has
#   taken yet (claim files created with CreateNew: each script runs once). Launches stay serialized by run_and_triage
#   (each run gets its own log number), failed runs are triaged by the worker inside its slot, exactly as above. When
#   all workers have ended, the result lines are printed in INPUT order, one per script, in the format above plus
#   "  [slot N]" (the shared slot that ran it) just before the "[triage]" part, which stays last:
#     selftest_title.txt -> wwe2k14_431  EXITED after 40.4s, exit code 0 (0x00000000)  [slot 2]
#   Progress ("[run_list] ...") is written with Write-Host while it runs; workers' own output is kept in
#   out\harness\run_list\par_<stamp>_<pid>\worker_K.log (with job.json and one line_I.txt per script). The workers are
#   tied to this process (Add-RunLockKillOnExit; not with -NoKill): if it is stopped, they and their games stop too.
#   -Parallel N > 1 with -Exclusive is an error (timed runs never run side by side). It runs one at a time, and says
#   so, when the exe cannot run shared (it does not log "run log number": exclusive, see above) or when the call runs
#   inside a caller's run-lock hold (regress, bisect, `runlock.ps1 run`: its games belong to that one hold).
#   -ScriptExtras @('', '--x=1', ...) (any -Parallel): flags for each script, same order and count as -Scripts ('' =
#   none), placed BEFORE -Extra on the game's command line (so -Extra wins a clash), e.g. the regress routes' own flags.
# Session 16 (step 0, Jarrod's rule): test runs are FAST-FORWARDED by default: every run gets --vsync=false (the game
# runs as fast as the PC allows). S109 FF: normal speed (no --vsync flag added) has ONE door, the route's own intent line
# (first 40 lines): `# intent: performance <number>` (fps, frame ms, load s, latency, CPU profile: a timed run, which must
# hold the machine: -Exclusive / -Alone) or `# intent: watch` (a run a person plays, watches or listens to; not with
# -Parallel). The old realtime switch, the realtime header and -Exclusive's implied speed are gone (-Exclusive means "alone",
# not "slow"). An explicit --vsync= in the flags (-Extra / -ScriptExtras) still wins: an A/B arm, which route_lint.py
# allows only with a speed term or `flag --vsync=true` in the intent. The flag goes BEFORE -ScriptExtras /
# -Extra on the command line. Each run's choice is printed: "[run_list] <script>: fast-forward (vsync off)" or
# "... normal speed (<why>)".
# Session 19 (Jarrod): -Step30 adds --wwe2k14_step_hz=30 to fast-forwarded runs (the game's own 30 fps mode as the
# step: a CPU match ran at 7.0x real time instead of 3.0x, run 1459; the Rumble check passed, run 1460). For untimed,
# event-driven routes (full matches, seed sweeps, the Rumble); frame-counted steps (screenshots at +N, menu presses)
# land at different game moments. A script can opt in with a header line (first 40 lines) "# harness: step30". Not
# added when the run is at normal speed (except an explicit --vsync=false in the flags) or the flags already set
# --wwe2k14_step_hz=. Printed per run: "[run_list] <script>: step 30 (...)".
# Session 30 (#10): test windows never steal the focus. Untimed runs stay fullscreen (borderless, as before) but are
# shown without activation and behind every other window (--window_activate_when_shown=false
# --window_show_behind=true; SDK cvars from Session 30; Jarrod: "full screen and still in the background"): the game
# keeps presenting and screenshots come from the guest frame, not the window. A `check` question brings the window to
# the top (still unfocused) and flashes its taskbar button (src/check_prompt.h). -Visible: fullscreen on top of the
# others, unfocused. -Windowed: a 1280x720 window instead (with -Parallel each slot at its own cascaded position).
# -Foreground or -Exclusive (timed runs: every baseline was measured that way; regress passes -Foreground for its
# perf routes): nothing added (the old fullscreen, activated window). A window flag the caller sets itself (--fullscreen=,
# --window_activate_when_shown=, --window_show_behind=, --window_position=) is not added again; the others still are.
# Printed per run: "[run_list] <script>: window ...".
param([string[]]$Scripts, [string]$Extra = '', [string]$Data = 'userdata_frozen', [int]$WaitSeconds = 720,
      [switch]$HarvestPipelines,   # S106 PSEED (arm e): copy each run's stored pipeline list (cache\renderer_pipelines\pipelines.bin of its user data) to out\pipeseed\harvest\<log>.bin, for tools\renderer\pipeline_seed.py merge
      [switch]$NoKill, [switch]$NoTriage, [switch]$SkipRouteLint,   # H2: run even when route_lint.py refuses the flags
      [switch]$AllowStaleExe,   # S103 H3: run an exe built before HEAD's code (also WWE_ALLOW_STALE_EXE=1)
      [string]$ForCommit = '',   # S106 G2L: the commit this run was queued for; an -Exe under out\exe\ is judged against it (default: the commit its exe_info.json names), never HEAD
      [string]$Exe = 'C:\Users\Jarrod\wwe2k14-recomp\out\build\win-amd64-release\wwe2k14.exe',   # S109 WARM: 'tip' = the current exe of the main checkout's HEAD (tools\exe\tip_exe.ps1; 'tip-stream' = the stream-keeping one), no other flag needed
      [switch]$Exclusive,   # Session 8: -Exclusive = timed run (perf, fps, clips): no other game may run alongside.
      [switch]$Alone,       # S106 C5: -Alone = -Exclusive + no compile runs either (the run lock's pause file: tools\harness\runlock_alone.ps1); prints `alone: yes|held|broken|NO ...`, exit 3 when it could not be alone
      [int]$Parallel = 1,   # task L1: run the list N (1..3) at a time in shared slots; 1 = one at a time (as before)
      [string[]]$ScriptExtras = @(),   # task L1: per-script flags (same order as -Scripts), placed before -Extra
      [switch]$Step30,      # Session 19: --wwe2k14_step_hz=30 on fast-forwarded runs, see above
      [switch]$Visible,     # Session 30: the window on top (unfocused) instead of behind the others
      [switch]$Windowed,    # Session 30: a 1280x720 window instead of fullscreen
      [switch]$Foreground,  # Session 30: the old fullscreen, activated window
      # Session 61 (shader list sweeps): after each run its shader storage (the work folder's cache\shaders, mirrored
      # away by the next run) is copied to DIR\<run log>_<script> (.xsh, .xpso, .xnps); '' = not kept (as before).
      [string]$KeepShaderStorage = '',
      [string]$WorkerDir = '', [int]$WorkerId = 0)   # internal (task L1): a -Parallel worker started by run_list
$R = 'C:\Users\Jarrod\wwe2k14-recomp'
. "$R\tools\runlock.ps1"
. "$PSScriptRoot\run_pass.ps1"   # S105 H: Get-RunPassWord
. "$PSScriptRoot\run_list_exe.ps1"   # S106 G2L: out\exe\<folder> exes (kind, --want args, guard verdict, replay dir)
. "$PSScriptRoot\run_fail_quit.ps1"   # S106 0a: Get-RunFailQuitFlag
. "$PSScriptRoot\load_snapshot.ps1"   # Session 101 lane 302: Get-LoadSnapshot / Save-RunLoad (other heavy processes at the start and end of each run)
. "$PSScriptRoot\run_list_scene.ps1"   # S109 SCENE: Resolve-RunListScene (a `scene:` request / NAME.scene file -> a generated route under out\scenes)

# Session 16: '' when script $Path should run fast-forwarded, else why it runs at normal speed. $Flags = the run's
# other flags (-ScriptExtras entry + -Extra). Relative paths are tried from here and from the exe folder.
function Get-RunListRealTimeReason([string]$Path, [string]$Flags) {
    # S109 FF: the ONE door is the route's first `# intent:` line (first 40 lines): the term `performance <what>` or `watch`.
    if ($Flags -match '(^|\s)--vsync=') { return 'the flags set --vsync' }
    $p = $Path
    if (-not (Test-Path -LiteralPath $p -PathType Leaf) -and -not [IO.Path]::IsPathRooted($p)) { $p = Join-Path (Split-Path -Parent $Exe) $Path }
    if (Test-Path -LiteralPath $p -PathType Leaf) {
        $m = Get-Content -LiteralPath $p -TotalCount 40 | Select-String -Pattern '^#\s*intent:\s*(.+)$' | Select-Object -First 1
        if ($m) {
            foreach ($t in ($m.Matches[0].Groups[1].Value -split ',')) {
                $t = $t.Trim()
                if ($t -match '^performance\b') { return "route intent: $t" }
                if ($t -eq 'watch') { return 'route intent: watch' }
            }
        }
    }
    return ''
}

# Session 30 (#10): the window flags for script $Path (see the header) -> @(flags, description).
function Get-RunListWindowFlags([string]$Path, [string]$Flags, [int]$Slot) {
    if ($Foreground) { return @('', 'fullscreen, activated (-Foreground)') }
    if ($Exclusive) { return @('', 'fullscreen, activated (-Exclusive: timed run)') }
    $want = [ordered]@{ window_activate_when_shown = 'false' }
    # Session 32 (Jarrod: unfocused windows ran slower): out of Windows' background throttling (src\background_speed.h;
    # older exes ignore the unknown flag).
    $want['wwe2k14_background_full_speed'] = 'true'
    if ($Windowed) {
        $want['fullscreen'] = 'false'
        if ($Slot -gt 0) { $want['window_position'] = "$(40 + 60 * ($Slot - 1)),$(60 + 60 * ($Slot - 1))" }
    }
    if (-not $Visible) { $want['window_show_behind'] = 'true' }
    $f = @(); $own = @()
    foreach ($k in $want.Keys) {
        if ($Flags -match "(^|\s)--$k=") { $own += $k } else { $f += "--$k=$($want[$k])" }
    }
    $desc = "$(if ($Windowed -or $Flags -match '(^|\s)--fullscreen=false\b') { 'windowed' } else { 'fullscreen' }), unfocused, $(if ($Visible) { 'on top (-Visible)' } else { 'behind other windows' })"
    if ($own.Count) { $desc += " (the flags set $($own -join ', ') themselves)" }
    return @(($f -join ' '), $desc)
}

# Where run NNN's triage verdict for the exe in $ExeDir is kept (tools\regress\regress.py triage_save_path: same rule).
function Get-TriageSavePath([int]$Num, [string]$ExeDir) {
    $full = [IO.Path]::GetFullPath($ExeDir).TrimEnd('\')
    $name = 'run_{0:D3}.json' -f $Num
    if ($full -ne "$R\out\build\win-amd64-release") {
        $tag = ([IO.Path]::GetRelativePath($R, $full) -replace '\W+', '_').Trim('_').ToLowerInvariant()
        $name = "${tag}_$name"
    }
    Join-Path $R "out\harness\triage\$name"
}

# triage.py --json for run NNN, saved to Get-TriageSavePath unless -NoSave or in_progress -> one line. Never throws.
function Get-RunTriageRaw([string]$RunNo, [string]$ExeDir, [switch]$NoSave) {
    try {
        $num = [int]$RunNo
        $psi = [System.Diagnostics.ProcessStartInfo]::new('py')
        foreach ($a in @("$R\tools\triage\triage.py", "$num", '--json', '--exe-dir', $ExeDir)) { $psi.ArgumentList.Add($a) }
        $psi.UseShellExecute = $false; $psi.RedirectStandardOutput = $true; $psi.RedirectStandardError = $true
        $psi.WorkingDirectory = $R
        $p = [System.Diagnostics.Process]::Start($psi)
        $so = $p.StandardOutput.ReadToEndAsync(); $se = $p.StandardError.ReadToEndAsync()
        if (-not $p.WaitForExit(300000)) { try { $p.Kill($true) } catch { }; return 'triage timed out after 300 s' }
        $p.WaitForExit()
        $txt = $so.Result
        $v = $null
        try { $v = $txt | ConvertFrom-Json -AsHashtable } catch { }
        if (-not ($v -is [System.Collections.IDictionary]) -or -not $v['class']) {
            $err = (($se.Result + "`n" + $txt) -split "`r?`n" | Where-Object { $_.Trim() } | Select-Object -Last 1)
            return "triage error (exit $($p.ExitCode)): $("$err".Trim().Substring(0, [Math]::Min(160, "$err".Trim().Length)))"
        }
        $cls = "$($v['class'])"
        $culprit = if ($v['culprit']) { "$($v['culprit'])" } else { 'unknown' }
        $culprit = $culprit.Substring(0, [Math]::Min(120, $culprit.Length))
        $saved = Get-TriageSavePath $num $ExeDir
        $where = if ($NoSave) { 'NOT saved (run still going: -NoKill)' }
                 elseif ($cls -eq 'in_progress') { 'NOT saved (run still going; triage it again once it has ended)' }
                 else {
                     try {
                         New-Item -ItemType Directory -Force -Path (Split-Path $saved -Parent) | Out-Null
                         [IO.File]::WriteAllText($saved, $txt, [Text.UTF8Encoding]::new($false)); "saved $saved"
                     } catch { "NOT saved ($($_.Exception.Message))" }
                 }
        return "$cls (confidence $($v['confidence'])), culprit $culprit, $where"
    } catch { return "triage error: $($_.Exception.Message)" }
}
function Get-RunTriage([string]$RunNo, [string]$ExeDir, [switch]$NoSave) {
    "$(Get-RunTriageRaw $RunNo $ExeDir -NoSave:$NoSave)" -replace '->', '>'
}

# One script of the list, run inside the hold $Lock on user data out\bench\$Work -> its result line (one string).
# $ScriptExtra (task L1, -ScriptExtras) goes before -Extra; $Tag (task L1, "  [slot N]" of a -Parallel worker) goes
# before the [triage] part, which stays the last thing on the line. With both empty the line and the game's command
# line are exactly the pre-L1 ones.
function Invoke-RunListScript([string]$s, [string]$ScriptExtra, $Lock, [string]$Work, [string]$Tag = '') {
    # Fixer (review finding 6): never mirror over, or start a second game on, user data a game still runs on (a
    # -NoKill run that outlived -WaitSeconds; the slot's earlier game). Same outcome as the exclusive path's ABORT.
    $busy = @(Get-RunLockGamesOnUserData "$R\out\bench\$Work")
    if ($busy.Count) {
        return "$(Split-Path $s -Leaf) ->   ABORT: wwe2k14 pid $($busy -join ',') still runs on out\bench\$Work; not mirroring over it or starting a second game in this slot$Tag"
    }
    robocopy "$R\out\bench\$Data" "$R\out\bench\$Work" /MIR /NFL /NDL /NJH /NJS | Out-Null
    # 2026-11-09 (Jarrod: 63 GB of timelines on disk): routine shared runs write none. Timed (exclusive) runs and runs asking
    # for GPU timestamps keep it; any other run can ask with --wwe2k14_timeline=true in -Extra.
    $timelineFlag = if ($Lock.Mode -ne 'Shared' -or "$ScriptExtra $Extra" -match '--vulkan_gpu_timestamps=true') { ' --wwe2k14_timeline=true' } else { '' }
    $flags = "--user_data_root=$R\out\bench\$Work --cache_root=$R\out\bench\$Work\cache$timelineFlag --wwe2k14_input_script=$s --wwe2k14_rdr_start_failure_dialog=false"  # S102 U1: a failed renderer start must not put a message box on an unattended run
    $why = Get-RunListRealTimeReason $s "$ScriptExtra $Extra"
    if ($why) { Write-Host "[run_list] $(Split-Path $s -Leaf): normal speed ($why)" }
    else {
        $flags += ' --vsync=false'; Write-Host "[run_list] $(Split-Path $s -Leaf): fast-forward (vsync off)"
    }
    # Session 82 (Jarrod: each new test exe starts with sound he has to mute in the mixer) muted fast-forwarded runs;
    # S101 2026-11-12 (Jarrod: "ensure they're muted and in the background") mutes EVERY run. The SDK's audio_mute only
    # zeroes the samples handed to SDL (sdl_audio_driver.cpp ~200): the game's audio work, its timing and the
    # --wwe2k14_audio_capture tap (taken at submit, ~127) are unchanged. A run that must be heard passes --audio_mute=false.
    if ("$ScriptExtra $Extra" -notmatch '(^|\s)--audio_mute=') { $flags += ' --audio_mute=true' }
    # S101 2026-11-13: the PC exe now starts with the Check K promotions on by default (wwe2k14_s101_promotions, branch only). A harness run that
    # names neither owner mode nor the bundle keeps the OLD defaults, so owned_check, references and old-path routes measure what they always did.
    if ("$ScriptExtra $Extra" -notmatch '--wwe2k14_(rdr_owner|s101_promotions)=') { $flags += ' --wwe2k14_s101_promotions=false'; Write-Host "[run_list] HIDDEN ADDITION: --wwe2k14_s101_promotions=false (this run names neither rdr_owner nor s101_promotions: it runs the OLD renderer defaults; name one in the route's harness flags to change that)" }
    # S105 A9 (review F5): the player's "graphics driver stopped" box (default ON) never reaches a test run's screen; a run that must see it passes --wwe2k14_rdr_device_lost_message=true.
    if ("$ScriptExtra $Extra" -notmatch '(^|\s)--wwe2k14_rdr_device_lost_message=') { $flags += ' --wwe2k14_rdr_device_lost_message=false' }
    $fq = Get-RunFailQuitFlag "$ScriptExtra $Extra" ([bool]$NoKill); if ($fq) { $flags += $fq; Write-Host "[run_list] $(Split-Path $s -Leaf): on a failure the game quits (--wwe2k14_input_fail_quit=true)" }   # S106 0a
    $win =Get-RunListWindowFlags $s "$ScriptExtra $Extra" $(if ($Lock.Mode -eq 'Shared') { [int]$Lock.Slot } else { 0 })
    if ($win[0]) { $flags += " $($win[0])" }
    Write-Host "[run_list] $(Split-Path $s -Leaf): window $($win[1])"
    if ($ScriptExtra) { $flags += " $ScriptExtra" }
    # S106 G2L: an exe under out\exe\ has no ..\..\replays beside it: it plays the repo's recordings.
    $flags = Add-RunListExeFlags $flags (Get-RunListExeKind $Exe $R) $R "$ScriptExtra $Extra"
    $flags = Add-RunListSettingsFlag $flags $R $Work "$ScriptExtra $Extra"   # S109 WARM2: a test run never reaches the player's settings.json
    # Session 19: step 30 on fast-forwarded runs (-Step30 or the script header "# harness: step30").
    $allFlags = "$flags $Extra"
    $stepHeader = $false
    try {
        # Session 30: relative script paths are relative to the exe folder (as Get-RunListRealTimeReason tries them).
        $p30 = if ([IO.Path]::IsPathRooted($s)) { $s } elseif (Test-Path -LiteralPath (Join-Path $R $s) -PathType Leaf) { Join-Path $R $s } else { Join-Path (Split-Path -Parent $Exe) $s }
        $stepHeader = [bool](Get-Content -LiteralPath $p30 -TotalCount 40 -ErrorAction Stop | Select-String -Pattern '^#\s*harness:\s*step30\b' -Quiet)
    } catch { }
    if ($Step30 -or $stepHeader) {
        $fastForward = (-not $why) -or ($allFlags -match '(^|\s)--vsync=false\b')
        if ($allFlags -match '(^|\s)--wwe2k14_step_hz=') {
            Write-Host "[run_list] $(Split-Path $s -Leaf): step 30 not added (the flags set --wwe2k14_step_hz)"
        } elseif (-not $fastForward) {
            Write-Host "[run_list] $(Split-Path $s -Leaf): step 30 not added (normal speed: $why)"
        } else {
            $flags += ' --wwe2k14_step_hz=30'
            Write-Host "[run_list] $(Split-Path $s -Leaf): step 30 ($(if ($Step30) { '-Step30' } else { 'script header' }))"
        }
    }
    # lane 168 (S101): a run that sets --wwe2k14_step_hz above 60 tests the 120 tween, but the PC test machine presents at 60 Hz and the
    # pump now follows the display (display_rate.h). Keep the request on those runs (unless the flags already say otherwise).
    $stepAll = "$flags $Extra"
    if ($stepAll -match '(^|\s)--wwe2k14_step_hz=(\d+)' -and [int]$Matches[2] -gt 60 -and $stepAll -notmatch '(^|\s)--wwe2k14_pump_follow_display=') {
        $flags += ' --wwe2k14_pump_follow_display=false'
    }
    # H2 / L1 (S103 runs 24-26: failed runs from forgotten switches): the FINAL flag line is printed and linted (cvars exist, dev-only flags vs a release exe, the route's '# intent:' line); an ERROR refuses the run.
    $finalFlags = "$flags $Extra"
    Write-Host "[run_list] $(Split-Path $s -Leaf): FINAL FLAGS $finalFlags"   # always printed, lint or no lint
    # S108 OPT: the ONE line of what save options this run has (read from the slot copy just mirrored, no game) and how its match is started
    # (tools\bench\save_facts.py; docs\research\s108\OPT_save_options.md). Never silently absent: a failure to read says so. Kept for the run record below.
    $saveLine = ''
    if (Get-Command py -ErrorAction SilentlyContinue) {
        try { $saveLine = (@(& py -I "$PSScriptRoot\save_facts.py" --data "$R\out\bench\$Work" --route $s --final $finalFlags 2>&1) | Where-Object { "$_".Trim() } | Select-Object -Last 1) } catch { $saveLine = "save options: NOT READ ($($_.Exception.Message))" }
    } else { $saveLine = 'save options: NOT READ (py not found)' }
    if (-not "$saveLine".Trim()) { $saveLine = 'save options: NOT READ (the reader printed nothing)' }
    Write-Host "[run_list] $(Split-Path $s -Leaf): $saveLine"
    if ($SkipRouteLint -or $env:WWE_SKIP_ROUTE_LINT -eq '1') {
        Write-Host "[run_list] $(Split-Path $s -Leaf): route lint SKIPPED ($(if ($SkipRouteLint) { '-SkipRouteLint' } else { 'WWE_SKIP_ROUTE_LINT=1' }))"
    } elseif (-not (Get-Command py -ErrorAction SilentlyContinue)) {
        Write-Host "[run_list] $(Split-Path $s -Leaf): route lint SKIPPED (py not found)"
    } else {
        $lintJob = Start-Job -ScriptBlock { param($a) $o = & py @a 2>&1; $o; "LINT_EXIT=$LASTEXITCODE" } -ArgumentList (, (@('-I', "$PSScriptRoot\route_lint.py", '--route', $s, '--final', $finalFlags, '--exe', $Exe, '--save', "$R\out\bench\$Work") + $(if ($Lock.Mode -ne 'Shared') { @('--exclusive') } else { @() }) + $(if ($Parallel -gt 1 -or $WorkerId -gt 0) { @('--parallel') } else { @() })))   # S109 FF: the hold, for the `performance` / `watch` intent terms
        if (Wait-Job $lintJob -Timeout 90) {
            $lintOut = @(Receive-Job $lintJob)
            $lintCode = if (("$($lintOut | Select-Object -Last 1)") -match '^LINT_EXIT=(-?\d+)$') { [int]$Matches[1] } else { 0 }
            $lintOut | Where-Object { $_ -match 'ERROR|WARN' } | ForEach-Object { Write-Host "[run_list] $_" }
            Remove-Job $lintJob -Force
            if ($lintCode -ne 0) { return "$(Split-Path $s -Leaf) ->   ABORT: route lint failed (route_lint.py under tools/bench; -SkipRouteLint or WWE_SKIP_ROUTE_LINT=1 overrides)$Tag" }
        } else {
            Stop-Job $lintJob; Remove-Job $lintJob -Force
            Write-Host "[run_list] $(Split-Path $s -Leaf): route lint TIMED OUT after 90 s: not refusing the run"
        }
    }
    if ($HarvestPipelines -and "$Extra" -notmatch 'wwe2k14_rdr_dynamic_state') { $Extra = "$Extra --wwe2k14_rdr_dynamic_state=0" }   # S111 DYNSTATE: a harvested list feeds the shipped seed, which holds FULL states (pipeline_seed.py decode_list refuses a list made with per-draw state)
    $loadStart = Get-LoadSnapshot   # lane 302: what else the PC is running when this run starts
    $out = & "$R\tools\run_and_triage.ps1" -WaitSeconds $WaitSeconds -KillAfterWait:(-not $NoKill) -Exe $Exe -Exclusive:($Lock.Mode -eq 'Exclusive') -ExtraArgs "$flags $Extra" 2>&1
    $loadEnd = Get-LoadSnapshot
    $log = ($out | Select-String '=== log: (wwe2k14_\d+)' | ForEach-Object { $_.Matches[0].Groups[1].Value }) -join ','
    if ($HarvestPipelines) {   # S106 PSEED arm e: the run's list is the real keys of the fixed families (UI, post, maps, particles) the census cannot draw yet; read at the run's end, never during it
        $hp = Get-ChildItem -Path (Join-Path $R "out\bench\$work") -Recurse -Filter pipelines.bin -ErrorAction SilentlyContinue | Where-Object { $_.FullName -match 'renderer_pipelines' } | Select-Object -First 1
        if ($hp -and $log) { $hd = Join-Path $R 'out\pipeseed\harvest'; New-Item -ItemType Directory -Force $hd | Out-Null; $hx = (Split-Path (Split-Path ([IO.Path]::GetFullPath($Exe)) -Parent) -Leaf) -replace '[^A-Za-z0-9_.-]', '_'; Copy-Item $hp.FullName (Join-Path $hd ($hx + '_' + ($log -split ',')[0] + '.bin')) -Force;   # S111 TOOLFIX3: exe folder + log number (a log number is per exe folder: a bare number let a later tip exe overwrite an earlier run's bin)
 Write-Host "[run_list] harvested the pipeline list of $log" }
        else { Write-Host '[run_list] -HarvestPipelines: no stored pipeline list found (the store is off, or the run wrote none)' }
    }
    if ($log -match '^wwe2k14_\d+$') {   # S108 OPT: the run's save-options line, for tools\bench\run_read.py (it prints it at the top; second line = the exe folder the log is in)
        try {
            $rs = Join-Path $R 'out\harness\run_save'; New-Item -ItemType Directory -Force -Path $rs | Out-Null
            [IO.File]::WriteAllText((Join-Path $rs "$log.txt"), "$saveLine`n$(Split-Path ([IO.Path]::GetFullPath($Exe)) -Parent)`n", [Text.UTF8Encoding]::new($false))
        } catch { }
    }
    $exit = Get-RunExitColumn $out   # S105 H review F1: anchored, case-sensitive
    $fail = ($out | Select-String 'script FAILED|\]\[crash\]|\[rdr\]\[live\] WARN pace_game|device lost|Failed to await|run log number MISMATCH' | Select-Object -First 2 | ForEach-Object { $_.Line.Substring(0, [Math]::Min(160, $_.Line.Length)) }) -join ' | '
    $pass = Get-RunPassWord $out $exit $fail   # S105 H: a crash / script FAILED / non-zero exit is never PASS
    $tri = ''
    if (-not $NoTriage) {
        # case-sensitive: $exit also collects game log lines that merely contain "still" / "aborted"
        $bad = $fail -or -not $log -or ($exit -cnotmatch 'EXITED after [\d.,]+s, exit code 0\b') -or ($exit -cmatch 'STILL RUNNING after|KILLED after|ABORT:')
        if ($bad) {
            $going = ($exit -cmatch 'STILL RUNNING after') -and ($exit -cnotmatch 'KILLED after')  # -NoKill
            $tri = if ($log -match '^wwe2k14_(\d+)$') { '  [triage] ' + (Get-RunTriage $Matches[1] (Split-Path $Exe -Parent) -NoSave:$going) }
                   elseif ($log) { '  [triage] not run: several logs for one run (' + $log + ')' }
                   else { '  [triage] not run: no log' }
            # Fixer (review finding 7): triage.py bounds a GPU reset's window by the neighbouring logs' times, which
            # overlap in shared mode (the 2nd/3rd run of a batch lose most of their window): say so on the line.
            if ($Lock.Mode -eq 'Shared' -and $log) { $tri += ' (shared run: GPU-reset/event matching unreliable; rerun -Exclusive to confirm)' }
        }
    }
    $line = "$(Split-Path $s -Leaf) -> $log  $exit$pass  $fail"
    if ($Tag) { $line = $line.TrimEnd() + $Tag }
    # Session 61: the run's shader storage, before the next run's mirror replaces it.
    if ($KeepShaderStorage) {
        $src = "$R\out\bench\$Work\cache\shaders\shareable"
        if (Test-Path -LiteralPath $src) {
            $dst = Join-Path $KeepShaderStorage ("{0}_{1}" -f $(if ($log) { $log -replace ',', '+' } else { 'nolog' }), [IO.Path]::GetFileNameWithoutExtension($s))
            robocopy $src $dst /E /NFL /NDL /NJH /NJS | Out-Null
            $line = $line.TrimEnd() + "  [shaders kept: $dst]"
        }
    }
    # Session 29: what the script checked + a contact sheet of its screenshots (tools\harness\run_verdict.py), shown
    # under the result line with Write-Host by the callers below: scripts that parse run_list's output never see it.
    $script:RunListChecks = ''
    if ($log -match '^wwe2k14_(\d+)$') {
        try {
            $v = & py "$R\tools\harness\run_verdict.py" $Matches[1] --exe-dir (Split-Path $Exe -Parent) 2>&1 | Select-Object -Last 1
            if ("$v".Trim()) { $script:RunListChecks = '    ' + ("$v".Trim() -replace '->', '>') }
        } catch { }
    }
    # Session 101 lane 302: the run record of what else ran (out\harness\run_load\<log>.txt) + one line under the result
    $loadNote = Save-RunLoad $log $loadStart $loadEnd
    if ($loadNote) { $script:RunListChecks = if ($script:RunListChecks) { "$script:RunListChecks`n$loadNote" } else { $loadNote } }
    return "$line$tri"
}

# 'exclusive' / 'shared' when this process runs inside a live holder's run-lock hold (the holder's token is in the
# environment, as runlock.ps1's re-entry sees it); '' otherwise.
function Get-RunListHold {
    $tok = $env:WWE2K14_RUNLOCK_TOKEN
    if (-not $tok) { return '' }
    $cur = Read-RunLockJson $script:RunLockFile
    if ($cur -and $cur.token -eq $tok -and (Test-RunLockOwnerAlive $cur)) { return 'exclusive' }
    foreach ($sl in (Get-RunLockSlots)) {
        if ($sl.Rec -and $sl.Rec.token -eq $tok -and (Test-RunLockOwnerAlive $sl.Rec)) { return 'shared' }
    }
    return ''
}

function Write-RunListFile([string]$Path, [string]$Text) {
    $tmp = "$Path.tmp"
    [IO.File]::WriteAllText($tmp, $Text, [Text.UTF8Encoding]::new($false))
    [IO.File]::Move($tmp, $Path, $true)
}

# Takes script claim file $Path: created with CreateNew, so it fails when the file exists and two workers (or the
# parent's reservations and a worker) never take the same script. -> $true when this call created it.
function New-RunListClaim([string]$Path, [string]$Text) {
    try { $fs = [IO.File]::Open($Path, [IO.FileMode]::CreateNew, [IO.FileAccess]::Write, [IO.FileShare]::None) }
    catch { return $false }
    try { $b = [Text.Encoding]::UTF8.GetBytes($Text); $fs.Write($b, 0, $b.Length) } catch { } finally { $fs.Dispose() }
    return $true
}

# ---- task L1: a -Parallel worker (started by the parent below; never called by hand) ----
if ($WorkerId -gt 0) {
    $job = [IO.File]::ReadAllText((Join-Path $WorkerDir 'job.json')) | ConvertFrom-Json
    $Extra = "$($job.extra)"; $Data = "$($job.data)"; $WaitSeconds = [int]$job.wait; $Exe = "$($job.exe)"
    $NoKill = [switch][bool]$job.nokill; $NoTriage = [switch][bool]$job.notriage; $SkipRouteLint = [switch][bool]$job.skiproutelint
    $Step30 = [switch][bool]$job.step30
    $HarvestPipelines = [switch][bool]$job.harvest   # S106 PSEED fix F6: carried into the worker (it was dropped: a parallel run never harvested, silently)
    $Visible = [switch][bool]$job.visible; $Foreground = [switch][bool]$job.foreground; $Windowed = [switch][bool]$job.windowed
    $KeepShaderStorage = "$($job.keep_shaders)"
    $items = @($job.items)
    $first = $WorkerId - 1   # the parent reserved this item for this worker (claim_<first>.txt) before starting it
    $names = ($items | ForEach-Object { Split-Path "$($_.script)" -Leaf }) -join ','
    $lockName = "run_list -Parallel worker $WorkerId of $($job.n) (parent pid $($job.parent)): $names $Extra"
    $lockName = $lockName.Substring(0, [Math]::Min(200, $lockName.Length))
    try { $lock = Enter-RunLock -Name $lockName -Mode Shared }
    catch {
        Write-RunListFile (Join-Path $WorkerDir "line_$first.txt") "$(Split-Path "$($items[$first].script)" -Leaf) ->   ABORT: $($_.Exception.Message)"
        exit 1
    }
    try {
        if ($lock.Reentrant -or $lock.Mode -ne 'Shared') {
            # Cannot happen (the parent starts workers without a run-lock token), but never run side by side in a hold.
            Write-RunListFile (Join-Path $WorkerDir "line_$first.txt") "$(Split-Path "$($items[$first].script)" -Leaf) ->   ABORT: worker $WorkerId re-entered a $($lock.Mode) hold instead of taking its own shared slot"
            exit 1
        }
        $work = "userdata_work_s$($lock.Slot)"
        Write-RunListFile (Join-Path $WorkerDir "worker_$WorkerId.slot") "$($lock.Slot)"
        Write-Host "[run_list] worker $WorkerId of $($job.n): run lock shared slot $($lock.Slot), user data out\bench\$work"
        $i = $first
        while ($i -ge 0) {
            $it = $items[$i]
            Write-Host "[run_list] worker ${WorkerId}: script $($i + 1) of $($items.Count): $($it.script) $($it.extra)"
            $line = @(Invoke-RunListScript "$($it.script)" "$($it.extra)" $lock $work "  [slot $($lock.Slot)]")
            # Session 29: the checks line first (the parent prints a script's result when its line file appears).
            if ($script:RunListChecks) { Write-RunListFile (Join-Path $WorkerDir "checks_$i.txt") $script:RunListChecks }
            Write-RunListFile (Join-Path $WorkerDir "line_$i.txt") "$($line[-1])"
            Write-Host "[run_list] worker ${WorkerId}: $($line[-1])"
            # Next: the first script nobody has taken yet (claim_<j>.txt created atomically: CreateNew).
            $i = -1
            for ($j = 0; $j -lt $items.Count; $j++) {
                $claim = Join-Path $WorkerDir "claim_$j.txt"
                if (Test-Path -LiteralPath $claim) { continue }
                if (New-RunListClaim $claim "worker $WorkerId") { $i = $j; break }
            }
        }
    } finally { Exit-RunLock $lock }
    exit 0
}

# ---- task L1: the -Parallel parent ----
function Invoke-RunListParallel {
    $all = @($Scripts)
    $n = [Math]::Min($Parallel, $all.Count)
    $dir = Join-Path $R ("out\harness\run_list\par_{0}_{1}" -f (Get-Date).ToString('yyyyMMdd_HHmmss_fff'), $PID)
    [void][IO.Directory]::CreateDirectory($dir)
    $items = @(for ($i = 0; $i -lt $all.Count; $i++) {
        [ordered]@{ i = $i; script = "$($all[$i])"; extra = $(if ($i -lt @($ScriptExtras).Count) { "$($ScriptExtras[$i])" } else { '' }) } })
    $job = [ordered]@{ n = $n; extra = $Extra; data = $Data; wait = $WaitSeconds; nokill = [bool]$NoKill;
        notriage = [bool]$NoTriage; skiproutelint = [bool]$SkipRouteLint; exe = $Exe; parent = $PID; items = $items; step30 = [bool]$Step30; harvest = [bool]$HarvestPipelines;
        visible = [bool]$Visible; foreground = [bool]$Foreground; windowed = [bool]$Windowed;
        keep_shaders = $KeepShaderStorage }
    Write-RunListFile (Join-Path $dir 'job.json') ($job | ConvertTo-Json -Depth 5)
    Write-Host "[run_list] -Parallel ${n}: $($all.Count) scripts, up to $n at once, each worker in its own shared run-lock slot (work folder $dir)"
    $t0 = Get-Date
    # Fixer (review finding 3): every worker's first script is reserved BEFORE any worker starts (CreateNew, as the
    # workers' own claims), so a worker that finishes its first script quickly can never take a script reserved for
    # a worker not started yet (which would run it a second time in another slot).
    for ($k = 1; $k -le $n; $k++) {
        if (-not (New-RunListClaim (Join-Path $dir "claim_$($k - 1).txt") "worker $k (reserved at start)")) {
            "ABORT: could not reserve script $k in $dir (claim_$($k - 1).txt exists already); nothing started"; return
        }
    }
    $workers = @()
    for ($k = 1; $k -le $n; $k++) {
        $psi = [System.Diagnostics.ProcessStartInfo]::new('pwsh')
        foreach ($a in @('-NoProfile', '-File', "$R\tools\bench\run_list.ps1", '-WorkerDir', $dir, '-WorkerId', "$k")) { $psi.ArgumentList.Add($a) }
        $psi.UseShellExecute = $false; $psi.RedirectStandardOutput = $true; $psi.RedirectStandardError = $true
        $psi.WorkingDirectory = $R
        [void]$psi.Environment.Remove('WWE2K14_RUNLOCK_TOKEN')   # each worker queues for its own slot
        $p = [System.Diagnostics.Process]::Start($psi)
        # This process stopped -> its workers (and the games they started, which are in the same job) stop. Not with
        # -NoKill: a game that outlives -WaitSeconds is meant to keep running after the list (the job would end it).
        if (-not $NoKill) { $null = Add-RunLockKillOnExit $p }
        $workers += [pscustomobject]@{ K = $k; P = $p; Out = $p.StandardOutput.ReadToEndAsync(); Err = $p.StandardError.ReadToEndAsync(); Said = $false }
    }
    $done = @{}
    while ($true) {
        $alive = @($workers | Where-Object { -not $_.P.HasExited })
        foreach ($w in $workers) {
            $sf = Join-Path $dir "worker_$($w.K).slot"
            if (-not $w.Said -and (Test-Path -LiteralPath $sf)) {
                Write-Host ("[run_list] worker {0} took shared slot {1} after {2:N0} s" -f $w.K, ([IO.File]::ReadAllText($sf)), ((Get-Date) - $t0).TotalSeconds)
                $w.Said = $true
            }
        }
        for ($i = 0; $i -lt $all.Count; $i++) {
            $lf = Join-Path $dir "line_$i.txt"
            if (-not $done[$i] -and (Test-Path -LiteralPath $lf)) {
                $done[$i] = $true
                Write-Host ("[run_list] {0} of {1} done after {2:N0} s: {3}" -f $done.Count, $all.Count, ((Get-Date) - $t0).TotalSeconds, ([IO.File]::ReadAllText($lf) -replace '->', '>'))
            }
        }
        if (-not $alive.Count) { break }
        Start-Sleep -Milliseconds 1000
    }
    foreach ($w in $workers) {
        $w.P.WaitForExit()
        $txt = $w.Out.Result
        if ($w.Err.Result) { $txt += "`n--- stderr ---`n" + $w.Err.Result }
        try { Write-RunListFile (Join-Path $dir "worker_$($w.K).log") "$txt" } catch { }
    }
    Write-Host ("[run_list] -Parallel {0}: {1} scripts in {2:N1} s wall; result lines in input order:" -f $n, $all.Count, ((Get-Date) - $t0).TotalSeconds)
    for ($i = 0; $i -lt $all.Count; $i++) {
        $lf = Join-Path $dir "line_$i.txt"
        $claim = Join-Path $dir "claim_$i.txt"
        if (Test-Path -LiteralPath $lf) {
            ([IO.File]::ReadAllText($lf)).TrimEnd("`r", "`n")
            $cf = Join-Path $dir "checks_$i.txt"   # Session 29 (Write-Host: not part of the output callers parse)
            if (Test-Path -LiteralPath $cf) { Write-Host ([IO.File]::ReadAllText($cf)).TrimEnd("`r", "`n") }
        }
        elseif (Test-Path -LiteralPath $claim) {
            $who = ([IO.File]::ReadAllText($claim) -replace ' \(.*$', '').Trim()
            "$(Split-Path $all[$i] -Leaf) ->   ABORT: $who ended without a result line for it (see $dir\$($who -replace '^worker ', 'worker_').log)"
        } else { "$(Split-Path $all[$i] -Leaf) ->   ABORT: not run (every worker ended before reaching it; see $dir)" }
    }
}

# ---- the list ----
if ($Parallel -lt 1 -or $Parallel -gt $script:RunLockMaxShared) { "ABORT: -Parallel must be 1..$($script:RunLockMaxShared) (the shared slots), got $Parallel"; exit 2 }
if ($Parallel -gt 1 -and $Exclusive) { "ABORT: -Parallel $Parallel runs games side by side in shared slots; -Exclusive (timed runs) never runs next to another game: use one or the other"; exit 2 }
if (@($ScriptExtras).Count -and @($ScriptExtras).Count -ne @($Scripts).Count) { "ABORT: -ScriptExtras has $(@($ScriptExtras).Count) entries for $(@($Scripts).Count) scripts (one per script, '' for none)"; exit 2 }
# S109 WARM: -Exe tip | tip-stream -> the tip's current exe (built now if the warm build did not run), resolved here in the parent, so -Parallel workers get the path.
$script:RunListTip = $false
if (Test-RunListTipName $Exe) {
    $tipR = Resolve-RunListTipExe $Exe "$R\tools\exe\tip_exe.ps1" $ForCommit
    foreach ($l in $tipR.Lines) { Write-Host "[run_list] $l" }
    if ($tipR.Abort) { "ABORT: $($tipR.Abort)"; exit 2 }
    Write-Host "[run_list] -Exe $Exe -> $($tipR.Exe)"
    $Exe = $tipR.Exe; $script:RunListTip = $true
}
# Session 14 (run 1019): a list passed through `pwsh -File` arrives as ONE string ('a.txt','b.txt'); the game then got a
# script path that does not exist, no launch flag, and played the attract demo for 400 s. Refuse missing scripts.
# Relative paths are tried from the current folder and from the exe folder (the game resolves them from there; regress
# passes ..\..\..\tools\...).
function Resolve-RunListScript([string]$Path) {
    if (Test-Path -LiteralPath $Path -PathType Leaf) { return $Path }
    if ([IO.Path]::IsPathRooted($Path)) { return $null }
    $fromExe = Join-Path (Split-Path -Parent $Exe) $Path
    if (Test-Path -LiteralPath $fromExe -PathType Leaf) { return $fromExe }
    return $null
}
# S109 SCENE: a `scene:` request / NAME.scene file is lowered to a route first (tools\run\scene.py); a refusal ends the call with its reason.
$sceneScripts = @()
foreach ($s in @($Scripts)) {
    $lowered = Resolve-RunListScene "$s" $Exe $Data
    if ("$lowered" -like 'ABORT:*') { $lowered; exit 2 }
    if ("$lowered" -ne "$s") { Write-Host "[run_list] scene request -> $lowered" }
    $sceneScripts += $lowered
}
$Scripts = @($sceneScripts)
foreach ($s in @($Scripts)) {
    if (-not (Resolve-RunListScript "$s")) {
        "ABORT: input script not found: $s (several scripts through pwsh -File arrive as one string: call run_list.ps1 with & from PowerShell, or one script per call)"; exit 2
    }
}
# Session 37 (runs 2588 / 2589): 'tools\input_scripts\short\X.txt' passed the check above from the repo folder, but the
# game opens a relative path from the exe folder ("can't open script") and played the attract demo. Hand the game the
# absolute path of the file the check found.
$Scripts = @(foreach ($s in @($Scripts)) { (Resolve-Path -LiteralPath (Resolve-RunListScript "$s")).Path })
# Session 89 (scene routes carry their own setup): a header line (first 40 lines) "# harness: flags --a=1 --b=2" (several
# lines add up; values without spaces) puts those flags at the front of the script's -ScriptExtras entry. A flag the
# caller sets itself (-ScriptExtras entry or -Extra) is left out of the header's: a flag given twice makes CLI11 drop
# every later startup flag (LESSONS). Printed per run: "[run_list] <script>: header flags ...".
$runListHeaderMerged = @(); $runListHeaderAny = $false
for ($i = 0; $i -lt @($Scripts).Count; $i++) {
    $ownExtra = if ($i -lt @($ScriptExtras).Count) { "$(@($ScriptExtras)[$i])" } else { '' }
    $callerFlags = "$ownExtra $Extra"
    $hdrLines = @(Get-Content -LiteralPath @($Scripts)[$i] -TotalCount 40 | Select-String -Pattern '^#\s*harness:\s*flags\s+(.+)$' | ForEach-Object { $_.Matches[0].Groups[1].Value.Trim() })
    $hdrAdd = @()
    # (review: only --flag tokens, and one per flag name - the last one wins - so a header can never pass a flag twice.)
    $hdrTokens = [ordered]@{}
    foreach ($tok in @(($hdrLines -join ' ') -split '\s+' | Where-Object { $_ })) {
        if ($tok -notmatch '^--[\w.]+') { Write-Host "[run_list] $(Split-Path -Leaf @($Scripts)[$i]): header token '$tok' ignored (not a --flag)"; continue }
        $hdrTokens[($tok -split '=', 2)[0]] = $tok
    }
    foreach ($tok in @($hdrTokens.Values)) {
        $fname = ($tok -split '=', 2)[0]
        if ($callerFlags -match "(^|\s)$([regex]::Escape($fname))(=|\s|$)") {
            Write-Host "[run_list] $(Split-Path -Leaf @($Scripts)[$i]): header flag $tok left out (the caller sets $fname)"; continue
        }
        $hdrAdd += $tok
    }
    if ($hdrAdd.Count) { $runListHeaderAny = $true; Write-Host "[run_list] $(Split-Path -Leaf @($Scripts)[$i]): header flags $($hdrAdd -join ' ')" }
    $runListHeaderMerged += "$(($hdrAdd -join ' ')) $ownExtra".Trim()
}
if ($runListHeaderAny) { $ScriptExtras = $runListHeaderMerged }
# Session 14 (load_times runs 1024-1027 without a launch flag sat at the main menu): a route whose header says
# "Use with --wwe2k14_launch" needs a --wwe2k14_launch= flag in -Extra or its -ScriptExtras entry.
for ($i = 0; $i -lt @($Scripts).Count; $i++) {
    $head = (Get-Content -LiteralPath (Resolve-RunListScript "$(@($Scripts)[$i])") -TotalCount 16) -join "`n"
    $flags = "$Extra $(if ($i -lt @($ScriptExtras).Count) { @($ScriptExtras)[$i] })"
    if ($head -match 'Use with --wwe2k14_launch' -and $flags -notmatch '--wwe2k14_launch=') {
        "ABORT: $(Split-Path -Leaf "$(@($Scripts)[$i])") says 'Use with --wwe2k14_launch' but no --wwe2k14_launch= flag was given"; exit 2
    }
    # Session 15 (runs 1093 / 1094): a flag with an empty value ('--x=') made the game start without its input script
    # (title screen, then the attract demo). Refuse it; give the setting a value that means "none" instead.
    if ($flags -match '(^|\s)(--[\w.]+=)(\s|$)') {
        "ABORT: empty flag value '$($Matches[2])' (the game then loses its other flags, e.g. the input script): give it a value"; exit 2
    }
}

# S111 TRACEGUARD (2026-11-28: run 7363 passed --wwe2k14_trace to the play exe, which ignores it: a wasted diagnosis run): a trace flag needs
# the coverage build (out\build\win-amd64-coverage*, tools\build.ps1 -Preset win-amd64-coverage-off); refuse it on any other exe. A guard:
# it stands in for the flag being rejected by the exe itself (a non-coverage exe could refuse to start with it instead of warning).
if ("$Extra" -match '--wwe2k14_trace=' -and $Exe -notmatch 'coverage') {
    "ABORT: --wwe2k14_trace needs the coverage build (pass -Exe out\build\win-amd64-coverage-off\wwe2k14.exe; build it with tools\build.ps1 -Preset win-amd64-coverage-off); this exe ignores the trace: $Exe"; exit 2
}

# S103 H3 (audit section 2: run 15 ran an exe built before the fix merged): refuse an exe built before HEAD's code. tools\bench\exe_vs_head.py reads the commit the
# exe was built at (the stamp header beside it, confirmed inside the exe's bytes) and diffs it against HEAD over the code paths (src, config, patches, CMakeLists.txt);
# docs / tools commits do not count. An exe it cannot date (no stamp beside it: a bisect snapshot, a copied exe) only warns; bisect exes are exempt (they are old on
# purpose). Override: -AllowStaleExe or WWE_ALLOW_STALE_EXE=1 (the reason is printed either way).
if (-not $WorkerDir -and -not (Test-RunListBisectExe $Exe)) {   # S106 G2LF: was -notmatch '\\bisect\\' (skipped the guard for an out\exe folder named bisect)
    # S106 G2L: an exe under out\exe\ is judged against -ForCommit (else the commit its exe_info.json names), never HEAD; cannot-tell is an ABORT there.
    $exeKind = Get-RunListExeKind $Exe $R
    $wantArgs = @(Get-RunListWantArgs $exeKind $ForCommit -Tip:$script:RunListTip)
    $evh = & py -I "$PSScriptRoot\exe_vs_head.py" --exe $Exe --repo $R @wantArgs 2>&1 | Out-String
    $evhCode = $LASTEXITCODE
    $evhAllow = [bool]($AllowStaleExe -or $env:WWE_ALLOW_STALE_EXE -eq '1')
    $evhVerdict = Get-RunListGuardVerdict $exeKind $evhCode $evhAllow
    if ($evhVerdict -eq 'allowed') { Write-Host "[run_list] stale exe ALLOWED ($(if ($AllowStaleExe) { '-AllowStaleExe' } else { 'WWE_ALLOW_STALE_EXE=1' })): $($evh.Trim())" }
    elseif ($evhVerdict -eq 'abort') { "ABORT: $($evh.Trim())"; exit 2 }
    elseif ($evhVerdict -eq 'warn') { Write-Host "[run_list] exe age: $($evh.Trim())" }
}
# Fixer (review finding 5): an exe built before the per-run log number (no "run log number" string, e.g. the
# coverage build of 10:04 or an old bisect snapshot) rescans for the newest log whenever it names a capture, CSV or
# coverage folder, so it must not run next to other games: take the lock exclusively for it.
$listMode = if ($Exclusive -or $Alone) { 'Exclusive' } else { 'Shared' }   # S106 C5: -Alone is exclusive too
if (-not $Exclusive -and -not $Alone -and -not (Test-RunLockExeSharedSafe $Exe)) {
    Write-Host "[run_list] $Exe does not log 'run log number' (built before the per-run log number): running EXCLUSIVE, not shared"
    $listMode = 'Exclusive'
}
if ($Parallel -gt 1) {
    $held = Get-RunListHold
    $why = if ($Alone) { "-Alone: one game, and nothing else on the PC" }   # S106 C5
           elseif ($listMode -eq 'Exclusive') { "this exe cannot run shared (see above)" }
           elseif ($held) { "this call runs inside a caller's $held run-lock hold (regress, bisect, runlock.ps1 run ...), which its games share" }
           else { $null }
    if ($why) { Write-Host "[run_list] -Parallel ${Parallel}: running the scripts ONE AT A TIME instead: $why" }
    elseif (-not @($Scripts).Count) { Write-Host "[run_list] -Parallel ${Parallel}: no scripts"; return }
    else { Invoke-RunListParallel; return }
}
try { $lock = Enter-RunLock -Name "run_list $(($Scripts | ForEach-Object { Split-Path $_ -Leaf }) -join ',') $Extra" -Mode $listMode -Alone:$Alone -AloneRunMinutes ([Math]::Max(15, [Math]::Ceiling(@($Scripts).Count * $WaitSeconds / 60.0) + 5)) }   # S106 C5: the pause lasts the whole list
catch { "ABORT: $($_.Exception.Message)"; exit $(if ("$($_.Exception.Message)" -match '^alone: NO') { 3 } else { 1 }) }   # S106 C5: exit 3 = could not be alone (nothing ran)
try {
$work = if ($lock.Mode -eq 'Shared') { "userdata_work_s$($lock.Slot)" } else { 'userdata_work' }
Write-Host "[run_list] run lock $($lock.Mode.ToLowerInvariant())$(if ($lock.Slot) { " slot $($lock.Slot)" }), user data out\bench\$work"
if ($lock.PSObject.Properties['Alone'] -and $lock.Alone) { Write-Host $lock.Alone.YesLine }   # S106 C5
$k = 0
foreach ($s in $Scripts) {
    $se = if ($k -lt @($ScriptExtras).Count) { "$($ScriptExtras[$k])" } else { '' }
    $k++
    @(Invoke-RunListScript $s $se $lock $work)
    if ($script:RunListChecks) { Write-Host $script:RunListChecks }   # Session 29: under the result line
    if ($lock.PSObject.Properties['Alone'] -and $lock.Alone) { Write-Host (Format-RunLockAloneLine $lock) }   # S106 C5: what the sampler saw during this script
}
} finally { Exit-RunLock $lock }

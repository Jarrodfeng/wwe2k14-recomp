# S115 SLOTPC review: a launcher (or a game exe, which hands off to the launcher when it gets no flags) started by a test names a TEST save
# folder, never Documents\wwe2k14: since save slots the launcher moves the save it finds in its save folder into a save slot, and the game
# with no --user_data_root plays the real save. Assert-TestSave ends the script (exit 2) when the args line names none.
#   . "$PSScriptRoot\test_save.ps1"; Assert-TestSave $Exe $ArgsLine
function Assert-TestSave([string]$Exe, [string]$ArgsLine) {
    if ($ArgsLine -match '--user-data\s+\S' -or $ArgsLine -match '--user_data_root=\S') { return }
    foreach ($m in [regex]::Matches($ArgsLine, '(?:--settings\s+|--wwe2k14_settings_file=)("[^"]+"|\S+)')) {
        $f = $m.Groups[1].Value.Trim('"')
        if ((Test-Path -LiteralPath $f) -and ((Get-Content -LiteralPath $f -Raw) -match '"user_data_dir"\s*:\s*"[^"]+"')) { return }
    }
    Write-Output ("REFUSED: $(Split-Path -Leaf $Exe) $ArgsLine names no test save folder (--user-data DIR, --user_data_root=DIR, or a " +
                  "settings file with user_data_dir): it would read the real save folder and move the save there into a save slot")
    exit 2
}

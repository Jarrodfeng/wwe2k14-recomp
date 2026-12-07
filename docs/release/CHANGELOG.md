# Changelog

## v0.5.4.3

**v0.5.4.3: a mini hotfix. The move of your save into slot 1 now works even when Windows will not let the launcher move the folder.**

### PC

- **"Your save could not be moved into a save slot ... (Access denied)" with nothing running.**
  What you saw: on v0.5.4.2 the launcher kept your save where it was (PLAY and EXPORT worked), but the move into slot 1 failed at every
  start, even with no other program open. Cause: Windows refuses to move a folder while any program merely reads a file inside it, and
  some read Documents in the background without showing a window (Windows Search indexing, the antivirus). Fix: when Windows refuses the
  move, the launcher copies your save into slot 1 instead, checks the copy byte for byte, then removes the old files. If Windows will not
  let it remove them yet, they stay where they are, marked as an old copy: nothing plays them or moves them again, and the launcher tries
  again quietly at a later start. Checked with tests that hold a real file open inside a save folder; not seen on the player's PC.

### Android

- The same save-move code; nothing else changes on phones.

## v0.5.4.2

**v0.5.4.2: a hotfix. A save that could not be moved no longer locks you out of the launcher, entrances run at 60 again on phones that hold 60, the game no longer waits on my renderer at the end of every frame, and phone reports read better.**

### PC

- **Locked out of the launcher after "YOUR SAVE WAS NOT MOVED"** (v0.5.4 and v0.5.4.1).
  What you saw: on the first start with save slots, the launcher could not move your save into slot 1 ("Access denied" in Documents), and
  after that every PLAY was refused; EXPORT did not work either. Cause: Windows will not move a folder while another program has a file or
  folder inside it open (a File Explorer window inside the save folder, OneDrive / Google Drive / Dropbox, an antivirus). The launcher put
  your save back, but then wrongly refused every start. Fix: a move Windows refuses is put back whole, and PLAY, QUICK MATCH and the rest
  play your save where it is, as in v0.5.3. EXPORT works on it too. Save slots switch on once the move succeeds, and the message names what
  most likely held the folder (the game still running, Windows' Controlled folder access, or another program). Checked with tests that hold
  a real file open in a save folder; not seen on the player's PC.
- **Exports never come out short:** a save file another program was holding is now named in the message, never packed short into a zip
  that looks whole.

### Android

- **Entrances stuck at 30 fps on phones that hold 60** (v0.5.4.1).
  What you saw: every entrance dropped to 30 fps a few seconds in, on phones that run it at 60. Cause: v0.5.4.1's entrance sync counted
  normal frame-to-frame wobble as falling behind the music, and it also started counting during the loading card before the entrance
  began. Fix: early frames now cancel late ones, and the count starts with the entrance itself. A phone that holds 60 keeps 60, and a
  phone that really falls behind still switches to the game's own 30 to stay with the music. Checked with a timing test on my PC; not seen
  on a phone yet.
- **Phone reports:** time with the app in the background no longer shows up as a long freeze, and each thread's line now shows how often
  it was waiting for a free CPU core (this tells me where a phone's time goes).

### Both

- **The game no longer waits on my renderer every frame.**
  At every frame's end, the game's render thread built my renderer's whole picture record before letting the game go on to the next frame,
  so the game's update threads sat idle for that time. On a low-end phone that was about 11 ms of every heavy frame. Now the game is let go
  first, and the record is built while the render thread would be waiting anyway. Expect smoother matches on weaker phones and PCs; on a
  fast PC the difference is small. Checked in one run on my PC (two entrances, a match, the finish and the victory, every frame's record
  built after the game's release); not measured on a phone yet. If anything looks wrong
  (a frame that mixes two moments), add `--wwe2k14_record_after_release=false` in Settings -> Advanced (extra flags) and please send a report.
- **Frame stats leave out time that is not the game's** (the app in the background, my test tools' pauses), so the frame rates, hitches
  and slow-frame lines in logs and reports describe the game only.

## v0.5.4.1

**v0.5.4.1: a hotfix for phones. The game starts again on Mali-G57 phones, menu text and textures are clean on phones without BC textures, entrances stay with their music on slower phones, and matches use two CPU cores.**

Your reports from GitHub since v0.5.2, read log by log. Each entry says how I checked it, and where it says "not seen on a phone yet" I mean it. If something still looks wrong, please send it with Report a problem.

### Android

- **The game would not start on many Mali-G57 phones** (Itel P55 5G, Infinix, vivo and others, since v0.5.3).
  What you saw: the game closed right at start, before the title. Cause: since v0.5.3 every phone built a very large GPU texture converter at
  every start; the Mali-G57's older driver failed it after about 5 seconds and left the app unable to start its threads, and on other phones
  that build used up to 3 GB while it ran. Fix: that converter is gone (next entry). Read from your logs and from my code; not seen on such a
  phone yet.
- **Broken menu text and textures on phones without BC textures** (most Mali and some other phones: letters with pieces missing, an "O" that
  reads as "C", blocky squares). Cause: the same GPU converter produced wrong blocks on those phones. Fix: textures are converted on the CPU
  instead, spread over the phone's cores below the game's own priority, and saved on the phone, so each texture is converted once, ever, and
  later starts and loads read it straight back. The first time a texture shows outside a loading screen, a soft version stands in for a moment.
  Checked on 1.6 million of the game's own texture blocks on my PC; not seen on a Mali phone yet.
- **Entrances out of sync with their music on slower phones.**
  What you saw: the wrestler falling behind his music and titantron during an entrance. Cause: the game times an entrance by counting frames,
  so a phone that could not hold 60 let the picture fall behind the music (about 6 seconds over a minute at 54 fps). Fix: such an entrance
  drops to the game's own 30 fps entrance cadence, as on the Xbox 360, and stays with the music; a phone that holds 60 keeps 60. Checked with
  a timing test on my PC; not seen on a phone yet.
- **Crackling audio on busy phones:** the game's audio threads now run at Android's audio priority, and the sound buffer is a little larger
  (64 ms). Phone reports now include an Audio section that shows any gaps.
- **Matches use two CPU cores:** one core prepares the next frame while another draws the current one (phones with 4 or more cores). On a
  mid-range phone's measured timings that is about a third less frame time; not measured on a phone yet.
- **Fewer wake-ups, less heat:** a timing thread that woke up to about 1,900 times a second now wakes once per screen refresh.
- **Shaders built on your phone are saved right away** (at start and after each load), not 30 seconds into play, so a phone that closes the
  game early keeps them for the next start.
- **Everything else in v0.5.4 still applies.**

### PC

- **Matches use two CPU cores here too:** one core prepares the next frame while another draws the current one (PCs with 4 or more cores).
  It helps most where one core was the limit (laptops and older desktops); not measured on a PC yet. If a match feels worse than in v0.5.4,
  add `--wwe2k14_rdr_host_split=false` in Settings -> Advanced (extra flags) and please send a report.
- **Shaders built on your PC are saved right away** (at start and after each load), as on phones.

## v0.5.4

**v0.5.4: save slots with export and import (your created superstars, arenas, logos, songs and titantrons in one zip, PC and phone), the TRON EDITOR, and cooler, steadier phones.**

Your requests and reports since v0.5.3. Each entry says how I checked it, and where it says "not seen in game yet" I mean it. If something still looks wrong, please send it with Report a problem.

### New

- **Save slots, on PC and phone.**
  Up to 10 saves, each with its own created superstars, arenas, logos and progress. PLAY starts the active one, and its name shows under
  PLAY GAME. The new SAVES page renames, duplicates, deletes (a second click) and makes new empty slots; settings, controls and achievements
  are shared by all of them. The first time you open the launcher, your current save moves into slot 1: every file is checked byte for byte,
  and if anything does not match, it is put back where it was. Checked in game: the game made its new save in slot 2 and left slot 1 exactly
  as it was. The PC SAVES page checked by screenshot; the phone's not seen on a phone yet.
- **Export and import a save.**
  EXPORT makes a plain .zip of a slot: the save, its extra logos, the custom entrance songs and custom titantrons its superstars use, and the
  list of DLC packs it needs. IMPORT puts a zip into the slot you pick (a slot in use is backed up first). The same zip works on PC and phone.
  A save that needs DLC you do not have still imports: the slot lists the missing packs and PLAY warns you. If an imported song or titantron
  uses a number your own files already use for something else, the imported one gets a free number, the save is updated to match, and the
  import tells you which ones moved. Not in the zip: DLC packs and imported superstars (everyone brings their own). Tested with my own test
  saves (export and import byte for byte, a clash renumbered); a real PC to phone import not tried yet.
- **TRON EDITOR** (launcher: under ARENA VIEWER, on PC and phone).
  Pick an arena and a titantron and see it on the stage's screens, with the screens' picture sheets in the bottom bar, each screen outlined
  and named (TITANTRON, MINITRON ...). Your created arenas are there too, with their era look, paint and logos. The camera stands at the ring
  and frames the stage.
- **The Arena Viewer** lists your created arenas, and draws hair cards (beards, boas) and texture filtering the way the game does.

### Fixed

- **Wrestlers' skin lighting in SmackDown and No Way Out.**
  Cause: my renderer set the arena light's falloff to zero where the game uses its own value; the skin there is now a little brighter, as the
  game draws it. Built from the game's code, not seen by eye yet.
- **The game started without the launcher plays your active save slot** (instead of starting an empty save).

### Android

- **Cooler and steadier phones.**
  What you saw: phones warming up steadily even when the game was not working hard, and a lower frame rate on some phones (one report: a
  Snapdragon 870 at about 42 fps). Fixes: the phone is told how long each frame's work really takes (it was told the whole frame time, which
  kept its clocks up); a thread that checked for work every millisecond now waits until there is some; timers sleep instead of polling;
  phones that refuse the performance hints the game asks for now run the game's busy threads on the fast cores; when the screen's refresh
  rate does not fit the game's, the phone is asked for its slowest display mode that does. Built from the code; not measured on a phone yet.
- **Save slots, export / import and the TRON EDITOR on phones.** They replace the old SAVES snapshots before PLAY and the old export / import of
  the whole folder; your old snapshots folder is left as it was.
- **Everything above applies on phones too.**

## v0.5.3

**v0.5.3: the crowd on the graphics card, logo limits gone in every creation mode, no more "virus detected" on phones, REMOVE or DELETE for imported superstars, and a long list of memory, freeze and 120 fps fixes.**

Your reports since v0.5.2, including the two fixes from the small v0.5.2.1 hotfix. Each entry says how I checked it, and where it says "not seen in game yet" I mean it. If something still looks wrong, please send it with Report a problem.

### New

- **The crowd runs on the graphics card.**
  The crowd was one of the biggest CPU costs in a match. Posing every fan and sorting them into draws now happens on the GPU: the fans are
  posed once per group (detail level, type, colours) instead of once each, and the GPU picks which fans to draw with the game's own rules
  and draws them in one go. Same crowd, same look, crowd density included. Checked on my PC on RAW at full density and at 70 %, through both
  entrances, the match and the finish, and on my phone: 285 s of a match at 60 fps with no hitches.
- **No more logo limits in Create an Arena and Create a Championship.**
  v0.5.2 lifted the 256x256 logo limit for created superstars; arenas and championships had the same limit (two big or eight small logos,
  never both). Now: any number, mixed freely. An arena or a title within the old limits saves exactly as before; the extra logos are kept in
  a small file of mine. Built from the game's code, not seen in game yet.
- **The Universe logo pickers and the Superstar Threads crowd signs reach all 100 logo slots** (they stopped at 20). Built from the game's
  code, not seen in game yet.
- **REMOVE or DELETE for imported superstars.**
  REMOVE takes a superstar out of the game and keeps his files as a backup, as before. DELETE also clears his own files from the mods folder,
  to the Recycle Bin on PC or the app's removed folder on phones; a file another superstar still uses is kept. In the PC launcher, the phone
  launcher and the Superstar Importer. Checked in the importer's tests, not clicked in a running launcher yet.

### Fixed

- **Defend the Streak (and other long sessions) no longer run out of memory.**
  What you saw: after a long run the game could crash out of memory with RAM to spare. Cause: every wrestler, arena or weapon set the game
  swapped out stayed half in memory. Fix: a released model frees all its data and its slot is reused. Built from the game's code, not seen in
  a long run yet.
- **Created superstars could swap their extra logos** (a fault in v0.5.2's logo lift).
  What you saw: two superstars wearing the same two big logos, each with a different third one, both showed the same third logo. Cause: the
  extra logos were numbered by position, so the two superstars shared one file. Fix: every extra logo gets a number of its own. A superstar
  that already lost a logo to this keeps the other's until you re-apply it in the Paint Tool.
- **Victory freeze frame: the stage wall screens looped the game's own picture.**
  Cause: my renderer decided a screen's movie had stopped when no new frame came for 90 frames; the game keeps it while the movie is
  paused. Fix: the walls follow the game's own movie state. Checked in game on RAW.
- **The front-row floor crowd flickered brighter and darker every frame in entrances** (CM Punk's and others).
  What you saw: at our 60 fps entrances (and the 120 setting) the floor crowd's front row blinked bright and dark every frame. Cause: the
  stage light rigs are authored for the console's 30 fps; at 60 the game's own rig code stepped one frame at a time and swept the floor
  light pools back and forth every frame, which the console never shows. Fix: the entrance light rigs run at the console's 30 fps cadence
  while the camera and wrestlers stay at 60. Checked in game: Punk's floor pools now hold steady (they swept about 2,450 times before).
- **120 fps: the big screen's live picture stepped twice per frame.** At the 120 fps setting the screen's live picture now advances once per
  game frame, as at 60. Checked offline.
- **An alternate attire built from a template was invisible in matches** (first in the v0.5.2.1 hotfix).
- **Fewer short freezes in Royal Rumbles on lower-end PCs:** a memory check that made dozens of allocations while holding the game's memory
  locks, and a crowd file read again every time, are gone.
- **Faster starts when your game files are a disc image (.iso):** about 10 seconds of one CPU core saved per start.

### Faster

- **A lighter load every frame:** a leftover CPU crowd animation nothing drew is gone; shader settings looked up by number instead of by name
  (about 6,000 name checks a frame); arena setup once a frame instead of six times; entrance lighting updates only the parts that change
  (about 1 MB less a frame); arena screen videos convert their colours on the graphics card.
- **Groundwork for reusing unchanged draws:** the camera moved out of every arena object's draw data into one shared block, a small saving now
  and the base for a bigger one later.
- **One compute path on the graphics card** for the crowd, the screen videos, the arena lighting and the phone texture conversion.

### Reports

- **Freeze reports say what the game was waiting on.**

### Android

- **"Virus detected" on vivo, OPPO, realme and other phones with Avast-based security.**
  What you saw: the phone's security app called the game a trojan and offered to uninstall it (since v0.5.0). Cause: the combination of
  permissions, internet + installing apps + access to all your files, is what those scanners flag. Fix: the app no longer asks for access
  to all your files. Your saves and mods now live in the app's own folder, which you open as **WWE 2K14** in your phone's file picker.
  The first time you start v0.5.3 a screen explains this and asks you to pick your old Downloads/WWE 2K14 folder once; everything is copied
  and checked, and the old folder is left as it was (START FRESH skips it, and SAVES can still copy it later). Checked on my phone: the copy
  and the game files through Android's file access. Whether the scanners stop flagging it is up to them once they see the new APK.
- **Phones without BC texture support (many Mali and older Adreno):** textures stay compressed (ASTC 4x4) instead of being expanded, a quarter
  of the memory and bandwidth, converted on the graphics card as they load. Not seen on such a phone yet.
- **Black screen from boot on Mali phones with older drivers (r38 to r44)** (first in the v0.5.2.1 hotfix).
- **Everything above applies on phones too.**

## v0.5.2.1

**v0.5.2.1: a hotfix for the two big reports on v0.5.2: the black screen on Mali phones, and invisible alternate attires.**

A small hotfix ahead of the next update, made from your reports the same evening. Neither fix has been seen on the reporters' phones yet: if either is still wrong for you, please send it with Report a problem.

### Fixed

- **An alternate attire built from a template was still invisible in matches.**
  What you saw: a superstar wearing an alternate or template attire you made was invisible in the ring, even after v0.5.2's fix. Cause:
  my renderer guessed from the superstar's number which file his body came from, and v0.5.2's fix only caught one of the game's ways of
  building a body from Create a Superstar parts. Fix: my renderer now follows the game's own record of how it built each body, so every
  way is covered at once. Built from the game's code, not seen in game yet.

### Android

- **Black screen from boot on Mali phones with older graphics drivers.**
  What you saw: on phones with an Arm Mali GPU on graphics drivers r38 to r44 (for example a Mali-G610 on a Dimensity 7200) the game stayed
  black from the title on, even on v0.5.2. Cause: since v0.4.6 the game sets a few drawing settings for each draw, and these Mali drivers
  lose them when the drawing setup changes; v0.5.2's workaround was not enough on them. Fix: on every Mali phone those settings are part of
  the drawing setup again, as in v0.4.5, Arm's own recommended way. Not seen on such a phone yet; if it is still black for you, please send
  the report zip.
- **Invisible alternate attires:** a superstar wearing an alternate or template attire you made is no longer invisible in matches (the
  same fix as on PC). Built from the game's code, not seen in game yet.

## v0.5.2

**v0.5.2: as many 256x256 logos as you like on a created superstar, your own music in the Jukebox, no more stuck victory with your own music, cloth that really swings, and the Mali black screen.**

Your reports and requests since v0.5.1. Each entry says how I checked it, and where it says "not seen in game yet" I mean it. If something still looks wrong, please send it with Report a problem.

### New

- **No more two-logo limit for 256x256 logos.**
  What you saw: a created superstar could wear only two different 256x256 logos, could not mix 128x128 and 256x256 logos, and the editor
  warned you about both. Cause: the 360 keeps a superstar's logos in one fixed space in the save, big enough for ten small or two big
  pictures. Now: any number, mixed freely, no warnings, and each extra logo shows its own preview while you edit. A superstar within the old
  limits saves exactly as before; the extra logos are kept in a small file of mine next to the superstar's save (opened on an older build,
  the extra logos are missing). Checked on my PC: four logos (three 256x256 and a 128x128) on one superstar, saved, reopened and worn in a
  match.
- **Your own music in the Jukebox.**
  The Jukebox has a second tab, CUSTOM MUSIC, with the songs you added through USE MY MUSIC. Switch tabs with the arrows in the header (the
  same arrows as MATCH RULES; click or tap them) or with RT / LT; the button bar shows NEXT TAB / PREVIOUS TAB. LB / RB still tick all songs.
  Checked on my PC: both tabs, ticking, preview and saving the playlist.
- **Rename the extra attires of an imported superstar.**
  A rename button sits at the right of each attire row in the Superstar Importer, instead of the fixed "Attire 2". On the phone the importer
  is drawn about 20% smaller so the row fits. Not seen on a phone yet.
- **Click or tap LT / RT on the letter strip.**
  The alphabetical jump strip on the superstar select screens takes clicks and taps; you no longer need the on-screen controller for it.
  Built from the game's code, not seen in game yet.

### Fixed

- **Stuck on the loading screen after a match when the winner uses your own music.**
  What you saw: after the match and the replays the game never reached the victory celebration (reported with an imported superstar).
  Cause: when the winner's theme came from USE MY MUSIC, one of the game's music calls still went to the system, which left a message waiting
  that the game's sound engine never clears; the sound engine stalled, and the victory scene waits on it. Fix: while your own music plays,
  my code answers that call itself. The winner's own theme now also plays through the replays and the celebration and fades out when you
  leave, as the game's own themes do. Checked on my PC: a full match with a custom theme, from the entrance to the main menu.
- **Macho Man's fringe swings (for real this time).**
  What you saw: v0.5.1 said the fringe swings; it was still stiff. Cause: the game simulated the cloth and I read it every frame, but my
  drawing step never used it. Fix: every frame draws the game's own cloth, and the cloth's shadow moves with it. His gold WrestleMania VIII
  jacket, his robes and both Undertakers' long coats hang and move. Checked on my PC in a regular match.
- **Create an Arena: Edit Parts dropped a logo.**
  What you saw: after editing a part, its logo vanished until you left the editor. Cause: the original game redraws the part on a second
  thread that reads the editor while it changes, and its confirm repainted the wrong list. This one is a bug in the original game, fixed
  on purpose. Fix: the redraw runs on the editor's own thread and the confirm repaints the part you placed. Checked on my PC.
- **A copy of the mini-tron screen on the stage floor (RAW and other arenas).**
  What you saw: the floor right under the mini-tron showed a repeated image of the screen. Cause: the game draws every stage piece blended;
  my renderer drew a few partly see-through stage pieces as solid. Fix: those pieces blend as the game draws them. Checked on my PC on RAW.
- **Cutscene stutter at camera cuts.**
  What you saw: a small jump just before or after a hard camera cut in entrances and cutscenes. Cause: at 60 fps I fill in the frames between
  the game's own 30, and next to a cut the in-between frame swung part way toward the other shot. Fix: next to a cut the camera holds.
  Checked on my PC.
- **An invisible wrestler after Superstar Threads / Create a Superstar.**
  What you saw: a stock wrestler whose attire you rebuilt through Superstar Threads and Create a Superstar was invisible in matches. Cause:
  the game builds that attire from Create a Superstar parts, but my renderer still drew him from his stock file. Fix: such a wrestler is
  drawn the way created superstars are. Built from the game's code, not seen in game yet.
- **Fewer hitches in the first seconds of an entrance.**
  What you saw: small hitches 2 to 5 seconds into an entrance. Cause: three of my own drawing programs (the circle shadows, the crowd camera
  flash, the sweat shine) were built the first time they were needed. Fix: they are built behind the loading screen. Checked on my PC.

### Android

- **Black screen from boot on Mali phones (since v0.4.6).**
  What you saw: on some phones with an Arm Mali GPU (Mali-G610, and realme / MediaTek Mali-G57 phones) the game stayed black from the title
  on; a custom driver showed the picture. Cause: since v0.4.6 the game sends a few drawing settings separately, and Mali drivers r38 to r44
  lose them when the drawing setup changes (Arm's own erratum 3809538). Fix: the game sends those settings again after every change, Arm's
  own workaround, on every phone. Not seen on a Mali phone yet; if it is still black for you, please send the report zip.
- **Stage screens that stayed black on phones that skip frames.**
  What you saw: the stage screens stayed black for part or all of an entrance. Cause: the screens waited for eight frames in a row before
  switching to the video, and a skipped frame started the count again. Fix: they wait for eight frames, gaps or not.
- **The phone keyboard comes up by itself again.**
  What you saw: since v0.5.0 the keyboard only opened on a tap on the text, and for some players not at all. Fix: it opens whenever the
  game's keyboard opens, as before; a tap on the text still reopens it after you close it.

### Faster

- **Building tron previews is much quicker.**
  Half the stage movies were decoded to the end and saved as videos that no screen ever shows. They now get only their still picture, on
  the PC and the phone, and older copies of those videos are removed at the next build. On my PC the whole build took 3 minutes.

### For reports

- **The report zip names any cloth that is not drawn as cloth.**

## v0.5.1

**v0.5.1: fixes from your v0.5.0 reports: Royal Rumble entrants without the hitch, entrances that start on a loaded arena, swinging cloth in entrances, Create an Arena logos, and custom titantrons on Android.**

A quick update made of your reports on v0.5.0. Each entry says how I checked it. If something still looks wrong, please send it with Report a problem.

### Fixed

- **Royal Rumble: no more hitch when a new entrant comes out.**
  What you saw: about a one-second freeze every time the next entrant appeared. Cause: my renderer only started loading a mid-match
  entrant's model on the frame the entrant first appeared, and held the whole picture until it was ready. Fix: the model now loads the
  moment the game picks the next entrant (at least 11 seconds before the walk out), a wrestler still loading no longer freezes the picture, and eliminated
  wrestlers are released from memory so a full 30- or 40-man Rumble stays light. Run-ins load the same way. Built from the game's code,
  not seen in game yet.
- **Entrances start on a fully loaded arena.**
  What you saw: the first frames of an entrance froze or hitched while the fade from black was already playing. Cause: my renderer did
  all of its first-time work (building its graphics pipelines, preparing the arena's pictures, the wrestlers and the crowd) on the very
  first frame after the loading screen. Fix: that work now happens behind the loading screen, and the match starts once it is done, so
  the game's own fade plays over a ready arena. Checked on my PC in Daniel Bryan's entrance: the first-time work is done behind the
  loading screen, and no frame in the first two seconds of the entrance takes longer than 37 ms. Not checked on a phone yet.
- **Cloth swings in entrances.**
  What you saw: Macho Man's fringe (and Undertaker's long coats) stuck out stiffly, as if frozen. Cause: those attires are cloth that the
  game simulates, and my renderer drew them from the file's resting shape. Fix: in entrances they are drawn from the game's own cloth
  simulation, so the fringe hangs and swings. In matches the game itself shows them rigid, and so do I. Built from the game's code, not
  seen in game yet.
- **Create an Arena: the logo you are placing shows on every part.**
  What you saw: while placing a logo on the stage (and on the fence, corner covers, posts or desk) it was invisible. Cause: the game draws
  the logo you are placing through a separate overlay on those parts, which my renderer did not have. Fix: the overlay is drawn the way
  the game draws it, with the game's own shaders. Matches were never affected. Built from the game's code, not seen in game yet.

### Android

- **Custom titantrons play on the big screen.**
  What you saw: a custom titantron showed black on phones. Cause: my phone video decoder (new in v0.5.0) asked for one picture layout
  and gave up when the phone used another, which 10-bit videos (HDR phone recordings, iPhone videos) always do. Fix: one decoder, shared
  by the game and the TRONS page's preview, reads whatever layout the phone hands back. Not seen on a phone yet.
- **Giving a superstar a custom titantron switches USE MY VIDEOS on** (in both launchers). USE MY VIDEOS and USE MY MUSIC are one switch,
  so this turns your custom music on too. Deleting a titantron leaves the switch as it is.
- **Black screen on some realme / MediaTek phones:** the game no longer asks the phone for its low-latency "game mode" display, the one
  request that only the game's window made; the screen showed the game in the app switcher but black in front. Not confirmed on such a
  phone yet; if it is still black for you, please send the report zip (it now records the screen setup).
- **Smoother launcher, Arena Viewer and Superstar Importer:** they no longer read files every frame or on timers (on PC too).

## v0.5.0

**v0.5.0: the whole menu system by mouse and by touch, the 512 MB memory limit gone, 100 logo slots, and imported superstars with several attires (267 at once).**

The big update I said was coming after v0.4.8: mostly features you asked for, plus a round of your reports. Each entry says how I checked it, and where it says "not seen in game yet" I mean it. If something still looks wrong, please send it with Report a problem.

### New

- **The whole menu system takes the mouse.**
  What you saw in v0.4.8: the mouse worked on the button bar, right click and a handful of creation screens. Now every menu the game has a
  mouse path for follows the pointer: the options and match-rules lists, the sliders and gauges (click or drag on the track), the superstar
  select screen (the controller slots, the second and CPU player, a click anywhere to move on once a superstar is picked, while his own
  attire and finisher menu still takes its own clicks), the Universe pages, the 30 Years era strip and match list, The Streak, championships,
  Create a Superstar, Threads, Create a Move-set, Create a Finisher, Create an Entrance, Create an Arena, Create a Championship, Create a
  Story, the replay and gallery pages and the logo editor's menus and pickers. The pointer moves the game's own selection, so you can switch
  to the controller at any time. Two rules you asked for: on a row with arrows, clicking the text only selects the row and only the arrows
  change the value; and a click anywhere at PRESS START starts the game. The mouse wheel turns pages and tab strips where the game has
  them. Painting on the logo canvas with the mouse is not part of this (that gets its own update). Checked in game: about two dozen test
  runs on PC covering the options and match-rules lists, the select screen, PRESS START, the Universe hub and calendar, the 30 Years strip,
  Create a Superstar's lists and part grid and Create a Story's calendar, moment list and match setup. Built from the game's menu code and
  not run in game yet: the Create a Story health pop-up and the arrows inside Create a Superstar's attribute panels.
- **The 512 MB memory limit is gone.**
  The console's fixed memory layout is no longer a wall. The game's heaps grow on demand, the game's 189 MB model-data block now lives in
  ordinary memory, the GPU pool is 480 MB instead of 260 MB, a model may have any number of meshes and pieces, and a mod file bigger
  than the loader's old 11 MB buffer loads instead of hanging the game. What stays: 65,535 vertices per single mesh (the game's own format
  limit, split your hair and outfits into several meshes) and about 480 MB of GPU data. This is the default; `--wwe2k14_mem_unbound=false`
  brings back the console layout if you ever need it. Checked in game: the default and the console layout both load and play a six-man
  match cleanly on PC, and a deliberately squeezed memory layout (every heap and the vertex windows overflowing) plays a six-man match,
  Create a Superstar and an entrance to the end. Built from the game's code, not seen in game yet: a real mod file over 11 MB and entrances
  with very large rows (no stock file is that big), and the phone.
- **100 logo slots, and no limit on stretching logos.**
  Create a Logo, Create a Superstar and the logo pickers now work with 100 logos instead of 20 (Create a Superstar's
  list shows pages like 1/22 once you have more than 20). Logos can be stretched far past the game's old limit in every creation mode that
  has logos, and an imported picture is fitted inside the square at its own shape instead of being squashed. The first time the game grows
  your logo file it saves a backup of the 20-slot file first. Heads up: going back to an older version with a 100-slot logo file can crash
  at start; restore the "before 100 logo slots" backup if you do. Checked in game: on PC the game boots with a 20-slot logo file, grows it
  to 100, saves a logo into slot 21 and reopens it, and every slot's checksum matches afterwards; I saw Create a Superstar's list at 1/22 and
  the stretching going well past the old limit with my own eyes. Not seen yet: the Championship and Arena logo pickers past slot 20.
- **Imported superstars: up to 267 in the game at once.**
  v0.4.8 seated 102 imported superstars. Now they also take the game's 165 unused character numbers, so 267 are in the game at the same
  time. Past that, and for anyone who has more than fit, the select screen's DOWNLOADED SUPERSTARS pages (LB / RB) hold the rest in pages of
  41 (a Royal Rumble's 40 picks plus one), where before the library past 102 never reached the game at all. A superstar the save marks as
  important (a title holder, a team member, someone booked or in a rivalry in Universe) now keeps his seat when you load a save and when
  you turn the page. His MY WWE allies and rivals, the attires you made from him in Create a Superstar and his crowd signs travel with him
  in his own file, so the next superstar to sit in a seat never inherits them. Note: the pages exist on the exhibition select screen only;
  every other picker lists the superstars seated at that moment. Built from the game's code, not seen in game yet: all of this (the
  seats, the pages, keeping important superstars, the allies / attires / signs travelling). It changes how saves are handled, so please
  tell me if a title, team or rivalry goes missing after you turn a page.
- **Imported superstars carry up to 10 attires, each with its own entrance attire.**
  In the Superstar Importer the RING / ENTRANCE switch is now one ATTIRES button. It opens a two-column list (ring attire | entrance attire),
  one row per attire, with a row to add another and an upload for each row's entrance .pac; it scrolls on the phone. In the game the
  attire select offers every attire and the entrance wears the row's entrance attire. Ten is the most the game's own model numbering allows
  (one digit for the attire). Built from the game's code and checked in the importer's build only, not seen in game yet: the attire box
  in the select screen and the entrances.
- **Alphabetical order on every roster screen.**
  The alphabetical order (with the letter strip and the LT / RT letter jump) now covers every tab of the superstar select screen (Divas,
  Custom Superstars and managers included, which used to be in the game's own order), the full-screen superstar picker you reach from
  Create a Move-set and the other list-style pickers, and the MY WWE EDIT SUPERSTARS list. The Universe superstar roster and ADD SUPERSTAR
  were already alphabetical in the game; the Universe team list (CUSTOMIZE) is not sorted yet. Built from the game's code, not seen in
  game yet.
- **A new MODS page on the PC and phone launchers.**
  MODS now opens on a home of tiles (GAMEPLAY, SUPERSTARS, MUSIC, LOGOS, TRONS) and a wide ARENA VIEWER button, drawn in the game's own
  font on a background I made, in two columns on an upright phone and three on a wide screen. Each tile opens the page it used to be a
  section of. PERMANENT BLOOD stays in SETTINGS as well as in MODS > GAMEPLAY on the PC launcher. Checked on my phone.

### Fixed

- **Title belts show the champion's name on the nameplate.**
  What you saw: a title belt's nameplate was a blank metal plate (a black bar before v0.4.3), on belts worn round the waist and held in
  entrances. Fix: the plate now uses the exact picture the game's own belt model points to, the one the game writes the champion's name
  into. Checked in game: Dean Ambrose's and AJ Lee's worn titles on PC, and Randy Orton holding the World Heavyweight title on Android.
- **Extreme Rules: the front-row fans and their weapons.**
  What you saw: in an Extreme Rules match the fans in the front row were missing and the weapons they hold floated in the air. Cause: my
  renderer skipped the sixteen ringside fans that the game seats for the concession weapons. Fix: they are drawn the way the game draws
  them. Checked in game: a Lesnar vs Bryan Extreme Rules match on PC, and I judged the front rows and the weapons right by eye. Not
  checked: that each weapon sits in its fan's hand.
- **Stage screens go black in matches (SmackDown and other arenas).**
  What you saw: in some arenas every screen on the stage except the titantron was solid black during a match. Cause: after an entrance the
  game leaves an arena light setting switched on, and my renderer read that as "still in the entrance" and painted the idle screens black.
  Fix: they follow the game's own match state, so they show the live picture the game shows. Fixed from the game's code, not seen in game
  yet.
- **Created championships in ladder matches were drawn plain white.**
  What you saw: the belt hanging over a ladder match was white with no texture (it was fine in the post-match). Cause: my renderer only
  read a created belt's own pictures for belts in entrances, not for the belt on the ladder's hook. Fix: the ladder belt reads them too.
  Fixed from the game's code, not seen in game yet.
- **WrestleMania barricades: the corner logo follows the barricade when it breaks.**
  What you saw: at arenas like WrestleMania 28, 29 and 30, when the barricade broke, its logo stayed floating in the air. Cause: those
  arenas mark the logo see-through and my renderer would only animate see-through pieces on the ring. Fix: the logo is animated with the
  barricade. Fixed from the game's code, not seen in game yet.
- **A logo no longer stays on a created superstar's skin.**
  What you saw: place a logo on a piece of clothing in Create a Superstar, back out, and the logo stays on the skin, even after you remove
  the clothing. Cause: my renderer drew the editor's logo layers all the time; the game only shows them while the logo page is active.
  Fix: they are drawn only while the game's own switch is on. Fixed from the game's code, not seen in game yet.
- **Camera cuts in entrances and cutscenes: no more one-frame glitch.**
  What you saw: at camera cuts in entrances and 30 Years scenes there was a one-frame oddity (a stutter-like flicker), worst at 60 fps.
  Cause: the game plays these scenes at 30 and stores a cut as a jump between two even frames; at 60 fps my renderer showed the
  half-way frame between the two shots, which the game never shows. Fix: on such a frame the previous pose is held, as on the console. In
  the 120 fps mode the in-between picture no longer mixes two shots at a cut either. Fixed from the game's code, not seen in game yet; the
  jump size that counts as a cut (30 units of camera movement per frame) was fitted to the game's camera data, so please tell me about any cut that still looks off.
  On my PC a 30 Years cutscene showed steady 60 fps with no frame-time hitches, so this one is a visual glitch, not slowness.
- **The game's memory allocator could corrupt or hang on a full heap.**
  What you saw: with a lot of mods the game could freeze or crash. Cause: a bug in the game's own memory allocator when a heap is packed
  to its last cell (it treated an empty block there as fitting any size and overwrote the block below). Fix: always on, no toggle: I
  keep that block out of the search. Checked in game: heavy memory-squeeze test runs that hit this edge several times now play through.

### Looks closer to the game

- **Entrances and cutscenes: the lens-flare star is drawn behind the wrestlers where the game draws it behind.** The game draws its
  in-scene 2D effects before the wrestlers once it re-orders a scene; my renderer drew the star after all of them, so a wrestler in front
  of it was painted over. In a normal mid-match cutscene the star keeps the game's own behaviour (the game itself draws it over a wrestler
  when the wrestler is far enough away). Built from the game's code, not seen in game yet.
- **Crowd camera flashes in cutscenes stay where a match would put them.** The game checks the screen edge and the wrestlers' positions
  for every flash, but skips those checks in entrances and cutscenes, so flashes landed over wrestlers and at the edges. I treat that as
  a bug in the game and apply the match rule there too, always on. Built from the game's code, not seen in game yet.

### Android

- **The menus take touch: first tap selects, second tap enters.** This is the phone version of the mouse work above and it is on by
  default. Swipe turns the wheel and drags sliders and colour squares, the legend buttons (B and the rest) are tappable, and the phone's
  keyboard opens when you tap the text on a name-entry screen. The virtual gamepad is hidden on menus, with a low-opacity icon in the
  bottom-right corner to bring it back as a fallback; menu touch is off while the pad is on screen, and the pause menu leaves the controls where they are. A tap anywhere at
  PRESS START starts the game. The Android back gesture still closes the game quickly. Each virtual control can now be resized on its
  own with a small slider that appears over the selected control in the layout editor (the A / B / X / Y buttons grow together).
  Checked on my phone.
- **Your files in a folder you can reach.** Android 17 made the app's private folder hard to open, so the phone now keeps your saves, mods
  and other user files in a WWE 2K14 folder in Downloads, or a folder you pick. Checked on my phone: my saves moved over on the update,
  and importing a superstar afterwards works.
- **Custom logos from the phone launcher.** MODS > LOGOS imports pictures straight into your Create a Logo save, with a three-column
  thumbnail grid, a lightbox preview, DELETE LOGO (the other logos stay in their slots) and your original pictures kept as
  `2K14_LOGO1`, `2K14_LOGO2` and so on. Checked on my phone: the import works and is almost instant. Not seen yet: DELETE LOGO on a phone.
- **Custom titantrons on the phone.** MODS > TRONS has a preview card with PLAY and EDIT, a list of superstars with CUSTOM / DEFAULT
  badges, search and a red DELETE, and a tab to add a new titantron into its own slot. Built, not seen on a phone yet.
- **Smoother launcher.** Lists keep scrolling a little after you lift your finger, the launcher, the Arena Viewer and the Superstar
  Importer ask for your screen's full refresh rate (120 Hz on my phone), and the launcher and viewer stop doing needless work (the viewer
  only draws when something changes; no disk checks on every frame). Checked on my phone (the launcher).
- **Mali black screen: still open.** A few players on Mali phones (two on Realme) get a black screen from boot. I could not find a cause
  in my code, so this build adds a boot check that writes what it sees into the report zip, and a self-recovery that switches to the
  conservative present when it sees my own picture come out black on that phone. Please send the report zip if it still happens. Not tested on a Mali phone.
- **Everything above that is not Android-only is in the phone build too,** made from the same code. On my own phone I have checked the menus by touch,
  the new launcher, the move of my saves, a superstar import, the logo import and the nameplate; the rest is not seen on a phone yet.

## v0.4.8

**v0.4.8: the mouse in the creation suite, and PERMANENT BLOOD on the phone.**

A small update. The bigger one is v0.5.

### New

- **Mouse in the creation suite (partial).**
  What you saw: in Create a Superstar, Create an Arena and the move-set editor the mouse did nothing beyond the button bar and right
  click. Now Create a Superstar's lists, its tab icons and the LB / RB marks, the colour square (click it to start, move to preview, click
  to keep the colour, right click to go back to the colour you had), the Create an Arena part list (the mouse wheel steps it too) and the
  move-set categories follow the mouse. The pointer moves the game's own selection, so you can switch to the controller at any time. Other
  creation screens and some modes don't take the mouse yet: see Known issues. Checked in my test runs on PC; the colour square's preview
  was only seen on a very dark shade.
- **PERMANENT BLOOD on the phone.** The phone launcher's MODS page now starts with a GAMEPLAY MODS group holding the PERMANENT BLOOD
  switch, the same mod as on PC: the blood on the mat and the floor stays for the whole match. Needs the game's blood option on. Checked
  in the launcher's PC build; not seen on a phone yet.

### Fixed

- **The superstar select screen keeps up with the mouse.**
  What you saw: the highlight on the superstar grid trailed the pointer by a few frames. Cause: the mouse pressed the game's buttons
  through a pretend controller with a short hold and gap. Fix: the mouse now uses the game's own press on the grid, so the highlight moves
  at once.

## v0.4.7

**v0.4.7: a clear progress screen while the phone prepares its shaders.**

A quick hotfix for the Android version. Everything from v0.4.6 is included; the PC version is the same as v0.4.6.

### Fixed

- **Android: you can now see the first-launch shader preparation working.**
  What you saw: after installing or updating, the first PLAY showed a black screen for a few minutes. That wait is normal (the phone
  prepares every shader once, so matches don't stutter later), but the small progress line at the bottom kept losing its numbers, so it
  looked stuck, and closing the app at that point made it start over at the next PLAY. Fix: a box in the middle of the screen now shows
  COMPILING SHADERS, a progress bar, how many are done out of how many, the time so far and roughly how long is left, until it finishes.
  Please keep the app open while it runs. Checked offline (the screen's text and bar from the counts, and the app's build); not seen on a
  phone yet.

## v0.4.6

**v0.4.6: blood on the mat at its real size, camera flashes back in the crowd, drier skin, The Rock's menu smoke, a new PERMANENT BLOOD mod, and a long list of created-content and arena fixes.**

A fix update. This round I also compared my renderer against the game's own code line by line with new tools, so many entries below were
found that way rather than reported. Each entry says how I checked it. If something still looks wrong, please send it with Report a problem.

### New

- **PERMANENT BLOOD (a mod, PC, off by default).** The blood that drips on the mat and floor stays for the whole match instead of fading
  after about 10 seconds, with no cap on how many splats. Blood that fades during an instant replay is kept, and RESTART MATCH clears it.
  It needs the game's own BLOOD option on. Turn it on in the launcher under IN THE GAME: PERMANENT BLOOD. With it off the game's blood is
  untouched (checked by a test).

### Fixed

- **Blood on the mat is the size it should be.**
  What you saw: when a wrestler bled, the drops on the mat were tiny specks, so the mat looked nearly clean. Cause: the game stores the blood
  splat model at a tenth of its size and enlarges it ten times when it loads it; my loader skipped that step. Fix: the splat is enlarged once
  at load, the way the game does. Far splats also keep their strength now (the game's 3 texture detail levels, not my 7). Checked in game: a
  bleeding match shows the same blood pools on the mat as the original game at the same moment.
- **Camera flashes are back in the crowd, not on the floor or in the ring.**
  Cause: since v0.4.2 my own flash shader drew every flash upside down, so crowd flashes landed on the floor. Fixed, and flashes now use the
  camera of the moment they appear, so they no longer jump at camera cuts. Checked in game: flashes at crowd height like v0.3.3.
- **Skin no longer looks wet and shiny all over.** The game keeps its sweat map at a coarser precision than mine did, so the faintest sweat
  showed as an all-over sheen. Now the game's steps. Checked in game: skin reads dry unless the wrestler is sweating.
- **The Rock's smoke on the title screen and in the menus is back.** My renderer skipped the game's smoke particles drawn between the menu
  layers. Checked in game.
- **Shorter black wait at the start of some entrances** on graphics cards with extended dynamic state (most desktop cards): fewer pipelines
  to build, and the shipped pipeline list was re-collected. Checked offline: a fresh entrance built nothing between the launch and the bell.
  Not checked on integrated graphics or phones.
- **Mankind and Santino no longer wear the sock in their entrance.** The game hides some model pieces with its own flag; my renderer drew
  them anyway. Hidden pieces no longer cast shadows either. Checked in game: no sock; Del Rio's towel shows in his entrance, not the match.
- **Entrances: wrestlers drawn over the arena's see-through pieces** (the Chamber's glass, the spotlight), in the game's order. Checked in
  game on Daniel Bryan's entrance; the Chamber's own entrances not seen yet.
- **Steel Cage and Hell in a Cell: the near side panel is see-through** as in the game. Checked in game.
- **Create a Championship: the strap colour works** on a title made from a stock belt (it stayed black in v0.4.5), and belt textures refresh
  when you change them. Checked in game.
- **Create an Arena:**
  - Rope colours apply (checked in game: green ropes).
  - The titantron screens show a picture (checked in game).
  - The announce desk and desk tops use your arena's textures (this also fixes the desk tops on 29 stock arenas).
  - Walls and titantrons you switched off stay off.
  - The alternate ring's covers, posts and skirts follow the game.
  The last three are fixed from the game's code.
- **Created superstar portraits keep long hair** in the roster / select portrait. The request is served; the portrait itself not seen yet.
- **Ring steps and announce desks per arena:** the right step colour (24 arenas were wrong), no steps where the game has none, the right
  desk model, and no doubled edge on the desk. Fixed from the game's code.
- **A torn-off turnbuckle pad stays off.** Fixed from the game's code.
- **A wrestler fading out no longer shows the ring or arena through his body,** and a created superstar's parts fade with him. Fixed from the
  game's code.
- **Blood shows on a wrestler's gear**, as in the game. Fixed from the game's code.
- **Weapons and props take the arena's light and fade properly.** Fixed from the game's code.
- **Fandango's entrance beam glows** as in the game. Fixed from the game's code.
- **Eye and see-through reflections** use the camera's real view. Fixed from the game's code.
- **No hitch on the first crowd camera flash.** Its shader is built at start with the others. Checked offline.
- **Menus: clicking a row in a scrolled list picks that row** in every menu, not only the first one opened. Fixed from the game's code.
- **Mods and DLC:** entrance props, belts, attires and character textures are picked from packs in the game's order (it came from a
  player's modded title). No change on an unmodded game.

### Looks closer to the game

- **Shadows under the wrestlers:** the game's own direction and exact edge, and no scenes where they went missing.
- **Texture detail** matches the game's loader for wrestlers, arenas, cages and cells, props, weapons and reflections (mine was sharper and
  shimmered more on many of them).
- **Elimination Chamber:** its lighting, its glass texture, and the pod glass and spotlight order follow the game.
- **Crowd:** cutouts hide their backs and turn with the member, and crowd members, signs and foam hands draw the way the game's crowd does.
- **Wrestler drawing and see-through order** follow the game's own rules.
- **Arena lighting** keeps its last value the way the game does.
- **Arena props:** a prop list with an empty or negative count is read the way the game reads it (matters for modded arenas).

## v0.4.5

**v0.4.5: a new RAMP CAMERA, smooth camera cuts in cutscenes and entrances, and Create a Championship and the Elimination Chamber working properly.**

Another update made of your reports, plus one new feature. Each entry says how I checked it. If something still looks wrong, please send it with Report a problem.

### New

- **RAMP CAMERA.** A new camera angle like the ramp cam of the older wrestling games: during a match the camera stands on the side of the
  ring opposite the stage and looks straight down the ramp, with the stage and the titantron behind the ring. It is the game's own match
  camera, only turned around: the same height, the same lens, the same framing, and it still follows the wrestlers (it uses the side the game
  itself uses for Hell in a Cell and the Elimination Chamber, held on the stage side). Your controls follow it, because the game already turns
  the stick by the camera you are watching: push up and your wrestler walks toward the stage. It works in Royal Rumbles too, the match the
  ramp cam was made for in the older games. When the wrestlers fight outside the ring the camera takes the game's own ringside view and then
  comes back to the ramp side. Turn it on in the pause menu: VISUAL PRESENTATION > RAMP CAMERA (off by default; it remembers your choice;
  also in the launcher under IN THE GAME). Replays you record remember whether it was on. Checked in game: a normal match, a Royal Rumble,
  the pause menu row and the controls.

### Fixed

- **Cutscenes and entrances: no more jump at a camera cut.**
  What you saw: at every camera cut, for one frame the whole picture shifted and things like the crowd's stands, the referee's head or the
  light on a face blinked out. Cause: my renderer drew the new shot's camera with the previous shot's world for one frame. Fix: the camera
  and its world now come from the same moment. Checked in a 30 Years cutscene and Daniel Bryan's entrance: no shift and nothing missing at
  any cut.
- **Elimination Chamber: wrestlers inside the pods are visible through the glass.**
  What you saw: a wrestler waiting in a pod was hidden behind the pod's glass, and so was the pod's chain-link floor. Cause: my renderer drew
  the pods' two kinds of glass as if they were solid for depth, before the wrestlers. Fix: both are drawn the way the game draws them, after
  the wrestlers and see-through. Checked in game for the first pane; the second pane is fixed from the game's code and not seen yet.
- **Create a Championship works as in the game.**
  What you saw: the Create a Superstar arena behind the belt instead of the red background, the title half covered, and a garbled picture
  for the saved title. Fix: the editor's scene now follows the game (no arena, the red backdrop, the belt lit the way the game lights it),
  and the saved picture is made the way the game makes it. Checked in game: the red background, the whole title, and the saved picture in
  its slot. Fixed from the game's code, not seen in game yet: the belt's plate and strap use your design's textures in the editor and in
  matches, and a created title on a stock belt shows your colours in the entrance and on ladder belts.

### Looks closer to the game

- **Created superstars** are now drawn through the same path as the game's own superstars, so their hair, skin and shine follow the game's
  rules instead of my own copies of them.
- **Create a Superstar:** no more T-pose flash or dark frame when you change an item. Checked in the editor.

### Android

- **Everything above is in the phone build too,** made from the same code, RAMP CAMERA included (it remembers your choice on the phone as
  well). Honest note: I have not run this version on my own phone yet.

## v0.4.4

**v0.4.4: no more black screen at the start of entrances, lights that stay behind the wrestlers, and fixes for Create a Superstar and the logo importer.**

Another update made of your reports. Each entry says how I checked it. If something still looks wrong, please send it with Report a problem.

### Fixed

- **The black screen at the start of an entrance (and of a match with entrances off) is gone.**
  What you saw: after the loading screen, one or two seconds of black, then the entrance cut in already running. Cause: on a PC the game
  finishes loading much faster than an Xbox 360 did and started the entrance before my renderer had the arena, the crowd and the wrestlers
  ready; the game's own fade from black played behind my black. Fix: my renderer starts loading when the game does, and the loading
  screen now waits for it. What changes for you: the loading screen stays up about two seconds longer, then the entrance comes in.
  Measured on my PC: about a tenth of a second of black left at an entrance (it was 0.9 s), three tenths with entrances off (it was 1.5 s).
- **The six-point star of the stage lights no longer shows through the wrestlers.**
  What you saw: the star-shaped flare of a light stayed on top of a wrestler standing in front of it (since v0.4.0). Cause: my renderer
  placed that flare at the very front of the scene. Fix: it sits at the light's own distance, as in the game. Checked in a 30 Years
  entrance: stars in the wide shots, none over the wrestler.
- **The crowd's camera flashes stay behind the wrestlers.**
  What you saw: flashes from the crowd drawn over the wrestlers (since v0.4.2). Fix: a flash is cut where a body is in front of it. Honest
  note: in my check no flash happened to sit behind the wrestler, so I have not seen the cut itself yet.
- **Create a Superstar: the eyes no longer turn white after you accept a part.**
  What you saw: after choosing a mustache, a top or another part, the superstar's eyes went blank white and stayed white. This was my
  renderer, not the game. Checked by picking parts in the editor.
- **Mods -> Logos (importing a picture as a custom logo) works again with USE MY SUPERSTARS on.**
  What you saw: the game closed shortly after the title screen (v0.3.1 to v0.4.3). Cause: the import started the game without telling it
  about your imported superstars, which your save expects. Fix: the import starts the game the way PLAY does, and builds your superstar
  library first if it has to. Checked through the launcher with an old library: the logo was imported and saved.
- **Less hitching the first time you see an entrance.**
  What you saw: the picture freezing for a moment in a first entrance while the graphics driver prepared things. The list of what
  "Preparing shaders" builds ahead of time grew from 15 entries to 341. Checked on PC at one first entrance: 145 things built during
  the entrance before, none after. Other superstars, arenas and match types can still hitch once.

### Android

- **Everything above is in the phone build too,** made from the same code. Honest note: I have not run it on my own phone yet.
- **The phone now gets the list of what to prepare ahead of time.** Until now the app carried that list but never put it where the game
  reads it, so phones prepared nothing ahead. From this version the first menus can be a little busy once while the list is built.

## v0.4.3

**v0.4.3: fixes for what you reported since v0.4.2, and bigger imported superstars load.**

A small update made of your reports. Everything below is in the PC build and the phone build. Several fixes were made from the game's code
and reviewed without my seeing them in the game yet; each entry says so. If something still looks wrong, please send it with Report a problem.

### Fixed

- **30 Years of WrestleMania cutscenes: the white flashes no longer strobe.**
  What you saw: the crowd's camera flashes flickered on and off very fast in the story cutscenes. Cause: those scenes run the game at half
  speed, and my renderer decided each flash again on every picture it drew. Fix: a flash is held for as long as the game holds it. Checked
  on PC by counting the flashes; the old-film grain in the same scenes now also moves at the game's speed (not seen by me yet).
- **Captions and the star-shaped lens flares no longer jump every other frame.**
  What you saw (on phones): in a 30 Years cutscene inside a match the captions, their dark backing and the six-point flares bounced up and
  to the left and back. Cause: the game's flat layer was built at two sizes in turn. Fix: one size. Checked on PC by counter (54 wrong
  frames before, 0 after); I could not make the bounce show on my PC, so a phone is the real test.
- **White faces (Hulk Hogan, some downloaded and imported superstars).**
  Cause: my renderer read a fixed number of a face's material settings, and faces that carry more lost the rest; a second fault picked the
  wrong superstar's record in story scenes. Fix: it reads as many as the game stores, by the superstar's own id. Checked on Hogan.
- **The OMG corner move with super heavyweights breaks the whole ring.**
  What you saw: the apron broke but the ring itself did not follow. Cause: my renderer read the ring's shape once, not every frame. Fix:
  it follows the game's ring every frame. Honest note: made from the game's code; I have not played the move yet.
- **Title belts: the name plate shows its lettering.** What you saw: a black plate. Cause: the plate's letters were drawn, then covered
  by a layer my renderer treated as solid. Checked on a champion's belt.
- **The arena's mini screens and wall screens no longer go black during a match.** Cause: my test for "this screen is idle" switched them
  off too eagerly. Honest note: fixed from the code; reported on phones and not seen on one by me yet.
- **Arm bands, shirt writing and Create a Superstar logos are sharp in the right way** (John Cena's bands were the report). Cause: these
  layers were drawn with the wrong texture filter. Fix: the game's own filter for each layer. Checked on one superstar's bands on PC; the
  logos were not seen in the editor yet.
- **A flaming table goes out when you skip the replay after breaking it (a fix of the original game).** In the original game the fire
  is put out by the replay, so skipping it left the table burning. Honest note: made from the game's code, not played.

### Imported superstars

- **Bigger imported models load.**
  What you saw: an imported superstar with a much more detailed model crashed the game when his entrance loaded. Cause: the game gives each
  wrestler fixed amounts of memory sized for its own models. Fix: larger amounts for every wrestler, in every mode, set once when the game
  starts. Checked on PC with a model about twice the usual size: his entrance and a whole match. Create a Superstar with such a model is
  not checked yet.

### Reports

- **A crash from the game running out of memory now writes what asked for the memory and how full each area was,** so a report tells me
  much more. A Create a Superstar crash one of you sent is of this kind; its cause is not found yet, and the next report will say more.

### Android

- **Everything above is in the phone build too.**

## v0.4.2

**v0.4.2: a library for your imported superstars, a letter jump on the select screen, custom titantrons, and fixes for what you reported since v0.4.1.**

Everything below is in the PC build and the phone build. The biggest change is inside the Superstar Importer: the first time you press PLAY
in the launcher with USE MY SUPERSTARS on, your imported superstars are moved into a new form (the first entry below). There are still a few
reported faults I have not fixed (see the known issues), so this is a small version step. If something looks wrong, please send it with
Report a problem.

### New

- **Imported superstars live in a library, at about half the size.**
  What you saw: every import was built into a fixed, numbered slot of one big pack, about 9 to 10 MB per superstar. Now each superstar is
  kept once in the importer's library (about 4 to 6 MB each), and the game puts them on the roster when it starts.
  Your existing imports are converted the first time you press PLAY in the launcher with USE MY SUPERSTARS on: the launcher says so and builds
  them once more (nothing is lost). The old pack is kept as a backup until the game has run once on the library; the importer removes it at a
  later build. The importer no longer keeps a second copy of each pac you imported (the superstar's own library file holds his model), so keep
  your downloads if you want the original files. I tested the conversion through the launcher on a copy of my own imports, and loaded a save
  made in v0.4.1 with an edited entrance afterwards: the superstars and the edit were intact.
- **No fixed limit on imported wrestlers any more (theoretically unlimited).** The game itself can show about 100 imported wrestlers at
  a time. Before, that was the limit. Now your library can hold more than that: the first 100 or so are on the roster as before, and the rest
  appear on further pages of the DOWNLOADED SUPERSTARS tab: LB / RB turn the page ("DOWNLOADED SUPERSTARS (LB) 1/2 (RB)"), and a wrestler
  picked from a later page plays his own entrance with his own name plate. There is no set maximum that I know of. Honest note: I have
  played with small libraries and built a 500-wrestler library in the importer's tests; I have not yet played with hundreds in the game.
- **An imported wrestler keeps his own move set, entrance and Superstar Threads colours,** whichever page he is on and whenever you add or
  remove other imports. Titles, teams, rivalries and Universe stay with your save.
- **Universe: when you replace or remove an imported wrestler, he is taken off his booked matches.** The game
  rebuilds that day's card without him, and the wrestler who took his place does not stand in for him. (A Royal Rumble or battle royal is the exception: see
  the known issues.)
- **Jump by letter on the select screen.** LT / RT jump to the previous / next letter in every tab of the superstar select screen, turning
  the page when needed. A small box in the game's own menu style beside each picking panel shows the letters around the current one
  ("LT H J K RT").
- **The DOWNLOADED SUPERSTARS tab is in alphabetical order,** DLC superstars and your imports together. Only the list's order changes;
  nothing is written to your save.
- **Custom titantron slots.** Add a video in the launcher's CUSTOM TRONS section (it goes into the mods folder's titantron folder) and it
  gets a number of its own: it shows at the end of every superstar's MOVIE list in Create an Entrance, and the Superstar Importer can give
  it to an imported superstar. Big screen only for now.

### Fixed

- **Imported superstars: entrances.**
  What you saw: an import had no entrance effects of his own or the wrong light beams, ADVANCED CREATION in Create an Entrance dropped back
  to the list, or an import took over another superstar's entrance motion. Cause: the importer used the import's slot number as his
  entrance number, and copied entrance rows that were only placeholders. Fix: each import gets an entrance number of his own, his entrance
  superstar's effects, stage videos, name plate and victory scene, and the editor rows the game expects. The conversion above rebuilds
  your imports with all of this.
- **Imported superstars: a saved highlight reel that shows one loads again.**
  Cause: each import took one entry of a list the game keeps in 64 bits, so once you had many imports (with no DLC installed, from the
  first one) a reel showing one was refused. Fix: all imports share one entry. Honest note: fixed from the game's code; I have not loaded such a reel yet.
- **Stretched fingers, mostly on managers.** Checked in Bobby Heenan's entrance with King Kong Bundy, and on Miss Elizabeth.
  Cause: in 30 Years and story scenes the game reshuffles which body sits where, and my renderer read another body's size. Fix: each body's
  size is read through its own superstar's record.
- **The crowd's camera flashes are crisp again,** not grey smudges. Cause: my renderer drew them before the picture's blur, haze and (in
  the retro arenas) sepia, which smeared them; the game draws them after. Fix: drawn after, with the game's own colours. Honest note: a
  crowd flicker some of you saw in 30 Years story moments may be something else; its cause is not found yet (see the known issues).
- **Custom titantron videos play on the big screen.**
  What you saw: a black big screen with a custom video (MP4, MOV or MKV), also one that replaces a stock titantron. Cause: the video was
  handed to the game at a size my renderer's stage screen refuses. Fix: one size that both use, the stock titantron's (so a larger video
  shows at the stock titantron's sharpness). Found while building the custom slots; v0.4.1 has the same fault.
- **The OMG spear through a corner barricade breaks it.** What you saw: the barricade stayed whole. Cause: the game moves the corner
  barricade's parts every frame; my renderer drew them as one fixed piece. Fix: drawn from the game's moving parts.
- **Create a Moveset no longer shows an extra wrestler.** Cause: my renderer drew a body the game had hidden. Fix: a body is drawn only
  while the game asks for it.
- **Blood stays after the victory scene (a fix of the original game).** Cause, in the original game: the victory scene repaints the
  wrestlers' blood and keeps only the blood still being drawn, so most of an earlier bleed disappeared. Fix: the blood is kept, always on.
  Blood also stays after the post-match clip, and mirrored blood and sweat land in the right place.
- **DLC entrance particles and pyro draw** (Fandango's entrance, for example), and **Fandango's tassels** are back.
- **Create an Arena paint shows,** in the editor and from a match's first frame.
- **Superstar Threads colours show on the wrestler and on entrance gear** in the editor.
- **Long hair draws as the game draws it.**
- **Arena logos and strips sit where the game puts them** (the logo strip of one arena, and about 2,000 pieces in 50 arenas). Cause: my
  renderer read the wrong set of texture positions for arena pieces.
- **My own effects are part of "Preparing shaders" (PC),** on a fresh install too, so the first crowd camera flash and the other effects I draw
  myself no longer hitch the first time they appear. The phone build does not do this yet (see the known issues).

### Android

- **Everything above is in the phone build too, except the "Preparing shaders" entry.** Custom titantrons work on the phone, but the phone launcher has no screen for them yet.
  The letter jump has not been tried with the touch controls.

## v0.4.1

**v0.4.1: the faults you reported on v0.4.0, and a sweep of every game mode on the new renderer.**

v0.4.0 drew the whole game with my own renderer for the first time. Reports from players (thank you) and my own sweep of every mode (36 routes,
all exited cleanly) found faults; this release fixes the ones I could trace to a cause. If something still looks wrong, please send it with Report a problem.

### Both platforms

- **Picking 1440p or 4K in the launcher now does something.**
  What you saw: a bigger resolution looked the same and ran no better. Cause: the 3D picture was always made at 1280 x 720 and stretched; only
  the final image followed the launcher. Fix: the 3D picture and its effects are made at the size you choose, so 1440p and 4K add real detail
  and the smaller sizes really cost less.
- **Ultrawide and other wide or tall screens: the 3D picture fills the screen.**
  What you saw: bars at the sides. Cause: the renderer sized the crowd, stage boxes, shadows and post effects as if the screen were 16:9.
  Fix: they follow the real screen shape; the HUD stays a centred 16:9.
- **Settings that did nothing in v0.4.0 are gone from the launcher.** What you saw: options (UPSCALING, the screen shape
  choice) that changed nothing. Cause: they set switches only the old drawing path read. Fix: removed or hidden, and a check in my build now
  fails if a launcher option ever has nothing behind it.
- **The first matches hitch less: the launcher's shader preparation now really prepares.**
  What you saw: hitches the first time you play something, even with preparation on. Cause: the player build never registered my shader
  list, so the preparation step prepared nothing. Fix: it is registered and the store is saved before the step says it is done.
- **Entrances start much sooner, and a skipped entrance gets back to the ring faster.**
  What you saw: a long black screen at the start of an entrance and after skipping one. Cause: the entrance's stage props were read in a fixed
  order, each by unpacking a 160 MB file, and the wrestlers waited behind them. Fix: the props are read in slices and the wrestlers load first.
- **The camera no longer shows the ring's default spot at the start of an entrance.** Cause: the renderer showed the arena while the game was still covering the screen
  and the camera had not yet moved. Fix: it waits for the game's signal.
- **Classic WrestleMania banners and other one-sided stage pieces draw as the game draws them.**
  What you saw: logos on banners missing or see-through in older arenas. Cause: the renderer drew the back of surfaces the game hides. Fix: it
  hides them as the game does (10,465 pieces). It also makes the draw cheaper.
- **See-through stage pieces (grates, fences) follow the game's depth, alpha and order rules.**
- **Stage materials read the textures and layers the game's files name.** Cause: some materials took a grey
  stand-in for a texture the file names (the mat's noise, plain diffuse pictures on props) or drew one scrolling layer of several. Fix: every
  named texture is bound and every scrolling layer drawn. Honest note: at match cameras the mat's grain is as faint as on the 360.
- **One light column on the ladder match, not two.** Cause: the light piece was drawn twice. Fix: one draw, with
  the game's one-sided rule for every kind of model.
- **Create a Finisher and Create a Title previews work.** What you saw: black previews, and afterwards
  the main menu without its 3D scene. Cause: the preview is a copy of the game's own picture drawn back as 2D, which my renderer refused
  (an Xbox 360 habit, free there, costly on a PC); a leftover state stuck. Fix: drawn as the game does, state cleared.
- **Created superstars: hair, dog tag and necklaces follow the head, in matches and in the editor.** What you saw: bald heads, floating or missing
  pieces. Cause: created pieces had no owner in my renderer's record, and the dog tag was never read. Fix: attached to their body.
- **Created superstars: black eye rims fixed.** Cause: the see-through layer of a created body drew opaque. Fix: the same
  see-through rule the game's own faces use.
- **Created superstars: custom logos show.**
  Cause: logos are stamped into the picture the game composes; my renderer read it once and never again. Fix: it re-reads on the game's update.
- **Superstar Threads outfits keep their colours in matches and entrances.** Cause: my renderer threw
  away the saved colours whenever the outfit was the same stock outfit. Fix: kept, and refused only for created superstars (Hogan's ring
  attires were the same class, not seen).
- **Imported superstars: attires 1 and 2 load from the pack (Lashley's, for example).** What you saw: a white head or parts, "seemingly random". Cause: only the first attire's alias was found. Fix: every alias
  row resolves and the texture slots match what the game reads.
- **Superstar Importer: every superstar you import now shows up, no need to delete your save.** What you saw: only your first 1
  or 3 imports appeared, a different number for different players; deleting the save fixed it at the cost of your progress. Cause: the game
  records which download packs a save has already taken in, and copies a pack's characters only the first time it sees that pack, so imports
  added later were never copied. Fix: the importer's pack is offered to the save again on every boot, so the game's own pass copies the new ones.
  Also: a removed import's slot is not handed to the next import while a save may still hold his row (shown as "(used before)").
- **Title belts show the champion's nameplate.** What you saw: a blank plate on the belt. Cause: the game paints
  the champion's name into a texture in memory while the match loads, and my renderer only drew textures from the files. Fix: that painted
  plate is read once and drawn on the belt. (Only belts with a nameplate in the game have one: the WWE title's design has none.)
- **Blood draws.** Cause: blood textures are 4 to 32 KB and my reader capped them
  at 4 KB, so 51 of 54 were refused. Fix: the cap is the file's own size. (The blood option is off in my test save: turn BLOOD on.)
- **30 Years of WrestleMania: the captions draw, without a dark box.** What you saw: captions missing, or in a dark box. Cause: the box was a 2D piece dropped on some frames, and the captions only show
  when the game's own caption option is on (it was off in my tests, which looked like a bug). Fix: the box is drawn as the game's row. The
  flicker you reported does not reproduce on a PC; the phone is unconfirmed.
- **30 Years menu: the layered movie pictures draw.** Cause: its rows took the previous flush's state.
- **The Move-set editor no longer stalls at the loading screen (Signatures / Finishers).** Cause: when a large file did not fit the loader's memory heap, its
  read-end thread deadlocked (an Xbox 360 habit). Fix: such files skip the cache copy and are read straight.
- **The graphics driver stopping now shows a message.** Cause: the message only existed in my test build.
- **A load that never ends is noted in the log and names what it waited on.** It no longer
  false-fires on idle stretches.
- **Reports from the launcher read faster.** Report zips carry an automatic summary of what was not drawn (nothing is uploaded).

### Android

- **The Android release is a release build.** What you saw: nothing, but every phone build was marked as a
  development build with the debug behaviour on. Fix: the player build is no longer a dev build.
- **Phones no longer spin one core at 100 %, in the launcher and the game: less heat and throttling.** Cause: a bug in my pinned version of SDL makes Android's event wait loop without sleeping. Fix: the
  hint that stops it is set. A player's sudden drop in their third match looks like this heat; tell me if your phone is cooler.

## v0.4.0

**v0.4.0: the whole game is now drawn by my own renderer, and it runs about twice as fast on a weak laptop.**

This is the biggest change the project has had since the game first started on a PC. Until now, every picture still went through the
Xbox 360's way of drawing: the game wrote out its list of graphics commands for the 360's graphics chip, and my renderer read that list back
and replayed it, or redrew what it already understood and took the rest from the list. That middle step cost a lot of time on every frame,
most of all on weak machines, and it tied every fix to how the 360 did things.

In v0.4.0 that middle step is gone. The game no longer writes out its graphics commands at all. My renderer builds every frame straight
from the game's own data: every wrestler and attire, the arenas, the ring and ropes, the crowd, the entrance videos and titantrons, the
lights and shadows, particles and pyro, sweat and blood, the cages and Hell in a Cell, the menus, the HUD and the post effects. Each part
was worked out from the game's own code, not guessed from screenshots, and checked against the game's own picture. Nothing is replayed from
the 360 any more, so there is no fallback hiding a gap: before turning it on I went through every kind of thing the game draws and fixed
every gap I found.

To give a sense of the size: since v0.3.3 (four and a half days ago) this took more than 2,300 commits and about 180 written investigations
of the game's code, the last part of a renderer project that started on 2026-11-11. It is also the foundation for what this project is
really for: a camera, replays, lighting and cutscene tools that work on the game's own scene, not on a stream of 360 graphics commands.

Because this update rebuilds how the whole game is drawn, there will very likely be some issues I have not found yet. If something looks
wrong, please send it with Report a problem.

### Faster

- **About twice as fast on a weak laptop.** On my Surface Pro 6 (Intel UHD 620 graphics, the weak machine I test on), Daniel Bryan's
  entrance at AUTO (LOW, 720p), v0.4.0 against the shipped v0.3.3 on the same machine, run turn about:
  - with v-sync on (60 Hz): v0.4.0 holds **60 pictures a second** (1 % low 47), where v0.3.3 managed **48** (1 % low 33);
  - with v-sync off: v0.4.0 draws **about 96 to 106 pictures a second**, v0.3.3 **about 49 to 57**;
  - and it does that on about 3 W less power (about 15 W against 18 W), so the laptop runs cooler.
  - A match holds 60 there too. These were short runs while the laptop was still at full clock speed; a long run after it has
    heated up and slowed down is not measured yet.
- **Half the CPU work.** Writing out the 360's command list and reading it back cost the most CPU time of anything in a frame. On the
  Surface the work per frame went from about 109 ms of CPU time spread over 5.6 cores to 51 ms over 3.1 cores, and the game's own
  threads from 48 ms to 25 ms. The game's logic itself can now run about 1.85 times as fast there.
- **On a fast PC the limit is gone.** On my PC (Ryzen 9 5950X, RTX 4090) with v-sync off, Bryan's entrance runs at about 245 to 262
  pictures a second at 720p, and about 239 to 256 at 4K: the graphics card barely notices 9 times the pixels.
- **Phones get the same new renderer.** On my phone (OPPO Find X8 Ultra) the frame time graph is flatter than I have ever seen it.

### Everything still drawn

While building it, every gap between my renderer and the game's own picture was found by reading the game's code, fixed, reviewed and
checked. None of these were problems in v0.3.3 (the 360 command list covered them there); they are listed so you know what was covered:

- **Wrestlers:** spring-hair attires (119 of the 241 attires), alternate attires, combined attires (30 Years legends, Superstar Threads,
  created superstars), Bobby Heenan's colours (his WrestleMania 2 black tux and red bow), faces and wrinkles, eyelids, sweat and blood,
  pieces the game takes off a body (The Rock's People's Elbow pad), Royal Rumble entrants and swapped slots, DLC and mod superstars, and
  wrestlers in the post-match replay.
- **Entrances:** title belts, microphones, caps and other entrance props, every pyro, smoke and light sprite (before, most of Cena's
  entrance effects were missing in test builds), the floor light pools and the follow spot, the stage screens with their videos, and the
  finisher / signature / comeback ghost effect.
- **Matches and arenas:** steel cage, Hell in a Cell, Elimination Chamber, the Inferno ring fire, ladders (and the ladder match's light
  shaft), tables, chairs, steps and the announce desk, created arenas from Create an Arena, the barricade padding, the crowd's lighting,
  arena reflections, searchlight beams, blood on the mat, and the game's own black scene clear.
- **Arena textures the game itself lacks:** a few arenas name a texture their own file does not hold (the Xbox 360 simply drew whatever
  texture was last used). My renderer now takes the identical texture from another arena's file instead (first case: a light beam in the
  WrestleMania 29 and 30 arenas).
- **Pictures the game saves:** the Create a Superstar roster portrait, the Create an Arena screenshot, the replay-clip and highlight reel
  thumbnails, and the highlight reel's film effects (defocus, emboss, old-film grain).
- **Menus and the HUD:** all drawn by my renderer now, and a picture shown for the first time no longer flashes black while it loads.

### 30 Years of WrestleMania

- **PLAY THIS MATCH goes straight to the match.** What players saw: the launcher's 30 Years page started the game and then walked through
  the 30 Years menus to reach the match. Now it goes from the title screen through the main menu in about a second and straight into the
  mode's own match card, intro and entrances, with no 30 Years menus in between. It works on phones too (there, the jump used to stop at the
  30 Years menu). I played a whole match this way on my phone, to the end, with every cutscene and event.
- **Matches started from the launcher in later eras had no captions.** Cause: a jump past the first era kept the first era's caption list,
  so that era's on-screen captions were not drawn. Fix: the jump now fills in the game's own selection exactly as the menus would.
- **One VINTAGE LOOK setting.** VINTAGE LOOK (RETRO ARENAS), in the launcher (was FILM GRAIN (30 YEARS)), turned off only the sepia colour.
  Now it switches the whole old-footage look of the retro WrestleMania arenas together: sepia, darkening, film grain and dark edges. Off shows
  the arena clean. It applies when the game starts.

### Fixed on phones while testing this version

These four showed up on my phone with the test builds of v0.4.0 and are fixed:

- **Flicker and stretched top / left edges in the retro arenas.** Cause: the old-film grain picture is meant to repeat across the screen,
  and my renderer stretched it instead. Fix: 2D pictures now repeat or stretch exactly as the game asks.
- **The 30 Years season video was black.** Cause: that video is drawn by a kind of 2D picture my renderer did not handle yet. Fix: it is
  drawn.
- **The titantron was black in seven arenas** (WrestleMania III, VI, VIII, X-Seven, 23, XXVI and XXVII). Cause: those arenas give their
  screens a shine, and my renderer skipped the screen in that case. Fix: a screen never takes a shine, as in the game.
- **Wrestlers vanished for a few frames in entrances** (Stone Cold in my report). Cause: when the game's update and my copy of a wrestler's
  pose disagreed for a moment, my renderer dropped the wrestler. Fix: it keeps the last good pose for those few frames.

### Other changes

- **Shift, Ctrl and Alt can be bound on their own** in Settings -> Advanced -> KEYBOARD CONTROLS (MAP KEYS). Before, they only worked as
  part of a combination such as SHIFT + UP. AltGr, losing focus while binding, and a warning when two binds overlap are handled. PC only.
- **Stuck loading screens now leave a note.** If a load gets stuck (some players reported an endless loading screen entering the Moveset
  editor's Signatures / Finishers, which I could not make happen here), the game writes which file it was waiting on into its log, and
  Report a problem includes it.

### Not in this version yet

- **DLSS, DLAA and FSR are not available** with the new renderer yet. If one is chosen, the game shows the plain picture and says so in its
  log.
- **Screens wider or taller than 16:9** (ultrawide monitors, and phones with a wide screen) show the 16:9 picture with bars at the sides,
  not filled: the new renderer does not widen its camera yet. The ultrawide fill from v0.3.2 comes back when it does.

## v0.3.3

**v0.3.3: a lot faster on weak machines and phones, and the black title screen on some phones is fixed.**

Over the last two days I measured dozens of small speed-ups in my renderer on a weak laptop and kept only the ones that clearly paid. Until now they were all switched
off for players. Now they are on for everyone, on PC and on phones, and the pictures should look the same.

### Faster

- **The game runs faster almost everywhere, most of all on weak machines and phones.** The game spent time on work nobody sees: re-reading the same data every frame,
  copying pictures nobody looked at, recording crowd members that my renderer then threw away, and threads waiting on each other. On my Surface Pro 6 (Intel UHD 620
  graphics), after it had warmed up and settled, v0.3.3 against v0.3.2 in back-to-back runs: Daniel Bryan's entrance 38 -> 46 pictures a second (+21 %), Brock Lesnar's
  entrance 41 -> 51 (+26 %), and a match now holds its 60 more steadily. Every part of the frame got cheaper: the game's own drawing thread, my renderer's thread and the
  graphics card's time. On my PC (RTX 4090) the new renderer's pictures were checked against the old path at 720p and 1440p.
  - On weak machines (where the quality setting AUTO picks LOW) three more cuts apply: smaller shadow maps, a lighter final picture step and fewer copies. They do
    nothing on STANDARD or HIGH.
  - If something looks wrong that did not in v0.3.2, start the game with `--wwe2k14_s102_bundle3=false` and tell me: that gives v0.3.2's behaviour back.

### Fixed

- **Black title screen on some phones.** What players saw: on some phones (a Mali graphics chip in the report I got) the picture stayed black from the title screen on,
  while the menus' sounds played. Cause: the game's textures are stored in a compressed format (BC) that some phone graphics chips cannot read at all, and my renderer
  refused those textures. Fix: on a graphics chip that cannot read them (Mali, Samsung Xclipse, older Adreno 6xx and any other), the textures are unpacked when they load.
  Chips that can read them (every PC graphics card, newer Adreno) are unchanged. I could not try it on a Mali phone myself; it was checked on a simulated one.
- **A picture could stay one frame old after the game skipped a frame.** What players saw: now and then an effect or a texture (anything the game redraws into an
  image only some frames) looked a beat behind. Cause: when my renderer skips a frame to catch up, a copy that frame would have refreshed an image was left out, and if
  the next frame did not refresh it either, nothing wrote that image again until the next change. Fix: such a copy is kept when the next frame would not redo it.
- **A crowd drawing step read past the end of a table.** What players saw: probably nothing, but on some graphics drivers a read like that can corrupt a picture or stop
  the graphics card. Cause: unused bone slots in the crowd's bodies held the value 255, and the crowd's drawing step looked that bone up in a table of 21. Fix: such a
  bone now counts for nothing, as it always should have.

### Phones

- **Phones get the same speed-ups as the PC.** I ran both entrances and matches on my own phone (an Adreno 830) and saw no picture errors. Phones with other chips
  (Mali, Xclipse) have not been tried by me with this release: if something looks wrong, a report helps a lot.

## v0.3.2

**v0.3.2: the game now draws with a renderer I wrote, and it brings your own music.**

Until now the game's scenes were replayed from the Xbox 360's graphics commands, one by one, through an emulated 360 graphics chip. Now the crowd, the arena, the ring, the wrestlers,
the lights, the shadows, the effects and the post effects are built from the game's own data and drawn by my own renderer, which also owns the window and the pacing. Whatever it
does not know yet, it still gets from the game, so nothing is dropped. The picture should look the same. The point is that it is mine to fix and to improve. It is on for everyone.

### New

- **Your own music in the game.** Put in songs in almost any format (MP3, M4A, WAV, FLAC, OGG, Opus, WMA and more) and give them to a superstar's entrance. Every song is brought to
  the same loudness as the game's own entrance themes, so a quiet recording is not drowned out and a loud one does not blast, and it gets the same arena echo the stock themes
  have. Your original file is never changed; switch USE MY MUSIC off and the game's own themes come back.
- **Songs are converted the moment you add them.** In the launcher's MUSIC tab, Add a song... and Assign music... convert right then, with a progress bar (song 2 of 5, what it is
  doing, a Cancel button). The game itself never converts anything, so it cannot slow a match down. A song that cannot be read is refused with a plain sentence instead of
  failing later. If something is still unconverted when you press PLAY, the launcher finishes it first (or you can PLAY WITHOUT WAITING).
- **Hear your song in Create an Entrance.** The MUSIC list's preview now plays your own songs (before, they were silent there and only played in matches).
- **USER PLAYLIST works, with a Custom Playlist picker.** On the Xbox 360, USER PLAYLIST played a song from the console's own music library, so on PC and phones it was
  greyed out and did nothing. Now choosing it in the entrance editor's MUSIC list opens a picker over your music library (`Mods > music > library`), with the album art
  from the file's tags, the title and artist, a play button on each cover to hear it, a CURRENT tag on the saved song, and mouse, keyboard, controller and touch all working.
  The song you pick plays in the editor's preview and at the entrance, for every superstar set to USER PLAYLIST (one song per superstar is coming).
- **Ultrawide screens are filled properly.** On 21:9 and 32:9 the game decided who was in the crowd with a test against its own 16:9 camera, so the sides of the stands were
  empty and the corner pieces of the barricade were cut off. I now feed the game's own tests the shape of your screen: more of the crowd and the barricade corners out to the
  edges, with 16:9 exactly as before. Checked on my PC at 21:9 and on my phone at 20:9.
- **Menu bars and the match-info box stay in the picture on ultrawide.** Some rectangles stayed at their 16:9 positions while everything around them squeezed. Fixed
  (Create a Superstar's clothing menu, the 30 Years cage-controls bar, the match-info screen).
- **Create a Superstar works at ultrawide.** At 21:9 and wider the editor was dark with no wrestler in it. A pass that is placed in whole pixels was squeezed around the wrong
  centre. It is lit again and the wrestler is back, with no dark outline. The editor's body and backdrop are now drawn by my renderer too.
- **Shadows and effects from the new renderer.** Wrestler shadows, the ring's plane shadow, rim light, the screens, the post effects (the 30 Years film look included) are all drawn
  by my renderer. Dark patches in carries and pins (Cena's AA) are gone, and wrestlers cast shadows on each other again.
- **Two new launcher settings:** V-SYNC (how pictures reach the screen; the game's speed never changes) and FILM GRAIN (30 YEARS), which draws that mode's old-film look clean.
- **The Superstar Importer is easier.** Imported superstars are built in before every game start (YOUR SUPERSTARS), and the importer can add many at once and edit one.
- **Launcher tidy-up.** The MODS page's tab headers no longer run under the buttons: when they do not fit they get arrows. The MUSIC tab explains what each part does. The
  TRUE NATIVE switch is gone from the launcher (the new renderer draws everything it did, and more); ORIGINAL LOOK stays. ENHANCED POST EFFECTS is gone too (the new renderer's post look replaces it).
- **Dynamic resolution is removed, on purpose.** It was an experimental phone setting that dropped the picture to a smaller size while the phone could not keep up, and it caused problems more often than it helped. The new renderer's speed work replaces it, so nothing you relied on is lost.

### Smoother

- **No Xbox 360 graphics chip is emulated any more, and the game keeps its own time.** The game used to run a whole emulated graphics processor next to my renderer, only to
  answer a handful of fences and flips. That is gone: the game's timing now comes from my own, smoother 60 Hz clock (a Taker entrance at normal speed: 60.0 fps, 1 ms late at
  worst, no hitches) and the game uses 34 fewer threads and, in my one comparison, about 150 MB less RAM (video memory went up a little, about 45 MB).
- **Fewer stutters the first time you play something.** The game now keeps the compiled graphics pipelines between runs (per player, on your own drive, built from your own files), so
  the second launch builds them in about a tenth of the time (100 ms to 11 ms in my pair of runs).
- **The 600-frame stall in entrances is gone.** About ten seconds into an entrance (frame 600) the game used to freeze for around half a second. It was a clean-up of
  geometry that ran all at once. Frames 600 and 601 now take as long as their neighbours (Undertaker's entrance, measured).
- **Matches start sooner and calmer.** The arena, ring and crowd used to start loading only when the first frame that drew them arrived. They now start as soon as the match
  card names the arena, about 1.5 seconds earlier: the crowd is ready around 2.5 seconds before the match clock starts.
- **The crowd costs about half as much.** Per member 2.2 to 1.2 microseconds, the far cards 0.65 to 0.16 (a long match, normal speed, measured). Less CPU, same crowd.
- **Crowd signs no longer flicker.** The waved signs and foam hands re-rolled whether to draw every frame below crowd density 100 (the phone's 70 default). They now keep their place.
- **Replay thumbnails no longer stop the game.** Saving the highlight picture used to hold the game's thread for 50 to 90 ms per picture; it is delivered a few frames later now.
- **Create a Superstar loads faster.** The editor no longer loads about 160 MB of match props it never draws.
- **The wrestler list no longer blinks at the start of a run.** The game folder is scanned from the first frame.

### Bugs you reported

- **The pause menu and parts of the crowd could vanish after several matches.** My renderer kept a copy of each new vertex shader in a fixed 4 MB area of the game's
  memory and never let one go, so after about five loads (matches, or trips into the entrance editor) the area was full. From then on every draw that needed a new shader was
  dropped: the pause menu went invisible and the crowd blinked in and out. The copies are no longer kept (each is made in one reused slot and read once), so the area
  does not fill however long you play.
- **Phones: crash when pressing Home, and a black picture on coming back.** Android replaces the game's window when you leave. My renderer kept the dead one and later released the
  graphics objects the game was still using. It now lets go of the window and re-creates its drawing surface on the new one when you return, and releases nothing while the
  game is in the background. I tested home-and-back on the release build of the phone app and it worked.
- **Phones: a false "BLACK" / "HANG" warning in the log.** The watchdog counted frames the new renderer never submits. It now only counts real presents.
- **Phones no longer ask for notification permission.** Building tron previews in the background used to ask for it, and some phones flag it as sensitive. It is gone; the
  progress is the bar on the game's screen. The background build itself still works.

## v0.3.1

**v0.3.1: fixes, and two big new tools.**

### New

- **Arena Viewer.** Look around any arena and wrestler in 3D without starting the game, on PC and on phones. Play entrances on a timeline with their trons and stage video, fly a free camera, build camera paths and render them out, click anything to inspect it, and try your mods. It reads your own game files and your DLC. Open it from the MODS page.
- **Superstar Importer.** Add community characters to the game's roster from a .pac or a .zip, one at a time or a whole zip at once, on PC and on phones. Give each a name and a base wrestler, who provides the moveset, entrance, music and tron. Take a roster portrait from the model or upload your own image. They appear under DOWNLOADED SUPERSTARS, all in one pack with one switch, USE MY SUPERSTARS, and switching it off gives you the original roster back. You don't need any DLC. If you add DLC later, open the importer and press BUILD INTO GAME again.
- **Lighting mods.** Change the light colours of arenas and entrances in the Arena Viewer's LIGHT tab and save them as a mod. USE MY LIGHTING, on that tab, applies them in the game.
- **Tron previews on phones.** Building them now shows a progress bar and can run in the background with a notification. If you have already built them on PC, EXPORT FOR PHONE makes a zip the phone launcher can import.

### Bugs you reported

- **Post-match celebrations no longer turn the background into coloured garbage.** A small speed trim from v0.3.0 skipped a blur the game uses only up close in entrances. The game runs celebrations in the same mode as entrances, and there the trim skipped the background's blur instead, so the background showed leftover memory. The trim never gave a measurable speed gain, so it is off.
- **A screen could stop updating while the game kept running.** One kind of draw that TRUE NATIVE can't handle was mistaken for one still being prepared, and the whole frame was held back. If that draw came every frame, nothing reached the screen. I hit this on my phone on the match-up screen with an imported superstar, and it is fixed there.

### Phones

- **Reduced precision is gone.** Phones ran some of the arena's colour maths at half precision since v0.2.5. Its speed gain was never measured on its own, and it is the likely cause of glowing white surfaces some Adreno phones showed, like the ring steps in the NXT arena. Every phone now uses full precision. The first start after the update prepares its shaders again.
- **The tester-only STORAGE and REDUCED PRECISION options are gone from the launcher.** Phones stopped depending on the 128 MiB graphics memory limit in v0.3.0, so the storage choices no longer matter. SAFE MODE's last step, which only turned reduced precision off, is gone too.

## v0.3.0

**v0.3.0: TRUE NATIVE grows up.**

When TRUE NATIVE became the default in v0.2.19, it was the biggest change this project had ever made: the game's drawing moved off the Xbox 360's way of working and onto a renderer I own from top to bottom. It was fast on my machines. Then it reached yours, and it landed with more bugs than I expected: invisible wrestlers, broken shapes, flickering crowd signs, black screens, stutter on some laptops, low menu frame rates on some phones. A lot of that work looked like it had not paid off yet.

This release is the payoff. Every one of your reports was read line by line. I went back through the whole graphics path, measured where the power and the time really go on weak machines, and rebuilt what was wrong at the root instead of patching around it. Along the way I found faults that had been hiding for a long time, including one that made every single frame stall. The result is the fastest and smoothest this game has ever run here, on PCs and on phones.

### Performance

- **Every frame now reaches the screen.** On weak GPUs about a quarter of the frames the game drew were thrown away before they reached you, so it looked worse than the fps counter claimed. Every drawn frame now arrives. This alone took Bryan's entrance on my test tablet from about 34 to about 44 shown fps.
- **A hidden stall in every frame is gone.** Each frame stopped, waited for the one before it, then rebuilt its final drawing step, because a value that should have remembered the screen's format was never written. Removing it took the worst moments of Bryan's entrance from about 24 to about 33 fps. This should also help the stutter reported on Intel Iris Xe, which I could not test.
- **The pyro stutter is gone.** Big pyro used to bring TRUE NATIVE to its knees. About 2,700 tiny particle draws a frame now merge into a few long ones, and those frames no longer stall the renderer.
- **Huge gains on weak machines.** My Surface Pro 6 (Intel UHD 620, no fan) is a harsh test: it throttles hard, and its CPU and GPU share about 14 watts once warm. Shown fps there, after a long warm-up:
  - Match: about 49 to **60**
  - Brock's entrance: about 45 to **56-58**
  - Bryan's entrance: about 36 to **49-52**
- **Phones fly.** On my phone (Snapdragon 8 Elite) at 1080p in 120FPS mode, entrances run at **80 to 100 fps** and the match is close to a **locked 120**. The smoke in Undertaker's entrance, which used to drag everything down, no longer does.
- **Less work everywhere.** Wrestlers are skinned once a frame instead of once per pass. Uploads are merged into far fewer GPU commands. The drawing thread does less per draw. The game's hottest maths and memory routines now run as native code. Guest memory on Windows no longer pays a check on every access, which also shrinks the game's code by more than a quarter.
- **Far fewer first-play stutters.** The list of shaders prepared in advance nearly doubled, built from a run across the whole game.

### TRUE NATIVE on phones

- **The picture comes back when you return to the game.** Pressing Home and coming back could leave you with a black picture, because Android replaces the game's window and the renderer never picked up the new one. Confirmed fixed on my phone.
- **Phones no longer depend on the 128 MiB graphics memory limit.** This is the structural fix I most wanted. Many phone GPUs can only see 128 MiB at once, which forced the game through a fragile workaround. Wrestlers, arenas and the crowd now draw from real vertex buffers, the way any ordinary mobile game does. This is the fix aimed at the broken shapes, spikes and invisible wrestlers on Adreno phones. It runs clean on my phone and on every phone GPU I can emulate, but I do not own the phones that reported those bugs, so it **should fix them, not confirmed yet**.
- **Crashes now name themselves.** A bug in the crash handler hid many phone crashes from their own logs. They are now recorded, so reports can say what went wrong.
- **QUIT TO DESKTOP no longer crashes on phones.**
- **Silent freezes are detected and logged,** and repeated failures offer a safe mode instead of a dead end.
- **Unknown GPUs start in a plain, safe mode,** so a phone I have never seen starts on the most proven path.
- **Low menu frame rates on Mali phones: should fix, not confirmed on that phone.** Menus could overflow a fixed buffer and take a slow path.

### Bugs you reported

- **Crowd signs no longer flicker.** One of your biggest complaints. The crowd density choice used a spectator's exact position, so anyone moving re-rolled in and out of the crowd every frame, signs included. Fixed on my PC; should fix on phones, not confirmed on a phone showing the bug.
- **The 540P draw height no longer gives a black screen in TRUE NATIVE.**
- **ORIGINAL LOOK no longer freezes in matches in TRUE NATIVE.** It now runs without MSAA.

### Settings

- **Your settings now win over QUALITY LOW.** LOW used to override your other choices. It now only sets starting values, and whatever you change stays changed.
- **720p is the new default resolution.** Far more sensible for most machines, and you can still pick higher.
- **LOW is lighter on PC.** Shadows, crowd poses, light strips and the wrestlers' rim light update at half rate on LOW. I checked this in motion and it looks good.

### DIAGNOSTIC RUN: help me fix what I cannot see

My own devices hide a lot of these bugs, so testers should not have to send log after log. **DIAGNOSTIC RUN** is one button, in the launcher, and on phones under LOGS AND UPDATES. It plays a short route by itself for about 3 minutes and saves one zip with everything I need: picture by picture through each stage of a frame, what the GPU really did with the wrestlers' vertices, and what your device reports. The game looks strange during the run, with flat grey or black scenes. That is on purpose. Your own save is not used.

### Known

- **Windows:** the game now uses a memory feature of Windows 10 1803 or newer. I have only tested it on Windows 11 build 26100. If your Windows cannot do it, the game shows a clear message and stops: please tell me your version.
- **Very weak machines:** Bryan's entrance is not a locked 60 on the Surface. CLASSIC (30 fps entrances) has plenty of headroom there.
- **The purple Randy Savage** in 30 Years of WrestleMania is not fixed. It looks like part of the attire build going missing on some device, and I do not know which one yet.
- **Phone fixes marked "should fix"** need you: a DIAGNOSTIC RUN from any phone with a graphics bug is the best help you can give.

Thank you for every report. They are the reason this release exists.

## v0.2.19

TRUE NATIVE, my own renderer, is now the default, and it is faster than when I first showed it in v0.2.18.

- **TRUE NATIVE is now on by default.** In v0.2.18 it was an experiment I had only tried on one match. Since then I have taken it through the whole game on my PC: the arenas, the roster including the DLC wrestlers, all 62 match types and the modes, with full entrances, and it now draws all of it itself. Everyone who updates gets it, including people whose launcher had NATIVE saved. The TRUE NATIVE switch is still in Settings -> Advanced: if something looks wrong on your PC, turn it off and send me a report (launcher: Report a problem).
- **It no longer falls back to the Xbox 360's way of drawing.** Early TRUE NATIVE still handed parts of a frame back to the old 360-style path. That fallback is gone: anything my renderer cannot draw is counted and logged instead. On my PC the pictures stayed within my check's tolerance, and a timed Lesnar vs Bryan match at normal speed ran at the same 60.0 fps as before.
- **Faster.** Measured on my PC (RTX 4090) at 720p with the frame limiter off, Lesnar vs Bryan, one run each way: Brock's entrance went from 155 to 218 fps on average, Bryan's from 171 to 210, and the match from 247 to 288. A second round of trimming (less work per object the game draws) added about 2% on top, and the match's 1% low went from 197 to 209 fps. The causes: the game asks for the same drawing work many times a frame and my renderer now reuses the answer; the crowd is drawn in fewer, bigger batches; and objects outside the camera's view are skipped. One test each on one PC, limiter off, so the gain at a normal 60 fps cap will be smaller.
- **A steadier crowd.** Thinning the crowd with CROWD DENSITY used to make spectators pop in and out as the camera moved. The cut-off is now steadier.
- **30 Years of WrestleMania matches load again in TRUE NATIVE.** Picking one could crash on load, and its opening arena could draw black. Both are fixed, and Heenan's clothes now draw correctly.
- **The picture no longer freezes after minimising the window.** Minimising the game and restoring it could leave the picture frozen while the game kept running at 60 fps behind it. Cause: the window's drawing surface was lost and was only re-created if the window size changed. It is now re-created when the window is restored; I checked it with a minimise and restore.
- **Integrated graphics: automatic LOW quality.** QUALITY AUTO now picks LOW on integrated graphics (for example Intel laptops): the picture is drawn at 720p and scaled up with a sharpening upscaler, and the crowd is thinned to 70%. You can change it by hand in the launcher. I have checked that it chooses the right settings, but not yet measured how much faster it is. Other graphics cards keep STANDARD, unchanged.
- **Shaders are prepared before you play.** The launcher's PREPARING SHADERS step now also converts the extra shaders TRUE NATIVE needs, from your own game files, so the game does not stutter converting them mid-match. Nothing from the game is shipped: the list I ship only names which shaders to prepare.
- **Graphics cards that can only see a small slice of memory.** Some GPUs can address only 128 MiB of memory at once, which gave broken shapes in TRUE NATIVE. The game now detects this and works around it. I tested it on my PC by pretending to be such a card; real cards are tested on phones (see the Android notes).
- **Dynamic resolution works with TRUE NATIVE.** With DYNAMIC RESOLUTION on in the launcher, the game now lowers the 3D scene's resolution a little when frames run slow (the menus and the HUD stay sharp), as it already did for NATIVE. On my PC a forced 75% looked only slightly softer, with everything in place. It stays behind its toggle.
- **Vulkan 1.1 compatibility.** A GPU stuck on Vulkan 1.1 (typical of older phones) rejects the game's shader data layout. The game now asks for the two extensions that allow it. Checked against an emulated Mali-G57 profile (12 errors before, 0 after), not on a real one.

## v0.2.18

A fix for v0.2.17's endless loading screens, new graphics settings in the launcher, and an experimental renderer
switch.

- **No more endless loading screens.** Since v0.2.17 some loading screens never finished, most often in Defeat the
  Streak / Defend the Streak, Create an Entrance and the moveset editor. The cause: v0.2.17 gave the game an Xbox 360
  hard-drive cache so MATCH HIGHLIGHTS could work, and the game then also switched on two large caches of its own
  that had never been used here before. Those two are now turned away, as they were in every version before v0.2.17;
  MATCH HIGHLIGHTS and post-match replays keep working. If you played v0.2.17, the files `CAR.cac` and `EditEx.cac`
  in your user data's `cache_partition` folder (about 600 MB) are no longer used and can be deleted.
- **New graphics settings: SHADOWS, CROWD DENSITY and DEPTH OF FIELD.** The launcher's Graphics page can now turn
  the shadows off, thin the crowd in 10% steps, and turn the background blur off, for more speed on weaker PCs. They
  work with the NATIVE renderer. The defaults keep the game's look. ORIGINAL LOOK moved to Settings -> Advanced.
- **NATIVE on graphics cards without fragment shader interlock.** On these cards (some older AMD cards and
  drivers) most of the match frame fell back from v0.2.16's faster whole-frame drawing to the older, slower way: the
  game's screen clears weren't understood on that path. Two fixes, and now the whole match frame takes the fast path
  there too, with the same picture. Tested on my NVIDIA card forced onto that path, and on a phone (which uses it).
- **TRUE NATIVE (experimental, off by default).** A new switch in Settings -> Advanced that hands the game's drawing
  straight to my own renderer, with my own shaders, instead of going through the Xbox 360's graphics commands. I have
  only tested it with Lesnar vs Bryan (both entrances and the match) on my PC. Leave it off unless you want to try
  it, and please send a report if something looks wrong.

## v0.2.17

A bug fix release: four fixes from your reports, plus a keyboard fix for the ladder match.

- **Royal Rumble: wrestlers no longer freeze on a finisher.** With RUN-INS switched on in the launcher, any finisher,
  signature or running move in a Royal Rumble froze both wrestlers for good while the rest of the arena carried on.
  The cause: my run-in switch turned on the game's interference system in every match, including the ones the game
  itself keeps it out of. Now it only adds run-ins where the game allows them (one-on-one matches). Reported on
  GitHub (#92, #93).
- **Match highlights and post-match replays work.** After a match, the replay of the finish now plays and MATCH
  HIGHLIGHTS can be picked; neither had ever worked. The game keeps its replays on the Xbox 360's hard-drive cache,
  which wasn't there. It now gets one in your user data folder (about 750 MB; the game sizes these files itself).
  Reported on GitHub (#61, #80).
- **30 Years of WrestleMania in full screen: no more double picture.** In the old-era matches (WrestleMania I to
  X8) with the picture filling a wider screen, part of the screen showed the old-footage colouring and the rest a
  second, shifted copy of the picture. The game draws that colouring after its picture is done, where my full screen
  mode treated it like the HUD and squeezed it into the middle. Now it covers the whole screen; the soft dark edge
  around the picture stays 16:9. Reported on GitHub (#69, #98).
- **Royal Rumble: the ring bell and the announcer's intro are back at FRAME RATE 30.** With the 30 fps setting the
  Rumble started silent (crowd only): the game plays some sounds at an exact moment, and at 30 fps its clock jumped
  over that moment. Reported on GitHub (#63).
- **FRAME RATE 30 is now marked experimental.** The game was made to run matches at 60, so some timings can still be
  off at 30 (the match timer counts at half rate, get-ups take longer). Use 60 if anything looks or sounds wrong.
- **Keyboard: the right stick behaves more like a real stick.** Pressing up and down together no longer snaps the
  stick back to the centre (the key pressed last wins), and a very quick tap is no longer missed. This is for the
  ladder match's belt grab on the keyboard (GitHub #77); I couldn't test the belt grab itself yet, so please tell me
  whether it works for you now.

## v0.2.16

Matches now hold 60 fps on my Intel test laptop: the NATIVE renderer draws the whole match frame itself, without going
through the Xbox 360's way of drawing at all.

- **Matches at a steady 60 fps on modest graphics.** On my Intel laptop (a Surface Pro 6 with UHD 620 graphics, at
  720p) a Lesnar vs Bryan match averaged 54.8 fps in v0.2.15, with its slowest 1% of frames at 38.8 fps; now it holds
  the 60 fps cap, with the slowest 1% at 50 fps. Frames that took longer than 20 ms (the stutter you feel) went from
  17% of the match to 1%. The cause: even with v0.2.15's own shaders, every part of the picture still went through a
  copy of the 360's special picture memory (EDRAM): each step loaded its pixels from it and stored them back, and every
  copy the game made went through it too. Now every step of the match's picture is drawn straight into the PC's own
  images, and the copies the next effect needs are served from them. On a fast graphics card the game was already at
  its cap; there it now needs less of the card's time for the same picture.
- **Entrances: a first part.** Most of each entrance's picture is now drawn the same way. On the same laptop Brock's
  entrance went from 45.2 to 48.4 fps (its slowest 1% from 17.8 to 24.9 fps) and Bryan's from 39.5 to 40.8 fps.
  Entrances are what I'm working on next.
- **The same picture.** I compared it with v0.2.15's at 720p and 1440p: identical or within a level or two of
  brightness in a few pixels. It's on with the NATIVE renderer (the default); the extra flag
  `--gpu_native_owned_frame=false` (Settings -> Advanced) brings back v0.2.15's NATIVE.
- **The launcher now installs its own updates.** From this version on, UPDATE NOW downloads the new release, checks it
  against the release's SHA-256, and RESTART AND FINISH swaps the files in, keeping a backup and putting it back if
  anything goes wrong (UPDATE FAILED then says why, with REPORT A PROBLEM). Release notes now show with their
  formatting. **Download v0.2.16 by hand this once:** v0.2.15 and older launchers can't install updates themselves.
- **Gameplay is unchanged.**

## v0.2.15

The biggest speed update yet, aimed at laptops and integrated graphics: a reworked NATIVE renderer with my own
versions of every shader the game draws matches and entrances with, a faster first start, and shorter hitches when an
entrance begins.

- **Faster matches and entrances, most of all on modest graphics.** On integrated graphics such as Intel's HD / UHD 620,
  the game was held back by its graphics chip, and much of that time went into work the PC does not need: the game
  copies its picture several times a frame for the next effect in line, and my translations of the Xbox 360's shaders
  carried overhead that only made sense on the 360. NATIVE now:
  - draws every match and entrance with my own versions of the game's shaders: the crowd, the superstars, the arena and
    stage, the shadows and lighting, the post effects and the on-screen sprites. They compute the same picture as the
    game's own (identical but for tiny rounding) with far less overhead;
  - draws the crowd as one batch instead of one member at a time;
  - skips copies of the picture that nothing reads, and lets the effects that need the picture read it where it already
    is, instead of from a copy;
  - lets the game run ahead while the picture is drawn behind it, instead of waiting on the drawing at every step.
  
  I measured each step on its own on my Intel test laptop (a Surface Pro 6 with UHD 620 graphics, at 720p). For
  example: my own shaders made matches 15% faster and entrances 17-19% faster; my own versions of the superstars'
  materials, another 14% in matches; dropping the unused copies, 14% in Bryan's entrance; reading the scene in place,
  7% in matches. These come on top of each other. On a fast graphics card the game was already at its frame cap; there
  it now needs less of the card's time for the same picture. It's on with the NATIVE renderer (the default) and stays off
  with DLSS, DLAA, FSR or the ACCURATE / LIGHT renderers. The extra flag `--wwe2k14_native_frame=false`
  (Settings -> Advanced) brings back v0.2.14's NATIVE.
- **A much faster first start on slow PCs.** If you had played with the older renderers, the game prepared their
  stored graphics at every start, even when NATIVE draws everything. On my Intel laptop that was about 3 minutes of
  "not responding" before the first frame. NATIVE now skips them. The shipped list of graphics to prepare (PREPARING
  SHADERS on the first launch) is also up to date and leaner: 461 to make instead of 761 on most PCs (448 instead of
  633 on graphics without the feature NATIVE's accurate path uses).
- **Shorter hitch when an entrance starts.** Since v0.2.10's fix for Superstar Threads outfits, the first second of each
  entrance could run at about 23 fps while the game read back pictures it only needs for building outfits. It now stops
  reading back the ones it doesn't need after 4 frames, and outfits still build correctly.
- **Look:** the far-away crowd is thinner (every other distant member is left out; nearby fans are unchanged), and
  texture filtering STANDARD is now the game's own instead of a forced 4x (floors and mats at an angle may look a little
  softer; choose 8x or 16x in GRAPHICS for sharper).
- **Gameplay is unchanged.**

## v0.2.14

Two players on one controller and the keyboard, a fix for PCs whose sound device won't start, and a fix attempt for
black eyes on Intel graphics.

- **New: the keyboard is a player of its own.** With KEYBOARD CONTROLS on and a controller plugged in, the keyboard
  used to drive the same player as the controller, so two people with one controller couldn't play each other. Now
  the keyboard is the next player after the controllers: player 2 next to one controller, player 1 with none. On the
  superstar select screen, press up on the keyboard (W) to join with your own cursor, as a second controller would.
  Whoever presses Start first on the title screen is player 1 and plays with your save. The mouse in the menus goes
  with the keyboard player. To go back to one shared player, turn off SEPARATE PLAYER in the launcher's KEYBOARD
  CONTROLS window (SETTINGS > ADVANCED > MAP KEYS).
- **Fixed: the game crashing as it starts on some PCs (0xC0000005).** When Windows' default sound device couldn't be
  opened, the game crashed a moment after it started, every time. The Xbox 360's sound never fails to start, so the
  game didn't expect it. The game now starts without sound instead, and its log says why ("no audio device could be
  opened"). If you have no sound, check the default playback device in Windows' sound settings.
- **Intel graphics: a fix attempt for black eyes in entrances.** On Intel graphics (reported on an HD 520) the
  superstars' eyes could turn all black during entrances, while matches looked fine. I couldn't reproduce it on my PC.
  My best lead is a speed shortcut in the NATIVE renderer's maths that Intel's driver handles differently: it rounds
  tiny numbers to zero, and that can end in a black pixel. On Intel graphics the game now does those multiplications
  exactly as the Xbox 360 does. If the eyes are still black, or the game got slower for you, please send a report
  (launcher: Report a problem).
- **Gameplay is unchanged.**

## v0.2.13

Your own songs as new entrance themes, and entrances that start smoothly.

- **New: add your own songs as new entrance themes.** The game's own way to use your music (USER PLAYLIST) needs the
  Xbox 360's music library, so it never worked on the PC, and until now a song of yours could only replace a
  superstar's theme. Now every song you add becomes a new entry of its own at the end of the game's MUSIC list, next to
  the game's themes, and no theme is replaced. Add songs in the launcher under MODS > MUSIC > Add a song... (MP3, M4A,
  WAV, FLAC, WMA or AAC), or copy them into the folder that Open the songs folder shows. Then in the game: CREATIONS >
  ENTRANCE > pick a superstar > EASY CREATION > MUSIC, pick your song (it's named after its file, in capitals), and
  ACCEPT. That superstar now walks out to it in matches. Each song keeps its own number (in `slots.txt` in the same
  folder), so adding or removing other songs never changes who has which song. You can change the name the game shows
  on the MUSIC tab. Needs USE MY MUSIC on (the same switch as USE MY VIDEOS; on by default).
- **Music has its own tab in the launcher.** MODS > MUSIC holds your new songs and the per-superstar theme replacements
  that used to be on the TRONS tab.
- **Entrances and matches start smoothly.** The first second of an entrance or a match could run in slow motion
  before it reached full speed. The game tells the graphics driver to hold back any frame that is even slightly late
  until the next screen refresh, so a frame that misses by 1 ms waits a whole extra refresh, and at the start of a
  scene, where a few frames run late, the game ran at half speed for a moment. A late frame is now shown as soon as
  it's ready (whole frames, no tearing). In my tests the first half second of an entrance ran at 95% of full speed
  instead of 82-86%, and frames of 30-40 ms over a whole run went from 34-36 to 9. Also, the graphics the game
  remembers from your earlier runs are now all prepared before you play (some were left until first use before),
  which on my PC halved the longest pause as an entrance starts (80 to 37 ms) and shortened the match start's (49 to
  32 ms). The extra flag `--wwe2k14_late_frame_threshold=-1` (Settings -> Advanced) brings back the game's own frame
  timing.
- **ASPECT: AUTO now fills 16:10 and 4:3 screens too.** Such monitors used to get the game's 16:9 picture with bars
  above and below. Matches and entrances now show more above and below to fill the screen; the menus and the HUD stay
  a centred 16:9, as on ultrawide monitors. 16:9 stays the default.
- **Ultrawide: no more red patches on the superstars.** With ASPECT: AUTO on an ultrawide monitor, blood and marks
  could be painted in the wrong places on a superstar's skin and show up as red patches. The widening for the wider
  screen also caught the step where the game paints those marks onto the skin (an off-screen picture almost as wide as
  the screen) and squeezed it. That step is now left alone. Also on ultrawide, the mouse in the menus now clicks what
  it points at: the menus are a centred 16:9, but the mouse was mapped across the whole screen.
- **Gameplay is unchanged.**

## v0.2.12

Entrances are lighter on the graphics card: two steps the game needed on the Xbox 360 but a PC doesn't are now left out.

- **Entrances cost the graphics card less, same picture.** During entrances the game copies the finished scene (its
  colours and its depth) out into textures and then immediately draws those textures back over the very same picture.
  On the Xbox 360 the scene had to leave its fast video memory to be copied, so drawing it back was necessary; on a PC
  the picture never went anywhere, so the redraw changes nothing. The game now skips it when that's the case, and also
  skips a copy that repeats one it just made from an unchanged picture. In my tests the pictures came out identical
  pixel for pixel (and every copy the game makes byte for byte), and entrances took 7-10% less graphics card time at
  1440p (3-5% at 720p). Matches are unchanged. It's on for everyone with the NATIVE renderer (the default).
- **Gameplay is unchanged.**

## v0.2.11

The game's post effects (depth of field, haze, bloom) now run on a faster shader of my own, and there is a new
optional look for them.

- **Faster post effects, same picture.** The last step of every frame (the game's anti-aliasing, the background blur,
  the blue-grey haze on the far crowd and, in entrances, bloom and the star glare) was running as the game's own
  Xbox 360 shader, translated for the PC. I rewrote that step by hand to do the same maths. In my same-frame tests 92-95%
  of the pixels come out identical and nearly all the rest differ by one shade, and the step takes 38% (matches) to
  50% (entrances) less graphics card time at 1440p. It's on for everyone with the NATIVE renderer (the default).
- **New: Settings -> Graphics -> POST EFFECTS: ENHANCED.** A lens-like background blur instead of the game's soft
  one: the wrestlers stay sharp while the crowd and the stage fall properly out of focus, and lights in the
  background spread into round discs, like a real camera lens ("bokeh"). It follows the game's own focus, which
  changes during entrances. ORIGINAL (the default) keeps the game's look. ENHANCED costs about as much as the game's
  own shader did in entrances and a little more in matches (about 0.05 ms a frame on my RTX 4090 at 1440p).
  Not with upscaling yet: with DLSS, DLAA or FSR on, the game's own post effects run as before (the option is greyed
  out there).
- **Gameplay is unchanged.**

## v0.2.10

Two fixes from player reports: entrances that froze for good on 2-core PCs, and Superstar Threads outfits that came
out wrong in matches.

- **No more entrances freezing for good on 2-core PCs.** On a PC with few CPU threads (reported on an Intel Core i3
  with 2 cores / 4 threads), the game could stop about a second into an entrance and never recover; turning entrances
  off was the only way around it. The cause was the order in which the game hands a job to one of its helper threads:
  it wakes the helper first and only then marks the job "not done yet". On the Xbox 360 that is always in time; on a
  PC with few cores, Windows can let the helper run the whole job first, and the late mark then wipes out its "done"
  signal, so the game waits forever. The game now marks the job before waking the helper. In my tests with the game
  held to 4 CPU threads, the same match froze 3 times out of 6 before the fix and 0 times out of 7 after it.
- **Superstar Threads outfits look right in matches.** A saved Superstar Threads outfit could come out garbled, or
  still in its original colours, once the superstar was in a match, even though the editor showed it correctly. The
  game builds a saved outfit on the graphics card over several frames and then reads the finished picture back; a
  loading speed-up of mine (v0.2.4) skipped reading back anything redrawn more than 4 frames in a row, and a Threads
  outfit takes 5 or more, so its last, finished frame was the one skipped. The limit is now 32 frames: outfits are
  read back whole, and the speed-up still skips the copies the game redraws every frame (those run 130+ frames).
- **Gameplay is unchanged** otherwise.

## v0.2.9

Smooth entrances again on slower PCs: the game now prepares its graphics before you play.

- **No more freezes at the start of entrances.** Since v0.2.6, some players saw the game freeze for a few seconds as
  an entrance began (Brock Lesnar's was the worst: up to 4-5 seconds in my tests), or entrances that felt slow and
  jerky. The cause: v0.2.6 made the graphics faster by building each shader in several tailored versions, and the
  game had to build the ones it was missing the moment an entrance first needed them - dozens at once, each taking
  a noticeable moment on a slower PC or graphics card. Built in the middle of an entrance, they stalled it. v0.2.8
  already removed most of this; v0.2.9 removes the rest of the cause: the versions are now all built before you play.
- **New: "Preparing shaders" before the first Play.** When you press PLAY after updating (or after a graphics driver
  update, or changing the resolution), the launcher first builds every graphics pipeline the game knows about, using
  your whole CPU, with a progress bar. It's a one-time wait: on my PC about 10-20 seconds; a slower PC may take a
  minute or two. Your graphics driver keeps the result, so later sessions start straight away. SKIP is always there
  (the game then builds what it needs as you play, as before). Settings -> Game -> PREPARE SHADERS turns it off.
- **Less competition for the CPU while you play.** The background threads that prepare graphics now run at a lower
  priority than the game's own threads, so they no longer take CPU time from an entrance or a match on a 4-core PC.
- **Less repeated work at start-up over time.** Since v0.2.8 the game prepared two versions of many older remembered
  pipelines at every start, because it couldn't tell which one you use. Now, once you've used one, it remembers that
  exactly and drops the guess, so this extra work shrinks as you play.
- **Gameplay is unchanged:** replays play out identically, and pictures are the same (checked frame by frame).

**What to expect on your first launch after updating:** the "PREPARING SHADERS" window, then the game. The first
match may still build a few new pipelines (content you haven't played since updating); those are remembered too.

## v0.2.8

The red squares on wrestlers are fixed, and much less stutter on slower graphics (Intel laptops especially).

- **No more red squares on wrestlers' backs.** The long-reported red (or dark red) block on a wrestler's back, from the
  start of a match, is fixed. The game clears each wrestler's damage map at the start of a match partly with a tiny
  clear that the renderer dropped: the edge of that map kept old picture data, which the skin shading then showed as
  red. It happened on every graphics card, but was easiest to see on dark gear (The Undertaker's singlet).
- **Far less stutter on slower graphics.** The renderer remembers the graphics pipelines it prepared, so the next
  session can prepare them at start-up instead of mid-match. About half of a match's pipelines were remembered wrongly
  and prepared again in every session - on an integrated GPU that took up to two seconds each, in the middle of the
  action. They are now remembered exactly (what you have stored already still works), and several CPU threads prepare
  them at once instead of one. In my tests with an integrated GPU's preparation times, a match that froze for seconds
  now runs without a single hitch from the second session on. Advanced: `--gpu_native_pipeline_workers=N` sets the
  number of threads (0 = automatic).

## v0.2.7

Map your keyboard in the launcher, a fix for runaway Backspace, and the mouse in the menus.

- **Map your keys in the launcher.** Settings -> Advanced: the option is now called KEYBOARD CONTROLS, with a MAP KEYS
  button beside it. It opens a window with a controller picture: each control is joined to its keys; click a key to
  change it, right-click to remove it, "+" to add another, and hold Shift / Ctrl / Alt for a combination. Hovering a
  row lights that control up on the picture, and a key used twice is pointed out. Changes save at once into the same
  file as the in-game F4 overlay, and the game reads them when it starts. Keys follow your keyboard's own labels
  (French, German, ...).
- **Holding Backspace no longer runs away.** In the game's name fields, letting go of Backspace now stops the deleting
  straight away (before, it kept going for a second or two and could wipe the whole name). Holding Enter or Escape
  presses them once.
- **The mouse in the menus (first version).** Point at an item to highlight it, click to select it, roll the wheel to
  move or scroll, right-click to go back. It covers the menu lists and the whole road to a match: superstar select
  (portraits, tabs and the 1P / COM slots), the PLAY / MATCH RULES / SELECT ARENA screen (with its ENTRANCE and MATCH
  PACE settings), MATCH RULES (click a row or the arrows beside it to change a setting, LB / RB and the page marks to
  change pages) and SELECT ARENA (all three tabs, the wheel scrolls the long ones). Everywhere else, the button bar's
  A and B and a right click work, so you can always back out. The highlight jumps straight to what you point at, with
  the game's own sounds. The mouse is never used in a match. Turn it off with the extra flag
  `--wwe2k14_mouse_menus=false`.

## v0.2.6

A lighter renderer for weaker GPUs and less CPU work animating the wrestlers.

- **Graphics shaders about half as long.** The pixel shaders the renderer builds from the game's own are now about
  half as long on average (measured offline for an AMD integrated GPU), and the vertex shaders lose a large part of
  their emulation code too. Each shader is now tailored to what a draw actually uses (texture formats, how its colour
  is written) instead of checking everything at run time. On our test PC the GPU time per frame fell 6-12% and the
  memory traffic in a match by about a fifth; the bigger win should be on laptops and handhelds, where the GPU is the
  limit - not measured there yet.
- **Wrestler animation costs less CPU.** The game deforms the wrestlers' meshes on the CPU; that work now runs as
  native code, about 40% less time on that thread.
- **Fewer stalls when the game reads pictures back** (portraits, the match start): many copies now share one wait.
- **Gameplay is unchanged:** replays play out identically. Three of the shader shortcuts can change a pixel here and
  there by a hair (hardly ever visible); if anything looks wrong, Settings -> Advanced -> Extra flags
  `--gpu_native_ps_mul_mode=1 --gpu_native_ps_implicit_lod=false --gpu_native_fma=0` turns them off - please send a
  report if you need it.

## v0.2.5

One renderer for everyone, upscalers that keep its speed, far fewer first-time stutters, and fixes for the create
modes.

- **One renderer: NATIVE.** The RENDERER choice is gone from the launcher; everyone now runs NATIVE, the fastest one.
  If you picked ACCURATE or LIGHT at some point (maybe while troubleshooting an older version), you are moved to
  NATIVE automatically. For troubleshooting only, Settings -> Advanced -> Extra flags still takes
  `--wwe2k14_renderer=light` or `--wwe2k14_renderer=accurate` - if you need one of them, please send a report.
- **DLSS, DLAA and FSR now keep NATIVE's speed-up.** Until now, turning on any upscaler quietly switched NATIVE back to
  its slower path. Now they run on NATIVE's fast path, with the HUD kept out of DLSS and the wrestlers' motion vectors
  as before. We checked the pictures and that every frame stays on the fast path; how much faster it is with an
  upscaler we have not measured yet.
- **Far fewer first-time stutters.** The game prepares its graphics shaders the first time it meets each wrestler,
  arena or effect - the hitches and missing frames you could see the first time something new appeared, worst on
  laptops. Now:
  - The game ships with a list of the shaders it uses (276 so far: every wrestler's entrance, all arenas, matches and
    Create a Superstar). The list holds only their fingerprints, no game code: on the first launch the game rebuilds
    the shaders from your own game files (under a second) and prepares them in the background during the logos and
    menus.
  - NATIVE now remembers its own work between launches (it used to redo it every time, and some of its shaders were
    never saved at all).
  - On our desktop, a first run with nothing saved went from 292 frames with missing parts to none. Anything not in the
    list yet still hitches once and is remembered after that.
- **Fixed: Create a Title's export came out as garbled noise** (like Create a Superstar's and Create an Arena's
  pictures before v0.2.2).
- **Faster: Create a Superstar, Create an Arena and Create a Title.** The fix for their saved pictures made the
  processor wait for the graphics card on every frame the whole time you were in those modes. Now it waits only for
  the pictures they actually save. Some of you reported Create a Superstar running slowly: this should help; on our
  desktop it held 60 fps either way, so we could not measure the difference ourselves.

## v0.2.4

A processor (CPU) update: the game needs less CPU time per frame. That matters most where the processor is the limit
(handhelds, older and low-power laptops); on a fast desktop at 60 fps you will not see a difference, and laptops held
back by their graphics chip gain little from this one.

- **Faster: crowd scenes (NATIVE).** The game used to prepare each spectator as a separate drawing step, thousands of
  them in some entrance shots. Now it hands over each group of spectators once, and the whole group is drawn in one
  go. In the most crowd-heavy entrance shot we measured, the part of the processor that feeds the graphics card does
  about 20% less work per frame. Pictures are unchanged: we compared them pixel for pixel.
- **Faster: the game's own code.** The recompiled game code now keeps more of the Xbox 360 processor's state in the
  PC's registers instead of in memory. In our measurements the main game thread needs about 15% less CPU time, and
  the program is 13 MB smaller. The game runs exactly as before: we replayed a whole match and compared the game's
  state every frame.
- **Fixed: two background threads using a whole processor core each** while the monitor is off or asleep (and
  possibly on some unusual display setups). The window's screen-refresh timer kept looping instead of waiting. On a
  laptop that power goes back to the game and the graphics chip.

A big speed update for the NATIVE renderer, plus a fix for slow entrance starts:

- **Faster: NATIVE at 720p and 1440p.** The graphics card now does far less of the slow back-and-forth the Xbox 360's
  drawing steps needed. Copies of drawn pictures (shadows, reflections, depth) go straight where the game reads them,
  instead of through an in-between buffer and a second copy, and many tiny drawing steps no longer wait for each other.
  In our measurements on an RTX 4090 the graphics card needs about 10-15% less time per frame in a match and up to about
  20% less in some entrances, at 720p and at 1440p. Pictures are unchanged: we compared them pixel for pixel at 720p
  and 1440p, and every copy the game reads back byte for byte.
- **Fixed: entrances starting in slow motion for a few seconds** (since v0.2.2, on every renderer). v0.2.2's fix for
  garbled attires copied every picture back from the graphics card for a few seconds after a wrestler loads. It now
  copies back only the one-off pictures (the attires the game builds) and skips the ones the game redraws every frame,
  so an entrance's first seconds run at full speed again. A slow PC can still drop a few frames there while the
  attires are built.

## v0.2.2

Everything in the v0.2.1-native-s56-playtest build (NATIVE faster at 720p, 1440p and 4K; faster on graphics cards
without Resizable BAR), plus fixes for your reports on v0.2.1:

- **Fixed: importing a custom logo with a save that uses DLC** - the import's own game run did not get your DLC
  settings, so the game refused the save ("missing or damaged downloadable content"). Build previews had the same
  problem. If an import still stops before the main menu, the launcher now tells you to turn on your save's DLC packs
  (Settings -> GAME).
- **Fixed: a custom superstar's picture on the selection screen, and a custom arena's thumbnail, showing as noise** -
  the game reads these pictures back from the graphics card, and we had that copy-back off for speed. It is now on
  inside Create a Superstar and Create an Arena. Pictures saved before this build stay garbled: edit the superstar or
  arena and save it again (ACCEPT) to get a new one.
- **Fixed (we think): red patches on wrestlers' skin** (Intel laptops) - while a match loads, the game now waits for
  each drawing step to be ready instead of skipping it. Load times are unchanged on our PC; a very slow PC may stay
  about a second longer on the loading screen. Textures the game draws wider than the screen (a wrestler's attire)
  now always wait too, at any time. If you still see patches, please send a report: the log now shows where any
  skipped drawing went.
- **Fixed: typing on the PC keyboard into a custom superstar's name form** (it could swallow keys).
- **Fixed: wrestlers and managers drawn as coloured noise, or black with magenta streaks** (Bobby Heenan, Miss
  Elizabeth and Randy Savage in 30 Years of WrestleMania, custom superstars) - some attires are drawn on the graphics
  card and then read back by the game, and we had that copy-back off for speed. It is now on while a match loads and
  for a few seconds after a wrestler loads, and those drawings are never skipped. Match loads can take a little longer.
- **Fixed: Bobby Heenan red at ringside** in 30 Years of WrestleMania (right in his entrance, red once the match
  started) - our faster file decompressor raced the game while a menu built his look; in the menus the game now uses
  its own decompressor again (the faster one stays for match loads, where it saves the most time). This may also be
  what was left of the red patches on wrestlers picked in the menus - please tell us.
- **New: better problem reports.** Press **F11** in the game when you see something wrong: it marks the moment (a
  screenshot and what the game was doing). **Report a problem** now packs your last 3 games' logs (with which
  wrestlers, arena and match you played, the scenes you went through, and how your graphics card coped: shaders made
  and how long they took, video memory), small screenshots of each scene, your F11 marks, your graphics drivers and a
  note you can write - compressed, so it is small enough to post.

## v0.2.1-native-s56-playtest

A test build for playtesters (pre-release): v0.2.1 plus a round of speed work on the NATIVE renderer. Pictures are
unchanged (we compared them pixel for pixel at 720p, 1440p and 4K).

- **Faster: NATIVE at 720p** - on our test PC about 6% faster in Daniel Bryan's entrance, 13% in Brock Lesnar's and 18%
  in the match. The many small drawing steps the game does each frame now wait on each other only where they must.
- **Faster: NATIVE at 1440p and 4K** - about 10-14% in the match and 4-6% in entrances: the same speed-ups as 720p
  now work at higher resolutions too.
- **Faster on graphics cards without Resizable BAR**: the numbers each drawing step needs now sit in the card's own
  memory instead of being read across the PCIe bus, about 7% less graphics-card time (it costs a little more
  processor time; no change on integrated graphics).
- A little less processor time per frame in matches (about 3%).
- **Integrated graphics players** (Intel / AMD laptops, handhelds): please tell us whether it runs better for you -
  we measured on a desktop card.

## v0.2.1

Everything in the v0.2.0 playtest builds (more resolutions, NATIVE on cards without interlock, the AMD fixes), plus:

- **Fixed: red patches on wrestlers' skin and wrestlers drawn glowing white** (seen on Intel laptops). On a slow
  laptop the game's shaders take long to compile, and the drawing that builds the wrestlers' textures (skin, attire,
  damage) was skipped meanwhile and never redone. We made it happen on our PC by slowing the compiles down the same
  way, and with the fix the same match looks right. The cost: a few short pauses on the loading screen the first time
  (no pauses in play). **Intel laptop players: please tell us whether the red patches and the white wrestler are
  gone.**
- **Fixed: Quick Matches that never ended** (for example a six-man Hell in a Cell where nobody went for a pin). Quick
  Match now sets a match's rules the way the game's own menus do. We played every match type to its finish with all
  CPU wrestlers: all of them end.
- **New: type on your PC keyboard in the game's name fields** (Create a Story, championships, ...). Each key you type
  jumps the on-screen keyboard to that key and presses it, with the game's own red highlight. Shift, Backspace, Enter
  (done), Escape (cancel), Space and the arrow keys work too. While the on-screen keyboard is up, the keys you type
  don't also work as controller buttons (keyboard mode).

## v0.2.0-native-s54b-playtest

A test build for playtesters (pre-release), the s54 playtest plus two fixes from a ROG Ally tester:

- **Fixed: 360p, 480p and 540p (and 1080p) drew at 720p on AMD graphics** (ROG Ally, Legion Go, Radeon cards).
  AMD's driver can't do one kind of image copy those sizes used, so the game quietly fell back to 720p. They now
  use a different copy that works there. Your log says which one it uses ("depth twins by ...").
- **Fixed: a resolution picked in the game's GRAPHICS menu was undone by the launcher** when the game closed (360p -
  540p and 1080p only; 720p / 1440p / 4K were kept). Both now show and keep the same choice.
- The game's GRAPHICS menu now offers 360p - 540p and 1080p only without upscaling, like the launcher.

## v0.2.0-native-s54-playtest

A test build for playtesters (pre-release). Everything in v0.2.0, plus:

- **More resolutions: 360p, 480p, 540p, 720p, 1080p, 1440p and 4K.** Pick them in Settings -> Display -> RESOLUTION,
  in the first-run setup, or in the game's own GRAPHICS menu. 360p - 540p and 1080p are really drawn at that size by
  the NATIVE renderer, so the graphics card does less work (a softer picture), then scaled to your screen. They need
  NATIVE without an upscaler; with ACCURATE, LIGHT or DLSS / DLAA / FSR the choices are 720p, 1440p and 4K.
- **Integrated graphics now start at 540p** (NATIVE, frame rate 30). If your settings still had the old automatic
  720p on integrated graphics, they move to 540p once. You can change it back any time.
- **NATIVE now also runs on graphics cards without fragment shader interlock** (AMD cards on older drivers, older AMD
  graphics). It is the default there now instead of LIGHT, and settings that still had LIGHT from the old automatic
  choice move to NATIVE once. On our PC (forced onto that path) it draws exactly the same picture as NATIVE elsewhere
  and needs about 13% less graphics-card time than LIGHT in a match. **AMD players: please try it and tell us** -
  if the picture looks wrong, Settings -> Graphics -> RENDERER: LIGHT and send a report.
- Note for AMD: AMD's own Windows driver has had the feature NATIVE prefers since Adrenalin 24.12.1 (December 2024),
  so Radeon RX 5000 and newer on a current driver already used NATIVE.
- Fixed: when the game read your settings by itself (started without the launcher), the NATIVE renderer's settings
  were dropped.

## v0.2.0

- **A new renderer, NATIVE, now the default for everyone.** Instead of imitating the Xbox 360's graphics chip and its
  special EDRAM memory step by step, NATIVE draws each frame straight on your graphics card: a match frame no longer
  touches the emulated EDRAM at all. It was built to give laptops and integrated graphics a playable game. Playtesters
  on Intel Iris Xe report 60 fps. On our desktop it draws the same picture as before.
  - Your settings move to NATIVE once if they still had the old default (ACCURATE). LIGHT stays LIGHT. ACCURATE and
    LIGHT are still in Settings -> Graphics -> RENDERER as fallbacks.
  - NATIVE needs a graphics card with fragment shader interlock (most NVIDIA and Intel cards). Elsewhere (AMD on
    Windows) the game uses the LIGHT renderer instead, as before.
  - With DLSS or DLAA (NVIDIA RTX) NATIVE runs in an earlier, partly emulated mode.
  - Integrated graphics start at 720p and 30 fps by themselves (the first-run setup), and both are normal settings
    you can change.
- **Less work for the processor and the graphics card**, on top of the new renderer:
  - The renderer's command thread does about 9-14% less work in entrances and matches (draws that didn't change are
    recorded by a shorter path, and vertex data the game didn't touch is no longer checked every frame).
  - The game's copy passes are done straight from the renderer's own images, merged and batched. On our desktop the
    graphics card's time per frame fell by about 12-16% at 1440p.
  - A background clock thread that kept part of a CPU core busy now sleeps (7.6% of a core down to under 1%).
- **Start the game without the launcher window:**
  - Fixed: starting `wwe2k14.exe` directly (double-click, a shortcut) stopped with "--game_data_root was not
    provided". It now starts with your launcher settings (game files, save, mods, language, graphics); if the game
    files aren't set up yet, it tells you where to pick them.
  - Settings -> Game -> STARTING THE GAME: **QUICK START** starts the game as soon as the launcher opens (press any key
    within 3 seconds to stay in the launcher, or hold Shift while opening it). The launcher closes with the game.
  - **Make a desktop shortcut** (same place) puts a shortcut on your desktop that starts the game directly.
- **Fixed: Build previews** (Mods -> Trons) failed with the same "--game_data_root was not provided" error.
- **Keyboard binds are kept.** Keys you change in the keyboard mode's settings (F4) used to last only until you closed
  the game. Every change is now saved (in your save folder, as `keybinds.toml`) and comes back the next time.
- **Logo import: 256x256 or 128x128.** Mods -> Logos has a size choice: the game's own two canvas sizes.
- **A little less stutter right before entrances.** The game checks its free memory there, and every failed check
  used to be written to the log on its own (about 1,000 lines in one frame). Those lines are gone.
- The game's log now also names the save folder it uses.

## v0.1.10

- **For laptops and older graphics cards: a LIGHT renderer.** Settings -> Graphics -> RENDERER: ACCURATE is the exact
  Xbox 360 renderer (as before); LIGHT uses your graphics card's own render targets and blending, which should be much
  lighter on integrated graphics. In our checks it draws the same picture (on the same replayed match, under 0.001% of
  the pixels differ noticeably). The first-run setup picks LIGHT and 720p on integrated graphics. We have not been able
  to test it on integrated graphics ourselves yet: please tell us how it runs.
- **AMD graphics cards (Windows): no more black match frames.** AMD's Windows driver can't run the accurate renderer,
  and the game fell back to an older path that showed mostly black frames in matches. It now uses the LIGHT renderer's
  fixes there by itself. (Untested on a real AMD card so far: reports welcome.)
- **Uses far less CPU.** The game used to keep up to three CPU cores fully busy just waiting (for the graphics card,
  for the next frame). It now rests while it waits: about two cores less in a match, at the same frame rate. On a
  laptop that power and heat goes to the graphics instead. (Advanced: `--wwe2k14_low_power=false` brings the old
  behaviour back.)
- **FSR can't break a game any more.** If AMD FSR can't run on a graphics card, the game turns it off by itself with a
  message on screen and carries on (before, the picture could shake and the game hang at a loading screen), and the
  launcher shows why. FSR is no longer offered on integrated graphics, which it does not support.
- **FRAME RATE 30** (Settings -> Display), for PCs that can't hold 60: below 60 the game runs in slow motion, so this
  uses the game's own 30 fps mode instead (entrances and matches at a steady 30, at normal speed). The match timer
  counts at half speed in this mode.
- **A true freeze for photo mode and CineCam.** Freezing the scene now really stops it (wrestlers, crowd, effects)
  instead of slowing it down a lot, and on release everything carries on from the same moment. In photo mode the
  titantron and sound hold too; CineCam's freeze keeps them running. New for CineCam: freeze automatically at the start
  of every entrance, and F8 outside a match opens a CineCam setup panel.
- The game's log now says which graphics card it uses and which renderer path that card gets.

## v0.1.9

- **Fixed: the game crashing at start on PCs with Overwolf** (an access violation, error 0xC0000005, before the title
  screen). Overwolf's in-game overlay hooks into the game's graphics start-up and crashed there. The game now keeps
  Overwolf's overlay out by itself; OBS game capture works as before. Thanks to the player who reported it on GitHub
  with a problem report. (Advanced: `--wwe2k14_vulkan_disable_layers=` with nothing after it lets Overwolf back in.)
- **Launcher:** the update check understands four-number versions such as v0.1.9.1, so small fixes can be offered as
  updates too.

## v0.1.8

- **CineCam keyframed shots.** With CINECAM on (Settings -> Game), press F8 in a match: besides the free camera there
  is now a timeline along the bottom of the screen. Set the camera somewhere, press K, move the playhead, set it
  somewhere else, press K again, and CineCam makes a smooth move between them.
  - Five separate tracks, each with its own keys: Move, Aim, Roll, Lens and Focus, so a long dolly, a zoom and a focus
    pull can each have their own timing. The lens is shown as a focal length in mm (35 mm equivalent).
  - Moves ease in and out (per key: smooth, linear or hold, and how much it slows into the key); a constant-speed
    option gives an even dolly glide. Zooms and focus pulls change at an even-looking rate, without overshoot.
  - Targets: look at a wrestler (with the subject placed anywhere in the frame, e.g. on a third), orbit around them
    (a 270-degree orbit stays centred on them while they move), or keep the focus on them. A "pin" is a fixed point
    instead, e.g. the titantron.
  - Freeze scene nearly stops the game while you design the move; Play previews it (also at half or quarter speed);
    Take plays it from the start in step with the game, for recording. Drag keys in time, click one to edit it.
  - Keys: K key all tracks, Space play / pause, [ ] previous / next key, , and . one frame (Shift: one second),
    Backspace delete the selected key.
  - Shots are saved in Documents\WWE 2K14\CineCam\shots. A saved shot can be used for a re-shoot of a recorded match.
- **Re-shoots:** the first frame of every re-shoot clip used to show the game's own camera; clips now start on the
  shot's first frame.

## v0.1.7

- **30 Years of WrestleMania, any match.** Play -> 30 YEARS OF WRESTLEMANIA lists all 46 matches of the mode by era,
  with the show, date, venue, title, match type, arena, who is in it and the objectives (read from your own game
  files). PLAY MATCH starts the game and it goes to that match by itself after the title screen, the mode's own way:
  its videos, story card, objectives and the match. Locked matches work too. From a command line:
  `wwe2k14.exe --wwe2k14_wm30=N` (N from the list, 0-45).
- **AMD FSR 3 upscaling, on any graphics card.** Settings -> Graphics -> Upscaling (and the game's own GRAPHICS
  screen) now offer FSR NATIVE (anti-aliasing at your resolution), FSR QUALITY (1440p drawn, shown as 4K) and FSR
  PERFORMANCE (720p drawn, shown as 1440p), with the HUD kept sharp as with DLSS. AMD's runtime ships with the game.
- **Texture filtering.** Settings -> Graphics -> Texture filtering (and the game's own GRAPHICS screen): STANDARD (as
  before), 8X or 16X anisotropic filtering for sharper floors, mats and ramps seen at an angle. Changes at once.
- **Photo mode** (Settings -> Game -> Photo mode; off by default). In a match pick PHOTO MODE in the pause menu, press
  F10, or click and hold both sticks:
  the scene nearly stops, the camera is yours (left stick move, right stick look, triggers up / down, bumpers zoom;
  W/A/S/D, Q/E and the right mouse button on the keyboard), the HUD is hidden and depth of field is on (X on / off,
  D-pad up / down focus, left / right the sharp zone, Y automatic focus). A or Enter saves a PNG to
  Pictures\WWE 2K14. B or F10 again to leave.
- **Your own entrance music.** Mods -> pick a wrestler -> Assign music (MP3, M4A, WAV, FLAC, WMA or AAC). In normal
  play their theme is replaced by your track (replays keep the original). Needs USE MY VIDEOS on.
- **Discord status** (Settings -> Game; off by default): shows the match (the wrestlers, the match type, the time) or
  "In the menus" in your Discord status. Needs the Discord app running and an application id.
- **Ultrawide** (Settings -> Display -> Aspect: AUTO; off by default): on a 21:9 or 32:9 screen you see more of the
  arena at the sides; the HUD and menus stay a centred 16:9.
- **DLC wrestlers in Quick Match.** With your DLC on, the wrestler pickers (and Random) include the wrestlers of every
  pack that is switched on, named from your own DLC files. A match with a wrestler whose pack is off doesn't start
  (the launcher says which pack to switch on).

## v0.1.6

- **Your own DLC ("bring your own packs").** Put the DLC from your console in a folder called `dlc` next to your game
  files, or pick a folder in Settings -> Game -> Downloadable content. Both kinds work: the packages exactly as they
  sit on the console's drive (e.g. copied with FATXplorer from `Content\0000000000000000\545408B2\00000002\`), or packs
  you have extracted (one folder per pack). They are read in place: nothing is copied or changed.
  - Settings shows each pack by its own name, with its size and an ON / OFF switch; the Play page says how many are on.
  - The DLC wrestlers are under DOWNLOADED SUPERSTARS on the wrestler select screen, with their entrances and
    titantrons; the Accelerator unlocks the whole roster.
  - A save made with DLC on needs those packs: with one switched off, the game says the save can't be used. Switch
    the pack back on and everything is there again.
  - Replays remember which packs were on, and say so instead of playing when one is missing.
  - Damaged files, packs for other games and duplicates are listed with the reason and left out; they can't stop the
    game from starting.
- **NVIDIA DLSS / DLAA need no setting up:** Settings -> Graphics simply uses the NVIDIA files included with the game
  (a "Use other files..." button picks another folder), and a folder chosen earlier that no longer has the files
  falls back to the included ones.
- Fixed: a folder typed with a `\` at the end in Settings could garble the game's start-up options.

Known issues:
- DLC: tested with extracted packs and with packages made from them; a package straight off a console has not been
  tried yet. Please send a report (Report a problem lists your packs, never their files) if one doesn't show up.
- DLC wrestlers are not in Quick Match yet (use PLAY GAME and the game's own menus).

## v0.1.5-playtest

- **A new look for the launcher**, in the style of the game's own menus: the red page band with PLAY, SETTINGS, MODS
  and ABOUT, the game's own menu lettering (read from your game files), slanted buttons, and the logo.
- **Quick Match has every match type from the game's PLAY menu** (58), laid out like the game: one on one (Extreme
  Rules, Hell in a Cell, I Quit, Inferno, Iron Man, Ladder, Last Man Standing, Steel Cage, Submission, Table, TLC),
  two on two (tag, tornado and elimination tag in every variant, mixed tag), triple threat and fatal 4-way variants,
  6-man (battle royal, Elimination Chamber, Hell in a Cell, ladder, tag), handicap (incl. gauntlet) and backstage
  brawls. The wrestlers are grouped by team. The Royal Rumble still needs "My saved setups".
- **New settings:**
  - **Language**: English, Deutsch, Français, Español or Italiano (the five on the disc); Automatic follows Windows.
  - **Graphics card**: the game now uses your dedicated graphics card by itself (laptops used to start on the built-in
    one); you can also pick one by name.
  - **Display**: fullscreen or windowed.
  - **Frame rate** is now 60 / 120 / Uncapped (Uncapped = your monitor's refresh rate), in the launcher and in the
    game's Options -> GRAPHICS. 60 fps entrances are the default; the Xbox 360's 30 fps entrances are in "Original
    look".
- The first-run wizard lets you set language, graphics card, resolution and frame rate before your first game.
- **About** page with the project's link, the credits and the licences.
- Mods: the trons grid shows two columns at the default size, and the titles have a grid view too.
- **The launcher checks for updates**: when a newer full release is out on GitHub, an UPDATE button appears at the
  bottom of the red band; it shows what's new and opens the release page. Settings -> Game -> Check for updates turns
  it off.

Known issues:
- The graphics-card choice is new: if a laptop still starts on its built-in GPU, please send a report.
- Our own menu items in the game (QUIT TO DESKTOP, GRAPHICS) stay in English in every language.
- FSR (upscaling on non-NVIDIA cards) is still not offered.

## v0.1.4-playtest

- **GRAPHICS settings in Options.** A new GRAPHICS item sits after GAMEPLAY in the game's own Options menu. It is the
  same Upscaling, Frame rate and Resolution as in the launcher's Settings, changed from inside the game:
  - DLAA on / off and Classic / 60 everywhere take effect at once.
  - The DLSS modes, High refresh and the resolution take effect the next time you start the game (the game says so).
  - Choices are saved to the launcher's settings, so the launcher and the game always agree.
- **QUIT TO DESKTOP** at the bottom of the main menu (it asks first). Alt+F4 still works.
- **Starting the game without the launcher** now uses the Resolution, Frame rate and Upscaling you set in the launcher.

Known issues:
- The "some changes apply the next time you start the game" message has Yes / No buttons; either one just closes it.
- FSR (upscaling on non-NVIDIA cards) is still not offered.

## v0.1.3-playtest

- **Fixed: John Cena's title glitching around as he walks out** at 60 fps and higher frame rates. The swing in his
  hand now looks like the original 30 fps entrance, only smoother; the classic frame rate is unchanged.
- **Advanced (replays and slow-motion re-shoots above 60 fps):** the stage video screens no longer go black, and the
  titantron plays in step with the scene, so in a slow-motion re-shoot it plays slowed down too (custom MP4 trons
  as well).

## v0.1.2-playtest

- **Fixed: the rare crash a few seconds into starting the game** (in the sound start-up). "Try again" is no longer
  needed for it.
- **Quick Match without setting it up in the menus first:** Play Game -> Quick Match -> **Build a match**:
  - pick the match type, the wrestlers (type to search; Random per slot) and the arena, or **Random everything**;
  - match types: One on One, Triple Threat, Fatal 4-Way, Tag Team, 6-Pack Challenge, Elimination Chamber, Hell in a
    Cell;
  - you play wrestler 1 with controller 1, or tick **CPU vs CPU** to watch;
  - your saved setups are still there ("My saved setups"); the Royal Rumble still needs one.
- **Logos:** the import now checks every screen it passes and stops safely (the game closes without saving, the
  launcher says where) if anything looks unexpected. It also works on a save that has never used Create-a-Logo.
- **DLSS:** no smear from the previous shot right after a camera cut.

Known issues:
- John Cena's title can glitch around as he walks out when entrances run at 60 fps (Settings -> Frame rate -> classic
  avoids it). Being looked at.
- FSR (upscaling on non-NVIDIA cards) is still not offered.

## v0.1.1-playtest
- **Play from a disc image:** in the launcher, Settings -> **Disc image...** and pick an `.iso` of your own disc (a
  full image or a trimmed one). Nothing needs unpacking. A folder copy still works as before.
- The launcher's game-file check reads inside the disc image too, and says plainly when an image is incomplete or
  damaged ("copy it again").
- A title update file (`default.xexp`) next to your game files is ignored: the game plays the disc version.
- If the game can't start (game files not found, a damaged or incomplete disc image), it now shows its message and
  closes, instead of crashing. The launcher shows a short note instead of the crash dialog.

Known issues:
- Disc images were tested with images made from a copied disc; an image ripped straight from a disc drive hasn't been
  tried yet.
- Otherwise the same as v0.1.0 below.

## v0.1.0-playtest (first playtest build)

The first build for testers. What's in it:

- **The game** runs natively on Windows (Vulkan):
  - menus, Create-a-Wrestler, Create-a-Logo, exhibition matches with entrances, titantrons and music;
  - WrestleMania arenas, the Royal Rumble, Hell in a Cell, Elimination Chamber.
- **Looks and speed:**
  - 1440p at 60 fps by default; 720p and 4K too.
  - High-refresh matches (up to your monitor's rate).
  - Fast loads.
- **Upscaling:** DLAA and DLSS on NVIDIA RTX cards (NVIDIA's DLSS files included).
- **Nothing to install:** the Visual C++ runtime files are included.
- **The launcher:**
  - Play, plus Quick Match (save a match setup once, start it in one click).
  - Mods: your own trons, title reveals, and PNGs as real Create-a-Logo logos (save backed up first).
  - Settings with a check of your game files.
  - A first-run wizard and Report a problem.
- **Extras:** CineCam (F8, free camera); run-ins (F9, experimental).

Known issues:
- A rare audio crash right at start-up: Try again fixes it.
- FSR (upscaling on non-NVIDIA cards) is not in yet.
- Keyboard play is untested; use a controller.

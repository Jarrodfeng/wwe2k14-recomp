# WWE 2K14 native recomp: everything since 17 November 2026

Three weeks, twelve releases (v0.4.0 to v0.5.2.1) and the v0.5.3 work still to ship. By the numbers, on `main` since 2026-11-17:
**8,105 commits, 707 merged lanes, about 1,300 written investigations of the game's code, 623 files of address-level claims**
(each one a fact about a function or field of the original Xbox 360 game, with the evidence that settles it).

The short version: the game stopped being emulated through the Xbox 360's graphics command stream and is now drawn by my own renderer,
straight from the game's own data, worked out from its own code. Then I mapped the game's whole rendering system so any question about it
answers in seconds, and spent the last days turning that map into removals, a GPU crowd, memory fixes and a long list of creation-suite
limits lifted.

---

## v0.5.3 (in progress, not released yet)

### The crowd moved to the graphics card
- **GPU skinning.** The crowd is posed by a compute shader (`rdr_crowd_pose.comp`) once per (detail level, fan type, palette), not once per
  fan, and the fans' draws and the far stands' flat cards read the posed vertices straight from the GPU buffer: no copy back. The skin rule
  is the game's own, read from its four CPU skin loops: the last weight is 1 minus the others, a 255 bone slot drops its term, nothing is
  renormalised. Checked offline on a recorded crowd: 10 of 13 pictures byte-identical, 3 one shade off in 1-2 pixels.
- **GPU sorting with indirect draws.** A second compute pass (`rdr_crowd_cull.comp`) buckets every fan by the game's own bit tests on each
  member's 8-byte flag / group words (body of group g when `!(fl & 0xC0000000) && gr == g`; card when the type's gate word is set and
  `!(fl & 0xA0000000)`), keeps the game's member order with a prefix sum per chunk, and writes `VkDrawIndexedIndirectCommand`s. The game's
  own stateful cull still runs; only my per-fan list building is gone. CROWD DENSITY (70 % on phones) became a stateless per-fan rank in the
  shader, which also removed a rare pop the old position tracker had.
- **A whole hidden CPU crowd animation removed.** The player build was still running the game's four CPU skin loops every frame into
  buffers nothing drew: their gate was only ever fed by the old command-stream binder. Found by a new lint (`gate_reach_lint.py`) that
  fails when a build reads a gate none of its own code can open.
- **The crowd record grew a version 3** that carries the game's own words per type (sections 42-44), with member rows built once per crowd
  build and re-keyed when the game rewrites a fan's yaw mid-scene (a face request in entrances and story scenes re-aims every fan whose
  flag word has neither top bit).
- Checked in game: two runs on RAW, full density and 70 %, through both entrances, the match and the finish.

### A general compute path for my renderer
- `ComputeOp`: tracked storage and indirect buffers with automatic barriers, indexed indirect draws, storage images, and compute programs
  deduplicated by their SPIR-V. The arena light cubes and the stage-screen video conversion moved onto it and their two older compute
  paths were deleted.
- **Stage-screen videos convert YUV to RGBA on the GPU,** byte-identical to the CPU reference (`rplay --yuv-selftest`).

### Phones without BC textures stop wasting memory
- Many Mali and older Adreno phones cannot sample the game's BC1/BC2/BC3 textures and were unpacking every one to RGBA8: 4x the memory and
  bandwidth. Now each 4x4 block is transcoded to **ASTC 4x4** on the GPU (`rdr_bc_astc.comp`) as it loads: 8 bits per texel instead of 32.
  The encoder is mine, from the Khronos ASTC layout: single-partition repacks for colour blocks, exact two-partition forms for BC1's
  see-through cut-outs (874 partition seeds checked), a two-plane form where colour and alpha vary together. Checked against Mesa's ASTC
  decoder on 259,836 blocks: byte-identical GPU vs CPU, every block class within the BC decode's own bar.

### Per-frame work removed (the "removals only" pass)
- Shader constants resolved by a **fixed integer field id per variant** instead of by name every frame: about 6,000 string compares a frame.
- The arena lookup and show masks once per record instead of six times.
- The entrance light-map page re-composes and uploads **only the pool and spot boxes that changed** (rect uploads), not 1 MB a frame.
- A dead untile + DXT encode at the attire, belt and prop recolour read-backs (my renderer draws those from the files).
- A 360 render state (HiZ control bit 3) no longer recorded or replayed: nothing read it.
- The camera moves out of every per-draw constant block into one block per view (frame, card bake, shadow lights, mirrored characters),
  the first step toward replaying unchanged static draws (in build).

### Memory and freezes (an HD 520 player report and a Defend the Streak crash, fixed thoroughly)
- **Long sessions no longer run out of memory.** A released front-end model now frees all its data and its slot is reused, shadow and
  arena-set caches drop the id on release, and a seat whose body changes under the same address retires the old one.
- **The periodic ~150 ms hitch:** the game's ranged free-memory probe made dozens of allocations while holding the game's memory locks; it
  now answers from the physical heap's page table.
- **The seat EV file** is checked against an input stamp before its pac is read, and prepared on my own thread at boot.
- **Disc-image starts:** the picture index caches an .iso game folder (keyed on the image's size and time) instead of rebuilding 12 pacs
  every start, about 10 s of one core.
- **Freeze reports name the wait:** the swap thread's slow-frame lines say what it waited on (frame barrier, GPU fences, my present hooks).
- Measured on my own phone with the test build: 285 s of a match at 60.0 fps average, 0 hitches, my renderer thread at 26 % of one core.

### Fixes
- **Victory freeze frame: the wall screens kept looping the game's own picture.** My "is a movie on" test was a 90-frame age proxy; the game
  reads the titan record's state (`sub_8276A928`: playing, seeking, pausing or paused). Now it reads the same state. Report to merged fix
  in 9 minutes, checked in game in about 25.
- **Invisible template attires** (from the v0.5.2.1 hotfix): my renderer now follows the game's own record of how it built each body.

### Creation suite
- **256x256 logo limits lifted in Create a Championship and Create an Arena** (Create a Superstar was v0.5.2). Each editor keeps the
  console's own fixed logo store byte for byte; logos past it live in a side store saved as a sidecar, one shared core with a per-editor
  layout. Hook points re-derived from the game's code by independent reviewers, who also caught a save rebuild that erased the plan and a
  sidecar-sharing flaw.
- **The Universe logo pickers (three of them) and the Superstar Threads crowd signs reach all 100 logo slots.**
- **REMOVE or DELETE for imported superstars,** on the PC launcher, the phone launcher and the importer: DELETE also recycles the
  superstar's own files, checked by real path (junctions and links cannot reach outside the mods folder), shared files kept.

### Android
- **"Virus detected" on vivo / OPPO / realme phones** (Avast `Android:Evo-gen`, 6 of 65 VirusTotal engines since v0.5.0; 0.4.8 is clean):
  the trigger was the permission set (internet + install-other-apps + all-files access). All-files access is gone: the data lives in the
  app's own folder, published to the system file picker as **WWE 2K14** by a `DocumentsProvider`, with a one-time verified copy from the
  old Downloads folder (a disc image stays where it is, read through Android's file grant) and a first-launch popup that explains it.
- **Mali black screen on drivers r38-r44** (hotfix): the dynamic-state workaround Arm recommends for erratum 3809538, on every Mali.

---

## v0.5.2.1 (5 Dec): the hotfix
Template attires invisible in matches (my renderer now follows the game's own body-build record); the Mali black screen on older drivers.

## v0.5.2 (4 Dec)
- **Any number of 256x256 logos on a created superstar,** mixed with 128x128. The limit was the save format: the superstar's 189,564-byte logo
  store is a union of 10 small or 2 big pictures, saved 4 times in every `.cas` package. The block stays as the console writes it; the rest
  goes to a side store keyed by the block's content hash.
- **Your own music in the Jukebox** (a CUSTOM MUSIC tab).
- **The stuck victory with your own music:** a system music call left a message the game's sound engine never cleared, and the victory waits
  on the sound engine. My code answers that call itself.
- **Macho Man's fringe really swings:** every frame draws the game's own cloth simulation.
- **Create an Arena Edit Parts dropped a logo** — a bug in the original game (a second thread redrew the part while the editor changed it),
  fixed on purpose.
- Mali black screen (Arm erratum 3809538), faster tron previews (half the stage movies were decoded to the end for nothing).

## v0.5.1 (4 Dec)
- **Royal Rumble entrants without the hitch:** the model loads when the game picks the next entrant, 11+ seconds before the walk-out.
- **Entrances start on a loaded arena:** all first-time renderer work (pipelines, pictures, wrestlers, crowd) happens behind the loading
  screen; no frame in the first two seconds of Bryan's entrance over 37 ms.
- Cloth in entrances, Create an Arena's logo overlay, 10-bit custom titantrons on phones.

## v0.5.0 (4 Dec)
- **The whole menu system by mouse and by touch,** built from the game's own menu code: the pointer moves the game's own selection.
- **The 512 MB memory limit is gone:** heaps grow on demand, the 189 MB model-data block lives in ordinary memory, the GPU pool went from
  260 MB to 480 MB, models take any number of meshes, mod files over the loader's 11 MB buffer load.
- **100 logo slots** instead of 20, and no stretch limit.
- **267 imported superstars in the game at once** (the game's 165 unused character numbers on top of 102), pages of 41 past that, and saves
  keeping title holders, teams and rivals seated.
- **Up to 10 attires per imported superstar,** each with its own entrance attire.
- Alphabetical order on every roster screen, a new MODS page.
- **A bug in the game's own memory allocator fixed** (a heap packed to its last cell treated an empty block as fitting any size).

## v0.4.6 – v0.4.8 (28-29 Nov)
- **Blood at its real size:** the game stores the splat model at a tenth of its size and enlarges it at load; my loader skipped that step.
- **Camera flashes back in the crowd** (my flash shader drew them upside down), drier skin (the game's coarser sweat precision), The Rock's
  menu smoke, and a long list found by comparing my renderer against the game's code line by line with new tools.
- PERMANENT BLOOD (a mod), the mouse in the creation suite, a COMPILING SHADERS screen on phones.

## v0.4.5 (26 Nov)
- **RAMP CAMERA:** the game's own match camera turned around to look down the ramp, controls following it.
- **No jump at camera cuts:** the camera and its world now come from the same moment.
- Elimination Chamber pods visible through the glass; Create a Championship working as in the game.

## v0.4.3 – v0.4.4 (24-26 Nov)
- **No black screen at the start of entrances:** the loading screen waits for my renderer, 0.9 s of black down to 0.1 s.
- The 30 Years flash strobe, bouncing captions, white faces (Hulk Hogan), the OMG ring break, title belt lettering, bigger imported models,
  "Preparing shaders" growing from 15 entries to 341.

## v0.4.2 (24 Nov)
- **Imported superstars in a library** at about half the size, theoretically unlimited, with pages on DOWNLOADED SUPERSTARS.
- Letter jump on the select screen, custom titantron slots, a fix of the original game's victory scene erasing earlier blood.

## v0.4.1 (21 Nov)
- **1440p and 4K finally add detail** (the 3D picture is made at your size), ultrawide fill, entrances starting much sooner, the first
  sweep of every game mode on the new renderer (36 routes).
- **Phones stopped spinning one core at 100 %** (a bug in my pinned SDL's Android event wait).

## v0.4.0 (19 Nov): the game is drawn by my own renderer
The biggest change the project has had. Until then every frame went through the Xbox 360's graphics command stream: the game wrote out
its command list for the 360's GPU and my renderer read it back. In v0.4.0 the game no longer writes graphics commands at all; my renderer
builds every frame from the game's own data: every wrestler, the arenas, the crowd, entrance videos, lights and shadows, particles, cages,
the menus, the HUD and the post effects, each worked out from the game's code and checked against its picture.
- **About twice as fast on a weak laptop** (Surface Pro 6, Intel UHD 620, Bryan's entrance at 720p): 60 fps held with v-sync where v0.3.3
  managed 48; 96-106 fps uncapped against 49-57; on about 3 W less power.
- **Half the CPU work:** per frame from about 109 ms of CPU time over 5.6 cores to 51 ms over 3.1 cores.
- **On a fast PC the limit is gone:** 245-262 fps at 720p and 239-256 at 4K on a 4090.

---

## Under the hood (the tooling that made the pace possible)
- **The RENDER100 map:** every unit of the game's rendering code gathered by tools into fact sheets, read deep by model readers, verified
  by code-checked readings and blind sealed exams, so a probe answers "where does the game decide X" from the library in seconds.
- **`q`:** one query tool for the game's code and mine (`q decomp`, `q branches`, `q baseoff`, `q fact`, `q ours callers`, `q read`).
- **Lanes, not lines:** a probe settles a question from the game's code and lands its own fix with one tool call; an independent reviewer
  re-derives the hook points from the listings and fixes what it finds; the main session merges. Today: about 30 lanes merged, the reviews
  catching a real bug in most of them.
- **Rule: the game's code is the reference.** Every removal, cache and CPU-to-GPU move follows the rule as the game's code states it, never a
  capture or the old command stream.
- **Next:** a build-speed session (Session 115) to split the one-giant-unit build so proofs stop waiting on a single core.

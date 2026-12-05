// Session 98: the Superstar Importer's core - builds ONE mod DLC pack ("pack 6") holding every imported character, from the
// player's own game files + DLC packs + the community character pacs he imports (CLAUDE.md rule 1: built on his device,
// never committed or shipped; mods are additive: everything goes under <mods>\superstars\, nothing is written anywhere
// else). Portable C++ (PC + Android), runs inside the viewer process. Implementation: importer_core.cpp; formats:
// docs\formats\catalog_dlc.md, chetc_roster_record.md, roster_images.md, string_pac.md; the game side: src\superstars.h.
//
// <mods>\superstars\
//   pack.json          our manifest (LoadPack / BuildPack): the characters as the UI set them up
//   renders\<slot>_A.png, _B.png, _C.png   the UI's portraits (SSFA / SSFB / SSFC), kept for the next build and LoadPack
//   sources\           community pacs copied in by ExtractSource (the zip members)
//   pack6\             the built pack (info\catalog.dlc + arcs, pac\..., movies\titantron\...): what the game mounts
//   superstars.txt     what the game reads at boot (pack id, the packs it was built on, slot -> music id)
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "../launcher/disc_image.h"  // launcher::GameFiles
#include "attire_card.h"  // S112 ATTCORE: AttireList (attire_set.h) + the attire rules (at file scope: library_attires.h is a unity include)
#include "slot_retire.h"  // S105 IMP: importer::slots::NeverUsedFirst / MergeRetired

namespace importer {

// A community character pac (or one inside a zip), as found.
struct SourceInfo {
  bool ok = false;
  std::string err;          // why not usable (ok = false)
  int claimed_id = -1;      // the character id its EMD names claim (Mr Kennedy: 102, a Triple H replacement)
  int attires = 0;          // attires with an in-ring model (EMD 000<id><a>2)
  int bip_bones = 0;        // distinct "Bip..." bone names in attire 0's body model (0 = motions will not drive it)
  std::vector<std::string> warnings;
  std::string entry_name;      // InspectSources: the member's path inside the zip ("" for a plain pac)
  std::string suggested_name;  // from the file name, cleaned ("Mr_Kennedy_09.pac" -> "Mr Kennedy")
};
SourceInfo InspectSource(const std::string& pac_or_zip_path);  // a pac, or the FIRST character pac inside a zip
// Every character pac inside a zip (nested folders too; char_mods.h's zip limits and path checks), or the one pac. Members
// that are not character pacs come back with ok = false and the reason.
std::vector<SourceInfo> InspectSources(const std::string& zip_or_pac_path);
// Copies one member of a zip (entry_name from InspectSources; "" or a plain pac path = the file itself) into
// <mods>\superstars\sources\ and returns that copy's path (use it as Superstar.source_pac); "" + err on failure.
std::string ExtractSource(const std::string& zip_path, const std::string& entry_name, const std::string& mods_dir,
                          std::string* err = nullptr);

struct Superstar {
  // S110 SEAT-A: his library key (8 upper-case hex digits = the folder <mods>\superstars\library\<KEY>\). "" = not in the library yet
  // (SavePack / BuildPack assign one, once, and never give it out again). A keyless entry whose slot a stored card holds is that card.
  std::string key;
  int slot = -1;               // the character id he gets: his resident SEAT (397..499, from FreeSlots); -1 = no seat (a card past the seats)
  std::string name, short_name;  // UTF-8; written as text 60000 + slot (name), 62000 + slot (short), 64000 + slot (long = name)
  int base_id = 100;           // the wrestler he is built on: roster record (moveset, ratings, class), default The Rock
  int entrance_from = -1;      // whose entrance / music / tron he uses; -1 = the base's
  // S110 TRONSLOT (docs\research\s110\TRONSLOT.md part 4): whose tron he plays. tron_slot (a custom slot number, tron_slots_core.h band) wins,
  // else tron_from (a wrestler: his PRO row's own movie word, not his id), else (both 0) his entrance wrestler's tron.
  int tron_from = 0;           // a wrestler id whose tron he uses; 0 (any value <= 0, e.g. -1 as entrance_from) = his entrance wrestler's (the default)
  int tron_slot = 0;           // a custom tron number (823-843, 845-899, 910-949); 0 (any value <= 0) = none
  int movie = 0;               // the movie word BuildPack wrote (PRO +578 / +594); filled by BuildPack (PatchChEtc); not saved
  int src_bank = -1;          // S110 BANKID: his entrance wrestler's bank WORD (PRO +580), filled by BuildPack (PatchChEtc); not saved
  bool copy_ratings = true;    // true = the base's 14 ratings; false = every rating 75 (an average default)
  std::string source_pac;      // the community pac (a .pac file; ExtractSource for zip members)
  // S112 ATTCORE: his attires (attire_set.h; the card and his file: library_attires.h). Empty = his one ring attire (source_pac), as before. Else row 0
  // is source_pac (its ring is source_pac whatever row 0 says) with its entrance pac, rows 1.. the added attires; the game offers at most 10.
  AttireList attires;
  std::vector<uint8_t> render_rgba[3];  // SSFA, SSFB, SSFC as the UI made them (RGBA8); empty = copy the base's renders
  int render_w[3] = {0, 0, 0}, render_h[3] = {0, 0, 0};
};
// S110 SEAT-A: NOT a cap on the library any more (it holds any number of cards); kept for the launchers that still print it. The number of
// seats a library can fill is SeatCount below.
inline constexpr int kMaxStars = 103;
// S112 GAPSEATS review: the seats a library can fill (slots::SeatTotal, slots::ChooseSeats). On the game files (`game_root`: the folder or disc image
// the build reads) it is the build's own count (397..499 and the gap ids FreeSlots offers, the bank trim); without them the last built frame's seat
// lines; without either 102, the estimate (the gap seats are counted once the game files are read). Cards past the seats are stored unseated.
// SeatCountNow counts at once (it reads the game's pacs: seconds); SeatCount is for a screen: it answers at once from the last count for the same
// inputs (the frame / 102 while one runs) and counts in the background when the inputs change or `recount` is set.
slots::SeatTotal SeatCountNow(const std::string& mods_dir, const std::string& game_root, const std::string& dlc_dir, const std::string& dlc_off = "");
slots::SeatTotal SeatCount(const std::string& mods_dir, const std::string& game_root, const std::string& dlc_dir, const std::string& dlc_off = "",
                           bool recount = false);
// S112 LAUNCHOPT review: how many of SeatCount's background counts have landed (any inputs). A screen asks SeatCount again when this
// number moves (one atomic read a frame) instead of on a clock.
uint64_t SeatCountsLanded();
// S110 SEAT-C: where the old pack's conversion to the library stands, read from disk (no state of our own): Pending = an old pack (pack.json /
// pack6\) is still in place, the next build converts it (it wins over a library already there: an interrupted conversion continues); Kept =
// converted, the old pack is kept in legacy.old\ until the first build after the game said "in N" on the library (migrate::RemoveHolds).
enum class Migration { None, Pending, Kept };
Migration MigrationState(const std::string& mods_dir);

struct PackState {
  std::vector<Superstar> stars;
  // S105 IMP: slots an import held once and no longer holds (pack.json "retired"): a save may still hold his old row there, so a
  // new import is given a never-used slot first (src\importer\slot_retire.h). Kept by SavePack / BuildPack; read by LoadPack.
  std::vector<int> retired;
  bool enabled = true;       // kept in pack.json for the UI only: the game's one switch is the launcher's USE MY SUPERSTARS
  // S110 SEAT-A review: library folders LoadPack left out (a card that cannot be read, says another key, or a folder copied by hand), one sentence
  // each; nothing in them is changed or deleted. CheckBeforePlay says the first one when there is nothing to build.
  std::vector<std::string> problems;
  bool needs_build = false;  // S110 SEAT-A: DERIVED by LoadPack (a seated card is not instantiated for the current frame, or there is no frame); SavePack ignores it
};

// Reads <mods>\superstars\pack.json (+ the portraits in renders\). A missing manifest = an empty state, true. needs_build is
// also set when there are characters but no built pack.
bool LoadPack(const std::string& mods_dir, PackState& out, std::string& err);
// S105 IMP: the retired slots on disk now (pack.json), for a UI that just saved; empty when there is no manifest.
std::vector<int> RetiredSlots(const std::string& mods_dir);
// S105 IMP review M1: the slots of the last BUILT pack (superstars.txt); only a slot in this list is retired when it is removed.
std::vector<int> BuiltPackSlots(const std::string& mods_dir);
// Writes pack.json + renders\ WITHOUT building (the list as the UI has it: REMOVE, an edit not built yet).
// S110 SEAT-C review: st.stars[i].key is FILLED here with the library key each entry has after the write (a new character gets his key, once).
// A character with no seat is found again only by that key (a keyless entry is matched to a stored card by its seat alone), so the caller's
// list always carries it: the next save of the same list keeps his folder instead of deleting it and making a new one.
bool SavePack(const std::string& mods_dir, PackState& st, std::string& err);
// S110 SEAT-C review: the UI's draft into the list. index in range = that entry is replaced and KEEPS its library key (the draft is a copy that
// may be older than the key: an entry added, then saved again from the same draft, would otherwise lose it and SavePack would replace his
// folder); else the draft is appended as a new character (no key). Returns the entry's index.
inline int PutInList(PackState& st, int index, Superstar s) {
  if (index >= 0 && index < int(st.stars.size())) {
    s.key = st.stars[size_t(index)].key;
    st.stars[size_t(index)] = std::move(s);
    return index;
  }
  s.key.clear();
  st.stars.push_back(std::move(s));
  return int(st.stars.size()) - 1;
}
// S112 SUPERDELETE (star_delete.h: the one rule of REMOVE and DELETE, docs\research\s112\SUPERDELETE.md). `recycle` moves one file (UTF-8 path) where
// a mistake can be undone: the Recycle Bin on the PC; on the phone it deletes the file for good (S112 DELETEREAL, DeleteForGood). true = done.
using RecycleFn = std::function<bool(const std::string& path, std::string& err)>;
struct RemoveResult {
  bool removed = false;           // he left the list (SavePack wrote it)
  std::string err;                // why not (removed false), or what failed after he left it (a file DELETE could not move)
  std::vector<std::string> gone;  // DELETE: the files moved
};
// REMOVE (delete_files false): LoadPack, his entry out (by his key; with none, by his seat), SavePack: the launchers' code before S112. DELETE: the
// same under build.lock (refused while a build holds it), then his own files (OwnSourceFiles' rule) to `recycle`.
RemoveResult RemoveSuperstar(const std::string& mods_dir, const std::string& key, int slot, bool delete_files, const RecycleFn& recycle);
// The importer window's two steps around its own REMOVE. OwnSourceFiles: entry `who` of `st`'s own files: under <mods>\superstars\sources\, named by
// him and by no other entry; false + why while a build holds build.lock or a library folder is a problem. RecycleOwnFiles, after the list is
// written: each to `recycle` under build.lock (a file outside sources\ refused); "" or why.
bool OwnSourceFiles(const std::string& mods_dir, const PackState& st, size_t who, std::vector<std::string>& files, std::string& why);
std::string RecycleOwnFiles(const std::string& mods_dir, const std::vector<std::string>& files, const RecycleFn& recycle, std::vector<std::string>* gone);
// The phone's recycle (S112 DELETEREAL: the launcher's DELETE and the viewer's Plat().recycle): the file deleted for good (a folder or a missing
// file refused).
RecycleFn DeleteForGood();
inline int g_delete_plant = 0;  // test only (tools\importer\star_delete_cases.h): 1 = another entry's file not kept, 2 = no sources\ check, 3 = DeleteForGood moves instead
// The DLC the game gets, as everywhere below (Session 101): dlc_dir = the player's DLC folder, "" when USE MY DLC is off; dlc_off = the
// launcher's switched-off pack ids ("3,5"). The same view the launchers give the game (--wwe2k14_dlc_dir / --wwe2k14_dlc_off).
//
// "" when the built pack fits that DLC (or nothing is built yet); else why the game would leave it out (src\importer\pack_fit.h
// Problem: a pack it was built on is not offered, another top roster pack, a different copy of it), as the middle of a sentence.
std::string PackProblem(const std::string& mods_dir, const std::string& dlc_dir, const std::string& dlc_off = "");
// PackProblem() is not empty.
bool PackOutOfDate(const std::string& mods_dir, const std::string& dlc_dir, const std::string& dlc_off = "");

// Session 101 (lane 199): what a launcher must do before PLAY with USE MY SUPERSTARS on.
struct PlayCheck {
  int stars = 0;          // characters in pack.json
  bool build = false;     // build now: the list changed / never built / the pack no longer fits the DLC (`why` says which)
  std::string why;        // one sentence for the player ("" = nothing to do)
};
PlayCheck CheckBeforePlay(const std::string& mods_dir, const std::string& dlc_dir, const std::string& dlc_off = "");
// The game's own verdict at its last boot (<mods>\superstars\game_status.txt, written by src\dlc.h): "" when it took the pack in (or
// never said), else one sentence for the player.
std::string LastGameProblem(const std::string& mods_dir);

// S110 LIBSIZE-2 (test support, tools\importer\bind_cases.h): the game's own pacs an import's EVZ / GMEV / PCE6 / MOVN / base renders are aliased to, newest DLC pack first then the
// disc, each as plain bytes on request (an XCTD pac unpacked). `sd` = the SD menu pacs (DLC_SD / menuSD) instead of the HD ones. Nothing in a build uses it.
struct HostPac {
  std::string label;                                     // "pack 4 pac\evt\Entrance_dlc04.pac" / "disc pac\evt\Entrance00.pac"
  std::function<bool(std::vector<uint8_t>&)> read;
};
std::vector<HostPac> HostGamePacs(const std::string& mods_dir, const launcher::GameFiles& game, const std::string& dlc_dir, const std::string& dlc_off, bool sd);
// The DLC pack whose files hold character `id`'s model (-1 = a disc character): the importer's FxSources puts that pack's own effects first.
int HostPackOfChar(const std::string& mods_dir, const launcher::GameFiles& game, const std::string& dlc_dir, const std::string& dlc_off, int id);
// S110 LIBSIZE-2 review (the check a build runs before his source can go; test support, tools\importer\library_cases.h): "" when the character file `file`
// holds the source pac `source_pac` whole (`own` = the source is a character file itself), else what differs.
std::string FileHoldsSource(const std::string& source_pac, bool own, const std::string& file);

// Writes <mods>\superstars\pack6\ (the whole pack, rebuilt from scratch into pack6.building, then swapped in), pack.json,
// renders\ and superstars.txt; needs_build is written false. Built on the packs the game gets (dlc_dir / dlc_off above; none = the
// disc's own files; else the highest roster pack, folder or Xbox 360 package). A character whose slot is no longer free (a pack
// added since) or used twice is moved to a free slot (logged; pack.json follows). progress(0..1, what) is called along the way. Up
// to 103 characters (slots 397..499); each gets a type-1 catalog entry.
bool BuildPack(const std::string& mods_dir, const launcher::GameFiles& game, const std::string& dlc_dir, const PackState& st,
               std::function<void(float, const char*)> progress, std::string& err, const std::string& dlc_off = "");
// 397..499 minus kReservedSlots and the ids any pack in the DLC folder uses (catalog entries' characters, chNNN_dlcPP pacs; switched
// off or not), then (S112 GAPSEATS) the game's unused gap ids (gap_seats.h) that this player's files do not use, ascending; none without the
// game files. Our own pack's slots are NOT removed (the UI knows its own characters; a rebuild reuses them).
std::vector<int> FreeSlots(const launcher::GameFiles& game, const std::string& dlc_dir);

// For tests / the UI's log: what the last BuildPack did, one line per step.
const std::vector<std::string>& LastBuildLog();
// Session 101 (review S5b): the last successful BuildPack's slot moves, one sentence each for the player ("X moved from slot A to B
// (saves that used him may show someone else)."); empty = none.
std::vector<std::string> LastBuildMoves();

constexpr int kFirstSlot = 397, kLastSlot = 499;
// Session 101: ids in 397..499 a real 2K14 pack uses, never given out (whether or not this player has the pack): 399 = pack 4's
// "SuperStar Pack" bundle entry (catalog char id; docs\systems\dlc.md item 0, Jarrod's four packs).
constexpr int kReservedSlots[] = {399};
// The wrestlers a character may be based on / take his entrance from (roster ids; BuildPack refuses others): for the pickers.
constexpr int kMinBase = 100, kMaxBase = kFirstSlot - 1;

}  // namespace importer

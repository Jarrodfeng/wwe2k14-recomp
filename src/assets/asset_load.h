// Session 96 (asset runtime loader): wrestlers and arenas from the player's own game files -> assets::Model.
// Wrestler: pac\ch\chNNN.pac = EPAC -> one PACH per attire (p0, p1, ...). In a PACH: entry 0 = the body JBOY, further JBOY
// pieces (26, 27, 10000.., 20002, 21000..), texture directories 10 / 12 / 13-16. Arena: pac\bg\bgNN.pac = one PACH
// (p0): keys 0-399 stage JBOY models, 400 / 401 / 402 texture directories.
// Not thread-safe: the last opened pac is cached so that loading every attire of a wrestler unpacks the file once.
#pragma once

#include <algorithm>
#include "ring_low_keys.h"   // S103 RLB2: kRingLowKeys
#include "load_plants.h"   // S103 RL: load_detail::PropsSet100Plant (the rig's planted twin)
#include <chrono>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <cstring>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "arena_lm.h"   // S103 B3: the arena's LightMapParam (c184) from the game's own table
#include "arena_props_table.h"   // S111 ARENAFIX: which arena props the game places and the steps' colour (load_detail::ArenaPropsPlan)
#include "arena_levels.h"   // S111 ARENALEVELS: the stage / crowd textures' level counts (the 50010 table, the record byte 24 names)
#include "arena_mip_bias.h"   // S111 LMBIAS: the stage slot parts' diffuse mip bias (the 50010 table's MipmapBiasData rows)
#include "prop_levels.h"   // S111 PROPLEVELS: the prop builders' level counts (the PACH's entry-100 table over entry 10, entry 20 at 3)
#include "chcommon_levels.h"   // S111 CHCOMMONCUBE: chCommon's entries 20 / 21 at the common load's 4
#include "stage_levels.h"   // S111 STAGELEVELS: a bgEtc stage structure's texture set (keys 0 and 10) and its level counts
#include "asset_model.h"
#include "car_arena.h"   // S103 CAR: Create-an-Arena venues (ids 200-249): the merged part pac
#include "crowd_motion.h"
#include "dds.h"
#include "../diag_log.h"   // S115 DIAGLOG: EvtLine's tool fallback
#include "belt_twin.h"   // S111 TEXDIRORDER: a title belt's twin by table 103 (BeltTwin)
#include "tex_dir_order.h"   // S111 TEXDIRORDER: the game's texture directory order per reader (AddTexDirs)
#include "entrance_light.h"
#include "jboy.h"
#include "model_create_scale.h"   // S111 MATLIVE: the game's model-create scale (the blood splat model, LoadBloodEntry)
#include "piece_keys.h"   // S103 W2B / ENT
#include "pac.h"
#include "pac_path_answer.h"   // S111 PACANSWER: the game's own pac-list answer for /BOBJ/ /SOBJ/ /SPMT/ (PropPachAnswered)
#include "xctd_ranged.h"   // S105 SKB3: the disc evtobj.pac read by blocks (load_detail::EvtRanged)
#include "stage_key.h"
#include "stage_media.h"
#include "stage_pools.h"
#include "stage_tree.h"

// S115 ASSETLOAD (docs\research\s115\ASSETLOAD.md): the loader in two files. This header holds the types and every function's declaration; asset_load_impl.h
// holds the bodies, and src\assets\asset_load.cpp (the only file that includes it) compiles them ONCE per program, so an edit of a body recompiles that one unit.
// S115 ASSETONE (docs\research\s115\ASSETONE.md): one form for every build: every program whose units include this header lists asset_load.cpp (the game target
// in CMakeLists.txt, the rig family through tools\scene\rig_objs.ps1's callers and tools\fview\session_deps.txt, the viewer, each tool build on its own line).

namespace assets {

// ---- the types and constants (the bodies and their callers use them) ----
namespace load_detail {
struct Cache {
  std::string rel;
  pac::Pac pac;
};
// Session 98 (wrestler fix 3): the texture directories every wrestler shares (pac\ch\chCommon.pac: `noise2`, the gear shader's tiled
// detail texture g_mNoiseTilePrm, lives there and in no ch pac [C: texlist of ch161 / chCommon]). Read once, decoded; a wrestler's
// own directories come first, these are the fallback. Empty until LoadWrestler has run once with the game files (a custom pac loaded
// first gets them from the next load on).
// S111 CHCOMMONCUBE: each directory keeps its PACH entry id, the key of the game's count for it (chcommon_levels.h AddDir).
struct CommonTexDir {
  uint32_t key = 0;
  Bytes dir;
};
// Session 98 (DLC): a DLC pack's evtobj_dlcPP.pac (small: 37 KB - 2.7 MB), kept apart from OpenCached's one slot so a DLC prop never
// evicts the disc's 160 MB evtobj.pac. Read once per file; nullptr when the file is missing or unreadable.
// S105 SKB3 (docs\research\s105\SKB3.md): the disc evtobj.pac read BY BLOCKS, the way the game's own read job does (the whole 181 MB unpack cost ~1.1 s on the one loader thread and delayed the entrant's props): the XCTD block index (ranged
// reads, ~21 ms), the EPAC directory (block 0), and one slice per asked PACH (its own bytes, decoded from the 2-4 blocks that hold it). `rows` = every directory id row's (byte start, byte size) sorted by start: a PACH's ordinal (our
// pac::Pac::pachs index) is the rank of its start [C 529 / 529]. Not ok (any read / decode surprise, or a pac that is not XCTD) = the caller takes the whole-file path (OpenDlcProps), as before this lane.
struct EvtRanged {
  bool tried = false, ok = false;
  launcher::GameFiles::RangeReader rr;
  wwe2k14::xctd_ranged::Index ix;
  Bytes header;                                   // the EPAC directory: the first 0x4000 unpacked bytes
  std::vector<std::pair<size_t, size_t>> rows;
  std::map<int, pac::Pac> slices;                 // ordinal -> a Pac whose bytes are that PACH alone (pachs[0]; every offset relative to it)
  int slice_decodes = 0;
  double index_ms = 0;
  // S105 SKB3 fix round: the first failure's reason (a later ask returns it, never the generic one), the ordinals whose slice failed (later asks go straight to the whole open: no re-decode), and which GameFiles / root opened this
  // (a different one re-opens: the reader holds that GameFiles' file / image).
  std::string why;
  std::set<int> slice_failed;
  const void* files_id = nullptr;
  std::string root;
};
struct DlcPropState {
  EvtRanged evt;   // S105 SKB3
  std::map<std::string, pac::Pac> cache;
  std::map<std::string, std::string> failed;
  bool releasable = false;   // S103 BLF: set by the live game's loader only (live_assets.cpp): the viewer never sets it, so ReleaseEvtobj never frees under the viewer
  int releases = 0;
};
// S111 GMBORROW (docs\research\s111\GMBORROW.md) [C]: the texture set the game hands a gm bank's models. sub_827C9190 (the first step of the plain set-up sub_827CB1C0) gives the controller the stage holder's
// set [[0x837631C4]] when settings byte G+41 is set (match types 39 / 40, the Elimination Chamber), else the stage's own list [[0x83763544]+14452]; a GMGB (FR) bank takes SetModelDataForFR's own path.
// In a chamber match the holder's set is bgEtc PACH 6's (the CHAI structure). The stage lists hold no name of GMGA/0021 (its one name chemb04 is in bgEtc PACH 6, gm.pac's own entry 6 and evtobj only), so
// without G+41 ours borrows nothing and the name misses as in the game (ours binds white at the diffuse slot, front_end.cpp BindMaterial, where the game keeps the last draw's texture: docs\formats\guest_model_vertex.md "S105 C2L").
inline constexpr bool GmBorrowsHolderSet(bool fr, bool holder_tex) { return !fr && holder_tex; }
}  // namespace load_detail
inline constexpr uint32_t kBloodTexLevels = 3;
namespace load_detail {
struct FileCache {
  std::string key;
  pac::Pac pac;
};
// Session 97: the crowd's pose. The game CPU-skins every crowd body each frame, one pose per person type, from a
// 17-node skeleton (entry 20200; sub_8250BAF0 / sub_82509CB8, out\runtime\s97\crowd_pose.md). The motions are in the
// player's own pac\m2.pac (src\assets\crowd_motion.h, out\runtime\s97\m2_motion.md): per person type one key set for each
// crowd act 14001-14011. CrowdPose(): game = pose each type with act CrowdAct() at CrowdFrame() (-1 = frame (7 * type) mod
// the motion's length, so the types differ); stored = leave the bodies in their stored T-pose (also the fallback when
// m2.pac or a type's entry is missing).
enum class CrowdPoseMode { kGame, kStored };
}  // namespace load_detail
// S103 WMB (docs\research\s103\WMB.md, Jarrod 2026-11-19 07:4x "grab from other arenas"): texture names an arena's own pac lacks, where the game binds nothing and draws a stale
// slot (a 360 engine artefact, 360_HABITS), are borrowed from the donor arena's directory 400. Admit a name ONLY when its bytes are identical in every bg pac that ships it:
// beam_moya01 = DXT5 256x256, one SHA-1 over the DDS bytes in all 44 pacs (bg00-09, 11-14, 16, 17, 21, 22, 29-35, 37-55; hashed 2026-11-19, tools: scratch wmb_hash.py).
// Never per-arena data (fade_lightmap00 has 9 variants) and never a name that differs between pacs (stand_ground0, truss_01).
struct BorrowName {
  const char* name;
  int donor_arena;
};
// More names, each one SHA-1 over the DDS bytes in EVERY bg pac that ships it (hashed 2026-11-19, dir 400): ji_chair 48 pacs, lightmap00 45, msg_score1 11, slope_panel 3 (donor = a pac holding that hash).
// Not admitted: stand_ground0 / truss_01 (3 variants each), fade_lightmap00 (9, per-arena data), specular / sv_obj02 / sv_obj05 / wm27_titan1_ref (in no bg pac).
inline constexpr BorrowName kBorrowTextures[] = {{"beam_moya01", 0}, {"ji_chair", 0}, {"lightmap00", 0}, {"msg_score1", 4}, {"slope_panel", 43}};

// ---- the functions (each one's comment is at its definition in asset_load_impl.h) ----
namespace load_detail {
std::recursive_mutex& LoadMutex();
Cache& TheCache();
const pac::Pac* OpenCached(launcher::GameFiles& files, const std::string& rel, std::string& err);
std::string WrestlerRel(int id);
std::string ArenaRel(int id);
std::string BaseName(const std::string& rel);
double NowMs();
bool IsJboy(const Bytes& b);
int ParseId(const std::string& name, const char* prefix, size_t digits);
}  // namespace load_detail
std::vector<int> ListWrestlerIds(launcher::GameFiles& files);
std::vector<int> ListArenaIds(launcher::GameFiles& files);
namespace load_detail {
int CountAttires(const pac::Pac& p);
int EntranceModelIndex(const pac::Pac& p, int game_attire);
int ModelKeyIn(const pac::Pac& p, int viewer_attire);
int OrdinalOfModelKeyIn(const pac::Pac& p, int key);
}  // namespace load_detail
int ModelKey(launcher::GameFiles& files, int id, int viewer_attire);
int EntranceAttire(launcher::GameFiles& files, int id, int game_attire);
int EntranceAttireFile(const std::string& path_u8, int game_attire);
int AttireCountAt(launcher::GameFiles& files, const std::string& rel);
int AttireCount(launcher::GameFiles& files, int id);
int OrdinalOfModelKeyAt(launcher::GameFiles& files, const std::string& rel, int key);
int OrdinalOfModelKey(launcher::GameFiles& files, int id, int key);
bool LoadWrestlerPac(const pac::Pac* p, const std::string& label, const std::string& pacname, int attire, Model& m, std::string& err, bool prop_slots = false, bool character = true, uint32_t char_levels = level_tag::kStockTexLevels);
namespace load_detail {
std::vector<CommonTexDir>& CommonTexDirs();
void AddTexDirs(TexSet& tex, const Bytes& buf, const pac::Pach& hh, bool character = true, uint32_t char_levels = level_tag::kStockTexLevels);
std::string& CommonTexError();
void LoadCommonTexDirs(launcher::GameFiles& files);
void AddCommonTexDirs(TexSet& tex);
}  // namespace load_detail
bool LoadWrestlerAt(launcher::GameFiles& files, const std::string& rel, int id, int attire, Model& m, std::string& err, uint32_t char_levels = level_tag::kStockTexLevels);
bool LoadWrestler(launcher::GameFiles& files, int id, int attire, Model& m, std::string& err);
namespace load_detail {
std::function<void(const std::string&)>& EvtLogHook();
void EvtLine(const std::string& s);
DlcPropState& DlcProps();
const pac::Pac* OpenDlcProps(launcher::GameFiles& files, const std::string& rel, std::string& err);
std::vector<std::pair<size_t, size_t>> EvtDirRows(const Bytes& b);
EvtRanged* OpenEvtRanged(launcher::GameFiles& files, std::string& err);
const pac::Pac* OpenEvtSlice(launcher::GameFiles& files, int ordinal, std::string& err);
bool ReleaseEvtobj(bool* busy = nullptr);
const pac::Pac* OpenPropFile(launcher::GameFiles& files, int pach, std::string& err);
}  // namespace load_detail
bool LoadProp(launcher::GameFiles& files, int pach, Model& m, std::string& err);
bool LoadPropEntry(launcher::GameFiles& files, int pach, uint32_t k, Model& m, std::string& err);
namespace load_detail {
const pac::Pac* OpenM2(launcher::GameFiles& files, std::string& err);
}  // namespace load_detail
bool LoadM2Weapon(launcher::GameFiles& files, int id, Model& m, std::string& err, uint32_t tex_first = 10, uint32_t model_entry = 0, int belt_sub = -1);
namespace load_detail {
const pac::Pac* OpenProps(launcher::GameFiles& files);
}  // namespace load_detail
bool LoadStageEntry(launcher::GameFiles& files, int pach, uint32_t k, Model& m, std::string& err);
namespace load_detail {
const pac::Pac* OpenGm(launcher::GameFiles& files);
size_t GmBankOffset(const Bytes& b, int arena, bool& fr);
}  // namespace load_detail
bool LoadGmEntry(launcher::GameFiles& files, int arena, uint32_t key, bool holder_tex, Model& m, std::string& err);
bool LoadBloodEntry(launcher::GameFiles& files, int arena, uint32_t tex_index, Model& m, std::string& err);
int PropPachIn(const pac::Pac* p, uint32_t prop_id);
int PropDirIn(const pac::Pac* p, uint32_t prop_id, bool bobj_only = false, bool require_entry0 = true, bool sobj_only = false);
int PropPachInPacks(launcher::GameFiles& files, uint32_t prop_id, const char* section);
int PropPach(launcher::GameFiles& files, uint32_t prop_id);
bool PropDirStartIn(const Bytes& b, uint32_t prop_id, const char* section, size_t& at_out);
bool PropDirStart(const Bytes& b, uint32_t prop_id, bool bobj_only, bool sobj_only, size_t& at_out);
int PropPachInFile(launcher::GameFiles& files, int pack, uint32_t prop_id, const char* section);
int PropPachAnswered(launcher::GameFiles& files, uint32_t prop_id, pac_path_answer::Section s);
int PropPachEvt(launcher::GameFiles& files, uint32_t prop_id, int* other = nullptr, bool recoloured = false);
int PropMaskPachEvt(launcher::GameFiles& files, uint32_t prop_id);
bool LoadPropMask(launcher::GameFiles& files, int ordinal, Texture& out, std::string& err);
bool PropWorn(launcher::GameFiles& files, int pach);
int BeltTwin(launcher::GameFiles& files, const belt_twin::Table& t103, int pach, int side);
namespace load_detail {
FileCache& TheFileCache();
const pac::Pac* OpenFileCached(const std::string& path_u8, std::string& err);
}  // namespace load_detail
int AttireCountFile(const std::string& path_u8);
bool LoadWrestlerFile(const std::string& path_u8, int label_id, int attire, Model& m, std::string& err);
namespace load_detail {
Matrix RotYFile(float a);
Matrix TransFile(float x, float y, float z);
void PlaceRing(const std::map<uint32_t, std::pair<size_t, size_t>>& ring, Model& m);
int& M2Opens();
bool& M2IsOpen();
void M2ForgetForTest();
const std::vector<uint8_t>& ArenaRecordLeaf(launcher::GameFiles& files);
arena_props::Plan ArenaPropsPlan(launcher::GameFiles& files, int arena);
Matrix FromGameRows(const float (&r)[12]);
void SwapRedBlueBC3(Texture& t);
size_t AddProp(launcher::GameFiles& files, uint32_t key, const std::vector<Matrix>& mats, const char* label, Model& m, bool swap_rb = false, const std::vector<std::vector<Matrix>>* per_mesh = nullptr);
void PlaceDeskMeshes(Model& m, size_t added, bool top);
CrowdPoseMode& CrowdPose();
int& CrowdAct();
int& CrowdFrame();
void PoseCrowdBody(const std::vector<Bone>& nodes, const std::vector<Matrix>& local, Model& m, size_t first_mesh);
void AddCrowd(const pac::Pach& h, const Bytes& buf, TexSet& tex, const std::vector<std::array<size_t, 3>>& chairs, Model& m, launcher::GameFiles* files = nullptr);
}  // namespace load_detail
void SlotRecordToken(const std::string& t, Model::SlotRecord& r);
int PropsLightSet(const std::map<int, LightSet>& all_sets);
const arena_lm::Table* ArenaLmTable(launcher::GameFiles& files);
bool LoadArena(launcher::GameFiles& files, int id, Model& m, std::string& err);
bool LoadCustomArena(launcher::GameFiles& files, int id, const car::Sel& sel, Model& m, std::string& err);

}  // namespace assets

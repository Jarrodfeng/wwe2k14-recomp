// wwe2k14 - the first scene-level pass: the crowd (Session 50 step 3; docs\native\SCENE_MAP.md sections 5 and 7).
//
// The crowd block draw sub_82518340 (db audience_draw_block; listing 0x82518340) records, for each of its 3 groups, the
// group's mesh (op 14 SetStreamSource at 0x8251844C, op 12 SetIndices at 0x8251845C) and then, per member that passes
// its flag and group tests, the member's world matrix as VS constants c76-c78 (op 21, bl 0x82BB27D8 at 0x82518554, r4
// = 76, r5 = the matrix at r1+128, r6 = 3) and one indexed draw of the whole mesh (op 15, bl 0x82BB10C0 at 0x82518574).
// With wwe2k14_scene_crowd 1 the game's code runs as it is, but of each group's members only the first is recorded:
// the others' matrices (what their op-21 records would have carried) go to the command processor's queue
// (CommandProcessor::SceneCrowdPush), which draws them itself at the first member's draw; one closing op-21 record of
// the last member's matrix leaves the library's constant shadow as the original records leave it. 2 = verify: every
// member recorded as always, the matrices queued too; the command processor checks them against the draws.
// Our hooks only change which of the game's records reach the command list; nothing the game computes changes.
// Off (the default): one cvar read per call of the three recorders, then the recorder as before.
//
// Session 87 (wwe2k14_scene_crowd_cards, with wwe2k14_scene_crowd): the crowd's flat cards take the same way. The card
// loop sub_82512F70 (one call per block, from sub_825185B0; listing 0x82512F70) records per visible member the matrix
// as c76-c78 (op 21, bl 0x82BB27D8 at 0x825130AC, r4 = 76, r5 = r1+112, r6 = 3) and one 4-index strip (op 15, bl
// 0x82BB10C0 at 0x825130C4); its frame is 224 bytes (stwu r1,-224 at 0x82512F78), the record scratch r1+80. Run 067
// (coverage trace of 0x82BB10C0's callers): ~14,000 of 20,000 recorded draws in Brock's and Bryan's entrances come
// from 0x825130C8, ~1,400 a frame - most of the entrances' draws. A run is one call (one block).
#pragma once

#include <bit>
#include <rex/system/xmemory.h>  // PhysicalHostOffset (Session 90: never a literal 0x1000)
#include <cstdint>
#include <cstring>
#include <vector>

#include <rex/cvar.h>
#include <rex/graphics/command_processor.h>
#include <rex/hook.h>

#include "half2_hooks.h"  // wwe2k14::half2::Cp(), Load32
#include "cost_counters.h"  // S101 lane 83
#include "renderer_adapter/upd_lean.h"  // S102 U2
#include "scene_live/crowd_skip.h"  // S101 lane 50: P2b / P2c, the game's crowd work dropped while ours draws (switches default off)
#include "scene_live/crowd_hooks.h"  // S101 lane27: the crowd contributor's observation (read only), also hooks sub_82509CB8 / sub_82519508
#include "scene_live/plane_glue.h"  // lane 139: the plane shadow chain's constants (read only)
#include "scene_live/circle_glue.h"  // lane 136: the circle blob shadows' constants (read only), seen by the same game-wide op-21 recorder

REXCVAR_DECLARE(int32_t, wwe2k14_scene_crowd);
REXCVAR_DECLARE(bool, wwe2k14_scene_crowd_cards);

namespace wwe2k14::scene_crowd {

inline constexpr uint32_t kOp21Return = 0x82518558;   // after bl 0x82BB27D8 at 0x82518554 (listing)
inline constexpr uint32_t kOp15Return = 0x82518578;   // after bl 0x82BB10C0 at 0x82518574 (listing; probe run 040)
inline constexpr uint32_t kGroupReturn = 0x82518450;  // after bl 0x82BB0F30 (the group's op 14) at 0x8251844C
inline constexpr uint32_t kFrameSize = 368;           // stwu r1,-368 at 0x82518348
inline constexpr uint32_t kScratch = 192;             // the record scratch: addi r3,r1,192 (0x82518530)
inline constexpr uint32_t kMatrix = 128;              // the member matrix: addi r5,r1,128 (0x82518524)
// The card loop sub_82512F70 (Session 87; listing 0x82512F70).
inline constexpr uint32_t kCardOp21Return = 0x825130B0;  // after bl 0x82BB27D8 at 0x825130AC
inline constexpr uint32_t kCardOp15Return = 0x825130C8;  // after bl 0x82BB10C0 at 0x825130C4 (trace run 067)
inline constexpr uint32_t kCardFrameSize = 224;          // stwu r1,-224 at 0x82512F78
inline constexpr uint32_t kCardScratch = 80;             // addi r3,r1,80 (0x82513088)
inline constexpr uint32_t kCardMatrix = 112;
inline constexpr uint32_t kFloorFrameSize = 480;           // stwu r1,-480 at 0x8276EAAC (sub_8276EAA0)
inline constexpr uint32_t kFloorScratch = 272;             // addi r3,r1,272 before the op-21 at 0x8276ED38
inline constexpr uint32_t kFloorMatrix = 112;              // addi r5,r1,112 before the op-21 at 0x8276ED38             // addi r5,r1,112 (0x8251307C)

struct Run {
  int mode = 0;
  // The site of the open run: the block draw's or the card loop's return addresses and frame offsets.
  uint32_t op15_return = kOp15Return;
  uint32_t scratch = kScratch;
  uint32_t matrix = kMatrix;
  bool first_valid = false;  // the first member's constants recorded
  bool open = false;         // ... and its draw: the others are queued from here on
  bool cur_valid = false;
  uint32_t first[12] = {};
  uint32_t cur[12] = {};
  std::vector<uint32_t> others;
};
inline thread_local Run t_run;

inline void ReadMatrix(const uint8_t* base, uint32_t address, uint32_t out[12]) {
  for (uint32_t i = 0; i < 12; ++i) out[i] = wwe2k14::half2::Load32(base, address + 4 * i);
}

inline void Store32(uint8_t* base, uint32_t address, uint32_t value) {
  const uint32_t be = std::byteswap(value);
  std::memcpy(base + address + ::rex::memory::detail::PhysicalHostOffset(address), &be, 4);
}

// The run ends (the next group's op 14, or the block's end): the closing record (mode 1) and the queue entry.
// frame_r1 = audience_draw_block's stack frame (r1 inside it).
inline void Flush(PPCContext& ctx, uint8_t* base, uint32_t frame_r1);
inline void ReplayOp21(PPCContext& ctx, uint8_t* base, uint32_t matrix_offset);   // S102 UQ1 review F1 (defined below, after the recorder declarations)

}  // namespace wwe2k14::scene_crowd

REX_EXTERN(__imp__sub_82BB27D8);
REX_EXTERN(__imp__sub_82BB10C0);
REX_EXTERN(__imp__sub_82BB0F30);
REX_EXTERN(__imp__sub_82518340);
REX_EXTERN(__imp__sub_82512F70);

// Review F1: a member / card whose op 21 was skipped is KEPT by the cut after all (the gate latched or tiling came on between the two calls): record its op 21 now, from the matrix still on the loop's stack
// (r1 here is the loop function's own frame: the op-15 recorder is called from inside it; r3 is the scratch record the op-15 call passes; r4 = 76, r6 = 3 are the only calls ever skipped).
inline void wwe2k14::scene_crowd::ReplayOp21(PPCContext& ctx, uint8_t* base, uint32_t matrix_offset) {
  PPCContext saved = ctx;
  ctx.r4.u64 = 76;
  ctx.r5.u64 = saved.r1.u32 + matrix_offset;
  ctx.r6.u64 = 3;
  __imp__sub_82BB27D8(ctx, base);
  ctx = saved;
}

inline void wwe2k14::scene_crowd::Flush(PPCContext& ctx, uint8_t* base, uint32_t frame_r1) {
  Run& r = t_run;
  if (r.open && r.first_valid) {
    const uint32_t count = uint32_t(r.others.size() / 12);
    if (count && r.mode == 1) {
      // The last member's matrix where its record read it, and its op-21 record (the library's shadow c76-c78 then
      // ends as the original records leave it); called inside the block's frame, as the block calls it.
      const uint32_t* last = r.others.data() + 12 * size_t(count - 1);
      for (uint32_t i = 0; i < 12; ++i) Store32(base, frame_r1 + r.matrix + 4 * i, last[i]);
      PPCContext saved = ctx;
      ctx.r1.u64 = frame_r1;
      ctx.r3.u64 = frame_r1 + r.scratch;
      ctx.r4.u64 = 76;
      ctx.r5.u64 = frame_r1 + r.matrix;
      ctx.r6.u64 = 3;
      __imp__sub_82BB27D8(ctx, base);
      ctx = saved;
    }
    // (Review: a run without other members draws nothing more - not pushed; its first could match a later draw.)
    if (rex::graphics::CommandProcessor* cp = wwe2k14::half2::Cp(); cp && count) {
      cp->SceneCrowdPush(r.first, r.others.data(), count, r.mode == 2);
    }
  }
  r.mode = 0;
  r.first_valid = r.open = r.cur_valid = false;
  r.others.clear();
}

// hooks: scene_crowd.hooks.cpp
// S102 UQ1 / UQ2: after a loop that skipped its last op 21, ONE op 21 with that member's world (the constant shadow then ends the loop as the game's own would), as Flush does for the runs.
inline void RecordTailOp21(PPCContext& ctx, uint8_t* base, uint32_t frame_r1, uint32_t scratch, uint32_t matrix, const uint32_t w[12]) {
  for (uint32_t i = 0; i < 12; ++i) wwe2k14::scene_crowd::Store32(base, frame_r1 + matrix + 4 * i, w[i]);
  PPCContext saved = ctx;
  ctx.r1.u64 = frame_r1;
  ctx.r3.u64 = frame_r1 + scratch;
  ctx.r4.u64 = 76;
  ctx.r5.u64 = frame_r1 + matrix;
  ctx.r6.u64 = 3;
  __imp__sub_82BB27D8(ctx, base);
  ctx = saved;
}



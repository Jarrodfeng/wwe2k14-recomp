// wwe2k14 - Session 100, strip-360 E3 (STRIP360_PLAN.md part 2): the game's vertex-buffer unlock reports the buffer's bytes to the new
// renderer's reader (src\host_write.h): the game's own "the CPU finished writing this buffer", like the texture unlock flush (0x82CA6BE0).
//
// Found by watch run 6989: three shadow-pass vertex streams rewritten in place during WM30's match load (memory reuse; census 6976 / 6987:
// the only geometry changes no report announced) were written by the vertex packer sub_82BD4BE0 (pack_float3_to_10_11_11 sub_82C14BC0
// and its siblings) inside sub_82BD7790, which creates the buffer (sub_82CACD88), locks it (sub_82CADF68), fills it and unlocks it with
// sub_82CACE50: r3 = the buffer object; it tail-calls the generic resource flush sub_82CACA40 with the data address (listing). The object
// (sub_82CACD88's stores, listing 0x82CACE0C-0x82CACE40): +24 = the data's CPU virtual address | 3, +28 = the byte size in bits 6-29
// (& 0x03FFFFFC) with flag bits around it. 18 call sites in 15 functions call this unlock.
#pragma once

#include "feed_seen.h"   // S111 FEEDLOC: the location param of the guest-read helpers below (empty outside coverage)
#include <cstdint>

#include <rex/hook.h>
#include <rex/ppc/context.h>
#include <rex/system/xmemory.h>

#include "host_write.h"
#include "scene_live/buffer_unlock_log.h"   // S103 CW-2b: the unlock ring the guest model reader asks (a read whose buffers were unlocked since is re-read)

REX_EXTERN(__imp__sub_82CACE50);
REX_EXTERN(__imp__sub_82CACF10);

namespace wwe2k14::vb_unlock_report {

inline uint32_t Ld32(uint8_t* base, uint32_t at WWE_FEED_LOC_PARAM) {
  WWE_FEED_NOTE(at, 4);
  const uint8_t* q = rex::memory::GuestPtr(base, at);
  return (uint32_t(q[0]) << 24) | (uint32_t(q[1]) << 16) | (uint32_t(q[2]) << 8) | uint32_t(q[3]);
}

}  // namespace wwe2k14::vb_unlock_report

// hooks: vb_unlock_report.hooks.cpp

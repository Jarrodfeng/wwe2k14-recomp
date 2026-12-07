// wwe2k14 - S102 U1: the hook that runs our present work after the game releases its update thread (docs\renderer\SWAP_TAIL.md).
// S115 HOOKWAIT: the stream-free present latches and this hook finishes (frame_tick.h StreamFreePresentCore / FinishStreamTail; --wwe2k14_record_after_release, default on). Included once, from wwe2k14_app.h.
//
// sub_82C3BB38 (db frame_pacing.json frame_sync_release_clients, medium): the render-command thread's release of every barrier client (the update thread
// CGameMainThread, CSkinModelUtil, CRenderParticleManager, CParallelDraw, OnlineUpdateOtherThread). One caller: sub_82BB5CC0 at 0x82BB5DE4
// (tools\q callers 0x82C3BB38; the data word at 0x82211FB8 is its function-table entry). The original runs first and unchanged, so the clients are woken
// exactly where they always were; then a tail the present latched (frame_tick.h StreamFreePresentCore) is finished here, on the same thread, while the update thread runs.
// With nothing pending: OnRelease (an atomic store and an add) and one atomic load (tail::State FlushIfPending).
#pragma once

#include <rex/hook.h>
#include <rex/ppc/context.h>

#include "renderer_adapter/tail_release.h"
#include "renderer_game/frame_tick.h"   // S103 P6

// hooks: tail_release_hook.hooks.cpp

// ui_box_recorder.hooks.cpp: the strong definitions of ui_box_recorder.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of ui_box_recorder.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "ui_box_recorder.h"

//@ hook_units: mark replaces=1 wrap=0 lines=14
// ---- the hooks (each runs the game's function unchanged; see the header comment)
REX_HOOK_RAW(sub_823C3400) { wwe2k14::ui_box::DrawLeaf<__imp__sub_823C3400>(ctx, base); }  // kind 1 text
REX_HOOK_RAW(sub_823C03C0) { wwe2k14::ui_box::DrawLeaf<__imp__sub_823C03C0>(ctx, base); }  // kind 2 sprite
REX_HOOK_RAW(sub_823C0740) { wwe2k14::ui_box::DrawLeaf<__imp__sub_823C0740>(ctx, base); }  // kinds 3 / 4 picture
REX_HOOK_RAW(sub_823C0FC0) { wwe2k14::ui_box::DrawQuadLeaf<__imp__sub_823C0FC0>(ctx, base); }  // kinds 5 / 6 layout animation
REX_HOOK_RAW(sub_823C1488) { wwe2k14::ui_box::DrawQuadLeaf<__imp__sub_823C1488>(ctx, base); }  // kinds 7 / 8 nine-piece frame
REX_HOOK_RAW(sub_82BCAB78) { wwe2k14::ui_box::OnQuad<__imp__sub_82BCAB78>(ctx, base); }  // the 2D objects' vertex mapping (slot +140)
REX_HOOK_RAW(sub_823BEE70) { wwe2k14::ui_box::DrawNode<__imp__sub_823BEE70>(ctx, base); }   // a record node
REX_HOOK_RAW(sub_82BC8ED8) { wwe2k14::ui_box::Setter<__imp__sub_82BC8ED8>(ctx, base); }    // mode 0, centre (slot +20)
REX_HOOK_RAW(sub_82BC8FF0) { wwe2k14::ui_box::Setter<__imp__sub_82BC8FF0>(ctx, base); }    // mode 1, top-left (slot +64)
REX_HOOK_RAW(sub_82BC9108) { wwe2k14::ui_box::Setter<__imp__sub_82BC9108>(ctx, base); }    // mode 2, top-right (slot +72)
REX_HOOK_RAW(sub_82BC9220) { wwe2k14::ui_box::Setter<__imp__sub_82BC9220>(ctx, base); }    // mode 3, bottom-centre (slot +80)
REX_HOOK_RAW(sub_82BC9340) { wwe2k14::ui_box::Setter<__imp__sub_82BC9340>(ctx, base); }    // mode 4, bottom-left (slot +88)
REX_HOOK_RAW(sub_82BC9458) { wwe2k14::ui_box::Setter<__imp__sub_82BC9458>(ctx, base); }    // mode 5, bottom-right (slot +96)

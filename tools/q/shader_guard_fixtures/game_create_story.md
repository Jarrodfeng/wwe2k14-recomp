## G12110
unit: 12110
purpose: Small copy helper that calls plain_memcpy_used_by_editors plus one unnamed callee; 5 outside callers. Part: shared engine / editor-pool code in the 82A27xxx block. | confidence: low | because: "out outside 2: plain_memcpy_used_by_editors(m)"; 21 instrs
system: engine
missing: caller names or strings
listing needed: no

## G12111
unit: 12111
purpose: Element-address helper: base plus index times stride 0x6FA74 (db name), 12 callers. Part: story data (large record array accessor). | confidence: medium | because: db addr_of_elem_stride_0x6fa74_at_0x270c24(h); 12 callers
system: other
missing: caller names or strings
listing needed: no

## G12112
unit: 12112
purpose: Address-computing helper taking the address of param1 +3379554; likely an accessor into the same big record block. Part: story data. | confidence: low | because: fld param 1: takes address of +3379554; neighbour of 82A27338
system: other
missing: caller names or strings
listing needed: no

## G12117
unit: 12117
purpose: Element-address helper, offset 0x8FB8F0, stride 0x2684C. Part: story data. | confidence: medium | because: db elem_addr_off_8fb8f0_stride_2684c(h); 16 callers
system: other
missing: caller names or strings
listing needed: no

## G12107
unit: 12107
purpose: Thin wrapper around memcpy. Part: shared engine code. | confidence: medium | because: [p:wrapper]; out memcpy(h)
system: engine
missing: caller names or strings
listing needed: no

## G12199
unit: 12199
purpose: Virtual method (vt82058DC8 slot 3) that zeroes field 16 via a helper and makes an indirect call. Part: story UI object (weak, by address 82A43xxx). | confidence: low | because: vslot vt82058DC8[+12]; out set_field_16_to_zero(h)
system: ui
missing: caller names or strings
listing needed: no

## G10582
unit: 10582
purpose: Small method copying this+76/+80 into fields +8/+12 of another object. Part: unknown owner. | confidence: low | because: fld this: reads +76 +80; unknown base: writes +8 +12
system: other
missing: caller names or strings
listing needed: no

## G10329
unit: 10329
purpose: Loads a pointer from this+168, calls obj_get_word8, stores results in this+32/36/40; one indirect call. Part: shared engine (task-object pattern). | confidence: low | because: fld this: writes +36*2 +40*2 +32; reads +168; out obj_get_word8(h)
system: other
missing: caller names or strings
listing needed: no

## G10351
unit: 10351
purpose: Same shape as 8291CEE0 but reading +272; caller menu_save_task_update, observed indirect target init_fields_with_global_839294ac_field_152. Part: shared engine (save-task code). | confidence: medium | because: in menu_save_task_update(m); obs targets init_fields_with_global_839294ac_field_152(h)
system: menus
missing: caller names or strings
listing needed: no

## G531
unit: 531
purpose: Trivial return stub called from emd_name_probe_format_and_resolve. Part: shared engine code. | confidence: medium | because: [p:trivial_return]; in emd_name_probe_format_and_resolve(m)
system: other
missing: caller names or strings
listing needed: no

## G10157
unit: 10157
purpose: Sets word +44 to 1 on the object held at global 0x839294B0. Part: shared engine (global singleton). | confidence: high | because: db set_word_44_to_1_on_object_at_global_839294b0(h); fld global 0x839294B0 writes +44
system: other
missing: caller names or strings
listing needed: no

## G10327
unit: 10327
purpose: Same shape as 8291CEE0 reading a pointer at +160 and writing this+32/36/40. Part: shared engine (task-object pattern). | confidence: low | because: reads +160; writes +36*2 +40*2 +32
system: other
missing: caller names or strings
listing needed: no

## G10483
unit: 10483
purpose: Setter: this+1476 = 1. Part: shared engine. | confidence: medium | because: db set_field_1476_to_1(h); writes +1476
system: other
missing: caller names or strings
listing needed: no

## G12072
unit: 12072
purpose: Tail-calls get_signed_byte_at_41 on the sub-object at this+84. Part: cutscene/mixin engine. | confidence: low | because: out get_signed_byte_at_41(h); takes address of +84
system: other
missing: caller names or strings
listing needed: no

## G12073
unit: 12073
purpose: Tail-calls mixin_action_enable_slot_returns_one on the sub-object at this+84. Part: cutscene/mixin engine. | confidence: low | because: out mixin_action_enable_slot_returns_one(m); takes address of +84
system: other
missing: caller names or strings
listing needed: no

## G12149
unit: 12149
purpose: Medium routine over a list: reads this +16, +40 and +60 (stride 8), takes address in a pointed-to object at +5468; 8 outside callees. Part: preview / playback (weak, by address near 82A30F08). | confidence: low | because: fld this: reads +60*8 +40*2 +16; 70 instrs
system: other
missing: caller names or strings
listing needed: no

## G12101
unit: 12101
purpose: Compares two small records and calls 82A45C90, returning halfword at 4 or -1; 12 callers. Part: story data lookup. | confidence: low | because: db call_sub_82a45c90_return_halfword_at_4_or_minus1(h); param 1 reads +0 +4 +8
system: other
missing: caller names or strings
listing needed: no

## G12325
unit: 12325
purpose: Virtual setter (vt8205E760 slot 35): this+400 = 1. Part: cutscene engine object. | confidence: medium | because: db set_field_400_to_1(h); vslot vt8205E760[+140]
system: other
missing: caller names or strings
listing needed: no

## G12229
unit: 12229
purpose: Returns address of this+80 (sub-object accessor), 11 callers. Part: story UI (82A47xxx). | confidence: medium | because: takes address of +80; 11 callers
system: other
missing: caller names or strings
listing needed: no

## G12333
unit: 12333
purpose: Constructor: stores vtables at +0 and +28, builds embedded two-table object, registers node in a render category, embeds sub-objects at +400/+416. Part: cutscene engine (renderable node class using vt8205E760). | confidence: medium | because: [p:vptr_store]; out register_node_in_render_category(m), construct_object_with_embedded_two_table_ptr_object_at_28(h)
system: other
missing: caller names or strings
listing needed: no

## G12233
unit: 12233
purpose: Getter reading this+52 and +64; 8 callers. Part: story UI. | confidence: low | because: fld this: reads +52 +64
system: other
missing: caller names or strings
listing needed: no

## G12084
unit: 12084
purpose: Tiny reader of this+0. Part: story data. | confidence: low | because: fld this: reads +0; 5 instrs
system: other
missing: caller names or strings
listing needed: no

## G12085
unit: 12085
purpose: Small helper reading this+0, 3 callers. Part: story data. | confidence: low | because: fld this: reads +0; 12 instrs
system: other
missing: caller names or strings
listing needed: no

## G12045
unit: 12045
purpose: Reads three halfwords at +18/+20/+22. Part: cutscene engine / shared. | confidence: low | because: fld this: reads +18 +20 +22
system: other
missing: caller names or strings
listing needed: no

## G12323
unit: 12323
purpose: Base-style constructor: sets code-pointer tables at +0 and +28 then tail-calls 82A1D008. Part: cutscene engine. | confidence: medium | because: [p:vptr_store]; out set_two_code_pointer_tables_at_0_and_28_then_tail_call_sub_82a1d008(h)
system: other
missing: caller names or strings
listing needed: no

## G12228
unit: 12228
purpose: Predicate testing field +48 against a value. Part: story UI. | confidence: low | because: [p:field_value_test]; reads +48
system: other
missing: caller names or strings
listing needed: no

## G11922
unit: 11922
purpose: Builds a 56-byte default record and formats a %d string, using global 0x839294BC; one indirect call. Part: cutscene engine / root helper. | confidence: low | because: str "%d"; out init_record_56_bytes_defaults(h); global 0x839294BC
system: other
missing: caller names or strings
listing needed: no

## G11924
unit: 11924
purpose: Small indirect-call thunk through global 0x839294BC, pointer field +48. Part: cutscene engine. | confidence: low | because: [~shape:consts 82A1A988]; global 0x839294BC reads +0; +48
system: other
missing: caller names or strings
listing needed: no

## G12205
unit: 12205
purpose: Virtual method (3 vtables, slot 3) fetching field 40 of story root [0x839295CC] and virtual-calling slot 5 or 6 on member +40. Part: story UI (uses story root). | confidence: medium | because: out get_field_40_of_global_obj_839295cc(h), vcall_slot5_or_6_on_member_ptr_40(h); vt82058190[+12]
system: ui
missing: caller names or strings
listing needed: no

## G12098
unit: 12098
purpose: Field accessor returning this+1104. Part: story data. | confidence: medium | because: [p:field_accessor]; reads +1104
system: other
missing: caller names or strings
listing needed: no

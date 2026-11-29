## G9160
unit: 9160
purpose: Tiny 16-byte function writing one field at +388 of an unknown base. Rumble part: shared match or engine code. | confidence: low | because: 16B, 4i; fld unknown base writes +388
system: other
missing: the callers' purpose
listing needed: no

## G9180
unit: 9180
purpose: Tiny function taking the address of param1 +109; caller is match_big_setup_rule_bytes(l), so it may touch a rule byte. Rumble part: possibly rule-byte setup but unconfirmed; leans shared match setup. | confidence: low | because: in outside: match_big_setup_rule_bytes(l); param 1 takes address of +109
system: match
missing: the callers' purpose
listing needed: no

## G5119
unit: 5119
purpose: Predicate: u16 pointed to by this+28 is one of 1900-1903 or 1905 (animation/move id test). Rumble part: shared match or engine code (move id test). | confidence: medium | because: db name is_u16_via_ptr28_in_1900_1903_or_1905(h); reads this+28
system: pose
missing: the callers' purpose
listing needed: no

## G5396
unit: 5396
purpose: Larger state/move check reading this+28/+32/+70 and a global at 0x82003F18, calling field getters 3096/672. Rumble part: shared match code, not Rumble-specific. | confidence: low | because: 440B; out get_field_3096_if_field_24_is_4(h); reads 0x82003F18
system: pose
missing: the callers' purpose
listing needed: no

## G5408
unit: 5408
purpose: Null-guarded loader of u16 at ptr28 then tail-call to a six-range int test; used by state-node counters. Rumble part: shared match code. | confidence: medium | because: db name null_guard_load_u16_ptr28...(h); callers state_node_update_*(h)
system: pose
missing: the callers' purpose
listing needed: no

## G5445
unit: 5445
purpose: Predicate: u16 via this+28 pointer in 27020,27021,36390,36391. Rumble part: shared match code. | confidence: medium | because: db name is_u16_via_ptr28_in_27020_27021_36390_36391(h); reads +28
system: pose
missing: the callers' purpose
listing needed: no

## G5906
unit: 5906
purpose: Reads a byte from a record found via sub_822C3440 and a global 0x83763544 field 23156 (default 1); a config lookup of unclear meaning. Rumble part: shared match config lookup; part unknown. | confidence: low | because: out get_byte_31_of_record_found_by_sub_822c3440(h), get_global_83763544_field_23156_default_1(h)
system: match
missing: the callers' purpose
listing needed: no

## G7238
unit: 7238
purpose: Returns component pointer at this+3116 or looks one up by tag at +1152. Rumble part: shared engine code. | confidence: medium | because: db name get_component_ptr_at_3116_or_lookup_at_plus_1152(m); out get_component_by_tag_refl(h)
system: engine
missing: the callers' purpose
listing needed: no

## G15107
unit: 15107
purpose: Small unnamed 64-byte helper with 3 callers; likely sibling of the object-field-104 lookups. Rumble part: shared engine code. | confidence: low | because: 64B; neighbours 82C50B68 and 82C50C00
system: engine
missing: the callers' purpose
listing needed: no

## G15109
unit: 15109
purpose: Looks up an object and tests its field 104 in range 1..5; used by nonblock reader request. Rumble part: shared engine code (I/O reader). | confidence: medium | because: db name lookup_object_field_104_in_range_1_to_5(h); in nonblock_reader_request_impl(m)
system: engine
missing: the callers' purpose
listing needed: no

## G15111
unit: 15111
purpose: Looks up an object and tests field 104 equals 6; used by nonblock reader request. Rumble part: shared engine code (I/O reader). | confidence: medium | because: db name lookup_object_field_104_equals_6(h); in nonblock_reader_request_impl(m)
system: engine
missing: the callers' purpose
listing needed: no

## G5984
unit: 5984
purpose: 4-byte forward thunk called by attire_piece_descriptor_builder. Rumble part: shared model code, not Rumble. | confidence: medium | because: [p:forward_thunk]; in attire_piece_descriptor_builder(h)
system: model
missing: the callers' purpose
listing needed: no

## G7421
unit: 7421
purpose: Constructor-like vptr store writing +0,+4,+8 for attire piece descriptors. Rumble part: shared model code. | confidence: medium | because: [p:vptr_store]; in attire_piece_descriptor_builder(h), subm_instance_build_node_map(h)
system: model
missing: the callers' purpose
listing needed: no

## G9698
unit: 9698
purpose: Small initializer writing +0,+4,+8, called by attire descriptor builder. Rumble part: shared model code. | confidence: low | because: in attire_piece_descriptor_builder(h); writes +0 +4 +8
system: model
missing: the callers' purpose
listing needed: no

## G14145
unit: 14145
purpose: Field setter writing +476; called from a texture factory and movie_controller_update. Rumble part: shared model code. | confidence: medium | because: [p:field_accessor]; in CCharModelDataReader::Factory_Texture[g], movie_controller_update(h)
system: model
missing: the callers' purpose
listing needed: no

## G26251
unit: 26251
purpose: Initializes a record, copies a 16-char name and stores params; called by the char model texture factory. Rumble part: shared model code. | confidence: medium | because: db name init_record_copy_name16_and_store_params(m); in CCharModelDataReader::Factory_Texture[g]
system: model
missing: the callers' purpose
listing needed: no

## G1921
unit: 1921
purpose: Frees pointers at +72 and +76 and zeros +80/+84 (model descriptor teardown). Rumble part: shared model code. | confidence: medium | because: db name free_pointers_at_72_and_76_and_zero_80_84(h); in model_build_stores_descriptor_fields(m)
system: model
missing: the callers' purpose
listing needed: no

## G14147
unit: 14147
purpose: Setter for field +204 used by character builders. Rumble part: shared model code. | confidence: medium | because: [p:field_accessor]; callers character_component_builder(m), character_request_init_from_descriptor(m)
system: model
missing: the callers' purpose
listing needed: no

## G14148
unit: 14148
purpose: Getter for field +204, pair of the setter at 82BA71F0. Rumble part: shared model code. | confidence: medium | because: [p:field_accessor] reads +204; callers character_component_builder(m)
system: model
missing: the callers' purpose
listing needed: no

## G14838
unit: 14838
purpose: Grows a min/max float4 pair (bounding box) by a float3 point. Rumble part: shared engine math. | confidence: medium | because: db name expand_min_max_float4_pair_by_float3_point(h); reads 0x8218B8C0
system: engine
missing: the callers' purpose
listing needed: no

## G6874
unit: 6874
purpose: Unclear function in the 826D range using the thread table and a file-group constructor; one wide indirect site. Same range as the entrant timer code but nothing here shows it. Rumble part: shared engine code; does not show Rumble. | confidence: low | because: out NsWeightDetection::NsFile::CYWBFileGroup::CYWBFileGroup[g], thread_table_get_word_8_for_current_thread(h)
system: engine
missing: the callers' purpose
listing needed: no

## G1663
unit: 1663
purpose: Per-thread state accessor using this+2472. Rumble part: shared engine code. | confidence: low | because: out thread_table_get_word_8_for_current_thread(h); fld +2472
system: engine
missing: the callers' purpose
listing needed: no

## G8665
unit: 8665
purpose: Larger routine reading globals 0x836EE380/0x836EE388 and slot tables at +3152, releasing 150 pointer slots; likely a match or character slot reset. Rumble part: shared match code; could be per-wrestler slot setup (entrant queue?) but unconfirmed. | confidence: low | because: out release_and_zero_150_pointer_slots_from_16(m), try_record_mode_6_with_two_bytes(h); reads 0x836EE388
system: match
missing: the callers' purpose
listing needed: no

## G7403
unit: 7403
purpose: Initializes a 24-byte record from args. Rumble part: shared code. | confidence: medium | because: db name init_24_byte_record_from_args_8271a1b8(h); writes +0 +1 +2
system: other
missing: the callers' purpose
listing needed: no

## G7404
unit: 7404
purpose: Sibling record initializer, same shape as 8271A1B8. Rumble part: shared code. | confidence: low | because: writes +0 +1 +2; adjacent address
system: other
missing: the callers' purpose
listing needed: no

## G7405
unit: 7405
purpose: Sibling record initializer, same shape. Rumble part: shared code. | confidence: low | because: writes +0 +1 +2
system: other
missing: the callers' purpose
listing needed: no

## G7406
unit: 7406
purpose: Sibling record initializer, takes a 7th param (12 bytes) and a global at 0x82192140. Rumble part: shared code. | confidence: low | because: param 7 reads +0 +4 +8
system: other
missing: the callers' purpose
listing needed: no

## G7407
unit: 7407
purpose: Sibling record initializer, same shape. Rumble part: shared code. | confidence: low | because: writes +0 +1 +2
system: other
missing: the callers' purpose
listing needed: no

## G5281
unit: 5281
purpose: Predicate on this+28 pointer halfword (move id test), unnamed sibling of the is_u16_via_ptr28 family. Rumble part: shared match code. | confidence: low | because: reads +28, pointer +0
system: pose
missing: the callers' purpose
listing needed: no

## G573
unit: 573
purpose: Initializer writing +0,+4,+8 with constant 0x8218B8C0 (likely min/max float init). Rumble part: shared engine math. | confidence: low | because: writes +0 +4 +8; reads 0x8218B8C0, same constant as 82C3EA50
system: engine
missing: the callers' purpose
listing needed: no

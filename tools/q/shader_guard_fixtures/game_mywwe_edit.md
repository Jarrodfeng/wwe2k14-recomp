## G13400
unit: 13400
purpose: Page class constructor (82B35398) plus a helper (82B352F0) that builds a 56-byte-entry picture pool; matches the MY WWE TOP page named in the task. | confidence: medium | because: 82B35398 [p:vptr_store] calls base_ctor_set_vtable_and_field_4(h); 82B352F0 calls picture_pool_ctor_56_byte_entries(m); both use get_global_word_8392ffd8(h)
system: menus
missing: the factory's node-name string for this class
listing needed: no

## G13391
unit: 13391
purpose: Unnamed page class constructor from the factory family; not tied to a node name. | confidence: low | because: [p:vptr_store]; calls base_ctor_set_vtable_and_field_4(h); takes address of +96 (embedded member)
system: menus
missing: the node-name string
listing needed: no

## G13387
unit: 13387
purpose: Unnamed page class constructor; embeds members at +16 and +324. | confidence: low | because: [p:vptr_store]; base ctor call; 280B
system: menus
missing: the node-name string
listing needed: no

## G13380
unit: 13380
purpose: Very small unnamed page class constructor (84B, no extra members). | confidence: low | because: [p:vptr_store]; base ctor; writes +0 +8 +12 only
system: menus
missing: the node-name string
listing needed: no

## G13373
unit: 13373
purpose: Unnamed page class constructor with a large (about 4 KB) entry array. | confidence: low | because: [p:vptr_store]; init_entry32_two_floats_step_two_ints(h); fields up to +4092; reads 0x8200C03C..44
system: menus
missing: the node-name string
listing needed: no

## G13368
unit: 13368
purpose: Page class constructor, the EDIT SUPERSTAR page named in the task; a very large object (members at +10824 and +10900) with 28-byte record defaults. | confidence: medium | because: [p:vptr_store] with base_ctor_set_vtable_and_field_4(h); calls init_28_byte_record_defaults(h) and init_entry32_two_floats_step_two_ints(h); takes address of +10824 +10900
system: menus
missing: the node-name string from the factory
listing needed: no

## G13361
unit: 13361
purpose: Unnamed page class constructor (about 800 B object). | confidence: low | because: [p:vptr_store]; init_entry32 call; writes +796
system: menus
missing: the node-name string
listing needed: no

## G13352
unit: 13352
purpose: Unnamed page class constructor (small object, about 48 B). | confidence: low | because: [p:vptr_store]; init_entry32 call; writes +44
system: menus
missing: the node-name string
listing needed: no

## G13348
unit: 13348
purpose: Unnamed page class constructor (about 2.4 KB object). | confidence: low | because: [p:vptr_store]; init_entry32 call; members at +1220 and +2432/+2436
system: menus
missing: the node-name string
listing needed: no

## G13342
unit: 13342
purpose: Unnamed page class constructor with several embedded members. | confidence: low | because: [p:vptr_store]; init_entry32 call; 424B; members +16 +24 +44
system: menus
missing: the node-name string
listing needed: no

## G13336
unit: 13336
purpose: Page class constructor, the ALLIES TOP MENU page named in the task. | confidence: medium | because: [p:vptr_store]; base_ctor_set_vtable_and_field_4(h) and init_entry32_two_floats_step_two_ints(h); members at +20 +28 +40
system: menus
missing: the node-name string from the factory
listing needed: no

## G13329
unit: 13329
purpose: Unnamed small page class constructor. | confidence: low | because: [p:vptr_store]; init_entry32 call; members +36 +44
system: menus
missing: the node-name string
listing needed: no

## G13323
unit: 13323
purpose: Unnamed page class constructor with a big (about 10.8 KB) object, sharing the +10824 member offset with the EDIT SUPERSTAR constructor; probably a sibling page. | confidence: low | because: [p:vptr_store]; takes address of +10824 +10832; same offset as 82B2F770
system: menus
missing: the node-name string
listing needed: no

## G13317
unit: 13317
purpose: Unnamed page class constructor (about 600 B object). | confidence: low | because: [p:vptr_store]; init_entry32 call; writes +572; members +588..+600
system: menus
missing: the node-name string
listing needed: no

## G13312
unit: 13312
purpose: Unnamed page class constructor. | confidence: low | because: [p:vptr_store]; init_entry32 call; members +20 +32 +160
system: menus
missing: the node-name string
listing needed: no

## G13304
unit: 13304
purpose: Unnamed page class constructor. | confidence: low | because: [p:vptr_store]; init_entry32 call; members +28 +32 +36
system: menus
missing: the node-name string
listing needed: no

## G13301
unit: 13301
purpose: Unnamed page class constructor. | confidence: low | because: [p:vptr_store]; init_entry32 call; members +16 +36 +56
system: menus
missing: the node-name string
listing needed: no

## G13110
unit: 13110
purpose: Tiny accessor: reads param+0 then a pointer at +104; 45 callers, so shared menu helper code. | confidence: low | because: 32B; in outside 45; one wide indirect site, unobserved
system: menus
missing: what the pointer at +104 is
listing needed: no

## G13121
unit: 13121
purpose: Copies three floats from param 2 into an object through set_four_floats_468_to_480(h); shared menu/preview helper. | confidence: low | because: out set_four_floats_468_to_480(h); reads param 2 +0 +4 +8; 18 callers
system: menus
missing: owner type of offset 468
listing needed: no

## G4540
unit: 4540
purpose: Reads a field of global object 0x83929790 and returns status through an out param; shared engine code, not a page. | confidence: low | because: calls get_global_object_83929790(h) and get_field_68_to_out_param_status(h); 4 callers
system: engine
missing: what the global object is
listing needed: no

## G8861
unit: 8861
purpose: Availability check on a character slot using lookups in a 12-byte entry table; shared roster code the edit pages can use. | confidence: low | because: calls character_available_check(m), get_s16_at_8_of_12_byte_entry_or_minus1(h); reads global 0x839C0390 +16
system: other
missing: caller context
listing needed: no

## G8905
unit: 8905
purpose: Returns this+600904, an address inside a very large object; shared engine accessor. | confidence: medium | because: db name add_offset_600904(h); 12B; takes address of +600904
system: engine
missing: type of the 600 KB object
listing needed: no

## G13116
unit: 13116
purpose: Small shared menu helper (72B, 5 callers) calling two unnamed functions. | confidence: low | because: 72B 18i; out 2 unnamed; no fld info
system: menus
missing: callee names
listing needed: no

## G13118
unit: 13118
purpose: Forward thunk to one unnamed function; shared menu code beside the 82B07xxx helpers. | confidence: low | because: [p:forward_thunk]; 16B; 4 callers
system: menus
missing: thunk target
listing needed: no

## G13122
unit: 13122
purpose: Forward thunk to set_three_floats_468_to_476(h); sets three floats at offset 468 of an object. | confidence: medium | because: [p:forward_thunk]; out set_three_floats_468_to_476(h); caller set_three_floats_on_indexed_item_of_member_0(m)
system: menus
missing: owner type
listing needed: no

## G13136
unit: 13136
purpose: Forward thunk with 10 callers; shared menu code. | confidence: low | because: [p:forward_thunk]; 16B; one unnamed callee
system: menus
missing: thunk target
listing needed: no

## G13244
unit: 13244
purpose: UI layout component constructor made by the layout-node factory; shared widget with about 330 B members, not a named MY WWE page. | confidence: low | because: [p:vptr_store]; caller ui_component_factory_from_layout_node(l); takes address of +324 +328
system: ui
missing: the layout node name
listing needed: no

## G13249
unit: 13249
purpose: UI layout component constructor from the layout factory; shared widget. | confidence: low | because: [p:vptr_store]; caller ui_component_factory_from_layout_node(l); members +48 +356
system: ui
missing: the layout node name
listing needed: no

## G13252
unit: 13252
purpose: UI text-list widget constructor that builds font slots for name, item and manual text per row; shared menu widget. | confidence: medium | because: str "font000_Name%02d" "font000_Item%02d" "font001_12dot_Manual%02d"; caller ui_component_factory_from_layout_node(l)
system: ui
missing: which layout node this is
listing needed: no

## G13258
unit: 13258
purpose: Small UI layout component constructor from the layout factory; shared widget. | confidence: low | because: [p:vptr_store]; caller ui_component_factory_from_layout_node(l); 108B
system: ui
missing: the layout node name
listing needed: no

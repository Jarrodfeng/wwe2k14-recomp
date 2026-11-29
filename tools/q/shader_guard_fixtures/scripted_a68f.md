## G0631
unit: 631
purpose: Lit transparent-character pixel shader with colour-change mask textures (four CCMask samplers, ChangeColor c16-31), with cube specular light, no pass binds it. | confidence: medium | because: ctab names g_f4DifLghCol, g_mSampCCMask0-3, g_mSampCubeSpecLight; our variant is cube_specular_env_light_camo; no pass binds it
look: lit, recoloured wrestler body surface
inputs: light colours/vectors, sky/ground ambient, material ambient/diffuse colours, change-colour palette, fog colour, level, debug params, diffuse/normal/mask/cube/shadow samplers
system: render100_shaders_materials
missing: which model parts use it and the exact blend maths
listing needed: no

## G0632
unit: 632
purpose: Lit transparent-character pixel shader with colour-change mask textures (four CCMask samplers, ChangeColor c16-31), with cube specular, environment light and a shadow-map lookup (tf12). | confidence: medium | because: samplers CubeSpecLight and extra tf12 2d; ours cube_specular_shadow_env_light_camo; bound T1 Environment p2/p3
look: lit, recoloured wrestler body surface
inputs: light colours/vectors, sky/ground ambient, material ambient/diffuse colours, change-colour palette, fog colour, level, debug params, diffuse/normal/mask/cube/shadow samplers
system: render100_shaders_materials
missing: which model parts use it and the exact blend maths
listing needed: no

## G0633
unit: 633
purpose: Lit transparent-character pixel shader with colour-change mask textures (four CCMask samplers, ChangeColor c16-31), with environment light cube, no specular cube, no shadow. | confidence: medium | because: EnvLight sampler, 10 fetches; ours env_light_camo; bound T1 Environment p5/p9
look: lit, recoloured wrestler body surface
inputs: light colours/vectors, sky/ground ambient, material ambient/diffuse colours, change-colour palette, fog colour, level, debug params, diffuse/normal/mask/cube/shadow samplers
system: render100_shaders_materials
missing: which model parts use it and the exact blend maths
listing needed: no

## G0634
unit: 634
purpose: Lit transparent-character pixel shader with colour-change mask textures (four CCMask samplers, ChangeColor c16-31), with environment light and shadow lookup, no pass binds it. | confidence: medium | because: tf12 shadow fetch plus EnvLight cube; ours shadow_env_light_camo; no bind
look: lit, recoloured wrestler body surface
inputs: light colours/vectors, sky/ground ambient, material ambient/diffuse colours, change-colour palette, fog colour, level, debug params, diffuse/normal/mask/cube/shadow samplers
system: render100_shaders_materials
missing: which model parts use it and the exact blend maths
listing needed: no

## G0635
unit: 635
purpose: Lit transparent-character pixel shader with colour-change mask textures (four CCMask samplers, ChangeColor c16-31), with cube specular, debug params c217/c196 read, no env light cube. | confidence: medium | because: g_f4DebugPS0/1 in ctab; ours cube_specular_camo_debug; bound T0 Normal p0/p1/p4
look: lit, recoloured wrestler body surface
inputs: light colours/vectors, sky/ground ambient, material ambient/diffuse colours, change-colour palette, fog colour, level, debug params, diffuse/normal/mask/cube/shadow samplers
system: render100_shaders_materials
missing: which model parts use it and the exact blend maths
listing needed: no

## G0636
unit: 636
purpose: Lit transparent-character pixel shader with colour-change mask textures (four CCMask samplers, ChangeColor c16-31), with cube specular, shadow lookup and debug params. | confidence: medium | because: tf12 shadow, tf11 specular cube, debug ctab; ours cube_specular_shadow_camo_debug; T0 Normal p2/p3 and T2 CapLogo p2
look: lit, recoloured wrestler body surface
inputs: light colours/vectors, sky/ground ambient, material ambient/diffuse colours, change-colour palette, fog colour, level, debug params, diffuse/normal/mask/cube/shadow samplers
system: render100_shaders_materials
missing: which model parts use it and the exact blend maths
listing needed: no

## G0637
unit: 637
purpose: Lit transparent-character pixel shader with colour-change mask textures (four CCMask samplers, ChangeColor c16-31), debug-param variant with no cube specular and no env light. | confidence: medium | because: only 8 fetches, debug c217/c196; ours camo_debug; T0 Normal p5/p9, T2 CapLogo p5
look: lit, recoloured wrestler body surface
inputs: light colours/vectors, sky/ground ambient, material ambient/diffuse colours, change-colour palette, fog colour, level, debug params, diffuse/normal/mask/cube/shadow samplers
system: render100_shaders_materials
missing: which model parts use it and the exact blend maths
listing needed: no

## G0638
unit: 638
purpose: Lit transparent-character pixel shader with colour-change mask textures (four CCMask samplers, ChangeColor c16-31), debug-param variant with shadow lookup. | confidence: medium | because: tf12 fetch, debug ctab; ours shadow_camo_debug; T0 Normal p6/p7/p10
look: lit, recoloured wrestler body surface
inputs: light colours/vectors, sky/ground ambient, material ambient/diffuse colours, change-colour palette, fog colour, level, debug params, diffuse/normal/mask/cube/shadow samplers
system: render100_shaders_materials
missing: which model parts use it and the exact blend maths
listing needed: no

## G0639
unit: 639
purpose: Lit transparent-character pixel shader with colour-change mask textures (four CCMask samplers, ChangeColor c16-31), with cube specular, env light and debug params. | confidence: medium | because: 11 fetches incl. tf10 and tf11 cubes; ours cube_specular_env_light_camo_debug; T1 Environment p0/p1
look: lit, recoloured wrestler body surface
inputs: light colours/vectors, sky/ground ambient, material ambient/diffuse colours, change-colour palette, fog colour, level, debug params, diffuse/normal/mask/cube/shadow samplers
system: render100_shaders_materials
missing: which model parts use it and the exact blend maths
listing needed: no

## G0640
unit: 640
purpose: Lit transparent-character pixel shader with colour-change mask textures (four CCMask samplers, ChangeColor c16-31), with cube specular, env light, shadow lookup and debug params. | confidence: medium | because: 12 fetches, largest of the set; ours cube_specular_shadow_env_light_camo_debug; T1 Environment p2/p3
look: lit, recoloured wrestler body surface
inputs: light colours/vectors, sky/ground ambient, material ambient/diffuse colours, change-colour palette, fog colour, level, debug params, diffuse/normal/mask/cube/shadow samplers
system: render100_shaders_materials
missing: which model parts use it and the exact blend maths
listing needed: no

## G0641
unit: 641
purpose: Lit transparent-character pixel shader with colour-change mask textures (four CCMask samplers, ChangeColor c16-31), with env light and debug params. | confidence: medium | because: tf10 cube, debug ctab; ours env_light_camo_debug; T1 Environment p5/p9
look: lit, recoloured wrestler body surface
inputs: light colours/vectors, sky/ground ambient, material ambient/diffuse colours, change-colour palette, fog colour, level, debug params, diffuse/normal/mask/cube/shadow samplers
system: render100_shaders_materials
missing: which model parts use it and the exact blend maths
listing needed: no

## G0642
unit: 642
purpose: Lit transparent-character pixel shader with colour-change mask textures (four CCMask samplers, ChangeColor c16-31), with env light, shadow lookup and debug params. | confidence: medium | because: tf12 and tf10, debug ctab; ours shadow_env_light_camo_debug; T1 Environment p6/p7/p10
look: lit, recoloured wrestler body surface
inputs: light colours/vectors, sky/ground ambient, material ambient/diffuse colours, change-colour palette, fog colour, level, debug params, diffuse/normal/mask/cube/shadow samplers
system: render100_shaders_materials
missing: which model parts use it and the exact blend maths
listing needed: no

## G0643
unit: 643
purpose: Circle-shadow vertex shader: positions a quad from a per-instance world-position array and the view-projection matrix, passing a UV-like pair on. | confidence: medium | because: ctab g_fvWorldPosArray x32, g_fm44ViewProj, g_f4ShadowParam; effect yCircleShadow; vfetch of position and 2 components
look: blob shadow disc under a character
inputs: shadow param, view-projection, per-instance world position array, vertex stream
system: unknown
missing: how the instance index is chosen
listing needed: no

## G0644
unit: 644
purpose: Circle-shadow pixel shader: writes a nearly constant colour with no texture. | confidence: medium | because: no ctab floats and no samplers; only the c255 literal block; effect yCircleShadow
look: dark blob-shadow fill
inputs: nothing but the literal block
system: unknown
missing: what the alpha is (blend state)
listing needed: no

## G0645
unit: 645
purpose: Combines a frame texture with add, subtract, normal and depth textures and writes depth too. | confidence: medium | because: five samplers srcFrame/srcADD/srcSUB/srcNORM/srcDepth; depth write yes; effect yCombineTex
look: post composite of layers with depth carried through
inputs: five source textures
system: unknown
missing: blend formula
listing needed: no

## G0646
unit: 646
purpose: Copies RGB of one texture. | confidence: high | because: one sampler, one tiny ALU, named T_EditRGB; ours copy_rgb
look: straight copy
inputs: source texture
system: unknown
missing: none
listing needed: no

## G0647
unit: 647
purpose: Edit pass for alpha: reads one texture and shows alpha as grey. | confidence: medium | because: one sampler, T_EditAlpha, ours alpha_grey; one ALU
look: alpha visualised as grey
inputs: source texture
system: unknown
missing: exact swizzle
listing needed: no

## G0648
unit: 648
purpose: Copies a texture with an offset constant (g_Offset) added. | confidence: medium | because: c4 g_Offset, one fetch, 2 ALU; T_EditCopy
look: offset copy
inputs: source texture, offset c4
system: unknown
missing: whether offset is colour or UV
listing needed: no

## G0649
unit: 649
purpose: Screen-space channel mixer: combines R,G,B,A channel constants with an offset. | confidence: medium | because: ctab g_CompR/G/B/A and g_Offset, one fetch, ours channel_split
look: colour channel remix
inputs: source texture, four channel vectors, offset
system: unknown
missing: matrix orientation
listing needed: no

## G0650
unit: 650
purpose: Plain full-screen copy of a frame buffer texture; shared by copy, debug polygon and downscale passes. | confidence: high | because: one sampler, 1 ALU, no constants; three effects bind it
look: straight copy
inputs: frame texture
system: unknown
missing: none
listing needed: no

## G0651
unit: 651
purpose: Debug line vertex shader: transforms a position by mWVP and outputs a constant colour (member variant lacks colour). | confidence: medium | because: ctab Color c224, mWVP c220; vfetch one 4-comp stream
look: debug lines
inputs: world-view-projection, line colour
system: unknown
missing: none
listing needed: no

## G0652
unit: 652
purpose: Debug untextured polygon vertex shader: transforms position by mWVP and passes a second (3-comp) stream onwards. | confidence: medium | because: mWVP c220-223, two vfetches, ours shaded
look: shaded debug polygon
inputs: mWVP, position, normal-ish stream
system: unknown
missing: how the second stream is shaded
listing needed: no

## G0653
unit: 653
purpose: Trivial pixel shader emitting a flat colour from the interpolant, no texture; used by debug and plane-shadow/rect effects. | confidence: medium | because: 9 dw, 1 ALU, no samplers, three effects bind it
look: flat colour fill
inputs: interpolated colour
system: unknown
missing: none
listing needed: no

## G0654
unit: 654
purpose: Default-effect vertex shader for static meshes: world-matrix array transform, Lambert lighting from 4 lights plus sky/ground ambient, model alpha. | confidence: medium | because: ctab g_fm43WorldMatrixArray, g_f4DifLghCol/Vec x4, sky/ground colours, g_fMdlAlpha; bool 0 only, no skinning loop
look: lit unskinned mesh vertex output
inputs: world matrices, light colours/vectors, eye pos, ambient/diffuse material, alpha, view-proj
system: render100_targets_post
missing: what the bool 0 chooses
listing needed: no

## G0655
unit: 655
purpose: Default-effect vertex shader for skinned meshes: same lighting as the base shader with bone-blend branches. | confidence: medium | because: bools 1-3 and two jumps with 6 vfetches (extra weights/indices); same ctab as base
look: lit skinned character vertex
inputs: as base plus bone data
system: render100_targets_post
missing: bone-count branch meaning
listing needed: no

## G0656
unit: 656
purpose: Default-effect vertex shader with shadow projection: lighting plus g_fm44TexProjLight transform for shadow lookup. | confidence: medium | because: ctab g_fm44TexProjLight; ours shadow; p2 of Lambert/Speculer
look: lit mesh with shadow coordinates
inputs: as base plus texture-projection matrix
system: render100_targets_post
missing: shadow param detail
listing needed: no

## G0657
unit: 657
purpose: Skinned plus shadow-projection default vertex shader. | confidence: medium | because: bools 1-3 jumps, TexProjLight in ctab, ours skinned_shadow
look: lit skinned mesh with shadow coords
inputs: as skinned plus projection matrix
system: render100_targets_post
missing: none
listing needed: no

## G0658
unit: 658
purpose: Textured pixel shader: outputs the diffuse texture times the interpolated colour. | confidence: medium | because: one sampler sampDiffuse, 1 ALU; shared with yFlashDefault
look: textured lit surface
inputs: diffuse texture
system: render100_textures
missing: whether the interpolant is multiplied
listing needed: no

## G0659
unit: 659
purpose: Diffuse texture with a shadow-map comparison using g_f4ShadowPrm. | confidence: medium | because: sampShadowMap tf12 and c168-170; setters show ours leaves them UNFED
look: textured surface darkened in shadow
inputs: diffuse, shadow map, shadow params (ours does not feed them)
system: render100_textures
missing: shadow compare formula
listing needed: no

## G0660
unit: 660
purpose: Diffuse texture plus a specular term from first light vector, specular colour, level and power. | confidence: medium | because: c8, c200-202 and one sampler; ours specular
look: textured surface with specular highlight
inputs: diffuse, light vector, spec colour/level/power
system: render100_shaders_materials
missing: half-vector source
listing needed: no


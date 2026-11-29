## G0271
unit: 271
purpose: Four-tap blur of the downscaled effect mask, written to one colour channel, using the sample offsets in g_avSampleOffsets. | confidence: high | because: ctab names g_avSampleOffsets/Weights/HiPass, tf0 2d fetches, single colour output, ours variant flag_any
look: A mask blur pass in the post chain.
inputs: offsets c0-1, source texture tf0
system: unknown
missing: the role of each tap
listing needed: no

## G0272
unit: 272
purpose: Four-tap blur of the downscaled effect mask, the inverted-mask variant (our swap file name says inv), one colour channel. | confidence: high | because: ctab names g_avSampleOffsets/Weights/HiPass, tf0 2d fetches, single colour output, ours variant flag_any
look: An inverted-mask blur in post.
inputs: offsets c0-1, source texture tf0
system: unknown
missing: the role of each tap
listing needed: no

## G0273
unit: 273
purpose: Five-tap blur of a shadow map, weights from g_avSampleWeights, offsets from g_avSampleOffsets, writes the red channel only (ours: min_r). | confidence: high | because: ctab names g_avSampleOffsets/Weights/HiPass, tf0 2d fetches, single colour output, ours variant min_r
look: A softened shadow-map edge.
inputs: offsets c0-1, weights c16-17, tf0
system: unknown
missing: the role of each tap
listing needed: no

## G0274
unit: 274
purpose: Five-tap shadow-map blur with offsets and weights, two-channel (rg) output variant. | confidence: high | because: ctab names g_avSampleOffsets/Weights/HiPass, tf0 2d fetches, single colour output, ours variant min_rg
look: A softened shadow-map edge, two channels.
inputs: offsets c0-1, weights c16-17, tf0
system: unknown
missing: the role of each tap
listing needed: no

## G0275
unit: 275
purpose: Ten-tap shadow-map blur reading two source samplers (SourceTextureSampler0 and 1) with four offset registers and weights; the Multiple technique blurs a pair of maps. | confidence: high | because: ctab names g_avSampleOffsets/Weights/HiPass, tf0 2d fetches, single colour output, ours variant min_pair
look: Softened shadow maps (two sources).
inputs: offsets c0-3, weights c16-17, tf0 and tf1
system: unknown
missing: the role of each tap
listing needed: no

## G0276
unit: 276
purpose: Five-tap shadow-map blur writing all four channels (ours: min_rgba), technique T_ShadowMapBlur_Multiple. | confidence: medium | because: ctab names g_avSampleOffsets/Weights/HiPass, tf0 2d fetches, single colour output, ours variant min_rgba
look: A softened four-channel shadow map.
inputs: offsets c0-1, weights c16-17, tf0
system: unknown
missing: the role of each tap
listing needed: no

## G0277
unit: 277
purpose: High-pass filter of one source texture using the g_f4HiPass parameter, used by the HighPass techniques (T10, T11). | confidence: high | because: ctab names g_avSampleOffsets/Weights/HiPass, tf0 2d fetches, single colour output, ours variant highpass
look: Bright-pass step of a glow/bloom chain.
inputs: g_f4HiPass c42, tf0
system: unknown
missing: the role of each tap
listing needed: no

## G0278
unit: 278
purpose: Vertex shader stage for transparent anisotropic hair/cloth shading: transforms the vertex, computes lighting inputs from the diffuse light colour/vector arrays, eye position, fog distance, rim parameters and model alpha, and writes the interpolators; rigid (unskinned) vertex path. No pass binds it. | confidence: medium | because: ctab: g_f4DifLghCol/Vec, g_f4EyePos, g_f4FogDistance, g_fMdlAlpha; vfetch from fc95; ours variant base
look: Geometry placement plus lighting terms passed to the pixel stage.
inputs: constant table names as on the sheet (lights c0-c11, material colours c189-190, sky/ground c180-182, fog c195/c196, samplers per tex line); most fed by game code
system: unknown
missing: the listing, to confirm what each texture fetch contributes
listing needed: no

## G0279
unit: 279
purpose: Vertex shader stage for transparent anisotropic hair/cloth shading: transforms the vertex, computes lighting inputs from the diffuse light colour/vector arrays, eye position, fog distance, rim parameters and model alpha, and writes the interpolators; skinned (bone-palette) vertex path, the c76-138 bone constants; adds shadow-projection outputs (constants c68-69, c71). No pass binds it. | confidence: medium | because: ctab: g_f4DifLghCol/Vec, g_f4EyePos, g_f4FogDistance, g_fMdlAlpha; vfetch from fc95; ours variant skinned_shadow
look: Geometry placement plus lighting terms passed to the pixel stage.
inputs: constant table names as on the sheet (lights c0-c11, material colours c189-190, sky/ground c180-182, fog c195/c196, samplers per tex line); most fed by game code
system: unknown
missing: the listing, to confirm what each texture fetch contributes
listing needed: no

## G0280
unit: 280
purpose: Pixel shader (texture-sampling) stage for transparent anisotropic hair/cloth shading: sky/ground hemisphere ambient plus diffuse lights, material colours, fog colour, normal flip; base variant; one colour output. | confidence: medium | because: ctab: g_f3SkyCol/GroundCol/SkyDir, g_f4FogColor, g_f4MatDifCol; tex list tf1 2d tf9 2d tf8 2d tf13 cube tf0 2d tf15 2d; ours variant base
look: Lit, fogged character surface colour.
inputs: constant table names as on the sheet (lights c0-c11, material colours c189-190, sky/ground c180-182, fog c195/c196, samplers per tex line); most fed by game code
system: render100_shaders_materials
missing: the listing, to confirm what each texture fetch contributes
listing needed: no

## G0281
unit: 281
purpose: Pixel shader (texture-sampling) stage for transparent anisotropic hair/cloth shading: sky/ground hemisphere ambient plus diffuse lights, material colours, fog colour, normal flip; adds a shadow-map term (shadow params c166/c168-170, shadow sampler tf12); one colour output. | confidence: medium | because: ctab: g_f3SkyCol/GroundCol/SkyDir, g_f4FogColor, g_f4MatDifCol; tex list tf9 2d tf1 2d tf8 2d tf0 2d tf13 cube tf12 2d tf15 2d; ours variant shadow
look: Lit, fogged character surface colour.
inputs: constant table names as on the sheet (lights c0-c11, material colours c189-190, sky/ground c180-182, fog c195/c196, samplers per tex line); most fed by game code
system: render100_shaders_materials
missing: the listing, to confirm what each texture fetch contributes
listing needed: no

## G0282
unit: 282
purpose: Pixel shader (texture-sampling) stage for transparent anisotropic hair/cloth shading: sky/ground hemisphere ambient plus diffuse lights, material colours, fog colour, normal flip; the ss variant of ours (extra constants c243-244 and tf6; meaning not shown on sheet); one colour output. | confidence: medium | because: ctab: g_f3SkyCol/GroundCol/SkyDir, g_f4FogColor, g_f4MatDifCol; tex list tf6 2d tf9 2d tf8 2d tf0 2d tf15 2d tf1 2d; ours variant ss
look: Lit, fogged character surface colour.
inputs: constant table names as on the sheet (lights c0-c11, material colours c189-190, sky/ground c180-182, fog c195/c196, samplers per tex line); most fed by game code
system: render100_shaders_materials
missing: the listing, to confirm what each texture fetch contributes
listing needed: no

## G0283
unit: 283
purpose: Pixel shader (texture-sampling) stage for transparent anisotropic hair/cloth shading: sky/ground hemisphere ambient plus diffuse lights, material colours, fog colour, normal flip; adds a shadow-map term (shadow params c166/c168-170, shadow sampler tf12); the ss variant of ours (extra constants c243-244 and tf6; meaning not shown on sheet); one colour output. | confidence: medium | because: ctab: g_f3SkyCol/GroundCol/SkyDir, g_f4FogColor, g_f4MatDifCol; tex list tf6 2d tf12 2d tf8 2d tf0 2d tf9 2d tf15 2d tf1 2d; ours variant ss_shadow
look: Lit, fogged character surface colour.
inputs: constant table names as on the sheet (lights c0-c11, material colours c189-190, sky/ground c180-182, fog c195/c196, samplers per tex line); most fed by game code
system: render100_shaders_materials
missing: the listing, to confirm what each texture fetch contributes
listing needed: no

## G0284
unit: 284
purpose: Pixel shader (texture-sampling) stage for transparent anisotropic hair/cloth shading: sky/ground hemisphere ambient plus diffuse lights, material colours, fog colour, normal flip; blends a logo/decal texture layer (extra tf4/tf7); one colour output. Sheet notes REG-UNREAD c0: the game reads c0 where ours never does. | confidence: medium | because: ctab: g_f3SkyCol/GroundCol/SkyDir, g_f4FogColor, g_f4MatDifCol; tex list tf0 2d tf4 2d tf7 2d tf1 2d tf8 2d tf13 cube tf9 2d tf15 2d; ours variant logo
look: Lit, fogged character surface colour.
inputs: constant table names as on the sheet (lights c0-c11, material colours c189-190, sky/ground c180-182, fog c195/c196, samplers per tex line); most fed by game code
system: render100_shaders_materials
missing: the listing, to confirm what each texture fetch contributes
listing needed: no

## G0285
unit: 285
purpose: Pixel shader (texture-sampling) stage for transparent anisotropic hair/cloth shading: sky/ground hemisphere ambient plus diffuse lights, material colours, fog colour, normal flip; adds a shadow-map term (shadow params c166/c168-170, shadow sampler tf12); blends a logo/decal texture layer (extra tf4/tf7); one colour output. Sheet notes REG-UNREAD c0: the game reads c0 where ours never does. | confidence: medium | because: ctab: g_f3SkyCol/GroundCol/SkyDir, g_f4FogColor, g_f4MatDifCol; tex list tf0 2d tf4 2d tf7 2d tf1 2d tf12 2d tf8 2d tf13 cube tf15 2d; ours variant shadow_logo
look: Lit, fogged character surface colour.
inputs: constant table names as on the sheet (lights c0-c11, material colours c189-190, sky/ground c180-182, fog c195/c196, samplers per tex line); most fed by game code
system: render100_shaders_materials
missing: the listing, to confirm what each texture fetch contributes
listing needed: no

## G0286
unit: 286
purpose: Pixel shader (texture-sampling) stage for transparent anisotropic hair/cloth shading: sky/ground hemisphere ambient plus diffuse lights, material colours, fog colour, normal flip; blends a logo/decal texture layer (extra tf4/tf7); the ss variant of ours (extra constants c243-244 and tf6; meaning not shown on sheet); one colour output. | confidence: medium | because: ctab: g_f3SkyCol/GroundCol/SkyDir, g_f4FogColor, g_f4MatDifCol; tex list tf0 2d tf4 2d tf7 2d tf6 2d tf8 2d tf9 2d tf15 2d tf1 2d; ours variant ss_logo
look: Lit, fogged character surface colour.
inputs: constant table names as on the sheet (lights c0-c11, material colours c189-190, sky/ground c180-182, fog c195/c196, samplers per tex line); most fed by game code
system: render100_shaders_materials
missing: the listing, to confirm what each texture fetch contributes
listing needed: no

## G0287
unit: 287
purpose: Pixel shader (texture-sampling) stage for transparent anisotropic hair/cloth shading: sky/ground hemisphere ambient plus diffuse lights, material colours, fog colour, normal flip; adds a shadow-map term (shadow params c166/c168-170, shadow sampler tf12); blends a logo/decal texture layer (extra tf4/tf7); the ss variant of ours (extra constants c243-244 and tf6; meaning not shown on sheet); one colour output. | confidence: medium | because: ctab: g_f3SkyCol/GroundCol/SkyDir, g_f4FogColor, g_f4MatDifCol; tex list tf0 2d tf4 2d tf7 2d tf8 2d tf12 2d tf6 2d tf9 2d tf15 2d tf; ours variant ss_shadow_logo
look: Lit, fogged character surface colour.
inputs: constant table names as on the sheet (lights c0-c11, material colours c189-190, sky/ground c180-182, fog c195/c196, samplers per tex line); most fed by game code
system: render100_shaders_materials
missing: the listing, to confirm what each texture fetch contributes
listing needed: no

## G0288
unit: 288
purpose: Vertex shader stage for transparent anisotropic hair/cloth shading: transforms the vertex, computes lighting inputs from the diffuse light colour/vector arrays, eye position, fog distance, rim parameters and model alpha, and writes the interpolators; rigid (unskinned) vertex path; adds shadow-projection outputs (constants c68-69, c71); adds a screen-space conversion using g_f4ConvScreen c215. | confidence: medium | because: ctab: g_f4DifLghCol/Vec, g_f4EyePos, g_f4FogDistance, g_fMdlAlpha; vfetch from fc95; ours variant shadow_screen_convert
look: Geometry placement plus lighting terms passed to the pixel stage.
inputs: constant table names as on the sheet (lights c0-c11, material colours c189-190, sky/ground c180-182, fog c195/c196, samplers per tex line); most fed by game code
system: unknown
missing: the listing, to confirm what each texture fetch contributes
listing needed: no

## G0289
unit: 289
purpose: Vertex shader stage for transparent anisotropic hair/cloth shading: transforms the vertex, computes lighting inputs from the diffuse light colour/vector arrays, eye position, fog distance, rim parameters and model alpha, and writes the interpolators; skinned (bone-palette) vertex path, the c76-138 bone constants; adds a screen-space conversion using g_f4ConvScreen c215. | confidence: medium | because: ctab: g_f4DifLghCol/Vec, g_f4EyePos, g_f4FogDistance, g_fMdlAlpha; vfetch from fc95; ours variant skinned_screen_convert
look: Geometry placement plus lighting terms passed to the pixel stage.
inputs: constant table names as on the sheet (lights c0-c11, material colours c189-190, sky/ground c180-182, fog c195/c196, samplers per tex line); most fed by game code
system: unknown
missing: the listing, to confirm what each texture fetch contributes
listing needed: no

## G0290
unit: 290
purpose: Vertex shader stage for transparent anisotropic hair/cloth shading: transforms the vertex, computes lighting inputs from the diffuse light colour/vector arrays, eye position, fog distance, rim parameters and model alpha, and writes the interpolators; skinned (bone-palette) vertex path, the c76-138 bone constants; adds shadow-projection outputs (constants c68-69, c71); adds a screen-space conversion using g_f4ConvScreen c215. | confidence: medium | because: ctab: g_f4DifLghCol/Vec, g_f4EyePos, g_f4FogDistance, g_fMdlAlpha; vfetch from fc95; ours variant skinned_shadow_screen_convert
look: Geometry placement plus lighting terms passed to the pixel stage.
inputs: constant table names as on the sheet (lights c0-c11, material colours c189-190, sky/ground c180-182, fog c195/c196, samplers per tex line); most fed by game code
system: unknown
missing: the listing, to confirm what each texture fetch contributes
listing needed: no

## G0291
unit: 291
purpose: Pixel shader (texture-sampling) stage for transparent anisotropic hair/cloth shading: sky/ground hemisphere ambient plus diffuse lights, material colours, fog colour, normal flip; blends a logo/decal texture layer (extra tf4/tf7); debug build reading g_f4DebugPS0/1; one colour output. Sheet notes REG-UNREAD c0: the game reads c0 where ours never does. | confidence: medium | because: ctab: g_f3SkyCol/GroundCol/SkyDir, g_f4FogColor, g_f4MatDifCol; tex list tf0 2d tf4 2d tf7 2d tf1 2d tf15 2d tf8 2d tf13 cube tf9 2d; ours variant logo_debug
look: Lit, fogged character surface colour.
inputs: constant table names as on the sheet (lights c0-c11, material colours c189-190, sky/ground c180-182, fog c195/c196, samplers per tex line); most fed by game code
system: render100_shaders_materials
missing: the listing, to confirm what each texture fetch contributes
listing needed: no

## G0292
unit: 292
purpose: Pixel shader (texture-sampling) stage for transparent anisotropic hair/cloth shading: sky/ground hemisphere ambient plus diffuse lights, material colours, fog colour, normal flip; adds a shadow-map term (shadow params c166/c168-170, shadow sampler tf12); blends a logo/decal texture layer (extra tf4/tf7); debug build reading g_f4DebugPS0/1; one colour output. Sheet notes REG-UNREAD c0: the game reads c0 where ours never does. | confidence: medium | because: ctab: g_f3SkyCol/GroundCol/SkyDir, g_f4FogColor, g_f4MatDifCol; tex list tf0 2d tf4 2d tf7 2d tf9 2d tf1 2d tf8 2d tf12 2d tf13 cube ; ours variant shadow_logo_debug
look: Lit, fogged character surface colour.
inputs: constant table names as on the sheet (lights c0-c11, material colours c189-190, sky/ground c180-182, fog c195/c196, samplers per tex line); most fed by game code
system: render100_shaders_materials
missing: the listing, to confirm what each texture fetch contributes
listing needed: no

## G0293
unit: 293
purpose: Pixel shader (texture-sampling) stage for transparent anisotropic hair/cloth shading: sky/ground hemisphere ambient plus diffuse lights, material colours, fog colour, normal flip; blends a logo/decal texture layer (extra tf4/tf7); the ss variant of ours (extra constants c243-244 and tf6; meaning not shown on sheet); debug build reading g_f4DebugPS0/1; one colour output. | confidence: medium | because: ctab: g_f3SkyCol/GroundCol/SkyDir, g_f4FogColor, g_f4MatDifCol; tex list tf0 2d tf4 2d tf7 2d tf6 2d tf9 2d tf8 2d tf15 2d tf1 2d; ours variant ss_logo_debug
look: Lit, fogged character surface colour.
inputs: constant table names as on the sheet (lights c0-c11, material colours c189-190, sky/ground c180-182, fog c195/c196, samplers per tex line); most fed by game code
system: render100_shaders_materials
missing: the listing, to confirm what each texture fetch contributes
listing needed: no

## G0294
unit: 294
purpose: Pixel shader (texture-sampling) stage for transparent anisotropic hair/cloth shading: sky/ground hemisphere ambient plus diffuse lights, material colours, fog colour, normal flip; adds a shadow-map term (shadow params c166/c168-170, shadow sampler tf12); blends a logo/decal texture layer (extra tf4/tf7); the ss variant of ours (extra constants c243-244 and tf6; meaning not shown on sheet); debug build reading g_f4DebugPS0/1; one colour output. | confidence: medium | because: ctab: g_f3SkyCol/GroundCol/SkyDir, g_f4FogColor, g_f4MatDifCol; tex list tf0 2d tf4 2d tf7 2d tf6 2d tf9 2d tf12 2d tf8 2d tf15 2d tf; ours variant ss_shadow_logo_debug
look: Lit, fogged character surface colour.
inputs: constant table names as on the sheet (lights c0-c11, material colours c189-190, sky/ground c180-182, fog c195/c196, samplers per tex line); most fed by game code
system: render100_shaders_materials
missing: the listing, to confirm what each texture fetch contributes
listing needed: no

## G0295
unit: 295
purpose: Pixel shader (texture-sampling) stage for transparent anisotropic hair/cloth shading: sky/ground hemisphere ambient plus diffuse lights, material colours, fog colour, normal flip; blends a camouflage texture set (extra tf2/tf14, constants c16-31); one colour output. No pass binds it. | confidence: medium | because: ctab: g_f3SkyCol/GroundCol/SkyDir, g_f4FogColor, g_f4MatDifCol; tex list tf7 2d tf0 2d tf4 2d tf14 2d tf2 2d tf1 2d tf8 2d tf9 2d tf1; ours variant camo
look: Lit, fogged character surface colour.
inputs: constant table names as on the sheet (lights c0-c11, material colours c189-190, sky/ground c180-182, fog c195/c196, samplers per tex line); most fed by game code
system: render100_shaders_materials
missing: the listing, to confirm what each texture fetch contributes
listing needed: no

## G0296
unit: 296
purpose: Pixel shader (texture-sampling) stage for transparent anisotropic hair/cloth shading: sky/ground hemisphere ambient plus diffuse lights, material colours, fog colour, normal flip; adds a shadow-map term (shadow params c166/c168-170, shadow sampler tf12); blends a camouflage texture set (extra tf2/tf14, constants c16-31); one colour output. | confidence: medium | because: ctab: g_f3SkyCol/GroundCol/SkyDir, g_f4FogColor, g_f4MatDifCol; tex list tf7 2d tf0 2d tf4 2d tf14 2d tf2 2d tf9 2d tf1 2d tf12 2d tf; ours variant shadow_camo
look: Lit, fogged character surface colour.
inputs: constant table names as on the sheet (lights c0-c11, material colours c189-190, sky/ground c180-182, fog c195/c196, samplers per tex line); most fed by game code
system: render100_shaders_materials
missing: the listing, to confirm what each texture fetch contributes
listing needed: no

## G0297
unit: 297
purpose: Pixel shader (texture-sampling) stage for transparent anisotropic hair/cloth shading: sky/ground hemisphere ambient plus diffuse lights, material colours, fog colour, normal flip; blends a camouflage texture set (extra tf2/tf14, constants c16-31); the ss variant of ours (extra constants c243-244 and tf6; meaning not shown on sheet); one colour output. No pass binds it. | confidence: medium | because: ctab: g_f3SkyCol/GroundCol/SkyDir, g_f4FogColor, g_f4MatDifCol; tex list tf7 2d tf0 2d tf4 2d tf14 2d tf2 2d tf6 2d tf8 2d tf9 2d tf1; ours variant ss_camo
look: Lit, fogged character surface colour.
inputs: constant table names as on the sheet (lights c0-c11, material colours c189-190, sky/ground c180-182, fog c195/c196, samplers per tex line); most fed by game code
system: render100_shaders_materials
missing: the listing, to confirm what each texture fetch contributes
listing needed: no

## G0298
unit: 298
purpose: Pixel shader (texture-sampling) stage for transparent anisotropic hair/cloth shading: sky/ground hemisphere ambient plus diffuse lights, material colours, fog colour, normal flip; adds a shadow-map term (shadow params c166/c168-170, shadow sampler tf12); blends a camouflage texture set (extra tf2/tf14, constants c16-31); the ss variant of ours (extra constants c243-244 and tf6; meaning not shown on sheet); one colour output. | confidence: medium | because: ctab: g_f3SkyCol/GroundCol/SkyDir, g_f4FogColor, g_f4MatDifCol; tex list tf7 2d tf0 2d tf4 2d tf14 2d tf2 2d tf8 2d tf12 2d tf6 2d tf; ours variant ss_shadow_camo
look: Lit, fogged character surface colour.
inputs: constant table names as on the sheet (lights c0-c11, material colours c189-190, sky/ground c180-182, fog c195/c196, samplers per tex line); most fed by game code
system: render100_shaders_materials
missing: the listing, to confirm what each texture fetch contributes
listing needed: no

## G0299
unit: 299
purpose: Pixel shader (texture-sampling) stage for transparent anisotropic hair/cloth shading: sky/ground hemisphere ambient plus diffuse lights, material colours, fog colour, normal flip; blends a camouflage texture set (extra tf2/tf14, constants c16-31); debug build reading g_f4DebugPS0/1; one colour output. | confidence: medium | because: ctab: g_f3SkyCol/GroundCol/SkyDir, g_f4FogColor, g_f4MatDifCol; tex list tf7 2d tf0 2d tf4 2d tf14 2d tf2 2d tf1 2d tf15 2d tf8 2d tf; ours variant camo_debug
look: Lit, fogged character surface colour.
inputs: constant table names as on the sheet (lights c0-c11, material colours c189-190, sky/ground c180-182, fog c195/c196, samplers per tex line); most fed by game code
system: render100_shaders_materials
missing: the listing, to confirm what each texture fetch contributes
listing needed: no

## G0300
unit: 300
purpose: Pixel shader (texture-sampling) stage for transparent anisotropic hair/cloth shading: sky/ground hemisphere ambient plus diffuse lights, material colours, fog colour, normal flip; adds a shadow-map term (shadow params c166/c168-170, shadow sampler tf12); blends a camouflage texture set (extra tf2/tf14, constants c16-31); debug build reading g_f4DebugPS0/1; one colour output. | confidence: medium | because: ctab: g_f3SkyCol/GroundCol/SkyDir, g_f4FogColor, g_f4MatDifCol; tex list tf7 2d tf0 2d tf4 2d tf14 2d tf2 2d tf1 2d tf15 2d tf8 2d tf; ours variant shadow_camo_debug
look: Lit, fogged character surface colour.
inputs: constant table names as on the sheet (lights c0-c11, material colours c189-190, sky/ground c180-182, fog c195/c196, samplers per tex line); most fed by game code
system: render100_shaders_materials
missing: the listing, to confirm what each texture fetch contributes
listing needed: no


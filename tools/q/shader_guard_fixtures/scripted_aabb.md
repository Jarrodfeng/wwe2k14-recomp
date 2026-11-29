## G0361
unit: 361
purpose: Pixel shader of yCh_Reflect, variant cube_specular_env_light_camo_debug: lit diffuse surface (texture sampling, GPU pixel shader work) with normal map, mask, noise tiling, sky/ground light and fog; adds cube specular map, environment light cube, camo/colour-change masks (SampCCMask0-3), debug-colour constants. | confidence: medium | because: ctab has diffuse light colour/vector arrays, sky/ground colour, fog colour and samplers for diffuse/normal/mask/noise; single colour target; our variant is yCh_Reflect/cube_specular_env_light_camo_debug/PS
look: Lit, fogged surface with recoloured camo/colour-change regions.
inputs: diffuse light colours/vectors, key light, material ambient/diffuse colour, sky/ground colour, fog colour, noise tile, normal flip, samplers per the ctab sampler list
system: render100_shaders_materials
missing: which game material record feeds the effect-specific constants
listing needed: no

## G0362
unit: 362
purpose: Pixel shader of yCh_Reflect, variant cube_specular_shadow_env_light_camo_debug: lit diffuse surface (texture sampling, GPU pixel shader work) with normal map, mask, noise tiling, sky/ground light and fog; adds cube specular map, environment light cube, shadow-map lookup, camo/colour-change masks (SampCCMask0-3), debug-colour constants. | confidence: medium | because: ctab has diffuse light colour/vector arrays, sky/ground colour, fog colour and samplers for diffuse/normal/mask/noise; single colour target; our variant is yCh_Reflect/cube_specular_shadow_env_light_camo_debug/PS
look: Lit, fogged surface with recoloured camo/colour-change regions with shadow darkening.
inputs: diffuse light colours/vectors, key light, material ambient/diffuse colour, sky/ground colour, fog colour, noise tile, normal flip, samplers per the ctab sampler list
system: render100_shaders_materials
missing: which game material record feeds the effect-specific constants
listing needed: no

## G0363
unit: 363
purpose: Pixel shader of yCh_Reflect, variant env_light_camo_debug: lit diffuse surface (texture sampling, GPU pixel shader work) with normal map, mask, noise tiling, sky/ground light and fog; adds environment light cube, camo/colour-change masks (SampCCMask0-3), debug-colour constants. | confidence: medium | because: ctab has diffuse light colour/vector arrays, sky/ground colour, fog colour and samplers for diffuse/normal/mask/noise; single colour target; our variant is yCh_Reflect/env_light_camo_debug/PS
look: Lit, fogged surface with recoloured camo/colour-change regions.
inputs: diffuse light colours/vectors, key light, material ambient/diffuse colour, sky/ground colour, fog colour, noise tile, normal flip, samplers per the ctab sampler list
system: render100_shaders_materials
missing: which game material record feeds the effect-specific constants
listing needed: no

## G0364
unit: 364
purpose: Pixel shader of yCh_Reflect, variant shadow_env_light_camo_debug: lit diffuse surface (texture sampling, GPU pixel shader work) with normal map, mask, noise tiling, sky/ground light and fog; adds environment light cube, shadow-map lookup, camo/colour-change masks (SampCCMask0-3), debug-colour constants. | confidence: medium | because: ctab has diffuse light colour/vector arrays, sky/ground colour, fog colour and samplers for diffuse/normal/mask/noise; single colour target; our variant is yCh_Reflect/shadow_env_light_camo_debug/PS
look: Lit, fogged surface with recoloured camo/colour-change regions with shadow darkening.
inputs: diffuse light colours/vectors, key light, material ambient/diffuse colour, sky/ground colour, fog colour, noise tile, normal flip, samplers per the ctab sampler list
system: render100_shaders_materials
missing: which game material record feeds the effect-specific constants
listing needed: no

## G0365
unit: 365
purpose: Vertex shader of yCh_TransTiling, variant shadow_view_normal (shadow-pass, view-space normal): transforms vertices and writes the interpolators for the pixel stage, using the light, eye-position, fog-distance and rim-light constants. | confidence: medium | because: ctab holds the diffuse light colour/vector arrays, eye position c72, fog distance c196, rim-light depth c162; no samplers; vertex fetch via fc95; our variant name is yCh_TransTiling/shadow_view_normal/VS; sheet says no pass picks it
look: Positions the mesh and passes lighting/fog/normal data to the pixel stage.
inputs: light colours/vectors (c0, c8), eye position (c72), fog distance (c196), rim-light params, model alpha, matrices via dynamic constant reads; mesh vertex fetch fc95
system: unknown
missing: which game material record feeds the effect-specific constants
listing needed: no

## G0366
unit: 366
purpose: Vertex shader of yCh_TransTiling, variant skinned_view_normal (skinned, view-space normal): transforms vertices and writes the interpolators for the pixel stage, using the light, eye-position, fog-distance and rim-light constants. | confidence: medium | because: ctab holds the diffuse light colour/vector arrays, eye position c72, fog distance c196, rim-light depth c162; no samplers; vertex fetch via fc95; our variant name is yCh_TransTiling/skinned_view_normal/VS
look: Positions the mesh and passes lighting/fog/normal data to the pixel stage with bone skinning.
inputs: light colours/vectors (c0, c8), eye position (c72), fog distance (c196), rim-light params, model alpha, matrices via dynamic constant reads; mesh vertex fetch fc95
system: unknown
missing: which game material record feeds the effect-specific constants
listing needed: no

## G0367
unit: 367
purpose: Vertex shader of yCh_TransTiling, variant skinned_shadow_view_normal (skinned, shadow-pass, view-space normal): transforms vertices and writes the interpolators for the pixel stage, using the light, eye-position, fog-distance and rim-light constants. | confidence: medium | because: ctab holds the diffuse light colour/vector arrays, eye position c72, fog distance c196, rim-light depth c162; no samplers; vertex fetch via fc95; our variant name is yCh_TransTiling/skinned_shadow_view_normal/VS; sheet says no pass picks it
look: Positions the mesh and passes lighting/fog/normal data to the pixel stage with bone skinning.
inputs: light colours/vectors (c0, c8), eye position (c72), fog distance (c196), rim-light params, model alpha, matrices via dynamic constant reads; mesh vertex fetch fc95
system: unknown
missing: which game material record feeds the effect-specific constants
listing needed: no

## G0368
unit: 368
purpose: Pixel shader of yCh_TransTiling, variant cube_specular: lit diffuse surface (texture sampling, GPU pixel shader work) with normal map, mask, noise tiling, sky/ground light and fog; adds cube specular map. | confidence: medium | because: ctab has diffuse light colour/vector arrays, sky/ground colour, fog colour and samplers for diffuse/normal/mask/noise; single colour target; our variant is yCh_TransTiling/cube_specular/PS
look: Lit, fogged surface.
inputs: diffuse light colours/vectors, key light, material ambient/diffuse colour, sky/ground colour, fog colour, noise tile, normal flip, samplers per the ctab sampler list
system: render100_shaders_materials
missing: which game material record feeds the effect-specific constants
listing needed: no

## G0369
unit: 369
purpose: Pixel shader of yCh_TransTiling, variant cube_specular_shadow: lit diffuse surface (texture sampling, GPU pixel shader work) with normal map, mask, noise tiling, sky/ground light and fog; adds cube specular map, shadow-map lookup. | confidence: medium | because: ctab has diffuse light colour/vector arrays, sky/ground colour, fog colour and samplers for diffuse/normal/mask/noise; single colour target; our variant is yCh_TransTiling/cube_specular_shadow/PS; sheet says no pass picks it
look: Lit, fogged surface with shadow darkening.
inputs: diffuse light colours/vectors, key light, material ambient/diffuse colour, sky/ground colour, fog colour, noise tile, normal flip, samplers per the ctab sampler list
system: render100_shaders_materials
missing: which game material record feeds the effect-specific constants
listing needed: no

## G0370
unit: 370
purpose: Pixel shader of yCh_TransTiling, variant base: lit diffuse surface (texture sampling, GPU pixel shader work) with normal map, mask, noise tiling, sky/ground light and fog; adds nothing extra (base). | confidence: medium | because: ctab has diffuse light colour/vector arrays, sky/ground colour, fog colour and samplers for diffuse/normal/mask/noise; single colour target; our variant is yCh_TransTiling/base/PS
look: Lit, fogged surface.
inputs: diffuse light colours/vectors, key light, material ambient/diffuse colour, sky/ground colour, fog colour, noise tile, normal flip, samplers per the ctab sampler list
system: render100_shaders_materials
missing: which game material record feeds the effect-specific constants
listing needed: no

## G0371
unit: 371
purpose: Pixel shader of yCh_TransTiling, variant shadow: lit diffuse surface (texture sampling, GPU pixel shader work) with normal map, mask, noise tiling, sky/ground light and fog; adds shadow-map lookup. | confidence: medium | because: ctab has diffuse light colour/vector arrays, sky/ground colour, fog colour and samplers for diffuse/normal/mask/noise; single colour target; our variant is yCh_TransTiling/shadow/PS; sheet says no pass picks it
look: Lit, fogged surface with shadow darkening.
inputs: diffuse light colours/vectors, key light, material ambient/diffuse colour, sky/ground colour, fog colour, noise tile, normal flip, samplers per the ctab sampler list
system: render100_shaders_materials
missing: which game material record feeds the effect-specific constants
listing needed: no

## G0372
unit: 372
purpose: Pixel shader of yCh_TransTiling, variant cube_specular_env_light: lit diffuse surface (texture sampling, GPU pixel shader work) with normal map, mask, noise tiling, sky/ground light and fog; adds cube specular map, environment light cube. | confidence: medium | because: ctab has diffuse light colour/vector arrays, sky/ground colour, fog colour and samplers for diffuse/normal/mask/noise; single colour target; our variant is yCh_TransTiling/cube_specular_env_light/PS
look: Lit, fogged surface.
inputs: diffuse light colours/vectors, key light, material ambient/diffuse colour, sky/ground colour, fog colour, noise tile, normal flip, samplers per the ctab sampler list
system: render100_shaders_materials
missing: which game material record feeds the effect-specific constants
listing needed: no

## G0373
unit: 373
purpose: Pixel shader of yCh_TransTiling, variant cube_specular_shadow_env_light: lit diffuse surface (texture sampling, GPU pixel shader work) with normal map, mask, noise tiling, sky/ground light and fog; adds cube specular map, environment light cube, shadow-map lookup. | confidence: medium | because: ctab has diffuse light colour/vector arrays, sky/ground colour, fog colour and samplers for diffuse/normal/mask/noise; single colour target; our variant is yCh_TransTiling/cube_specular_shadow_env_light/PS; sheet says no pass picks it
look: Lit, fogged surface with shadow darkening.
inputs: diffuse light colours/vectors, key light, material ambient/diffuse colour, sky/ground colour, fog colour, noise tile, normal flip, samplers per the ctab sampler list
system: render100_shaders_materials
missing: which game material record feeds the effect-specific constants
listing needed: no

## G0374
unit: 374
purpose: Pixel shader of yCh_TransTiling, variant env_light: lit diffuse surface (texture sampling, GPU pixel shader work) with normal map, mask, noise tiling, sky/ground light and fog; adds environment light cube. | confidence: medium | because: ctab has diffuse light colour/vector arrays, sky/ground colour, fog colour and samplers for diffuse/normal/mask/noise; single colour target; our variant is yCh_TransTiling/env_light/PS
look: Lit, fogged surface.
inputs: diffuse light colours/vectors, key light, material ambient/diffuse colour, sky/ground colour, fog colour, noise tile, normal flip, samplers per the ctab sampler list
system: render100_shaders_materials
missing: which game material record feeds the effect-specific constants
listing needed: no

## G0375
unit: 375
purpose: Pixel shader of yCh_TransTiling, variant shadow_env_light: lit diffuse surface (texture sampling, GPU pixel shader work) with normal map, mask, noise tiling, sky/ground light and fog; adds environment light cube, shadow-map lookup. | confidence: medium | because: ctab has diffuse light colour/vector arrays, sky/ground colour, fog colour and samplers for diffuse/normal/mask/noise; single colour target; our variant is yCh_TransTiling/shadow_env_light/PS; sheet says no pass picks it
look: Lit, fogged surface with shadow darkening.
inputs: diffuse light colours/vectors, key light, material ambient/diffuse colour, sky/ground colour, fog colour, noise tile, normal flip, samplers per the ctab sampler list
system: render100_shaders_materials
missing: which game material record feeds the effect-specific constants
listing needed: no

## G0376
unit: 376
purpose: Pixel shader of yCh_TransTiling, variant cube_specular_logo: lit diffuse surface (texture sampling, GPU pixel shader work) with normal map, mask, noise tiling, sky/ground light and fog; adds cube specular map, logo texture overlays (SampLogo0/1). | confidence: medium | because: ctab has diffuse light colour/vector arrays, sky/ground colour, fog colour and samplers for diffuse/normal/mask/noise; single colour target; our variant is yCh_TransTiling/cube_specular_logo/PS
look: Lit, fogged surface with logo prints.
inputs: diffuse light colours/vectors, key light, material ambient/diffuse colour, sky/ground colour, fog colour, noise tile, normal flip, samplers per the ctab sampler list
system: render100_shaders_materials
missing: which game material record feeds the effect-specific constants
listing needed: no

## G0377
unit: 377
purpose: Pixel shader of yCh_TransTiling, variant cube_specular_shadow_logo: lit diffuse surface (texture sampling, GPU pixel shader work) with normal map, mask, noise tiling, sky/ground light and fog; adds cube specular map, shadow-map lookup, logo texture overlays (SampLogo0/1). | confidence: medium | because: ctab has diffuse light colour/vector arrays, sky/ground colour, fog colour and samplers for diffuse/normal/mask/noise; single colour target; our variant is yCh_TransTiling/cube_specular_shadow_logo/PS; sheet says no pass picks it
look: Lit, fogged surface with logo prints with shadow darkening.
inputs: diffuse light colours/vectors, key light, material ambient/diffuse colour, sky/ground colour, fog colour, noise tile, normal flip, samplers per the ctab sampler list
system: render100_shaders_materials
missing: which game material record feeds the effect-specific constants
listing needed: no

## G0378
unit: 378
purpose: Pixel shader of yCh_TransTiling, variant logo: lit diffuse surface (texture sampling, GPU pixel shader work) with normal map, mask, noise tiling, sky/ground light and fog; adds logo texture overlays (SampLogo0/1). | confidence: medium | because: ctab has diffuse light colour/vector arrays, sky/ground colour, fog colour and samplers for diffuse/normal/mask/noise; single colour target; our variant is yCh_TransTiling/logo/PS
look: Lit, fogged surface with logo prints.
inputs: diffuse light colours/vectors, key light, material ambient/diffuse colour, sky/ground colour, fog colour, noise tile, normal flip, samplers per the ctab sampler list
system: render100_shaders_materials
missing: which game material record feeds the effect-specific constants
listing needed: no

## G0379
unit: 379
purpose: Pixel shader of yCh_TransTiling, variant shadow_logo: lit diffuse surface (texture sampling, GPU pixel shader work) with normal map, mask, noise tiling, sky/ground light and fog; adds shadow-map lookup, logo texture overlays (SampLogo0/1). | confidence: medium | because: ctab has diffuse light colour/vector arrays, sky/ground colour, fog colour and samplers for diffuse/normal/mask/noise; single colour target; our variant is yCh_TransTiling/shadow_logo/PS; sheet says no pass picks it
look: Lit, fogged surface with logo prints with shadow darkening.
inputs: diffuse light colours/vectors, key light, material ambient/diffuse colour, sky/ground colour, fog colour, noise tile, normal flip, samplers per the ctab sampler list
system: render100_shaders_materials
missing: which game material record feeds the effect-specific constants
listing needed: no

## G0380
unit: 380
purpose: Pixel shader of yCh_TransTiling, variant cube_specular_env_light_logo: lit diffuse surface (texture sampling, GPU pixel shader work) with normal map, mask, noise tiling, sky/ground light and fog; adds cube specular map, environment light cube, logo texture overlays (SampLogo0/1). | confidence: medium | because: ctab has diffuse light colour/vector arrays, sky/ground colour, fog colour and samplers for diffuse/normal/mask/noise; single colour target; our variant is yCh_TransTiling/cube_specular_env_light_logo/PS
look: Lit, fogged surface with logo prints.
inputs: diffuse light colours/vectors, key light, material ambient/diffuse colour, sky/ground colour, fog colour, noise tile, normal flip, samplers per the ctab sampler list
system: render100_shaders_materials
missing: which game material record feeds the effect-specific constants
listing needed: no

## G0381
unit: 381
purpose: Pixel shader of yCh_TransTiling, variant cube_specular_shadow_env_light_logo: lit diffuse surface (texture sampling, GPU pixel shader work) with normal map, mask, noise tiling, sky/ground light and fog; adds cube specular map, environment light cube, shadow-map lookup, logo texture overlays (SampLogo0/1). | confidence: medium | because: ctab has diffuse light colour/vector arrays, sky/ground colour, fog colour and samplers for diffuse/normal/mask/noise; single colour target; our variant is yCh_TransTiling/cube_specular_shadow_env_light_logo/PS; sheet says no pass picks it
look: Lit, fogged surface with logo prints with shadow darkening.
inputs: diffuse light colours/vectors, key light, material ambient/diffuse colour, sky/ground colour, fog colour, noise tile, normal flip, samplers per the ctab sampler list
system: render100_shaders_materials
missing: which game material record feeds the effect-specific constants
listing needed: no

## G0382
unit: 382
purpose: Pixel shader of yCh_TransTiling, variant env_light_logo: lit diffuse surface (texture sampling, GPU pixel shader work) with normal map, mask, noise tiling, sky/ground light and fog; adds environment light cube, logo texture overlays (SampLogo0/1). | confidence: medium | because: ctab has diffuse light colour/vector arrays, sky/ground colour, fog colour and samplers for diffuse/normal/mask/noise; single colour target; our variant is yCh_TransTiling/env_light_logo/PS
look: Lit, fogged surface with logo prints.
inputs: diffuse light colours/vectors, key light, material ambient/diffuse colour, sky/ground colour, fog colour, noise tile, normal flip, samplers per the ctab sampler list
system: render100_shaders_materials
missing: which game material record feeds the effect-specific constants
listing needed: no

## G0383
unit: 383
purpose: Pixel shader of yCh_TransTiling, variant shadow_env_light_logo: lit diffuse surface (texture sampling, GPU pixel shader work) with normal map, mask, noise tiling, sky/ground light and fog; adds environment light cube, shadow-map lookup, logo texture overlays (SampLogo0/1). | confidence: medium | because: ctab has diffuse light colour/vector arrays, sky/ground colour, fog colour and samplers for diffuse/normal/mask/noise; single colour target; our variant is yCh_TransTiling/shadow_env_light_logo/PS; sheet says no pass picks it
look: Lit, fogged surface with logo prints with shadow darkening.
inputs: diffuse light colours/vectors, key light, material ambient/diffuse colour, sky/ground colour, fog colour, noise tile, normal flip, samplers per the ctab sampler list
system: render100_shaders_materials
missing: which game material record feeds the effect-specific constants
listing needed: no

## G0384
unit: 384
purpose: Pixel shader of yCh_TransTiling, variant cube_specular_logo_debug: lit diffuse surface (texture sampling, GPU pixel shader work) with normal map, mask, noise tiling, sky/ground light and fog; adds cube specular map, logo texture overlays (SampLogo0/1), debug-colour constants. | confidence: medium | because: ctab has diffuse light colour/vector arrays, sky/ground colour, fog colour and samplers for diffuse/normal/mask/noise; single colour target; our variant is yCh_TransTiling/cube_specular_logo_debug/PS
look: Lit, fogged surface with logo prints.
inputs: diffuse light colours/vectors, key light, material ambient/diffuse colour, sky/ground colour, fog colour, noise tile, normal flip, samplers per the ctab sampler list
system: render100_shaders_materials
missing: which game material record feeds the effect-specific constants
listing needed: no

## G0385
unit: 385
purpose: Pixel shader of yCh_TransTiling, variant cube_specular_shadow_logo_debug: lit diffuse surface (texture sampling, GPU pixel shader work) with normal map, mask, noise tiling, sky/ground light and fog; adds cube specular map, shadow-map lookup, logo texture overlays (SampLogo0/1), debug-colour constants. | confidence: medium | because: ctab has diffuse light colour/vector arrays, sky/ground colour, fog colour and samplers for diffuse/normal/mask/noise; single colour target; our variant is yCh_TransTiling/cube_specular_shadow_logo_debug/PS; sheet says no pass picks it
look: Lit, fogged surface with logo prints with shadow darkening.
inputs: diffuse light colours/vectors, key light, material ambient/diffuse colour, sky/ground colour, fog colour, noise tile, normal flip, samplers per the ctab sampler list
system: render100_shaders_materials
missing: which game material record feeds the effect-specific constants
listing needed: no

## G0386
unit: 386
purpose: Pixel shader of yCh_TransTiling, variant logo_debug: lit diffuse surface (texture sampling, GPU pixel shader work) with normal map, mask, noise tiling, sky/ground light and fog; adds logo texture overlays (SampLogo0/1), debug-colour constants. | confidence: medium | because: ctab has diffuse light colour/vector arrays, sky/ground colour, fog colour and samplers for diffuse/normal/mask/noise; single colour target; our variant is yCh_TransTiling/logo_debug/PS
look: Lit, fogged surface with logo prints.
inputs: diffuse light colours/vectors, key light, material ambient/diffuse colour, sky/ground colour, fog colour, noise tile, normal flip, samplers per the ctab sampler list
system: render100_shaders_materials
missing: which game material record feeds the effect-specific constants
listing needed: no

## G0387
unit: 387
purpose: Pixel shader of yCh_TransTiling, variant shadow_logo_debug: lit diffuse surface (texture sampling, GPU pixel shader work) with normal map, mask, noise tiling, sky/ground light and fog; adds shadow-map lookup, logo texture overlays (SampLogo0/1), debug-colour constants. | confidence: medium | because: ctab has diffuse light colour/vector arrays, sky/ground colour, fog colour and samplers for diffuse/normal/mask/noise; single colour target; our variant is yCh_TransTiling/shadow_logo_debug/PS; sheet says no pass picks it
look: Lit, fogged surface with logo prints with shadow darkening.
inputs: diffuse light colours/vectors, key light, material ambient/diffuse colour, sky/ground colour, fog colour, noise tile, normal flip, samplers per the ctab sampler list
system: render100_shaders_materials
missing: which game material record feeds the effect-specific constants
listing needed: no

## G0388
unit: 388
purpose: Pixel shader of yCh_TransTiling, variant cube_specular_env_light_logo_debug: lit diffuse surface (texture sampling, GPU pixel shader work) with normal map, mask, noise tiling, sky/ground light and fog; adds cube specular map, environment light cube, logo texture overlays (SampLogo0/1), debug-colour constants. | confidence: medium | because: ctab has diffuse light colour/vector arrays, sky/ground colour, fog colour and samplers for diffuse/normal/mask/noise; single colour target; our variant is yCh_TransTiling/cube_specular_env_light_logo_debug/PS
look: Lit, fogged surface with logo prints.
inputs: diffuse light colours/vectors, key light, material ambient/diffuse colour, sky/ground colour, fog colour, noise tile, normal flip, samplers per the ctab sampler list
system: render100_shaders_materials
missing: which game material record feeds the effect-specific constants
listing needed: no

## G0389
unit: 389
purpose: Pixel shader of yCh_TransTiling, variant cube_specular_shadow_env_light_logo_debug: lit diffuse surface (texture sampling, GPU pixel shader work) with normal map, mask, noise tiling, sky/ground light and fog; adds cube specular map, environment light cube, shadow-map lookup, logo texture overlays (SampLogo0/1), debug-colour constants. | confidence: medium | because: ctab has diffuse light colour/vector arrays, sky/ground colour, fog colour and samplers for diffuse/normal/mask/noise; single colour target; our variant is yCh_TransTiling/cube_specular_shadow_env_light_logo_debug/PS; sheet says no pass picks it
look: Lit, fogged surface with logo prints with shadow darkening.
inputs: diffuse light colours/vectors, key light, material ambient/diffuse colour, sky/ground colour, fog colour, noise tile, normal flip, samplers per the ctab sampler list
system: render100_shaders_materials
missing: which game material record feeds the effect-specific constants
listing needed: no

## G0390
unit: 390
purpose: Pixel shader of yCh_TransTiling, variant env_light_logo_debug: lit diffuse surface (texture sampling, GPU pixel shader work) with normal map, mask, noise tiling, sky/ground light and fog; adds environment light cube, logo texture overlays (SampLogo0/1), debug-colour constants. | confidence: medium | because: ctab has diffuse light colour/vector arrays, sky/ground colour, fog colour and samplers for diffuse/normal/mask/noise; single colour target; our variant is yCh_TransTiling/env_light_logo_debug/PS
look: Lit, fogged surface with logo prints.
inputs: diffuse light colours/vectors, key light, material ambient/diffuse colour, sky/ground colour, fog colour, noise tile, normal flip, samplers per the ctab sampler list
system: render100_shaders_materials
missing: which game material record feeds the effect-specific constants
listing needed: no


## G0451
unit: 451
purpose: Pixel shader for translucent colour-change cloth (yCh_cloth_trans): samples diffuse and normal-fx maps, lights with sky/ground colour plus cube-light and rim-light maps, applies fog colour and writes one colour. Variant features: four colour-change mask maps (g_mSampCCMask0-3); multi-light form (g_f4DifLghCol/Vec arrays). | confidence: medium | because: constant names (g_f3SkyCol, g_f4DifLghVec, g_f4FogColor, g_f4MatDifCol) plus the texture sampler list (GPU texture fetches) and a single colour output with no kill
look: lit surface colour of a wrestler's clothing with ambient, light, rim and fog; the variant differs by the extras listed
inputs: light colours/vectors, sky/ground/ambient colours, material ambient/diffuse, fog colour, noise tile, normal flip, and the per-material maps in the sampler list; setters not re-checked per register
system: render100_shaders_materials
missing: the setters line per register and what the HdLig / Level constants hold
listing needed: no

## G0452
unit: 452
purpose: Pixel shader for translucent colour-change cloth (yCh_cloth_trans): samples diffuse and normal-fx maps, lights with sky/ground colour plus cube-light and rim-light maps, applies fog colour and writes one colour. Variant features: four colour-change mask maps (g_mSampCCMask0-3); multi-light form (g_f4DifLghCol/Vec arrays); a shadow-map tap (tf12). | confidence: medium | because: constant names (g_f3SkyCol, g_f4DifLghVec, g_f4FogColor, g_f4MatDifCol) plus the texture sampler list (GPU texture fetches) and a single colour output with no kill
look: lit surface colour of a wrestler's clothing with ambient, light, rim and fog; the variant differs by the extras listed
inputs: light colours/vectors, sky/ground/ambient colours, material ambient/diffuse, fog colour, noise tile, normal flip, and the per-material maps in the sampler list; setters not re-checked per register
system: render100_shaders_materials
missing: the setters line per register and what the HdLig / Level constants hold
listing needed: no

## G0453
unit: 453
purpose: Pixel shader for translucent colour-change cloth (yCh_cloth_trans): samples diffuse and normal-fx maps, lights with sky/ground colour plus cube-light and rim-light maps, applies fog colour and writes one colour. Variant features: four colour-change mask maps (g_mSampCCMask0-3); debug constants (g_f4DebugPS0/1); specular cube light map (key-light form). | confidence: medium | because: constant names (g_f3SkyCol, g_f4DifLghVec, g_f4FogColor, g_f4MatDifCol) plus the texture sampler list (GPU texture fetches) and a single colour output with no kill
look: lit surface colour of a wrestler's clothing with ambient, light, rim and fog; the variant differs by the extras listed
inputs: light colours/vectors, sky/ground/ambient colours, material ambient/diffuse, fog colour, noise tile, normal flip, and the per-material maps in the sampler list; setters not re-checked per register
system: render100_shaders_materials
missing: the setters line per register and what the HdLig / Level constants hold
listing needed: no

## G0454
unit: 454
purpose: Pixel shader for translucent colour-change cloth (yCh_cloth_trans): samples diffuse and normal-fx maps, lights with sky/ground colour plus cube-light and rim-light maps, applies fog colour and writes one colour. Variant features: four colour-change mask maps (g_mSampCCMask0-3); debug constants (g_f4DebugPS0/1); specular cube light map (key-light form); a shadow-map tap (tf12). | confidence: medium | because: constant names (g_f3SkyCol, g_f4DifLghVec, g_f4FogColor, g_f4MatDifCol) plus the texture sampler list (GPU texture fetches) and a single colour output with no kill
look: lit surface colour of a wrestler's clothing with ambient, light, rim and fog; the variant differs by the extras listed
inputs: light colours/vectors, sky/ground/ambient colours, material ambient/diffuse, fog colour, noise tile, normal flip, and the per-material maps in the sampler list; setters not re-checked per register
system: render100_shaders_materials
missing: the setters line per register and what the HdLig / Level constants hold
listing needed: no

## G0455
unit: 455
purpose: Pixel shader for translucent colour-change cloth (yCh_cloth_trans): samples diffuse and normal-fx maps, lights with sky/ground colour plus cube-light and rim-light maps, applies fog colour and writes one colour. Variant features: four colour-change mask maps (g_mSampCCMask0-3); debug constants (g_f4DebugPS0/1); multi-light form (g_f4DifLghCol/Vec arrays). | confidence: medium | because: constant names (g_f3SkyCol, g_f4DifLghVec, g_f4FogColor, g_f4MatDifCol) plus the texture sampler list (GPU texture fetches) and a single colour output with no kill
look: lit surface colour of a wrestler's clothing with ambient, light, rim and fog; the variant differs by the extras listed
inputs: light colours/vectors, sky/ground/ambient colours, material ambient/diffuse, fog colour, noise tile, normal flip, and the per-material maps in the sampler list; setters not re-checked per register
system: render100_shaders_materials
missing: the setters line per register and what the HdLig / Level constants hold
listing needed: no

## G0456
unit: 456
purpose: Pixel shader for translucent colour-change cloth (yCh_cloth_trans): samples diffuse and normal-fx maps, lights with sky/ground colour plus cube-light and rim-light maps, applies fog colour and writes one colour. Variant features: four colour-change mask maps (g_mSampCCMask0-3); debug constants (g_f4DebugPS0/1); multi-light form (g_f4DifLghCol/Vec arrays); a shadow-map tap (tf12). | confidence: medium | because: constant names (g_f3SkyCol, g_f4DifLghVec, g_f4FogColor, g_f4MatDifCol) plus the texture sampler list (GPU texture fetches) and a single colour output with no kill
look: lit surface colour of a wrestler's clothing with ambient, light, rim and fog; the variant differs by the extras listed
inputs: light colours/vectors, sky/ground/ambient colours, material ambient/diffuse, fog colour, noise tile, normal flip, and the per-material maps in the sampler list; setters not re-checked per register
system: render100_shaders_materials
missing: the setters line per register and what the HdLig / Level constants hold
listing needed: no

## G0457
unit: 457
purpose: Vertex shader for character gear/clothing (yCh_gear): fetches vertex data through fetch constant 95, transforms it and computes per-vertex light, eye and fog-distance values for the pixel stage (writes 10 interpolators). short fixed-flow form. No effect pass binds it (CAB-only variant), so probably unused. | confidence: medium | because: constant names (g_f4DifLghCol/Vec, g_f4EyePos, g_f4FogDistance, g_f4RimLightParam3), vfetch via fc95, no samplers, interpolator mask 0x3ff
look: positions and lighting inputs for a character mesh; no direct pixels
inputs: all float constants read dynamically (likely a bone palette, not confirmed); light arrays, eye position, fog distance, rim light, normal flip, material ambient/diffuse
system: unknown
missing: which dynamically indexed registers hold the bone palette
listing needed: no

## G0458
unit: 458
purpose: Vertex shader for character gear/clothing (yCh_gear): fetches vertex data through fetch constant 95, transforms it and computes per-vertex light, eye and fog-distance values for the pixel stage (writes 10 interpolators). long form: reads bool flags 1-4 and has five jumps. | confidence: medium | because: constant names (g_f4DifLghCol/Vec, g_f4EyePos, g_f4FogDistance, g_f4RimLightParam3), vfetch via fc95, no samplers, interpolator mask 0x3ff
look: positions and lighting inputs for a character mesh; no direct pixels
inputs: all float constants read dynamically (likely a bone palette, not confirmed); light arrays, eye position, fog distance, rim light, normal flip, material ambient/diffuse
system: unknown
missing: which dynamically indexed registers hold the bone palette
listing needed: no

## G0459
unit: 459
purpose: Pixel shader for character gear/clothing (yCh_gear): samples diffuse and normal-fx maps, lights with sky/ground colour plus cube-light and rim-light maps, applies fog colour and writes one colour. Variant features: blood/sweat-style tint (g_f2Blood, g_f4BSSBldClr, g_mSampBSS); specular cube light map (key-light form). | confidence: medium | because: constant names (g_f3SkyCol, g_f4DifLghVec, g_f4FogColor, g_f4MatDifCol) plus the texture sampler list (GPU texture fetches) and a single colour output with no kill
look: lit surface colour of a wrestler's clothing with ambient, light, rim and fog; the variant differs by the extras listed
inputs: light colours/vectors, sky/ground/ambient colours, material ambient/diffuse, fog colour, noise tile, normal flip, and the per-material maps in the sampler list; setters not re-checked per register
system: render100_shaders_materials
missing: the setters line per register and what the HdLig / Level constants hold
listing needed: no

## G0460
unit: 460
purpose: Pixel shader for character gear/clothing (yCh_gear): samples diffuse and normal-fx maps, lights with sky/ground colour plus cube-light and rim-light maps, applies fog colour and writes one colour. Variant features: blood/sweat-style tint (g_f2Blood, g_f4BSSBldClr, g_mSampBSS); specular cube light map (key-light form); a shadow-map tap (tf12). | confidence: medium | because: constant names (g_f3SkyCol, g_f4DifLghVec, g_f4FogColor, g_f4MatDifCol) plus the texture sampler list (GPU texture fetches) and a single colour output with no kill
look: lit surface colour of a wrestler's clothing with ambient, light, rim and fog; the variant differs by the extras listed
inputs: light colours/vectors, sky/ground/ambient colours, material ambient/diffuse, fog colour, noise tile, normal flip, and the per-material maps in the sampler list; setters not re-checked per register
system: render100_shaders_materials
missing: the setters line per register and what the HdLig / Level constants hold
listing needed: no

## G0461
unit: 461
purpose: Pixel shader for character gear/clothing (yCh_gear): samples diffuse and normal-fx maps, lights with sky/ground colour plus cube-light and rim-light maps, applies fog colour and writes one colour. Variant features: blood/sweat-style tint (g_f2Blood, g_f4BSSBldClr, g_mSampBSS); multi-light form (g_f4DifLghCol/Vec arrays). | confidence: medium | because: constant names (g_f3SkyCol, g_f4DifLghVec, g_f4FogColor, g_f4MatDifCol) plus the texture sampler list (GPU texture fetches) and a single colour output with no kill
look: lit surface colour of a wrestler's clothing with ambient, light, rim and fog; the variant differs by the extras listed
inputs: light colours/vectors, sky/ground/ambient colours, material ambient/diffuse, fog colour, noise tile, normal flip, and the per-material maps in the sampler list; setters not re-checked per register
system: render100_shaders_materials
missing: the setters line per register and what the HdLig / Level constants hold
listing needed: no

## G0462
unit: 462
purpose: Pixel shader for character gear/clothing (yCh_gear): samples diffuse and normal-fx maps, lights with sky/ground colour plus cube-light and rim-light maps, applies fog colour and writes one colour. Variant features: blood/sweat-style tint (g_f2Blood, g_f4BSSBldClr, g_mSampBSS); multi-light form (g_f4DifLghCol/Vec arrays); a shadow-map tap (tf12). | confidence: medium | because: constant names (g_f3SkyCol, g_f4DifLghVec, g_f4FogColor, g_f4MatDifCol) plus the texture sampler list (GPU texture fetches) and a single colour output with no kill
look: lit surface colour of a wrestler's clothing with ambient, light, rim and fog; the variant differs by the extras listed
inputs: light colours/vectors, sky/ground/ambient colours, material ambient/diffuse, fog colour, noise tile, normal flip, and the per-material maps in the sampler list; setters not re-checked per register
system: render100_shaders_materials
missing: the setters line per register and what the HdLig / Level constants hold
listing needed: no

## G0463
unit: 463
purpose: Pixel shader for character gear/clothing (yCh_gear): samples diffuse and normal-fx maps, lights with sky/ground colour plus cube-light and rim-light maps, applies fog colour and writes one colour. Variant features: blood/sweat-style tint (g_f2Blood, g_f4BSSBldClr, g_mSampBSS); multi-light form (g_f4DifLghCol/Vec arrays). | confidence: medium | because: constant names (g_f3SkyCol, g_f4DifLghVec, g_f4FogColor, g_f4MatDifCol) plus the texture sampler list (GPU texture fetches) and a single colour output with no kill
look: lit surface colour of a wrestler's clothing with ambient, light, rim and fog; the variant differs by the extras listed
inputs: light colours/vectors, sky/ground/ambient colours, material ambient/diffuse, fog colour, noise tile, normal flip, and the per-material maps in the sampler list; setters not re-checked per register
system: render100_shaders_materials
missing: the setters line per register and what the HdLig / Level constants hold
listing needed: no

## G0464
unit: 464
purpose: Pixel shader for character gear/clothing (yCh_gear): samples diffuse and normal-fx maps, lights with sky/ground colour plus cube-light and rim-light maps, applies fog colour and writes one colour. Variant features: blood/sweat-style tint (g_f2Blood, g_f4BSSBldClr, g_mSampBSS); multi-light form (g_f4DifLghCol/Vec arrays); a shadow-map tap (tf12). | confidence: medium | because: constant names (g_f3SkyCol, g_f4DifLghVec, g_f4FogColor, g_f4MatDifCol) plus the texture sampler list (GPU texture fetches) and a single colour output with no kill
look: lit surface colour of a wrestler's clothing with ambient, light, rim and fog; the variant differs by the extras listed
inputs: light colours/vectors, sky/ground/ambient colours, material ambient/diffuse, fog colour, noise tile, normal flip, and the per-material maps in the sampler list; setters not re-checked per register
system: render100_shaders_materials
missing: the setters line per register and what the HdLig / Level constants hold
listing needed: no

## G0465
unit: 465
purpose: Vertex shader for character gear/clothing (yCh_gear): fetches vertex data through fetch constant 95, transforms it and computes per-vertex light, eye and fog-distance values for the pixel stage (writes 10 interpolators). has a screen conversion constant (g_f4ConvScreen), the edit-pack variant. | confidence: medium | because: constant names (g_f4DifLghCol/Vec, g_f4EyePos, g_f4FogDistance, g_f4RimLightParam3), vfetch via fc95, no samplers, interpolator mask 0x3ff
look: positions and lighting inputs for a character mesh; no direct pixels
inputs: all float constants read dynamically (likely a bone palette, not confirmed); light arrays, eye position, fog distance, rim light, normal flip, material ambient/diffuse
system: unknown
missing: which dynamically indexed registers hold the bone palette
listing needed: no

## G0466
unit: 466
purpose: Vertex shader for character gear/clothing (yCh_gear): fetches vertex data through fetch constant 95, transforms it and computes per-vertex light, eye and fog-distance values for the pixel stage (writes 10 interpolators). has a screen conversion constant (g_f4ConvScreen), the edit-pack variant; long form: reads bool flags 1-4 and has five jumps. | confidence: medium | because: constant names (g_f4DifLghCol/Vec, g_f4EyePos, g_f4FogDistance, g_f4RimLightParam3), vfetch via fc95, no samplers, interpolator mask 0x3ff
look: positions and lighting inputs for a character mesh; no direct pixels
inputs: all float constants read dynamically (likely a bone palette, not confirmed); light arrays, eye position, fog distance, rim light, normal flip, material ambient/diffuse
system: unknown
missing: which dynamically indexed registers hold the bone palette
listing needed: no

## G0467
unit: 467
purpose: Vertex shader for character gear/clothing (yCh_gear): fetches vertex data through fetch constant 95, transforms it and computes per-vertex light, eye and fog-distance values for the pixel stage (writes 10 interpolators). has a screen conversion constant (g_f4ConvScreen), the edit-pack variant. | confidence: medium | because: constant names (g_f4DifLghCol/Vec, g_f4EyePos, g_f4FogDistance, g_f4RimLightParam3), vfetch via fc95, no samplers, interpolator mask 0x3ff
look: positions and lighting inputs for a character mesh; no direct pixels
inputs: all float constants read dynamically (likely a bone palette, not confirmed); light arrays, eye position, fog distance, rim light, normal flip, material ambient/diffuse
system: unknown
missing: which dynamically indexed registers hold the bone palette
listing needed: no

## G0468
unit: 468
purpose: Pixel shader for character gear/clothing (yCh_gear): samples diffuse and normal-fx maps, lights with sky/ground colour plus cube-light and rim-light maps, applies fog colour and writes one colour. Variant features: four colour-change mask maps (g_mSampCCMask0-3); specular cube light map (key-light form). No effect pass binds it (CAB-only variant), so probably unused. | confidence: medium | because: constant names (g_f3SkyCol, g_f4DifLghVec, g_f4FogColor, g_f4MatDifCol) plus the texture sampler list (GPU texture fetches) and a single colour output with no kill
look: lit surface colour of a wrestler's clothing with ambient, light, rim and fog; the variant differs by the extras listed
inputs: light colours/vectors, sky/ground/ambient colours, material ambient/diffuse, fog colour, noise tile, normal flip, and the per-material maps in the sampler list; setters not re-checked per register
system: render100_shaders_materials
missing: the setters line per register and what the HdLig / Level constants hold
listing needed: no

## G0469
unit: 469
purpose: Pixel shader for character gear/clothing (yCh_gear): samples diffuse and normal-fx maps, lights with sky/ground colour plus cube-light and rim-light maps, applies fog colour and writes one colour. Variant features: four colour-change mask maps (g_mSampCCMask0-3); specular cube light map (key-light form); a shadow-map tap (tf12). No effect pass binds it (CAB-only variant), so probably unused. | confidence: medium | because: constant names (g_f3SkyCol, g_f4DifLghVec, g_f4FogColor, g_f4MatDifCol) plus the texture sampler list (GPU texture fetches) and a single colour output with no kill
look: lit surface colour of a wrestler's clothing with ambient, light, rim and fog; the variant differs by the extras listed
inputs: light colours/vectors, sky/ground/ambient colours, material ambient/diffuse, fog colour, noise tile, normal flip, and the per-material maps in the sampler list; setters not re-checked per register
system: render100_shaders_materials
missing: the setters line per register and what the HdLig / Level constants hold
listing needed: no

## G0470
unit: 470
purpose: Pixel shader for character gear/clothing (yCh_gear): samples diffuse and normal-fx maps, lights with sky/ground colour plus cube-light and rim-light maps, applies fog colour and writes one colour. Variant features: four colour-change mask maps (g_mSampCCMask0-3); multi-light form (g_f4DifLghCol/Vec arrays). No effect pass binds it (CAB-only variant), so probably unused. | confidence: medium | because: constant names (g_f3SkyCol, g_f4DifLghVec, g_f4FogColor, g_f4MatDifCol) plus the texture sampler list (GPU texture fetches) and a single colour output with no kill
look: lit surface colour of a wrestler's clothing with ambient, light, rim and fog; the variant differs by the extras listed
inputs: light colours/vectors, sky/ground/ambient colours, material ambient/diffuse, fog colour, noise tile, normal flip, and the per-material maps in the sampler list; setters not re-checked per register
system: render100_shaders_materials
missing: the setters line per register and what the HdLig / Level constants hold
listing needed: no

## G0471
unit: 471
purpose: Pixel shader for character gear/clothing (yCh_gear): samples diffuse and normal-fx maps, lights with sky/ground colour plus cube-light and rim-light maps, applies fog colour and writes one colour. Variant features: four colour-change mask maps (g_mSampCCMask0-3); multi-light form (g_f4DifLghCol/Vec arrays); a shadow-map tap (tf12). No effect pass binds it (CAB-only variant), so probably unused. | confidence: medium | because: constant names (g_f3SkyCol, g_f4DifLghVec, g_f4FogColor, g_f4MatDifCol) plus the texture sampler list (GPU texture fetches) and a single colour output with no kill
look: lit surface colour of a wrestler's clothing with ambient, light, rim and fog; the variant differs by the extras listed
inputs: light colours/vectors, sky/ground/ambient colours, material ambient/diffuse, fog colour, noise tile, normal flip, and the per-material maps in the sampler list; setters not re-checked per register
system: render100_shaders_materials
missing: the setters line per register and what the HdLig / Level constants hold
listing needed: no

## G0472
unit: 472
purpose: Vertex shader for flexing-muscle gear (yCh_gear_flex): fetches vertex data through fetch constant 95, transforms it and computes per-vertex light, eye and fog-distance values for the pixel stage (writes 10 interpolators). short fixed-flow form. No effect pass binds it (CAB-only variant), so probably unused. | confidence: medium | because: constant names (g_f4DifLghCol/Vec, g_f4EyePos, g_f4FogDistance, g_f4RimLightParam3), vfetch via fc95, no samplers, interpolator mask 0x3ff
look: positions and lighting inputs for a character mesh; no direct pixels
inputs: all float constants read dynamically (likely a bone palette, not confirmed); light arrays, eye position, fog distance, rim light, normal flip, material ambient/diffuse
system: unknown
missing: which dynamically indexed registers hold the bone palette
listing needed: no

## G0473
unit: 473
purpose: Vertex shader for flexing-muscle gear (yCh_gear_flex): fetches vertex data through fetch constant 95, transforms it and computes per-vertex light, eye and fog-distance values for the pixel stage (writes 10 interpolators). long form: reads bool flags 1-4 and has five jumps. No effect pass binds it (CAB-only variant), so probably unused. | confidence: medium | because: constant names (g_f4DifLghCol/Vec, g_f4EyePos, g_f4FogDistance, g_f4RimLightParam3), vfetch via fc95, no samplers, interpolator mask 0x3ff
look: positions and lighting inputs for a character mesh; no direct pixels
inputs: all float constants read dynamically (likely a bone palette, not confirmed); light arrays, eye position, fog distance, rim light, normal flip, material ambient/diffuse
system: unknown
missing: which dynamically indexed registers hold the bone palette
listing needed: no

## G0474
unit: 474
purpose: Pixel shader for flexing-muscle gear (yCh_gear_flex): samples diffuse and normal-fx maps, lights with sky/ground colour plus cube-light and rim-light maps, applies fog colour and writes one colour. Variant features: blood/sweat-style tint (g_f2Blood, g_f4BSSBldClr, g_mSampBSS); muscle map (g_mSampMuscle, g_f4MuscleParam); specular cube light map (key-light form). | confidence: medium | because: constant names (g_f3SkyCol, g_f4DifLghVec, g_f4FogColor, g_f4MatDifCol) plus the texture sampler list (GPU texture fetches) and a single colour output with no kill
look: lit surface colour of a wrestler's clothing with ambient, light, rim and fog; the variant differs by the extras listed
inputs: light colours/vectors, sky/ground/ambient colours, material ambient/diffuse, fog colour, noise tile, normal flip, and the per-material maps in the sampler list; setters not re-checked per register
system: render100_shaders_materials
missing: the setters line per register and what the HdLig / Level constants hold
listing needed: no

## G0475
unit: 475
purpose: Pixel shader for flexing-muscle gear (yCh_gear_flex): samples diffuse and normal-fx maps, lights with sky/ground colour plus cube-light and rim-light maps, applies fog colour and writes one colour. Variant features: blood/sweat-style tint (g_f2Blood, g_f4BSSBldClr, g_mSampBSS); muscle map (g_mSampMuscle, g_f4MuscleParam); specular cube light map (key-light form); a shadow-map tap (tf12). | confidence: medium | because: constant names (g_f3SkyCol, g_f4DifLghVec, g_f4FogColor, g_f4MatDifCol) plus the texture sampler list (GPU texture fetches) and a single colour output with no kill
look: lit surface colour of a wrestler's clothing with ambient, light, rim and fog; the variant differs by the extras listed
inputs: light colours/vectors, sky/ground/ambient colours, material ambient/diffuse, fog colour, noise tile, normal flip, and the per-material maps in the sampler list; setters not re-checked per register
system: render100_shaders_materials
missing: the setters line per register and what the HdLig / Level constants hold
listing needed: no

## G0476
unit: 476
purpose: Pixel shader for flexing-muscle gear (yCh_gear_flex): samples diffuse and normal-fx maps, lights with sky/ground colour plus cube-light and rim-light maps, applies fog colour and writes one colour. Variant features: blood/sweat-style tint (g_f2Blood, g_f4BSSBldClr, g_mSampBSS); muscle map (g_mSampMuscle, g_f4MuscleParam); multi-light form (g_f4DifLghCol/Vec arrays). | confidence: medium | because: constant names (g_f3SkyCol, g_f4DifLghVec, g_f4FogColor, g_f4MatDifCol) plus the texture sampler list (GPU texture fetches) and a single colour output with no kill
look: lit surface colour of a wrestler's clothing with ambient, light, rim and fog; the variant differs by the extras listed
inputs: light colours/vectors, sky/ground/ambient colours, material ambient/diffuse, fog colour, noise tile, normal flip, and the per-material maps in the sampler list; setters not re-checked per register
system: render100_shaders_materials
missing: the setters line per register and what the HdLig / Level constants hold
listing needed: no

## G0477
unit: 477
purpose: Pixel shader for flexing-muscle gear (yCh_gear_flex): samples diffuse and normal-fx maps, lights with sky/ground colour plus cube-light and rim-light maps, applies fog colour and writes one colour. Variant features: blood/sweat-style tint (g_f2Blood, g_f4BSSBldClr, g_mSampBSS); muscle map (g_mSampMuscle, g_f4MuscleParam); multi-light form (g_f4DifLghCol/Vec arrays); a shadow-map tap (tf12). | confidence: medium | because: constant names (g_f3SkyCol, g_f4DifLghVec, g_f4FogColor, g_f4MatDifCol) plus the texture sampler list (GPU texture fetches) and a single colour output with no kill
look: lit surface colour of a wrestler's clothing with ambient, light, rim and fog; the variant differs by the extras listed
inputs: light colours/vectors, sky/ground/ambient colours, material ambient/diffuse, fog colour, noise tile, normal flip, and the per-material maps in the sampler list; setters not re-checked per register
system: render100_shaders_materials
missing: the setters line per register and what the HdLig / Level constants hold
listing needed: no

## G0478
unit: 478
purpose: Pixel shader for flexing-muscle gear (yCh_gear_flex): samples diffuse and normal-fx maps, lights with sky/ground colour plus cube-light and rim-light maps, applies fog colour and writes one colour. Variant features: blood/sweat-style tint (g_f2Blood, g_f4BSSBldClr, g_mSampBSS); muscle map (g_mSampMuscle, g_f4MuscleParam); multi-light form (g_f4DifLghCol/Vec arrays). | confidence: medium | because: constant names (g_f3SkyCol, g_f4DifLghVec, g_f4FogColor, g_f4MatDifCol) plus the texture sampler list (GPU texture fetches) and a single colour output with no kill
look: lit surface colour of a wrestler's clothing with ambient, light, rim and fog; the variant differs by the extras listed
inputs: light colours/vectors, sky/ground/ambient colours, material ambient/diffuse, fog colour, noise tile, normal flip, and the per-material maps in the sampler list; setters not re-checked per register
system: render100_shaders_materials
missing: the setters line per register and what the HdLig / Level constants hold
listing needed: no

## G0479
unit: 479
purpose: Pixel shader for flexing-muscle gear (yCh_gear_flex): samples diffuse and normal-fx maps, lights with sky/ground colour plus cube-light and rim-light maps, applies fog colour and writes one colour. Variant features: blood/sweat-style tint (g_f2Blood, g_f4BSSBldClr, g_mSampBSS); muscle map (g_mSampMuscle, g_f4MuscleParam); multi-light form (g_f4DifLghCol/Vec arrays); a shadow-map tap (tf12). | confidence: medium | because: constant names (g_f3SkyCol, g_f4DifLghVec, g_f4FogColor, g_f4MatDifCol) plus the texture sampler list (GPU texture fetches) and a single colour output with no kill
look: lit surface colour of a wrestler's clothing with ambient, light, rim and fog; the variant differs by the extras listed
inputs: light colours/vectors, sky/ground/ambient colours, material ambient/diffuse, fog colour, noise tile, normal flip, and the per-material maps in the sampler list; setters not re-checked per register
system: render100_shaders_materials
missing: the setters line per register and what the HdLig / Level constants hold
listing needed: no

## G0480
unit: 480
purpose: Pixel shader for flexing-muscle gear (yCh_gear_flex): samples diffuse and normal-fx maps, lights with sky/ground colour plus cube-light and rim-light maps, applies fog colour and writes one colour. Variant features: four colour-change mask maps (g_mSampCCMask0-3); specular cube light map (key-light form). No effect pass binds it (CAB-only variant), so probably unused. | confidence: medium | because: constant names (g_f3SkyCol, g_f4DifLghVec, g_f4FogColor, g_f4MatDifCol) plus the texture sampler list (GPU texture fetches) and a single colour output with no kill
look: lit surface colour of a wrestler's clothing with ambient, light, rim and fog; the variant differs by the extras listed
inputs: light colours/vectors, sky/ground/ambient colours, material ambient/diffuse, fog colour, noise tile, normal flip, and the per-material maps in the sampler list; setters not re-checked per register
system: render100_shaders_materials
missing: the setters line per register and what the HdLig / Level constants hold
listing needed: no


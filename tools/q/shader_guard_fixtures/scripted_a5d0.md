## G0541
unit: 541
purpose: Lit character skin pixel shader using sky/ground/diffuse-light terms, fog, and cube-map specular light (tf11), a wrinkle normal map (tf5, c230), logo overlay textures, a debug-view switch (c217/c196); writes one colour target, never kills. | confidence: high | because: shader constant table names (diffuse-light colour and vector, sky colour, fog colour) plus texture samplers, registers and our variant name agree on these features; colour mask 0x1, alpha test CPU side, material specular constants c142/c144 are read; the effect pass table binds it as a drawing pass in a material technique
look: lit character surface (skin) with cube-map specular light (tf11), a wrinkle normal map (tf5, c230), logo overlay textures, a debug-view switch (c217/c196)
inputs: light colours and vectors (c0-4, c8-12, game code), view matrix c52-54 when cube specular, specular params c142/c144 (material), sky/ground/fog constants, diffuse and normal samplers, plus the feature samplers named above
system: render100_shaders_materials
missing: the weights in the per-pixel formula (listing) and what pass state selects this variant
listing needed: no

## G0542
unit: 542
purpose: Lit character skin pixel shader using sky/ground/diffuse-light terms, fog, and cube-map specular light (tf11), a shadow-map lookup (tf12, shadow regs c166 c168-170), a wrinkle normal map (tf5, c230), logo overlay textures, a debug-view switch (c217/c196); writes one colour target, never kills. | confidence: high | because: shader constant table names (diffuse-light colour and vector, sky colour, fog colour) plus texture samplers, registers and our variant name agree on these features; colour mask 0x1, alpha test CPU side, material specular constants c142/c144 are read; the effect pass table binds it as a drawing pass in a material technique
look: lit character surface (skin) with cube-map specular light (tf11), a shadow-map lookup (tf12, shadow regs c166 c168-170), a wrinkle normal map (tf5, c230), logo overlay textures, a debug-view switch (c217/c196)
inputs: light colours and vectors (c0-4, c8-12, game code), view matrix c52-54 when cube specular, specular params c142/c144 (material), sky/ground/fog constants, diffuse and normal samplers, plus the feature samplers named above
system: render100_shaders_materials
missing: the weights in the per-pixel formula (listing) and what pass state selects this variant
listing needed: no

## G0543
unit: 543
purpose: Lit character skin pixel shader using sky/ground/diffuse-light terms, fog, and logo overlay textures, a wrinkle normal map (tf5, c230), a debug-view switch (c217/c196); writes one colour target, never kills. | confidence: high | because: shader constant table names (diffuse-light colour and vector, sky colour, fog colour) plus texture samplers, registers and our variant name agree on these features; colour mask 0x1, alpha test CPU side, material specular constants c142/c144 are read; the effect pass table binds it as a drawing pass in a material technique
look: lit character surface (skin) with logo overlay textures, a wrinkle normal map (tf5, c230), a debug-view switch (c217/c196)
inputs: light colours and vectors (c0-4, c8-12, game code), view matrix c52-54 when cube specular, specular params c142/c144 (material), sky/ground/fog constants, diffuse and normal samplers, plus the feature samplers named above
system: render100_shaders_materials
missing: the weights in the per-pixel formula (listing) and what pass state selects this variant
listing needed: no

## G0544
unit: 544
purpose: Lit character skin pixel shader using sky/ground/diffuse-light terms, fog, and logo overlay textures, a shadow-map lookup (tf12, shadow regs c166 c168-170), a wrinkle normal map (tf5, c230), a debug-view switch (c217/c196); writes one colour target, never kills. | confidence: high | because: shader constant table names (diffuse-light colour and vector, sky colour, fog colour) plus texture samplers, registers and our variant name agree on these features; colour mask 0x1, alpha test CPU side, material specular constants c142/c144 are read; the effect pass table binds it as a drawing pass in a material technique
look: lit character surface (skin) with logo overlay textures, a shadow-map lookup (tf12, shadow regs c166 c168-170), a wrinkle normal map (tf5, c230), a debug-view switch (c217/c196)
inputs: light colours and vectors (c0-4, c8-12, game code), view matrix c52-54 when cube specular, specular params c142/c144 (material), sky/ground/fog constants, diffuse and normal samplers, plus the feature samplers named above
system: render100_shaders_materials
missing: the weights in the per-pixel formula (listing) and what pass state selects this variant
listing needed: no

## G0545
unit: 545
purpose: Lit character skin pixel shader using sky/ground/diffuse-light terms, fog, and a change-colour mask blend (four mask samplers, c16-31), cube-map specular light (tf11), a wrinkle normal map (tf5, c230); writes one colour target, never kills. | confidence: high | because: shader constant table names (diffuse-light colour and vector, sky colour, fog colour) plus texture samplers, registers and our variant name agree on these features; colour mask 0x1, alpha test CPU side, material specular constants c142/c144 are read; the effect pass table binds it as a drawing pass in a material technique
look: lit character surface (skin) with a change-colour mask blend (four mask samplers, c16-31), cube-map specular light (tf11), a wrinkle normal map (tf5, c230)
inputs: light colours and vectors (c0-4, c8-12, game code), view matrix c52-54 when cube specular, specular params c142/c144 (material), sky/ground/fog constants, diffuse and normal samplers, plus the feature samplers named above
system: render100_shaders_materials
missing: the weights in the per-pixel formula (listing) and what pass state selects this variant
listing needed: no

## G0546
unit: 546
purpose: Lit character skin pixel shader using sky/ground/diffuse-light terms, fog, and a change-colour mask blend (four mask samplers, c16-31), cube-map specular light (tf11), a shadow-map lookup (tf12, shadow regs c166 c168-170); writes one colour target, never kills. | confidence: high | because: shader constant table names (diffuse-light colour and vector, sky colour, fog colour) plus texture samplers, registers and our variant name agree on these features; colour mask 0x1, alpha test CPU side, material specular constants c142/c144 are read; the effect pass table binds it as a drawing pass in a material technique
look: lit character surface (skin) with a change-colour mask blend (four mask samplers, c16-31), cube-map specular light (tf11), a shadow-map lookup (tf12, shadow regs c166 c168-170)
inputs: light colours and vectors (c0-4, c8-12, game code), view matrix c52-54 when cube specular, specular params c142/c144 (material), sky/ground/fog constants, diffuse and normal samplers, plus the feature samplers named above
system: render100_shaders_materials
missing: the weights in the per-pixel formula (listing) and what pass state selects this variant
listing needed: no

## G0547
unit: 547
purpose: Lit character skin pixel shader using sky/ground/diffuse-light terms, fog, and a change-colour mask blend (four mask samplers, c16-31); writes one colour target, never kills. | confidence: high | because: shader constant table names (diffuse-light colour and vector, sky colour, fog colour) plus texture samplers, registers and our variant name agree on these features; colour mask 0x1, alpha test CPU side, material specular constants c142/c144 are read; the effect pass table binds it as a drawing pass in a material technique
look: lit character surface (skin) with a change-colour mask blend (four mask samplers, c16-31)
inputs: light colours and vectors (c0-4, c8-12, game code), view matrix c52-54 when cube specular, specular params c142/c144 (material), sky/ground/fog constants, diffuse and normal samplers, plus the feature samplers named above
system: render100_shaders_materials
missing: the weights in the per-pixel formula (listing) and what pass state selects this variant
listing needed: no

## G0548
unit: 548
purpose: Lit character skin pixel shader using sky/ground/diffuse-light terms, fog, and a change-colour mask blend (four mask samplers, c16-31), a shadow-map lookup (tf12, shadow regs c166 c168-170); writes one colour target, never kills. | confidence: high | because: shader constant table names (diffuse-light colour and vector, sky colour, fog colour) plus texture samplers, registers and our variant name agree on these features; colour mask 0x1, alpha test CPU side, material specular constants c142/c144 are read; the effect pass table binds it as a drawing pass in a material technique
look: lit character surface (skin) with a change-colour mask blend (four mask samplers, c16-31), a shadow-map lookup (tf12, shadow regs c166 c168-170)
inputs: light colours and vectors (c0-4, c8-12, game code), view matrix c52-54 when cube specular, specular params c142/c144 (material), sky/ground/fog constants, diffuse and normal samplers, plus the feature samplers named above
system: render100_shaders_materials
missing: the weights in the per-pixel formula (listing) and what pass state selects this variant
listing needed: no

## G0549
unit: 549
purpose: Lit character skin pixel shader using sky/ground/diffuse-light terms, fog, and a change-colour mask blend (four mask samplers, c16-31), cube-map specular light (tf11), a shadow-map lookup (tf12, shadow regs c166 c168-170), a wrinkle normal map (tf5, c230); writes one colour target, never kills. | confidence: high | because: shader constant table names (diffuse-light colour and vector, sky colour, fog colour) plus texture samplers, registers and our variant name agree on these features; colour mask 0x1, alpha test CPU side, material specular constants c142/c144 are read; the effect pass table binds it as a drawing pass in a material technique
look: lit character surface (skin) with a change-colour mask blend (four mask samplers, c16-31), cube-map specular light (tf11), a shadow-map lookup (tf12, shadow regs c166 c168-170), a wrinkle normal map (tf5, c230)
inputs: light colours and vectors (c0-4, c8-12, game code), view matrix c52-54 when cube specular, specular params c142/c144 (material), sky/ground/fog constants, diffuse and normal samplers, plus the feature samplers named above
system: render100_shaders_materials
missing: the weights in the per-pixel formula (listing) and what pass state selects this variant
listing needed: no

## G0550
unit: 550
purpose: Lit character skin pixel shader using sky/ground/diffuse-light terms, fog, and a change-colour mask blend (four mask samplers, c16-31), a wrinkle normal map (tf5, c230); writes one colour target, never kills. | confidence: high | because: shader constant table names (diffuse-light colour and vector, sky colour, fog colour) plus texture samplers, registers and our variant name agree on these features; colour mask 0x1, alpha test CPU side, material specular constants c142/c144 are read; the effect pass table binds it as a drawing pass in a material technique
look: lit character surface (skin) with a change-colour mask blend (four mask samplers, c16-31), a wrinkle normal map (tf5, c230)
inputs: light colours and vectors (c0-4, c8-12, game code), view matrix c52-54 when cube specular, specular params c142/c144 (material), sky/ground/fog constants, diffuse and normal samplers, plus the feature samplers named above
system: render100_shaders_materials
missing: the weights in the per-pixel formula (listing) and what pass state selects this variant
listing needed: no

## G0551
unit: 551
purpose: Lit character skin pixel shader using sky/ground/diffuse-light terms, fog, and a change-colour mask blend (four mask samplers, c16-31), a shadow-map lookup (tf12, shadow regs c166 c168-170), a wrinkle normal map (tf5, c230); writes one colour target, never kills. | confidence: high | because: shader constant table names (diffuse-light colour and vector, sky colour, fog colour) plus texture samplers, registers and our variant name agree on these features; colour mask 0x1, alpha test CPU side, material specular constants c142/c144 are read; the effect pass table binds it as a drawing pass in a material technique
look: lit character surface (skin) with a change-colour mask blend (four mask samplers, c16-31), a shadow-map lookup (tf12, shadow regs c166 c168-170), a wrinkle normal map (tf5, c230)
inputs: light colours and vectors (c0-4, c8-12, game code), view matrix c52-54 when cube specular, specular params c142/c144 (material), sky/ground/fog constants, diffuse and normal samplers, plus the feature samplers named above
system: render100_shaders_materials
missing: the weights in the per-pixel formula (listing) and what pass state selects this variant
listing needed: no

## G0552
unit: 552
purpose: Lit character skin pixel shader using sky/ground/diffuse-light terms, fog, and a change-colour mask blend (four mask samplers, c16-31), cube-map specular light (tf11), a debug-view switch (c217/c196); writes one colour target, never kills. | confidence: high | because: shader constant table names (diffuse-light colour and vector, sky colour, fog colour) plus texture samplers, registers and our variant name agree on these features; colour mask 0x1, alpha test CPU side, material specular constants c142/c144 are read; the effect pass table binds it as a drawing pass in a material technique
look: lit character surface (skin) with a change-colour mask blend (four mask samplers, c16-31), cube-map specular light (tf11), a debug-view switch (c217/c196)
inputs: light colours and vectors (c0-4, c8-12, game code), view matrix c52-54 when cube specular, specular params c142/c144 (material), sky/ground/fog constants, diffuse and normal samplers, plus the feature samplers named above
system: render100_shaders_materials
missing: the weights in the per-pixel formula (listing) and what pass state selects this variant
listing needed: no

## G0553
unit: 553
purpose: Lit character skin pixel shader using sky/ground/diffuse-light terms, fog, and a change-colour mask blend (four mask samplers, c16-31), cube-map specular light (tf11), a shadow-map lookup (tf12, shadow regs c166 c168-170), a debug-view switch (c217/c196); writes one colour target, never kills. | confidence: high | because: shader constant table names (diffuse-light colour and vector, sky colour, fog colour) plus texture samplers, registers and our variant name agree on these features; colour mask 0x1, alpha test CPU side, material specular constants c142/c144 are read; the effect pass table binds it as a drawing pass in a material technique
look: lit character surface (skin) with a change-colour mask blend (four mask samplers, c16-31), cube-map specular light (tf11), a shadow-map lookup (tf12, shadow regs c166 c168-170), a debug-view switch (c217/c196)
inputs: light colours and vectors (c0-4, c8-12, game code), view matrix c52-54 when cube specular, specular params c142/c144 (material), sky/ground/fog constants, diffuse and normal samplers, plus the feature samplers named above
system: render100_shaders_materials
missing: the weights in the per-pixel formula (listing) and what pass state selects this variant
listing needed: no

## G0554
unit: 554
purpose: Lit character skin pixel shader using sky/ground/diffuse-light terms, fog, and a change-colour mask blend (four mask samplers, c16-31), a debug-view switch (c217/c196); writes one colour target, never kills. | confidence: high | because: shader constant table names (diffuse-light colour and vector, sky colour, fog colour) plus texture samplers, registers and our variant name agree on these features; colour mask 0x1, alpha test CPU side, material specular constants c142/c144 are read; the effect pass table binds it as a drawing pass in a material technique
look: lit character surface (skin) with a change-colour mask blend (four mask samplers, c16-31), a debug-view switch (c217/c196)
inputs: light colours and vectors (c0-4, c8-12, game code), view matrix c52-54 when cube specular, specular params c142/c144 (material), sky/ground/fog constants, diffuse and normal samplers, plus the feature samplers named above
system: render100_shaders_materials
missing: the weights in the per-pixel formula (listing) and what pass state selects this variant
listing needed: no

## G0555
unit: 555
purpose: Lit character skin pixel shader using sky/ground/diffuse-light terms, fog, and a change-colour mask blend (four mask samplers, c16-31), a shadow-map lookup (tf12, shadow regs c166 c168-170), a debug-view switch (c217/c196); writes one colour target, never kills. | confidence: high | because: shader constant table names (diffuse-light colour and vector, sky colour, fog colour) plus texture samplers, registers and our variant name agree on these features; colour mask 0x1, alpha test CPU side, material specular constants c142/c144 are read; the effect pass table binds it as a drawing pass in a material technique
look: lit character surface (skin) with a change-colour mask blend (four mask samplers, c16-31), a shadow-map lookup (tf12, shadow regs c166 c168-170), a debug-view switch (c217/c196)
inputs: light colours and vectors (c0-4, c8-12, game code), view matrix c52-54 when cube specular, specular params c142/c144 (material), sky/ground/fog constants, diffuse and normal samplers, plus the feature samplers named above
system: render100_shaders_materials
missing: the weights in the per-pixel formula (listing) and what pass state selects this variant
listing needed: no

## G0556
unit: 556
purpose: Lit character skin pixel shader using sky/ground/diffuse-light terms, fog, and a change-colour mask blend (four mask samplers, c16-31), cube-map specular light (tf11), a wrinkle normal map (tf5, c230), a debug-view switch (c217/c196); writes one colour target, never kills. | confidence: high | because: shader constant table names (diffuse-light colour and vector, sky colour, fog colour) plus texture samplers, registers and our variant name agree on these features; colour mask 0x1, alpha test CPU side, material specular constants c142/c144 are read; the effect pass table binds it as a drawing pass in a material technique
look: lit character surface (skin) with a change-colour mask blend (four mask samplers, c16-31), cube-map specular light (tf11), a wrinkle normal map (tf5, c230), a debug-view switch (c217/c196)
inputs: light colours and vectors (c0-4, c8-12, game code), view matrix c52-54 when cube specular, specular params c142/c144 (material), sky/ground/fog constants, diffuse and normal samplers, plus the feature samplers named above
system: render100_shaders_materials
missing: the weights in the per-pixel formula (listing) and what pass state selects this variant
listing needed: no

## G0557
unit: 557
purpose: Lit character skin pixel shader using sky/ground/diffuse-light terms, fog, and a change-colour mask blend (four mask samplers, c16-31), cube-map specular light (tf11), a shadow-map lookup (tf12, shadow regs c166 c168-170), a wrinkle normal map (tf5, c230), a debug-view switch (c217/c196); writes one colour target, never kills. | confidence: high | because: shader constant table names (diffuse-light colour and vector, sky colour, fog colour) plus texture samplers, registers and our variant name agree on these features; colour mask 0x1, alpha test CPU side, material specular constants c142/c144 are read; the effect pass table binds it as a drawing pass in a material technique
look: lit character surface (skin) with a change-colour mask blend (four mask samplers, c16-31), cube-map specular light (tf11), a shadow-map lookup (tf12, shadow regs c166 c168-170), a wrinkle normal map (tf5, c230), a debug-view switch (c217/c196)
inputs: light colours and vectors (c0-4, c8-12, game code), view matrix c52-54 when cube specular, specular params c142/c144 (material), sky/ground/fog constants, diffuse and normal samplers, plus the feature samplers named above
system: render100_shaders_materials
missing: the weights in the per-pixel formula (listing) and what pass state selects this variant
listing needed: no

## G0558
unit: 558
purpose: Lit character skin pixel shader using sky/ground/diffuse-light terms, fog, and a change-colour mask blend (four mask samplers, c16-31), a wrinkle normal map (tf5, c230), a debug-view switch (c217/c196); writes one colour target, never kills. | confidence: high | because: shader constant table names (diffuse-light colour and vector, sky colour, fog colour) plus texture samplers, registers and our variant name agree on these features; colour mask 0x1, alpha test CPU side, material specular constants c142/c144 are read; the effect pass table binds it as a drawing pass in a material technique
look: lit character surface (skin) with a change-colour mask blend (four mask samplers, c16-31), a wrinkle normal map (tf5, c230), a debug-view switch (c217/c196)
inputs: light colours and vectors (c0-4, c8-12, game code), view matrix c52-54 when cube specular, specular params c142/c144 (material), sky/ground/fog constants, diffuse and normal samplers, plus the feature samplers named above
system: render100_shaders_materials
missing: the weights in the per-pixel formula (listing) and what pass state selects this variant
listing needed: no

## G0559
unit: 559
purpose: Lit character skin pixel shader using sky/ground/diffuse-light terms, fog, and a change-colour mask blend (four mask samplers, c16-31), a shadow-map lookup (tf12, shadow regs c166 c168-170), a wrinkle normal map (tf5, c230), a debug-view switch (c217/c196); writes one colour target, never kills. | confidence: high | because: shader constant table names (diffuse-light colour and vector, sky colour, fog colour) plus texture samplers, registers and our variant name agree on these features; colour mask 0x1, alpha test CPU side, material specular constants c142/c144 are read; the effect pass table binds it as a drawing pass in a material technique
look: lit character surface (skin) with a change-colour mask blend (four mask samplers, c16-31), a shadow-map lookup (tf12, shadow regs c166 c168-170), a wrinkle normal map (tf5, c230), a debug-view switch (c217/c196)
inputs: light colours and vectors (c0-4, c8-12, game code), view matrix c52-54 when cube specular, specular params c142/c144 (material), sky/ground/fog constants, diffuse and normal samplers, plus the feature samplers named above
system: render100_shaders_materials
missing: the weights in the per-pixel formula (listing) and what pass state selects this variant
listing needed: no

## G0560
unit: 560
purpose: Vertex shader of the character material effect, base, unskinned variant; reads the constant table dynamically and fetches vertex streams, writes the interpolators the pixel stage uses. | confidence: medium | because: ctab holds light, eye-position, fog-distance, rim-light and model-alpha names with no samplers; 6 vertex fetches; our variant name says base, unskinned
look: transforms and lights a character mesh vertex and hands normals, light terms and fog to the pixel stage
inputs: light colour/vector table (c0, c8), eye position c72, fog distance, material colours, rim-light params, bone data when skinned, sphere-occlusion or id-map params when named
system: unknown
missing: which pass or draw chooses it (bind says no pass binds it)
listing needed: no

## G0561
unit: 561
purpose: Vertex shader of the character material effect, skinned variant; reads the constant table dynamically and fetches vertex streams, writes the interpolators the pixel stage uses. | confidence: medium | because: ctab holds light, eye-position, fog-distance, rim-light and model-alpha names with no samplers; 7 vertex fetches; our variant name says skinned
look: transforms and lights a character mesh vertex and hands normals, light terms and fog to the pixel stage
inputs: light colour/vector table (c0, c8), eye position c72, fog distance, material colours, rim-light params, bone data when skinned, sphere-occlusion or id-map params when named
system: unknown
missing: which pass or draw chooses it (bind says no pass binds it)
listing needed: no

## G0562
unit: 562
purpose: Vertex shader of the character material effect, shadow sphere-occlusion variant; reads the constant table dynamically and fetches vertex streams, writes the interpolators the pixel stage uses. | confidence: medium | because: ctab holds light, eye-position, fog-distance, rim-light and model-alpha names with no samplers; 6 vertex fetches; our variant name says shadow sphere-occlusion
look: transforms and lights a character mesh vertex and hands normals, light terms and fog to the pixel stage
inputs: light colour/vector table (c0, c8), eye position c72, fog distance, material colours, rim-light params, bone data when skinned, sphere-occlusion or id-map params when named
system: unknown
missing: which pass or draw chooses it (bind says no pass binds it)
listing needed: no

## G0563
unit: 563
purpose: Vertex shader of the character material effect, skinned, shadow sphere-occlusion variant; reads the constant table dynamically and fetches vertex streams, writes the interpolators the pixel stage uses. | confidence: medium | because: ctab holds light, eye-position, fog-distance, rim-light and model-alpha names with no samplers; 7 vertex fetches; our variant name says skinned, shadow sphere-occlusion
look: transforms and lights a character mesh vertex and hands normals, light terms and fog to the pixel stage
inputs: light colour/vector table (c0, c8), eye position c72, fog distance, material colours, rim-light params, bone data when skinned, sphere-occlusion or id-map params when named
system: unknown
missing: which pass or draw chooses it (bind says no pass binds it)
listing needed: no

## G0564
unit: 564
purpose: Vertex shader of the character material effect, id-map wrinkle-level variant; reads the constant table dynamically and fetches vertex streams, writes the interpolators the pixel stage uses. | confidence: medium | because: ctab holds light, eye-position, fog-distance, rim-light and model-alpha names with no samplers; 6 vertex fetches; our variant name says id-map wrinkle-level
look: transforms and lights a character mesh vertex and hands normals, light terms and fog to the pixel stage
inputs: light colour/vector table (c0, c8), eye position c72, fog distance, material colours, rim-light params, bone data when skinned, sphere-occlusion or id-map params when named
system: unknown
missing: which pass or draw chooses it (bind says no pass binds it)
listing needed: no

## G0565
unit: 565
purpose: Vertex shader of the character material effect, skinned id-map variant; reads the constant table dynamically and fetches vertex streams, writes the interpolators the pixel stage uses. | confidence: medium | because: ctab holds light, eye-position, fog-distance, rim-light and model-alpha names with no samplers; 7 vertex fetches; our variant name says skinned id-map
look: transforms and lights a character mesh vertex and hands normals, light terms and fog to the pixel stage
inputs: light colour/vector table (c0, c8), eye position c72, fog distance, material colours, rim-light params, bone data when skinned, sphere-occlusion or id-map params when named
system: unknown
missing: which pass or draw chooses it (bind says no pass binds it)
listing needed: no

## G0566
unit: 566
purpose: Vertex shader of the character material effect, shadow sphere-occlusion with id-map wrinkle-level variant; reads the constant table dynamically and fetches vertex streams, writes the interpolators the pixel stage uses. | confidence: medium | because: ctab holds light, eye-position, fog-distance, rim-light and model-alpha names with no samplers; 6 vertex fetches; our variant name says shadow sphere-occlusion with id-map wrinkle-level
look: transforms and lights a character mesh vertex and hands normals, light terms and fog to the pixel stage
inputs: light colour/vector table (c0, c8), eye position c72, fog distance, material colours, rim-light params, bone data when skinned, sphere-occlusion or id-map params when named
system: unknown
missing: which pass or draw chooses it (bind says no pass binds it)
listing needed: no

## G0567
unit: 567
purpose: Vertex shader of the character material effect, skinned, shadow sphere-occlusion, id-map wrinkle-level variant; reads the constant table dynamically and fetches vertex streams, writes the interpolators the pixel stage uses. | confidence: medium | because: ctab holds light, eye-position, fog-distance, rim-light and model-alpha names with no samplers; 7 vertex fetches; our variant name says skinned, shadow sphere-occlusion, id-map wrinkle-level
look: transforms and lights a character mesh vertex and hands normals, light terms and fog to the pixel stage
inputs: light colour/vector table (c0, c8), eye position c72, fog distance, material colours, rim-light params, bone data when skinned, sphere-occlusion or id-map params when named
system: unknown
missing: which pass or draw chooses it (bind says no pass binds it)
listing needed: no

## G0568
unit: 568
purpose: Vertex shader of the character material effect, id-map variant; reads the constant table dynamically and fetches vertex streams, writes the interpolators the pixel stage uses. | confidence: medium | because: ctab holds light, eye-position, fog-distance, rim-light and model-alpha names with no samplers; 6 vertex fetches; our variant name says id-map
look: transforms and lights a character mesh vertex and hands normals, light terms and fog to the pixel stage
inputs: light colour/vector table (c0, c8), eye position c72, fog distance, material colours, rim-light params, bone data when skinned, sphere-occlusion or id-map params when named
system: unknown
missing: which pass or draw chooses it (bind says no pass binds it)
listing needed: no

## G0569
unit: 569
purpose: Vertex shader of the character material effect, shadow sphere-occlusion with id-map variant; reads the constant table dynamically and fetches vertex streams, writes the interpolators the pixel stage uses. | confidence: medium | because: ctab holds light, eye-position, fog-distance, rim-light and model-alpha names with no samplers; 6 vertex fetches; our variant name says shadow sphere-occlusion with id-map
look: transforms and lights a character mesh vertex and hands normals, light terms and fog to the pixel stage
inputs: light colour/vector table (c0, c8), eye position c72, fog distance, material colours, rim-light params, bone data when skinned, sphere-occlusion or id-map params when named
system: unknown
missing: which pass or draw chooses it (bind says no pass binds it)
listing needed: no

## G0570
unit: 570
purpose: Vertex shader of the character material effect, skinned, shadow sphere-occlusion, id-map variant; reads the constant table dynamically and fetches vertex streams, writes the interpolators the pixel stage uses. | confidence: medium | because: ctab holds light, eye-position, fog-distance, rim-light and model-alpha names with no samplers; 7 vertex fetches; our variant name says skinned, shadow sphere-occlusion, id-map
look: transforms and lights a character mesh vertex and hands normals, light terms and fog to the pixel stage
inputs: light colour/vector table (c0, c8), eye position c72, fog distance, material colours, rim-light params, bone data when skinned, sphere-occlusion or id-map params when named
system: unknown
missing: which pass or draw chooses it (bind says no pass binds it)
listing needed: no


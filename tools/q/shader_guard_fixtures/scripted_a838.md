## G0091
unit: 91
purpose: Vertex shader of the yBG_BumpMap bump-mapped material; transforms by the world-matrix array and view-projection, with material ambient/diffuse colour and model alpha; uses the eye position for a specular/view vector; uses a specular LOD fade parameter. | confidence: medium | because: bind names the yBG_BumpMap effect, ctab and texture sampler names listed on the sheet (shader draws geometry), and our stand-in variant is spec_fade
look: bump-mapped arena/background geometry and specular
inputs: constants named on the ctab line (lights, material colours, model alpha, matrices), samplers as listed; setters show the model draw code feeding the matrices
system: render100_shaders_materials
missing: the full instruction listing to confirm the exact blend order
listing needed: no

## G0092
unit: 92
purpose: Vertex shader of the yBG_BumpMap bump-mapped material; transforms by the world-matrix array and view-projection, with material ambient/diffuse colour and model alpha; also builds shadow-map projection coordinates from the light projection and view-light matrices; uses the eye position for a specular/view vector; uses a specular LOD fade parameter. | confidence: medium | because: bind names the yBG_BumpMap effect, ctab and texture sampler names listed on the sheet (shader draws geometry), and our stand-in variant is shadow_spec_fade
look: bump-mapped arena/background geometry with shadow and specular
inputs: constants named on the ctab line (lights, material colours, model alpha, matrices, shadow params), samplers as listed; setters show the model draw code feeding the matrices
system: render100_shaders_materials
missing: the full instruction listing to confirm the exact blend order
listing needed: no

## G0093
unit: 93
purpose: Vertex shader of the yBG_BumpMap bump-mapped material; transforms by the world-matrix array and view-projection, with material ambient/diffuse colour and model alpha; samples a vertex light map texture (tf16) scaled by the light-map parameter; uses the eye position for a specular/view vector; uses a specular LOD fade parameter. | confidence: medium | because: bind names the yBG_BumpMap effect, ctab and texture sampler names listed on the sheet (shader draws geometry), and our stand-in variant is spec_fade_vertex_lm
look: bump-mapped arena/background geometry and light-map and specular
inputs: constants named on the ctab line (lights, material colours, model alpha, matrices, light-map param), samplers as listed; setters show the model draw code feeding the matrices
system: unknown
missing: the full instruction listing to confirm the exact blend order
listing needed: no

## G0094
unit: 94
purpose: Vertex shader of the yBG_BumpMap bump-mapped material; transforms by the world-matrix array and view-projection, with material ambient/diffuse colour and model alpha; also builds shadow-map projection coordinates from the light projection and view-light matrices; samples a vertex light map texture (tf16) scaled by the light-map parameter; uses the eye position for a specular/view vector; uses a specular LOD fade parameter. | confidence: medium | because: bind names the yBG_BumpMap effect, ctab and texture sampler names listed on the sheet (shader draws geometry), and our stand-in variant is shadow_spec_fade_vertex_lm
look: bump-mapped arena/background geometry with shadow and light-map and specular
inputs: constants named on the ctab line (lights, material colours, model alpha, matrices, shadow params, light-map param), samplers as listed; setters show the model draw code feeding the matrices
system: render100_shaders_materials
missing: the full instruction listing to confirm the exact blend order
listing needed: no

## G0095
unit: 95
purpose: Pixel shader of the yBG_BumpMap bump-mapped material; samples the diffuse texture (tf0) with the mip bias and normal map (tf4); reads a specular map (tf5); adds a specular term (colour, level, power). | confidence: medium | because: bind names the yBG_BumpMap effect, ctab and texture sampler names listed on the sheet (shader draws geometry), and our stand-in variant is spec_map_alpha_out
look: bump-mapped arena/background geometry and specular
inputs: constants named on the ctab line (lights, material colours, model alpha, matrices), samplers as listed; setters show the model draw code feeding the matrices
system: render100_shaders_materials
missing: the full instruction listing to confirm the exact blend order
listing needed: no

## G0096
unit: 96
purpose: Pixel shader of the yBG_BumpMap bump-mapped material; samples the diffuse texture (tf0) with the mip bias and normal map (tf4); reads a specular map (tf5); adds a specular term (colour, level, power); samples a shadow map (tf12) with the shadow parameters. | confidence: medium | because: bind names the yBG_BumpMap effect, ctab and texture sampler names listed on the sheet (shader draws geometry), and our stand-in variant is shadow_spec_map_alpha_out
look: bump-mapped arena/background geometry with shadow and specular
inputs: constants named on the ctab line (lights, material colours, model alpha, matrices, shadow params), samplers as listed; setters show the model draw code feeding the matrices
system: render100_shaders_materials
missing: the full instruction listing to confirm the exact blend order
listing needed: no

## G0097
unit: 97
purpose: Pixel shader of the yBG_BumpMap bump-mapped material; samples the diffuse texture (tf0) with the mip bias and normal map (tf4); adds a specular term (colour, level, power). | confidence: medium | because: bind names the yBG_BumpMap effect, ctab and texture sampler names listed on the sheet (shader draws geometry), and our stand-in variant is spec_bump_alpha
look: bump-mapped arena/background geometry and specular
inputs: constants named on the ctab line (lights, material colours, model alpha, matrices), samplers as listed; setters show the model draw code feeding the matrices
system: render100_shaders_materials
missing: the full instruction listing to confirm the exact blend order
listing needed: no

## G0098
unit: 98
purpose: Pixel shader of the yBG_BumpMap bump-mapped material; samples the diffuse texture (tf0) with the mip bias and normal map (tf4); adds a specular term (colour, level, power); samples a shadow map (tf12) with the shadow parameters. | confidence: medium | because: bind names the yBG_BumpMap effect, ctab and texture sampler names listed on the sheet (shader draws geometry), and our stand-in variant is shadow_spec_bump_alpha
look: bump-mapped arena/background geometry with shadow and specular
inputs: constants named on the ctab line (lights, material colours, model alpha, matrices, shadow params), samplers as listed; setters show the model draw code feeding the matrices
system: render100_shaders_materials
missing: the full instruction listing to confirm the exact blend order
listing needed: no

## G0099
unit: 99
purpose: Vertex shader of the yBG_BumpMapLM bump-mapped material; transforms by the world-matrix array and view-projection, with material ambient/diffuse colour and model alpha; applies the light-map parameter to carry light-map coordinates; uses the eye position for a specular/view vector. | confidence: medium | because: bind names the yBG_BumpMapLM effect, ctab and texture sampler names listed on the sheet (shader draws geometry), and our stand-in variant is base
look: bump-mapped arena/background geometry and specular
inputs: constants named on the ctab line (lights, material colours, model alpha, matrices, light-map param), samplers as listed; setters show the model draw code feeding the matrices
system: render100_shaders_materials
missing: the full instruction listing to confirm the exact blend order
listing needed: no

## G0100
unit: 100
purpose: Vertex shader of the yBG_BumpMapLM bump-mapped material; transforms by the world-matrix array and view-projection, with material ambient/diffuse colour and model alpha; also builds shadow-map projection coordinates from the light projection and view-light matrices; applies the light-map parameter to carry light-map coordinates; uses the eye position for a specular/view vector. | confidence: medium | because: bind names the yBG_BumpMapLM effect, ctab and texture sampler names listed on the sheet (shader draws geometry), and our stand-in variant is shadow
look: bump-mapped arena/background geometry with shadow and specular
inputs: constants named on the ctab line (lights, material colours, model alpha, matrices, shadow params, light-map param), samplers as listed; setters show the model draw code feeding the matrices
system: render100_shaders_materials
missing: the full instruction listing to confirm the exact blend order
listing needed: no

## G0101
unit: 101
purpose: Vertex shader of the yBG_BumpMapLM bump-mapped material; transforms by the world-matrix array and view-projection, with material ambient/diffuse colour and model alpha; samples a vertex light map texture (tf16) scaled by the light-map parameter; uses the eye position for a specular/view vector. | confidence: medium | because: bind names the yBG_BumpMapLM effect, ctab and texture sampler names listed on the sheet (shader draws geometry), and our stand-in variant is vertex_lm
look: bump-mapped arena/background geometry and light-map and specular
inputs: constants named on the ctab line (lights, material colours, model alpha, matrices, light-map param), samplers as listed; setters show the model draw code feeding the matrices
system: render100_shaders_materials
missing: the full instruction listing to confirm the exact blend order
listing needed: no

## G0102
unit: 102
purpose: Vertex shader of the yBG_BumpMapLM bump-mapped material; transforms by the world-matrix array and view-projection, with material ambient/diffuse colour and model alpha; also builds shadow-map projection coordinates from the light projection and view-light matrices; samples a vertex light map texture (tf16) scaled by the light-map parameter; uses the eye position for a specular/view vector. | confidence: medium | because: bind names the yBG_BumpMapLM effect, ctab and texture sampler names listed on the sheet (shader draws geometry), and our stand-in variant is shadow_vertex_lm
look: bump-mapped arena/background geometry with shadow and light-map and specular
inputs: constants named on the ctab line (lights, material colours, model alpha, matrices, shadow params, light-map param), samplers as listed; setters show the model draw code feeding the matrices
system: render100_shaders_materials
missing: the full instruction listing to confirm the exact blend order
listing needed: no

## G0103
unit: 103
purpose: Vertex shader of the yBG_BumpMapLM bump-mapped material; transforms by the world-matrix array and view-projection, with material ambient/diffuse colour and model alpha; applies the light-map parameter to carry light-map coordinates; uses the eye position for a specular/view vector; uses a specular LOD fade parameter. | confidence: medium | because: bind names the yBG_BumpMapLM effect, ctab and texture sampler names listed on the sheet (shader draws geometry), and our stand-in variant is spec_fade
look: bump-mapped arena/background geometry and specular
inputs: constants named on the ctab line (lights, material colours, model alpha, matrices, light-map param), samplers as listed; setters show the model draw code feeding the matrices
system: unknown
missing: the full instruction listing to confirm the exact blend order
listing needed: no

## G0104
unit: 104
purpose: Vertex shader of the yBG_BumpMapLM bump-mapped material; transforms by the world-matrix array and view-projection, with material ambient/diffuse colour and model alpha; also builds shadow-map projection coordinates from the light projection and view-light matrices; applies the light-map parameter to carry light-map coordinates; uses the eye position for a specular/view vector; uses a specular LOD fade parameter. | confidence: medium | because: bind names the yBG_BumpMapLM effect, ctab and texture sampler names listed on the sheet (shader draws geometry), and our stand-in variant is shadow_spec_fade
look: bump-mapped arena/background geometry with shadow and specular
inputs: constants named on the ctab line (lights, material colours, model alpha, matrices, shadow params, light-map param), samplers as listed; setters show the model draw code feeding the matrices
system: render100_shaders_materials
missing: the full instruction listing to confirm the exact blend order
listing needed: no

## G0105
unit: 105
purpose: Vertex shader of the yBG_BumpMapLM bump-mapped material; transforms by the world-matrix array and view-projection, with material ambient/diffuse colour and model alpha; samples a vertex light map texture (tf16) scaled by the light-map parameter; uses the eye position for a specular/view vector; uses a specular LOD fade parameter. | confidence: medium | because: bind names the yBG_BumpMapLM effect, ctab and texture sampler names listed on the sheet (shader draws geometry), and our stand-in variant is spec_fade_vertex_lm
look: bump-mapped arena/background geometry and light-map and specular
inputs: constants named on the ctab line (lights, material colours, model alpha, matrices, light-map param), samplers as listed; setters show the model draw code feeding the matrices
system: render100_shaders_materials
missing: the full instruction listing to confirm the exact blend order
listing needed: no

## G0106
unit: 106
purpose: Vertex shader of the yBG_BumpMapLM bump-mapped material; transforms by the world-matrix array and view-projection, with material ambient/diffuse colour and model alpha; also builds shadow-map projection coordinates from the light projection and view-light matrices; samples a vertex light map texture (tf16) scaled by the light-map parameter; uses the eye position for a specular/view vector; uses a specular LOD fade parameter. | confidence: medium | because: bind names the yBG_BumpMapLM effect, ctab and texture sampler names listed on the sheet (shader draws geometry), and our stand-in variant is shadow_spec_fade_vertex_lm
look: bump-mapped arena/background geometry with shadow and light-map and specular
inputs: constants named on the ctab line (lights, material colours, model alpha, matrices, shadow params, light-map param), samplers as listed; setters show the model draw code feeding the matrices
system: render100_shaders_materials
missing: the full instruction listing to confirm the exact blend order
listing needed: no

## G0107
unit: 107
purpose: Pixel shader of the yBG_BumpMapLM bump-mapped material; samples the diffuse texture (tf0) with the mip bias and normal map (tf4); reads a specular map (tf5); adds a specular term (colour, level, power); multiplies in a light map (tf13). | confidence: medium | because: bind names the yBG_BumpMapLM effect, ctab and texture sampler names listed on the sheet (shader draws geometry), and our stand-in variant is spec_map_alpha_out
look: bump-mapped arena/background geometry and light-map and specular
inputs: constants named on the ctab line (lights, material colours, model alpha, matrices, light-map param), samplers as listed; setters show the model draw code feeding the matrices
system: render100_shaders_materials
missing: the full instruction listing to confirm the exact blend order
listing needed: no

## G0108
unit: 108
purpose: Pixel shader of the yBG_BumpMapLM bump-mapped material; samples the diffuse texture (tf0) with the mip bias and normal map (tf4); reads a specular map (tf5); adds a specular term (colour, level, power); multiplies in a light map (tf13); samples a shadow map (tf12) with the shadow parameters. | confidence: medium | because: bind names the yBG_BumpMapLM effect, ctab and texture sampler names listed on the sheet (shader draws geometry), and our stand-in variant is shadow_spec_map_alpha_out
look: bump-mapped arena/background geometry with shadow and light-map and specular
inputs: constants named on the ctab line (lights, material colours, model alpha, matrices, shadow params, light-map param), samplers as listed; setters show the model draw code feeding the matrices
system: render100_shaders_materials
missing: the full instruction listing to confirm the exact blend order
listing needed: no

## G0109
unit: 109
purpose: Pixel shader of the yBG_BumpMapLM bump-mapped material; samples the diffuse texture (tf0) with the mip bias and normal map (tf4); adds a specular term (colour, level, power); multiplies in a light map (tf13). | confidence: medium | because: bind names the yBG_BumpMapLM effect, ctab and texture sampler names listed on the sheet (shader draws geometry), and our stand-in variant is base
look: bump-mapped arena/background geometry and light-map and specular
inputs: constants named on the ctab line (lights, material colours, model alpha, matrices, light-map param), samplers as listed; setters show the model draw code feeding the matrices
system: render100_shaders_materials
missing: the full instruction listing to confirm the exact blend order
listing needed: no

## G0110
unit: 110
purpose: Pixel shader of the yBG_BumpMapLM bump-mapped material; samples the diffuse texture (tf0) with the mip bias and normal map (tf4); adds a specular term (colour, level, power); multiplies in a light map (tf13); samples a shadow map (tf12) with the shadow parameters. | confidence: medium | because: bind names the yBG_BumpMapLM effect, ctab and texture sampler names listed on the sheet (shader draws geometry), and our stand-in variant is shadow
look: bump-mapped arena/background geometry with shadow and light-map and specular
inputs: constants named on the ctab line (lights, material colours, model alpha, matrices, shadow params, light-map param), samplers as listed; setters show the model draw code feeding the matrices
system: render100_shaders_materials
missing: the full instruction listing to confirm the exact blend order
listing needed: no

## G0111
unit: 111
purpose: Vertex shader of the yBG_Default background material; transforms by the world-matrix array and view-projection, with sky/ground/directional light colour (vertex lighting) and material ambient/diffuse colour and model alpha. | confidence: medium | because: bind names the yBG_Default effect, ctab and texture sampler names listed on the sheet (shader draws geometry), and our stand-in variant is base
look: arena/background geometry
inputs: constants named on the ctab line (lights, material colours, model alpha, matrices), samplers as listed; setters show the model draw code feeding the matrices
system: render100_textures
missing: the full instruction listing to confirm the exact blend order
listing needed: no

## G0112
unit: 112
purpose: Vertex shader of the yBG_Default background material; transforms by the world-matrix array and view-projection, with sky/ground/directional light colour (vertex lighting) and material ambient/diffuse colour and model alpha; also builds shadow-map projection coordinates from the light projection and view-light matrices. | confidence: medium | because: bind names the yBG_Default effect, ctab and texture sampler names listed on the sheet (shader draws geometry), and our stand-in variant is shadow
look: arena/background geometry with shadow
inputs: constants named on the ctab line (lights, material colours, model alpha, matrices, shadow params), samplers as listed; setters show the model draw code feeding the matrices
system: render100_textures
missing: the full instruction listing to confirm the exact blend order
listing needed: no

## G0113
unit: 113
purpose: Vertex shader of the yBG_Default background material; transforms by the world-matrix array and view-projection, with sky/ground/directional light colour (vertex lighting) and material ambient/diffuse colour and model alpha; samples a vertex light map texture (tf16) scaled by the light-map parameter. | confidence: medium | because: bind names the yBG_Default effect, ctab and texture sampler names listed on the sheet (shader draws geometry), and our stand-in variant is vertex_lm
look: arena/background geometry and light-map
inputs: constants named on the ctab line (lights, material colours, model alpha, matrices, light-map param), samplers as listed; setters show the model draw code feeding the matrices
system: render100_textures
missing: the full instruction listing to confirm the exact blend order
listing needed: no

## G0114
unit: 114
purpose: Vertex shader of the yBG_Default background material; transforms by the world-matrix array and view-projection, with sky/ground/directional light colour (vertex lighting) and material ambient/diffuse colour and model alpha; also builds shadow-map projection coordinates from the light projection and view-light matrices; samples a vertex light map texture (tf16) scaled by the light-map parameter; passes a noise term. | confidence: medium | because: bind names the yBG_Default effect, ctab and texture sampler names listed on the sheet (shader draws geometry), and our stand-in variant is shadow_noise_vertex_lm
look: arena/background geometry with shadow and light-map with noise
inputs: constants named on the ctab line (lights, material colours, model alpha, matrices, shadow params, light-map param), samplers as listed; setters show the model draw code feeding the matrices
system: render100_textures
missing: the full instruction listing to confirm the exact blend order
listing needed: no

## G0115
unit: 115
purpose: Vertex shader of the yBG_Default background material; transforms by the world-matrix array and view-projection, with sky/ground/directional light colour (vertex lighting) and material ambient/diffuse colour and model alpha; uses the eye position for a specular/view vector. | confidence: medium | because: bind names the yBG_Default effect, ctab and texture sampler names listed on the sheet (shader draws geometry), and our stand-in variant is specular
look: arena/background geometry and specular
inputs: constants named on the ctab line (lights, material colours, model alpha, matrices), samplers as listed; setters show the model draw code feeding the matrices
system: render100_shaders_materials
missing: the full instruction listing to confirm the exact blend order
listing needed: no

## G0116
unit: 116
purpose: Vertex shader of the yBG_Default background material; transforms by the world-matrix array and view-projection, with sky/ground/directional light colour (vertex lighting) and material ambient/diffuse colour and model alpha; also builds shadow-map projection coordinates from the light projection and view-light matrices; uses the eye position for a specular/view vector. | confidence: medium | because: bind names the yBG_Default effect, ctab and texture sampler names listed on the sheet (shader draws geometry), and our stand-in variant is shadow_specular
look: arena/background geometry with shadow and specular
inputs: constants named on the ctab line (lights, material colours, model alpha, matrices, shadow params), samplers as listed; setters show the model draw code feeding the matrices
system: render100_shaders_materials
missing: the full instruction listing to confirm the exact blend order
listing needed: no

## G0117
unit: 117
purpose: Vertex shader of the yBG_Default background material; transforms by the world-matrix array and view-projection, with sky/ground/directional light colour (vertex lighting) and material ambient/diffuse colour and model alpha; samples a vertex light map texture (tf16) scaled by the light-map parameter; uses the eye position for a specular/view vector. | confidence: medium | because: bind names the yBG_Default effect, ctab and texture sampler names listed on the sheet (shader draws geometry), and our stand-in variant is specular_vertex_lm
look: arena/background geometry and light-map and specular
inputs: constants named on the ctab line (lights, material colours, model alpha, matrices, light-map param), samplers as listed; setters show the model draw code feeding the matrices
system: render100_shaders_materials
missing: the full instruction listing to confirm the exact blend order
listing needed: no

## G0118
unit: 118
purpose: Vertex shader of the yBG_Default background material; transforms by the world-matrix array and view-projection, with sky/ground/directional light colour (vertex lighting) and material ambient/diffuse colour and model alpha; also builds shadow-map projection coordinates from the light projection and view-light matrices; samples a vertex light map texture (tf16) scaled by the light-map parameter; uses the eye position for a specular/view vector. | confidence: medium | because: bind names the yBG_Default effect, ctab and texture sampler names listed on the sheet (shader draws geometry), and our stand-in variant is shadow_specular_vertex_lm
look: arena/background geometry with shadow and light-map and specular
inputs: constants named on the ctab line (lights, material colours, model alpha, matrices, shadow params, light-map param), samplers as listed; setters show the model draw code feeding the matrices
system: render100_shaders_materials
missing: the full instruction listing to confirm the exact blend order
listing needed: no

## G0119
unit: 119
purpose: Vertex shader of the yBG_Default background material; transforms by the world-matrix array and view-projection, with sky/ground/directional light colour (vertex lighting) and material ambient/diffuse colour and model alpha; samples a vertex light map texture (tf16) scaled by the light-map parameter; passes a noise term. | confidence: medium | because: bind names the yBG_Default effect, ctab and texture sampler names listed on the sheet (shader draws geometry), and our stand-in variant is noise_vertex_lm
look: arena/background geometry and light-map with noise
inputs: constants named on the ctab line (lights, material colours, model alpha, matrices, light-map param), samplers as listed; setters show the model draw code feeding the matrices
system: render100_textures
missing: the full instruction listing to confirm the exact blend order
listing needed: no

## G0120
unit: 120
purpose: Vertex shader of the yBG_Default background material; transforms by the world-matrix array and view-projection, with sky/ground/directional light colour (vertex lighting) and material ambient/diffuse colour and model alpha; uses the eye position for a specular/view vector; variant is named edge fade (rim-style fade). | confidence: medium | because: bind names the yBG_Default effect, ctab and texture sampler names listed on the sheet (shader draws geometry), and our stand-in variant is edge_fade
look: arena/background geometry and specular
inputs: constants named on the ctab line (lights, material colours, model alpha, matrices), samplers as listed; setters show the model draw code feeding the matrices
system: render100_shaders_materials
missing: the full instruction listing to confirm the exact blend order
listing needed: no


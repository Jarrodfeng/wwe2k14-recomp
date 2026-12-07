// S115 ASSETLOAD (docs\research\s115\ASSETLOAD.md): the asset loader's bodies, compiled ONCE per program (asset_load.h says why and how; S115 ASSETONE:
// every build that compiles a unit including asset_load.h lists this file, the other units see the declarations only).

// stb_image compiled INTO this translation unit, static (crowd_body.cpp's rule: no stbi_* symbol leaves it; the game exe and the phone library must not
// export stbi_*, the SDK's own copy would be rebound by symbol interposition on Android). The same defines as every unit that included the loader's
// bodies before the split (PNG + JPEG), so the bodies decode exactly as they did. pac.h / stage_media.h need it declared before asset_load.h.
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#pragma clang diagnostic ignored "-Wunused-parameter"
#pragma clang diagnostic ignored "-Wsign-compare"
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#endif
#if __has_include("stb_image.h")
#include "stb_image.h"
#else
#include "../../thirdparty/rexglue-sdk-src/thirdparty/stb/stb_image.h"  // (main checkout layout; the build gives the folder with -I)
#endif
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

#include "asset_load.h"
#include "asset_load_impl.h"

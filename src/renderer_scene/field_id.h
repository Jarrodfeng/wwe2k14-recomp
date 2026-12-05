// S112 FIELDID: a constant field's identity as an integer, fixed once per effect variant, so the per-frame resolvers (front_end.cpp Resolve, char_effects.cpp
// ResolveChar) choose a field's branch by an integer compare instead of a string compare chain (~6,250 resolves a frame in a match; HOSTCPU.md candidate C2).
//
// How the picture stays byte-identical: the resolvers keep their text (`name == "ViewProj"` ...); only `name`'s type changes to FieldKey. Its operator==
// takes the literal through FieldLit, whose consteval constructor turns the literal into ITS id at compile time and refuses (a compile error) a literal this
// list does not hold. A field of an effect table gets its id from FieldIdOf(name) (KeysOfFields, once per variant). So `key == "X"` is true exactly when
// the field's name is "X", provided every listed name is distinct: tools\scene\pacing_unit.cpp FieldIdTests checks that, and that every field of every
// generated table (fx_tables.h kTables) is given the id of its own name (--plant-fieldkey shifts the ids by one field: the check must fail).
// A name the list does not hold is FieldId::Unknown: no branch matches it, as no literal matched it before (the resolver returns false, the caller counts it).
//
// Pure header (no renderer, no assets): draw_lists.h and the offline units include it.
#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace rdr_scene {

// Every field name the two resolvers compare against (the union of front_end.cpp Resolve and char_effects.cpp ResolveChar). A resolver literal missing
// here does not compile (FieldLit); a name added here that no resolver compares is harmless.
#define RDR_FIELD_NAMES(X)                                                                                                                              \
  X(ViewProj) X(WorldMatrixArray) X(Bools) X(WorldMatrix) X(MatAmbCol) X(MatDifCol) X(ChangeColor) X(MdlAlpha) X(DifLghCol) X(DifLghVec)               \
  X(FirstLightVec) X(vMin) X(fvMin) X(LightMin) X(SkyDir) X(SkyCol) X(GroundCol) X(LightMapParam) X(EyePos) X(Time) X(SL_Scale) X(UVScroll0)             \
  X(UVScroll1) X(MipmapBias) X(SpecularCol) X(SpecularLev) X(SpecularPow) X(iSpecularPow) X(PlaneInv) X(CameraViewProj) X(TexProjLight) X(ViewLight)    \
  X(ShadowPrm) X(SpeLodParam) X(ReflectAlpha) X(Noise) X(NoiseParam) X(ConvScreen) X(FogDistance) X(NormalFlip) X(Param1) X(Param0) X(Sweat) X(Blood)   \
  X(BSSBldClr) X(SphereOccP) X(SphereOccV) X(TexProjLightXY) X(TexProjLightW) X(ViewLightDepth) X(RimLightDepth) X(RimLightParam3) X(RimLightParam)     \
  X(KeyLightColor) X(KeyLightVec) X(NoiseLodParam) X(Level) X(DifLghMax) X(DifLghMaxA) X(LightLimit) X(fvLightLimit) X(SSS) X(SSSSinCol2) X(HdLig)      \
  X(Reflect) X(SpecCubPrm1) X(SpecCubPrm3) X(HairSpeParam) X(SpeCol1) X(SpeCol2) X(NoiseTile) X(NoiseTileF) X(View) X(MuscleParam) X(MuscleUV)          \
  X(WrinkUV) X(IdMapCol) X(IdMapLvLst) X(WklLvLst) X(SS) X(SSColor) X(FogColor) X(DebugPS0) X(DebugPS1)

enum class FieldId : uint16_t {
  Unknown = 0,
#define RDR_FIELD_ENUM(n) n,
  RDR_FIELD_NAMES(RDR_FIELD_ENUM)
#undef RDR_FIELD_ENUM
  Count
};

// kFieldNames[id] = the name of id (index 0 = Unknown = "").
inline constexpr const char* kFieldNames[] = {
    "",
#define RDR_FIELD_TEXT(n) #n,
    RDR_FIELD_NAMES(RDR_FIELD_TEXT)
#undef RDR_FIELD_TEXT
};
static_assert(sizeof(kFieldNames) / sizeof(kFieldNames[0]) == size_t(FieldId::Count), "field_id.h: one name per FieldId");

constexpr FieldId FieldIdOf(std::string_view s) {
  for (size_t i = 1; i < size_t(FieldId::Count); ++i)
    if (s == kFieldNames[i]) return FieldId(i);
  return FieldId::Unknown;
}
constexpr FieldId FieldIdOf(const char* s) { return s ? FieldIdOf(std::string_view(s)) : FieldId::Unknown; }
constexpr const char* FieldName(FieldId id) { return size_t(id) < size_t(FieldId::Count) ? kFieldNames[size_t(id)] : ""; }

inline void FieldNameNotListed() {}   // not constexpr: reaching it inside FieldLit's consteval constructor is the compile error

// A string literal on the right of `key == "X"`, turned into its id at compile time.
struct FieldLit {
  FieldId id;
  template <size_t N>
  consteval FieldLit(const char (&s)[N]) : id(FieldIdOf(std::string_view(s, N - 1))) {
    if (id == FieldId::Unknown) FieldNameNotListed();   // a resolver compares a name RDR_FIELD_NAMES does not list: add it there
  }
};

// The field a resolver is asked for. Made from a name once (Of), compared with literals for free.
struct FieldKey {
  FieldId id = FieldId::Unknown;
  static constexpr FieldKey Of(std::string_view s) { return FieldKey{FieldIdOf(s)}; }
  static constexpr FieldKey Of(const char* s) { return FieldKey{FieldIdOf(s)}; }
  friend constexpr bool operator==(FieldKey k, FieldLit l) { return k.id == l.id; }
};

// Unit only (tools\scene\pacing_unit.cpp --plant-fieldkey): KeysOfFields gives field k the id of field k + 1 (a key that names another field's branch).
inline std::atomic<bool> g_plant_field_key_shift{false};

// The keys of one variant's fields (fx_tables.h fxt::Field: `.name`), in the table's order. Built once per variant (front_end.cpp FieldKeysOf).
template <class F>
std::vector<FieldKey> KeysOfFields(const F* fields, uint32_t n) {
  std::vector<FieldKey> v(n);
  const uint32_t shift = (g_plant_field_key_shift.load(std::memory_order_relaxed) && n > 1) ? 1u : 0u;
  for (uint32_t k = 0; k < n; ++k) v[k] = FieldKey::Of(fields[(k + shift) % n].name);
  return v;
}

}  // namespace rdr_scene

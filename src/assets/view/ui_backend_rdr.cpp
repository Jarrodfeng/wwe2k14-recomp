// S115 V1WINDOW (VIEWRDR V1): see ui_backend_rdr.h. The input rules (what the UI swallows) are the Win32 / D3D11 and SDL3 / Vulkan backends' own
// (ui_backend_win32_dx11.cpp, ui_backend_sdl3_vk.cpp); the drawing and the textures go to our renderer through OwnUiHost.
#include "ui_backend_rdr.h"

#ifdef _WIN32
#include <windows.h>
#endif
#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <set>
#include <vector>

#include "backends/imgui_impl_sdl3.h"
#ifdef _WIN32
#include "backends/imgui_impl_win32.h"
#endif
#include "../../renderer/bc_decode.h"
#include "imgui_overlay_list.h"
#include "renderer.h"
#include "shot.h"
#include "ui_backend_common.h"

#ifdef _WIN32
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);
#endif

namespace view {
namespace ui {

OwnUiHost* AsOwnUiHost(Renderer* r) { return dynamic_cast<OwnUiHost*>(r); }

namespace {

class OwnBackend final : public Backend {
 public:
  OwnBackend(OwnInput in, void* window, Renderer* r, OwnUiHost* host) : in_(in), window_(window), r_(r), host_(host) {}
  ~OwnBackend() override {
    if (!inited_) return;
    for (ImTextureData* t : ImGui::GetPlatformIO().Textures)  // Dear ImGui's own textures (the font atlas) go with their backend
      if (t->RefCount == 1) DestroyTex(t);
    host_->SetUiList(nullptr);
    for (uint32_t id : own_) host_->FreeUiTexture(id);
    own_.clear();
    ImGuiIO& io = ImGui::GetIO();
    io.BackendRendererName = nullptr;
    io.BackendFlags &= ~(ImGuiBackendFlags_RendererHasVtxOffset | ImGuiBackendFlags_RendererHasTextures);
#ifdef _WIN32
    if (in_ == OwnInput::kWin32) ImGui_ImplWin32_Shutdown();
#endif
    if (in_ == OwnInput::kSdl3) ImGui_ImplSDL3_Shutdown();
  }
  bool Init(std::string& err) override {
    if (in_ == OwnInput::kWin32) {
#ifdef _WIN32
      if (!ImGui_ImplWin32_Init(window_)) { err = "ImGui_ImplWin32_Init failed"; return false; }
#else
      err = "no Win32 input in this build";
      return false;
#endif
    } else if (!ImGui_ImplSDL3_InitForOther(static_cast<SDL_Window*>(window_))) {
      err = "ImGui_ImplSDL3_InitForOther failed";
      return false;
    }
    ImGuiIO& io = ImGui::GetIO();
    io.BackendRendererName = "rdr_overlay";
    io.BackendFlags |= ImGuiBackendFlags_RendererHasVtxOffset;  // (each command's VtxOffset is honoured: OverlayDraw::base_vertex)
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;   // (Dear ImGui 1.92's texture requests are served in RenderDrawData: UpdateTex)
    inited_ = true;
    return true;
  }
  void NewFrame() override {
#ifdef _WIN32
    if (in_ == OwnInput::kWin32) ImGui_ImplWin32_NewFrame();
#endif
    if (in_ == OwnInput::kSdl3) ImGui_ImplSDL3_NewFrame();
  }
  // The frame's UI: texture requests first (a draw may name a texture made this frame), then the list, handed to the renderer for the present.
  void RenderDrawData() override {
    ImDrawData* dd = ImGui::GetDrawData();
    if (!dd) return;
    if (dd->Textures)
      for (ImTextureData* t : *dd->Textures)
        if (t->Status != ImTextureStatus_OK) UpdateTex(t);
    auto list = std::make_shared<rdr::OverlayList>();
    if (!BuildOverlayList(dd, *list) && !said_id_) said_id_ = true, std::fprintf(stderr, "[own][ui] a draw named a texture id over 32 bits: left out\n");
    if (OverlayListBytes(*list) > kOverlayRoomBytes && !said_room_)
      said_room_ = true, std::fprintf(stderr, "[own][ui] the UI's list is %llu bytes, over the renderer's overlay room (%llu): not drawn this frame\n",
                                      static_cast<unsigned long long>(OverlayListBytes(*list)), static_cast<unsigned long long>(kOverlayRoomBytes));
    host_->SetUiList(std::move(list));
  }
  float Dpi() override {
#ifdef _WIN32
    if (in_ == OwnInput::kWin32) return std::max(1.f, (float)GetDpiForWindow((HWND)window_) / 96.f);
#endif
    SDL_Window* w = static_cast<SDL_Window*>(window_);
#ifdef __ANDROID__
    int pw = 0, ph = 0, ww = 0, wh = 0;  // (ui_backend_sdl3_vk.cpp Dpi: the phone launcher's UI scale)
    SDL_GetWindowSizeInPixels(w, &pw, &ph);
    SDL_GetWindowSize(w, &ww, &wh);
    const float ui = SDL_GetWindowDisplayScale(w) / (ww > 0 ? float(pw) / float(ww) : 1.f);
    return ui > 0.5f && ui < 8 ? ui : 1.f;
#else
    return std::max(1.f, SDL_GetWindowDisplayScale(w));
#endif
  }
  bool Message(void* hw, unsigned msg, uintptr_t wp, intptr_t lp, bool dragging, intptr_t& out) override {
    ImGuiIO& io = ImGui::GetIO();
    if (in_ == OwnInput::kSdl3) {  // (ui_backend_sdl3_vk.cpp Message)
      if (msg != kSdlEventMsg) return false;
      const SDL_Event* ev = (const SDL_Event*)wp;
      ImGui_ImplSDL3_ProcessEvent(ev);
      const bool popup = ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId);
      bool swallow = false;
      switch (ev->type) {
        case SDL_EVENT_MOUSE_BUTTON_DOWN: case SDL_EVENT_MOUSE_BUTTON_UP: case SDL_EVENT_MOUSE_MOTION: case SDL_EVENT_MOUSE_WHEEL:
          swallow = io.WantCaptureMouse && !dragging;
          break;
        case SDL_EVENT_KEY_DOWN: case SDL_EVENT_KEY_UP: case SDL_EVENT_TEXT_INPUT:
          swallow = io.WantCaptureKeyboard || io.WantTextInput || popup;
          break;
        default: break;
      }
      if (swallow) out = 0;
      return swallow;
    }
#ifdef _WIN32
    ImGui_ImplWin32_WndProcHandler((HWND)hw, msg, wp, lp);  // (ui_backend_win32_dx11.cpp Message)
    if (msg == WM_DPICHANGED) {
      const RECT* rc = (const RECT*)lp;
      SetWindowPos((HWND)hw, nullptr, rc->left, rc->top, rc->right - rc->left, rc->bottom - rc->top, SWP_NOZORDER | SWP_NOACTIVATE);
      out = 0;
      return true;
    }
    const bool popup = ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId);
    bool swallow = false;
    switch (msg) {
      case WM_LBUTTONDOWN: case WM_LBUTTONUP: case WM_LBUTTONDBLCLK: case WM_RBUTTONDOWN: case WM_RBUTTONUP:
      case WM_MBUTTONDOWN: case WM_MBUTTONUP: case WM_MOUSEMOVE: case WM_MOUSEWHEEL:
        swallow = io.WantCaptureMouse && !dragging;
        break;
      case WM_KEYDOWN: case WM_KEYUP: case WM_CHAR: case WM_SYSKEYDOWN: case WM_SYSKEYUP:
        swallow = io.WantCaptureKeyboard || io.WantTextInput || popup;
        break;
    }
    if (swallow) out = 0;
    return swallow;
#else
    (void)hw, (void)lp;
    return false;
#endif
  }
  // bc3 = the DXT5 blocks of a w x h sheet (the UI's font sheet): decoded on the CPU (overlay images are RGBA8).
  ImTextureID MakeTexture(const uint8_t* px, int w, int h, bool bc3) override {
    if (!px || w <= 0 || h <= 0) return 0;
    std::vector<uint8_t> rgba;
    if (bc3) {
      rgba.resize(size_t(w) * size_t(h) * 4);
      const size_t bytes = rdr::bc::EncodedBytes(rdr::Format::BC3, uint32_t(w), uint32_t(h));
      if (!rdr::bc::Decode(rdr::Format::BC3, px, bytes, uint32_t(w), uint32_t(h), rgba.data())) return 0;
      px = rgba.data();
    }
    const uint32_t id = host_->MakeUiTexture(px, w, h);
    if (id) own_.insert(id);
    return ImTextureID(id);
  }
  void FreeTexture(ImTextureID id) override {
    const auto it = own_.find(uint32_t(id));
    if (uint64_t(id) > 0xFFFFFFFFull || it == own_.end()) return;
    host_->FreeUiTexture(*it);
    own_.erase(it);
  }
  // S115 TEFIX's updatable UI texture (the TRON EDITOR's UV bar): the same size again, written into the texture's image in place (no wait).
  bool UpdateTexture(ImTextureID id, const uint8_t* rgba, int w, int h) override {
    if (uint64_t(id) > 0xFFFFFFFFull || !own_.count(uint32_t(id))) return false;
    return host_->UpdateUiTexture(uint32_t(id), rgba, w, h);
  }
  void ListModels(std::vector<ModelMeta>& out) override { ListRendererModels(*r_, out); }
  bool LookLit() override { return r_->LookLit(); }
  bool GrabBackBuffer(std::vector<uint8_t>& bgra, int& w, int& h, std::string& err) override { return r_->GrabBackBuffer(bgra, w, h, err); }
  bool WritePng(const std::string& path, const uint8_t* bgra, int w, int h, std::string& err) override { return view::WritePng(path, bgra, w, h, err); }
  std::string SystemFont(const char* file) override {  // (ui_backend_sdl3_vk.cpp SystemFont)
#ifdef _WIN32
    const char* wd = std::getenv("WINDIR");
    if (!wd) return std::string();
    std::filesystem::path p = std::filesystem::path(wd) / "Fonts" / file;
    std::error_code ec;
    if (!std::filesystem::exists(p, ec)) return std::string();
    const auto u = p.u8string();
    return std::string(u.begin(), u.end());
#elif defined(__ANDROID__)
    const bool heavy = std::string(file) == "ariblk.ttf";
    static const char* const kText[] = {"/system/fonts/Roboto-Regular.ttf", "/system/fonts/NotoSans-Regular.ttf"};
    static const char* const kHeavy[] = {"/system/fonts/Roboto-Black.ttf", "/system/fonts/Roboto-Bold.ttf"};
    std::error_code ec;
    for (const char* f : heavy ? kHeavy : kText)
      if (std::filesystem::exists(f, ec)) return f;
    return std::string();
#else
    (void)file;
    return std::string();
#endif
  }

 private:
  // Dear ImGui 1.92's texture requests (the dynamic font atlas): made / rewritten whole as RGBA8 overlay images; destroyed once unused.
  void UpdateTex(ImTextureData* t) {
    if (t->Status == ImTextureStatus_WantCreate || t->Status == ImTextureStatus_WantUpdates) {
      const size_t n = size_t(t->Width) * size_t(t->Height);
      std::vector<uint8_t> rgba(n * 4);
      const uint8_t* src = static_cast<const uint8_t*>(t->GetPixels());
      if (t->Format == ImTextureFormat_RGBA32) std::memcpy(rgba.data(), src, n * 4);
      else
        for (size_t i = 0; i < n; ++i) rgba[i * 4] = rgba[i * 4 + 1] = rgba[i * 4 + 2] = 255, rgba[i * 4 + 3] = src[i];  // (Alpha8: white with that alpha)
      const uint32_t old = uint32_t(t->TexID);
      if (t->Status == ImTextureStatus_WantUpdates && old && host_->UpdateUiTexture(old, rgba.data(), t->Width, t->Height)) {
        t->SetStatus(ImTextureStatus_OK);
        return;
      }
      if (old) host_->FreeUiTexture(old), own_.erase(old);
      const uint32_t id = host_->MakeUiTexture(rgba.data(), t->Width, t->Height);
      if (id) own_.insert(id);
      else std::fprintf(stderr, "[own][ui] Dear ImGui texture %dx%d could not be made\n", t->Width, t->Height);
      t->SetTexID(ImTextureID(id));
      t->SetStatus(ImTextureStatus_OK);
    } else if (t->Status == ImTextureStatus_WantDestroy && t->UnusedFrames > 0) {
      DestroyTex(t);
    }
  }
  void DestroyTex(ImTextureData* t) {
    if (const uint32_t id = uint32_t(t->TexID)) host_->FreeUiTexture(id), own_.erase(id);
    t->SetTexID(ImTextureID_Invalid);
    t->SetStatus(ImTextureStatus_Destroyed);
  }

  OwnInput in_;
  void* window_;
  Renderer* r_;
  OwnUiHost* host_;
  std::set<uint32_t> own_;  // the overlay ids this backend made (MakeTexture + Dear ImGui's textures)
  bool inited_ = false, said_id_ = false, said_room_ = false;
};

}  // namespace

std::unique_ptr<Backend> MakeOwnBackend(OwnInput input, void* window, Renderer* r, std::string& err) {
  OwnUiHost* host = AsOwnUiHost(r);
  if (!host) { err = "this window's UI on our renderer needs --backend own"; return nullptr; }
  if (!window) { err = "no window for the UI"; return nullptr; }
  return std::make_unique<OwnBackend>(input, window, r, host);
}

}  // namespace ui
}  // namespace view

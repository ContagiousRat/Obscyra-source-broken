// lang: C++17   file: ui.cpp   target: Windows 11, MSVC
// Obscyra pixel-noir menu
// Replaces crime's lazyui-based ui.cpp; plugs into render_t::render_menu() via ui::render()

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#define IMGUI_DEFINE_MATH_OPERATORS
#include "ui.hpp"
#include <imgui.h>
#include <imgui_internal.h>
#include <settings.h>
#include <features/keybind/keybind.h>
#include <features/spotify/spotify.h>
#include <cache/cache.h>
#include <memory/memory.h>
#include <Offsets/Offsets.hpp>
#include <game/game.h>
#include <gamesupport/gamesupport.h>

#include <features/esp/esp_preview.h>
#include <features/native_chams/NativeChams.h>
#include <features/highlight_chams/highlight_chams.h>

#include <cmath>
#include <cstring>
#include <chrono>
#include <map>
#include <string>
#include <algorithm>
#include <vector>
#include <mutex>
#include <fstream>
#include <atomic>
#include <thread>
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#include <features/config/config.h>
#include <features/skinchanger/skinchanger.h>
#include <features/silentaim/raycast_silent.h>
#include <features/avatarmanager/avatarmanager.h>
#include <memory>
extern std::unique_ptr<AvatarManager> g_avatar_manager;  // defined in render.cpp — render.h has same extern

// ─── Palette (loverboy-style deep-navy / accent from settings) ──────────────────
// Uniform window alpha — all surfaces share the same transparency level.
static constexpr float kA = 1.0f;   // fully opaque — uniform brightness on every surface

namespace T {
    static ImVec4 ACCENT{ 232 / 255.f, 64 / 255.f, 122 / 255.f, 1.f }; // synced from settings::ui::accent_color each frame
    static ImVec4 WINDOW{ 2 / 255.f,   7 / 255.f,  21 / 255.f, kA }; // deep navy window fill
    static ImVec4 GROUP{ 0 / 255.f,  16 / 255.f,  31 / 255.f, kA }; // group fill
    static ImVec4 CTRL{ 0 / 255.f,  16 / 255.f,  29 / 255.f, kA }; // control fill
    static ImVec4 CTRLH{ 8 / 255.f,  30 / 255.f,  48 / 255.f, kA }; // control hover
    static ImVec4 BORDER{ 23 / 255.f,  30 / 255.f,  42 / 255.f, 1.f }; // hairline
    static constexpr ImVec4 STEEL{ 116 / 255.f, 152 / 255.f, 179 / 255.f, 1.f }; // window / steel edge
    static constexpr ImVec4 GACC{ 82 / 255.f, 156 / 255.f, 188 / 255.f, 1.f }; // group header label
    static ImVec4 TXT{ 235 / 255.f, 240 / 255.f, 248 / 255.f, 1.f };
    static ImVec4 DIM{ 120 / 255.f, 138 / 255.f, 158 / 255.f, 1.f };
    static constexpr ImVec4 RED{ 200 / 255.f,  60 / 255.f,  60 / 255.f, 1.f };
    static constexpr ImVec4 GREEN{ 55 / 255.f, 175 / 255.f,  75 / 255.f, 1.f };
}

// ─── Helpers ────────────────────────────────────────────────────────────────
static inline ImU32 U32(const ImVec4& c) { return ImGui::ColorConvertFloat4ToU32(c); }
static inline ImVec4 Lerp4(ImVec4 a, ImVec4 b, float t) {
    return { a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t };
}
static inline float Clamp01(float v) { return v < 0.f ? 0.f : (v > 1.f ? 1.f : v); }
// accent as ImU32 with a custom alpha (0-255) — any element using this follows the UI accent
static inline ImU32 AccA(int a) { ImVec4 c = T::ACCENT; c.w = (float)a / 255.f; return ImGui::ColorConvertFloat4ToU32(c); }
// lightened accent (for hover states), with a custom alpha
static inline ImU32 AccLight(int a) { ImVec4 c = Lerp4(T::ACCENT, ImVec4{ 1,1,1,1 }, 0.25f); c.w = (float)a / 255.f; return ImGui::ColorConvertFloat4ToU32(c); }
static float& HoverAnim(const char* id) {
    static std::map<std::string, float> g;
    return g[id];
}

// ─── Window / nav state ─────────────────────────────────────────────────────
//  Menu visibility is driven by ui::g_menu_visible, which render_t::start_render()
//  sets after it toggles WS_EX_TRANSPARENT.  ui.cpp has NO INSERT handler — that
//  eliminates the dual-handler desync that blocked Roblox mouse input.
static int  g_tab = 1;   // feature pages; 9=Players, 10=Theme, 11=Configs
static bool s_rivals_rage_active = false;    // Rivals Rage: auto-find nearest, tp behind, kill
static bool          s_rg_tp_locked = false;
static math::vector3 s_rg_tp_lock_pos = {};
static uint64_t      s_rg_tp_lock_prim = 0;
static bool          s_rbot_tp_locked = false;
static math::vector3 s_rbot_tp_lock_pos = {};
static uint64_t      s_rbot_tp_lock_prim = 0;
// ─── Rage Bot keybind teleport ───────────────────────────────────────────────

static constexpr float kW = 700.f;   // window size (-5px narrower)
static constexpr float kH = 760.f;   // (+5px taller)

// ─── ImGui Style helper ─────────────────────────────────────────────────────
static void apply_theme() {
    ImGuiStyle& s = ImGui::GetStyle();
    // loverboy is flat and thin — no rounding, 1px hairline borders
    s.WindowRounding = 11.f; s.ChildRounding = 8.f; s.FrameRounding = 6.f;
    s.ScrollbarRounding = 6.f; s.GrabRounding = 6.f; s.PopupRounding = 9.f;
    s.WindowBorderSize = 1.f; s.FrameBorderSize = 1.f; s.ChildBorderSize = 1.f;
    s.PopupBorderSize = 1.f;
    s.WindowPadding = { 17.f,17.f }; s.FramePadding = { 10.f,7.f };
    s.ItemSpacing = { 11.f,9.f };  s.ItemInnerSpacing = { 7.f,6.f };
    s.ScrollbarSize = 4.f; s.GrabMinSize = 7.f;
    ImVec4 scrollThumb = Lerp4(T::ACCENT, T::DIM, 0.25f); // follows the UI accent
    ImVec4* c = s.Colors;
    c[ImGuiCol_WindowBg] = T::WINDOW;
    c[ImGuiCol_ChildBg] = T::GROUP;
    c[ImGuiCol_Border] = T::BORDER;
    c[ImGuiCol_FrameBg] = T::CTRL;
    c[ImGuiCol_FrameBgHovered] = T::CTRLH;
    c[ImGuiCol_FrameBgActive] = T::CTRLH;
    c[ImGuiCol_Header] = T::CTRL;
    c[ImGuiCol_HeaderHovered] = T::CTRLH;
    c[ImGuiCol_HeaderActive] = T::ACCENT;
    c[ImGuiCol_Button] = T::CTRL;
    c[ImGuiCol_ButtonHovered] = T::CTRLH;
    c[ImGuiCol_ButtonActive] = T::ACCENT;
    c[ImGuiCol_SliderGrab] = T::ACCENT;
    c[ImGuiCol_SliderGrabActive] = Lerp4(T::ACCENT, { 1,1,1,1 }, 0.2f);
    c[ImGuiCol_CheckMark] = T::ACCENT;
    c[ImGuiCol_Text] = T::TXT;
    c[ImGuiCol_TextDisabled] = T::DIM;
    c[ImGuiCol_ScrollbarBg] = T::WINDOW;
    c[ImGuiCol_ScrollbarGrab] = scrollThumb;
    c[ImGuiCol_ScrollbarGrabHovered] = T::ACCENT;
    c[ImGuiCol_ScrollbarGrabActive] = T::ACCENT;
    c[ImGuiCol_TitleBg] = T::GROUP;
    c[ImGuiCol_TitleBgActive] = T::GROUP;
    c[ImGuiCol_PopupBg] = ImVec4{ 1 / 255.f, 10 / 255.f, 23 / 255.f, 1.f };
    c[ImGuiCol_Separator] = T::BORDER;
    c[ImGuiCol_BorderShadow] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_ModalWindowDimBg] = ImVec4(0.01f, 0.02f, 0.05f, 0.72f);
}

// ─── draw-list text helper ───────────────────────────────────────────────────
static void OText(ImDrawList* dl, ImVec2 pos, ImU32 col, const char* s) {
    dl->AddText(pos, col, s);
}

// ─── Widgets ────────────────────────────────────────────────────────────────
static void Sep() { ImGui::Spacing(); ImGui::Separator(); ImGui::Spacing(); }

// ── loverboy-style checkbox: 13px square + label, azure fill when on ──────────
static bool Checkbox(const char* id, const char* label, bool& v) {
    ImGui::PushID(id);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float sz = 13.f;
    const float th = ImGui::GetTextLineHeight();
    const float rowh = (th > sz ? th : sz);
    ImVec2 p = ImGui::GetCursorScreenPos();
    float labw = (label && label[0]) ? ImGui::CalcTextSize(label).x : 0.f;
    float roww = sz + (labw > 0.f ? 7.f + labw : 0.f);
    bool changed = false;
    if (ImGui::InvisibleButton("##cb", { roww, rowh })) { v = !v; changed = true; }
    bool hov = ImGui::IsItemHovered();
    float by = p.y + (rowh - sz) * 0.5f;
    ImVec2 a{ p.x, by }, b{ p.x + sz, by + sz };
    dl->AddRectFilled(a, b, U32(v ? T::ACCENT : T::CTRL));
    dl->AddRect(a, b, U32(v ? T::ACCENT : (hov ? T::ACCENT : T::BORDER)));
    if (v)
        dl->AddRectFilled({ a.x + 3.f, a.y + 3.f }, { b.x - 3.f, b.y - 3.f },
            U32(Lerp4(T::ACCENT, ImVec4{ 1,1,1,1 }, 0.18f)));
    if (labw > 0.f)
        dl->AddText({ b.x + 7.f, p.y + (rowh - th) * 0.5f },
            U32(v ? T::TXT : (hov ? T::TXT : T::DIM)), label);
    ImGui::PopID();
    return changed;
}

// ── loverboy-style slider: label + "cur/max" + thin azure fill bar ───────────
static bool SliderFImpl(const char* id, const char* label, float& v, float lo, float hi,
    const char* fmt, bool is_int) {
    ImGui::PushID(id);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float avail = ImGui::GetContentRegionAvail().x;
    if (avail < 40.f) avail = 40.f;
    float th = ImGui::GetTextLineHeight();
    ImVec2 p = ImGui::GetCursorScreenPos();
    if (label && label[0])
        dl->AddText({ p.x, p.y }, U32(T::TXT), label);
    char curb[48], maxb[48], val[100];
    snprintf(curb, sizeof(curb), fmt, v);
    snprintf(maxb, sizeof(maxb), fmt, hi);
    snprintf(val, sizeof(val), "%s/%s", curb, maxb);
    float vw = ImGui::CalcTextSize(val).x;
    dl->AddText({ p.x + avail - vw, p.y }, U32(T::DIM), val);
    const float barh = 7.f;
    float by = p.y + th + 3.f;
    ImVec2 a{ p.x, by }, b{ p.x + avail, by + barh };
    bool changed = false;
    ImGui::SetCursorScreenPos(a);
    ImGui::InvisibleButton("##sl", { avail, barh });
    bool active = ImGui::IsItemActive();
    bool hov = ImGui::IsItemHovered();
    if (active) {
        float t = Clamp01((ImGui::GetIO().MousePos.x - a.x) / (b.x - a.x));
        float nv = lo + (hi - lo) * t;
        if (is_int) nv = (float)((int)(nv + 0.5f));
        if (nv != v) { v = nv; changed = true; }
    }
    if (v < lo) v = lo;
    if (v > hi) v = hi;
    dl->AddRectFilled(a, b, U32(T::CTRL));
    dl->AddRect(a, b, U32((hov || active) ? T::ACCENT : T::BORDER));
    float frac = (hi > lo) ? Clamp01((v - lo) / (hi - lo)) : 0.f;
    if (frac > 0.f)
        dl->AddRectFilled({ a.x + 1.f, a.y + 1.f },
            { a.x + 1.f + (avail - 2.f) * frac, b.y - 1.f }, U32(T::ACCENT));
    ImGui::SetCursorScreenPos({ p.x, by + barh + 4.f });
    ImGui::Dummy({ 0.f, 0.f });
    ImGui::PopID();
    return changed;
}
static bool SliderF(const char* id, const char* label, float& v, float lo, float hi, const char* fmt = "%.2f") {
    return SliderFImpl(id, label, v, lo, hi, fmt, false);
}
static bool SliderI(const char* id, const char* label, int& v, int lo, int hi) {
    float f = (float)v;
    bool r = SliderFImpl(id, label, f, (float)lo, (float)hi, "%.0f", true);
    v = (int)(f + (f < 0.f ? -0.5f : 0.5f));
    return r;
}

// ── loverboy-style combo: label, current value, "+" expander, popup list ─────
static bool ComboI(const char* id, const char* label, const char* const* items, int cnt, int& v) {
    ImGui::PushID(id);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float avail = ImGui::GetContentRegionAvail().x;
    if (avail < 60.f) avail = 60.f;
    float th = ImGui::GetTextLineHeight();
    ImVec2 p = ImGui::GetCursorScreenPos();
    if (label && label[0])
        dl->AddText({ p.x, p.y }, U32(T::TXT), label);
    const float boxh = th + 7.f;
    float by = p.y + th + 3.f;
    ImVec2 a{ p.x, by }, b{ p.x + avail, by + boxh };
    ImGui::SetCursorScreenPos(a);
    ImGui::InvisibleButton("##cb", { avail, boxh });
    bool hov = ImGui::IsItemHovered();
    if (ImGui::IsItemClicked()) ImGui::OpenPopup("##combopop");
    dl->AddRectFilled(a, b, U32(T::CTRL));
    dl->AddRect(a, b, U32(hov ? T::ACCENT : T::BORDER));
    const char* cur = (v >= 0 && v < cnt) ? items[v] : "";
    dl->AddText({ a.x + 8.f, a.y + (boxh - th) * 0.5f }, U32(T::TXT), cur);
    float cx = b.x - 12.f, cy = a.y + boxh * 0.5f;
    dl->AddLine({ cx - 3.f, cy }, { cx + 3.f, cy }, U32(T::DIM), 1.f);
    dl->AddLine({ cx, cy - 3.f }, { cx, cy + 3.f }, U32(T::DIM), 1.f);
    bool changed = false;
    ImGui::SetNextWindowPos(ImVec2(a.x, b.y + 2.f));
    ImGui::SetNextWindowSize(ImVec2(avail, 0.f));
    if (ImGui::BeginPopup("##combopop")) {
        for (int i = 0; i < cnt; ++i) {
            if (ImGui::Selectable(items[i], i == v)) { v = i; changed = true; }
        }
        ImGui::EndPopup();
    }
    ImGui::SetCursorScreenPos({ p.x, b.y + 4.f });
    ImGui::Dummy({ 0.f, 0.f });
    ImGui::PopID();
    return changed;
}

// ── loverboy-style colour swatch (22x13) + popup picker ──────────────────────
// chip sits right of the label (loverboy layout); alpha bar drawn solid (no checkerboard)
static bool ColorChip(const char* id, const char* label, float col[4]) {
    ImGui::PushID(id);
    ImVec4 c{ col[0], col[1], col[2], col[3] };
    bool r = false;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float sw = 22.f, sh = 13.f;

    // label first, swatch pushed to right edge — unless label is empty (inline mode)
    if (label && label[0]) {
        ImGui::TextUnformatted(label);
        ImGui::SameLine();
        // push swatch flush to the right wall of the current window/child
        float rightEdge = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
        float swatchX = rightEdge - sw - 4.f;
        ImGui::SetCursorScreenPos({ swatchX, ImGui::GetCursorScreenPos().y });
    }

    ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##sw", { sw, sh });
    bool hov = ImGui::IsItemHovered();
    if (ImGui::IsItemClicked()) ImGui::OpenPopup("##cpick");
    ImVec2 a = p, b{ p.x + sw, p.y + sh };
    dl->AddRectFilled(a, b, IM_COL32(48, 48, 48, 255));
    dl->AddRectFilled(a, b, ImGui::ColorConvertFloat4ToU32(c));
    dl->AddRect(a, b, U32(hov ? T::ACCENT : T::BORDER));

    if (ImGui::BeginPopup("##cpick")) {
        // Standard SV square + hue bar; no extra right-side slider
        ImGui::SetNextItemWidth(160.f);
        r = ImGui::ColorPicker4("##pick", col,
            ImGuiColorEditFlags_NoInputs |
            ImGuiColorEditFlags_NoSidePreview |
            ImGuiColorEditFlags_PickerHueBar |
            ImGuiColorEditFlags_NoAlpha);


        ImGui::EndPopup();
    }
    ImGui::PopID();
    return r;
}

// loverboy group begin/end — accent title + underline, nested-group aware
static int g_grp_depth = 0;
static void GBegin(const char* label) {
    if (g_grp_depth == 0) {
        ImVec4 grpCol = T::GROUP;
        if (settings::ui::transparent) grpCol.w *= 0.5f;
        ImGui::PushStyleColor(ImGuiCol_ChildBg, grpCol);
        ImGui::PushStyleColor(ImGuiCol_Border, T::BORDER);
        float avail = ImGui::GetContentRegionAvail().x;
        ImGui::BeginChild(label, { avail, 0.f }, ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_Border);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImGui::Spacing();
        ImVec2 tp = ImGui::GetCursorScreenPos();
        float gw = ImGui::GetContentRegionAvail().x;
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 6.f);
        ImGui::TextColored(Lerp4(T::ACCENT, T::DIM, 0.25f), "%s", label); // group title follows accent
        ImVec2 lp = ImGui::GetCursorScreenPos();
        dl->AddLine({ tp.x, lp.y + 1.f }, { tp.x + gw, lp.y + 1.f }, U32(T::BORDER));
        ImGui::Spacing(); ImGui::Spacing();
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 6.f);
    }
    else {
        // inner group — indent only
        ImGui::Indent(8.f);
        ImGui::TextColored(T::DIM, "%s", label);
        ImGui::Indent(4.f);
    }
    ++g_grp_depth;
}
static void GEnd() {
    --g_grp_depth;
    if (g_grp_depth == 0) {
        ImGui::Spacing();
        ImGui::EndChild();
        ImGui::PopStyleColor(2);
        ImGui::Spacing();
    }
    else {
        ImGui::Unindent(4.f);
        ImGui::Unindent(8.f);
    }
}

// Keybind widget — shows current key name, click to capture
static void vk_to_name(int vk, char* buf, size_t sz) {
    if (vk == 0) { snprintf(buf, sz, "None"); return; }
    switch (vk) {
    case VK_LBUTTON:  snprintf(buf, sz, "LMB");   return;
    case VK_RBUTTON:  snprintf(buf, sz, "RMB");   return;
    case VK_MBUTTON:  snprintf(buf, sz, "MMB");   return;
    case VK_XBUTTON1: snprintf(buf, sz, "MB4");   return;
    case VK_XBUTTON2: snprintf(buf, sz, "MB5");   return;
    default: break;
    }
    UINT sc = MapVirtualKeyA((UINT)vk, MAPVK_VK_TO_VSC);
    if (sc) {
        LONG lp = (LONG)((sc & 0xFF) << 16);
        // Extended-key flag for nav/arrow/numlock keys so GetKeyNameTextA names them correctly.
        switch (vk) {
        case VK_INSERT: case VK_DELETE: case VK_HOME: case VK_END:
        case VK_PRIOR:  case VK_NEXT:   case VK_UP:   case VK_DOWN:
        case VK_LEFT:   case VK_RIGHT:  case VK_NUMLOCK:
        case VK_DIVIDE: case VK_RCONTROL: case VK_RMENU:
            lp |= (1L << 24); break;
        default: break;
        }
        if (GetKeyNameTextA(lp, buf, (int)sz) > 0)
            return;
    }
    snprintf(buf, sz, "0x%02X", vk);
}

// loverboy-style keybind: label left, flat key box right-aligned (uniform with combos)
static void KeyBindVk(const char* id, const char* label, int& vk) {
    static const char* s_capturing_id = nullptr;
    static bool        s_capture_armed = false;   // wait for the opening click to be released

    char preview[64];
    vk_to_name(vk, preview, sizeof(preview));
    bool capturing = (s_capturing_id == id);

    ImGui::PushID(id);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float avail = ImGui::GetContentRegionAvail().x;
    if (avail < 60.f) avail = 60.f;
    float th = ImGui::GetTextLineHeight();
    ImVec2 p = ImGui::GetCursorScreenPos();
    dl->AddText({ p.x, p.y + 3.f }, U32(T::TXT), label);

    const char* shown = capturing ? "..." : preview;
    float boxw = ImGui::CalcTextSize(shown).x + 16.f;
    if (boxw < 40.f) boxw = 40.f;
    const float boxh = th + 6.f;
    ImVec2 a{ p.x + avail - boxw, p.y }, b{ p.x + avail, p.y + boxh };
    ImGui::SetCursorScreenPos(a);
    ImGui::InvisibleButton("##kb", { boxw, boxh });
    bool hov = ImGui::IsItemHovered();
    if (ImGui::IsItemClicked()) { s_capturing_id = id; s_capture_armed = false; }
    dl->AddRectFilled(a, b, U32(T::CTRL));
    dl->AddRect(a, b, U32((hov || capturing) ? T::ACCENT : T::BORDER));
    float tw = ImGui::CalcTextSize(shown).x;
    dl->AddText({ a.x + (boxw - tw) * 0.5f, a.y + (boxh - th) * 0.5f },
        U32(capturing ? T::ACCENT : T::TXT), shown);

    if (capturing) {
        // Arm only after the mouse button that opened the capture is released —
        // otherwise the opening LMB is instantly captured and rebinding breaks.
        bool mouse_down = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) ||
            (GetAsyncKeyState(VK_RBUTTON) & 0x8000) ||
            (GetAsyncKeyState(VK_MBUTTON) & 0x8000);
        if (!s_capture_armed) {
            if (!mouse_down) s_capture_armed = true;
        }
        else {
            for (int k = 1; k < 256; ++k) {
                if (k == VK_ESCAPE) {
                    if (GetAsyncKeyState(k) & 0x8000) { vk = 0; s_capturing_id = nullptr; break; }
                    continue;
                }
                if (GetAsyncKeyState(k) & 0x8000) { vk = k; s_capturing_id = nullptr; break; }
            }
        }
    }

    ImGui::SetCursorScreenPos({ p.x, p.y + boxh + 2.f });
    ImGui::Dummy({ 0.f, 0.f });
    ImGui::PopID();
}

// ─── Constant arrays ────────────────────────────────────────────────────────
static const char* kPartNames[] = { "Head","HumanoidRootPart","Torso","Left Arm","Right Arm","Left Leg","Right Leg","Nearest" };
static const int   kPartCount = 8;
static const char* kSmoothStyle[] = { "Linear","Ease","Bezier" };
static const int   kSmoothCount = 3;
static const char* kAimMode[] = { "Mouse","Camera" };
static const int   kAimCount = 2;
static const char* kActMode[] = { "Toggle","Hold","Always" };
static const int   kActCount = 3;
static const char* kBoxType[] = { "Full","Corner" };
static const int   kBoxCount = 2;
static const char* kFillStyle[] = { "Full", "Corner to Corner", "Bottom to Top" };
static const int   kFillStyleCnt = 3;
static const char* kNameType[] = { "Ingame","Display","Username" };
static const int   kNameTypeCount = 3;
static const char* kNameDisp[] = { "Normal","Outlined","Shadowed" };
static const int   kNameDispCount = 3;
static const char* kDistMeas[] = { "Studs","Feet","Meters" };
static const int   kDistMeasCount = 3;
static const char* kTrcOrigin[] = { "Bottom","Top","Center" };
static const int   kTrcOriginCnt = 3;
static const char* kSepType[] = { " | "," - "," / "," :: ","  " };
static const int   kSepCount = 5;
static const char* kHitsoundType[] = { "Default","Roblox","Custom" };
static const int   kHitsoundTypeCnt = 3;
static const char* kSpeedMode[] = { "Velocity","BodyForce","WalkSpeed" };
static const int   kSpeedModeCount = 3;
static const char* kFlyMode[] = { "BodyVelocity","LinearVelocity" };
static const int   kFlyModeCount = 2;
static const char* kOrbitType[] = { "Player","Target","Fixed Point" };
static const int   kOrbitTypeCnt = 3;
static const char* kEspFont[] = { "Tahoma","SP7","Arial" };
static const int   kEspFontCount = 3;
static const char* kFireMode[] = { "Click","Hold" };
static const int   kFireModeCount = 2;



    // ─── Tab content: AIM ───────────────────────────────────────────────────────
    // ─── Tab content: COMBAT ────────────────────────────────────────────────────
    static void TabCombat() {
        float hw = (ImGui::GetContentRegionAvail().x - 8.f) / 2.f;

        // Left
        ImGui::BeginChild("##cmb_L", { hw, 0.f });
        GBegin("Aimbot");
        Checkbox("ab.en", "Enable", settings::aimbot::enabled);
        KeyBindVk("ab.kb", "Keybind", settings::aimbot::keybind);
        ComboI("ab.act", "Activation", kActMode, kActCount, settings::aimbot::activation_mode);
        ComboI("ab.mode", "Aim Mode", kAimMode, kAimCount, settings::aimbot::mode);
        ComboI("ab.part", "Target Part", kPartNames, kPartCount, settings::aimbot::target_part);
        Sep();
        Checkbox("ab.fov", "Use FOV", settings::aimbot::use_fov);
        if (settings::aimbot::use_fov) {
            SliderF("ab.fovv", "FOV Size", settings::aimbot::fov, 10.f, 500.f, "%.0f");
            Checkbox("ab.dfov", "Draw FOV", settings::aimbot::draw_fov);
            ColorChip("ab.fovcol", "FOV Color", settings::aimbot::fov_circle_colour);
            ColorChip("ab.fovout", "FOV Outline Color", settings::aimbot::fov_outline_colour);
        }
        Sep();
        Checkbox("ab.sm", "Smoothing", settings::aimbot::smoothing);
        if (settings::aimbot::smoothing) {
            ComboI("ab.sms", "Smooth Style", kSmoothStyle, kSmoothCount, settings::aimbot::smoothing_style);
            SliderF("ab.smy", "Smooth Y", settings::aimbot::smoothingy, 1.f, 30.f);
            SliderF("ab.smx", "Smooth X", settings::aimbot::smoothingx, 1.f, 30.f);
        }
        Checkbox("ms.sens", "Aimbot Sensitivity", settings::misc::sensitivity_enabled);
        if (settings::misc::sensitivity_enabled) {
            SliderF("ms.sensv", "Sensitivity", settings::misc::sensitivity, 0.1f, 10.f);
        }
        Sep();
        Checkbox("ab.pred", "Prediction", settings::aimbot::enable_prediction);
        if (settings::aimbot::enable_prediction) {
            SliderF("ab.px", "Prediction X", settings::aimbot::prediction_x, 1.f, 30.f);
            SliderF("ab.py", "Prediction Y", settings::aimbot::prediction_y, 1.f, 30.f);
        }
        Checkbox("ab.airp", "Air Prediction", settings::aimbot::air_prediction_enabled);
        if (settings::aimbot::air_prediction_enabled) {
            SliderF("ab.apx", "Air Pred X", settings::aimbot::air_prediction_x, 1.f, 30.f);
            SliderF("ab.apy", "Air Pred Y", settings::aimbot::air_prediction_y, 1.f, 30.f);
        }
        Sep();
        Checkbox("ab.tc", "Team Check", settings::aimbot::teamcheck);
        Checkbox("ab.kc", "Knock Check", settings::aimbot::knock_check);
        Checkbox("ab.hc", "Health Check", settings::aimbot::health_check_enabled);
        if (settings::aimbot::health_check_enabled)
            SliderF("ab.mh", "Min Health", settings::aimbot::min_health, 0.f, 100.f, "%.0f%%");
        Checkbox("ab.sticky", "Sticky Aim", settings::aimbot::sticky_aim);
        Checkbox("ab.vis", "Visible Check", settings::aimbot::visible_check);
        GEnd();
        ImGui::EndChild();

        ImGui::SameLine(0, 8.f);

        // Right
        ImGui::BeginChild("##cmb_R", { hw, 0.f });
        GBegin("Crosshair");
        Checkbox("cx.en", "Enable", settings::aimbot::crosshair);
        if (settings::aimbot::crosshair) {
            Sep();
            Checkbox("cx.dot", "Center Dot", settings::aimbot::crosshair_dot);
            if (settings::aimbot::crosshair_dot)
                SliderF("cx.ds", "Dot Size", settings::aimbot::crosshair_dot_size, 1.f, 10.f, "%.1f");
            Checkbox("cx.bars", "Bars", settings::aimbot::crosshair_bars);
            if (settings::aimbot::crosshair_bars)
                SliderF("cx.ll", "Line Length", settings::aimbot::crosshair_line_length, 4.f, 40.f, "%.0f");
            ColorChip("cx.col", "Color", settings::aimbot::crosshair_color);
            Sep();
            Checkbox("cx.lb", "Show Label", settings::aimbot::crosshair_label);
            if (settings::aimbot::crosshair_label) {
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
                ImGui::InputText("##cx.lbt", settings::aimbot::crosshair_label_text,
                    sizeof(settings::aimbot::crosshair_label_text));
            }
        }
        GEnd();
        ImGui::EndChild();
    }

    // ─── Tab content: TRIGGER ────────────────────────────────────────────────────
    static void TabTrigger() {
        float hw = (ImGui::GetContentRegionAvail().x - 8.f) / 2.f;

        ImGui::BeginChild("##trg_L", { hw, 0.f });
        GBegin("Triggerbot");
        Checkbox("tb.en", "Enable", settings::aimbot::triggerbot::enabled);
        KeyBindVk("tb.kb", "Keybind", settings::aimbot::triggerbot::keybind);
        ComboI("tb.act", "Activation", kActMode, kActCount, settings::aimbot::triggerbot::activation_mode);
        ComboI("tb.fm", "Fire Mode", kFireMode, kFireModeCount, settings::aimbot::triggerbot::fire_mode);
        SliderF("tb.react", "Reaction (ms)", settings::aimbot::triggerbot::reaction_ms, 1.f, 300.f, "%.0f ms");
        GEnd();
        ImGui::EndChild();
    }

    // ─── Tab content: SILENT AIM ─────────────────────────────────────────────────
    static void TabSilent() {
        float hw = (ImGui::GetContentRegionAvail().x - 8.f) / 2.f;

        ImGui::BeginChild("##sil_L", { hw, 0.f });
        GBegin("Silent Aim");
        Checkbox("sa.en", "Enabled (beta)", settings::silentaim::enabled);
        KeyBindVk("sa.kb", "Keybind", settings::silentaim::keybind);
        ComboI("sa.act", "Activation", kActMode, kActCount, settings::silentaim::activation_mode);
        ComboI("sa.pt", "Target Part", kPartNames, kPartCount, settings::silentaim::target_part);
        Checkbox("sa.uat", "Use Aimbot Target", settings::silentaim::use_aimbot_target);
        Checkbox("sa.as", "Auto Switch", settings::silentaim::auto_switch);
        Checkbox("sa.sm", "Spoof Mouse", settings::silentaim::spoof_mouse);
        Sep();
        Checkbox("sa.fov", "Use FOV", settings::silentaim::use_fov);
        if (settings::silentaim::use_fov) {
            SliderF("sa.fovv", "FOV", settings::silentaim::fov, 10.f, 500.f, "%.0f");
            Checkbox("sa.dfov", "Draw FOV", settings::silentaim::draw_fov);
            Checkbox("sa.afov", "Attach FOV to Target", settings::silentaim::attach_fov_to_target);
            ColorChip("sa.fovcol", "FOV Color", settings::silentaim::fov_circle_colour);
            ColorChip("sa.fovout", "FOV Outline", settings::silentaim::fov_outline_colour);
        }
        Sep();
        Checkbox("sa.pred", "Prediction", settings::silentaim::enable_prediction);
        if (settings::silentaim::enable_prediction) {
            SliderF("sa.px", "Pred X", settings::silentaim::prediction_x, 0.f, 20.f);
            SliderF("sa.py", "Pred Y", settings::silentaim::prediction_y, 0.f, 20.f);
        }
        Sep();
        Checkbox("sa.hch", "Hitchance", settings::silentaim::hitchance_enabled);
        if (settings::silentaim::hitchance_enabled)
            SliderF("sa.hchv", "Hitchance %", settings::silentaim::hitchance, 0.f, 100.f, "%.0f%%");
        SliderF("sa.yoff", "Y Offset (studs)", settings::aimbot::ai_silent_y_offset, -5.f, 5.f);
        Sep();
        Checkbox("sa.tc", "Team Check", settings::silentaim::teamcheck);
        Checkbox("sa.gc", "Gun Check", settings::silentaim::guncheck);
        Checkbox("sa.kc", "Knock Check", settings::silentaim::knock_check);
        Checkbox("sa.hc", "Health Check", settings::silentaim::health_check_enabled);
        if (settings::silentaim::health_check_enabled)
            SliderF("sa.mh", "Min Health", settings::silentaim::min_health, 0.f, 100.f, "%.0f%%");
        Checkbox("sa.sticky", "Sticky Aim", settings::silentaim::sticky_aim);
        Sep();
        Checkbox("sa.wb", "Wallbang", settings::silentaim::wallbang_enabled);
        GEnd();
        ImGui::EndChild();

        ImGui::SameLine(0, 8.f);

        ImGui::BeginChild("##sil_R", { hw, 0.f });
        GBegin("SA Triggerbot");
        Checkbox("sat.en", "Enabled", settings::silentaim::triggerbot::enabled);
        KeyBindVk("sat.kb", "Keybind", settings::silentaim::triggerbot::keybind);
        ComboI("sat.act", "Activation", kActMode, kActCount, settings::silentaim::triggerbot::activation_mode);
        ComboI("sat.fm", "Fire Mode", kFireMode, kFireModeCount, settings::silentaim::triggerbot::fire_mode);
        SliderF("sat.cps", "Clicks/s", settings::silentaim::triggerbot::clicks_per_second, 1.f, 30.f, "%.1f");
        SliderF("sat.hold", "Hold", settings::silentaim::triggerbot::hold_duration, 0.05f, 0.5f, "%.2f s");
        SliderF("sat.react", "Reaction", settings::silentaim::triggerbot::reaction_ms, 0.f, 300.f, "%.0f ms");
        Checkbox("sat.wc", "Wallcheck", settings::silentaim::triggerbot::wallcheck);
        Checkbox("sat.md", "Max Distance", settings::silentaim::triggerbot::max_distance_enabled);
        if (settings::silentaim::triggerbot::max_distance_enabled)
            SliderF("sat.mdv", "Distance", settings::silentaim::triggerbot::max_distance, 10.f, 1000.f, "%.0f");
        GEnd();

        GBegin("Magic Bullet");
        Checkbox("mb.en", "Enabled", settings::magicbullet::enabled);
        KeyBindVk("mb.kb", "Keybind", settings::magicbullet::keybind);
        ComboI("mb.act", "Activation", kActMode, kActCount, settings::magicbullet::activation_mode);
        SliderF("mb.od", "Offset Distance", settings::magicbullet::offset_distance, 0.f, 20.f);
        SliderI("mb.hm", "Hold ms", settings::magicbullet::hold_ms, 10, 500);
        SliderI("mb.it", "TP Iterations", settings::magicbullet::tp_iterations, 100, 20000);
        GEnd();

        GBegin("Desync");
        Checkbox("ds.en", "Enabled", settings::desync::enabled);
        KeyBindVk("ds.kb", "Keybind", settings::desync::keybind);
        ComboI("ds.km", "Keybind Mode", kActMode, kActCount, settings::desync::keybind_mode);
        Checkbox("ds.viz", "Visualizer", settings::desync::visualizer::enabled);
        if (settings::desync::visualizer::enabled) {
            ColorChip("ds.vc", "Viz Color", settings::desync::visualizer::color);
            SliderF("ds.vt", "Thickness", settings::desync::visualizer::thickness, 0.5f, 5.f);
            Checkbox("ds.vp", "Pulse", settings::desync::visualizer::pulse);
        }
        GEnd();
        ImGui::EndChild();
    }

    // ─── Tab content: COLORS ─────────────────────────────────────────────────────
    // All colour pickers live here; Visuals holds only toggles/sliders/combos.
    static void TabColors() {
        float hw = (ImGui::GetContentRegionAvail().x - 8.f) / 2.f;

        ImGui::BeginChild("##col_L", { hw, 0.f });
        GBegin("Enemy ESP");
        ColorChip("esp.boxc", "Box", settings::visuals::box_color);
        ColorChip("esp.bxfc", "Box Fill", settings::visuals::box_fill_color);
        Sep();
        ColorChip("esp.nmc", "Name", settings::visuals::name_color);
        ColorChip("esp.nmbs", "Name Blend Lo", settings::visuals::name_color_blend_start);
        ColorChip("esp.nmbe", "Name Blend Hi", settings::visuals::name_color_blend_end);
        Sep();
        ColorChip("esp.hbc", "Health Bar", settings::visuals::healthbar_color);
        ColorChip("esp.hbgs", "HP Gradient Lo", settings::visuals::gradient_healthbar_color_start);
        ColorChip("esp.hbge", "HP Gradient Hi", settings::visuals::gradient_healthbar_color_end);
        ColorChip("esp.hpc", "Health %", settings::visuals::health_percent_color);
        ColorChip("esp.abc", "Armor Bar", settings::visuals::armorbar_color);
        Sep();
        ColorChip("esp.dc", "Distance", settings::visuals::distance_color);
        ColorChip("esp.tc2", "Tool", settings::visuals::tool_color);
        ColorChip("esp.trc", "Tracer", settings::visuals::tracer_color);
        ColorChip("esp.troc", "Tracer Outline", settings::visuals::tracer_outline_color);
        Sep();
        ColorChip("esp.chf", "Highlight Fill", settings::visuals::chams_fill_color);
        ColorChip("esp.cho", "Highlight Outline", settings::visuals::chams_outline_color);
        ColorChip("esp.acf", "Chams Color", settings::visuals::actual_chams_color);
        ColorChip("esp.wrc", "Water Ripple", settings::visuals::water_ripple_color);
        ColorChip("esp.skc", "Skeleton", settings::visuals::skeleton_color);
        ColorChip("esp.oac", "Offscreen Arrows", settings::visuals::offscreen_arrows_color);
        ColorChip("esp.hdc", "Head Dot", settings::visuals::headdot_color);
        ColorChip("esp.hdoc", "Head Dot Outline", settings::visuals::headdot_outline_color);
        ColorChip("esp.flc", "Flags", settings::visuals::flags_state_colour);
        GEnd();
        ImGui::EndChild();

        ImGui::SameLine(0, 8.f);

        ImGui::BeginChild("##col_R", { hw, 0.f });
        GBegin("Self ESP");
        ColorChip("lp.boxc", "Box", settings::visuals::client_box_color);
        ColorChip("lp.bxfc", "Box Fill", settings::visuals::client_box_fill_color);
        Sep();
        ColorChip("lp.nmc", "Name", settings::visuals::client_name_color);
        ColorChip("lp.nmbs", "Name Blend Lo", settings::visuals::client_name_color_blend_start);
        ColorChip("lp.nmbe", "Name Blend Hi", settings::visuals::client_name_color_blend_end);
        Sep();
        ColorChip("lp.hbc", "Health Bar", settings::visuals::client_healthbar_color);
        ColorChip("lp.hbgs", "HP Gradient Lo", settings::visuals::client_gradient_healthbar_color_start);
        ColorChip("lp.hbge", "HP Gradient Hi", settings::visuals::client_gradient_healthbar_color_end);
        ColorChip("lp.hpc", "Health %", settings::visuals::client_health_percent_color);
        ColorChip("lp.abc", "Armor Bar", settings::visuals::client_armorbar_color);
        Sep();
        ColorChip("lp.dc", "Distance", settings::visuals::client_distance_color);
        ColorChip("lp.tc2", "Tool", settings::visuals::client_tool_color);
        ColorChip("lp.trc", "Tracer", settings::visuals::client_tracer_color);
        ColorChip("lp.troc", "Tracer Outline", settings::visuals::client_tracer_outline_color);
        Sep();
        ColorChip("lp.chf", "Highlight Fill", settings::visuals::client_chams_fill_color);
        ColorChip("lp.cho", "Highlight Outline", settings::visuals::client_chams_outline_color);
        ColorChip("lp.acf", "Chams Color", settings::visuals::client_actual_chams_color);
        ColorChip("lp.wrc", "Water Ripple", settings::visuals::client_water_ripple_color);
        ColorChip("lp.skc", "Skeleton", settings::visuals::client_skeleton_color);
        ColorChip("lp.oac", "Offscreen Arrows", settings::visuals::client_offscreen_arrows_color);
        ColorChip("lp.hdc2", "Head Dot", settings::visuals::client_headdot_color);
        ColorChip("lp.hdoc", "Head Dot Outline", settings::visuals::client_headdot_outline_color);
        ColorChip("lp.glc", "Glow", settings::visuals::client_glow_color);
        ColorChip("lp.flc", "Flags", settings::visuals::client_flags_state_colour);
        GEnd();

        GBegin("Misc");
        ColorChip("mv.vhc", "View Hitbox", settings::visuals::view_hitbox_color);
        ColorChip("mv.htc", "Hit Tracers", settings::visuals::hit_tracers_color);
        GEnd();
        ImGui::EndChild();
    }

    // ─── Tab content: VISUALS ────────────────────────────────────────────────────
    // Colors are inline — small color-chip to the right of each feature checkbox.
    static void TabVisuals() {
        float hw = (ImGui::GetContentRegionAvail().x - 8.f) / 2.f;

        ImGui::BeginChild("##vis_L", { hw, 0.f });
        GBegin("Enemy ESP");
        Checkbox("esp.on", "Enable Enemy ESP", settings::visuals::enable_enemies);
        ComboI("esp.fnt", "ESP Font", kEspFont, kEspFontCount, settings::visuals::esp_font);
        Sep();
        Checkbox("esp.box", "Box", settings::visuals::box);
        ImGui::SameLine(); ColorChip("##esp.boxc", "", settings::visuals::box_color);
        if (settings::visuals::box) {
            ComboI("esp.bxt", "Box Style", kBoxType, kBoxCount, settings::visuals::box_type);
            Checkbox("esp.boxf", "Fill", settings::visuals::box_fill);
            ImGui::SameLine(); ColorChip("##esp.bxfc", "", settings::visuals::box_fill_color);
            if (settings::visuals::box_fill)
                ComboI("esp.bxfs", "Fill Style", kFillStyle, kFillStyleCnt, settings::visuals::box_fill_style);
        }
        Checkbox("esp.nm", "Name", settings::visuals::name);
        ImGui::SameLine(); ColorChip("##esp.nmc", "", settings::visuals::name_color);
        if (settings::visuals::name) {
            ComboI("esp.nmt", "Name Type", kNameType, kNameTypeCount, settings::visuals::name_type);
            ComboI("esp.nmdt", "Display Style", kNameDisp, kNameDispCount, settings::visuals::name_display_type);
            Checkbox("esp.nmbl", "Blend Color", settings::visuals::blend);
            if (settings::visuals::blend) {
                ImGui::SameLine(); ColorChip("##esp.nmbs", "", settings::visuals::name_color_blend_start);
                ImGui::SameLine(); ColorChip("##esp.nmbe", "", settings::visuals::name_color_blend_end);
            }
            Checkbox("esp.nmav", "Avatar", settings::visuals::avatar);
        }
        Checkbox("esp.hb", "Health Bar", settings::visuals::healthbar);
        ImGui::SameLine(); ColorChip("##esp.hbc", "", settings::visuals::healthbar_color);
        if (settings::visuals::healthbar) {
            settings::visuals::health_based_healthbar = true;
            Checkbox("esp.hbg", "Gradient", settings::visuals::gradient_healthbar);
            if (settings::visuals::gradient_healthbar) {
                ImGui::SameLine(); ColorChip("##esp.hbgs", "", settings::visuals::gradient_healthbar_color_start);
                ImGui::SameLine(); ColorChip("##esp.hbge", "", settings::visuals::gradient_healthbar_color_end);
            }
        }
        Checkbox("esp.hp", "Health %", settings::visuals::health_percent);
        ImGui::SameLine(); ColorChip("##esp.hpc", "", settings::visuals::health_percent_color);
        Checkbox("esp.ab", "Armor Bar", settings::visuals::armorbar);
        ImGui::SameLine(); ColorChip("##esp.abc", "", settings::visuals::armorbar_color);
        Checkbox("esp.dist", "Distance", settings::visuals::distance);
        ImGui::SameLine(); ColorChip("##esp.dc", "", settings::visuals::distance_color);
        if (settings::visuals::distance)
            ComboI("esp.dm", "Measurement", kDistMeas, kDistMeasCount, settings::visuals::distance_measurement);
        Checkbox("esp.tool", "Tool", settings::visuals::tool);
        ImGui::SameLine(); ColorChip("##esp.tc2", "", settings::visuals::tool_color);
        Checkbox("esp.trace", "Tracer", settings::visuals::tracer);
        ImGui::SameLine(); ColorChip("##esp.trc", "", settings::visuals::tracer_color);
        if (settings::visuals::tracer) {
            SliderF("esp.trt", "Thickness", settings::visuals::tracer_thickness, 0.5f, 4.f);
            ComboI("esp.tro", "Origin", kTrcOrigin, kTrcOriginCnt, settings::visuals::tracer_origin);
            Checkbox("esp.trout", "Outline", settings::visuals::tracer_outline);
            if (settings::visuals::tracer_outline)
            {
                ImGui::SameLine(); ColorChip("##esp.troc", "", settings::visuals::tracer_outline_color);
            }
        }
        Checkbox("esp.sk", "Skeleton", settings::visuals::skeleton);
        ImGui::SameLine(); ColorChip("##esp.skc", "", settings::visuals::skeleton_color);
        if (settings::visuals::skeleton) {
            Checkbox("esp.sko", "Skeleton Outline", settings::visuals::skeleton_outline);
            if (settings::visuals::skeleton_outline) {
                ImGui::SameLine(); ColorChip("##esp.skoc", "", settings::visuals::skeleton_outline_color);
            }
        }
        Checkbox("esp.oa", "Offscreen Arrows", settings::visuals::offscreen_arrows);
        ImGui::SameLine(); ColorChip("##esp.oac", "", settings::visuals::offscreen_arrows_color);
        Checkbox("esp.wr", "Water Ripple", settings::visuals::water_ripple);
        ImGui::SameLine(); ColorChip("##esp.wrc", "", settings::visuals::water_ripple_color);
        Checkbox("esp.glow", "Glow", settings::visuals::glow);
        ImGui::SameLine(); ColorChip("##esp.glc", "", settings::visuals::glow_color);
        Checkbox("esp.hd", "Head Dot", settings::visuals::headdot);
        ImGui::SameLine(); ColorChip("##esp.hdc", "", settings::visuals::headdot_color);
        if (settings::visuals::headdot) {
            SliderF("esp.hdt", "Thickness", settings::visuals::headdot_thickness, 1.f, 6.f, "%.1f");
            Checkbox("esp.hdf", "Fill", settings::visuals::headdot_fill);
            Checkbox("esp.hdoe", "Outline", settings::visuals::headdot_outline);
            if (settings::visuals::headdot_outline)
            {
                ImGui::SameLine(); ColorChip("##esp.hdoc", "", settings::visuals::headdot_outline_color);
            }
        }
        Checkbox("esp.ch", "Highlight", settings::visuals::chams);
        ImGui::SameLine(); ColorChip("##esp.chf", "", settings::visuals::chams_fill_color);
        if (settings::visuals::chams) {
            Checkbox("esp.chfe", "Fill", settings::visuals::chams_fill_enabled);
            Checkbox("esp.choe", "Outline", settings::visuals::chams_outline_enabled);
            if (settings::visuals::chams_outline_enabled)
            {
                ImGui::SameLine(); ColorChip("##esp.cho", "", settings::visuals::chams_outline_color);
            }
        }
        Checkbox("esp.ac", "Chams", settings::visuals::actual_chams);
        ImGui::SameLine(); ColorChip("##esp.acf", "", settings::visuals::actual_chams_color);

        // ── Native Chams ──────────────────────────────────────────────────────────
        Checkbox("esp.nch", "Native Chams", settings::visuals::native_chams);
        if (settings::visuals::native_chams)
        {
            // shader mode selector
            {
                const int n = NativeChams::ShaderNameCount();
                // build a static names array for ImGui combo
                static const char* s_shader_names[9] = {
                    "Flat","Lit","Clay","Glass","Crystal","Ice","Prism","Heat","Core"
                };
                ComboI("esp.nchm", "Shader", s_shader_names, n, settings::visuals::native_chams_mode);
            }
            ColorChip("esp.nchc", "Color", settings::visuals::native_chams_color);
            Checkbox("esp.nchg", "Glow", settings::visuals::native_chams_glow);
            if (settings::visuals::native_chams_glow)
            {
                ColorChip("esp.nchgc", "Glow Color", settings::visuals::native_chams_glow_color);
                SliderF("esp.nchgs", "Glow Strength",
                    settings::visuals::native_chams_glow_strength, 0.f, 1.f, "%.2f");
            }
        }

        // ── Highlight Chams (Maple-style) ──────────────────────────────────
        Checkbox("esp.hlc", "Highlight Chams", settings::visuals::highlight_chams_enabled);
        if (settings::visuals::highlight_chams_enabled)
        {
            ColorChip("esp.hlcf", "Fill Color", settings::visuals::highlight_chams_fill_color);
            Checkbox("esp.hlco", "Outline", settings::visuals::highlight_chams_outline_enabled);
            if (settings::visuals::highlight_chams_outline_enabled)
            {
                ImGui::SameLine(); ColorChip("##esp.hlcoc", "", settings::visuals::highlight_chams_outline_color);
            }
            Checkbox("esp.hlcw", "Through Walls", settings::visuals::highlight_chams_through_walls);
            Checkbox("esp.hlct", "Teammates", settings::visuals::highlight_chams_teammates);
        }

        Checkbox("esp.fl", "Flags", settings::visuals::flags);
        ImGui::SameLine(); ColorChip("##esp.flc", "", settings::visuals::flags_state_colour);
        Checkbox("esp.radar", "Radar", settings::visuals::radar_enabled);
        if (settings::visuals::radar_enabled)
            SliderF("esp.rsz", "Radar Size", settings::visuals::radar_size, 50.f, 400.f, "%.0f");
        Checkbox("esp.twi", "Target Warning Icon", settings::visuals::target_warning_icon);
        if (settings::visuals::target_warning_icon)
            SliderF("esp.twis", "Icon Size", settings::visuals::target_warning_icon_size, 8.f, 64.f, "%.0f");
        Sep();
        Checkbox("esp.tc", "Team Check", settings::visuals::teamcheck);
        Checkbox("esp.md", "Max Distance", settings::visuals::max_distance_enabled);
        if (settings::visuals::max_distance_enabled)
            SliderF("esp.mdv", "Distance", settings::visuals::max_distance, 10.f, 2000.f, "%.0f");
        GEnd();
        ImGui::EndChild();

        ImGui::SameLine(0, 8.f);

        ImGui::BeginChild("##vis_R", { hw, 0.f });
        Checkbox("esp.prev", "Esp Preview", settings::visuals::esp_preview);
        if (settings::visuals::esp_preview)
            EspPreview3D::Draw();
        GBegin("Self ESP");
        Checkbox("lp.on", "Enable Self ESP", settings::visuals::enable_client);
        Sep();
        Checkbox("lp.box", "Box", settings::visuals::client_box);
        ImGui::SameLine(); ColorChip("##lp.boxc", "", settings::visuals::client_box_color);
        if (settings::visuals::client_box) {
            ComboI("lp.bxt", "Box Style", kBoxType, kBoxCount, settings::visuals::client_box_type);
            Checkbox("lp.boxf", "Fill", settings::visuals::client_box_fill);
            ImGui::SameLine(); ColorChip("##lp.bxfc", "", settings::visuals::client_box_fill_color);
            if (settings::visuals::client_box_fill)
                ComboI("lp.bxfs", "Fill Style", kFillStyle, kFillStyleCnt, settings::visuals::client_box_fill_style);
        }
        Checkbox("lp.nm", "Name", settings::visuals::client_name);
        ImGui::SameLine(); ColorChip("##lp.nmc", "", settings::visuals::client_name_color);
        if (settings::visuals::client_name) {
            ComboI("lp.nmt", "Name Type", kNameType, kNameTypeCount, settings::visuals::client_name_type);
            ComboI("lp.nmdt", "Display Style", kNameDisp, kNameDispCount, settings::visuals::client_name_display_type);
            Checkbox("lp.nmbl", "Blend Color", settings::visuals::client_blend);
            if (settings::visuals::client_blend) {
                ImGui::SameLine(); ColorChip("##lp.nmbs", "", settings::visuals::client_name_color_blend_start);
                ImGui::SameLine(); ColorChip("##lp.nmbe", "", settings::visuals::client_name_color_blend_end);
            }
            Checkbox("lp.nmav", "Avatar", settings::visuals::client_avatar);
        }
        Checkbox("lp.hb", "Health Bar", settings::visuals::client_healthbar);
        ImGui::SameLine(); ColorChip("##lp.hbc", "", settings::visuals::client_healthbar_color);
        if (settings::visuals::client_healthbar) {
            Checkbox("lp.hbg", "Gradient", settings::visuals::client_gradient_healthbar);
            if (settings::visuals::client_gradient_healthbar) {
                ImGui::SameLine(); ColorChip("##lp.hbgs", "", settings::visuals::client_gradient_healthbar_color_start);
                ImGui::SameLine(); ColorChip("##lp.hbge", "", settings::visuals::client_gradient_healthbar_color_end);
            }
        }
        Checkbox("lp.hp", "Health %", settings::visuals::client_health_percent);
        ImGui::SameLine(); ColorChip("##lp.hpc", "", settings::visuals::client_health_percent_color);
        Checkbox("lp.ab", "Armor Bar", settings::visuals::client_armorbar);
        ImGui::SameLine(); ColorChip("##lp.abc", "", settings::visuals::client_armorbar_color);
        Checkbox("lp.dist", "Distance", settings::visuals::client_distance);
        ImGui::SameLine(); ColorChip("##lp.dc", "", settings::visuals::client_distance_color);
        if (settings::visuals::client_distance)
            ComboI("lp.dm", "Measurement", kDistMeas, kDistMeasCount, settings::visuals::client_distance_measurement);
        Checkbox("lp.tl", "Tool", settings::visuals::client_tool);
        ImGui::SameLine(); ColorChip("##lp.tc2", "", settings::visuals::client_tool_color);
        Checkbox("lp.tr", "Tracer", settings::visuals::client_tracer);
        ImGui::SameLine(); ColorChip("##lp.trc", "", settings::visuals::client_tracer_color);
        if (settings::visuals::client_tracer) {
            SliderF("lp.trt", "Thickness", settings::visuals::client_tracer_thickness, 0.5f, 4.f);
            ComboI("lp.tro", "Origin", kTrcOrigin, kTrcOriginCnt, settings::visuals::client_tracer_origin);
            Checkbox("lp.trout", "Outline", settings::visuals::client_tracer_outline);
            if (settings::visuals::client_tracer_outline)
            {
                ImGui::SameLine(); ColorChip("##lp.troc", "", settings::visuals::client_tracer_outline_color);
            }
        }
        Checkbox("lp.sk", "Skeleton", settings::visuals::client_skeleton);
        ImGui::SameLine(); ColorChip("##lp.skc", "", settings::visuals::client_skeleton_color);
        if (settings::visuals::client_skeleton) {
            Checkbox("lp.sko", "Skeleton Outline", settings::visuals::client_skeleton_outline);
            if (settings::visuals::client_skeleton_outline) {
                ImGui::SameLine(); ColorChip("##lp.skoc", "", settings::visuals::client_skeleton_outline_color);
            }
        }
        Checkbox("lp.oa", "Offscreen Arrows", settings::visuals::client_offscreen_arrows);
        ImGui::SameLine(); ColorChip("##lp.oac", "", settings::visuals::client_offscreen_arrows_color);
        Checkbox("lp.wr", "Water Ripple", settings::visuals::client_water_ripple);
        ImGui::SameLine(); ColorChip("##lp.wrc", "", settings::visuals::client_water_ripple_color);
        Checkbox("lp.glow", "Glow", settings::visuals::client_glow);
        ImGui::SameLine(); ColorChip("##lp.glc", "", settings::visuals::client_glow_color);
        Checkbox("lp.hd2", "Head Dot", settings::visuals::client_headdot);
        ImGui::SameLine(); ColorChip("##lp.hdc", "", settings::visuals::client_headdot_color);
        if (settings::visuals::client_headdot) {
            SliderF("lp.hdt", "Thickness", settings::visuals::client_headdot_thickness, 1.f, 6.f, "%.1f");
            Checkbox("lp.hdf", "Fill", settings::visuals::client_headdot_fill);
            Checkbox("lp.hdoe", "Outline", settings::visuals::client_headdot_outline);
            if (settings::visuals::client_headdot_outline)
            {
                ImGui::SameLine(); ColorChip("##lp.hdoc", "", settings::visuals::client_headdot_outline_color);
            }
        }
        Checkbox("lp.ch", "Highlight", settings::visuals::client_chams);
        ImGui::SameLine(); ColorChip("##lp.chf", "", settings::visuals::client_chams_fill_color);
        if (settings::visuals::client_chams) {
            Checkbox("lp.chfe", "Fill", settings::visuals::client_chams_fill_enabled);
            Checkbox("lp.choe", "Outline", settings::visuals::client_chams_outline_enabled);
            if (settings::visuals::client_chams_outline_enabled)
            {
                ImGui::SameLine(); ColorChip("##lp.cho", "", settings::visuals::client_chams_outline_color);
            }
        }
        Checkbox("lp.ac", "Chams", settings::visuals::client_actual_chams);
        ImGui::SameLine(); ColorChip("##lp.acf", "", settings::visuals::client_actual_chams_color);

        // ── Client Native Chams ──────────────────────────────────────────────
        Checkbox("lp.nch", "Native Chams", settings::visuals::client_native_chams);
        if (settings::visuals::client_native_chams)
        {
            {
                static const char* s_shader_names[9] = {
                    "Flat","Lit","Clay","Glass","Crystal","Ice","Prism","Heat","Core"
                };
                const int n = NativeChams::ShaderNameCount();
                ComboI("lp.nchm", "Shader", s_shader_names, n, settings::visuals::client_native_chams_mode);
            }
            ColorChip("lp.nchc", "Color", settings::visuals::client_native_chams_color);
            Checkbox("lp.nchg", "Glow", settings::visuals::client_native_chams_glow);
            if (settings::visuals::client_native_chams_glow)
            {
                ColorChip("lp.nchgc", "Glow Color", settings::visuals::client_native_chams_glow_color);
                SliderF("lp.nchgs", "Glow Strength",
                    settings::visuals::client_native_chams_glow_strength, 0.f, 1.f, "%.2f");
            }
        }

        // ── Client Highlight Chams (Maple-style) ─────────────────────────────
        Checkbox("lp.hlc", "Highlight Chams", settings::visuals::client_highlight_chams_enabled);
        if (settings::visuals::client_highlight_chams_enabled)
        {
            ColorChip("lp.hlcf", "Fill Color", settings::visuals::client_highlight_chams_fill_color);
            Checkbox("lp.hlco", "Outline", settings::visuals::client_highlight_chams_outline_enabled);
            if (settings::visuals::client_highlight_chams_outline_enabled)
            {
                ImGui::SameLine(); ColorChip("##lp.hlcoc", "", settings::visuals::client_highlight_chams_outline_color);
            }
            Checkbox("lp.hlcw", "Through Walls", settings::visuals::client_highlight_chams_through_walls);
        }

        Checkbox("lp.fl", "Flags", settings::visuals::client_flags);
        ImGui::SameLine(); ColorChip("##lp.flc", "", settings::visuals::client_flags_state_colour);
        Checkbox("lp.radar", "Radar", settings::visuals::client_radar_enabled);
        if (settings::visuals::client_radar_enabled)
            SliderF("lp.rsz", "Radar Size", settings::visuals::client_radar_size, 50.f, 400.f, "%.0f");
        Checkbox("lp.twi", "Target Warning Icon", settings::visuals::client_target_warning_icon);
        if (settings::visuals::client_target_warning_icon)
            SliderF("lp.twis", "Icon Size", settings::visuals::client_target_warning_icon_size, 8.f, 64.f, "%.0f");
        Sep();
        Checkbox("lp.hd", "Headless", settings::visuals::client_headless);
        Checkbox("lp.kb", "Korblox", settings::visuals::client_korblox);
        GEnd();

        GBegin("Animation Changer");
        Checkbox("ac.en", "Enable", settings::troll::animchanger);
        if (settings::troll::animchanger) {
            static const char* kIdleNames[] = {
                "R15 Default","R15 Alt","R15 Alt2","R15 Alt3",
                "Rthro","Rthro Alt","Robot","Ninja","Superhero",
                "Levitation","Stylish","Cartoony","Knight",
                "Pirate","Zombie","Werewolf","Vampire",
                "Astronaut","Mage","Toon","Classic Crouch"
            };
            static const char* kRunNames[] = {
                "R15 Default","R15 Alt","Rthro","Rthro Alt",
                "Robot","Ninja","Superhero","Levitation",
                "Stylish","Cartoony","Classic"
            };
            static const char* kWalkNames[] = {
                "R15 Default","R15 Alt","Rthro","Rthro Alt",
                "Robot","Ninja","Superhero","Levitation",
                "Stylish","Cartoony","Classic"
            };
            static const char* kJumpNames[] = {
                "R15 Default","R15 Alt","Rthro","Rthro Alt",
                "Robot","Ninja","Superhero","Levitation",
                "Stylish","Cartoony","Classic"
            };
            static const char* kFallNames[] = {
                "R15 Default","R15 Alt","Rthro","Rthro Alt",
                "Robot","Ninja","Superhero","Levitation",
                "Stylish","Cartoony","Classic"
            };
            static const char* kClimbNames[] = {
                "R15 Default","R15 Alt","Rthro","Rthro Alt","Classic"
            };
            static const char* kSwimNames[] = {
                "R15 Default","R15 Alt","Rthro","Rthro Alt","Classic"
            };
            ComboI("ac.id", "Idle", kIdleNames, 21, settings::troll::anim_idle);
            ComboI("ac.ru", "Run", kRunNames, 11, settings::troll::anim_run);
            ComboI("ac.wk", "Walk", kWalkNames, 11, settings::troll::anim_walk);
            ComboI("ac.jp", "Jump", kJumpNames, 11, settings::troll::anim_jump);
            ComboI("ac.fa", "Fall", kFallNames, 11, settings::troll::anim_fall);
            ComboI("ac.cl", "Climb", kClimbNames, 5, settings::troll::anim_climb);
            ComboI("ac.sw", "Swim", kSwimNames, 5, settings::troll::anim_swim);
        }
        GEnd();

        GBegin("Misc");
        Checkbox("mv.wm", "Watermark", settings::ui::watermark);
        Checkbox("mv.vh", "View Hitbox", settings::visuals::view_hitbox);
        Checkbox("mv.hit", "Hit Tracers", settings::visuals::hit_tracers_enabled);
        if (settings::visuals::hit_tracers_enabled)
            SliderF("mv.htd", "Duration", settings::visuals::hit_tracers_duration, 0.1f, 5.f);
        SliderF("mv.fis", "Fade In Speed", settings::visuals::fade_in_speed, 0.5f, 20.f);
        SliderF("mv.fos", "Fade Out Speed", settings::visuals::fade_out_speed, 0.5f, 20.f);
        GEnd();
        ImGui::EndChild();
    }

    // ─── Tab content: RAGE ───────────────────────────────────────────────────────
    static void TabRage() {
        float hw = (ImGui::GetContentRegionAvail().x - 8.f) / 2.f;

        ImGui::BeginChild("##rage_L", { hw, 0.f });
        GBegin("Rage");
        Checkbox("rg.hs", "Hit Sounds", settings::rage::hitsounds);
        if (settings::rage::hitsounds) {
            ComboI("rg.hst", "Sound Type", kHitsoundType, kHitsoundTypeCnt, settings::rage::hitsound_type);
            ComboI("rg.hsm", "Method", kActMode, 2, settings::rage::hitsound_method);
        }
        Checkbox("rg.rf", "Rapid Fire", settings::rage::rapidfire);
        Sep();
        Checkbox("rg.ht", "Hit Tracers", settings::rage::hit_tracers);
        if (settings::rage::hit_tracers) {
            ColorChip("rg.htc", "Tracer Color", settings::rage::hit_tracers_color);
            SliderF("rg.htd", "Opacity", settings::rage::hit_tracers_duration, 0.1f, 5.f);
        }
        GEnd();

        GBegin("Hitbox Expander");
        Checkbox("hbe.en", "Enabled", settings::rage::hitbox_expander::enabled);
        if (settings::rage::hitbox_expander::enabled) {
            ComboI("hbe.pt", "Target Part", kPartNames, kPartCount, settings::rage::hitbox_expander::target_part);
            SliderF("hbe.sx", "Size X", settings::rage::hitbox_expander::size_x, 0.5f, 10.f);
            SliderF("hbe.sy", "Size Y", settings::rage::hitbox_expander::size_y, 0.5f, 10.f);
            SliderF("hbe.sz", "Size Z", settings::rage::hitbox_expander::size_z, 0.5f, 10.f);
            Checkbox("hbe.kc", "Knock Check", settings::rage::hitbox_expander::knock_check);
        }
        GEnd();

        GBegin("Spin 360");
        Checkbox("sp.en", "Enabled", settings::rage::spin360::enabled);
        if (settings::rage::spin360::enabled) {
            SliderF("sp.spd", "Speed", settings::rage::spin360::speed, 0.5f, 20.f);
            ComboI("sp.act", "Activation", kActMode, kActCount, settings::rage::spin360::activation_mode);
            KeyBindVk("sp.kb", "Keybind", settings::rage::spin360::keybind);
        }
        GEnd();
        ImGui::EndChild();

        ImGui::SameLine(0, 8.f);

        ImGui::BeginChild("##rage_R", { hw, 0.f });
        GBegin("Hip Height");
        Checkbox("hh.en", "Enabled", settings::rage::hipheight::enabled);
        if (settings::rage::hipheight::enabled)
            SliderF("hh.h", "Height", settings::rage::hipheight::height, 0.f, 10.f);
        GEnd();

        GBegin("Combat Teleport");
        Checkbox("ak.en", "Combat Teleport", settings::rage::autokill::enabled);
        if (settings::rage::autokill::enabled) {
            ComboI("ak.act", "Activation", kActMode, kActCount, settings::rage::autokill::activation_mode);
            KeyBindVk("ak.kb", "Keybind", settings::rage::autokill::keybind);
        }
        GEnd();

        GBegin("Orbit");
        Checkbox("orb.en", "Enabled", settings::movement::orbit::enabled);
        if (settings::movement::orbit::enabled) {
            ComboI("orb.act", "Activation", kActMode, kActCount, settings::movement::orbit::activation_mode);
            KeyBindVk("orb.kb", "Keybind", settings::movement::orbit::keybind);
            ComboI("orb.tp", "Orbit Type", kOrbitType, kOrbitTypeCnt, settings::movement::orbit::orbit_type);
            SliderF("orb.spd", "Speed", settings::movement::orbit::speed, 1.f, 100.f, "%.1f");
            SliderF("orb.r", "Radius", settings::movement::orbit::radius, 1.f, 50.f);
            SliderF("orb.h", "Height Offset", settings::movement::orbit::height_offset, -20.f, 20.f);
            Checkbox("orb.st", "Spectate Target", settings::movement::orbit::spectate_target);
            Checkbox("orb.rnd", "Randomize", settings::movement::orbit::randomize);
            if (settings::movement::orbit::randomize) {
                SliderF("orb.rx", "Rand X", settings::movement::orbit::randomize_x, 0.f, 20.f);
                SliderF("orb.ry", "Rand Y", settings::movement::orbit::randomize_y, 0.f, 20.f);
            }
        }
        GEnd();

        ImGui::EndChild();
    }

    // ─── Tab content: WORLD ──────────────────────────────────────────────────────
    static void TabWorld() {
        float hw = (ImGui::GetContentRegionAvail().x - 8.f) / 2.f;

        ImGui::BeginChild("##world_L", { hw, 0.f });
        GBegin("World");
        Checkbox("lg.fog", "Fog", settings::lighting::fog::enabled);
        if (settings::lighting::fog::enabled) {
            SliderF("lg.fgs", "Fog Start", settings::lighting::fog::fog_start, 0.f, 500.f, "%.0f");
            SliderF("lg.fge", "Fog End", settings::lighting::fog::fog_end, 0.f, 2000.f, "%.0f");
            static float fog_col[4];
            fog_col[0] = settings::lighting::fog::fog_r;
            fog_col[1] = settings::lighting::fog::fog_g;
            fog_col[2] = settings::lighting::fog::fog_b;
            fog_col[3] = 1.f;
            if (ColorChip("lg.fgc", "Fog Color", fog_col)) {
                settings::lighting::fog::fog_r = fog_col[0];
                settings::lighting::fog::fog_g = fog_col[1];
                settings::lighting::fog::fog_b = fog_col[2];
            }
        }
        Checkbox("lg.sh", "Disable Shadows", settings::lighting::shadows::disable);
        Sep();
        Checkbox("lg.ct", "Override Clock", settings::lighting::clocktime::enabled);
        if (settings::lighting::clocktime::enabled)
            SliderF("lg.ctv", "Time", settings::lighting::clocktime::clock_time, 0.f, 24.f, "%.1f h");
        Checkbox("lg.ex", "Override Exposure", settings::lighting::exposure::enabled);
        if (settings::lighting::exposure::enabled)
            SliderF("lg.exv", "Exposure", settings::lighting::exposure::exposure, -3.f, 3.f);
        Sep();
        Checkbox("lg.ltng", "Lightning", settings::visuals::lightning::enabled);
        if (settings::visuals::lightning::enabled)
            SliderF("lg.ltng.iv", "Interval (s)", settings::visuals::lightning::interval, 5.f, 20.f, "%.0f s");
        Sep();
        Checkbox("lg.amb", "Ambient Override", settings::lighting::ambient::enabled);
        if (settings::lighting::ambient::enabled) {
            static float amb_col[4];
            amb_col[0] = settings::lighting::ambient::color[0];
            amb_col[1] = settings::lighting::ambient::color[1];
            amb_col[2] = settings::lighting::ambient::color[2];
            amb_col[3] = 1.f;
            if (ColorChip("lg.ambc", "Ambient Color", amb_col)) {
                settings::lighting::ambient::color[0] = amb_col[0];
                settings::lighting::ambient::color[1] = amb_col[1];
                settings::lighting::ambient::color[2] = amb_col[2];
            }
        }
        Sep();
        Checkbox("rg.snow", "Snow Mode", settings::rage::snow_mode);
        Sep();
        static const char* kSkyStyles[] = { "Liquid", "Aurora", "Stars", "Galaxy", "Retrowave", "Sunset", "Plasma" };
        Checkbox("ws.ss", "Sky Shader", settings::visuals::sky_shader);
        if (settings::visuals::sky_shader) {
            ComboI("ws.sss", "Style", kSkyStyles, 7, settings::visuals::sky_shader_style);
            ColorChip("##ws.sst", "Tint", settings::visuals::sky_shader_tint);
        }
        GEnd();
        ImGui::EndChild();
    }

    // ─── Tab content: MISC ───────────────────────────────────────────────────────
    static void TabMisc() {
        float hw = (ImGui::GetContentRegionAvail().x - 8.f) / 2.f;

        ImGui::BeginChild("##move_L", { hw, 0.f });
        GBegin("Misc");
        Checkbox("ms2.nc", "Noclip", settings::rage::noclip);
        GEnd();

        GBegin("Speed Hack");
        Checkbox("sp.en", "Enabled", settings::movement::speedhack::enabled);
        if (settings::movement::speedhack::enabled) {
            ComboI("sp.md", "Mode", kSpeedMode, kSpeedModeCount, settings::movement::speedhack::mode);
            SliderF("sp.spd", "Speed", settings::movement::speedhack::speed, 1.f, 500.f, "%.0f");
            ComboI("sp.act", "Activation", kActMode, kActCount, settings::movement::speedhack::activation_mode);
            KeyBindVk("sp.kb", "Keybind", settings::movement::speedhack::keybind);
        }
        GEnd();

        GBegin("Jump Hack");
        Checkbox("jh.en", "Enabled", settings::movement::jumphack::enabled);
        if (settings::movement::jumphack::enabled) {
            SliderF("jh.v", "Jump Power", settings::movement::jumphack::value, 1.f, 300.f, "%.0f");
            ComboI("jh.act", "Activation", kActMode, kActCount, settings::movement::jumphack::activation_mode);
            KeyBindVk("jh.kb", "Keybind", settings::movement::jumphack::keybind);
        }
        Checkbox("jh.nc", "No Jump Cooldown", settings::movement::nojumpcooldown::enabled);
        GEnd();

        GBegin("Bunny Hop");
        Checkbox("bhop.en", "Enabled", settings::movement::bhop::enabled);
        if (settings::movement::bhop::enabled) {
            ComboI("bhop.act", "Activation", kActMode, kActCount, settings::movement::bhop::activation_mode);
            if (settings::movement::bhop::activation_mode != 2)
                KeyBindVk("bhop.kb", "Keybind", settings::movement::bhop::keybind);
        }
        GEnd();

        GBegin("Fly Hack");
        Checkbox("fly.en", "Enabled", settings::movement::flyhack::enabled);
        if (settings::movement::flyhack::enabled) {
            ComboI("fly.md", "Mode", kFlyMode, kFlyModeCount, settings::movement::flyhack::mode);
            SliderF("fly.spd", "Speed", settings::movement::flyhack::speed, 1.f, 300.f, "%.0f");
            ComboI("fly.act", "Activation", kActMode, kActCount, settings::movement::flyhack::activation_mode);
            KeyBindVk("fly.kb", "Keybind", settings::movement::flyhack::keybind);
        }
        GEnd();

        GBegin("Exploits");
        Checkbox("ex.afk", "Anti AFK", settings::exploits::antiafk::enabled);
        Checkbox("ex.fp", "Freeze Player", settings::exploits::freezeplayer::enabled);
        if (settings::exploits::freezeplayer::enabled) {
            ComboI("ex.fpact", "Activation", kActMode, kActCount, settings::exploits::freezeplayer::activation_mode);
            KeyBindVk("ex.fpkb", "Keybind", settings::exploits::freezeplayer::keybind);
        }
        GEnd();
        ImGui::EndChild();

        ImGui::SameLine(0, 8.f);

        ImGui::BeginChild("##move_R", { hw, 0.f });
        GBegin("Tickrate");
        Checkbox("tk.en", "Enabled", settings::movement::tickrate::enabled);
        if (settings::movement::tickrate::enabled)
            SliderF("tk.v", "FPS Cap", settings::movement::tickrate::value, 30.f, 1000.f, "%.0f");
        GEnd();

        GBegin("Gravity");
        Checkbox("gv.en", "Enabled", settings::movement::gravity::enabled);
        if (settings::movement::gravity::enabled)
            SliderF("gv.v", "Gravity", settings::movement::gravity::value, 0.f, 800.f, "%.1f");
        GEnd();

        GBegin("Freecam");
        Checkbox("fc.en", "Enabled", settings::movement::freecam::enabled);
        if (settings::movement::freecam::enabled) {
            SliderF("fc.spd", "Speed", settings::movement::freecam::speed, 5.f, 200.f, "%.0f");
            SliderF("fc.sns", "Sensitivity", settings::movement::freecam::sensitivity, 0.0005f, 0.01f, "%.4f");
        }
        GEnd();

        GBegin("Camera FOV");
        Checkbox("cfov.en", "Enabled", settings::misc::camera_fov::enabled);
        if (settings::misc::camera_fov::enabled)
            SliderF("cfov.v", "FOV", settings::misc::camera_fov::fov, 10.f, 120.f, "%.0f");
        GEnd();

        GBegin("Misc");
        Checkbox("ms.ns", "Name Spoofer", settings::misc::name_spoofer);
        if (settings::misc::name_spoofer) {
            ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
            ImGui::InputText("##ms.dn", settings::misc::spoof_display_name,
                sizeof(settings::misc::spoof_display_name));
        }
        GEnd();
        ImGui::EndChild();
    }

    // ─── Independent UI theme persistence (separate from feature configs) ───────
    static float g_ui_roundness = 7.f;
    static bool g_gradient_enabled = false;
    static float g_gradient_end[4]{ 0.18f, 0.08f, 0.32f, 1.f };
    static bool g_theme_loaded = false;
    static void LoadUiTheme() {
        if (g_theme_loaded) return;
        g_theme_loaded = true;
        std::ifstream f("configs/theme.ini");
        if (!f) return;
        f >> T::ACCENT.x >> T::ACCENT.y >> T::ACCENT.z
          >> T::WINDOW.x >> T::WINDOW.y >> T::WINDOW.z
          >> T::GROUP.x >> T::GROUP.y >> T::GROUP.z
          >> T::CTRL.x >> T::CTRL.y >> T::CTRL.z
          >> T::CTRLH.x >> T::CTRLH.y >> T::CTRLH.z
          >> T::TXT.x >> T::TXT.y >> T::TXT.z
          >> T::BORDER.x >> T::BORDER.y >> T::BORDER.z
          >> T::DIM.x >> T::DIM.y >> T::DIM.z
          >> g_ui_roundness;
        int transparent = 0; if (f >> transparent) settings::ui::transparent = transparent != 0;
        int gradient_enabled = 0;
        if (f >> gradient_enabled) g_gradient_enabled = gradient_enabled != 0;
        // Optional trailing values keep older theme.ini files fully compatible.
        float end_r, end_g, end_b, end_a;
        if (f >> end_r >> end_g >> end_b >> end_a) {
            g_gradient_end[0] = Clamp01(end_r);
            g_gradient_end[1] = Clamp01(end_g);
            g_gradient_end[2] = Clamp01(end_b);
            g_gradient_end[3] = Clamp01(end_a);
        }
        settings::ui::accent_color[0] = T::ACCENT.x;
        settings::ui::accent_color[1] = T::ACCENT.y;
        settings::ui::accent_color[2] = T::ACCENT.z;
    }
    static void SaveUiTheme() {
        T::ACCENT = ImVec4(settings::ui::accent_color[0], settings::ui::accent_color[1], settings::ui::accent_color[2], settings::ui::accent_color[3]);
        CreateDirectoryA("configs", nullptr);
        std::ofstream f("configs/theme.ini", std::ios::trunc);
        if (!f) return;
        f << T::ACCENT.x << ' ' << T::ACCENT.y << ' ' << T::ACCENT.z << '\n'
          << T::WINDOW.x << ' ' << T::WINDOW.y << ' ' << T::WINDOW.z << '\n'
          << T::GROUP.x << ' ' << T::GROUP.y << ' ' << T::GROUP.z << '\n'
          << T::CTRL.x << ' ' << T::CTRL.y << ' ' << T::CTRL.z << '\n'
          << T::CTRLH.x << ' ' << T::CTRLH.y << ' ' << T::CTRLH.z << '\n'
          << T::TXT.x << ' ' << T::TXT.y << ' ' << T::TXT.z << '\n'
          << T::BORDER.x << ' ' << T::BORDER.y << ' ' << T::BORDER.z << '\n'
          << T::DIM.x << ' ' << T::DIM.y << ' ' << T::DIM.z << '\n'
          << g_ui_roundness << '\n' << (settings::ui::transparent ? 1 : 0) << '\n'
          << (g_gradient_enabled ? 1 : 0) << '\n'
          << g_gradient_end[0] << ' ' << g_gradient_end[1] << ' '
          << g_gradient_end[2] << ' ' << g_gradient_end[3] << '\n';
    }
    // Persist appearance automatically; no manual theme-save control is needed.
    static void AutoSaveAppearance() {
        static auto last_save = std::chrono::steady_clock::now();
        const auto now = std::chrono::steady_clock::now();
        if (now - last_save >= std::chrono::seconds(1)) {
            SaveUiTheme();
            last_save = now;
        }
    }

    static void PanelTheme() {
        GBegin("Appearance");
        ColorChip("theme.accent", "Accent", settings::ui::accent_color);
        ColorChip("theme.bg", "Window background", &T::WINDOW.x);
        ColorChip("theme.panel", "Panel background", &T::GROUP.x);
        ColorChip("theme.control", "Control background", &T::CTRL.x);
        ColorChip("theme.hover", "Control hover", &T::CTRLH.x);
        ColorChip("theme.text", "Text", &T::TXT.x);
        ColorChip("theme.muted", "Muted text", &T::DIM.x);
        ColorChip("theme.border", "Borders", &T::BORDER.x);
        ImGui::Spacing();
        ImGui::TextUnformatted("Corner roundness");
        const float roundness_width = (std::max)(1.f, ImGui::GetContentRegionAvail().x - 4.f);
        ImGui::SetNextItemWidth(roundness_width);
        ImGui::SliderFloat("##theme_corner_roundness", &g_ui_roundness, 0.f, 14.f, "%.0f px");
        Checkbox("theme.transparent", "Transparent window", settings::ui::transparent);
        Checkbox("theme.gradient", "Enable accent gradient", g_gradient_enabled);
        if (g_gradient_enabled)
            ColorChip("theme.gradient_end", "Gradient end color", g_gradient_end);
        GEnd();

    }

    static void PanelConfigs() {
        static char s_cfg_name[128] = {};
        static std::vector<config::config_info_t> s_cfg_list;
        static int s_cfg_sel = -1;
        static bool s_cfg_dirty = true;
        static bool s_overwrite_confirm = false;
        static bool s_delete_confirm = false;
        static std::string s_delete_name;

        auto center_next_popup = []() {
            // Anchor confirmations to the main Obscyra window, not the desktop
            // viewport. ImGui updates this every frame so the popup follows the
            // menu when it is moved or resized.
            ImGuiWindow* main_window = ImGui::FindWindowByName("##noir");
            if (main_window) {
                const ImVec2 center = main_window->Pos + main_window->Size * 0.5f;
                ImGui::SetNextWindowPos(center, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
            } else {
                const ImGuiViewport* viewport = ImGui::GetMainViewport();
                ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
            }
        };
        constexpr ImGuiWindowFlags kConfirmPopupFlags =
            ImGuiWindowFlags_AlwaysAutoResize |
            ImGuiWindowFlags_NoMove |
            ImGuiWindowFlags_NoResize;

        auto refresh = [&]() {
            s_cfg_list = config::get_config_list();
            std::sort(s_cfg_list.begin(), s_cfg_list.end(), [](const auto& a, const auto& b) {
                return _stricmp(a.name.c_str(), b.name.c_str()) < 0;
            });
            if (s_cfg_sel >= static_cast<int>(s_cfg_list.size())) s_cfg_sel = s_cfg_list.empty() ? -1 : 0;
            s_cfg_dirty = false;
        };
        if (s_cfg_dirty) refresh();

        GBegin("Configs");
        ImGui::TextDisabled("Current config");
        const std::string current_config = external_config::autoload_config;
        if (!current_config.empty() && config::config_exists(current_config))
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(AccA(230)), "%s", current_config.c_str());
        else
            ImGui::TextDisabled("None");
        Sep();
        ImGui::TextDisabled("Save a config");
        ImGui::SetNextItemWidth(-1.f);
        ImGui::InputTextWithHint("##cfg_name", "Enter config name...", s_cfg_name, sizeof(s_cfg_name));
        if (ImGui::Button("Save", { ImGui::GetContentRegionAvail().x, 0.f })) {
            std::string name = s_cfg_name;
            while (!name.empty() && (name.front() == ' ' || name.front() == '\t')) name.erase(name.begin());
            while (!name.empty() && (name.back() == ' ' || name.back() == '\t')) name.pop_back();
            for (char& c : name) if (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|') c = '_';
            if (!name.empty()) {
                if (config::config_exists(name)) {
                    strncpy_s(s_cfg_name, name.c_str(), _TRUNCATE);
                    s_overwrite_confirm = true;
                    ImGui::OpenPopup("Overwrite config?");
                } else if (config::save_config(name)) {
                    strncpy_s(s_cfg_name, name.c_str(), _TRUNCATE);
                    refresh();
                    for (int i = 0; i < static_cast<int>(s_cfg_list.size()); ++i) if (s_cfg_list[i].name == name) s_cfg_sel = i;
                }
            }
        }
        center_next_popup();
        if (ImGui::BeginPopupModal("Overwrite config?", nullptr, kConfirmPopupFlags)) {
            ImGui::TextWrapped("A config with this name already exists. Replace it?");
            if (ImGui::Button("Overwrite", { 110.f, 0.f })) {
                if (config::save_config(s_cfg_name)) { refresh(); for (int i = 0; i < static_cast<int>(s_cfg_list.size()); ++i) if (s_cfg_list[i].name == s_cfg_name) s_cfg_sel = i; }
                s_overwrite_confirm = false; ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel", { 110.f, 0.f })) { s_overwrite_confirm = false; ImGui::CloseCurrentPopup(); }
            ImGui::EndPopup();
        }

        Sep();
        ImGui::TextDisabled("Load a config");
        if (s_cfg_list.empty()) {
            ImGui::TextDisabled("No configs saved yet");
        } else {
            std::vector<const char*> names;
            names.reserve(s_cfg_list.size());
            for (const auto& item : s_cfg_list) names.push_back(item.name.c_str());
            if (s_cfg_sel < 0 || s_cfg_sel >= static_cast<int>(names.size())) s_cfg_sel = 0;
            ImGui::SetNextItemWidth(-1.f);
            if (ImGui::BeginCombo("##cfg_select", names[s_cfg_sel])) {
                for (int i = 0; i < static_cast<int>(names.size()); ++i) {
                    bool selected = s_cfg_sel == i;
                    if (ImGui::Selectable(names[i], selected)) s_cfg_sel = i;
                    if (selected) ImGui::SetItemDefaultFocus();
                }
                ImGui::EndCombo();
            }
            float half = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * .5f;
            if (ImGui::Button("Load", { half, 0.f })) {
                const std::string selected_name = s_cfg_list[s_cfg_sel].name;
                if (config::load_config(selected_name)) {
                    external_config::autoload_config = selected_name;
                    external_config::save();
                }
            }
            ImGui::SameLine();
            if (ImGui::Button("Delete", { half, 0.f })) {
                s_delete_name = s_cfg_list[s_cfg_sel].name;
                s_delete_confirm = true;
                ImGui::OpenPopup("Delete config?");
            }
        }

        center_next_popup();
        if (ImGui::BeginPopupModal("Delete config?", nullptr, kConfirmPopupFlags)) {
            ImGui::TextWrapped("Are you sure you want to permanently delete '%s'?", s_delete_name.c_str());
            if (ImGui::Button("Delete", { 110.f, 0.f })) {
                if (!s_delete_name.empty() && config::delete_config(s_delete_name)) {
                    s_cfg_sel = -1;
                    s_cfg_dirty = true;
                    refresh();
                    if (external_config::autoload_config == s_delete_name) {
                        external_config::autoload_config.clear();
                        external_config::save();
                    }
                }
                s_delete_name.clear();
                s_delete_confirm = false;
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel", { 110.f, 0.f })) {
                s_delete_name.clear();
                s_delete_confirm = false;
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
        GEnd();
    }

    // ─── Panel: Settings ─────────────────────────────────────────────────────────
    static void PanelSettings() {


        GBegin("Menu");
        KeyBindVk("mn.kb", "Menu Keybind", settings::menu::menu_keybind);
        KeyBindVk("mn.pk", "Panic Key", settings::menu::panic_key);
        Checkbox("mn.sp", "Streamproof", settings::menu::streamproof);
        Checkbox("mn.vs", "VSync", settings::menu::vsync);
        bool show_console = !settings::menu::hide_console;
        if (Checkbox("mn.sc", "Show Console", show_console)) {
            settings::menu::hide_console = !show_console;
            external_config::hide_console = settings::menu::hide_console;
            external_config::save();
        }
        Checkbox("mn.pm", "Performance Mode", settings::menu::performance_mode);
        GEnd();

        GBegin("Watermark");
        Checkbox("wm.on", "Show Watermark", settings::ui::watermark);
        if (settings::ui::watermark) {
            Sep();
            Checkbox("wm.cn", "Cheat Name", settings::watermark::show_cheat_name);
            Checkbox("wm.dn", "Display Name", settings::watermark::show_display_name);
            Checkbox("wm.un", "Username", settings::watermark::show_username);
            Checkbox("wm.fps", "FPS", settings::watermark::show_fps);
            Checkbox("wm.ip", "Server IP", settings::watermark::show_server_ip);
            Sep();
            ComboI("wm.sep", "Separator", kSepType, kSepCount, settings::watermark::separator_type);
            ColorChip("wm.col", "Text Color", settings::watermark::text_color);
            Checkbox("wm.rb", "Rainbow", settings::watermark::rainbow);
            if (settings::watermark::rainbow)
                SliderF("wm.rbs", "Rainbow Speed", settings::watermark::rainbow_speed, 0.1f, 10.f);
        }
        GEnd();


        GBegin("Performance");
        Checkbox("pc.fps", "FPS Cap", settings::cilent::fpscaps::enabled);
        GEnd();

        GBegin("Music Player");
        Checkbox("sp.en", "Show Music Player", spotify::enabled);
        GEnd();
    }

    // ─── Rage Bot tab: player list, one-click tp-behind + shoot ─────────────────
    static void TabRageBot() {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2      p0 = ImGui::GetCursorScreenPos();
        float       avw = ImGui::GetContentRegionAvail().x;
        (void)p0; (void)avw;

        static constexpr float RB_ROW_H = 30.f;
        static constexpr float RB_BTN_W = 90.f;

        // ── Keybind teleport settings ─────────────────────────────────────────────
        GBegin("Auto Teleport");
        ComboI("rbt.act", "Activation", kActMode, kActCount, settings::rage::combat_teleport::activation_mode);
        KeyBindVk("rbt.kb", "Keybind", settings::rage::combat_teleport::keybind);
        GEnd();

        std::vector<cache::entity_t> snap;
        {
            std::lock_guard<std::mutex> lk(cache::mtx);
            snap = cache::cached_players;
        }

        ImGui::BeginChild("##rbot_scroll", { 0.f, 0.f }, ImGuiChildFlags_None);

        if (snap.empty()) {
            ImVec2 av = ImGui::GetContentRegionAvail();
            const char* msg = "No players in range";
            ImVec2 ts = ImGui::CalcTextSize(msg);
            ImGui::SetCursorPos({ (av.x - ts.x) * 0.5f, (av.y - ts.y) * 0.5f });
            ImGui::TextColored(T::DIM, "%s", msg);
        }

        int row = 0;
        for (auto& ent : snap) {
            auto hrp_it = ent.parts.find("HumanoidRootPart");
            if (hrp_it == ent.parts.end() || !hrp_it->second.address) { ++row; continue; }

            ImGui::PushID(row);
            ImVec2 rp = ImGui::GetCursorScreenPos();
            float  rw = ImGui::GetContentRegionAvail().x;

            bool hov = ImGui::IsMouseHoveringRect(rp, { rp.x + rw, rp.y + RB_ROW_H });
            ImU32 bg = hov ? IM_COL32(36, 36, 44, 255)
                : (row % 2 == 0 ? IM_COL32(18, 18, 22, 255) : IM_COL32(22, 22, 27, 255));
            dl->AddRectFilled(rp, { rp.x + rw, rp.y + RB_ROW_H }, bg);
            if (hov) dl->AddRectFilled(rp, { rp.x + 2.f, rp.y + RB_ROW_H }, U32(T::ACCENT));

            const std::string& dname = ent.display_name.empty() ? ent.name : ent.display_name;
            std::string disp = dname.size() > 28 ? dname.substr(0, 26) + ".." : dname;
            {
                ImVec2 txt_pos = { rp.x + 10.f, rp.y + (RB_ROW_H - ImGui::GetFontSize()) * 0.5f };
                ImGui::SetCursorScreenPos(txt_pos);
                if (ent.knocked) {
                    ImGui::TextColored(ImVec4(0.78f, 0.23f, 0.23f, 1.f), "%s", disp.c_str());
                }
                else {
                    ImVec4 ac = T::ACCENT;
                    ac.w = 1.f;
                    ac.x = ac.x * 0.85f + 0.05f;
                    ac.y = ac.y * 0.85f + 0.05f;
                    ac.z = ac.z * 0.85f + 0.05f;
                    ImGui::TextColored(ac, "%s", disp.c_str());
                }
            }

            float bx = rp.x + rw - RB_BTN_W - 6.f;
            float by = rp.y + (RB_ROW_H - 20.f) * 0.5f;
            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.f);
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.f, 0.f));
            ImGui::SetCursorScreenPos({ bx, by });
            ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(26, 26, 32, 255));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(210, 60, 60, 50));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(210, 60, 60, 130));
            ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(210, 80, 80, 230));

            if (ImGui::Button("TELEPORT##rbt", { RB_BTN_W, 20.f })) {
                do {
                    try {
                        auto tgt_prim = hrp_it->second.get_primitive();
                        if (!tgt_prim.address) break;

                        auto tgt_pos = memory->read<math::vector3>(
                            tgt_prim.address + Offsets::Primitive::Position);

                        // default: shift Z, override with actual forward if readable
                        math::vector3 behind = { tgt_pos.x, tgt_pos.y, tgt_pos.z + 3.f };
                        try {
                            auto rot = memory->read<math::matrix3>(
                                tgt_prim.address + Offsets::Primitive::Rotation);
                            math::vector3 fwd = rot.forward();
                            behind = { tgt_pos.x - fwd.x * 3.f, tgt_pos.y, tgt_pos.z - fwd.z * 3.f };
                        }
                        catch (...) {}

                        {
                            std::lock_guard<std::mutex> lk2(cache::mtx);
                            auto lit = cache::cached_local_player.parts.find("HumanoidRootPart");
                            if (lit == cache::cached_local_player.parts.end() || !lit->second.address) break;
                            auto loc_prim = lit->second.get_primitive();
                            if (!loc_prim.address) break;
                            math::vector3 zero{};
                            memory->write<math::vector3>(
                                loc_prim.address + Offsets::Primitive::Position, behind);
                            memory->write<math::vector3>(
                                loc_prim.address + Offsets::Primitive::AssemblyLinearVelocity, zero);
                            s_rbot_tp_locked = true;
                            s_rbot_tp_lock_pos = behind;
                            s_rbot_tp_lock_prim = loc_prim.address;
                        }

                        math::vector3 head_pos = tgt_pos;
                        auto head_it = ent.parts.find("Head");
                        if (head_it != ent.parts.end() && head_it->second.address) {
                            try {
                                auto hp = head_it->second.get_primitive();
                                if (hp.address)
                                    head_pos = memory->read<math::vector3>(
                                        hp.address + Offsets::Primitive::Position);
                            }
                            catch (...) {}
                        }
                        if (raycast_silent::installed())
                            raycast_silent::set_active(true, head_pos, false);

                        INPUT inp[2]{};
                        inp[0].type = INPUT_MOUSE; inp[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
                        inp[1].type = INPUT_MOUSE; inp[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
                        SendInput(2, inp, sizeof(INPUT));
                    }
                    catch (...) {}
                } while (false);
            }

            ImGui::PopStyleColor(4);
            ImGui::PopStyleVar(2);

            dl->AddLine({ rp.x, rp.y + RB_ROW_H }, { rp.x + rw, rp.y + RB_ROW_H }, IM_COL32(30, 30, 36, 255));
            ImGui::SetCursorScreenPos({ rp.x, rp.y + RB_ROW_H });
            ImGui::Dummy({ rw, 0.f });
            ImGui::PopID();
            ++row;
        }

        ImGui::EndChild();

        // ── Rage bot / teleport ───────────────────────────────────────────────────
        ImGui::Spacing();
        TabRageBot();
    }


    // ─── Skin Changer tab ────────────────────────────────────────────────────────
    static void TabSkinChanger() {
        float hw = (ImGui::GetContentRegionAvail().x - 8.f) / 2.f;

        ImGui::BeginChild("##skin_L", { hw, 0.f });

        GBegin("Skin Changer");
        Checkbox("sk.en", "Enabled", settings::skinchanger::enabled);
        Checkbox("sk.reap", "Auto Reapply", settings::skinchanger::auto_reapply);
        SliderF("sk.interval", "Reapply Interval", settings::skinchanger::reapply_interval, 0.1f, 5.0f, "%.1fs");
        KeyBindVk("sk.probe", "Probe Key", settings::skinchanger::probe_keybind);
        GEnd();

        GBegin("Status");
        ImGui::TextColored({ 0.6f, 0.8f, 1.f, 1.f }, "%s", features::skinchanger::last_status());
        if (ImGui::Button("Probe Held Weapon")) {
            features::skinchanger::probe_held_tool("probed_skin");
        }
        ImGui::SameLine();
        if (ImGui::Button("Restore All")) {
            features::skinchanger::restore_all();
        }
        GEnd();

        ImGui::EndChild();

        ImGui::SameLine(0, 8.f);

        ImGui::BeginChild("##skin_R", { hw, 0.f });

        // weapon skin selectors — scrollable list
        GBegin("Weapon Skins");
        static int scroll_weapon = 0;
        constexpr int kWeaponCount = static_cast<int>(RivalsWeapon::COUNT);
        constexpr int kPageSize = 8;

        // nav buttons
        {
            char pg[32];
            snprintf(pg, sizeof(pg), "%d/%d", scroll_weapon / kPageSize + 1,
                (kWeaponCount + kPageSize - 1) / kPageSize);
            ImGui::Text("%s", pg);
            ImGui::SameLine();
            if (ImGui::SmallButton("<##skp")) {
                scroll_weapon -= kPageSize;
                if (scroll_weapon < 0) scroll_weapon = 0;
            }
            ImGui::SameLine();
            if (ImGui::SmallButton(">##skn")) {
                scroll_weapon += kPageSize;
                if (scroll_weapon >= kWeaponCount) scroll_weapon = kWeaponCount - kPageSize;
                if (scroll_weapon < 0) scroll_weapon = 0;
            }
        }

        for (int i = scroll_weapon; i < scroll_weapon + kPageSize && i < kWeaponCount; ++i) {
            auto weapon = static_cast<RivalsWeapon>(i);
            auto skins = get_skins_for_weapon(weapon);
            int skin_count = static_cast<int>(skins.size());

            // build combo items
            static thread_local std::vector<const char*> items;
            items.clear();
            for (auto& s : skins) items.push_back(s.c_str());

            char id[32]; snprintf(id, sizeof(id), "sk.w%d", i);
            ComboI(id, weapon_display_names[i], items.data(), skin_count,
                settings::skinchanger::skin_selection[i]);
        }
        GEnd();

        ImGui::EndChild();
    }

    // ─── Responsive K2P-style navigation ────────────────────────────────────────
    static const int kNavTabs[] = { 1,2,3,4,5,6,7,8,9,10 };
    static const char* kNavNames[] = { "Combat","Trigger","Silent","Visuals","World","Rage","Misc","Settings","Players","Theme" };
    // Text-only navigation keeps every tab label clear and consistent.
    static void DrawSidebar(float height) {
        const float sw = 146.f;
        ImGui::BeginChild("##sidebar", { sw, height }, ImGuiChildFlags_Border, ImGuiWindowFlags_NoScrollbar);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 pos = ImGui::GetWindowPos();
        const ImVec2 size = ImGui::GetWindowSize();

        if (g_gradient_enabled) {
            const ImU32 gradient_start = U32(T::ACCENT);
            const ImU32 gradient_end = ImGui::ColorConvertFloat4ToU32(
                ImVec4(g_gradient_end[0], g_gradient_end[1], g_gradient_end[2], g_gradient_end[3]));
            dl->AddRectFilledMultiColor(
                { pos.x + 1.f, pos.y + 1.f }, { pos.x + size.x - 1.f, pos.y + size.y - 1.f },
                gradient_start, gradient_start, gradient_end, gradient_end);
        }
        else {
            dl->AddRectFilledMultiColor(
                { pos.x + 1.f, pos.y + 1.f }, { pos.x + size.x - 1.f, pos.y + size.y - 1.f },
                IM_COL32(12, 22, 39, 255), IM_COL32(5, 12, 25, 255),
                IM_COL32(3, 8, 18, 255), IM_COL32(8, 17, 31, 255));
        }
        dl->AddRectFilled({ pos.x, pos.y }, { pos.x + 2.f, pos.y + size.y }, AccA(180));

        const ImVec2 mark{ pos.x + 15.f, pos.y + 15.f };
        dl->AddRectFilled(mark, { mark.x + 28.f, mark.y + 28.f }, AccA(235), 7.f);
        dl->AddText(ImGui::GetFont(), 17.f, { mark.x + 7.f, mark.y + 5.f },
            IM_COL32(255, 255, 255, 255), "O");
        dl->AddText({ pos.x + 51.f, pos.y + 14.f }, U32(T::TXT), "OBSCYRA");
        dl->AddText(ImGui::GetFont(), 9.f, { pos.x + 52.f, pos.y + 30.f },
            U32(T::DIM), "CONTROL CENTER");
        dl->AddLine({ pos.x + 12.f, pos.y + 54.f }, { pos.x + sw - 12.f, pos.y + 54.f }, U32(T::BORDER));

        const float top = 68.f;
        const float bottom = 54.f;
        const float available = (std::max)(0.f, height - top - bottom);
        const float item_h = (std::max)(29.f, (std::min)(37.f, available / 10.f));
        ImGui::SetCursorPosY(top);
        ImGui::SetCursorPosX(15.f);
        ImGui::TextColored(T::DIM, "WORKSPACE");
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 4.f);

        for (int i = 0; i < (int)(sizeof(kNavTabs) / sizeof(kNavTabs[0])); ++i) {
            const int tab = kNavTabs[i];
            const bool active = (g_tab == tab);
            ImGui::PushID(tab);
            const ImVec2 p = ImGui::GetCursorScreenPos();
            const float w = ImGui::GetContentRegionAvail().x;
            const bool hovered = ImGui::IsMouseHoveringRect(p, { p.x + w, p.y + item_h });
            if (active) {
                dl->AddRectFilled({ p.x + 5.f, p.y + 1.f }, { p.x + w - 5.f, p.y + item_h - 1.f },
                    IM_COL32(255, 255, 255, 10), 6.f);
                dl->AddRectFilled({ p.x + 5.f, p.y + 7.f }, { p.x + 8.f, p.y + item_h - 7.f },
                    U32(T::ACCENT), 2.f);
            }
            else if (hovered) {
                dl->AddRectFilled({ p.x + 5.f, p.y + 1.f }, { p.x + w - 5.f, p.y + item_h - 1.f },
                    IM_COL32(255, 255, 255, 5), 6.f);
            }
            dl->AddText({ p.x + 20.f, p.y + (item_h - ImGui::GetFontSize()) * 0.5f },
                U32(active ? T::TXT : (hovered ? T::TXT : T::DIM)), kNavNames[i]);
            if (active)
                dl->AddCircleFilled({ p.x + w - 15.f, p.y + item_h * 0.5f }, 2.5f, U32(T::ACCENT));
            ImGui::InvisibleButton("##nav", { w, item_h });
            if (ImGui::IsItemClicked()) g_tab = tab;
            ImGui::PopID();
        }

        const float cfg_h = 35.f;
        const float cfg_y = (std::max)(top + 10.f, height - cfg_h - 9.f);
        dl->AddLine({ pos.x + 12.f, pos.y + cfg_y - 10.f },
            { pos.x + sw - 12.f, pos.y + cfg_y - 10.f }, U32(T::BORDER));
        ImGui::SetCursorPosY(cfg_y);
        ImGui::SetCursorPosX(5.f);
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const float w = ImGui::GetContentRegionAvail().x;
        const bool active = (g_tab == 11);
        const bool hovered = ImGui::IsMouseHoveringRect(p, { p.x + w, p.y + cfg_h });
        if (active || hovered)
            dl->AddRectFilled({ p.x, p.y }, { p.x + w, p.y + cfg_h },
                active ? IM_COL32(255, 255, 255, 10) : IM_COL32(255, 255, 255, 5), 6.f);
        dl->AddText({ p.x + 15.f, p.y + (cfg_h - ImGui::GetFontSize()) * 0.5f },
            U32(active ? T::TXT : T::DIM), "Configs");
        if (active)
            dl->AddCircleFilled({ p.x + w - 12.f, p.y + cfg_h * 0.5f }, 2.5f, U32(T::ACCENT));
        ImGui::InvisibleButton("##configs_nav", { w, cfg_h });
        if (ImGui::IsItemClicked()) g_tab = 11;
        ImGui::EndChild();
    }

    // ─── ui::render & ui::frame_size ─────────────────────────────────────────────
    namespace ui {

        // Called by the main loop even when the menu is hidden, so theme changes
        // are persisted independently of menu visibility.
        void persistence_tick() { ::AutoSaveAppearance(); }

        ImVec2 frame_size() { return { kW, kH }; }

        void set_nav(int n) { (void)n; }   // legacy external hook; navigation is now in the sidebar
        void set_tab(int t) { g_tab = t; }   // called by render.cpp topbar
        int  get_tab() { return g_tab; } // called by render.cpp topbar

        void render() {
            LoadUiTheme();
            // Theme persistence is handled by ui::persistence_tick() in the main loop.
            // render_t::start_render() owns the INSERT key, WS_EX_TRANSPARENT toggle, and F7 panic kill.
            // We just read the result — zero desync, zero double-handler.
            // ── Rivals Rage: tp-lock re-write (every frame, keeps us glued behind target) ──
            if (s_rg_tp_locked && s_rg_tp_lock_prim) {
                try {
                    math::vector3 zero{};
                    memory->write<math::vector3>(s_rg_tp_lock_prim + Offsets::Primitive::Position, s_rg_tp_lock_pos);
                    memory->write<math::vector3>(s_rg_tp_lock_prim + Offsets::Primitive::AssemblyLinearVelocity, zero);
                }
                catch (...) { s_rg_tp_locked = false; s_rg_tp_lock_prim = 0; }
            }
            if (!s_rivals_rage_active) { s_rg_tp_locked = false; s_rg_tp_lock_prim = 0; }
            // Bot tab tp-lock re-write
            if (s_rbot_tp_locked && s_rbot_tp_lock_prim) {
                try {
                    math::vector3 zero{};
                    memory->write<math::vector3>(s_rbot_tp_lock_prim + Offsets::Primitive::Position, s_rbot_tp_lock_pos);
                    memory->write<math::vector3>(s_rbot_tp_lock_prim + Offsets::Primitive::AssemblyLinearVelocity, zero);
                }
                catch (...) { s_rbot_tp_locked = false; s_rbot_tp_lock_prim = 0; }
            }

            // ── Rage Bot keybind teleport tick ───────────────────────────────────────
            // Fires tp-behind-nearest on keybind (toggle/hold/always), same logic as
            // the per-row TELEPORT button but driven by the activation mode.
            {
                keybind::keybind_t rbt_kb{};
                rbt_kb.key = settings::rage::combat_teleport::keybind;
                rbt_kb.mode = static_cast<keybind::activation_mode>(settings::rage::combat_teleport::activation_mode);

                bool kb_fire = false;
                if (settings::rage::combat_teleport::keybind != 0) {
                    bool is_now_active = keybind::is_active(rbt_kb);
                    if (settings::rage::combat_teleport::activation_mode == 0) {
                        // toggle: fire once per press edge
                        static bool s_rbt_prev = false;
                        if (is_now_active && !s_rbt_prev) {
                            settings::rage::combat_teleport::enabled = !settings::rage::combat_teleport::enabled;
                        }
                        s_rbt_prev = is_now_active;
                        kb_fire = settings::rage::combat_teleport::enabled;
                    }
                    else {
                        // hold (1) or always (2)
                        kb_fire = is_now_active;
                    }
                }

                if (kb_fire) {
                    using clk_rbt = std::chrono::steady_clock;
                    static auto s_rbt_last = clk_rbt::now();
                    auto rbt_now = clk_rbt::now();
                    if (std::chrono::duration_cast<std::chrono::milliseconds>(rbt_now - s_rbt_last).count() >= 100) {
                        s_rbt_last = rbt_now;
                        do {
                            // Snapshot players without holding the lock during memory reads.
                            std::vector<cache::entity_t> snap;
                            cache::entity_t loc_snap;
                            {
                                std::lock_guard<std::mutex> lk(cache::mtx);
                                snap = cache::cached_players;
                                loc_snap = cache::cached_local_player;
                            }

                            // Get local position for distance sort.
                            math::vector3 loc_pos{};
                            {
                                auto lit = loc_snap.parts.find("HumanoidRootPart");
                                if (lit != loc_snap.parts.end() && lit->second.address) {
                                    try {
                                        auto lp = lit->second.get_primitive();
                                        if (lp.address)
                                            loc_pos = memory->read<math::vector3>(
                                                lp.address + Offsets::Primitive::Position);
                                    }
                                    catch (...) {}
                                }
                            }

                            // Find nearest alive enemy.
                            cache::entity_t nearest{};
                            float min_dsq = 1e18f;
                            for (const auto& ent : snap) {
                                if (ent.instance.address == loc_snap.instance.address) continue;
                                if (ent.knocked || ent.health <= 0.0f) continue;
                                auto hit = ent.parts.find("HumanoidRootPart");
                                if (hit == ent.parts.end() || !hit->second.address) continue;
                                try {
                                    auto pp = hit->second.get_primitive();
                                    if (!pp.address) continue;
                                    auto pos = memory->read<math::vector3>(
                                        pp.address + Offsets::Primitive::Position);
                                    float dx = pos.x - loc_pos.x, dy = pos.y - loc_pos.y, dz = pos.z - loc_pos.z;
                                    float dsq = dx * dx + dy * dy + dz * dz;
                                    if (dsq < min_dsq) { min_dsq = dsq; nearest = ent; }
                                }
                                catch (...) {}
                            }
                            if (!nearest.instance.address) break;

                            // Teleport behind nearest.
                            auto hrp_it = nearest.parts.find("HumanoidRootPart");
                            if (hrp_it == nearest.parts.end() || !hrp_it->second.address) break;
                            try {
                                auto tgt_prim = hrp_it->second.get_primitive();
                                if (!tgt_prim.address) break;
                                auto tgt_pos = memory->read<math::vector3>(
                                    tgt_prim.address + Offsets::Primitive::Position);

                                math::vector3 behind = { tgt_pos.x, tgt_pos.y, tgt_pos.z + 3.f };
                                try {
                                    auto rot = memory->read<math::matrix3>(
                                        tgt_prim.address + Offsets::Primitive::Rotation);
                                    math::vector3 fwd = rot.forward();
                                    behind = { tgt_pos.x - fwd.x * 3.f, tgt_pos.y, tgt_pos.z - fwd.z * 3.f };
                                }
                                catch (...) {}

                                auto lit = loc_snap.parts.find("HumanoidRootPart");
                                if (lit == loc_snap.parts.end() || !lit->second.address) break;
                                auto loc_prim = lit->second.get_primitive();
                                if (!loc_prim.address) break;
                                math::vector3 zero{};
                                memory->write<math::vector3>(loc_prim.address + Offsets::Primitive::Position, behind);
                                memory->write<math::vector3>(loc_prim.address + Offsets::Primitive::AssemblyLinearVelocity, zero);
                                s_rbot_tp_locked = true;
                                s_rbot_tp_lock_pos = behind;
                                s_rbot_tp_lock_prim = loc_prim.address;

                                // aim at head + shoot
                                math::vector3 head_pos = tgt_pos;
                                auto head_it = nearest.parts.find("Head");
                                if (head_it != nearest.parts.end() && head_it->second.address) {
                                    try {
                                        auto hp = head_it->second.get_primitive();
                                        if (hp.address)
                                            head_pos = memory->read<math::vector3>(
                                                hp.address + Offsets::Primitive::Position);
                                    }
                                    catch (...) {}
                                }
                                if (raycast_silent::installed())
                                    raycast_silent::set_active(true, head_pos, false);
                                INPUT inp[2]{};
                                inp[0].type = INPUT_MOUSE; inp[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
                                inp[1].type = INPUT_MOUSE; inp[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
                                SendInput(2, inp, sizeof(INPUT));
                            }
                            catch (...) {}
                        } while (false);
                    }
                }
            }

            // ── Rivals Rage tick: uses player-list selected target, tp behind, kill ────
            // Enable rage AFTER selecting a player in the Players tab — same target source.
            if (s_rivals_rage_active) {
                using clk_rg = std::chrono::steady_clock;
                static auto s_rg_last = clk_rg::now();
                auto rg_now = clk_rg::now();
                if (std::chrono::duration_cast<std::chrono::milliseconds>(rg_now - s_rg_last).count() >= 100) {
                    s_rg_last = rg_now;
                    do {
                        // need a selected player from the player list
                        const uint64_t sel_addr = settings::rage::playerlist::selected_address;
                        if (!sel_addr) break;

                        // get local HRP prim
                        uint64_t local_prim_addr = 0;
                        {
                            std::lock_guard<std::mutex> lk(cache::mtx);
                            auto lit = cache::cached_local_player.parts.find("HumanoidRootPart");
                            if (lit != cache::cached_local_player.parts.end() && lit->second.address) {
                                try {
                                    auto lp = lit->second.get_primitive();
                                    if (lp.address) local_prim_addr = lp.address;
                                }
                                catch (...) {}
                            }
                        }
                        if (!local_prim_addr) break;

                        // find selected player in cache by HRP address
                        std::lock_guard<std::mutex> lk(cache::mtx);
                        for (auto& ent : cache::cached_players) {
                            auto hrp_it = ent.parts.find("HumanoidRootPart");
                            if (hrp_it == ent.parts.end()) continue;
                            if (hrp_it->second.address != sel_addr) continue;
                            try {
                                auto tgt_prim = hrp_it->second.get_primitive();
                                if (!tgt_prim.address) break;

                                auto tgt_pos = memory->read<math::vector3>(
                                    tgt_prim.address + Offsets::Primitive::Position);

                                // head for silent aim
                                math::vector3 head_pos = tgt_pos;
                                auto head_it = ent.parts.find("Head");
                                if (head_it != ent.parts.end() && head_it->second.address) {
                                    try {
                                        auto hp = head_it->second.get_primitive();
                                        if (hp.address)
                                            head_pos = memory->read<math::vector3>(hp.address + Offsets::Primitive::Position);
                                    }
                                    catch (...) {}
                                }

                                // behind: read HRP rotation, step opposite of forward
                                math::vector3 behind_pos = { tgt_pos.x, tgt_pos.y, tgt_pos.z + 3.f };
                                try {
                                    auto rot = memory->read<math::matrix3>(
                                        tgt_prim.address + Offsets::Primitive::Rotation);
                                    math::vector3 fwd = rot.forward();
                                    behind_pos = {
                                        tgt_pos.x - fwd.x * 3.f,
                                        tgt_pos.y,
                                        tgt_pos.z - fwd.z * 3.f
                                    };
                                }
                                catch (...) {}

                                // teleport local player behind target
                                math::vector3 zero{};
                                memory->write<math::vector3>(local_prim_addr + Offsets::Primitive::Position, behind_pos);
                                memory->write<math::vector3>(local_prim_addr + Offsets::Primitive::AssemblyLinearVelocity, zero);
                                // lock position to fight server snap-back
                                s_rg_tp_locked = true;
                                s_rg_tp_lock_pos = behind_pos;
                                s_rg_tp_lock_prim = local_prim_addr;

                                // aim + shoot
                                if (raycast_silent::installed())
                                    raycast_silent::set_active(true, head_pos, false);
                                INPUT inp[2]{};
                                inp[0].type = INPUT_MOUSE; inp[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
                                inp[1].type = INPUT_MOUSE; inp[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
                                SendInput(2, inp, sizeof(INPUT));
                            }
                            catch (...) {}
                            break;
                        }
                    } while (false);
                }
            }

            if (!ui::g_menu_visible) return;

            // ── loverboy defaults — applied once ─────────────────────────────────
            static bool s_lb_defaults = false;
            if (!s_lb_defaults) {
                s_lb_defaults = true;
                // base UI accent → loverboy azure (only if still the stock mint default #53D6B9)
                float* ac = settings::ui::accent_color;
                if (fabsf(ac[0] - 83 / 255.f) < 0.03f && fabsf(ac[1] - 214 / 255.f) < 0.03f &&
                    fabsf(ac[2] - 185 / 255.f) < 0.03f) {
                    ac[0] = 10 / 255.f; ac[1] = 164 / 255.f; ac[2] = 223 / 255.f; ac[3] = 1.f;
                }
                // transparent mode OFF by default
                settings::ui::transparent = false;
                // box fill → soft pink instead of grey (only if still the stock grey default)
                float* bf = settings::visuals::box_fill_color;
                if (fabsf(bf[0] - 0.2f) < 0.04f && fabsf(bf[1] - 0.2f) < 0.04f && fabsf(bf[2] - 0.2f) < 0.04f)
                {
                    bf[0] = 1.0f; bf[1] = 0.55f; bf[2] = 0.80f;
                }
                float* cbf = settings::visuals::client_box_fill_color;
                if (fabsf(cbf[0] - 0.2f) < 0.04f && fabsf(cbf[1] - 0.2f) < 0.04f && fabsf(cbf[2] - 0.2f) < 0.04f)
                {
                    cbf[0] = 1.0f; cbf[1] = 0.55f; cbf[2] = 0.80f;
                }
                // music player OFF by default
                spotify::enabled = false;
            }
            LoadUiTheme();
            T::ACCENT = ImVec4(settings::ui::accent_color[0], settings::ui::accent_color[1],
                settings::ui::accent_color[2], settings::ui::accent_color[3]);
            apply_theme();
            ImGui::GetStyle().WindowRounding = g_ui_roundness;
            ImGui::GetStyle().ChildRounding = g_ui_roundness > 2.f ? g_ui_roundness - 2.f : 0.f;
            ImGui::GetStyle().FrameRounding = g_ui_roundness > 2.f ? g_ui_roundness - 2.f : 0.f;

            ImGuiIO& io = ImGui::GetIO();

            // Transparent mode: scale alpha of every background/panel colour so the
            // entire window breathes through — not just the outer frame.
            if (settings::ui::transparent) {
                static const int kBgSlots[] = {
                    ImGuiCol_WindowBg, ImGuiCol_ChildBg, ImGuiCol_PopupBg,
                    ImGuiCol_FrameBg,  ImGuiCol_FrameBgHovered, ImGuiCol_FrameBgActive,
                    ImGuiCol_TitleBg,  ImGuiCol_TitleBgActive,
                    ImGuiCol_ScrollbarBg, ImGuiCol_Header,
                };
                ImVec4* c = ImGui::GetStyle().Colors;
                for (int s : kBgSlots) c[s].w = 0.5f;
            }

            const ImVec2 display = io.DisplaySize;
            // Preserve the original 760x600 minimum window size.
            const ImVec2 min_size{ (std::min)(760.f, (std::max)(360.f, display.x - 24.f)),
                                   (std::min)(600.f, (std::max)(420.f, display.y - 24.f)) };
            const ImVec2 max_size{ (std::max)(min_size.x, display.x - 16.f),
                                   (std::max)(min_size.y, display.y - 16.f) };
            static bool s_window_size_loaded = false;
            static bool s_window_size_applied = false;
            static ImVec2 s_saved_window_size{ kW, kH };
            if (!s_window_size_loaded) {
                s_window_size_loaded = true;
                std::ifstream size_file("configs/window.ini");
                float saved_w = 0.f, saved_h = 0.f;
                if (size_file >> saved_w >> saved_h && saved_w > 0.f && saved_h > 0.f) {
                    s_saved_window_size.x = (std::max)(min_size.x, (std::min)(saved_w, max_size.x));
                    s_saved_window_size.y = (std::max)(min_size.y, (std::min)(saved_h, max_size.y));
                }
            }
            const ImVec2 initial_size{
                (std::max)(min_size.x, (std::min)(s_saved_window_size.x, max_size.x)),
                (std::max)(min_size.y, (std::min)(s_saved_window_size.y, max_size.y))
            };
            ImVec2 center = { (display.x - initial_size.x) * 0.5f, (display.y - initial_size.y) * 0.5f };

            ImGui::SetNextWindowPos(center, ImGuiCond_Once);
            // Apply our own saved size exactly once, overriding stale ImGui .ini data.
            if (!s_window_size_applied) {
                ImGui::SetNextWindowSize(initial_size, ImGuiCond_Always);
                s_window_size_applied = true;
            }
            ImGui::SetNextWindowSizeConstraints(min_size, max_size);
            ImGui::SetNextWindowBgAlpha(settings::ui::transparent ? 0.5f : 1.f);

            ImGuiWindowFlags wflags =
                ImGuiWindowFlags_NoTitleBar |
                ImGuiWindowFlags_NoScrollbar |
                ImGuiWindowFlags_NoScrollWithMouse;

            if (!ImGui::Begin("##noir", nullptr, wflags)) { ImGui::End(); return; }

            float win_w = ImGui::GetWindowWidth();
            // Save the resized window dimensions independently of feature configs.
            {
                static auto s_last_window_size_save = std::chrono::steady_clock::now();
                const auto now = std::chrono::steady_clock::now();
                if (now - s_last_window_size_save >= std::chrono::seconds(1)) {
                    const ImVec2 current_size = ImGui::GetWindowSize();
                    CreateDirectoryA("configs", nullptr);
                    {
                        std::ofstream size_file("configs/window.ini.tmp", std::ios::trunc);
                        if (size_file) {
                            size_file << current_size.x << ' ' << current_size.y << '\n';
                            size_file.close();
                            if (size_file.good()) {
                                MoveFileExA("configs/window.ini.tmp", "configs/window.ini",
                                    MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
                            }
                        }
                    }
                    s_last_window_size_save = now;
                }
            }

            // Clean, even outer frame; no top strip/title decoration.
            {
                ImDrawList* wdl = ImGui::GetWindowDrawList();
                ImVec2 wp = ImGui::GetWindowPos(), ws = ImGui::GetWindowSize();
                wdl->AddRect(wp, {wp.x+ws.x,wp.y+ws.y}, U32(T::BORDER), g_ui_roundness, 0, 1.f);
                wdl->AddRectFilled({ wp.x + 12.f, wp.y + 1.f },
                    { wp.x + ws.x - 12.f, wp.y + 2.5f }, AccA(165), 1.f);
                wdl->AddRectFilled({ wp.x + 1.f, wp.y + 1.f },
                    { wp.x + 3.f, wp.y + ws.y - 1.f }, AccA(35), 1.f);
            }
            if (g_tab < 1 || g_tab > 11) g_tab = 1;
            float content_h = ImGui::GetContentRegionAvail().y;
            DrawSidebar(content_h);
            ImGui::SameLine(0.f, 10.f);
            // Keep content constrained to the available width; panels resize their
            // controls instead of creating a horizontal scrolling area.
            ImGui::BeginChild("##main_content", {0.f, content_h}, ImGuiChildFlags_None,
                ImGuiWindowFlags_AlwaysUseWindowPadding);
            if (g_tab == 11) { PanelConfigs(); ImGui::EndChild(); }
            else if (g_tab == 10) { PanelTheme(); ImGui::EndChild(); }
            else if (g_tab == 9) {
                // ── Players panel ──────────────────────────────────────────────────────
                // Responsive columns are calculated from the visible pane width so
                // the player list never creates a horizontal scroll range.
                static constexpr float BTN_W = 74.f;
                static constexpr float BTN_GAP = 4.f;
                static constexpr float ROW_H = 32.f;
                static constexpr float HDR_H = 26.f;

                ImGui::BeginChild("##players_pane", { 0.f, content_h },
                    ImGuiChildFlags_None, ImGuiWindowFlags_None);

                ImDrawList* pl_dl = ImGui::GetWindowDrawList();
                ImVec2 pane_p = ImGui::GetCursorScreenPos();
                float  pane_w = ImGui::GetContentRegionAvail().x;
                const float action_width = BTN_W;
                const float COL_HP = (std::max)(112.f, (std::min)(190.f, pane_w * 0.29f));
                const float COL_DIST = (std::max)(COL_HP + 105.f,
                    pane_w - action_width - 92.f);
                const float action_start = pane_w - action_width - 6.f;

                // ── header bar ─────────────────────────────────────────────────────────
                pl_dl->AddRectFilled(pane_p, { pane_p.x + pane_w, pane_p.y + HDR_H },
                    IM_COL32(13, 13, 16, 255));
                pl_dl->AddLine({ pane_p.x, pane_p.y + HDR_H },
                    { pane_p.x + pane_w, pane_p.y + HDR_H }, U32(T::BORDER));

                // accent left stripe on header
                pl_dl->AddRectFilled(pane_p, { pane_p.x + 2.f, pane_p.y + HDR_H },
                    U32(T::ACCENT));

                auto hdr_text = [&](float x, const char* s) {
                    pl_dl->AddText({ pane_p.x + x, pane_p.y + 5.f },
                        AccA(200), s);
                    };
                hdr_text(12.f, "PLAYER");
                hdr_text(COL_HP, "HP");
                hdr_text(COL_DIST, "DIST");
                const float actions_label_w = ImGui::CalcTextSize("ACTIONS").x;
                pl_dl->AddText({ pane_p.x + action_start + (action_width - actions_label_w) * 0.5f,
                    pane_p.y + 5.f }, AccA(200), "ACTIONS");

                // column separator lines in header
                for (float cx : {COL_HP - 10.f, COL_DIST - 10.f}) {
                    pl_dl->AddLine({ pane_p.x + cx, pane_p.y + 4.f },
                        { pane_p.x + cx, pane_p.y + HDR_H - 4.f },
                        IM_COL32(46, 46, 54, 180));
                }

                ImGui::Dummy({ pane_w, HDR_H });

                // ── snapshot ───────────────────────────────────────────────────────────
                std::vector<cache::entity_t> snap;
                {
                    std::lock_guard<std::mutex> lk(cache::mtx);
                    snap = cache::cached_players;
                }

                math::vector3 local_pos{};
                bool has_local = false;
                {
                    std::lock_guard<std::mutex> lk(cache::mtx);
                    auto it = cache::cached_local_player.parts.find("HumanoidRootPart");
                    if (it != cache::cached_local_player.parts.end() && it->second.address) {
                        try {
                            auto prim = it->second.get_primitive();
                            if (prim.address) {
                                local_pos = memory->read<math::vector3>(
                                    prim.address + Offsets::Primitive::Position);
                                has_local = true;
                            }
                        }
                        catch (...) {}
                    }
                }

                // ── scrollable list ────────────────────────────────────────────────────
                // This ImGui version does not define NoHorizontalScrollbar.
                // Keep the child flags neutral; all row content is sized to the pane.
                ImGui::BeginChild("##pl_scroll", { 0.f, 0.f }, ImGuiChildFlags_None,
                    ImGuiWindowFlags_None);

                if (snap.empty()) {
                    float avail_w = ImGui::GetContentRegionAvail().x;
                    float avail_h = ImGui::GetContentRegionAvail().y;
                    const char* msg = "No players in range";
                    ImVec2 ts = ImGui::CalcTextSize(msg);
                    ImGui::SetCursorPos({ (avail_w - ts.x) * 0.5f, (avail_h - ts.y) * 0.5f });
                    ImGui::TextColored(T::DIM, "%s", msg);
                }

                int row = 0;
                for (auto& ent : snap) {
                    auto hrp_it = ent.parts.find("HumanoidRootPart");
                    if (hrp_it == ent.parts.end() || !hrp_it->second.address) { ++row; continue; }

                    ImGui::PushID(row);
                    ImDrawList* rdl = ImGui::GetWindowDrawList();
                    ImVec2 rp = ImGui::GetCursorScreenPos();
                    float  rw = ImGui::GetContentRegionAvail().x;

                    // row background — subtle hover highlight
                    bool row_hov = ImGui::IsMouseHoveringRect(rp, { rp.x + rw, rp.y + ROW_H });
                    ImU32 row_bg = row_hov
                        ? IM_COL32(36, 36, 44, 255)
                        : (row % 2 == 0 ? IM_COL32(18, 18, 22, 255) : IM_COL32(22, 22, 27, 255));
                    rdl->AddRectFilled(rp, { rp.x + rw, rp.y + ROW_H }, row_bg);

                    // left accent line on hover
                    if (row_hov)
                        rdl->AddRectFilled(rp, { rp.x + 2.f, rp.y + ROW_H }, U32(T::ACCENT));

                    // ── name ──────────────────────────────────────────────────────────
                    const std::string& dname = ent.display_name.empty() ? ent.name : ent.display_name;
                    // truncate at 22 chars to keep inside column
                    std::string disp = dname.size() > 22 ? dname.substr(0, 20) + ".." : dname;

                    // knocked = dim red, alive = normal text
                    ImU32 name_col = ent.knocked ? IM_COL32(180, 60, 60, 220) : U32(T::TXT);
                    rdl->AddText({ rp.x + 12.f, rp.y + 8.f }, name_col, disp.c_str());

                    // username underneath in dimmed small style (if different from display_name)
                    if (!ent.name.empty() && ent.name != ent.display_name) {
                        std::string uname = "@" + (ent.name.size() > 18 ? ent.name.substr(0, 16) + ".." : ent.name);
                        rdl->AddText(ImGui::GetFont(), ImGui::GetFontSize() * 0.80f,
                            { rp.x + 12.f, rp.y + 19.f }, U32(T::DIM), uname.c_str());
                    }

                    // ── health bar ─────────────────────────────────────────────────────
                    {
                        float frac = (ent.max_health > 0.f)
                            ? std::max(0.f, std::min(1.f, ent.health / ent.max_health))
                            : 1.f;
                        float bx = rp.x + COL_HP, by = rp.y + 10.f;
                        float bw2 = (std::max)(42.f, (std::min)(90.f, COL_DIST - COL_HP - 24.f));
                        float bh2 = 10.f;

                        rdl->AddRectFilled({ bx, by }, { bx + bw2, by + bh2 },
                            IM_COL32(20, 20, 24, 255), 3.f);
                        ImU32 hp_col = frac > 0.6f ? IM_COL32(55, 175, 75, 255)
                            : frac > 0.3f ? IM_COL32(210, 165, 30, 255)
                            : IM_COL32(200, 60, 60, 255);
                        if (frac > 0.f)
                            rdl->AddRectFilled({ bx, by }, { bx + bw2 * frac, by + bh2 }, hp_col, 3.f);
                        rdl->AddRect({ bx, by }, { bx + bw2, by + bh2 }, U32(T::BORDER), 3.f);

                        char hp_str[16];
                        snprintf(hp_str, sizeof(hp_str), "%.0f", ent.health);
                        float tw_hp = ImGui::CalcTextSize(hp_str).x;
                        rdl->AddText({ bx + (bw2 - tw_hp) * 0.5f, by - 1.f },
                            IM_COL32(215, 215, 224, 200), hp_str);
                    }

                    // ── distance ──────────────────────────────────────────────────────
                    if (has_local) {
                        try {
                            auto prim2 = hrp_it->second.get_primitive();
                            if (prim2.address) {
                                auto tpos = memory->read<math::vector3>(
                                    prim2.address + Offsets::Primitive::Position);
                                float ddx = tpos.x - local_pos.x,
                                    ddy = tpos.y - local_pos.y,
                                    ddz = tpos.z - local_pos.z;
                                float dist = std::sqrtf(ddx * ddx + ddy * ddy + ddz * ddz);
                                char dist_str[20];
                                snprintf(dist_str, sizeof(dist_str), "%.0f stds", dist);
                                rdl->AddText({ rp.x + COL_DIST, rp.y + 8.f },
                                    U32(T::DIM), dist_str);
                            }
                        }
                        catch (...) {}
                    }

                    // ── action button: TELEPORT ─────────────
                    const float btns_total = BTN_W;
                    float btn_x = rp.x + rw - btns_total - 6.f;
                    float btn_y = rp.y + (ROW_H - 20.f) * 0.5f;

                    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.f);
                    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.f, 0.f));

                    // ── TELEPORT ──
                    ImGui::SetCursorScreenPos({ btn_x, btn_y });
                    ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(26, 26, 32, 255));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, AccA(50));
                    ImGui::PushStyleColor(ImGuiCol_ButtonActive, AccA(120));
                    ImGui::PushStyleColor(ImGuiCol_Text, AccA(230));
                    if (ImGui::Button("TELEPORT##tp", { BTN_W, 20.f })) {
                        try {
                            auto tgt_prim = hrp_it->second.get_primitive();
                            if (tgt_prim.address) {
                                auto tgt_pos = memory->read<math::vector3>(
                                    tgt_prim.address + Offsets::Primitive::Position);
                                tgt_pos.x += 3.f;
                                std::lock_guard<std::mutex> lk2(cache::mtx);
                                auto lit = cache::cached_local_player.parts.find("HumanoidRootPart");
                                if (lit != cache::cached_local_player.parts.end()
                                    && lit->second.address) {
                                    auto loc_prim = lit->second.get_primitive();
                                    if (loc_prim.address) {
                                        math::vector3 zero{};
                                        memory->write<math::vector3>(
                                            loc_prim.address + Offsets::Primitive::Position, tgt_pos);
                                        memory->write<math::vector3>(
                                            loc_prim.address + Offsets::Primitive::AssemblyLinearVelocity, zero);
                                    }
                                }
                            }
                        }
                        catch (...) {}
                    }
                    ImGui::PopStyleColor(4);

                    ImGui::PopStyleVar(2);

                    // bottom divider
                    rdl->AddLine({ rp.x, rp.y + ROW_H },
                        { rp.x + rw, rp.y + ROW_H }, IM_COL32(30, 30, 36, 255));

                    // advance cursor past the full row height
                    ImGui::SetCursorScreenPos({ rp.x, rp.y + ROW_H });
                    // Keep the row's layout width equal to the visible viewport.
                    ImGui::Dummy({ rw, 0.f });

                    ImGui::PopID();
                    ++row;
                }

        
        ImGui::EndChild(); // ##pl_scroll
            ImGui::EndChild(); // ##players_pane
            ImGui::EndChild(); // ##main_content
        }
        else {
            switch (g_tab) {
            case 1: TabCombat(); break; case 2: TabTrigger(); break;
            case 3: TabSilent(); break; case 4: TabVisuals(); break; case 5: TabWorld(); break;
            case 6: TabRage(); break; case 7: TabMisc(); break; case 8: PanelSettings(); break;
            }
            ImGui::EndChild(); // ##main_content
        }

        // Spotify album-art island — floats to the right of the main menu window.
        // Gated by the "Show Music Player" toggle so OFF hides it completely.
        void DrawSpotifyIsland();
        if (spotify::enabled)
            DrawSpotifyIsland();

        // ── custom cursor (loverboy-style filled arrow) ───────────────────────
        {
            ImVec2 wp = ImGui::GetWindowPos();
            ImVec2 ws = ImGui::GetWindowSize();
            ImVec2 mp = ImGui::GetIO().MousePos;
            bool over_menu = (mp.x >= wp.x && mp.x <= wp.x + ws.x &&
                mp.y >= wp.y && mp.y <= wp.y + ws.y);
            if (over_menu) {
                ImGui::SetMouseCursor(ImGuiMouseCursor_None); // hide system cursor
                ImDrawList* fg = ImGui::GetForegroundDrawList();
                // filled arrow — 7 points, classic pointer shape
                const float s = 1.0f; // scale
                ImVec2 pts[] = {
                    { mp.x,             mp.y },              // tip
                    { mp.x,             mp.y + 17.f * s },   // left edge down
                    { mp.x + 4.f * s,   mp.y + 13.f * s },   // notch
                    { mp.x + 7.f * s,   mp.y + 19.f * s },   // tail right
                    { mp.x + 10.f * s,  mp.y + 18.f * s },   // tail tip
                    { mp.x + 6.5f * s,  mp.y + 12.f * s },   // notch right
                    { mp.x + 11.f * s,  mp.y + 12.f * s },   // wing
                };
                fg->AddConvexPolyFilled(pts, 7, U32(T::ACCENT));
                // outline
                fg->AddPolyline(pts, 7, IM_COL32(0, 0, 0, 200), ImDrawFlags_Closed, 1.2f);
            }
        }

        ImGui::End();

    }

} // namespace ui
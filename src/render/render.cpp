#define IMGUI_DEFINE_MATH_OPERATORS
#include <render/render.h>

#include <dwmapi.h>
#include <windowsx.h>
#include <cstdio>
#include <chrono>
#include <thread>
#include <vector>
#include <unordered_map>
#include <algorithm>
#include <cmath>
#include <cfloat>

#include <settings.h>
#include <features/spotify/spotify.h>
#include <features/lighting/lightning/lightning.h>
#include <features/esp/esp.h>
#include <features/rage/desync/desync.h>
#include <features/silentaim/silentaim.h>
#include <features/triggerbot/triggerbot.h>
#include <cache/cache.h>
#include <cache/custom_entities/custom_entities.h>
#include <cache/bodyparts/bodyparts.h>
#include <features/esp/parser/meshparser.h>
#include <features/explorer/explorer.h>
#include <memory/memory.h>
#include <game/game.h>
#include <Offsets/Offsets.hpp>
#include <features/config/config.h>
#include <features/skinchanger/skinchanger.h>
#include <ui/IconFont.h>
#include <ui/ui.hpp>
#include <cstring>
#include <cstdlib>

// forward-declare ui helpers so render.cpp can switch pages/tabs without touching statics directly
namespace ui { void set_nav(int n); void set_tab(int t); int get_tab(); }

// ── Topbar state (file-scope, declared early so begin_render INSERT toggle can see them) ──
static bool  g_topbar_players_open = false;
static bool  g_topbar_dex_open = false;
static bool  g_topbar_settings_open = false;
static bool  g_topbar_config_open = false;
static float g_ui_alpha = 0.95f;
static int   g_last_tab = 0;
static char  g_cfg_name_buf[64] = {};
static bool  g_dex_enabled = false;

namespace render_config_state
{
	bool get_dex_enabled() { return g_dex_enabled; }
	void set_dex_enabled(bool enabled) { g_dex_enabled = enabled; }
}

namespace helper
{
	void draw_text_outlined(ImDrawList* draw, ImFont* font, float font_size, ImVec2 pos, ImU32 col, const char* text_begin, const char* text_end = nullptr);
	void box(ImVec2& c1, ImVec2& c2, ImU32 color);
	void corner_box(ImDrawList* draw, ImVec2 min, ImVec2 max, ImU32 col, float thickness = 1.f);
}
#include "../../ext/font/tahoma.h"
#include "../../ext/font/sp7.h"
#include "../../ext/font/arial.h"
#include "../../ext/font/config/font_config.h"
#include "../../ext/imgui/imgui.h"
#include "../../ext/imgui/imgui_internal.h"
#include "../../ext/imgui/misc/imgui_freetype.h"
#include "textures/texture.h"
#include <features/aimbot/aimbot.h>
#include "../../ext/dicons/warn.h"
#include "3d/main_api.hpp"
#include "3d/parsers/obj_parser.hpp"
#include "3d/texture/texture_cache.hpp"
#include <features/avatarmanager/avatarmanager.h>
#include <wallcheck/wallcheck.h>
#include <features/radar/radar.h>
#include <features/rage/hittracers/hittracers.h>
#include <gamesupport/gamesupport.h>
#include <gamesupport/LumberTycoon2/lt2.h>
#include "login.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace
{
	void log_stall(const char* stage, double ms)
	{
		if (ms < 200.0)
			return;

		char path[MAX_PATH]{};
		if (!GetModuleFileNameA(nullptr, path, MAX_PATH))
			return;

		char* slash = strrchr(path, '\\');
		if (!slash)
			return;

		strcpy_s(slash + 1, MAX_PATH - static_cast<size_t>((slash + 1) - path), "stall.log");

		FILE* file = nullptr;
		if (fopen_s(&file, path, "a") != 0 || file == nullptr)
			return;

		SYSTEMTIME time{};
		GetLocalTime(&time);
		fprintf(file, "%02u:%02u:%02u.%03u  %-20s %9.1f ms\n",
			time.wHour, time.wMinute, time.wSecond, time.wMilliseconds, stage, ms);
		fclose(file);
	}

	double ms_since(const std::chrono::steady_clock::time_point& start)
	{
		return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
	}
}

// ── Spotify pill click-through hit-test state ────────────────────────────────
// Updated every frame by spotify_glue_update_hittest(); read by wnd_proc.
static RECT s_spotify_rect = {};
static bool s_spotify_visible = false;

// ── Topbar hit-test — updated every frame by draw_topbar(), read by wnd_proc ─
static RECT s_topbar_rect = {};
static bool s_topbar_visible = true; // topbar always draws

// ── Overlay input routing ───────────────────────────────────────────────────
// Tracks whether overlay currently accepts input.  Only flips WS_EX_TRANSPARENT
// on actual state change, and calls SetWindowPos(SWP_FRAMECHANGED) so DWM
// recomposites cleanly without flicker.
static bool s_overlay_interactive = false; // starts transparent (click-through)

static void overlay_set_interactive(HWND hwnd, bool want_input)
{
	if (want_input == s_overlay_interactive) return; // no change
	s_overlay_interactive = want_input;
	LONG ex = GetWindowLong(hwnd, GWL_EXSTYLE);
	if (want_input)
		ex &= ~WS_EX_TRANSPARENT;
	else
		ex |= WS_EX_TRANSPARENT;
	SetWindowLong(hwnd, GWL_EXSTYLE, ex);
	// SWP_FRAMECHANGED tells DWM to recomposite without destroying the window
	SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
		SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
}

LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
	if (ImGui_ImplWin32_WndProcHandler(hwnd, msg, wParam, lParam))
	{
		return true;
	}

	switch (msg)
	{
	case WM_SYSCOMMAND:
		if ((wParam & 0xfff0) == SC_KEYMENU)
		{
			return 0;
		}
		break;

	case WM_SYSKEYDOWN:
		if (wParam == VK_F4) {
			DestroyWindow(hwnd);
			return 0;
		}
		break;

	case WM_DESTROY:
		PostQuitMessage(0);
		break;
	case WM_CLOSE:
		return 0;

	case WM_NCHITTEST:
	{
		// WS_EX_TRANSPARENT removed → this fires. Route input to overlay or game.
		// Login panel needs full window input before auth.
		if (!login::authenticated())
			return HTCLIENT;
		// Main UI or any panel open → whole window interactive.
		if (render && render->running)
			return HTCLIENT;
		if (g_topbar_players_open || g_topbar_dex_open ||
			g_topbar_settings_open || g_topbar_config_open)
			return HTCLIENT;

		if (s_spotify_visible)
		{
			POINT pt = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
			if (PtInRect(&s_spotify_rect, pt))
				return HTCLIENT;
		}
		return HTTRANSPARENT;
	}
	}

	return DefWindowProcA(hwnd, msg, wParam, lParam);
}

render_t::render_t()
{
	detail = std::make_unique<detail_t>();
}

render_t::~render_t()
{
	destroy_imgui();
	destroy_window();
	destroy_device();
}

bool render_t::create_window()
{
	detail->window_class.cbSize = sizeof(detail->window_class);
	detail->window_class.style = CS_CLASSDC;
	detail->window_class.lpszClassName = "T4";
	detail->window_class.hInstance = GetModuleHandleA(0);
	detail->window_class.lpfnWndProc = wnd_proc;

	RegisterClassExA(&detail->window_class);

	detail->window = CreateWindowExA(
		WS_EX_TOPMOST | WS_EX_TRANSPARENT | WS_EX_LAYERED | WS_EX_TOOLWINDOW,
		detail->window_class.lpszClassName,
		"T4",
		WS_POPUP,
		0,
		0,
		GetSystemMetrics(SM_CXSCREEN),
		GetSystemMetrics(SM_CYSCREEN),
		0,
		0,
		detail->window_class.hInstance,
		0
	);

	if (!detail->window)
	{
		return false;
	}

	// LWA_ALPHA=255 = layered window fully opaque at shell level.
	// DWM then composites per-pixel from the D3D render target's alpha channel.
	// This is required — WS_EX_LAYERED without this call renders nothing.
	SetLayeredWindowAttributes(detail->window, 0, 255, LWA_ALPHA);

	// Extend glass frame across entire window so DWM uses per-pixel alpha
	// from the render target: alpha=0 pixels → see-through, panels at 0.88 → semi-transparent.
	MARGINS margins{ -1, -1, -1, -1 };
	DwmExtendFrameIntoClientArea(detail->window, &margins);

	ShowWindow(detail->window, SW_SHOW);
	UpdateWindow(detail->window);

	return true;
}

bool render_t::create_device()
{
	DXGI_SWAP_CHAIN_DESC swap_chain_desc{};

	swap_chain_desc.BufferCount = 1;

	swap_chain_desc.BufferDesc.Width = 0;
	swap_chain_desc.BufferDesc.Height = 0;
	swap_chain_desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;

	swap_chain_desc.OutputWindow = detail->window;

	swap_chain_desc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
	swap_chain_desc.Windowed = 1;

	swap_chain_desc.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;

	swap_chain_desc.SampleDesc.Count = 1; // MSAA disabled — required for DWM alpha compositing
	swap_chain_desc.SampleDesc.Quality = 0;

	swap_chain_desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;

	D3D_FEATURE_LEVEL feature_level;
	D3D_FEATURE_LEVEL feature_level_list[2] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0 };

	HRESULT result = D3D11CreateDeviceAndSwapChain(
		nullptr,
		D3D_DRIVER_TYPE_HARDWARE,
		nullptr,
		0,
		feature_level_list,
		2,
		D3D11_SDK_VERSION,
		&swap_chain_desc,
		&detail->swap_chain,
		&detail->device,
		&feature_level,
		&detail->device_context
	);

	if (result == DXGI_ERROR_UNSUPPORTED)
	{
		result = D3D11CreateDeviceAndSwapChain(
			nullptr,
			D3D_DRIVER_TYPE_WARP,
			nullptr,
			0,
			feature_level_list,
			2,
			D3D11_SDK_VERSION,
			&swap_chain_desc,
			&detail->swap_chain,
			&detail->device,
			&feature_level,
			&detail->device_context
		);
	}

	if (result != S_OK)
	{
		MessageBoxA(nullptr, "This software can not run on your computer.", "Critical Problem", MB_ICONERROR | MB_OK);
	}

	ID3D11Texture2D* back_buffer{ nullptr };
	detail->swap_chain->GetBuffer(0, IID_PPV_ARGS(&back_buffer));

	if (back_buffer)
	{
		detail->device->CreateRenderTargetView(back_buffer, nullptr, &detail->render_target_view);
		back_buffer->Release();

		login::init(detail->device);

		return true;
	}

	return false;
}

bool imgui_initialized = false;

bool render_t::create_imgui()
{
	using namespace ImGui;
	CreateContext();

	float main_scale = 1.0f;

	ImGuiStyle& style = ImGui::GetStyle();
	ImGuiIO& io = ImGui::GetIO(); (void)io;
	io.IniFilename = nullptr;

	ImGui::StyleColorsDark();

	style.WindowRounding = 0;
	style.ChildRounding = 0;
	style.FrameRounding = 0;
	style.ScrollbarRounding = 0;
	style.GrabRounding = 0;
	style.PopupRounding = 0;
	style.TabRounding = 0;

	style.WindowBorderSize = 1;
	style.FrameBorderSize = 1;
	style.PopupBorderSize = 1;

	style.WindowPadding = ImVec2(8, 8);
	style.FramePadding = ImVec2(2, 2);
	style.ItemSpacing = ImVec2(8, 6);
	style.ItemInnerSpacing = ImVec2(3, 3);
	style.CellPadding = ImVec2(2, 1);

	style.WindowMinSize = ImVec2(0, 0);
	style.GrabMinSize = 10;
	style.ScrollbarSize = 1;

	style.Colors[ImGuiCol_WindowBg] = ImVec4(16 / 255.f, 16 / 255.f, 16 / 255.f, 0.88f);  // semi-transparent panels
	style.Colors[ImGuiCol_ChildBg] = ImVec4(17 / 255.f, 17 / 255.f, 17 / 255.f, 0.88f);
	style.Colors[ImGuiCol_PopupBg] = ImVec4(16 / 255.f, 16 / 255.f, 16 / 255.f, 0.88f);
	style.Colors[ImGuiCol_MenuBarBg] = ImColor(20, 20, 20);

	style.Colors[ImGuiCol_SliderGrab] = ImColor(118, 125, 216);
	style.Colors[ImGuiCol_SliderGrabActive] = style.Colors[ImGuiCol_SliderGrab];
	style.Colors[ImGuiCol_SliderGrabActive].w = 0.5f;
	style.Colors[ImGuiCol_TextSelectedBg] = style.Colors[ImGuiCol_SliderGrabActive];

	style.Colors[ImGuiCol_ScrollbarBg] = ImVec4();
	style.Colors[ImGuiCol_ScrollbarGrab] = style.Colors[ImGuiCol_SliderGrabActive];
	style.Colors[ImGuiCol_ScrollbarGrabHovered] = style.Colors[ImGuiCol_ScrollbarGrab];
	style.Colors[ImGuiCol_ScrollbarGrabActive] = style.Colors[ImGuiCol_ScrollbarGrab];

	style.Colors[ImGuiCol_Border] = ImColor(82, 82, 82, 150);
	style.Colors[ImGuiCol_BorderShadow] = ImColor(0, 0, 0);
	style.Colors[ImGuiCol_Separator] = ImColor(58, 58, 58);

	style.Colors[ImGuiCol_Text] = ImColor(255, 255, 255);
	style.Colors[ImGuiCol_TextDisabled] = ImColor(146, 146, 146);

	style.Colors[ImGuiCol_FrameBg] = ImColor(13, 13, 13);
	style.Colors[ImGuiCol_FrameBgHovered] = ImColor(16, 16, 16);
	style.Colors[ImGuiCol_FrameBgActive] = ImColor(11, 11, 11);

	style.Colors[ImGuiCol_Button] = ImColor(23, 23, 23);
	style.Colors[ImGuiCol_ButtonHovered] = ImColor(27, 27, 27);
	style.Colors[ImGuiCol_ButtonActive] = ImColor(20, 20, 20);

	style.ScaleAllSizes(main_scale);
	style.FontScaleDpi = main_scale;

	io.Fonts->AddFontDefault();

	float dpi_scale = main_scale > 0.0f ? main_scale : 1.0f;

	ImFontConfig font_cfg_tahoma;
	font_cfg_tahoma.FontLoaderFlags = ImGuiFreeTypeLoaderFlags_MonoHinting | ImGuiFreeTypeLoaderFlags_Monochrome;
	font_cfg_tahoma.PixelSnapH = true;
	font_cfg_tahoma.OversampleH = 2;
	font_cfg_tahoma.OversampleV = 1;
	font_cfg_tahoma.RasterizerMultiply = 1.05f;
	font_cfg_tahoma.GlyphOffset = ImVec2(0, 1);
	esp_font_tahoma = io.Fonts->AddFontFromMemoryTTF(const_cast<void*>(static_cast<const void*>(rawData)), sizeof(rawData), font_config::tahoma::font_size / dpi_scale, &font_cfg_tahoma, nullptr);

	ImFontConfig font_cfg_sp7;
	font_cfg_sp7.FontLoaderFlags = ImGuiFreeTypeLoaderFlags_ForceAutoHint;
	font_cfg_sp7.GlyphOffset = ImVec2(0, 1);
	esp_font_sp7 = io.Fonts->AddFontFromMemoryTTF(const_cast<void*>(static_cast<const void*>(font_sp7)), font_sp7_size, font_config::sp7::font_size / dpi_scale, &font_cfg_sp7, nullptr);

	ImFontConfig font_cfg_arial;
	font_cfg_arial.FontLoaderFlags = ImGuiFreeTypeLoaderFlags_ForceAutoHint;
	font_cfg_arial.GlyphOffset = ImVec2(0, 1);
	esp_font_arial = io.Fonts->AddFontFromMemoryTTF(const_cast<void*>(static_cast<const void*>(font_arial)), font_arial_size, font_config::arial::font_size / dpi_scale, &font_cfg_arial, nullptr);

	// ── FontAwesome icon font ──────────────────────────────────────
	{
		static const ImWchar fa_ranges[] = { 0xf000, 0xf8ff, 0 };
		ImFontConfig font_cfg_fa;
		font_cfg_fa.FontLoaderFlags = 0;
		font_cfg_fa.GlyphOffset = ImVec2(0, 1);
		icon_font_fa = io.Fonts->AddFontFromMemoryTTF(
			const_cast<void*>(static_cast<const void*>(Resources::FontAwesome.data)),
			static_cast<int>(Resources::FontAwesome.size),
			16.0f / dpi_scale,
			&font_cfg_fa,
			fa_ranges);
	}

	if (settings::visuals::esp_font == 0)
		esp_font = esp_font_tahoma;
	else if (settings::visuals::esp_font == 1)
		esp_font = esp_font_sp7;
	else
		esp_font = esp_font_arial;

	if (!ImGui_ImplWin32_Init(detail->window))
	{
		return false;
	}

	if (!detail->device || !detail->device_context)
	{
		return false;
	}

	if (!ImGui_ImplDX11_Init(detail->device, detail->device_context))
	{
		return false;
	}

	imgui_initialized = true;

	if (detail->device && detail->device_context)
	{
		g_avatar_manager = std::make_unique<AvatarManager>(detail->device, detail->device_context);
		spotify::init(detail->device, detail->device_context);
	}

	return true;
}

void render_t::destroy_device()
{
	if (detail->render_target_view) detail->render_target_view->Release();
	if (detail->swap_chain) detail->swap_chain->Release();
	if (detail->device_context) detail->device_context->Release();
	if (detail->device) detail->device->Release();
}

void render_t::destroy_window()
{
	DestroyWindow(detail->window);
	UnregisterClassA(detail->window_class.lpszClassName, detail->window_class.hInstance);
}

void render_t::destroy_imgui()
{
	if (!imgui_initialized) return;
	spotify::shutdown();
	ImGui_ImplDX11_Shutdown();
	ImGui_ImplWin32_Shutdown();
	ImGui::DestroyContext();
	imgui_initialized = false;
}

void render_t::start_render()
{
	MSG msg;
	while (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE))
	{
		TranslateMessage(&msg);
		DispatchMessage(&msg);
	}

	if (settings::menu::streamproof)
	{
		SetWindowDisplayAffinity(detail->window, WDA_EXCLUDEFROMCAPTURE);
	}
	else
	{
		SetWindowDisplayAffinity(detail->window, WDA_NONE);
	}

	ImGui_ImplDX11_NewFrame();
	ImGui_ImplWin32_NewFrame();
	ImGui::NewFrame();

	// Spotify: update WinRT state every frame (always runs, even when menu is open)
	spotify::tick();
	features::skinchanger::tick();

	esp_font = (settings::visuals::esp_font == 0) ? esp_font_tahoma : esp_font_sp7;

	// F7 — panic kill: runs every frame, no login or menu state required
	if (GetAsyncKeyState(settings::menu::panic_key) & 0x8000)
		ExitProcess(0);

	if (GetAsyncKeyState(settings::menu::menu_keybind) & 1)
	{
		if (login::authenticated()) {
			running = !running;
			ui::g_menu_visible = running;
			bool need = running || g_topbar_players_open || g_topbar_dex_open
				|| g_topbar_settings_open || g_topbar_config_open;
			overlay_set_interactive(detail->window, need);
		}
	}
}

void render_t::end_render()
{
	ImGui::Render();

	float clear_color[4]{ 0.f, 0.f, 0.f, 0.f }; // alpha=0 → DWM composites window as see-through
	detail->device_context->OMSetRenderTargets(1, &detail->render_target_view, nullptr);
	detail->device_context->ClearRenderTargetView(detail->render_target_view, clear_color);

	ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

	// Update click-through hittest rect so the pill captures mouse when visible
	if (!running && spotify::enabled)
	{
		ImGuiWindow* pill = ImGui::FindWindowByName("##spotify_widget");
		if (pill)
		{
			s_spotify_rect = {
				static_cast<LONG>(pill->Pos.x),
				static_cast<LONG>(pill->Pos.y),
				static_cast<LONG>(pill->Pos.x + pill->Size.x),
				static_cast<LONG>(pill->Pos.y + pill->Size.y)
			};
			s_spotify_visible = true;
		}
		else { s_spotify_visible = false; }
	}
	else { s_spotify_visible = false; }

	detail->swap_chain->Present(settings::menu::vsync ? 1 : 0, 0);
}

void render_t::render_menu()
{
	if (!login::authenticated()) return;
	ui::render();
}

static void draw_fov_circle(float fov_radius, float circle_colour[4], float outline_colour[4], bool attach_to_target = false)
{
	if (game::visengine.address == 0)
	{
		return;
	}

	ImDrawList* draw = ImGui::GetBackgroundDrawList();
	ImVec2 target_center{};
	float current_radius = fov_radius;

	if (attach_to_target && settings::silentaim::enabled && silentaim::state.data_ready && silentaim::state.target.instance.address != 0)
	{
		const math::matrix4 view = game::visengine.get_viewmatrix();
		const math::vector2 dims = game::visengine.get_dimensions();

		math::vector2 target_screen_pos;
		if (game::visengine.world_to_screen(silentaim::state.target_world_pos, target_screen_pos, dims, view))
		{
			target_center = ImVec2(target_screen_pos.x, target_screen_pos.y);
		}
		else
		{
			POINT cursor{};
			if (!GetCursorPos(&cursor))
				return;
			target_center = ImVec2(static_cast<float>(cursor.x), static_cast<float>(cursor.y));
		}
	}
	else if (settings::aimbot::enabled && settings::aimbot::mode == 1)
	{
		// Camera aim uses the screen center as its FOV origin.
		const math::vector2 dims = game::visengine.get_dimensions();
		target_center = ImVec2(dims.x * 0.5f, dims.y * 0.5f);
	}
	else
	{
		POINT cursor{};
		if (!GetCursorPos(&cursor))
		{
			return;
		}
		target_center = ImVec2(static_cast<float>(cursor.x), static_cast<float>(cursor.y));
	}

	ImVec2 center = target_center;
	current_radius = fov_radius;

	ImU32 outline_col = IM_COL32(
		static_cast<int>(outline_colour[0] * 255.f),
		static_cast<int>(outline_colour[1] * 255.f),
		static_cast<int>(outline_colour[2] * 255.f),
		static_cast<int>(outline_colour[3] * 255.f)
	);

	ImU32 circle_col = IM_COL32(
		static_cast<int>(circle_colour[0] * 255.f),
		static_cast<int>(circle_colour[1] * 255.f),
		static_cast<int>(circle_colour[2] * 255.f),
		static_cast<int>(circle_colour[3] * 255.f)
	);

	draw->AddCircle(center, current_radius, outline_col, 0, 3.f);
	draw->AddCircle(center, current_radius, circle_col, 0, 1.f);
}

static void draw_custom_cursor()
{
	if (!settings::silentaim::enabled || !silentaim::state.aim_indicator.address)
	{
		return;
	}

	bool is_visible = false;
	is_visible = memory->read<bool>(silentaim::state.aim_indicator.address + Offsets::GuiObject::Visible);

	if (!is_visible)
	{
		return;
	}

	POINT pt;
	if (!GetCursorPos(&pt))
	{
		return;
	}

	bool right_click_held = GetAsyncKeyState(VK_RBUTTON);
	float gap = right_click_held ? 4.0f : 10.0f;

	ImDrawList* draw = ImGui::GetBackgroundDrawList();
	ImU32 col = IM_COL32(255, 255, 255, 255);

	float dot_size = 4.0f;
	float line_width = 2.0f;
	float line_length = 10.0f;

	ImVec2 center = { (float)pt.x, (float)pt.y };

	ImVec2 dot_min(center.x - dot_size * 0.5f, center.y - dot_size * 0.5f);
	ImVec2 dot_max(center.x + dot_size * 0.5f, center.y + dot_size * 0.5f);
	draw->AddRectFilled(dot_min, dot_max, col, 0.0f);

	ImVec2 top_min(center.x - line_width * 0.5f, center.y - gap - line_length);
	ImVec2 top_max(center.x + line_width * 0.5f, center.y - gap);
	draw->AddRectFilled(top_min, top_max, col, 0.0f);

	ImVec2 bottom_min(center.x - line_width * 0.5f, center.y + gap);
	ImVec2 bottom_max(center.x + line_width * 0.5f, center.y + gap + line_length);
	draw->AddRectFilled(bottom_min, bottom_max, col, 0.0f);

	ImVec2 left_min(center.x - gap - line_length, center.y - line_width * 0.5f);
	ImVec2 left_max(center.x - gap, center.y + line_width * 0.5f);
	draw->AddRectFilled(left_min, left_max, col, 0.0f);

	ImVec2 right_min(center.x + gap, center.y - line_width * 0.5f);
	ImVec2 right_max(center.x + gap + line_length, center.y + line_width * 0.5f);
	draw->AddRectFilled(right_min, right_max, col, 0.0f);
}

static void draw_silent_aim_target_dot()
{
	if (!settings::silentaim::draw_target_dot || !settings::silentaim::enabled)
		return;

	if (!silentaim::state.data_ready || !silentaim::state.target.instance.address)
		return;

	if (!game::visengine.address)
		return;

	const math::matrix4 view = game::visengine.get_viewmatrix();
	const math::vector2 dims = game::visengine.get_dimensions();

	math::vector2 screen_pos;
	if (!game::visengine.world_to_screen(silentaim::state.target_world_pos, screen_pos, dims, view))
		return;

	if (screen_pos.x < 0.0f || screen_pos.y < 0.0f || screen_pos.x > dims.x || screen_pos.y > dims.y)
		return;

	ImDrawList* draw = ImGui::GetBackgroundDrawList();
	ImU32 dot_color = IM_COL32(
		static_cast<int>(settings::silentaim::target_dot_color[0] * 255.f),
		static_cast<int>(settings::silentaim::target_dot_color[1] * 255.f),
		static_cast<int>(settings::silentaim::target_dot_color[2] * 255.f),
		static_cast<int>(settings::silentaim::target_dot_color[3] * 255.f)
	);

	ImVec2 center(screen_pos.x, screen_pos.y);
	float dot_size = settings::silentaim::target_dot_size;

	draw->AddCircleFilled(center, dot_size, dot_color, 0);
}

static void draw_silent_aim_snap_line()
{
	if (!settings::silentaim::draw_snap_line || !settings::silentaim::enabled)
		return;

	if (!silentaim::state.data_ready || !silentaim::state.target.instance.address)
		return;

	if (!game::visengine.address)
		return;

	POINT cursor{};
	if (!GetCursorPos(&cursor))
		return;

	const math::matrix4 view = game::visengine.get_viewmatrix();
	const math::vector2 dims = game::visengine.get_dimensions();

	math::vector3 head_world_pos;
	if (!bodyparts::get_part_position(silentaim::state.target, "Head", head_world_pos))
		return;

	math::vector2 head_screen_pos;
	if (!game::visengine.world_to_screen(head_world_pos, head_screen_pos, dims, view))
		return;

	if (head_screen_pos.x < 0.0f || head_screen_pos.y < 0.0f || head_screen_pos.x > 10000.0f || head_screen_pos.y > 10000.0f)
		return;

	ImDrawList* draw = ImGui::GetBackgroundDrawList();
	ImVec2 cursor_pos(static_cast<float>(cursor.x), static_cast<float>(cursor.y));
	ImVec2 head_pos(head_screen_pos.x, head_screen_pos.y);

	float dx = head_pos.x - cursor_pos.x;
	float dy = head_pos.y - cursor_pos.y;
	float distance = sqrtf(dx * dx + dy * dy);

	if (distance > 0.0f)
	{
		const float dot_spacing = 15.0f;
		const float dot_radius = 3.0f;
		const int num_dots = static_cast<int>(distance / dot_spacing) + 1;

		ImDrawListFlags old_flags = draw->Flags;
		draw->Flags |= ImDrawListFlags_AntiAliasedFill | ImDrawListFlags_AntiAliasedLines;

		for (int i = 0; i <= num_dots; i++)
		{
			float t = static_cast<float>(i) / static_cast<float>(num_dots);
			ImVec2 dot_pos(
				cursor_pos.x + dx * t,
				cursor_pos.y + dy * t
			);

			ImU32 outer_glow_1 = IM_COL32(
				static_cast<int>(settings::silentaim::snap_line_color[0] * 255.f),
				static_cast<int>(settings::silentaim::snap_line_color[1] * 255.f),
				static_cast<int>(settings::silentaim::snap_line_color[2] * 255.f),
				static_cast<int>(settings::silentaim::snap_line_color[3] * 255.f * 0.08f)
			);

			ImU32 outer_glow_2 = IM_COL32(
				static_cast<int>(settings::silentaim::snap_line_color[0] * 255.f),
				static_cast<int>(settings::silentaim::snap_line_color[1] * 255.f),
				static_cast<int>(settings::silentaim::snap_line_color[2] * 255.f),
				static_cast<int>(settings::silentaim::snap_line_color[3] * 255.f * 0.15f)
			);

			ImU32 mid_glow = IM_COL32(
				static_cast<int>(settings::silentaim::snap_line_color[0] * 255.f),
				static_cast<int>(settings::silentaim::snap_line_color[1] * 255.f),
				static_cast<int>(settings::silentaim::snap_line_color[2] * 255.f),
				static_cast<int>(settings::silentaim::snap_line_color[3] * 255.f * 0.3f)
			);

			ImU32 inner_glow = IM_COL32(
				static_cast<int>(settings::silentaim::snap_line_color[0] * 255.f),
				static_cast<int>(settings::silentaim::snap_line_color[1] * 255.f),
				static_cast<int>(settings::silentaim::snap_line_color[2] * 255.f),
				static_cast<int>(settings::silentaim::snap_line_color[3] * 255.f * 0.5f)
			);

			ImU32 core_color = IM_COL32(
				static_cast<int>(settings::silentaim::snap_line_color[0] * 255.f),
				static_cast<int>(settings::silentaim::snap_line_color[1] * 255.f),
				static_cast<int>(settings::silentaim::snap_line_color[2] * 255.f),
				static_cast<int>(settings::silentaim::snap_line_color[3] * 255.f * 0.8f)
			);

			draw->AddCircleFilled(dot_pos, dot_radius + 7.0f, outer_glow_1, 0);
			draw->AddCircleFilled(dot_pos, dot_radius + 5.0f, outer_glow_2, 0);
			draw->AddCircleFilled(dot_pos, dot_radius + 3.0f, mid_glow, 0);
			draw->AddCircleFilled(dot_pos, dot_radius + 1.5f, inner_glow, 0);
			draw->AddCircleFilled(dot_pos, dot_radius, core_color, 0);
		}

		draw->Flags = old_flags;
	}
}

static ID3D11ShaderResourceView* g_warn_icon_texture = nullptr;
static bool g_warn_icon_loaded = false;
std::unique_ptr<AvatarManager> g_avatar_manager = nullptr;

// (topbar state declared near top of file — see line ~40)

// ── LuaVM icon texture (PNG bytes, white-on-transparent, 32x32 RGBA) ─────────
// Generated: </> code glyph, 48→32px LANCZOS downsample, 888 bytes
static const unsigned char kIconLuaVmPng[] = {
	0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x48, 0x44, 0x52,
	0x00, 0x00, 0x00, 0x20, 0x00, 0x00, 0x00, 0x20, 0x08, 0x06, 0x00, 0x00, 0x00, 0x73, 0x7a, 0x7a,
	0xf4, 0x00, 0x00, 0x03, 0x3f, 0x49, 0x44, 0x41, 0x54, 0x78, 0xda, 0xbd, 0x97, 0xdf, 0x4a, 0x54,
	0x51, 0x14, 0xc6, 0xd7, 0x3e, 0xe3, 0x8c, 0x90, 0x99, 0xd1, 0x9f, 0x0b, 0xe9, 0x09, 0x2a, 0xbc,
	0xe9, 0x4a, 0x8a, 0x9a, 0x30, 0x0a, 0x84, 0x7a, 0x81, 0xea, 0xa2, 0x5e, 0x40, 0xca, 0x8b, 0x0a,
	0x82, 0xea, 0x22, 0x82, 0x40, 0x5f, 0x21, 0x2f, 0x42, 0x09, 0x0b, 0xa4, 0x3b, 0x8d, 0x8c, 0xb0,
	0xd0, 0xae, 0x2a, 0x06, 0x7a, 0x80, 0x20, 0x22, 0xa8, 0x4c, 0x4b, 0xb4, 0x51, 0xc7, 0x5f, 0x17,
	0x7e, 0x47, 0x97, 0xa7, 0x33, 0x33, 0x67, 0xd4, 0xda, 0x20, 0x7b, 0xdc, 0x7b, 0x9d, 0xb5, 0xbf,
	0xfd, 0xed, 0x6f, 0xad, 0xbd, 0xb6, 0x59, 0xc6, 0x06, 0xe4, 0xac, 0x81, 0xd6, 0xa8, 0x7d, 0x3d,
	0x67, 0x41, 0x7d, 0x54, 0x6d, 0x31, 0x20, 0x0f, 0x34, 0x01, 0xc1, 0xd9, 0x87, 0xed, 0x5c, 0xbc,
	0xa3, 0xc1, 0xef, 0x3a, 0x6a, 0x81, 0xce, 0xea, 0xa4, 0x49, 0xfd, 0x0d, 0x60, 0x1a, 0x38, 0x0e,
	0xec, 0xd3, 0x8e, 0x83, 0xfa, 0x08, 0xb8, 0x06, 0x3c, 0x01, 0x06, 0x81, 0xfd, 0xc0, 0x2d, 0xd9,
	0x1f, 0x12, 0x2b, 0xb9, 0xcd, 0x2c, 0x1e, 0x89, 0xd6, 0x5d, 0xc0, 0x7b, 0x56, 0xdb, 0x12, 0x70,
	0xc5, 0xd1, 0x5e, 0xd0, 0xef, 0xa7, 0xac, 0xb7, 0x57, 0xee, 0x77, 0x9f, 0xdf, 0x48, 0xc3, 0x00,
	0xd4, 0x4f, 0x39, 0x87, 0x73, 0x89, 0x73, 0x8f, 0x80, 0x4e, 0xe0, 0xa3, 0xc0, 0xf5, 0x88, 0x25,
	0x80, 0xdf, 0xea, 0x7b, 0x1b, 0x06, 0xe1, 0x28, 0x3e, 0x21, 0x27, 0xcb, 0xc0, 0x67, 0xfd, 0x9f,
	0xd7, 0x7c, 0x7c, 0x3c, 0x17, 0x65, 0xb3, 0x02, 0x74, 0x6b, 0xee, 0x36, 0x50, 0xd1, 0x77, 0x25,
	0xa0, 0x1d, 0x28, 0x64, 0x16, 0x25, 0x90, 0x57, 0x3f, 0xee, 0x1c, 0x3d, 0x48, 0xcc, 0xc5, 0x00,
	0xce, 0x68, 0x71, 0x80, 0x0b, 0xce, 0xc7, 0x37, 0xb1, 0x02, 0x70, 0x29, 0x33, 0x0b, 0xb1, 0x68,
	0x80, 0xbb, 0x40, 0xd9, 0xd1, 0xbf, 0x57, 0x94, 0x07, 0xc7, 0x52, 0x0e, 0xb8, 0xa7, 0xf9, 0x4f,
	0x3a, 0x8e, 0x78, 0xfc, 0xb2, 0xc6, 0xcb, 0xc0, 0x8c, 0x8e, 0x26, 0xaa, 0x19, 0x15, 0xee, 0xdc,
	0x5b, 0x1c, 0xad, 0x65, 0x81, 0x09, 0xb1, 0x9a, 0x1d, 0x88, 0x16, 0xb7, 0xfb, 0x41, 0x8d, 0x35,
	0x0b, 0x40, 0x3b, 0xf0, 0xd2, 0x69, 0x61, 0xdc, 0x33, 0x98, 0x1a, 0xef, 0x59, 0x3f, 0x74, 0x00,
	0x76, 0x2a, 0xdc, 0x00, 0x1e, 0x6b, 0x87, 0x4d, 0x59, 0x37, 0x52, 0x8d, 0xfa, 0xba, 0xd4, 0x79,
	0x31, 0xc9, 0x06, 0x60, 0x34, 0xa9, 0x91, 0x2c, 0x47, 0x99, 0xe6, 0xb0, 0xae, 0x78, 0xdc, 0x0e,
	0x8b, 0xc0, 0x3c, 0xb0, 0x08, 0x5c, 0x4f, 0xda, 0x66, 0x11, 0xb3, 0xdf, 0x7d, 0x01, 0xb8, 0x99,
	0x25, 0x7c, 0x9c, 0xe3, 0x67, 0x02, 0x3a, 0x53, 0x65, 0x33, 0x75, 0xc3, 0xd9, 0x87, 0x53, 0xb7,
	0xa3, 0xbe, 0x66, 0x02, 0x71, 0x00, 0x1e, 0xc9, 0xf6, 0x17, 0xd0, 0x9a, 0x76, 0x01, 0x55, 0x49,
	0x68, 0xe5, 0x35, 0x3b, 0x21, 0x2c, 0x00, 0x0f, 0xe5, 0x08, 0xe0, 0x7e, 0xad, 0xb8, 0x75, 0xc9,
	0x68, 0x44, 0xf6, 0x5f, 0x81, 0x1d, 0xd5, 0x00, 0xc8, 0x7e, 0x37, 0xf0, 0x46, 0x0c, 0x7f, 0x89,
	0x8f, 0x37, 0x0a, 0x21, 0x60, 0x66, 0x91, 0x99, 0xbd, 0x35, 0xb3, 0x92, 0xbe, 0x1b, 0x51, 0x1f,
	0xd2, 0xc4, 0x1a, 0x42, 0x58, 0x32, 0xb3, 0x73, 0xfa, 0x33, 0x33, 0xeb, 0x09, 0x21, 0xcc, 0x6b,
	0x0e, 0x6f, 0x1f, 0x42, 0x58, 0x59, 0xed, 0xc2, 0x8c, 0x99, 0x7d, 0xd0, 0x5a, 0x43, 0x66, 0x36,
	0x0f, 0xe4, 0x22, 0x85, 0xc4, 0x92, 0x99, 0x1d, 0x36, 0xb3, 0xa3, 0x66, 0xb6, 0x62, 0x66, 0x7d,
	0x40, 0x9b, 0x99, 0xad, 0xd4, 0x48, 0x9f, 0xcd, 0x66, 0x96, 0x93, 0xfd, 0x42, 0x9d, 0xc2, 0x04,
	0xe0, 0xa4, 0x99, 0x75, 0x9b, 0x59, 0xc5, 0xcc, 0xae, 0x9a, 0xd9, 0xcf, 0x10, 0x42, 0xc5, 0x0b,
	0xe5, 0xa0, 0x42, 0x6a, 0x41, 0xb4, 0x0e, 0xa4, 0x25, 0x8e, 0x44, 0x0a, 0x8e, 0xdb, 0xf9, 0x2a,
	0xd1, 0xe2, 0x05, 0x39, 0xe7, 0xec, 0x5f, 0x6f, 0xa8, 0x15, 0x5c, 0x86, 0xeb, 0x94, 0xc1, 0xa2,
	0xd4, 0x5a, 0x5c, 0x53, 0xeb, 0xba, 0x5e, 0x82, 0xb2, 0xdd, 0x0b, 0xd9, 0x4e, 0x01, 0x07, 0xe2,
	0x8d, 0xa4, 0xe4, 0x96, 0x38, 0xba, 0x96, 0x15, 0xde, 0x25, 0x5d, 0xf1, 0xf9, 0x0d, 0x69, 0xd9,
	0x2d, 0x32, 0x59, 0xe5, 0xfa, 0x0d, 0x89, 0x14, 0xbc, 0x2c, 0x9b, 0xa1, 0x3a, 0x4c, 0x75, 0xc9,
	0x6e, 0xa1, 0x66, 0x74, 0x25, 0x0a, 0x90, 0x92, 0xd0, 0x2e, 0x0b, 0x7d, 0x21, 0xae, 0xf7, 0x64,
	0xdb, 0x0a, 0xfc, 0x90, 0xc3, 0x61, 0x81, 0xcb, 0xa7, 0xa4, 0xf5, 0x36, 0x60, 0xc2, 0x25, 0xb6,
	0xfe, 0x9a, 0xb7, 0xa2, 0x43, 0xdd, 0x9b, 0x40, 0xdd, 0x95, 0x72, 0x1f, 0xc4, 0x29, 0x78, 0x2c,
	0x65, 0x2e, 0xce, 0x13, 0x03, 0xce, 0xcf, 0x2c, 0xd0, 0x51, 0xb7, 0x44, 0x73, 0x20, 0xfa, 0x5d,
	0x19, 0x36, 0xa1, 0xdd, 0xe4, 0x5d, 0x8d, 0xb8, 0xa8, 0x34, 0x5c, 0x4c, 0x24, 0x9c, 0xb8, 0x42,
	0x2e, 0x4a, 0x47, 0x8b, 0xf2, 0xd3, 0x99, 0xa9, 0x5c, 0x8f, 0xab, 0x1d, 0xa1, 0x9d, 0x4d, 0x89,
	0x8a, 0x08, 0x18, 0xd3, 0xd8, 0xf7, 0x34, 0x8d, 0xa4, 0xa8, 0x7e, 0xb2, 0xa1, 0xb7, 0x42, 0x8d,
	0xa8, 0x38, 0xa5, 0xf1, 0x21, 0x8d, 0x57, 0x7c, 0x0a, 0x6e, 0x48, 0xf5, 0x0d, 0x80, 0xf0, 0x51,
	0x31, 0x03, 0xec, 0x71, 0xc2, 0x7a, 0xae, 0x90, 0x0c, 0xee, 0x78, 0x4e, 0x67, 0x52, 0xfd, 0x26,
	0xcb, 0xf2, 0x69, 0xe0, 0x9d, 0x03, 0x74, 0xd6, 0xdd, 0x0d, 0x71, 0x7e, 0x18, 0xdd, 0x96, 0xb2,
	0xbc, 0xca, 0xc3, 0xe4, 0x88, 0xae, 0xd2, 0x61, 0x3d, 0x44, 0x8e, 0x25, 0xd8, 0xca, 0xeb, 0x61,
	0x72, 0x67, 0xcb, 0x0f, 0x93, 0xff, 0xf5, 0x34, 0x0b, 0x59, 0x41, 0x84, 0x10, 0x90, 0x33, 0xcc,
	0x2c, 0xa6, 0xb4, 0xa2, 0xdb, 0xee, 0x2f, 0xc0, 0xb2, 0x0f, 0xc9, 0xdb, 0x71, 0x2b, 0x4c, 0xfc,
	0x93, 0xe7, 0xf9, 0x1f, 0xab, 0x7f, 0xf7, 0x0a, 0xa8, 0xae, 0x8d, 0x34, 0x00, 0x00, 0x00, 0x00,
	0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82,
};
static constexpr size_t kIconLuaVmPngSize = 888;
static ID3D11ShaderResourceView* g_luavm_icon_tex = nullptr;
static bool                      g_luavm_icon_loaded = false;

// ── Icon primitives ───────────────────────────────────────────────────────────
static void icon_house(ImDrawList* dl, ImVec2 c, float r, ImU32 col)
{
	ImVec2 roof[3] = { {c.x, c.y - r * 0.85f}, {c.x - r, c.y - r * 0.1f}, {c.x + r, c.y - r * 0.1f} };
	dl->AddTriangle(roof[0], roof[1], roof[2], col, 1.5f);
	dl->AddRect({ c.x - r * 0.6f, c.y - r * 0.1f }, { c.x + r * 0.6f, c.y + r * 0.85f }, col, 0.f, 0, 1.5f);
	dl->AddRectFilled({ c.x - r * 0.18f, c.y + r * 0.25f }, { c.x + r * 0.18f, c.y + r * 0.85f }, col);
}
static void icon_person(ImDrawList* dl, ImVec2 c, float r, ImU32 col)
{
	// head circle
	dl->AddCircle({ c.x, c.y - r * 0.45f }, r * 0.3f, col, 0, 1.5f);
	// T-body: horizontal shoulders
	dl->AddLine({ c.x - r * 0.65f, c.y + r * 0.05f }, { c.x + r * 0.65f, c.y + r * 0.05f }, col, 1.5f);
	// torso vertical
	dl->AddLine({ c.x, c.y + r * 0.05f }, { c.x, c.y + r * 0.85f }, col, 1.5f);
	// legs
	dl->AddLine({ c.x, c.y + r * 0.85f }, { c.x - r * 0.4f, c.y + r * 1.1f }, col, 1.5f);
	dl->AddLine({ c.x, c.y + r * 0.85f }, { c.x + r * 0.4f, c.y + r * 1.1f }, col, 1.5f);
}
static void icon_list(ImDrawList* dl, ImVec2 c, float r, ImU32 col)
{
	// three horizontal lines — list/document icon
	for (int i = 0; i < 3; i++) {
		float ly = c.y + (i - 1) * r * 0.55f;
		dl->AddLine({ c.x - r * 0.7f, ly }, { c.x + r * 0.7f, ly }, col, 1.5f);
		// left dot bullet
		dl->AddCircleFilled({ c.x - r * 0.85f, ly }, r * 0.1f, col);
	}
}
static void icon_gear(ImDrawList* dl, ImVec2 c, float r, ImU32 col)
{
	dl->AddCircle(c, r * 0.42f, col, 0, 1.5f);
	const int teeth = 6;
	for (int i = 0; i < teeth; i++) {
		float a = (3.14159f * 2.f / teeth) * i;
		float a1 = a - 0.22f, a2 = a + 0.22f;
		ImVec2 p0{ c.x + cosf(a1) * r * 0.65f, c.y + sinf(a1) * r * 0.65f };
		ImVec2 p1{ c.x + cosf(a1) * r * 0.95f, c.y + sinf(a1) * r * 0.95f };
		ImVec2 p2{ c.x + cosf(a2) * r * 0.95f, c.y + sinf(a2) * r * 0.95f };
		ImVec2 p3{ c.x + cosf(a2) * r * 0.65f, c.y + sinf(a2) * r * 0.65f };
		dl->AddQuad(p0, p1, p2, p3, col, 1.5f);
	}
}
static void icon_save(ImDrawList* dl, ImVec2 c, float r, ImU32 col)
{
	// floppy disk body
	dl->AddRect({ c.x - r * 0.8f, c.y - r * 0.8f }, { c.x + r * 0.8f, c.y + r * 0.8f }, col, 2.f, 0, 1.5f);
	// top notch (the metal slider area)
	dl->AddRectFilled({ c.x - r * 0.35f, c.y - r * 0.8f }, { c.x + r * 0.35f, c.y - r * 0.35f }, col, 1.f);
	// label area at bottom
	dl->AddRect({ c.x - r * 0.55f, c.y + r * 0.15f }, { c.x + r * 0.55f, c.y + r * 0.65f }, col, 1.f, 0, 1.2f);
}
static void icon_folder(ImDrawList* dl, ImVec2 c, float r, ImU32 col)
{
	dl->AddRectFilled({ c.x - r, c.y - r * 0.7f }, { c.x - r * 0.15f, c.y - r * 0.3f }, col, 2.f);
	dl->AddRect({ c.x - r, c.y - r * 0.35f }, { c.x + r, c.y + r * 0.85f }, col, 2.f, 0, 1.5f);
}
static void icon_palette(ImDrawList* dl, ImVec2 c, float r, ImU32 col)
{
	dl->AddCircle(c, r, col, 0, 1.5f);
	const ImU32 dots[] = { IM_COL32(220,80,80,255), IM_COL32(80,180,80,255), IM_COL32(80,120,220,255), IM_COL32(220,180,60,255) };
	const float da = 3.14159f * 0.5f;
	for (int i = 0; i < 4; i++)
		dl->AddCircleFilled({ c.x + cosf(da * i) * r * 0.5f, c.y + sinf(da * i) * r * 0.5f }, r * 0.18f, dots[i]);
	dl->AddCircleFilled({ c.x + r * 0.3f, c.y + r * 0.45f }, r * 0.2f, IM_COL32(18, 18, 22, 255));
}
static void load_luavm_icon()
{
	if (g_luavm_icon_loaded || !render || !render->detail || !render->detail->device)
		return;
	g_luavm_icon_tex = D3D11CreateTextureFromBytes(
		render->detail->device,
		kIconLuaVmPng,
		kIconLuaVmPngSize
	);
	if (g_luavm_icon_tex)
		g_luavm_icon_loaded = true;
}
static void icon_luavm(ImDrawList* dl, ImVec2 c, float r, ImU32 col)
{
	if (!g_luavm_icon_tex) return;
	float half = r * 0.92f;
	dl->AddImage(
		reinterpret_cast<ImTextureID>(g_luavm_icon_tex),
		{ c.x - half, c.y - half },
		{ c.x + half, c.y + half },
		{ 0.f, 0.f }, { 1.f, 1.f },
		col
	);
}

// ── Standalone panel: Mini Player List ───────────────────────────────────────
static void draw_panel_players()
{
	if (!g_topbar_players_open) return;

	ImGui::SetNextWindowSize({ 360.f, 320.f }, ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowBgAlpha(0.94f);
	ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(16, 16, 20, 245));
	ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(55, 55, 65, 200));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 6.f);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.f);

	if (!ImGui::Begin("##topbar_players", &g_topbar_players_open,
		ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse))
	{
		ImGui::End();
		ImGui::PopStyleVar(2);
		ImGui::PopStyleColor(2);
		return;
	}

	ImU32 accent = IM_COL32(
		(int)(settings::ui::accent_color[0] * 255),
		(int)(settings::ui::accent_color[1] * 255),
		(int)(settings::ui::accent_color[2] * 255), 255);

	// header
	ImDrawList* pdl = ImGui::GetWindowDrawList();
	ImVec2 wp = ImGui::GetWindowPos();
	ImVec2 ws = ImGui::GetWindowSize();
	pdl->AddRectFilled(wp, { wp.x + ws.x, wp.y + 2.f }, accent);
	pdl->AddText({ wp.x + 10.f, wp.y + 6.f }, accent, "PLAYERS");
	ImGui::Dummy({ 0.f, 20.f });

	// snapshot
	std::vector<cache::entity_t> snap;
	math::vector3 local_pos{};
	bool has_local = false;
	{
		std::lock_guard<std::mutex> lk(cache::mtx);
		snap = cache::cached_players;
		auto it = cache::cached_local_player.parts.find("HumanoidRootPart");
		if (it != cache::cached_local_player.parts.end() && it->second.address) {
			try {
				auto prim = it->second.get_primitive();
				if (prim.address) {
					local_pos = memory->read<math::vector3>(prim.address + Offsets::Primitive::Position);
					has_local = true;
				}
			}
			catch (...) {}
		}
	}

	if (snap.empty()) {
		ImGui::TextDisabled("No players in range");
	}

	ImGui::BeginChild("##tppl_scroll", { 0.f, 0.f }, ImGuiChildFlags_None);
	int row = 0;
	for (auto& ent : snap) {
		auto hrp_it = ent.parts.find("HumanoidRootPart");
		if (hrp_it == ent.parts.end() || !hrp_it->second.address) { ++row; continue; }

		ImGui::PushID(row);
		ImDrawList* rdl = ImGui::GetWindowDrawList();
		ImVec2 rp = ImGui::GetCursorScreenPos();
		float  rw = ImGui::GetContentRegionAvail().x;
		constexpr float ROW_H = 28.f;

		bool row_hov = ImGui::IsMouseHoveringRect(rp, { rp.x + rw, rp.y + ROW_H });
		ImU32 row_bg = row_hov ? IM_COL32(36, 36, 44, 255)
			: (row % 2 == 0 ? IM_COL32(18, 18, 22, 255) : IM_COL32(22, 22, 27, 255));
		rdl->AddRectFilled(rp, { rp.x + rw, rp.y + ROW_H }, row_bg);
		if (row_hov)
			rdl->AddRectFilled(rp, { rp.x + 2.f, rp.y + ROW_H }, accent);

		// name
		const std::string& dname = ent.display_name.empty() ? ent.name : ent.display_name;
		std::string disp = dname.size() > 18 ? dname.substr(0, 16) + ".." : dname;
		ImU32 name_col = ent.knocked ? IM_COL32(180, 60, 60, 220) : IM_COL32(200, 200, 210, 255);
		rdl->AddText({ rp.x + 8.f, rp.y + 6.f }, name_col, disp.c_str());

		// HP bar
		float raw_hp = (ent.max_health > 0.f) ? (ent.health / ent.max_health) : 1.f;
		float frac = raw_hp < 0.f ? 0.f : (raw_hp > 1.f ? 1.f : raw_hp);
		float bx = rp.x + 140.f, by = rp.y + 9.f, bw = 60.f, bh = 8.f;
		rdl->AddRectFilled({ bx, by }, { bx + bw, by + bh }, IM_COL32(20, 20, 24, 255), 2.f);
		ImU32 hp_col = frac > 0.6f ? IM_COL32(55, 175, 75, 255) : frac > 0.3f ? IM_COL32(210, 165, 30, 255) : IM_COL32(200, 60, 60, 255);
		if (frac > 0.f)
			rdl->AddRectFilled({ bx, by }, { bx + bw * frac, by + bh }, hp_col, 2.f);

		// distance
		if (has_local) {
			try {
				auto prim2 = hrp_it->second.get_primitive();
				if (prim2.address) {
					auto tpos = memory->read<math::vector3>(prim2.address + Offsets::Primitive::Position);
					float dx = tpos.x - local_pos.x, dy = tpos.y - local_pos.y, dz = tpos.z - local_pos.z;
					float dist = sqrtf(dx * dx + dy * dy + dz * dz);
					char ds[16]; snprintf(ds, sizeof(ds), "%.0f", dist);
					rdl->AddText({ rp.x + 210.f, rp.y + 6.f }, IM_COL32(130, 130, 140, 200), ds);
				}
			}
			catch (...) {}
		}

		// teleport button
		float btn_x = rp.x + rw - 62.f;
		float btn_y = rp.y + (ROW_H - 18.f) * 0.5f;
		ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.f);
		ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.f, 0.f));
		ImGui::SetCursorScreenPos({ btn_x, btn_y });
		ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(26, 26, 32, 255));
		{
			int ar = (int)(settings::ui::accent_color[0] * 255);
			int ag = (int)(settings::ui::accent_color[1] * 255);
			int ab = (int)(settings::ui::accent_color[2] * 255);
			ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(ar, ag, ab, 50));
			ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(ar, ag, ab, 120));
		}
		ImGui::PushStyleColor(ImGuiCol_Text, accent);
		if (ImGui::Button("TP##tppl", { 56.f, 18.f })) {
			try {
				auto tgt_prim = hrp_it->second.get_primitive();
				if (tgt_prim.address) {
					auto tgt_pos = memory->read<math::vector3>(tgt_prim.address + Offsets::Primitive::Position);
					tgt_pos.x += 3.f;
					std::lock_guard<std::mutex> lk2(cache::mtx);
					auto lit = cache::cached_local_player.parts.find("HumanoidRootPart");
					if (lit != cache::cached_local_player.parts.end() && lit->second.address) {
						auto loc_prim = lit->second.get_primitive();
						if (loc_prim.address) {
							math::vector3 zero{};
							memory->write<math::vector3>(loc_prim.address + Offsets::Primitive::Position, tgt_pos);
							memory->write<math::vector3>(loc_prim.address + Offsets::Primitive::AssemblyLinearVelocity, zero);
						}
					}
				}
			}
			catch (...) {}
		}
		ImGui::PopStyleColor(4);
		ImGui::PopStyleVar(2);

		rdl->AddLine({ rp.x, rp.y + ROW_H }, { rp.x + rw, rp.y + ROW_H }, IM_COL32(30, 30, 36, 255));
		ImGui::SetCursorScreenPos({ rp.x, rp.y + ROW_H });
		ImGui::Dummy({ rw, 0.f });
		ImGui::PopID();
		++row;
	}
	ImGui::EndChild();

	ImGui::End();
	ImGui::PopStyleVar(2);
	ImGui::PopStyleColor(2);
}

// ── Standalone panel: Mini Dex Explorer ──────────────────────────────────────
static void draw_panel_dex()
{
	if (!g_topbar_dex_open) return;

	ImGui::SetNextWindowSize({ 480.f, 380.f }, ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowBgAlpha(0.94f);
	ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(16, 16, 20, 245));
	ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(55, 55, 65, 200));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 6.f);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.f);

	if (!ImGui::Begin("##topbar_dex", &g_topbar_dex_open,
		ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse))
	{
		ImGui::End();
		ImGui::PopStyleVar(2);
		ImGui::PopStyleColor(2);
		return;
	}

	ImU32 accent = IM_COL32(
		(int)(settings::ui::accent_color[0] * 255),
		(int)(settings::ui::accent_color[1] * 255),
		(int)(settings::ui::accent_color[2] * 255), 255);

	ImDrawList* ddl = ImGui::GetWindowDrawList();
	ImVec2 wp = ImGui::GetWindowPos();
	ImVec2 ws = ImGui::GetWindowSize();
	ddl->AddRectFilled(wp, { wp.x + ws.x, wp.y + 2.f }, accent);
	ddl->AddText({ wp.x + 10.f, wp.y + 6.f }, accent, "DEX EXPLORER");
	ImGui::Dummy({ 0.f, 20.f });

	// enable toggle + refresh
	ImGui::Checkbox("Enable Explorer", &g_dex_enabled);
	if (g_dex_enabled) {
		ImGui::SameLine();
		explorer::explorer->render_settings();
		ImGui::Separator();

		float half = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
		float avail_h = ImGui::GetContentRegionAvail().y;

		ImGui::BeginChild("##tpdex_tree", { half, avail_h }, ImGuiChildFlags_Border);
		if (explorer::explorer->root)
			explorer::explorer->render_node(explorer::explorer->root);
		else
			ImGui::TextDisabled("no data -- click Refresh");
		ImGui::EndChild();

		ImGui::SameLine();

		ImGui::BeginChild("##tpdex_props", { half, avail_h }, ImGuiChildFlags_Border);
		if (explorer::explorer->selected_node) {
			explorer::explorer->render_path();
			explorer::explorer->render_address();
			ImGui::Separator();
			explorer::explorer->render_properties();
			ImGui::Separator();
			explorer::explorer->render_part_properties();
		}
		else {
			ImGui::TextDisabled("select a node");
		}
		ImGui::EndChild();
	}

	ImGui::End();
	ImGui::PopStyleVar(2);
	ImGui::PopStyleColor(2);
}

// ── Standalone panel: UI Settings ────────────────────────────────────────────
static void draw_panel_settings()
{
	if (!g_topbar_settings_open) return;

	ImGui::SetNextWindowSize({ 280.f, 320.f }, ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowBgAlpha(0.94f);
	ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(16, 16, 20, 245));
	ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(55, 55, 65, 200));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 6.f);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.f);

	if (!ImGui::Begin("##topbar_settings", &g_topbar_settings_open,
		ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse))
	{
		ImGui::End();
		ImGui::PopStyleVar(2);
		ImGui::PopStyleColor(2);
		return;
	}

	ImU32 accent = IM_COL32(
		(int)(settings::ui::accent_color[0] * 255),
		(int)(settings::ui::accent_color[1] * 255),
		(int)(settings::ui::accent_color[2] * 255), 255);

	ImDrawList* sdl = ImGui::GetWindowDrawList();
	ImVec2 wp = ImGui::GetWindowPos();
	ImVec2 ws = ImGui::GetWindowSize();
	sdl->AddRectFilled(wp, { wp.x + ws.x, wp.y + 2.f }, accent);
	sdl->AddText({ wp.x + 10.f, wp.y + 6.f }, accent, "UI SETTINGS");
	ImGui::Dummy({ 0.f, 20.f });

	ImGui::ColorEdit4("Accent Color", settings::ui::accent_color,
		ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoAlpha);
	ImGui::Checkbox("Transparent", &settings::ui::transparent);
	ImGui::Checkbox("Watermark", &settings::ui::watermark);
	ImGui::Checkbox("Streamproof", &settings::menu::streamproof);
	ImGui::Checkbox("VSync", &settings::menu::vsync);
	ImGui::Checkbox("Performance Mode", &settings::menu::performance_mode);
	ImGui::Separator();
	ImGui::Checkbox("Music Player", &spotify::enabled);
	ImGui::Separator();

	ImGui::End();
	ImGui::PopStyleVar(2);
	ImGui::PopStyleColor(2);
}

// ── Standalone panel: Config Save/Load ───────────────────────────────────────
static void draw_panel_config()
{
	if (!g_topbar_config_open) return;

	ImGui::SetNextWindowSize({ 300.f, 340.f }, ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowBgAlpha(0.94f);
	ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(16, 16, 20, 245));
	ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(55, 55, 65, 200));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 6.f);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.f);

	if (!ImGui::Begin("##topbar_config", &g_topbar_config_open,
		ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse))
	{
		ImGui::End();
		ImGui::PopStyleVar(2);
		ImGui::PopStyleColor(2);
		return;
	}

	ImU32 accent = IM_COL32(
		(int)(settings::ui::accent_color[0] * 255),
		(int)(settings::ui::accent_color[1] * 255),
		(int)(settings::ui::accent_color[2] * 255), 255);

	ImDrawList* cdl = ImGui::GetWindowDrawList();
	ImVec2 wp = ImGui::GetWindowPos();
	ImVec2 ws = ImGui::GetWindowSize();
	cdl->AddRectFilled(wp, { wp.x + ws.x, wp.y + 2.f }, accent);
	cdl->AddText({ wp.x + 10.f, wp.y + 6.f }, accent, "CONFIGS");
	ImGui::Dummy({ 0.f, 20.f });

	// save new
	ImGui::InputText("##cfg_name", g_cfg_name_buf, sizeof(g_cfg_name_buf));
	ImGui::SameLine();
	if (ImGui::Button("Save")) {
		if (g_cfg_name_buf[0] != '\0') {
			config::save_config(g_cfg_name_buf);
			g_cfg_name_buf[0] = '\0';
		}
	}
	ImGui::SameLine();
	if (ImGui::Button("Open Folder")) {
		config::open_file_location();
	}

	ImGui::Separator();

	// list existing configs
	auto cfgs = config::get_config_list();
	ImGui::BeginChild("##cfg_list", { 0.f, 0.f }, ImGuiChildFlags_None);

	if (cfgs.empty()) {
		ImGui::TextDisabled("No configs saved");
	}

	for (size_t i = 0; i < cfgs.size(); i++) {
		ImGui::PushID((int)i);
		ImDrawList* rdl = ImGui::GetWindowDrawList();
		ImVec2 rp = ImGui::GetCursorScreenPos();
		float  rw = ImGui::GetContentRegionAvail().x;
		constexpr float ROW_H = 30.f;

		bool hov = ImGui::IsMouseHoveringRect(rp, { rp.x + rw, rp.y + ROW_H });
		rdl->AddRectFilled(rp, { rp.x + rw, rp.y + ROW_H },
			hov ? IM_COL32(36, 36, 44, 255) : IM_COL32(20, 20, 25, 255));
		if (hov)
			rdl->AddRectFilled(rp, { rp.x + 2.f, rp.y + ROW_H }, accent);

		rdl->AddText({ rp.x + 10.f, rp.y + 7.f }, IM_COL32(200, 200, 210, 255), cfgs[i].name.c_str());

		// load button
		ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.f);
		ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.f, 0.f));
		float bx = rp.x + rw - 104.f;
		float by = rp.y + (ROW_H - 18.f) * 0.5f;

		ImGui::SetCursorScreenPos({ bx, by });
		ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(26, 26, 32, 255));
		{
			int ar = (int)(settings::ui::accent_color[0] * 255);
			int ag = (int)(settings::ui::accent_color[1] * 255);
			int ab = (int)(settings::ui::accent_color[2] * 255);
			ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(ar, ag, ab, 50));
			ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(ar, ag, ab, 120));
		}
		ImGui::PushStyleColor(ImGuiCol_Text, accent);
		if (ImGui::Button("LOAD##cl", { 46.f, 18.f }))
			config::load_config(cfgs[i].name);
		ImGui::PopStyleColor(4);

		// delete button
		ImGui::SetCursorScreenPos({ bx + 50.f, by });
		ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(26, 26, 32, 255));
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(210, 60, 60, 50));
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(210, 60, 60, 130));
		ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(210, 80, 80, 230));
		if (ImGui::Button("DEL##cd", { 46.f, 18.f }))
			config::delete_config(cfgs[i].name);
		ImGui::PopStyleColor(4);

		ImGui::PopStyleVar(2);

		rdl->AddLine({ rp.x, rp.y + ROW_H }, { rp.x + rw, rp.y + ROW_H }, IM_COL32(30, 30, 36, 255));
		ImGui::SetCursorScreenPos({ rp.x, rp.y + ROW_H });
		ImGui::Dummy({ rw, 0.f });
		ImGui::PopID();
	}

	ImGui::EndChild();
	ImGui::End();
	ImGui::PopStyleVar(2);
	ImGui::PopStyleColor(2);
}

// ── Quick-access topbar: 5 procedural icons as standalone toggles ────────────
static void draw_topbar()
{
	ImDrawList* dl = ImGui::GetForegroundDrawList();
	ImGuiIO& io = ImGui::GetIO();

	// ── Win32 mouse — works even when window is WS_EX_TRANSPARENT ──────────────
	POINT cur_pt; GetCursorPos(&cur_pt);
	if (render->detail && render->detail->window)
		ScreenToClient(render->detail->window, &cur_pt);
	ImVec2 mouse_pos = { (float)cur_pt.x, (float)cur_pt.y };

	static bool s_lmb_prev = false;
	bool lmb_now = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
	bool clicked = lmb_now && !s_lmb_prev;
	s_lmb_prev = lmb_now;

	// ── 5-icon topbar, centered ────────────────────────────────────────────────
	static constexpr int kCount = 5;
	const float btn = 30.f;
	const float gap = 8.f;
	const float pad = 10.f;
	const float barW = kCount * btn + (kCount - 1) * gap + pad * 2.f;
	const float barH = btn + pad * 2.f;
	const float barX = (io.DisplaySize.x - barW) * 0.5f;
	const float barY = 6.f;

	// update hit-test rect for wnd_proc (client coords, updated every frame)
	s_topbar_rect = { (LONG)barX, (LONG)barY, (LONG)(barX + barW), (LONG)(barY + barH) };

	// shadow + background
	dl->AddRectFilled({ barX + 2.f, barY + 2.f }, { barX + barW + 2.f, barY + barH + 2.f },
		IM_COL32(0, 0, 0, 80), 8.f);
	dl->AddRectFilled({ barX, barY }, { barX + barW, barY + barH },
		IM_COL32(18, 18, 22, 220), 8.f);
	dl->AddRect({ barX, barY }, { barX + barW, barY + barH },
		IM_COL32(55, 55, 65, 200), 8.f, 0, 1.f);

	// accent from settings
	ImU32 accent = IM_COL32(
		(int)(settings::ui::accent_color[0] * 255),
		(int)(settings::ui::accent_color[1] * 255),
		(int)(settings::ui::accent_color[2] * 255), 255);

	// thin accent strip along the top edge
	dl->AddRectFilled({ barX + 4.f, barY }, { barX + barW - 4.f, barY + 2.f },
		accent, 1.f);

	// icon draw function pointers
	typedef void (*icon_fn)(ImDrawList*, ImVec2, float, ImU32);
	static const icon_fn kIcons[kCount] = { icon_house, icon_person, icon_list, icon_gear, icon_save };

	// active state per icon (house = main UI toggle, rest = panel toggles)
	bool active_states[kCount] = {
		render->running,             // house: main UI visible
		g_topbar_players_open,       // person: player list panel
		g_topbar_dex_open,           // list: dex explorer panel
		g_topbar_settings_open,      // gear: UI settings panel
		g_topbar_config_open         // save: config panel
	};

	const float icon_r = btn * 0.34f;

	for (int i = 0; i < kCount; i++)
	{
		float bx = barX + pad + i * (btn + gap);
		float by = barY + pad;
		ImVec2 bmin{ bx, by }, bmax{ bx + btn, by + btn };
		ImVec2 bc{ bx + btn * 0.5f, by + btn * 0.5f };

		bool hov = mouse_pos.x >= bmin.x && mouse_pos.x < bmax.x &&
			mouse_pos.y >= bmin.y && mouse_pos.y < bmax.y;
		bool active = active_states[i];

		// hover highlight
		if (hov)
			dl->AddRectFilled(bmin, bmax, IM_COL32(40, 40, 50, 180), 5.f);

		// active dot
		if (active)
			dl->AddCircleFilled({ bc.x, bmax.y - 2.f }, 2.f, accent);

		// icon color — always accent, brighter on hover/active
		ImU32 col = accent;
		if (!active && !hov) {
			// dim accent when idle — 60% alpha
			int ar = (int)(settings::ui::accent_color[0] * 255);
			int ag = (int)(settings::ui::accent_color[1] * 255);
			int ab = (int)(settings::ui::accent_color[2] * 255);
			col = IM_COL32(ar, ag, ab, 155);
		}
		kIcons[i](dl, bc, icon_r, col);

		// click handler
		if (hov && clicked)
		{
			switch (i) {
			case 0: // house: toggle main UI
				if (render->running) {
					g_last_tab = ui::get_tab();
					render->running = false;
					ui::g_menu_visible = false;
				}
				else {
					render->running = true;
					ui::g_menu_visible = true;
					ui::set_tab(g_last_tab);
				}
				break;
			case 1: g_topbar_players_open = !g_topbar_players_open;  break;
			case 2: g_topbar_dex_open = !g_topbar_dex_open;      break;
			case 3: g_topbar_settings_open = !g_topbar_settings_open; break;
			case 4: g_topbar_config_open = !g_topbar_config_open;   break;
			}

			// flip overlay input on state change
			{
				bool need = render->running || g_topbar_players_open || g_topbar_dex_open
					|| g_topbar_settings_open || g_topbar_config_open;
				overlay_set_interactive(render->detail->window, need);
			}
		}
	}

	// draw standalone panels
	draw_panel_players();
	draw_panel_dex();
	draw_panel_settings();
	draw_panel_config();

	// if a panel was closed via ImGui X button, sync overlay state
	{
		bool need = render->running || g_topbar_players_open || g_topbar_dex_open
			|| g_topbar_settings_open || g_topbar_config_open;
		overlay_set_interactive(render->detail->window, need);
	}
}

static void load_warn_icon()
{
	if (g_warn_icon_loaded || !render || !render->detail || !render->detail->device)
		return;

	const unsigned char* icon_data = &warn_icon_data[0];
	constexpr size_t icon_data_size = 9621;

	g_warn_icon_texture = D3D11CreateTextureFromBytes(
		render->detail->device,
		icon_data,
		icon_data_size
	);

	if (g_warn_icon_texture)
		g_warn_icon_loaded = true;
}

static ImU32 get_blink_color(float speed = 2.0f)
{
	float time = static_cast<float>(ImGui::GetTime()) * speed;
	float cycle = fmodf(time, 2.0f);

	if (cycle < 1.0f)
	{
		return IM_COL32(255, 0, 0, 255);
	}
	else
	{
		return IM_COL32(0, 0, 0, 255);
	}
}

static void draw_target_warning_icon()
{
	if (!settings::visuals::target_warning_icon)
		return;

	if (!game::visengine.address)
		return;

	load_warn_icon();

	if (!g_warn_icon_texture)
		return;

	cache::entity_t target_entity{};
	bool has_target = false;

	if (settings::aimbot::enabled && aimbot::player.instance.address != 0)
	{
		target_entity = aimbot::player;
		has_target = true;
	}
	else if (settings::silentaim::enabled && silentaim::state.data_ready && silentaim::state.target.instance.address != 0)
	{
		target_entity = silentaim::state.target;
		has_target = true;
	}

	if (!has_target)
		return;

	const math::matrix4 view = game::visengine.get_viewmatrix();
	const math::vector2 dims = game::visengine.get_dimensions();

	float left = FLT_MAX, top = FLT_MAX;
	float right = -FLT_MAX, bottom = -FLT_MAX;
	bool valid = false;

	static const math::vector3 corners[] = {
		{ -1, -1, -1 }, { 1, -1, -1 }, { 1, 1, -1 }, { -1, 1, -1 },
		{ -1, -1, 1 }, { 1, -1, 1 }, { 1, 1, 1 }, { -1, 1, 1 }
	};

	for (auto& parts : target_entity.parts)
	{
		rbx::part_t part = parts.second;
		rbx::primitive_t prim = part.get_primitive();
		auto size = prim.get_size();
		auto pos = prim.get_position();
		auto rot = prim.get_rotation();

		if (size.x == 0 || size.y == 0 || size.z == 0)
			continue;

		for (auto& corner : corners)
		{
			math::vector3 world = pos + rot * math::vector3
			{
				corner.x * size.x * 0.5f,
				corner.y * size.y * 0.5f,
				corner.z * size.z * 0.5f
			};

			math::vector2 out{};
			if (game::visengine.world_to_screen(world, out, dims, view))
			{
				valid = true;
				left = min(left, out.x);
				top = min(top, out.y);
				right = max(right, out.x);
				bottom = max(bottom, out.y);
			}
		}
	}

	if (!valid || left >= right || top >= bottom)
		return;

	float box_center_x = (left + right) * 0.5f;
	float box_top = top;

	ImFont* font;
	float font_size;
	if (settings::visuals::esp_font == 0)
	{
		font = esp_font_tahoma;
		font_size = font_config::tahoma::font_size;
	}
	else if (settings::visuals::esp_font == 1)
	{
		font = esp_font_sp7;
		font_size = font_config::sp7::font_size;
	}
	else
	{
		font = esp_font_arial;
		font_size = font_config::arial::font_size;
	}
	if (!font)
		font = ImGui::GetFont();

	std::string name_to_display = target_entity.display_name.empty() ? target_entity.name : target_entity.display_name;
	float text_width = font->CalcTextSizeA(font_size, FLT_MAX, 0.f, name_to_display.c_str()).x;
	float name_y = box_top - font_size - 5.f;

	float icon_size = 24.0f;
	float icon_y = name_y - icon_size - 3.0f;

	ImDrawList* draw = ImGui::GetBackgroundDrawList();
	ImVec2 icon_min(box_center_x - icon_size * 0.5f, icon_y);
	ImVec2 icon_max(box_center_x + icon_size * 0.5f, icon_y + icon_size);

	ImU32 blink_color = get_blink_color(2.0f);
	draw->AddImage(reinterpret_cast<ImTextureID>(g_warn_icon_texture), icon_min, icon_max, ImVec2(0, 0), ImVec2(1, 1), blink_color);
}

static std::string get_server_job_id()
{
	std::string job_id;
	try
	{
		if (game::datamodel.address != 0)
		{
			const std::uint64_t str_ptr = memory->read<std::uint64_t>(game::datamodel.address + Offsets::DataModel::JobId);
			if (str_ptr != 0)
				job_id = memory->read_string(str_ptr);
		}
	}
	catch (...)
	{
	}
	return job_id;
}

static void draw_watermark()
{
	if (!settings::ui::watermark)
		return;

	ImFont* font = esp_font_tahoma != nullptr ? esp_font_tahoma : ImGui::GetFont();
	if (font == nullptr)
		return;

	const float font_size = font_config::tahoma::font_size;
	static const char* separators[] = { " | ", " - ", " / ", " :: ", "  " };
	const char* sep = (settings::watermark::separator_type >= 0 && settings::watermark::separator_type < 5)
		? separators[settings::watermark::separator_type]
		: separators[0];

	std::vector<std::string> parts;

	if (settings::watermark::show_cheat_name)
		parts.push_back("Obscyra");

	if (settings::watermark::show_display_name && !cache::cached_local_player.display_name.empty())
		parts.push_back(cache::cached_local_player.display_name);

	if (settings::watermark::show_username && !cache::cached_local_player.name.empty())
		parts.push_back(cache::cached_local_player.name);

	if (settings::watermark::show_fps)
	{
		char fps[32];
		snprintf(fps, sizeof(fps), "%.0f FPS", ImGui::GetIO().Framerate);
		parts.push_back(fps);
	}

	if (settings::watermark::show_server_ip)
	{
		const std::string job_id = get_server_job_id();
		if (!job_id.empty())
			parts.push_back(job_id);
	}

	if (parts.empty())
		return;

	std::string text;
	for (size_t i = 0; i < parts.size(); ++i)
	{
		if (i != 0)
			text += sep;
		text += parts[i];
	}

	ImU32 color = IM_COL32(
		static_cast<int>(settings::watermark::text_color[0] * 255.f),
		static_cast<int>(settings::watermark::text_color[1] * 255.f),
		static_cast<int>(settings::watermark::text_color[2] * 255.f),
		static_cast<int>(settings::watermark::text_color[3] * 255.f));

	if (settings::watermark::rainbow)
	{
		const float hue = fmodf(static_cast<float>(ImGui::GetTime()) * settings::watermark::rainbow_speed * 0.1f, 1.0f);
		float r, g, b;
		ImGui::ColorConvertHSVtoRGB(hue, 1.f, 1.f, r, g, b);
		color = IM_COL32(static_cast<int>(r * 255.f), static_cast<int>(g * 255.f), static_cast<int>(b * 255.f), 255);
	}

	ImDrawList* draw = ImGui::GetForegroundDrawList();
	const ImVec2 text_size = font->CalcTextSizeA(font_size, FLT_MAX, 0.f, text.c_str());
	const ImVec2 pos(settings::watermark::pos_x, settings::watermark::pos_y);
	draw->AddRectFilled(ImVec2(pos.x - 6.f, pos.y - 4.f), ImVec2(pos.x + text_size.x + 6.f, pos.y + text_size.y + 4.f), IM_COL32(0, 0, 0, 180), 3.f);
	draw->AddText(font, font_size, pos, color, text.c_str());
}

static void draw_crosshair()
{
	if (!settings::aimbot::crosshair) return;
	ImDrawList* bdl = ImGui::GetBackgroundDrawList();
	ImGuiIO& io = ImGui::GetIO();
	ImVec2 sc = { io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f };

	static float cx_angle = 0.f;
	cx_angle += io.DeltaTime * 1.2f;
	if (cx_angle > 6.2831853f) cx_angle -= 6.2831853f;

	const float kInner = 5.f;
	const float kOuter = kInner + settings::aimbot::crosshair_line_length;
	const ImU32 kCol = IM_COL32(
		(int)(settings::aimbot::crosshair_color[0] * 255.f),
		(int)(settings::aimbot::crosshair_color[1] * 255.f),
		(int)(settings::aimbot::crosshair_color[2] * 255.f),
		(int)(settings::aimbot::crosshair_color[3] * 255.f));
	const ImU32 kShad = IM_COL32(0, 0, 0, 160);

	if (settings::aimbot::crosshair_bars) {
		for (int i = 0; i < 4; ++i) {
			float a = cx_angle + i * 1.5707963f;
			float ca = cosf(a), sa = sinf(a);
			ImVec2 p0 = { sc.x + ca * kInner, sc.y + sa * kInner };
			ImVec2 p1 = { sc.x + ca * kOuter, sc.y + sa * kOuter };
			bdl->AddLine({ p0.x + 1.f, p0.y + 1.f }, { p1.x + 1.f, p1.y + 1.f }, kShad, 2.f);
			bdl->AddLine(p0, p1, kCol, 1.5f);
		}
	}

	if (settings::aimbot::crosshair_dot) {
		bdl->AddCircleFilled(sc, settings::aimbot::crosshair_dot_size + 0.7f, kShad);
		bdl->AddCircleFilled(sc, settings::aimbot::crosshair_dot_size, kCol);
	}

	if (settings::aimbot::crosshair_label) {
		const char* kLabel = settings::aimbot::crosshair_label_text;
		ImVec2 tsz = ImGui::CalcTextSize(kLabel);
		ImVec2 tp = { sc.x - tsz.x * 0.5f, sc.y + kOuter + 6.f };
		bdl->AddText(nullptr, 11.f, { tp.x + 1.f, tp.y + 1.f }, kShad, kLabel);
		bdl->AddText(nullptr, 11.f, tp, IM_COL32(220, 220, 220, 200), kLabel);
	}
}

static void draw_snow()
{
	if (!settings::rage::snow_mode || !game::camera || !game::visengine.address)
		return;

	ImDrawList* draw = ImGui::GetBackgroundDrawList();
	ImGuiIO& io = ImGui::GetIO();
	const float dt = (std::min)(io.DeltaTime, 0.05f);
	const math::vector2 dimensions = game::visengine.get_dimensions();
	const math::matrix4 view = game::visengine.get_viewmatrix();
	const math::vector3 camera_position =
		memory->read<math::vector3>(game::camera + Offsets::Camera::Position);

	struct Flake
	{
		math::vector3 position{};
		float speed = 0.f;
		float size = 0.f;
		float drift = 0.f;
		float phase = 0.f;
		bool initialized = false;
	};

	static constexpr int kFlakeCount = 160;
	static Flake flakes[kFlakeCount]{};

	auto random_float = [](float minimum, float maximum) -> float
	{
		return minimum + (maximum - minimum) *
			(static_cast<float>(rand()) / static_cast<float>(RAND_MAX));
	};

	auto respawn = [&](Flake& flake)
	{
		// Spawn flakes in a 3D volume around and above the live camera position.
		flake.position.x = camera_position.x + random_float(-75.f, 75.f);
		flake.position.y = camera_position.y + random_float(20.f, 90.f);
		flake.position.z = camera_position.z + random_float(-75.f, 75.f);
		flake.speed = random_float(12.f, 28.f);
		flake.size = random_float(1.2f, 2.4f);
		flake.drift = random_float(1.5f, 5.f);
		flake.phase = random_float(0.f, 6.2831853f);
		flake.initialized = true;
	};

	for (int i = 0; i < kFlakeCount; ++i)
	{
		Flake& flake = flakes[i];
		if (!flake.initialized)
			respawn(flake);

		flake.phase += dt * 0.8f;
		flake.position.y -= flake.speed * dt;
		flake.position.x += cosf(flake.phase) * flake.drift * dt;
		flake.position.z += sinf(flake.phase) * flake.drift * dt;

		const float dx = flake.position.x - camera_position.x;
		const float dy = flake.position.y - camera_position.y;
		const float dz = flake.position.z - camera_position.z;
		const float distance_squared = dx * dx + dy * dy + dz * dz;

		// Recycle flakes that have fallen below or drifted too far from the camera.
		if (flake.position.y < camera_position.y - 12.f ||
			distance_squared > 140.f * 140.f)
		{
			respawn(flake);
			continue;
		}

		math::vector2 screen_position{};
		if (!game::visengine.world_to_screen(flake.position, screen_position, dimensions, view))
			continue;

		const float distance = sqrtf(distance_squared);
		const float perspective = 50.f / (std::max)(distance, 1.f);
		const float radius = (std::max)(0.65f, (std::min)(3.2f, flake.size * perspective));
		const float alpha = (std::max)(65.f, (std::min)(190.f, 210.f - distance * 1.1f));
		draw->AddCircleFilled(
			ImVec2(screen_position.x, screen_position.y),
			radius,
			IM_COL32(220, 235, 255, static_cast<int>(alpha)),
			6);
	}
}

void render_t::render_visuals()
{
	// ─── LOGIN GATE ─── must be FIRST
	if (!login::authenticated()) {
		overlay_set_interactive(detail->window, true);
		login::render();
		return;
	}

	const auto frame_start = std::chrono::steady_clock::now();
	auto stage_start = frame_start;

	custom_entities::update_containers();
	log_stall("custom_entities", ms_since(stage_start));

	stage_start = std::chrono::steady_clock::now();
	if (g_avatar_manager)
	{
		g_avatar_manager->update();
	}
	log_stall("avatar_manager", ms_since(stage_start));

	stage_start = std::chrono::steady_clock::now();
	radar::run();
	log_stall("radar", ms_since(stage_start));

	stage_start = std::chrono::steady_clock::now();
	esp::run();
	log_stall("esp", ms_since(stage_start));

	stage_start = std::chrono::steady_clock::now();
	rage::desync::render_visualizer();

	if (settings::aimbot::draw_fov && settings::aimbot::enabled)
	{
		draw_fov_circle(settings::aimbot::fov, settings::aimbot::fov_circle_colour, settings::aimbot::fov_outline_colour);
	}

	if (settings::silentaim::draw_fov && settings::silentaim::enabled)
	{
		draw_fov_circle(settings::silentaim::fov, settings::silentaim::fov_circle_colour, settings::silentaim::fov_outline_colour, settings::silentaim::attach_fov_to_target);
	}

	draw_custom_cursor();
	draw_silent_aim_target_dot();

	draw_target_warning_icon();

	if (settings::visuals::debug_wallcheck)
	{
		wallcheck->draw_debug();
	}

	static bool radar_wallcheck_cached = false;
	static auto last_cache_time = std::chrono::steady_clock::now();
	auto now = std::chrono::steady_clock::now();
	if (settings::visuals::radar_enabled)
	{
		bool should_cache = !radar_wallcheck_cached;
		if (!should_cache && std::chrono::duration_cast<std::chrono::seconds>(now - last_cache_time).count() > 5)
			should_cache = true;
		if (should_cache)
		{
			const auto cache_start = std::chrono::steady_clock::now();
			radar_wallcheck_cached = wallcheck->cache_workspace();
			last_cache_time = now;
			log_stall("wallcheck_cache", ms_since(cache_start));
		}
	}
	else
	{
		radar_wallcheck_cached = false;
	}

	stage_start = std::chrono::steady_clock::now();
	rage::draw_hit_tracers();
	log_stall("hit_tracers", ms_since(stage_start));

	stage_start = std::chrono::steady_clock::now();
	draw_watermark();
	draw_crosshair();
	draw_snow();
	log_stall("overlays", ms_since(stage_start));

	log_stall("visuals_total", ms_since(frame_start));

	// Navigation is integrated into the main menu sidebar; legacy floating topbar disabled.

	// Lightning bolt overlay — drawn every frame when enabled
	lighting::lightning::render();

	// Spotify pill: only visible when menu is closed (overlay passthrough mode)
	if (!running && spotify::enabled)
		spotify::render();
}
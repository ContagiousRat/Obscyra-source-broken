#include "config.h"
#include "../../settings.h"
#include "../keybind/keybind.h"
#include "../spotify/spotify.h"

namespace render_config_state { bool get_dex_enabled(); void set_dex_enabled(bool enabled); }
#include "../../ext/json/json.hpp"
#include <windows.h>
#include <shlobj.h>
#include <fstream>
#include <sstream>
#include <string.h>
#include <filesystem>
#include <imgui/imgui.h>

namespace config
{
	template <typename T>
	static void apply_snapshot_value(const nlohmann::json& snapshot, const char* key, T& target)
	{
		try
		{
			auto it = snapshot.find(key);
			if (it != snapshot.end() && !it->is_null())
				it->get_to(target);
		}
		catch (...)
		{
			// Ignore an invalid individual field and continue restoring the rest
			// of the config rather than aborting the entire feature snapshot.
		}
	}
	static void reset_saved_feature_toggles()
	{
		// Begin each load with every config-managed toggle disabled.
		// The selected config then restores only values it saved as true.
		settings::aimbot::enabled = false;
		settings::aimbot::air_part_enabled = false;
		settings::aimbot::use_fov = false;
		settings::aimbot::draw_fov = false;
		settings::aimbot::smoothing = false;
		settings::aimbot::enable_prediction = false;
		settings::aimbot::air_prediction_enabled = false;
		settings::aimbot::teamcheck = false;
		settings::aimbot::knock_check = false;
		settings::aimbot::sticky_aim = false;
		settings::aimbot::visible_check = false;
		settings::aimbot::health_check_enabled = false;
		settings::aimbot::triggerbot::enabled = false;
		settings::aimbot::triggerbot::max_distance_enabled = false;
		settings::aimbot::triggerbot::wallcheck = false;
		settings::aimbot::offset_enabled = false;
		settings::aimbot::crosshair = false;
		settings::aimbot::crosshair_dot = false;
		settings::aimbot::crosshair_bars = false;
		settings::aimbot::crosshair_label = false;
		settings::rage::autokill::enabled = false;
		settings::rage::infiniteshot::enabled = false;
		settings::rage::hitsounds = false;
		settings::rage::rapidfire = false;
		settings::rage::fling = false;
		settings::rage::noclip = false;
		settings::rage::hit_tracers = false;
		settings::rage::snow_mode = false;
		settings::rage::hipheight::enabled = false;
		settings::rage::hitbox_expander::enabled = false;
		settings::rage::hitbox_expander::knock_check = false;
		settings::rage::spin360::enabled = false;
		settings::rage::playerlist::enabled = false;
		settings::desync::enabled = false;
		settings::desync::visualizer::enabled = false;
		settings::desync::visualizer::pulse = false;
		settings::magicbullet::enabled = false;
		settings::custom_entities::show_custom_entities = false;
		settings::custom_entities::auto_refresh = false;
		settings::silentaim::enabled = false;
		settings::silentaim::use_fov = false;
		settings::silentaim::draw_fov = false;
		settings::silentaim::attach_fov_to_target = false;
		settings::silentaim::enable_prediction = false;
		settings::silentaim::sticky_aim = false;
		settings::silentaim::auto_switch = false;
		settings::silentaim::spoof_mouse = false;
		settings::silentaim::use_aimbot_target = false;
		settings::silentaim::teamcheck = false;
		settings::silentaim::guncheck = false;
		settings::silentaim::knock_check = false;
		settings::silentaim::health_check_enabled = false;
		settings::silentaim::hitchance_enabled = false;
		settings::silentaim::draw_target_dot = false;
		settings::silentaim::draw_snap_line = false;
		settings::silentaim::wallbang_enabled = false;
		settings::silentaim::triggerbot::enabled = false;
		settings::silentaim::triggerbot::max_distance_enabled = false;
		settings::silentaim::triggerbot::wallcheck = false;
		settings::visuals::radar_enabled = false;
		settings::visuals::enable_enemies = false;
		settings::visuals::enable_client = false;
		settings::visuals::esp_preview = false;
		settings::visuals::box = false;
		settings::visuals::box_fill = false;
		settings::visuals::name = false;
		settings::visuals::blend = false;
		settings::visuals::avatar = false;
		settings::visuals::healthbar = false;
		settings::visuals::health_based_healthbar = false;
		settings::visuals::gradient_healthbar = false;
		settings::visuals::health_percent = false;
		settings::visuals::armorbar = false;
		settings::visuals::distance = false;
		settings::visuals::tool = false;
		settings::visuals::local_player = false;
		settings::visuals::chams = false;
		settings::visuals::chams_fill_enabled = false;
		settings::visuals::chams_outline_enabled = false;
		settings::visuals::target_warning_icon = false;
		settings::visuals::flags = false;
		settings::visuals::client_box = false;
		settings::visuals::client_box_fill = false;
		settings::visuals::client_name = false;
		settings::visuals::client_avatar = false;
		settings::visuals::client_healthbar = false;
		settings::visuals::client_health_percent = false;
		settings::visuals::client_armorbar = false;
		settings::visuals::client_distance = false;
		settings::visuals::client_tool = false;
		settings::visuals::client_chams = false;
		settings::visuals::client_flags = false;
		settings::visuals::client_blend = false;
		settings::visuals::client_gradient_healthbar = false;
		settings::visuals::client_skeleton = false;
		settings::visuals::client_skeleton_outline = false;
		settings::visuals::client_headdot = false;
		settings::visuals::client_headdot_fill = false;
		settings::visuals::client_headdot_outline = false;
		settings::visuals::client_offscreen_arrows = false;
		settings::visuals::client_water_ripple = false;
		settings::visuals::client_actual_chams = false;
		settings::visuals::client_glow = false;
		settings::visuals::client_native_chams = false;
		settings::visuals::client_native_chams_glow = false;
		settings::visuals::client_highlight_chams_enabled = false;
		settings::visuals::client_highlight_chams_outline_enabled = false;
		settings::visuals::client_highlight_chams_through_walls = false;
		settings::visuals::client_chams_fill_enabled = false;
		settings::visuals::client_chams_outline_enabled = false;
		settings::visuals::client_radar_enabled = false;
		settings::visuals::client_target_warning_icon = false;
		settings::visuals::client_headless = false;
		settings::visuals::client_korblox = false;
		settings::visuals::debug_wallcheck = false;
		settings::visuals::view_hitbox = false;
		settings::visuals::knock_check = false;
		settings::visuals::teamcheck = false;
		settings::visuals::use_team_color = false;
		settings::visuals::ignore_whitelisted = false;
		settings::visuals::max_distance_enabled = false;
		settings::visuals::mm2_esp = false;
		settings::visuals::hit_tracers_enabled = false;
		settings::visuals::tracer = false;
		settings::visuals::tracer_outline = false;
		settings::visuals::client_tracer = false;
		settings::visuals::client_tracer_outline = false;
		settings::visuals::skeleton = false;
		settings::visuals::skeleton_outline = false;
		settings::visuals::headdot = false;
		settings::visuals::headdot_fill = false;
		settings::visuals::headdot_outline = false;
		settings::visuals::offscreen_arrows = false;
		settings::visuals::water_ripple = false;
		settings::visuals::actual_chams = false;
		settings::visuals::glow = false;
		settings::visuals::native_chams = false;
		settings::visuals::native_chams_glow = false;
		settings::visuals::highlight_chams_enabled = false;
		settings::visuals::highlight_chams_outline_enabled = false;
		settings::visuals::highlight_chams_through_walls = false;
		settings::visuals::highlight_chams_teammates = false;
		settings::visuals::lightning::enabled = false;
		settings::visuals::sky_shader = false;
		settings::movement::speedhack::enabled = false;
		settings::movement::jumphack::enabled = false;
		settings::movement::nojumpcooldown::enabled = false;
		settings::movement::bhop::enabled = false;
		settings::movement::flyhack::enabled = false;
		settings::movement::tickrate::enabled = false;
		settings::movement::orbit::enabled = false;
		settings::movement::orbit::spectate_target = false;
		settings::movement::orbit::randomize = false;
		settings::movement::gravity::enabled = false;
		settings::movement::freecam::enabled = false;
		settings::lighting::fog::enabled = false;
		settings::lighting::shadows::disable = false;
		settings::lighting::clocktime::enabled = false;
		settings::lighting::skybox::enabled = false;
		settings::lighting::exposure::enabled = false;
		settings::lighting::ambient::enabled = false;
		settings::exploits::antiafk::enabled = false;
		settings::exploits::freezeplayer::enabled = false;
		settings::cilent::fpscaps::enabled = false;
		settings::troll::animchanger = false;
		settings::npc::esp_enabled = false;
		settings::npc::esp_box = false;
		settings::npc::esp_skeleton = false;
		settings::npc::esp_names = false;
		settings::npc::aimbot_enabled = false;
		settings::misc::name_spoofer = false;
		settings::misc::sensitivity_enabled = false;
		settings::misc::camera_fov::enabled = false;
		settings::skinchanger::enabled = false;
		settings::skinchanger::auto_reapply = false;
		settings::skinchanger::bone_claw_rifle = false;
		settings::skinchanger::crystal_scythe = false;
		settings::ui::watermark = false;
		settings::watermark::show_cheat_name = false;
		settings::watermark::show_display_name = false;
		settings::watermark::show_username = false;
		settings::watermark::show_fps = false;
		settings::watermark::show_server_ip = false;
		settings::watermark::rainbow = false;
		settings::watermark::pos_initialized = false;
		spotify::enabled = false;
		render_config_state::set_dex_enabled(false);
	}

	std::string get_config_directory()
	{
		return "configs";
	}

	std::string get_config_path(const std::string& name)
	{
		std::string dir = get_config_directory();
		if (dir.empty())
			return "";

		std::string filename = name;
		if (filename.find(".json") == std::string::npos)
			filename += ".json";

		return dir + "\\" + filename;
	}

	bool ensure_config_directory()
	{
		std::string dir = get_config_directory();
		if (dir.empty())
			return false;

		try
		{
			(void)std::filesystem::create_directories(dir);
			return true;
		}
		catch (...)
		{
			return false;
		}
	}

	std::vector<config_info_t> get_config_list()
	{
		std::vector<config_info_t> configs;
		std::string dir = get_config_directory();

		if (dir.empty() || !std::filesystem::exists(dir))
			return configs;

		try
		{
			for (const auto& entry : std::filesystem::directory_iterator(dir))
			{
				if (entry.is_regular_file() && entry.path().extension() == ".json")
				{
					// Internal rolling autosave is not a user-selectable preset.
					if (entry.path().stem().string() == "__autosave")
						continue;
					config_info_t info;
					info.name = entry.path().stem().string();
					info.path = entry.path().string();
					configs.push_back(info);
				}
			}
		}
		catch (...)
		{
		}

		return configs;
	}

	static void write_color(std::ostringstream& ss, const char* name, const float col[4])
	{
		ss << "    \"" << name << "\": [" << col[0] << ", " << col[1] << ", " << col[2] << ", " << col[3] << "],\n";
	}

	static std::string extract_section(const std::string& json, const char* section_name)
	{
		std::string search = "\"" + std::string(section_name) + "\": {";
		size_t start = json.find(search);
		if (start == std::string::npos)
			return "";

		start = json.find("{", start);
		if (start == std::string::npos)
			return "";

		int depth = 0;
		size_t pos = start;
		for (; pos < json.length(); pos++)
		{
			if (json[pos] == '{')
				depth++;
			else if (json[pos] == '}')
			{
				depth--;
				if (depth == 0)
					break;
			}
		}

		if (pos < json.length())
			return json.substr(start, pos - start + 1);
		return "";
	}

	static void read_color(const std::string& json, const char* name, float col[4])
	{
		std::string search = "\"" + std::string(name) + "\": [";
		size_t pos = json.find(search);
		if (pos != std::string::npos)
		{
			pos += search.length();
			size_t end = json.find("]", pos);
			if (end != std::string::npos)
			{
				std::string values = json.substr(pos, end - pos);
				sscanf_s(values.c_str(), "%f, %f, %f, %f", &col[0], &col[1], &col[2], &col[3]);
			}
		}
	}

	static void write_float(std::ostringstream& ss, const char* name, float value)
	{
		ss << "    \"" << name << "\": " << value << ",\n";
	}

	static float read_float(const std::string& json, const char* name, float default_value)
	{
		std::string search = "\"" + std::string(name) + "\": ";
		size_t pos = json.find(search);
		if (pos != std::string::npos)
		{
			pos += search.length();
			size_t end = json.find_first_of(",\n}", pos);
			if (end != std::string::npos)
			{
				std::string value = json.substr(pos, end - pos);
				while (!value.empty() && (value.front() == ' ' || value.front() == '\t')) (void)value.erase(0, 1);
				while (!value.empty() && (value.back() == ' ' || value.back() == '\t')) value.pop_back();
				if (!value.empty())
					return static_cast<float>(atof(value.c_str()));
			}
		}
		return default_value;
	}

	static void write_int(std::ostringstream& ss, const char* name, int value)
	{
		ss << "    \"" << name << "\": " << value << ",\n";
	}

	static int read_int(const std::string& json, const char* name, int default_value)
	{
		std::string search = "\"" + std::string(name) + "\": ";
		size_t pos = json.find(search);
		if (pos != std::string::npos)
		{
			pos += search.length();
			size_t end = json.find_first_of(",\n}", pos);
			if (end != std::string::npos)
			{
				std::string value = json.substr(pos, end - pos);
				while (!value.empty() && (value.front() == ' ' || value.front() == '\t')) (void)value.erase(0, 1);
				while (!value.empty() && (value.back() == ' ' || value.back() == '\t')) value.pop_back();
				if (!value.empty())
					return atoi(value.c_str());
			}
		}
		return default_value;
	}

	static void write_bool(std::ostringstream& ss, const char* name, bool value)
	{
		ss << "    \"" << name << "\": " << (value ? "true" : "false") << ",\n";
	}

	static bool read_bool(const std::string& json, const char* name, bool default_value)
	{
		std::string search = "\"" + std::string(name) + "\": ";
		size_t pos = json.find(search);
		if (pos != std::string::npos)
		{
			pos += search.length();
			std::string value = json.substr(pos, 4);
			if (value.find("true") == 0)
				return true;
			if (value.find("false") == 0)
				return false;
		}
		return default_value;
	}

	static void write_string(std::ostringstream& ss, const char* name, const char* value)
	{
		ss << "    \"" << name << "\": \"" << value << "\",\n";
	}

	static std::string read_string(const std::string& json, const char* name, const std::string& default_value)
	{
		std::string search = "\"" + std::string(name) + "\": \"";
		size_t pos = json.find(search);
		if (pos != std::string::npos)
		{
			pos += search.length();
			size_t end = json.find("\"", pos);
			if (end != std::string::npos)
			{
				return json.substr(pos, end - pos);
			}
		}
		return default_value;
	}

	static int key_name_to_code(const std::string& key_name)
	{
		for (int i = 0; i < keybind::key_count; i++)
		{
			if (keybind::key_names[i].name && std::string(keybind::key_names[i].name) == key_name)
			{
				return keybind::key_names[i].value;
			}
		}
		return 0;
	}

	bool save_config(const std::string& name)
	{
		if (!ensure_config_directory())
			return false;

		std::string path = get_config_path(name);
		if (path.empty())
			return false;

		std::ostringstream ss;
		ss << "{\n";

		ss << "  \"menu\": {\n";
		// Only the internal autosave owns Settings-tab preferences.
		if (name == "__autosave")
		{
			write_string(ss, "menu_keybind", keybind::get_key_name(settings::menu::menu_keybind));
			write_bool(ss, "watermark", settings::menu::watermark);
			write_bool(ss, "streamproof", settings::menu::streamproof);
			write_bool(ss, "vsync", settings::menu::vsync);
			write_bool(ss, "performance_mode", settings::menu::performance_mode);
			write_bool(ss, "fps_cap_enabled", settings::cilent::fpscaps::enabled);
		}
		ss << "  },\n";

		ss << "  \"aimbot\": {\n";
		write_bool(ss, "enabled", settings::aimbot::enabled);
		write_int(ss, "keybind", settings::aimbot::keybind);
		write_int(ss, "activation_mode", settings::aimbot::activation_mode);
		write_int(ss, "mode", settings::aimbot::mode);
		write_int(ss, "target_part", settings::aimbot::target_part);
		write_float(ss, "fov", settings::aimbot::fov);
		write_bool(ss, "use_fov", settings::aimbot::use_fov);
		write_bool(ss, "draw_fov", settings::aimbot::draw_fov);
		write_color(ss, "fov_circle_colour", settings::aimbot::fov_circle_colour);
		write_color(ss, "fov_outline_colour", settings::aimbot::fov_outline_colour);
		write_bool(ss, "smoothing", settings::aimbot::smoothing);
		write_float(ss, "smoothingx", settings::aimbot::smoothingx);
		write_float(ss, "smoothingy", settings::aimbot::smoothingy);
		write_int(ss, "smoothing_style", settings::aimbot::smoothing_style);
		write_bool(ss, "enable_prediction", settings::aimbot::enable_prediction);
		write_float(ss, "prediction_x", settings::aimbot::prediction_x);
		write_float(ss, "prediction_y", settings::aimbot::prediction_y);
		write_bool(ss, "air_part_enabled", settings::aimbot::air_part_enabled);
		write_int(ss, "air_part", settings::aimbot::air_part);
		write_bool(ss, "air_prediction_enabled", settings::aimbot::air_prediction_enabled);
		write_float(ss, "air_prediction_x", settings::aimbot::air_prediction_x);
		write_float(ss, "air_prediction_y", settings::aimbot::air_prediction_y);
		write_bool(ss, "teamcheck", settings::aimbot::teamcheck);
		write_bool(ss, "knock_check", settings::aimbot::knock_check);
		write_bool(ss, "sticky_aim", settings::aimbot::sticky_aim);
		write_bool(ss, "health_check_enabled", settings::aimbot::health_check_enabled);
		write_float(ss, "min_health", settings::aimbot::min_health);
		write_bool(ss, "triggerbot_enabled", settings::aimbot::triggerbot::enabled);
		write_int(ss, "triggerbot_keybind", settings::aimbot::triggerbot::keybind);
		write_int(ss, "triggerbot_activation_mode", settings::aimbot::triggerbot::activation_mode);
		write_int(ss, "triggerbot_fire_mode", settings::aimbot::triggerbot::fire_mode);
		write_float(ss, "triggerbot_clicks_per_second", settings::aimbot::triggerbot::clicks_per_second);
		write_float(ss, "triggerbot_hold_duration", settings::aimbot::triggerbot::hold_duration);
		write_float(ss, "triggerbot_reaction_ms", settings::aimbot::triggerbot::reaction_ms);
		write_bool(ss, "triggerbot_max_distance_enabled", settings::aimbot::triggerbot::max_distance_enabled);
		write_float(ss, "triggerbot_max_distance", settings::aimbot::triggerbot::max_distance);
		write_bool(ss, "triggerbot_wallcheck", settings::aimbot::triggerbot::wallcheck);
		ss << "  },\n";

		ss << "  \"silentaim\": {\n";
		write_bool(ss, "enabled", settings::silentaim::enabled);
		write_int(ss, "keybind", settings::silentaim::keybind);
		write_int(ss, "activation_mode", settings::silentaim::activation_mode);
		write_int(ss, "target_part", settings::silentaim::target_part);
		write_float(ss, "fov", settings::silentaim::fov);
		write_bool(ss, "use_fov", settings::silentaim::use_fov);
		write_bool(ss, "draw_fov", settings::silentaim::draw_fov);
		write_bool(ss, "attach_fov_to_target", settings::silentaim::attach_fov_to_target);
		write_color(ss, "fov_circle_colour", settings::silentaim::fov_circle_colour);
		write_color(ss, "fov_outline_colour", settings::silentaim::fov_outline_colour);
		write_bool(ss, "enable_prediction", settings::silentaim::enable_prediction);
		write_float(ss, "prediction_x", settings::silentaim::prediction_x);
		write_float(ss, "prediction_y", settings::silentaim::prediction_y);
		write_bool(ss, "sticky_aim", settings::silentaim::sticky_aim);
		write_bool(ss, "auto_switch", settings::silentaim::auto_switch);
		write_bool(ss, "spoof_mouse", settings::silentaim::spoof_mouse);
		write_bool(ss, "use_aimbot_target", settings::silentaim::use_aimbot_target);
		write_bool(ss, "teamcheck", settings::silentaim::teamcheck);
		write_bool(ss, "guncheck", settings::silentaim::guncheck);
		write_bool(ss, "knock_check", settings::silentaim::knock_check);
		write_int(ss, "priorities", settings::silentaim::priorities);
		write_bool(ss, "health_check_enabled", settings::silentaim::health_check_enabled);
		write_float(ss, "min_health", settings::silentaim::min_health);
		write_bool(ss, "hitchance_enabled", settings::silentaim::hitchance_enabled);
		write_float(ss, "hitchance", settings::silentaim::hitchance);
		write_bool(ss, "draw_target_dot", settings::silentaim::draw_target_dot);
		write_color(ss, "target_dot_color", settings::silentaim::target_dot_color);
		write_float(ss, "target_dot_size", settings::silentaim::target_dot_size);
		write_bool(ss, "triggerbot_enabled", settings::silentaim::triggerbot::enabled);
		write_int(ss, "triggerbot_keybind", settings::silentaim::triggerbot::keybind);
		write_int(ss, "triggerbot_activation_mode", settings::silentaim::triggerbot::activation_mode);
		write_int(ss, "triggerbot_fire_mode", settings::silentaim::triggerbot::fire_mode);
		write_float(ss, "triggerbot_clicks_per_second", settings::silentaim::triggerbot::clicks_per_second);
		write_float(ss, "triggerbot_hold_duration", settings::silentaim::triggerbot::hold_duration);
		write_float(ss, "triggerbot_reaction_ms", settings::silentaim::triggerbot::reaction_ms);
		write_bool(ss, "triggerbot_max_distance_enabled", settings::silentaim::triggerbot::max_distance_enabled);
		write_float(ss, "triggerbot_max_distance", settings::silentaim::triggerbot::max_distance);
		write_bool(ss, "triggerbot_wallcheck", settings::silentaim::triggerbot::wallcheck);
		ss << "  },\n";

		ss << "  \"rage\": {\n";
		// The visible "Combat Teleport" checkbox is backed by autokill::enabled.
		// Store it in the legacy rage section as well as feature_snapshot so older
		// config-loading paths and existing presets restore the same toggle.
		write_bool(ss, "combat_teleport_enabled", settings::rage::autokill::enabled);
		write_int(ss, "combat_teleport_keybind", settings::rage::autokill::keybind);
		write_int(ss, "combat_teleport_activation_mode", settings::rage::autokill::activation_mode);
		write_bool(ss, "hitsounds", settings::rage::hitsounds);
		write_int(ss, "hitsound_type", settings::rage::hitsound_type);
		write_bool(ss, "rapidfire", settings::rage::rapidfire);
		write_bool(ss, "hipheight_enabled", settings::rage::hipheight::enabled);
		write_float(ss, "hipheight_height", settings::rage::hipheight::height);
		write_bool(ss, "spin360_enabled", settings::rage::spin360::enabled);
		write_float(ss, "spin360_speed", settings::rage::spin360::speed);
		write_int(ss, "spin360_keybind", settings::rage::spin360::keybind);
		write_int(ss, "spin360_activation_mode", settings::rage::spin360::activation_mode);
		write_bool(ss, "desync_enabled", settings::desync::enabled);
		write_int(ss, "desync_keybind", settings::desync::keybind);
		write_int(ss, "desync_keybind_mode", settings::desync::keybind_mode);
		write_bool(ss, "desync_visualizer_enabled", settings::desync::visualizer::enabled);
		write_color(ss, "desync_visualizer_color", settings::desync::visualizer::color);
		write_float(ss, "desync_visualizer_thickness", settings::desync::visualizer::thickness);
		write_bool(ss, "desync_visualizer_pulse", settings::desync::visualizer::pulse);
		write_bool(ss, "magicbullet_enabled", settings::magicbullet::enabled);
		write_int(ss, "magicbullet_keybind", settings::magicbullet::keybind);
		write_int(ss, "magicbullet_activation_mode", settings::magicbullet::activation_mode);
		write_int(ss, "magicbullet_target_source", settings::magicbullet::target_source);
		write_float(ss, "magicbullet_offset_distance", settings::magicbullet::offset_distance);
		write_int(ss, "magicbullet_hold_ms", settings::magicbullet::hold_ms);
		write_int(ss, "magicbullet_tp_iterations", settings::magicbullet::tp_iterations);
		write_bool(ss, "nojumpcooldown", settings::movement::nojumpcooldown::enabled);
		ss << "  },\n";

		ss << "  \"visuals\": {\n";
		write_bool(ss, "enable_enemies", settings::visuals::enable_enemies);
		write_bool(ss, "enable_client", settings::visuals::enable_client);
		write_bool(ss, "use_team_color", settings::visuals::use_team_color);
		write_bool(ss, "mm2_esp", settings::visuals::mm2_esp);
		write_bool(ss, "box", settings::visuals::box);
		write_int(ss, "box_type", settings::visuals::box_type);
		write_color(ss, "box_color", settings::visuals::box_color);
		write_bool(ss, "box_fill", settings::visuals::box_fill);
		write_color(ss, "box_fill_color", settings::visuals::box_fill_color);
		write_bool(ss, "name", settings::visuals::name);
		write_int(ss, "name_type", settings::visuals::name_type);
		write_int(ss, "name_display_type", settings::visuals::name_display_type);
		write_color(ss, "name_color", settings::visuals::name_color);
		write_bool(ss, "healthbar", settings::visuals::healthbar);
		write_color(ss, "healthbar_color", settings::visuals::healthbar_color);
		write_bool(ss, "health_based_healthbar", settings::visuals::health_based_healthbar);
		write_bool(ss, "health_percent", settings::visuals::health_percent);
		write_color(ss, "health_percent_color", settings::visuals::health_percent_color);
		write_bool(ss, "armorbar", settings::visuals::armorbar);
		write_color(ss, "armorbar_color", settings::visuals::armorbar_color);
		write_bool(ss, "distance", settings::visuals::distance);
		write_int(ss, "distance_measurement", settings::visuals::distance_measurement);
		write_color(ss, "distance_color", settings::visuals::distance_color);
		write_bool(ss, "tool", settings::visuals::tool);
		write_color(ss, "tool_color", settings::visuals::tool_color);
		write_int(ss, "esp_font", settings::visuals::esp_font);
		write_bool(ss, "local_player", settings::visuals::local_player);
		write_bool(ss, "chams", settings::visuals::chams);
		write_int(ss, "chams_type", settings::visuals::chams_type);
		write_color(ss, "chams_fill_color", settings::visuals::chams_fill_color);
		write_color(ss, "chams_outline_color", settings::visuals::chams_outline_color);
		write_bool(ss, "chams_fill_enabled", settings::visuals::chams_fill_enabled);
		write_bool(ss, "chams_outline_enabled", settings::visuals::chams_outline_enabled);
		write_bool(ss, "highlight_chams_enabled", settings::visuals::highlight_chams_enabled);
		write_color(ss, "highlight_chams_fill_color", settings::visuals::highlight_chams_fill_color);
		write_color(ss, "highlight_chams_outline_color", settings::visuals::highlight_chams_outline_color);
		write_bool(ss, "highlight_chams_outline_enabled", settings::visuals::highlight_chams_outline_enabled);
		write_bool(ss, "highlight_chams_through_walls", settings::visuals::highlight_chams_through_walls);
		write_bool(ss, "highlight_chams_teammates", settings::visuals::highlight_chams_teammates);
		write_bool(ss, "target_warning_icon", settings::visuals::target_warning_icon);
		write_float(ss, "target_warning_icon_size", settings::visuals::target_warning_icon_size);
		write_bool(ss, "flags", settings::visuals::flags);
		write_color(ss, "flags_state_colour", settings::visuals::flags_state_colour);
		write_bool(ss, "blend", settings::visuals::blend);
		write_color(ss, "colorblend_start", settings::visuals::name_color_blend_start);
		write_color(ss, "colorblend_end", settings::visuals::name_color_blend_end);
		write_bool(ss, "client_box", settings::visuals::client_box);
		write_color(ss, "client_box_color", settings::visuals::client_box_color);
		write_bool(ss, "client_box_fill", settings::visuals::client_box_fill);
		write_color(ss, "client_box_fill_color", settings::visuals::client_box_fill_color);
		write_bool(ss, "client_name", settings::visuals::client_name);
		write_bool(ss, "client_avatar", settings::visuals::client_avatar);
		write_color(ss, "client_name_color", settings::visuals::client_name_color);
		write_bool(ss, "client_healthbar", settings::visuals::client_healthbar);
		write_color(ss, "client_healthbar_color", settings::visuals::client_healthbar_color);
		write_bool(ss, "client_health_percent", settings::visuals::client_health_percent);
		write_color(ss, "client_health_percent_color", settings::visuals::client_health_percent_color);
		write_bool(ss, "client_armorbar", settings::visuals::client_armorbar);
		write_color(ss, "client_armorbar_color", settings::visuals::client_armorbar_color);
		write_bool(ss, "client_distance", settings::visuals::client_distance);
		write_color(ss, "client_distance_color", settings::visuals::client_distance_color);
		write_bool(ss, "client_tool", settings::visuals::client_tool);
		write_color(ss, "client_tool_color", settings::visuals::client_tool_color);
		write_bool(ss, "client_chams", settings::visuals::client_chams);
		write_color(ss, "client_chams_fill_color", settings::visuals::client_chams_fill_color);
		write_color(ss, "client_chams_outline_color", settings::visuals::client_chams_outline_color);
		write_bool(ss, "client_flags", settings::visuals::client_flags);
		write_color(ss, "client_flags_state_colour", settings::visuals::client_flags_state_colour);
		write_bool(ss, "client_headless", settings::visuals::client_headless);
		write_bool(ss, "client_korblox", settings::visuals::client_korblox);
		write_bool(ss, "debug_wallcheck", settings::visuals::debug_wallcheck);
		write_bool(ss, "view_hitbox", settings::visuals::view_hitbox);
		write_color(ss, "view_hitbox_color", settings::visuals::view_hitbox_color);
		write_float(ss, "fade_in_speed", settings::visuals::fade_in_speed);
		write_float(ss, "fade_out_speed", settings::visuals::fade_out_speed);
		ss << "  },\n";

		ss << "  \"movement\": {\n";
		ss << "    \"speedhack\": {\n";
		write_bool(ss, "enabled", settings::movement::speedhack::enabled);
		write_int(ss, "mode", settings::movement::speedhack::mode);
		write_float(ss, "speed", settings::movement::speedhack::speed);
		write_int(ss, "keybind", settings::movement::speedhack::keybind);
		write_int(ss, "activation_mode", settings::movement::speedhack::activation_mode);
		ss << "    },\n";
		ss << "    \"jumphack\": {\n";
		write_bool(ss, "enabled", settings::movement::jumphack::enabled);
		write_float(ss, "value", settings::movement::jumphack::value);
		write_int(ss, "keybind", settings::movement::jumphack::keybind);
		write_int(ss, "activation_mode", settings::movement::jumphack::activation_mode);
		ss << "    },\n";
		ss << "    \"flyhack\": {\n";
		write_bool(ss, "enabled", settings::movement::flyhack::enabled);
		write_int(ss, "mode", settings::movement::flyhack::mode);
		write_float(ss, "speed", settings::movement::flyhack::speed);
		write_int(ss, "keybind", settings::movement::flyhack::keybind);
		write_int(ss, "activation_mode", settings::movement::flyhack::activation_mode);
		ss << "    },\n";
		ss << "    \"tickrate\": {\n";
		write_bool(ss, "enabled", settings::movement::tickrate::enabled);
		write_float(ss, "value", settings::movement::tickrate::value);
		ss << "    },\n";
		ss << "    \"orbit\": {\n";
		write_bool(ss, "enabled", settings::movement::orbit::enabled);
		write_int(ss, "orbit_type", settings::movement::orbit::orbit_type);
		write_float(ss, "speed", settings::movement::orbit::speed);
		write_float(ss, "radius", settings::movement::orbit::radius);
		write_float(ss, "height_offset", settings::movement::orbit::height_offset);
		write_bool(ss, "spectate_target", settings::movement::orbit::spectate_target);
		ss << "    }\n";
		ss << "  },\n";

		ss << "  \"exploits\": {\n";
		ss << "    \"antiafk\": {\n";
		write_bool(ss, "enabled", settings::exploits::antiafk::enabled);
		ss << "    },\n";
		ss << "    \"freezeplayer\": {\n";
		write_bool(ss, "enabled", settings::exploits::freezeplayer::enabled);
		write_int(ss, "keybind", settings::exploits::freezeplayer::keybind);
		write_int(ss, "activation_mode", settings::exploits::freezeplayer::activation_mode);
		ss << "    }\n";
		ss << "  },\n";

		ss << "  \"lighting\": {\n";
		ss << "    \"fog\": {\n";
		write_bool(ss, "enabled", settings::lighting::fog::enabled);
		write_float(ss, "fog_start", settings::lighting::fog::fog_start);
		write_float(ss, "fog_end", settings::lighting::fog::fog_end);
		write_float(ss, "fog_r", settings::lighting::fog::fog_r);
		write_float(ss, "fog_g", settings::lighting::fog::fog_g);
		write_float(ss, "fog_b", settings::lighting::fog::fog_b);
		ss << "    },\n";
		ss << "    \"exposure\": {\n";
		write_bool(ss, "enabled", settings::lighting::exposure::enabled);
		write_float(ss, "value", settings::lighting::exposure::exposure);
		ss << "    },\n";
		ss << "    \"shadows\": {\n";
		write_bool(ss, "disable", settings::lighting::shadows::disable);
		ss << "    },\n";
		ss << "    \"clocktime\": {\n";
		write_bool(ss, "enabled", settings::lighting::clocktime::enabled);
		write_float(ss, "clock_time", settings::lighting::clocktime::clock_time);
		ss << "    }\n";
		ss << "  },\n";

		// Complete feature snapshot, excluding UI preferences and theme.
		nlohmann::json feature_snapshot = nlohmann::json::object();
		feature_snapshot["settings::aimbot::enabled"] = settings::aimbot::enabled;
		feature_snapshot["settings::aimbot::keybind"] = settings::aimbot::keybind;
		feature_snapshot["settings::aimbot::activation_mode"] = settings::aimbot::activation_mode;
		feature_snapshot["settings::aimbot::mode"] = settings::aimbot::mode;
		feature_snapshot["settings::aimbot::target_part"] = settings::aimbot::target_part;
		feature_snapshot["settings::aimbot::air_part_enabled"] = settings::aimbot::air_part_enabled;
		feature_snapshot["settings::aimbot::air_part"] = settings::aimbot::air_part;
		feature_snapshot["settings::aimbot::fov"] = settings::aimbot::fov;
		feature_snapshot["settings::aimbot::use_fov"] = settings::aimbot::use_fov;
		feature_snapshot["settings::aimbot::draw_fov"] = settings::aimbot::draw_fov;
		feature_snapshot["settings::aimbot::fov_circle_colour"] = nlohmann::json::array();
		for (const auto value : settings::aimbot::fov_circle_colour) feature_snapshot["settings::aimbot::fov_circle_colour"].push_back(value);
		feature_snapshot["settings::aimbot::fov_outline_colour"] = nlohmann::json::array();
		for (const auto value : settings::aimbot::fov_outline_colour) feature_snapshot["settings::aimbot::fov_outline_colour"].push_back(value);
		feature_snapshot["settings::aimbot::smoothing"] = settings::aimbot::smoothing;
		feature_snapshot["settings::aimbot::smoothingx"] = settings::aimbot::smoothingx;
		feature_snapshot["settings::aimbot::smoothingy"] = settings::aimbot::smoothingy;
		feature_snapshot["settings::aimbot::enable_prediction"] = settings::aimbot::enable_prediction;
		feature_snapshot["settings::aimbot::prediction_x"] = settings::aimbot::prediction_x;
		feature_snapshot["settings::aimbot::prediction_y"] = settings::aimbot::prediction_y;
		feature_snapshot["settings::aimbot::air_prediction_enabled"] = settings::aimbot::air_prediction_enabled;
		feature_snapshot["settings::aimbot::air_prediction_x"] = settings::aimbot::air_prediction_x;
		feature_snapshot["settings::aimbot::air_prediction_y"] = settings::aimbot::air_prediction_y;
		feature_snapshot["settings::aimbot::smoothing_style"] = settings::aimbot::smoothing_style;
		feature_snapshot["settings::aimbot::teamcheck"] = settings::aimbot::teamcheck;
		feature_snapshot["settings::aimbot::knock_check"] = settings::aimbot::knock_check;
		feature_snapshot["settings::aimbot::sticky_aim"] = settings::aimbot::sticky_aim;
		feature_snapshot["settings::aimbot::visible_check"] = settings::aimbot::visible_check;
		feature_snapshot["settings::aimbot::health_check_enabled"] = settings::aimbot::health_check_enabled;
		feature_snapshot["settings::aimbot::min_health"] = settings::aimbot::min_health;
		feature_snapshot["settings::aimbot::triggerbot::enabled"] = settings::aimbot::triggerbot::enabled;
		feature_snapshot["settings::aimbot::triggerbot::keybind"] = settings::aimbot::triggerbot::keybind;
		feature_snapshot["settings::aimbot::triggerbot::activation_mode"] = settings::aimbot::triggerbot::activation_mode;
		feature_snapshot["settings::aimbot::triggerbot::fire_mode"] = settings::aimbot::triggerbot::fire_mode;
		feature_snapshot["settings::aimbot::triggerbot::clicks_per_second"] = settings::aimbot::triggerbot::clicks_per_second;
		feature_snapshot["settings::aimbot::triggerbot::hold_duration"] = settings::aimbot::triggerbot::hold_duration;
		feature_snapshot["settings::aimbot::triggerbot::reaction_ms"] = settings::aimbot::triggerbot::reaction_ms;
		feature_snapshot["settings::aimbot::triggerbot::max_distance"] = settings::aimbot::triggerbot::max_distance;
		feature_snapshot["settings::aimbot::triggerbot::max_distance_enabled"] = settings::aimbot::triggerbot::max_distance_enabled;
		feature_snapshot["settings::aimbot::triggerbot::wallcheck"] = settings::aimbot::triggerbot::wallcheck;
		feature_snapshot["settings::aimbot::offset_enabled"] = settings::aimbot::offset_enabled;
		feature_snapshot["settings::aimbot::offset_x"] = settings::aimbot::offset_x;
		feature_snapshot["settings::aimbot::offset_y"] = settings::aimbot::offset_y;
		feature_snapshot["settings::aimbot::ai_silent_y_offset"] = settings::aimbot::ai_silent_y_offset;
		feature_snapshot["settings::aimbot::crosshair"] = settings::aimbot::crosshair;
		feature_snapshot["settings::aimbot::crosshair_dot"] = settings::aimbot::crosshair_dot;
		feature_snapshot["settings::aimbot::crosshair_dot_size"] = settings::aimbot::crosshair_dot_size;
		feature_snapshot["settings::aimbot::crosshair_bars"] = settings::aimbot::crosshair_bars;
		feature_snapshot["settings::aimbot::crosshair_line_length"] = settings::aimbot::crosshair_line_length;
		feature_snapshot["settings::aimbot::crosshair_color"] = nlohmann::json::array();
		for (const auto value : settings::aimbot::crosshair_color) feature_snapshot["settings::aimbot::crosshair_color"].push_back(value);
		feature_snapshot["settings::aimbot::crosshair_label"] = settings::aimbot::crosshair_label;
		feature_snapshot["settings::aimbot::crosshair_label_text"] = std::string(settings::aimbot::crosshair_label_text, strnlen_s(settings::aimbot::crosshair_label_text, sizeof(settings::aimbot::crosshair_label_text)));
		feature_snapshot["settings::rage::autokill::enabled"] = settings::rage::autokill::enabled;
		feature_snapshot["settings::rage::autokill::keybind"] = settings::rage::autokill::keybind;
		feature_snapshot["settings::rage::autokill::activation_mode"] = settings::rage::autokill::activation_mode;
		feature_snapshot["settings::rage::combat_teleport::enabled"] = settings::rage::combat_teleport::enabled;
		feature_snapshot["settings::rage::combat_teleport::keybind"] = settings::rage::combat_teleport::keybind;
		feature_snapshot["settings::rage::combat_teleport::activation_mode"] = settings::rage::combat_teleport::activation_mode;
		feature_snapshot["settings::rage::infiniteshot::enabled"] = settings::rage::infiniteshot::enabled;
		feature_snapshot["settings::rage::hitsounds"] = settings::rage::hitsounds;
		feature_snapshot["settings::rage::playerlist::enabled"] = settings::rage::playerlist::enabled;
		feature_snapshot["settings::rage::hitsound_type"] = settings::rage::hitsound_type;
		feature_snapshot["settings::rage::hitsound_method"] = settings::rage::hitsound_method;
		feature_snapshot["settings::rage::rapidfire"] = settings::rage::rapidfire;
		feature_snapshot["settings::rage::fling"] = settings::rage::fling;
		feature_snapshot["settings::rage::fling_keybind"] = settings::rage::fling_keybind;
		feature_snapshot["settings::rage::fling_activation_mode"] = settings::rage::fling_activation_mode;
		feature_snapshot["settings::rage::noclip"] = settings::rage::noclip;
		feature_snapshot["settings::rage::hit_tracers"] = settings::rage::hit_tracers;
		feature_snapshot["settings::rage::hit_tracers_color"] = nlohmann::json::array();
		for (const auto value : settings::rage::hit_tracers_color) feature_snapshot["settings::rage::hit_tracers_color"].push_back(value);
		feature_snapshot["settings::rage::hit_tracers_duration"] = settings::rage::hit_tracers_duration;
		feature_snapshot["settings::rage::snow_mode"] = settings::rage::snow_mode;
		feature_snapshot["settings::rage::hipheight::enabled"] = settings::rage::hipheight::enabled;
		feature_snapshot["settings::rage::hipheight::height"] = settings::rage::hipheight::height;
		feature_snapshot["settings::rage::hitbox_expander::enabled"] = settings::rage::hitbox_expander::enabled;
		feature_snapshot["settings::rage::hitbox_expander::target_part"] = settings::rage::hitbox_expander::target_part;
		feature_snapshot["settings::rage::hitbox_expander::size_x"] = settings::rage::hitbox_expander::size_x;
		feature_snapshot["settings::rage::hitbox_expander::size_y"] = settings::rage::hitbox_expander::size_y;
		feature_snapshot["settings::rage::hitbox_expander::size_z"] = settings::rage::hitbox_expander::size_z;
		feature_snapshot["settings::rage::hitbox_expander::knock_check"] = settings::rage::hitbox_expander::knock_check;
		feature_snapshot["settings::rage::spin360::enabled"] = settings::rage::spin360::enabled;
		feature_snapshot["settings::rage::spin360::speed"] = settings::rage::spin360::speed;
		feature_snapshot["settings::rage::spin360::keybind"] = settings::rage::spin360::keybind;
		feature_snapshot["settings::rage::spin360::activation_mode"] = settings::rage::spin360::activation_mode;
		feature_snapshot["settings::desync::enabled"] = settings::desync::enabled;
		feature_snapshot["settings::desync::keybind"] = settings::desync::keybind;
		feature_snapshot["settings::desync::keybind_mode"] = settings::desync::keybind_mode;
		feature_snapshot["settings::desync::visualizer::enabled"] = settings::desync::visualizer::enabled;
		feature_snapshot["settings::desync::visualizer::color"] = nlohmann::json::array();
		for (const auto value : settings::desync::visualizer::color) feature_snapshot["settings::desync::visualizer::color"].push_back(value);
		feature_snapshot["settings::desync::visualizer::thickness"] = settings::desync::visualizer::thickness;
		feature_snapshot["settings::desync::visualizer::pulse"] = settings::desync::visualizer::pulse;
		feature_snapshot["settings::magicbullet::enabled"] = settings::magicbullet::enabled;
		feature_snapshot["settings::magicbullet::keybind"] = settings::magicbullet::keybind;
		feature_snapshot["settings::magicbullet::activation_mode"] = settings::magicbullet::activation_mode;
		feature_snapshot["settings::magicbullet::target_source"] = settings::magicbullet::target_source;
		feature_snapshot["settings::magicbullet::offset_distance"] = settings::magicbullet::offset_distance;
		feature_snapshot["settings::magicbullet::hold_ms"] = settings::magicbullet::hold_ms;
		feature_snapshot["settings::magicbullet::tp_iterations"] = settings::magicbullet::tp_iterations;
		feature_snapshot["settings::custom_entities::current_input"] = settings::custom_entities::current_input;
		feature_snapshot["settings::custom_entities::show_custom_entities"] = settings::custom_entities::show_custom_entities;
		feature_snapshot["settings::custom_entities::auto_refresh"] = settings::custom_entities::auto_refresh;
		feature_snapshot["settings::custom_entities::refresh_rate"] = settings::custom_entities::refresh_rate;
		feature_snapshot["settings::ui::watermark"] = settings::ui::watermark;
		feature_snapshot["settings::watermark::show_cheat_name"] = settings::watermark::show_cheat_name;
		feature_snapshot["settings::watermark::show_display_name"] = settings::watermark::show_display_name;
		feature_snapshot["settings::watermark::show_username"] = settings::watermark::show_username;
		feature_snapshot["settings::watermark::show_fps"] = settings::watermark::show_fps;
		feature_snapshot["settings::watermark::show_server_ip"] = settings::watermark::show_server_ip;
		feature_snapshot["settings::watermark::rainbow"] = settings::watermark::rainbow;
		feature_snapshot["spotify::enabled"] = spotify::enabled;
		feature_snapshot["render_config_state::dex_enabled"] = render_config_state::get_dex_enabled();
		feature_snapshot["settings::silentaim::enabled"] = settings::silentaim::enabled;
		feature_snapshot["settings::silentaim::keybind"] = settings::silentaim::keybind;
		feature_snapshot["settings::silentaim::activation_mode"] = settings::silentaim::activation_mode;
		feature_snapshot["settings::silentaim::target_part"] = settings::silentaim::target_part;
		feature_snapshot["settings::silentaim::fov"] = settings::silentaim::fov;
		feature_snapshot["settings::silentaim::use_fov"] = settings::silentaim::use_fov;
		feature_snapshot["settings::silentaim::draw_fov"] = settings::silentaim::draw_fov;
		feature_snapshot["settings::silentaim::attach_fov_to_target"] = settings::silentaim::attach_fov_to_target;
		feature_snapshot["settings::silentaim::fov_circle_colour"] = nlohmann::json::array();
		for (const auto value : settings::silentaim::fov_circle_colour) feature_snapshot["settings::silentaim::fov_circle_colour"].push_back(value);
		feature_snapshot["settings::silentaim::fov_outline_colour"] = nlohmann::json::array();
		for (const auto value : settings::silentaim::fov_outline_colour) feature_snapshot["settings::silentaim::fov_outline_colour"].push_back(value);
		feature_snapshot["settings::silentaim::enable_prediction"] = settings::silentaim::enable_prediction;
		feature_snapshot["settings::silentaim::prediction_x"] = settings::silentaim::prediction_x;
		feature_snapshot["settings::silentaim::prediction_y"] = settings::silentaim::prediction_y;
		feature_snapshot["settings::silentaim::sticky_aim"] = settings::silentaim::sticky_aim;
		feature_snapshot["settings::silentaim::auto_switch"] = settings::silentaim::auto_switch;
		feature_snapshot["settings::silentaim::spoof_mouse"] = settings::silentaim::spoof_mouse;
		feature_snapshot["settings::silentaim::use_aimbot_target"] = settings::silentaim::use_aimbot_target;
		feature_snapshot["settings::silentaim::teamcheck"] = settings::silentaim::teamcheck;
		feature_snapshot["settings::silentaim::guncheck"] = settings::silentaim::guncheck;
		feature_snapshot["settings::silentaim::knock_check"] = settings::silentaim::knock_check;
		feature_snapshot["settings::silentaim::priorities"] = settings::silentaim::priorities;
		feature_snapshot["settings::silentaim::health_check_enabled"] = settings::silentaim::health_check_enabled;
		feature_snapshot["settings::silentaim::min_health"] = settings::silentaim::min_health;
		feature_snapshot["settings::silentaim::hitchance_enabled"] = settings::silentaim::hitchance_enabled;
		feature_snapshot["settings::silentaim::hitchance"] = settings::silentaim::hitchance;
		feature_snapshot["settings::silentaim::draw_target_dot"] = settings::silentaim::draw_target_dot;
		feature_snapshot["settings::silentaim::target_dot_color"] = nlohmann::json::array();
		for (const auto value : settings::silentaim::target_dot_color) feature_snapshot["settings::silentaim::target_dot_color"].push_back(value);
		feature_snapshot["settings::silentaim::target_dot_size"] = settings::silentaim::target_dot_size;
		feature_snapshot["settings::silentaim::draw_snap_line"] = settings::silentaim::draw_snap_line;
		feature_snapshot["settings::silentaim::snap_line_color"] = nlohmann::json::array();
		for (const auto value : settings::silentaim::snap_line_color) feature_snapshot["settings::silentaim::snap_line_color"].push_back(value);
		feature_snapshot["settings::silentaim::wallbang_enabled"] = settings::silentaim::wallbang_enabled;
		feature_snapshot["settings::silentaim::scale"] = settings::silentaim::scale;
		feature_snapshot["settings::silentaim::triggerbot::enabled"] = settings::silentaim::triggerbot::enabled;
		feature_snapshot["settings::silentaim::triggerbot::keybind"] = settings::silentaim::triggerbot::keybind;
		feature_snapshot["settings::silentaim::triggerbot::activation_mode"] = settings::silentaim::triggerbot::activation_mode;
		feature_snapshot["settings::silentaim::triggerbot::fire_mode"] = settings::silentaim::triggerbot::fire_mode;
		feature_snapshot["settings::silentaim::triggerbot::clicks_per_second"] = settings::silentaim::triggerbot::clicks_per_second;
		feature_snapshot["settings::silentaim::triggerbot::hold_duration"] = settings::silentaim::triggerbot::hold_duration;
		feature_snapshot["settings::silentaim::triggerbot::reaction_ms"] = settings::silentaim::triggerbot::reaction_ms;
		feature_snapshot["settings::silentaim::triggerbot::max_distance"] = settings::silentaim::triggerbot::max_distance;
		feature_snapshot["settings::silentaim::triggerbot::max_distance_enabled"] = settings::silentaim::triggerbot::max_distance_enabled;
		feature_snapshot["settings::silentaim::triggerbot::wallcheck"] = settings::silentaim::triggerbot::wallcheck;
		feature_snapshot["settings::visuals::radar_enabled"] = settings::visuals::radar_enabled;
		feature_snapshot["settings::visuals::radar_size"] = settings::visuals::radar_size;
		feature_snapshot["settings::visuals::enable_enemies"] = settings::visuals::enable_enemies;
		feature_snapshot["settings::visuals::enable_client"] = settings::visuals::enable_client;
		feature_snapshot["settings::visuals::esp_preview"] = settings::visuals::esp_preview;
		feature_snapshot["settings::visuals::box"] = settings::visuals::box;
		feature_snapshot["settings::visuals::box_type"] = settings::visuals::box_type;
		feature_snapshot["settings::visuals::box_color"] = nlohmann::json::array();
		for (const auto value : settings::visuals::box_color) feature_snapshot["settings::visuals::box_color"].push_back(value);
		feature_snapshot["settings::visuals::box_fill"] = settings::visuals::box_fill;
		feature_snapshot["settings::visuals::box_fill_color"] = nlohmann::json::array();
		for (const auto value : settings::visuals::box_fill_color) feature_snapshot["settings::visuals::box_fill_color"].push_back(value);
		feature_snapshot["settings::visuals::box_fill_style"] = settings::visuals::box_fill_style;
		feature_snapshot["settings::visuals::name"] = settings::visuals::name;
		feature_snapshot["settings::visuals::name_type"] = settings::visuals::name_type;
		feature_snapshot["settings::visuals::name_display_type"] = settings::visuals::name_display_type;
		feature_snapshot["settings::visuals::name_color"] = nlohmann::json::array();
		for (const auto value : settings::visuals::name_color) feature_snapshot["settings::visuals::name_color"].push_back(value);
		feature_snapshot["settings::visuals::name_color_blend_start"] = nlohmann::json::array();
		for (const auto value : settings::visuals::name_color_blend_start) feature_snapshot["settings::visuals::name_color_blend_start"].push_back(value);
		feature_snapshot["settings::visuals::name_color_blend_end"] = nlohmann::json::array();
		for (const auto value : settings::visuals::name_color_blend_end) feature_snapshot["settings::visuals::name_color_blend_end"].push_back(value);
		feature_snapshot["settings::visuals::blend"] = settings::visuals::blend;
		feature_snapshot["settings::visuals::avatar"] = settings::visuals::avatar;
		feature_snapshot["settings::visuals::healthbar"] = settings::visuals::healthbar;
		feature_snapshot["settings::visuals::healthbar_color"] = nlohmann::json::array();
		for (const auto value : settings::visuals::healthbar_color) feature_snapshot["settings::visuals::healthbar_color"].push_back(value);
		feature_snapshot["settings::visuals::health_based_healthbar"] = settings::visuals::health_based_healthbar;
		feature_snapshot["settings::visuals::gradient_healthbar"] = settings::visuals::gradient_healthbar;
		feature_snapshot["settings::visuals::gradient_healthbar_color_start"] = nlohmann::json::array();
		for (const auto value : settings::visuals::gradient_healthbar_color_start) feature_snapshot["settings::visuals::gradient_healthbar_color_start"].push_back(value);
		feature_snapshot["settings::visuals::gradient_healthbar_color_end"] = nlohmann::json::array();
		for (const auto value : settings::visuals::gradient_healthbar_color_end) feature_snapshot["settings::visuals::gradient_healthbar_color_end"].push_back(value);
		feature_snapshot["settings::visuals::health_percent"] = settings::visuals::health_percent;
		feature_snapshot["settings::visuals::health_percent_color"] = nlohmann::json::array();
		for (const auto value : settings::visuals::health_percent_color) feature_snapshot["settings::visuals::health_percent_color"].push_back(value);
		feature_snapshot["settings::visuals::armorbar"] = settings::visuals::armorbar;
		feature_snapshot["settings::visuals::armorbar_color"] = nlohmann::json::array();
		for (const auto value : settings::visuals::armorbar_color) feature_snapshot["settings::visuals::armorbar_color"].push_back(value);
		feature_snapshot["settings::visuals::distance"] = settings::visuals::distance;
		feature_snapshot["settings::visuals::distance_measurement"] = settings::visuals::distance_measurement;
		feature_snapshot["settings::visuals::distance_color"] = nlohmann::json::array();
		for (const auto value : settings::visuals::distance_color) feature_snapshot["settings::visuals::distance_color"].push_back(value);
		feature_snapshot["settings::visuals::tool"] = settings::visuals::tool;
		feature_snapshot["settings::visuals::tool_color"] = nlohmann::json::array();
		for (const auto value : settings::visuals::tool_color) feature_snapshot["settings::visuals::tool_color"].push_back(value);
		feature_snapshot["settings::visuals::esp_font"] = settings::visuals::esp_font;
		feature_snapshot["settings::visuals::local_player"] = settings::visuals::local_player;
		feature_snapshot["settings::visuals::chams"] = settings::visuals::chams;
		feature_snapshot["settings::visuals::chams_type"] = settings::visuals::chams_type;
		feature_snapshot["settings::visuals::chams_fill_color"] = nlohmann::json::array();
		for (const auto value : settings::visuals::chams_fill_color) feature_snapshot["settings::visuals::chams_fill_color"].push_back(value);
		feature_snapshot["settings::visuals::chams_outline_color"] = nlohmann::json::array();
		for (const auto value : settings::visuals::chams_outline_color) feature_snapshot["settings::visuals::chams_outline_color"].push_back(value);
		feature_snapshot["settings::visuals::chams_fill_enabled"] = settings::visuals::chams_fill_enabled;
		feature_snapshot["settings::visuals::chams_outline_enabled"] = settings::visuals::chams_outline_enabled;
		feature_snapshot["settings::visuals::target_warning_icon"] = settings::visuals::target_warning_icon;
		feature_snapshot["settings::visuals::target_warning_icon_size"] = settings::visuals::target_warning_icon_size;
		feature_snapshot["settings::visuals::flags"] = settings::visuals::flags;
		feature_snapshot["settings::visuals::flags_state_colour"] = nlohmann::json::array();
		for (const auto value : settings::visuals::flags_state_colour) feature_snapshot["settings::visuals::flags_state_colour"].push_back(value);
		feature_snapshot["settings::visuals::client_box"] = settings::visuals::client_box;
		feature_snapshot["settings::visuals::client_box_color"] = nlohmann::json::array();
		for (const auto value : settings::visuals::client_box_color) feature_snapshot["settings::visuals::client_box_color"].push_back(value);
		feature_snapshot["settings::visuals::client_box_fill"] = settings::visuals::client_box_fill;
		feature_snapshot["settings::visuals::client_box_fill_color"] = nlohmann::json::array();
		for (const auto value : settings::visuals::client_box_fill_color) feature_snapshot["settings::visuals::client_box_fill_color"].push_back(value);
		feature_snapshot["settings::visuals::client_name"] = settings::visuals::client_name;
		feature_snapshot["settings::visuals::client_name_color"] = nlohmann::json::array();
		for (const auto value : settings::visuals::client_name_color) feature_snapshot["settings::visuals::client_name_color"].push_back(value);
		feature_snapshot["settings::visuals::client_avatar"] = settings::visuals::client_avatar;
		feature_snapshot["settings::visuals::client_healthbar"] = settings::visuals::client_healthbar;
		feature_snapshot["settings::visuals::client_healthbar_color"] = nlohmann::json::array();
		for (const auto value : settings::visuals::client_healthbar_color) feature_snapshot["settings::visuals::client_healthbar_color"].push_back(value);
		feature_snapshot["settings::visuals::client_health_percent"] = settings::visuals::client_health_percent;
		feature_snapshot["settings::visuals::client_health_percent_color"] = nlohmann::json::array();
		for (const auto value : settings::visuals::client_health_percent_color) feature_snapshot["settings::visuals::client_health_percent_color"].push_back(value);
		feature_snapshot["settings::visuals::client_armorbar"] = settings::visuals::client_armorbar;
		feature_snapshot["settings::visuals::client_armorbar_color"] = nlohmann::json::array();
		for (const auto value : settings::visuals::client_armorbar_color) feature_snapshot["settings::visuals::client_armorbar_color"].push_back(value);
		feature_snapshot["settings::visuals::client_distance"] = settings::visuals::client_distance;
		feature_snapshot["settings::visuals::client_distance_color"] = nlohmann::json::array();
		for (const auto value : settings::visuals::client_distance_color) feature_snapshot["settings::visuals::client_distance_color"].push_back(value);
		feature_snapshot["settings::visuals::client_tool"] = settings::visuals::client_tool;
		feature_snapshot["settings::visuals::client_tool_color"] = nlohmann::json::array();
		for (const auto value : settings::visuals::client_tool_color) feature_snapshot["settings::visuals::client_tool_color"].push_back(value);
		feature_snapshot["settings::visuals::client_chams"] = settings::visuals::client_chams;
		feature_snapshot["settings::visuals::client_chams_fill_color"] = nlohmann::json::array();
		for (const auto value : settings::visuals::client_chams_fill_color) feature_snapshot["settings::visuals::client_chams_fill_color"].push_back(value);
		feature_snapshot["settings::visuals::client_chams_outline_color"] = nlohmann::json::array();
		for (const auto value : settings::visuals::client_chams_outline_color) feature_snapshot["settings::visuals::client_chams_outline_color"].push_back(value);
		feature_snapshot["settings::visuals::client_flags"] = settings::visuals::client_flags;
		feature_snapshot["settings::visuals::client_flags_state_colour"] = nlohmann::json::array();
		for (const auto value : settings::visuals::client_flags_state_colour) feature_snapshot["settings::visuals::client_flags_state_colour"].push_back(value);
		feature_snapshot["settings::visuals::client_box_type"] = settings::visuals::client_box_type;
		feature_snapshot["settings::visuals::client_box_fill_style"] = settings::visuals::client_box_fill_style;
		feature_snapshot["settings::visuals::client_name_type"] = settings::visuals::client_name_type;
		feature_snapshot["settings::visuals::client_name_display_type"] = settings::visuals::client_name_display_type;
		feature_snapshot["settings::visuals::client_blend"] = settings::visuals::client_blend;
		feature_snapshot["settings::visuals::client_name_color_blend_start"] = nlohmann::json::array();
		for (const auto value : settings::visuals::client_name_color_blend_start) feature_snapshot["settings::visuals::client_name_color_blend_start"].push_back(value);
		feature_snapshot["settings::visuals::client_name_color_blend_end"] = nlohmann::json::array();
		for (const auto value : settings::visuals::client_name_color_blend_end) feature_snapshot["settings::visuals::client_name_color_blend_end"].push_back(value);
		feature_snapshot["settings::visuals::client_gradient_healthbar"] = settings::visuals::client_gradient_healthbar;
		feature_snapshot["settings::visuals::client_gradient_healthbar_color_start"] = nlohmann::json::array();
		for (const auto value : settings::visuals::client_gradient_healthbar_color_start) feature_snapshot["settings::visuals::client_gradient_healthbar_color_start"].push_back(value);
		feature_snapshot["settings::visuals::client_gradient_healthbar_color_end"] = nlohmann::json::array();
		for (const auto value : settings::visuals::client_gradient_healthbar_color_end) feature_snapshot["settings::visuals::client_gradient_healthbar_color_end"].push_back(value);
		feature_snapshot["settings::visuals::client_distance_measurement"] = settings::visuals::client_distance_measurement;
		feature_snapshot["settings::visuals::client_skeleton"] = settings::visuals::client_skeleton;
		feature_snapshot["settings::visuals::client_skeleton_color"] = nlohmann::json::array();
		for (const auto value : settings::visuals::client_skeleton_color) feature_snapshot["settings::visuals::client_skeleton_color"].push_back(value);
		feature_snapshot["settings::visuals::client_skeleton_outline"] = settings::visuals::client_skeleton_outline;
		feature_snapshot["settings::visuals::client_skeleton_outline_color"] = nlohmann::json::array();
		for (const auto value : settings::visuals::client_skeleton_outline_color) feature_snapshot["settings::visuals::client_skeleton_outline_color"].push_back(value);
		feature_snapshot["settings::visuals::client_headdot"] = settings::visuals::client_headdot;
		feature_snapshot["settings::visuals::client_headdot_thickness"] = settings::visuals::client_headdot_thickness;
		feature_snapshot["settings::visuals::client_headdot_fill"] = settings::visuals::client_headdot_fill;
		feature_snapshot["settings::visuals::client_headdot_color"] = nlohmann::json::array();
		for (const auto value : settings::visuals::client_headdot_color) feature_snapshot["settings::visuals::client_headdot_color"].push_back(value);
		feature_snapshot["settings::visuals::client_headdot_outline"] = settings::visuals::client_headdot_outline;
		feature_snapshot["settings::visuals::client_headdot_outline_color"] = nlohmann::json::array();
		for (const auto value : settings::visuals::client_headdot_outline_color) feature_snapshot["settings::visuals::client_headdot_outline_color"].push_back(value);
		feature_snapshot["settings::visuals::client_offscreen_arrows"] = settings::visuals::client_offscreen_arrows;
		feature_snapshot["settings::visuals::client_offscreen_arrows_color"] = nlohmann::json::array();
		for (const auto value : settings::visuals::client_offscreen_arrows_color) feature_snapshot["settings::visuals::client_offscreen_arrows_color"].push_back(value);
		feature_snapshot["settings::visuals::client_water_ripple"] = settings::visuals::client_water_ripple;
		feature_snapshot["settings::visuals::client_water_ripple_color"] = nlohmann::json::array();
		for (const auto value : settings::visuals::client_water_ripple_color) feature_snapshot["settings::visuals::client_water_ripple_color"].push_back(value);
		feature_snapshot["settings::visuals::client_actual_chams"] = settings::visuals::client_actual_chams;
		feature_snapshot["settings::visuals::client_actual_chams_color"] = nlohmann::json::array();
		for (const auto value : settings::visuals::client_actual_chams_color) feature_snapshot["settings::visuals::client_actual_chams_color"].push_back(value);
		feature_snapshot["settings::visuals::client_glow"] = settings::visuals::client_glow;
		feature_snapshot["settings::visuals::client_glow_color"] = nlohmann::json::array();
		for (const auto value : settings::visuals::client_glow_color) feature_snapshot["settings::visuals::client_glow_color"].push_back(value);
		feature_snapshot["settings::visuals::client_native_chams"] = settings::visuals::client_native_chams;
		feature_snapshot["settings::visuals::client_native_chams_mode"] = settings::visuals::client_native_chams_mode;
		feature_snapshot["settings::visuals::client_native_chams_color"] = nlohmann::json::array();
		for (const auto value : settings::visuals::client_native_chams_color) feature_snapshot["settings::visuals::client_native_chams_color"].push_back(value);
		feature_snapshot["settings::visuals::client_native_chams_glow_color"] = nlohmann::json::array();
		for (const auto value : settings::visuals::client_native_chams_glow_color) feature_snapshot["settings::visuals::client_native_chams_glow_color"].push_back(value);
		feature_snapshot["settings::visuals::client_native_chams_glow"] = settings::visuals::client_native_chams_glow;
		feature_snapshot["settings::visuals::client_native_chams_glow_strength"] = settings::visuals::client_native_chams_glow_strength;
		feature_snapshot["settings::visuals::client_highlight_chams_enabled"] = settings::visuals::client_highlight_chams_enabled;
		feature_snapshot["settings::visuals::client_highlight_chams_fill_color"] = nlohmann::json::array();
		for (const auto value : settings::visuals::client_highlight_chams_fill_color) feature_snapshot["settings::visuals::client_highlight_chams_fill_color"].push_back(value);
		feature_snapshot["settings::visuals::client_highlight_chams_outline_color"] = nlohmann::json::array();
		for (const auto value : settings::visuals::client_highlight_chams_outline_color) feature_snapshot["settings::visuals::client_highlight_chams_outline_color"].push_back(value);
		feature_snapshot["settings::visuals::client_highlight_chams_outline_enabled"] = settings::visuals::client_highlight_chams_outline_enabled;
		feature_snapshot["settings::visuals::client_highlight_chams_through_walls"] = settings::visuals::client_highlight_chams_through_walls;
		feature_snapshot["settings::visuals::client_chams_fill_enabled"] = settings::visuals::client_chams_fill_enabled;
		feature_snapshot["settings::visuals::client_chams_outline_enabled"] = settings::visuals::client_chams_outline_enabled;
		feature_snapshot["settings::visuals::client_radar_enabled"] = settings::visuals::client_radar_enabled;
		feature_snapshot["settings::visuals::client_radar_size"] = settings::visuals::client_radar_size;
		feature_snapshot["settings::visuals::client_target_warning_icon"] = settings::visuals::client_target_warning_icon;
		feature_snapshot["settings::visuals::client_target_warning_icon_size"] = settings::visuals::client_target_warning_icon_size;
		feature_snapshot["settings::visuals::client_headless"] = settings::visuals::client_headless;
		feature_snapshot["settings::visuals::client_korblox"] = settings::visuals::client_korblox;
		feature_snapshot["settings::visuals::debug_wallcheck"] = settings::visuals::debug_wallcheck;
		feature_snapshot["settings::visuals::view_hitbox"] = settings::visuals::view_hitbox;
		feature_snapshot["settings::visuals::view_hitbox_color"] = nlohmann::json::array();
		for (const auto value : settings::visuals::view_hitbox_color) feature_snapshot["settings::visuals::view_hitbox_color"].push_back(value);
		feature_snapshot["settings::visuals::fade_in_speed"] = settings::visuals::fade_in_speed;
		feature_snapshot["settings::visuals::fade_out_speed"] = settings::visuals::fade_out_speed;
		feature_snapshot["settings::visuals::knock_check"] = settings::visuals::knock_check;
		feature_snapshot["settings::visuals::teamcheck"] = settings::visuals::teamcheck;
		feature_snapshot["settings::visuals::use_team_color"] = settings::visuals::use_team_color;
		feature_snapshot["settings::visuals::ignore_whitelisted"] = settings::visuals::ignore_whitelisted;
		feature_snapshot["settings::visuals::max_distance_enabled"] = settings::visuals::max_distance_enabled;
		feature_snapshot["settings::visuals::max_distance"] = settings::visuals::max_distance;
		feature_snapshot["settings::visuals::mm2_esp"] = settings::visuals::mm2_esp;
		feature_snapshot["settings::visuals::hit_tracers_enabled"] = settings::visuals::hit_tracers_enabled;
		feature_snapshot["settings::visuals::hit_tracers_method"] = settings::visuals::hit_tracers_method;
		feature_snapshot["settings::visuals::hit_tracers_color"] = nlohmann::json::array();
		for (const auto value : settings::visuals::hit_tracers_color) feature_snapshot["settings::visuals::hit_tracers_color"].push_back(value);
		feature_snapshot["settings::visuals::hit_tracers_duration"] = settings::visuals::hit_tracers_duration;
		feature_snapshot["settings::visuals::tracer"] = settings::visuals::tracer;
		feature_snapshot["settings::visuals::tracer_color"] = nlohmann::json::array();
		for (const auto value : settings::visuals::tracer_color) feature_snapshot["settings::visuals::tracer_color"].push_back(value);
		feature_snapshot["settings::visuals::tracer_outline"] = settings::visuals::tracer_outline;
		feature_snapshot["settings::visuals::tracer_outline_color"] = nlohmann::json::array();
		for (const auto value : settings::visuals::tracer_outline_color) feature_snapshot["settings::visuals::tracer_outline_color"].push_back(value);
		feature_snapshot["settings::visuals::tracer_thickness"] = settings::visuals::tracer_thickness;
		feature_snapshot["settings::visuals::tracer_origin"] = settings::visuals::tracer_origin;
		feature_snapshot["settings::visuals::client_tracer"] = settings::visuals::client_tracer;
		feature_snapshot["settings::visuals::client_tracer_color"] = nlohmann::json::array();
		for (const auto value : settings::visuals::client_tracer_color) feature_snapshot["settings::visuals::client_tracer_color"].push_back(value);
		feature_snapshot["settings::visuals::client_tracer_outline"] = settings::visuals::client_tracer_outline;
		feature_snapshot["settings::visuals::client_tracer_outline_color"] = nlohmann::json::array();
		for (const auto value : settings::visuals::client_tracer_outline_color) feature_snapshot["settings::visuals::client_tracer_outline_color"].push_back(value);
		feature_snapshot["settings::visuals::client_tracer_thickness"] = settings::visuals::client_tracer_thickness;
		feature_snapshot["settings::visuals::client_tracer_origin"] = settings::visuals::client_tracer_origin;
		feature_snapshot["settings::visuals::skeleton"] = settings::visuals::skeleton;
		feature_snapshot["settings::visuals::skeleton_color"] = nlohmann::json::array();
		for (const auto value : settings::visuals::skeleton_color) feature_snapshot["settings::visuals::skeleton_color"].push_back(value);
		feature_snapshot["settings::visuals::skeleton_outline"] = settings::visuals::skeleton_outline;
		feature_snapshot["settings::visuals::skeleton_outline_color"] = nlohmann::json::array();
		for (const auto value : settings::visuals::skeleton_outline_color) feature_snapshot["settings::visuals::skeleton_outline_color"].push_back(value);
		feature_snapshot["settings::visuals::headdot"] = settings::visuals::headdot;
		feature_snapshot["settings::visuals::headdot_thickness"] = settings::visuals::headdot_thickness;
		feature_snapshot["settings::visuals::headdot_fill"] = settings::visuals::headdot_fill;
		feature_snapshot["settings::visuals::headdot_color"] = nlohmann::json::array();
		for (const auto value : settings::visuals::headdot_color) feature_snapshot["settings::visuals::headdot_color"].push_back(value);
		feature_snapshot["settings::visuals::headdot_outline"] = settings::visuals::headdot_outline;
		feature_snapshot["settings::visuals::headdot_outline_color"] = nlohmann::json::array();
		for (const auto value : settings::visuals::headdot_outline_color) feature_snapshot["settings::visuals::headdot_outline_color"].push_back(value);
		feature_snapshot["settings::visuals::offscreen_arrows"] = settings::visuals::offscreen_arrows;
		feature_snapshot["settings::visuals::offscreen_arrows_color"] = nlohmann::json::array();
		for (const auto value : settings::visuals::offscreen_arrows_color) feature_snapshot["settings::visuals::offscreen_arrows_color"].push_back(value);
		feature_snapshot["settings::visuals::water_ripple"] = settings::visuals::water_ripple;
		feature_snapshot["settings::visuals::water_ripple_color"] = nlohmann::json::array();
		for (const auto value : settings::visuals::water_ripple_color) feature_snapshot["settings::visuals::water_ripple_color"].push_back(value);
		feature_snapshot["settings::visuals::actual_chams"] = settings::visuals::actual_chams;
		feature_snapshot["settings::visuals::actual_chams_color"] = nlohmann::json::array();
		for (const auto value : settings::visuals::actual_chams_color) feature_snapshot["settings::visuals::actual_chams_color"].push_back(value);
		feature_snapshot["settings::visuals::glow"] = settings::visuals::glow;
		feature_snapshot["settings::visuals::glow_color"] = nlohmann::json::array();
		for (const auto value : settings::visuals::glow_color) feature_snapshot["settings::visuals::glow_color"].push_back(value);
		feature_snapshot["settings::visuals::native_chams"] = settings::visuals::native_chams;
		feature_snapshot["settings::visuals::native_chams_mode"] = settings::visuals::native_chams_mode;
		feature_snapshot["settings::visuals::native_chams_color"] = nlohmann::json::array();
		for (const auto value : settings::visuals::native_chams_color) feature_snapshot["settings::visuals::native_chams_color"].push_back(value);
		feature_snapshot["settings::visuals::native_chams_glow_color"] = nlohmann::json::array();
		for (const auto value : settings::visuals::native_chams_glow_color) feature_snapshot["settings::visuals::native_chams_glow_color"].push_back(value);
		feature_snapshot["settings::visuals::native_chams_glow"] = settings::visuals::native_chams_glow;
		feature_snapshot["settings::visuals::native_chams_glow_strength"] = settings::visuals::native_chams_glow_strength;
		feature_snapshot["settings::visuals::highlight_chams_enabled"] = settings::visuals::highlight_chams_enabled;
		feature_snapshot["settings::visuals::highlight_chams_fill_color"] = nlohmann::json::array();
		for (const auto value : settings::visuals::highlight_chams_fill_color) feature_snapshot["settings::visuals::highlight_chams_fill_color"].push_back(value);
		feature_snapshot["settings::visuals::highlight_chams_outline_color"] = nlohmann::json::array();
		for (const auto value : settings::visuals::highlight_chams_outline_color) feature_snapshot["settings::visuals::highlight_chams_outline_color"].push_back(value);
		feature_snapshot["settings::visuals::highlight_chams_outline_enabled"] = settings::visuals::highlight_chams_outline_enabled;
		feature_snapshot["settings::visuals::highlight_chams_through_walls"] = settings::visuals::highlight_chams_through_walls;
		feature_snapshot["settings::visuals::highlight_chams_teammates"] = settings::visuals::highlight_chams_teammates;
		feature_snapshot["settings::visuals::lightning::enabled"] = settings::visuals::lightning::enabled;
		feature_snapshot["settings::visuals::lightning::interval"] = settings::visuals::lightning::interval;
		feature_snapshot["settings::visuals::sky_shader"] = settings::visuals::sky_shader;
		feature_snapshot["settings::visuals::sky_shader_style"] = settings::visuals::sky_shader_style;
		feature_snapshot["settings::visuals::sky_shader_tint"] = nlohmann::json::array();
		for (const auto value : settings::visuals::sky_shader_tint) feature_snapshot["settings::visuals::sky_shader_tint"].push_back(value);
		feature_snapshot["settings::movement::speedhack::enabled"] = settings::movement::speedhack::enabled;
		feature_snapshot["settings::movement::speedhack::mode"] = settings::movement::speedhack::mode;
		feature_snapshot["settings::movement::speedhack::speed"] = settings::movement::speedhack::speed;
		feature_snapshot["settings::movement::speedhack::keybind"] = settings::movement::speedhack::keybind;
		feature_snapshot["settings::movement::speedhack::activation_mode"] = settings::movement::speedhack::activation_mode;
		feature_snapshot["settings::movement::jumphack::enabled"] = settings::movement::jumphack::enabled;
		feature_snapshot["settings::movement::jumphack::value"] = settings::movement::jumphack::value;
		feature_snapshot["settings::movement::jumphack::keybind"] = settings::movement::jumphack::keybind;
		feature_snapshot["settings::movement::jumphack::activation_mode"] = settings::movement::jumphack::activation_mode;
		feature_snapshot["settings::movement::nojumpcooldown::enabled"] = settings::movement::nojumpcooldown::enabled;
		feature_snapshot["settings::movement::bhop::enabled"] = settings::movement::bhop::enabled;
		feature_snapshot["settings::movement::bhop::keybind"] = settings::movement::bhop::keybind;
		feature_snapshot["settings::movement::bhop::activation_mode"] = settings::movement::bhop::activation_mode;
		feature_snapshot["settings::movement::flyhack::enabled"] = settings::movement::flyhack::enabled;
		feature_snapshot["settings::movement::flyhack::mode"] = settings::movement::flyhack::mode;
		feature_snapshot["settings::movement::flyhack::speed"] = settings::movement::flyhack::speed;
		feature_snapshot["settings::movement::flyhack::keybind"] = settings::movement::flyhack::keybind;
		feature_snapshot["settings::movement::flyhack::activation_mode"] = settings::movement::flyhack::activation_mode;
		feature_snapshot["settings::movement::tickrate::enabled"] = settings::movement::tickrate::enabled;
		feature_snapshot["settings::movement::tickrate::value"] = settings::movement::tickrate::value;
		feature_snapshot["settings::movement::orbit::enabled"] = settings::movement::orbit::enabled;
		feature_snapshot["settings::movement::orbit::keybind"] = settings::movement::orbit::keybind;
		feature_snapshot["settings::movement::orbit::activation_mode"] = settings::movement::orbit::activation_mode;
		feature_snapshot["settings::movement::orbit::orbit_type"] = settings::movement::orbit::orbit_type;
		feature_snapshot["settings::movement::orbit::speed"] = settings::movement::orbit::speed;
		feature_snapshot["settings::movement::orbit::radius"] = settings::movement::orbit::radius;
		feature_snapshot["settings::movement::orbit::height_offset"] = settings::movement::orbit::height_offset;
		feature_snapshot["settings::movement::orbit::spectate_target"] = settings::movement::orbit::spectate_target;
		feature_snapshot["settings::movement::orbit::randomize"] = settings::movement::orbit::randomize;
		feature_snapshot["settings::movement::orbit::randomize_x"] = settings::movement::orbit::randomize_x;
		feature_snapshot["settings::movement::orbit::randomize_y"] = settings::movement::orbit::randomize_y;
		feature_snapshot["settings::movement::gravity::enabled"] = settings::movement::gravity::enabled;
		feature_snapshot["settings::movement::gravity::value"] = settings::movement::gravity::value;
		feature_snapshot["settings::movement::freecam::enabled"] = settings::movement::freecam::enabled;
		feature_snapshot["settings::movement::freecam::speed"] = settings::movement::freecam::speed;
		feature_snapshot["settings::movement::freecam::sensitivity"] = settings::movement::freecam::sensitivity;
		feature_snapshot["settings::movement::freecam::key"] = settings::movement::freecam::key;
		feature_snapshot["settings::movement::freecam::key_mode"] = settings::movement::freecam::key_mode;
		feature_snapshot["settings::lighting::fog::enabled"] = settings::lighting::fog::enabled;
		feature_snapshot["settings::lighting::fog::fog_start"] = settings::lighting::fog::fog_start;
		feature_snapshot["settings::lighting::fog::fog_end"] = settings::lighting::fog::fog_end;
		feature_snapshot["settings::lighting::fog::fog_r"] = settings::lighting::fog::fog_r;
		feature_snapshot["settings::lighting::fog::fog_g"] = settings::lighting::fog::fog_g;
		feature_snapshot["settings::lighting::fog::fog_b"] = settings::lighting::fog::fog_b;
		feature_snapshot["settings::lighting::shadows::disable"] = settings::lighting::shadows::disable;
		feature_snapshot["settings::lighting::clocktime::enabled"] = settings::lighting::clocktime::enabled;
		feature_snapshot["settings::lighting::clocktime::clock_time"] = settings::lighting::clocktime::clock_time;
		feature_snapshot["settings::lighting::skybox::enabled"] = settings::lighting::skybox::enabled;
		feature_snapshot["settings::lighting::skybox::preset_index"] = settings::lighting::skybox::preset_index;
		feature_snapshot["settings::lighting::exposure::enabled"] = settings::lighting::exposure::enabled;
		feature_snapshot["settings::lighting::exposure::exposure"] = settings::lighting::exposure::exposure;
		feature_snapshot["settings::lighting::ambient::enabled"] = settings::lighting::ambient::enabled;
		feature_snapshot["settings::lighting::ambient::color"] = nlohmann::json::array();
		for (const auto value : settings::lighting::ambient::color) feature_snapshot["settings::lighting::ambient::color"].push_back(value);
		feature_snapshot["settings::exploits::antiafk::enabled"] = settings::exploits::antiafk::enabled;
		feature_snapshot["settings::exploits::freezeplayer::enabled"] = settings::exploits::freezeplayer::enabled;
		feature_snapshot["settings::exploits::freezeplayer::keybind"] = settings::exploits::freezeplayer::keybind;
		feature_snapshot["settings::exploits::freezeplayer::activation_mode"] = settings::exploits::freezeplayer::activation_mode;
		feature_snapshot["settings::cilent::fpscaps::enabled"] = settings::cilent::fpscaps::enabled;
		feature_snapshot["settings::troll::animchanger"] = settings::troll::animchanger;
		feature_snapshot["settings::troll::anim_idle"] = settings::troll::anim_idle;
		feature_snapshot["settings::troll::anim_run"] = settings::troll::anim_run;
		feature_snapshot["settings::troll::anim_walk"] = settings::troll::anim_walk;
		feature_snapshot["settings::troll::anim_jump"] = settings::troll::anim_jump;
		feature_snapshot["settings::troll::anim_fall"] = settings::troll::anim_fall;
		feature_snapshot["settings::troll::anim_climb"] = settings::troll::anim_climb;
		feature_snapshot["settings::troll::anim_swim"] = settings::troll::anim_swim;
		feature_snapshot["settings::npc::esp_enabled"] = settings::npc::esp_enabled;
		feature_snapshot["settings::npc::esp_box"] = settings::npc::esp_box;
		feature_snapshot["settings::npc::esp_skeleton"] = settings::npc::esp_skeleton;
		feature_snapshot["settings::npc::esp_names"] = settings::npc::esp_names;
		feature_snapshot["settings::npc::esp_color"] = nlohmann::json::array();
		for (const auto value : settings::npc::esp_color) feature_snapshot["settings::npc::esp_color"].push_back(value);
		feature_snapshot["settings::npc::skeleton_color"] = nlohmann::json::array();
		for (const auto value : settings::npc::skeleton_color) feature_snapshot["settings::npc::skeleton_color"].push_back(value);
		feature_snapshot["settings::npc::aimbot_enabled"] = settings::npc::aimbot_enabled;
		feature_snapshot["settings::npc::aimbot_fov"] = settings::npc::aimbot_fov;
		feature_snapshot["settings::npc::aimbot_part"] = settings::npc::aimbot_part;
		feature_snapshot["settings::misc::name_spoofer"] = settings::misc::name_spoofer;
		feature_snapshot["settings::misc::spoof_display_name"] = std::string(settings::misc::spoof_display_name, strnlen_s(settings::misc::spoof_display_name, sizeof(settings::misc::spoof_display_name)));
		feature_snapshot["settings::misc::sensitivity_enabled"] = settings::misc::sensitivity_enabled;
		feature_snapshot["settings::misc::sensitivity"] = settings::misc::sensitivity;
		feature_snapshot["settings::misc::camera_fov::enabled"] = settings::misc::camera_fov::enabled;
		feature_snapshot["settings::misc::camera_fov::fov"] = settings::misc::camera_fov::fov;
		feature_snapshot["settings::skinchanger::enabled"] = settings::skinchanger::enabled;
		feature_snapshot["settings::skinchanger::auto_reapply"] = settings::skinchanger::auto_reapply;
		feature_snapshot["settings::skinchanger::reapply_interval"] = settings::skinchanger::reapply_interval;
		feature_snapshot["settings::skinchanger::probe_keybind"] = settings::skinchanger::probe_keybind;
		feature_snapshot["settings::skinchanger::skin_selection"] = nlohmann::json::array();
		for (const auto value : settings::skinchanger::skin_selection) feature_snapshot["settings::skinchanger::skin_selection"].push_back(value);
		feature_snapshot["settings::skinchanger::bone_claw_rifle"] = settings::skinchanger::bone_claw_rifle;
		feature_snapshot["settings::skinchanger::crystal_scythe"] = settings::skinchanger::crystal_scythe;
		// Settings tab preferences (kept in the rolling autosave and user configs).
		feature_snapshot["settings::menu::menu_keybind"] = settings::menu::menu_keybind;
		feature_snapshot["settings::menu::panic_key"] = settings::menu::panic_key;
		feature_snapshot["settings::menu::watermark"] = settings::menu::watermark;
		feature_snapshot["settings::menu::streamproof"] = settings::menu::streamproof;
		feature_snapshot["settings::menu::vsync"] = settings::menu::vsync;
		feature_snapshot["settings::menu::hide_console"] = settings::menu::hide_console;
		feature_snapshot["settings::menu::performance_mode"] = settings::menu::performance_mode;
		feature_snapshot["settings::ui::watermark"] = settings::ui::watermark;
		feature_snapshot["settings::ui::transparent"] = settings::ui::transparent;
		feature_snapshot["settings::watermark::show_cheat_name"] = settings::watermark::show_cheat_name;
		feature_snapshot["settings::watermark::show_display_name"] = settings::watermark::show_display_name;
		feature_snapshot["settings::watermark::show_username"] = settings::watermark::show_username;
		feature_snapshot["settings::watermark::show_fps"] = settings::watermark::show_fps;
		feature_snapshot["settings::watermark::show_server_ip"] = settings::watermark::show_server_ip;
		feature_snapshot["settings::watermark::separator_type"] = settings::watermark::separator_type;
		feature_snapshot["settings::watermark::text_color"] = nlohmann::json::array();
		for (const auto value : settings::watermark::text_color) feature_snapshot["settings::watermark::text_color"].push_back(value);
		feature_snapshot["settings::watermark::rainbow"] = settings::watermark::rainbow;
		feature_snapshot["settings::watermark::rainbow_speed"] = settings::watermark::rainbow_speed;
		feature_snapshot["settings::watermark::pos_x"] = settings::watermark::pos_x;
		feature_snapshot["settings::watermark::pos_y"] = settings::watermark::pos_y;
		feature_snapshot["settings::watermark::pos_initialized"] = settings::watermark::pos_initialized;
		feature_snapshot["settings::cilent::fpscaps::enabled"] = settings::cilent::fpscaps::enabled;
		feature_snapshot["spotify::enabled"] = spotify::enabled;

		// User-created presets contain feature settings only. Settings-tab options
		// and the music-player visibility are persisted by __autosave instead.
		if (name != "__autosave")
		{
			static const char* settings_only_keys[] = {
				"settings::menu::menu_keybind",
				"settings::menu::panic_key",
				"settings::menu::watermark",
				"settings::menu::streamproof",
				"settings::menu::vsync",
				"settings::menu::hide_console",
				"settings::menu::performance_mode",
				"settings::ui::watermark",
				"settings::ui::transparent",
				"settings::watermark::show_cheat_name",
				"settings::watermark::show_display_name",
				"settings::watermark::show_username",
				"settings::watermark::show_fps",
				"settings::watermark::show_server_ip",
				"settings::watermark::rainbow",
				"settings::watermark::separator_type",
				"settings::watermark::text_color",
				"settings::watermark::rainbow_speed",
				"settings::watermark::pos_x",
				"settings::watermark::pos_y",
				"settings::watermark::pos_initialized",
				"settings::cilent::fpscaps::enabled",
				"spotify::enabled"
			};
			for (const char* key : settings_only_keys)
				feature_snapshot.erase(key);
		}

		ss << "  \"feature_snapshot\": " << feature_snapshot.dump(4) << "\n";

		// Write to a temporary file first so an interrupted autosave cannot
		// leave the active config truncated or half-written.
		const std::string temp_path = path + ".tmp";
		{
			std::ofstream file(temp_path, std::ios::binary | std::ios::trunc);
			if (!file.is_open())
				return false;

			const std::string contents = ss.str();
			file.write(contents.data(), static_cast<std::streamsize>(contents.size()));
			file.flush();
			if (!file.good())
			{
				file.close();
				std::error_code ec;
				std::filesystem::remove(temp_path, ec);
				return false;
			}
		}

		if (!MoveFileExA(temp_path.c_str(), path.c_str(),
			MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
		{
			std::error_code ec;
			std::filesystem::remove(temp_path, ec);
			return false;
		}
		return true;
	}

	void reset_to_defaults()
	{
		settings::menu::menu_keybind = VK_RSHIFT;
		settings::menu::watermark = false;
		settings::menu::streamproof = false;
		settings::menu::vsync = false;
		settings::menu::performance_mode = false;

		settings::aimbot::enabled = false;
		settings::aimbot::keybind = 0;
		settings::aimbot::activation_mode = 1;
		settings::aimbot::mode = 1;
		settings::aimbot::target_part = 1;
		settings::aimbot::fov = 100.f;
		settings::aimbot::use_fov = false;
		settings::aimbot::draw_fov = false;
		settings::aimbot::fov_circle_colour[0] = 1.f; settings::aimbot::fov_circle_colour[1] = 1.f; settings::aimbot::fov_circle_colour[2] = 1.f; settings::aimbot::fov_circle_colour[3] = 1.f;
		settings::aimbot::fov_outline_colour[0] = 0.f; settings::aimbot::fov_outline_colour[1] = 0.f; settings::aimbot::fov_outline_colour[2] = 0.f; settings::aimbot::fov_outline_colour[3] = 1.f;
		settings::aimbot::smoothing = false;
		settings::aimbot::smoothingx = 10.f;
		settings::aimbot::smoothingy = 10.f;
		settings::aimbot::smoothing_style = 0;
		settings::aimbot::enable_prediction = false;
		settings::aimbot::prediction_x = 10.f;
		settings::aimbot::prediction_y = 10.f;
		settings::aimbot::air_part_enabled = false;
		settings::aimbot::air_part = 1;
		settings::aimbot::air_prediction_enabled = false;
		settings::aimbot::air_prediction_x = 10.f;
		settings::aimbot::air_prediction_y = 10.f;
		settings::aimbot::teamcheck = false;
		settings::aimbot::knock_check = false;
		settings::aimbot::sticky_aim = false;
		settings::aimbot::health_check_enabled = false;
		settings::aimbot::min_health = 0.0f;
		settings::silentaim::enabled = false;
		settings::silentaim::keybind = 0;
		settings::silentaim::activation_mode = 1;
		settings::silentaim::target_part = 1;
		settings::silentaim::fov = 100.f;
		settings::silentaim::use_fov = false;
		settings::silentaim::draw_fov = false;
		settings::silentaim::fov_circle_colour[0] = 1.f; settings::silentaim::fov_circle_colour[1] = 1.f; settings::silentaim::fov_circle_colour[2] = 1.f; settings::silentaim::fov_circle_colour[3] = 1.f;
		settings::silentaim::fov_outline_colour[0] = 0.f; settings::silentaim::fov_outline_colour[1] = 0.f; settings::silentaim::fov_outline_colour[2] = 0.f; settings::silentaim::fov_outline_colour[3] = 1.f;
		settings::silentaim::enable_prediction = false;
		settings::silentaim::prediction_x = 10.f;
		settings::silentaim::prediction_y = 10.f;
		settings::silentaim::sticky_aim = false;
		settings::silentaim::auto_switch = false;
		settings::silentaim::spoof_mouse = true;
		settings::silentaim::use_aimbot_target = false;
		settings::silentaim::teamcheck = false;
		settings::silentaim::guncheck = false;
		settings::silentaim::knock_check = false;
		settings::silentaim::priorities = 0;
		settings::silentaim::health_check_enabled = false;
		settings::silentaim::min_health = 0.0f;
		settings::silentaim::hitchance_enabled = false;
		settings::silentaim::hitchance = 100.0f;

		settings::rage::hitsounds = false;
		settings::rage::combat_teleport::enabled = false;
		settings::rage::combat_teleport::keybind = 0;
		settings::rage::combat_teleport::activation_mode = 1;
		settings::rage::hitsound_type = 0;
		settings::rage::rapidfire = false;
		settings::rage::hipheight::enabled = false;
		settings::rage::hipheight::height = 2.0f;

		settings::visuals::enable_enemies = false;
		settings::visuals::enable_client = false;
		settings::visuals::use_team_color = false;
		settings::visuals::mm2_esp = false;
		settings::visuals::box = false;
		settings::visuals::box_type = 0;
		settings::visuals::box_color[0] = 1.f; settings::visuals::box_color[1] = 1.f; settings::visuals::box_color[2] = 1.f; settings::visuals::box_color[3] = 1.f;
		settings::visuals::box_fill = false;
		settings::visuals::box_fill_color[0] = 0.2f; settings::visuals::box_fill_color[1] = 0.2f; settings::visuals::box_fill_color[2] = 0.2f; settings::visuals::box_fill_color[3] = 0.3f;
		settings::visuals::name = false;
		settings::visuals::name_type = 0;
		settings::visuals::name_display_type = 0;
		settings::visuals::name_color[0] = 1.f; settings::visuals::name_color[1] = 1.f; settings::visuals::name_color[2] = 1.f; settings::visuals::name_color[3] = 1.f;
		settings::visuals::healthbar = false;
		settings::visuals::healthbar_color[0] = 0.f; settings::visuals::healthbar_color[1] = 1.f; settings::visuals::healthbar_color[2] = 0.f; settings::visuals::healthbar_color[3] = 1.f;
		settings::visuals::health_based_healthbar = false;
		settings::visuals::blend = false;
		settings::visuals::name_color_blend_start[0] = 1.f; settings::visuals::name_color_blend_start[1] = 1.f; settings::visuals::name_color_blend_start[2] = 1.f; settings::visuals::name_color_blend_start[3] = 1.f;
		settings::visuals::name_color_blend_end[0] = 0.f; settings::visuals::name_color_blend_end[1] = 0.f; settings::visuals::name_color_blend_end[2] = 1.f; settings::visuals::name_color_blend_end[3] = 1.f;
		settings::visuals::health_percent = false;
		settings::visuals::health_percent_color[0] = 1.f; settings::visuals::health_percent_color[1] = 1.f; settings::visuals::health_percent_color[2] = 1.f; settings::visuals::health_percent_color[3] = 1.f;
		settings::visuals::armorbar = false;
		settings::visuals::armorbar_color[0] = 0.275f; settings::visuals::armorbar_color[1] = 0.627f; settings::visuals::armorbar_color[2] = 1.f; settings::visuals::armorbar_color[3] = 1.f;
		settings::visuals::distance = false;
		settings::visuals::distance_measurement = 0;
		settings::visuals::distance_color[0] = 1.f; settings::visuals::distance_color[1] = 1.f; settings::visuals::distance_color[2] = 1.f; settings::visuals::distance_color[3] = 1.f;
		settings::visuals::tool = false;
		settings::visuals::tool_color[0] = 1.f; settings::visuals::tool_color[1] = 1.f; settings::visuals::tool_color[2] = 1.f; settings::visuals::tool_color[3] = 1.f;
		settings::visuals::esp_font = 0;
		settings::visuals::local_player = false;
		settings::visuals::chams = false;
		settings::visuals::chams_type = 1;
		settings::visuals::chams_fill_color[0] = 1.f; settings::visuals::chams_fill_color[1] = 0.f; settings::visuals::chams_fill_color[2] = 0.f; settings::visuals::chams_fill_color[3] = 0.5f;
		settings::visuals::chams_outline_color[0] = 1.f; settings::visuals::chams_outline_color[1] = 1.f; settings::visuals::chams_outline_color[2] = 1.f; settings::visuals::chams_outline_color[3] = 1.f;
		settings::visuals::chams_fill_enabled = true;
		settings::visuals::chams_outline_enabled = true;
		settings::visuals::highlight_chams_enabled = false;
		settings::visuals::highlight_chams_fill_color[0] = 1.f; settings::visuals::highlight_chams_fill_color[1] = 0.f; settings::visuals::highlight_chams_fill_color[2] = 0.f; settings::visuals::highlight_chams_fill_color[3] = 0.5f;
		settings::visuals::highlight_chams_outline_color[0] = 1.f; settings::visuals::highlight_chams_outline_color[1] = 1.f; settings::visuals::highlight_chams_outline_color[2] = 1.f; settings::visuals::highlight_chams_outline_color[3] = 1.f;
		settings::visuals::highlight_chams_outline_enabled = true;
		settings::visuals::highlight_chams_through_walls = true;
		settings::visuals::highlight_chams_teammates = false;
		settings::visuals::flags = false;
		settings::visuals::flags_state_colour[0] = 1.f; settings::visuals::flags_state_colour[1] = 1.f; settings::visuals::flags_state_colour[2] = 1.f; settings::visuals::flags_state_colour[3] = 1.f;
		settings::visuals::client_box = false;
		settings::visuals::client_box_color[0] = 1.f; settings::visuals::client_box_color[1] = 1.f; settings::visuals::client_box_color[2] = 1.f; settings::visuals::client_box_color[3] = 1.f;
		settings::visuals::client_box_fill = false;
		settings::visuals::client_box_fill_color[0] = 0.2f; settings::visuals::client_box_fill_color[1] = 0.2f; settings::visuals::client_box_fill_color[2] = 0.2f; settings::visuals::client_box_fill_color[3] = 0.3f;
		settings::visuals::client_name = false;
		settings::visuals::client_avatar = false;
		settings::visuals::client_name_color[0] = 1.f; settings::visuals::client_name_color[1] = 1.f; settings::visuals::client_name_color[2] = 1.f; settings::visuals::client_name_color[3] = 1.f;
		settings::visuals::client_healthbar = false;
		settings::visuals::client_healthbar_color[0] = 0.f; settings::visuals::client_healthbar_color[1] = 1.f; settings::visuals::client_healthbar_color[2] = 0.f; settings::visuals::client_healthbar_color[3] = 1.f;
		settings::visuals::client_health_percent = false;
		settings::visuals::client_health_percent_color[0] = 1.f; settings::visuals::client_health_percent_color[1] = 1.f; settings::visuals::client_health_percent_color[2] = 1.f; settings::visuals::client_health_percent_color[3] = 1.f;
		settings::visuals::client_armorbar = false;
		settings::visuals::client_armorbar_color[0] = 0.275f; settings::visuals::client_armorbar_color[1] = 0.627f; settings::visuals::client_armorbar_color[2] = 1.f; settings::visuals::client_armorbar_color[3] = 1.f;
		settings::visuals::client_distance = false;
		settings::visuals::client_distance_color[0] = 1.f; settings::visuals::client_distance_color[1] = 1.f; settings::visuals::client_distance_color[2] = 1.f; settings::visuals::client_distance_color[3] = 1.f;
		settings::visuals::client_tool = false;
		settings::visuals::client_tool_color[0] = 1.f; settings::visuals::client_tool_color[1] = 1.f; settings::visuals::client_tool_color[2] = 1.f; settings::visuals::client_tool_color[3] = 1.f;
		settings::visuals::client_chams = false;
		settings::visuals::client_chams_fill_color[0] = 1.f; settings::visuals::client_chams_fill_color[1] = 0.f; settings::visuals::client_chams_fill_color[2] = 0.f; settings::visuals::client_chams_fill_color[3] = 0.5f;
		settings::visuals::client_chams_outline_color[0] = 1.f; settings::visuals::client_chams_outline_color[1] = 1.f; settings::visuals::client_chams_outline_color[2] = 1.f; settings::visuals::client_chams_outline_color[3] = 1.f;
		settings::visuals::client_flags = false;
		settings::visuals::client_flags_state_colour[0] = 1.f; settings::visuals::client_flags_state_colour[1] = 1.f; settings::visuals::client_flags_state_colour[2] = 1.f; settings::visuals::client_flags_state_colour[3] = 1.f;
		settings::visuals::debug_wallcheck = false;
		settings::visuals::view_hitbox = false;
		settings::visuals::view_hitbox_color[0] = 1.f; settings::visuals::view_hitbox_color[1] = 0.f; settings::visuals::view_hitbox_color[2] = 0.f; settings::visuals::view_hitbox_color[3] = 1.f;
		settings::visuals::fade_in_speed = 5.0f;
		settings::visuals::fade_out_speed = 5.0f;
		settings::visuals::client_headless = false;
		settings::visuals::client_korblox = false;

		// Clear transient player-list state when switching presets.
		settings::rage::playerlist::enabled = false;
		settings::rage::playerlist::is_spectating = false;
		settings::rage::playerlist::has_saved_position = false;
		settings::rage::playerlist::selected_index = -1;
		settings::rage::playerlist::selected_address = 0;
		settings::rage::playerlist::selected_name.clear();
		settings::rage::playerlist::spectate_target_name.clear();
		settings::rage::playerlist::original_camera_subject = 0;
		settings::rage::playerlist::target_name.clear();
		settings::rage::playerlist::target_address = 0;

		settings::movement::speedhack::enabled = false;
		settings::movement::speedhack::mode = 0;
		settings::movement::speedhack::speed = 50.0f;
		settings::movement::speedhack::keybind = 0;
		settings::movement::speedhack::activation_mode = 1;

		settings::movement::jumphack::enabled = false;
		settings::movement::jumphack::value = 50.0f;
		settings::movement::jumphack::keybind = 0;
		settings::movement::jumphack::activation_mode = 1;

		settings::movement::flyhack::enabled = false;
		settings::movement::flyhack::mode = 0;
		settings::movement::flyhack::speed = 50.0f;
		settings::movement::flyhack::keybind = 0;
		settings::movement::flyhack::activation_mode = 1;

		settings::movement::tickrate::enabled = false;
		settings::movement::tickrate::value = 240.0f;

		settings::movement::orbit::enabled = false;
		settings::movement::orbit::orbit_type = 0;
		settings::movement::orbit::speed = 30.0f;
		settings::movement::orbit::radius = 10.0f;
		settings::movement::orbit::height_offset = 10.0f;
		settings::movement::orbit::spectate_target = false;

		settings::lighting::fog::enabled = false;
		settings::lighting::fog::fog_start = 0.0f;
		settings::lighting::fog::fog_end = 500.0f;
		settings::lighting::fog::fog_r = 0.75f;
		settings::lighting::fog::fog_g = 0.75f;
		settings::lighting::fog::fog_b = 0.75f;

		settings::lighting::exposure::enabled = false;
		settings::lighting::exposure::exposure = 0.0f;
		settings::lighting::shadows::disable = false;

		settings::lighting::clocktime::enabled = false;
		settings::lighting::clocktime::clock_time = 12.0f;



		reset_saved_feature_toggles();
	}

	bool load_config(const std::string& name)
	{
		std::string path = get_config_path(name);
		if (path.empty() || !std::filesystem::exists(path))
			return false;

		std::ifstream file(path);
		if (!file.is_open())
			return false;

		std::string json((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
		file.close();

		// Preserve Settings-tab preferences while loading feature presets.
		const int keep_menu_keybind = settings::menu::menu_keybind;
		const int keep_panic_key = settings::menu::panic_key;
		const bool keep_menu_watermark = settings::menu::watermark;
		const bool keep_streamproof = settings::menu::streamproof;
		const bool keep_vsync = settings::menu::vsync;
		const bool keep_hide_console = settings::menu::hide_console;
		const bool keep_performance_mode = settings::menu::performance_mode;
		const bool keep_ui_watermark = settings::ui::watermark;
		const bool keep_fps_cap = settings::cilent::fpscaps::enabled;
		const bool keep_spotify = spotify::enabled;
		const bool keep_wm_cheat = settings::watermark::show_cheat_name;
		const bool keep_wm_display = settings::watermark::show_display_name;
		const bool keep_wm_username = settings::watermark::show_username;
		const bool keep_wm_fps = settings::watermark::show_fps;
		const bool keep_wm_server = settings::watermark::show_server_ip;
		const bool keep_wm_rainbow = settings::watermark::rainbow;
		const int keep_wm_separator = settings::watermark::separator_type;
		const float keep_wm_rainbow_speed = settings::watermark::rainbow_speed;
		const float keep_wm_pos_x = settings::watermark::pos_x;
		const float keep_wm_pos_y = settings::watermark::pos_y;
		const bool keep_wm_pos_initialized = settings::watermark::pos_initialized;
		float keep_wm_text_color[4];
		for (int i = 0; i < 4; ++i) keep_wm_text_color[i] = settings::watermark::text_color[i];

		reset_to_defaults();

		std::string menu_section = extract_section(json, "menu");
		std::string aimbot_section = extract_section(json, "aimbot");
		std::string silentaim_section = extract_section(json, "silentaim");
		std::string rage_section = extract_section(json, "rage");
		std::string visuals_section = extract_section(json, "visuals");
		std::string movement_section = extract_section(json, "movement");
		std::string exploits_section = extract_section(json, "exploits");
		std::string lighting_section = extract_section(json, "lighting");

		std::string speedhack_section = extract_section(movement_section, "speedhack");
		std::string flyhack_section = extract_section(movement_section, "flyhack");
		std::string tickrate_section = extract_section(movement_section, "tickrate");
		std::string orbit_section = extract_section(movement_section, "orbit");
		std::string jumphack_section = extract_section(movement_section, "jumphack");
		std::string fog_section = extract_section(lighting_section, "fog");
		std::string exposure_section = extract_section(lighting_section, "exposure");
		std::string shadows_section = extract_section(lighting_section, "shadows");
		std::string clocktime_section = extract_section(lighting_section, "clocktime");
		std::string auth_section = extract_section(json, "auth");

		if (!menu_section.empty())
		{
			std::string menu_keybind_str = read_string(menu_section, "menu_keybind", "");
			if (!menu_keybind_str.empty())
			{
				settings::menu::menu_keybind = key_name_to_code(menu_keybind_str);
			}
			else
			{
				settings::menu::menu_keybind = read_int(menu_section, "menu_keybind", settings::menu::menu_keybind);
			}
			settings::menu::watermark = read_bool(menu_section, "watermark", settings::menu::watermark);
			settings::menu::streamproof = read_bool(menu_section, "streamproof", settings::menu::streamproof);
			settings::menu::vsync = read_bool(menu_section, "vsync", settings::menu::vsync);
			settings::menu::performance_mode = read_bool(menu_section, "performance_mode", settings::menu::performance_mode);
			settings::cilent::fpscaps::enabled = read_bool(menu_section, "fps_cap_enabled", settings::cilent::fpscaps::enabled);
		}

		if (!aimbot_section.empty())
		{
			settings::aimbot::enabled = read_bool(aimbot_section, "enabled", settings::aimbot::enabled);
			settings::aimbot::keybind = read_int(aimbot_section, "keybind", settings::aimbot::keybind);
			settings::aimbot::activation_mode = read_int(aimbot_section, "activation_mode", settings::aimbot::activation_mode);
			settings::aimbot::mode = read_int(aimbot_section, "mode", settings::aimbot::mode);
			settings::aimbot::target_part = read_int(aimbot_section, "target_part", settings::aimbot::target_part);
			settings::aimbot::fov = read_float(aimbot_section, "fov", settings::aimbot::fov);
			settings::aimbot::use_fov = read_bool(aimbot_section, "use_fov", settings::aimbot::use_fov);
			settings::aimbot::draw_fov = read_bool(aimbot_section, "draw_fov", settings::aimbot::draw_fov);
			read_color(aimbot_section, "fov_circle_colour", settings::aimbot::fov_circle_colour);
			read_color(aimbot_section, "fov_outline_colour", settings::aimbot::fov_outline_colour);
			settings::aimbot::smoothing = read_bool(aimbot_section, "smoothing", settings::aimbot::smoothing);
			settings::aimbot::smoothingx = read_float(aimbot_section, "smoothingx", settings::aimbot::smoothingx);
			settings::aimbot::smoothingy = read_float(aimbot_section, "smoothingy", settings::aimbot::smoothingy);
			settings::aimbot::smoothing_style = read_int(aimbot_section, "smoothing_style", settings::aimbot::smoothing_style);
			settings::aimbot::enable_prediction = read_bool(aimbot_section, "enable_prediction", settings::aimbot::enable_prediction);
			settings::aimbot::prediction_x = read_float(aimbot_section, "prediction_x", settings::aimbot::prediction_x);
			settings::aimbot::prediction_y = read_float(aimbot_section, "prediction_y", settings::aimbot::prediction_y);
			settings::aimbot::air_part_enabled = read_bool(aimbot_section, "air_part_enabled", settings::aimbot::air_part_enabled);
			settings::aimbot::air_part = read_int(aimbot_section, "air_part", settings::aimbot::air_part);
			settings::aimbot::air_prediction_enabled = read_bool(aimbot_section, "air_prediction_enabled", settings::aimbot::air_prediction_enabled);
			settings::aimbot::air_prediction_x = read_float(aimbot_section, "air_prediction_x", settings::aimbot::air_prediction_x);
			settings::aimbot::air_prediction_y = read_float(aimbot_section, "air_prediction_y", settings::aimbot::air_prediction_y);
			settings::aimbot::teamcheck = read_bool(aimbot_section, "teamcheck", settings::aimbot::teamcheck);
			settings::aimbot::knock_check = read_bool(aimbot_section, "knock_check", settings::aimbot::knock_check);
			settings::aimbot::sticky_aim = read_bool(aimbot_section, "sticky_aim", settings::aimbot::sticky_aim);
			settings::aimbot::health_check_enabled = read_bool(aimbot_section, "health_check_enabled", settings::aimbot::health_check_enabled);
			settings::aimbot::min_health = read_float(aimbot_section, "min_health", settings::aimbot::min_health);
			settings::aimbot::triggerbot::enabled = read_bool(aimbot_section, "triggerbot_enabled", settings::aimbot::triggerbot::enabled);
			settings::aimbot::triggerbot::keybind = read_int(aimbot_section, "triggerbot_keybind", settings::aimbot::triggerbot::keybind);
			settings::aimbot::triggerbot::activation_mode = read_int(aimbot_section, "triggerbot_activation_mode", settings::aimbot::triggerbot::activation_mode);
			settings::aimbot::triggerbot::fire_mode = read_int(aimbot_section, "triggerbot_fire_mode", settings::aimbot::triggerbot::fire_mode);
			settings::aimbot::triggerbot::clicks_per_second = read_float(aimbot_section, "triggerbot_clicks_per_second", settings::aimbot::triggerbot::clicks_per_second);
			settings::aimbot::triggerbot::hold_duration = read_float(aimbot_section, "triggerbot_hold_duration", settings::aimbot::triggerbot::hold_duration);
			settings::aimbot::triggerbot::reaction_ms = read_float(aimbot_section, "triggerbot_reaction_ms", settings::aimbot::triggerbot::reaction_ms);
			settings::aimbot::triggerbot::max_distance_enabled = read_bool(aimbot_section, "triggerbot_max_distance_enabled", settings::aimbot::triggerbot::max_distance_enabled);
			settings::aimbot::triggerbot::max_distance = read_float(aimbot_section, "triggerbot_max_distance", settings::aimbot::triggerbot::max_distance);
			settings::aimbot::triggerbot::wallcheck = read_bool(aimbot_section, "triggerbot_wallcheck", settings::aimbot::triggerbot::wallcheck);
		}

		if (!silentaim_section.empty())
		{
			settings::silentaim::enabled = read_bool(silentaim_section, "enabled", settings::silentaim::enabled);
			settings::silentaim::keybind = read_int(silentaim_section, "keybind", settings::silentaim::keybind);
			settings::silentaim::activation_mode = read_int(silentaim_section, "activation_mode", settings::silentaim::activation_mode);
			settings::silentaim::target_part = read_int(silentaim_section, "target_part", settings::silentaim::target_part);
			settings::silentaim::fov = read_float(silentaim_section, "fov", settings::silentaim::fov);
			settings::silentaim::use_fov = read_bool(silentaim_section, "use_fov", settings::silentaim::use_fov);
			settings::silentaim::draw_fov = read_bool(silentaim_section, "draw_fov", settings::silentaim::draw_fov);
			settings::silentaim::attach_fov_to_target = read_bool(silentaim_section, "attach_fov_to_target", settings::silentaim::attach_fov_to_target);
			read_color(silentaim_section, "fov_circle_colour", settings::silentaim::fov_circle_colour);
			read_color(silentaim_section, "fov_outline_colour", settings::silentaim::fov_outline_colour);
			settings::silentaim::enable_prediction = read_bool(silentaim_section, "enable_prediction", settings::silentaim::enable_prediction);
			settings::silentaim::prediction_x = read_float(silentaim_section, "prediction_x", settings::silentaim::prediction_x);
			settings::silentaim::prediction_y = read_float(silentaim_section, "prediction_y", settings::silentaim::prediction_y);
			settings::silentaim::sticky_aim = read_bool(silentaim_section, "sticky_aim", settings::silentaim::sticky_aim);
			settings::silentaim::auto_switch = read_bool(silentaim_section, "auto_switch", settings::silentaim::auto_switch);
			settings::silentaim::spoof_mouse = read_bool(silentaim_section, "spoof_mouse", settings::silentaim::spoof_mouse);
			settings::silentaim::use_aimbot_target = read_bool(silentaim_section, "use_aimbot_target", settings::silentaim::use_aimbot_target);
			settings::silentaim::teamcheck = read_bool(silentaim_section, "teamcheck", settings::silentaim::teamcheck);
			settings::silentaim::guncheck = read_bool(silentaim_section, "guncheck", settings::silentaim::guncheck);
			settings::silentaim::knock_check = read_bool(silentaim_section, "knock_check", settings::silentaim::knock_check);
			settings::silentaim::priorities = read_int(silentaim_section, "priorities", settings::silentaim::priorities);
			settings::silentaim::health_check_enabled = read_bool(silentaim_section, "health_check_enabled", settings::silentaim::health_check_enabled);
			settings::silentaim::hitchance_enabled = read_bool(silentaim_section, "hitchance_enabled", settings::silentaim::hitchance_enabled);
			settings::silentaim::hitchance = read_float(silentaim_section, "hitchance", settings::silentaim::hitchance);
			settings::silentaim::min_health = read_float(silentaim_section, "min_health", settings::silentaim::min_health);
			settings::silentaim::draw_target_dot = read_bool(silentaim_section, "draw_target_dot", settings::silentaim::draw_target_dot);
			read_color(silentaim_section, "target_dot_color", settings::silentaim::target_dot_color);
			settings::silentaim::target_dot_size = read_float(silentaim_section, "target_dot_size", settings::silentaim::target_dot_size);
			settings::silentaim::draw_snap_line = read_bool(silentaim_section, "draw_snap_line", settings::silentaim::draw_snap_line);
			read_color(silentaim_section, "snap_line_color", settings::silentaim::snap_line_color);
			settings::silentaim::triggerbot::enabled = read_bool(silentaim_section, "triggerbot_enabled", settings::silentaim::triggerbot::enabled);
			settings::silentaim::triggerbot::keybind = read_int(silentaim_section, "triggerbot_keybind", settings::silentaim::triggerbot::keybind);
			settings::silentaim::triggerbot::activation_mode = read_int(silentaim_section, "triggerbot_activation_mode", settings::silentaim::triggerbot::activation_mode);
			settings::silentaim::triggerbot::fire_mode = read_int(silentaim_section, "triggerbot_fire_mode", settings::silentaim::triggerbot::fire_mode);
			settings::silentaim::triggerbot::clicks_per_second = read_float(silentaim_section, "triggerbot_clicks_per_second", settings::silentaim::triggerbot::clicks_per_second);
			settings::silentaim::triggerbot::hold_duration = read_float(silentaim_section, "triggerbot_hold_duration", settings::silentaim::triggerbot::hold_duration);
			settings::silentaim::triggerbot::reaction_ms = read_float(silentaim_section, "triggerbot_reaction_ms", settings::silentaim::triggerbot::reaction_ms);
			settings::silentaim::triggerbot::max_distance_enabled = read_bool(silentaim_section, "triggerbot_max_distance_enabled", settings::silentaim::triggerbot::max_distance_enabled);
			settings::silentaim::triggerbot::max_distance = read_float(silentaim_section, "triggerbot_max_distance", settings::silentaim::triggerbot::max_distance);
			settings::silentaim::triggerbot::wallcheck = read_bool(silentaim_section, "triggerbot_wallcheck", settings::silentaim::triggerbot::wallcheck);
		}

		if (!rage_section.empty())
		{
			settings::rage::autokill::enabled = read_bool(rage_section, "combat_teleport_enabled", settings::rage::autokill::enabled);
			settings::rage::autokill::keybind = read_int(rage_section, "combat_teleport_keybind", settings::rage::autokill::keybind);
			settings::rage::autokill::activation_mode = read_int(rage_section, "combat_teleport_activation_mode", settings::rage::autokill::activation_mode);
			settings::rage::hitsounds = read_bool(rage_section, "hitsounds", settings::rage::hitsounds);
			settings::rage::hitsound_type = read_int(rage_section, "hitsound_type", settings::rage::hitsound_type);
			settings::rage::rapidfire = read_bool(rage_section, "rapidfire", settings::rage::rapidfire);
			settings::rage::hipheight::enabled = read_bool(rage_section, "hipheight_enabled", settings::rage::hipheight::enabled);
			settings::rage::hipheight::height = read_float(rage_section, "hipheight_height", settings::rage::hipheight::height);
			settings::rage::spin360::enabled = read_bool(rage_section, "spin360_enabled", settings::rage::spin360::enabled);
			settings::rage::spin360::speed = read_float(rage_section, "spin360_speed", settings::rage::spin360::speed);
			settings::rage::spin360::keybind = read_int(rage_section, "spin360_keybind", settings::rage::spin360::keybind);
			settings::rage::spin360::activation_mode = read_int(rage_section, "spin360_activation_mode", settings::rage::spin360::activation_mode);
			settings::desync::enabled = read_bool(rage_section, "desync_enabled", settings::desync::enabled);
			settings::desync::keybind = read_int(rage_section, "desync_keybind", settings::desync::keybind);
			settings::desync::keybind_mode = read_int(rage_section, "desync_keybind_mode", settings::desync::keybind_mode);
			settings::desync::visualizer::enabled = read_bool(rage_section, "desync_visualizer_enabled", settings::desync::visualizer::enabled);
			read_color(rage_section, "desync_visualizer_color", settings::desync::visualizer::color);
			settings::desync::visualizer::thickness = read_float(rage_section, "desync_visualizer_thickness", settings::desync::visualizer::thickness);
			settings::desync::visualizer::pulse = read_bool(rage_section, "desync_visualizer_pulse", settings::desync::visualizer::pulse);
			settings::magicbullet::enabled = read_bool(rage_section, "magicbullet_enabled", settings::magicbullet::enabled);
			settings::magicbullet::keybind = read_int(rage_section, "magicbullet_keybind", settings::magicbullet::keybind);
			settings::magicbullet::activation_mode = read_int(rage_section, "magicbullet_activation_mode", settings::magicbullet::activation_mode);
			settings::magicbullet::target_source = read_int(rage_section, "magicbullet_target_source", settings::magicbullet::target_source);
			settings::magicbullet::offset_distance = read_float(rage_section, "magicbullet_offset_distance", settings::magicbullet::offset_distance);
			settings::magicbullet::hold_ms = read_int(rage_section, "magicbullet_hold_ms", settings::magicbullet::hold_ms);
			settings::magicbullet::tp_iterations = read_int(rage_section, "magicbullet_tp_iterations", settings::magicbullet::tp_iterations);
			settings::movement::nojumpcooldown::enabled = read_bool(rage_section, "nojumpcooldown", settings::movement::nojumpcooldown::enabled);
		}

		if (!visuals_section.empty())
		{
			settings::visuals::enable_enemies = read_bool(visuals_section, "enable_enemies", settings::visuals::enable_enemies);
			settings::visuals::enable_client = read_bool(visuals_section, "enable_client", settings::visuals::enable_client);
			settings::visuals::use_team_color = read_bool(visuals_section, "use_team_color", settings::visuals::use_team_color);
			settings::visuals::mm2_esp = read_bool(visuals_section, "mm2_esp", settings::visuals::mm2_esp);
			settings::visuals::box = read_bool(visuals_section, "box", settings::visuals::box);
			settings::visuals::box_type = read_int(visuals_section, "box_type", settings::visuals::box_type);
			read_color(visuals_section, "box_color", settings::visuals::box_color);
			settings::visuals::box_fill = read_bool(visuals_section, "box_fill", settings::visuals::box_fill);
			read_color(visuals_section, "box_fill_color", settings::visuals::box_fill_color);
			settings::visuals::name = read_bool(visuals_section, "name", settings::visuals::name);
			settings::visuals::name_type = read_int(visuals_section, "name_type", settings::visuals::name_type);
			settings::visuals::name_display_type = read_int(visuals_section, "name_display_type", settings::visuals::name_display_type);
			read_color(visuals_section, "name_color", settings::visuals::name_color);
			settings::visuals::healthbar = read_bool(visuals_section, "healthbar", settings::visuals::healthbar);
			read_color(visuals_section, "healthbar_color", settings::visuals::healthbar_color);
			settings::visuals::health_based_healthbar = read_bool(visuals_section, "health_based_healthbar", settings::visuals::health_based_healthbar);
			settings::visuals::health_percent = read_bool(visuals_section, "health_percent", settings::visuals::health_percent);
			read_color(visuals_section, "health_percent_color", settings::visuals::health_percent_color);
			settings::visuals::armorbar = read_bool(visuals_section, "armorbar", settings::visuals::armorbar);
			read_color(visuals_section, "armorbar_color", settings::visuals::armorbar_color);
			settings::visuals::distance = read_bool(visuals_section, "distance", settings::visuals::distance);
			settings::visuals::distance_measurement = read_int(visuals_section, "distance_measurement", settings::visuals::distance_measurement);
			read_color(visuals_section, "distance_color", settings::visuals::distance_color);
			settings::visuals::tool = read_bool(visuals_section, "tool", settings::visuals::tool);
			read_color(visuals_section, "tool_color", settings::visuals::tool_color);
			settings::visuals::esp_font = read_int(visuals_section, "esp_font", settings::visuals::esp_font);
			settings::visuals::local_player = read_bool(visuals_section, "local_player", settings::visuals::local_player);
			settings::visuals::chams = read_bool(visuals_section, "chams", settings::visuals::chams);
			settings::visuals::chams_type = read_int(visuals_section, "chams_type", settings::visuals::chams_type);
			read_color(visuals_section, "chams_fill_color", settings::visuals::chams_fill_color);
			read_color(visuals_section, "chams_outline_color", settings::visuals::chams_outline_color);
			settings::visuals::chams_fill_enabled = read_bool(visuals_section, "chams_fill_enabled", settings::visuals::chams_fill_enabled);
			settings::visuals::chams_outline_enabled = read_bool(visuals_section, "chams_outline_enabled", settings::visuals::chams_outline_enabled);
			settings::visuals::highlight_chams_enabled = read_bool(visuals_section, "highlight_chams_enabled", settings::visuals::highlight_chams_enabled);
			read_color(visuals_section, "highlight_chams_fill_color", settings::visuals::highlight_chams_fill_color);
			read_color(visuals_section, "highlight_chams_outline_color", settings::visuals::highlight_chams_outline_color);
			settings::visuals::highlight_chams_outline_enabled = read_bool(visuals_section, "highlight_chams_outline_enabled", settings::visuals::highlight_chams_outline_enabled);
			settings::visuals::highlight_chams_through_walls = read_bool(visuals_section, "highlight_chams_through_walls", settings::visuals::highlight_chams_through_walls);
			settings::visuals::highlight_chams_teammates = read_bool(visuals_section, "highlight_chams_teammates", settings::visuals::highlight_chams_teammates);
			settings::visuals::target_warning_icon = read_bool(visuals_section, "target_warning_icon", settings::visuals::target_warning_icon);
			settings::visuals::target_warning_icon_size = read_float(visuals_section, "target_warning_icon_size", settings::visuals::target_warning_icon_size);
			settings::visuals::flags = read_bool(visuals_section, "flags", settings::visuals::flags);
			read_color(visuals_section, "flags_state_colour", settings::visuals::flags_state_colour);
			settings::visuals::blend = read_bool(visuals_section, "blend", settings::visuals::blend);
			read_color(visuals_section, "name_color_blend_start", settings::visuals::name_color_blend_start);
			read_color(visuals_section, "name_color_blend_end", settings::visuals::name_color_blend_end);
			read_color(visuals_section, "colorblend_start", settings::visuals::name_color_blend_start);
			read_color(visuals_section, "colorblend_end", settings::visuals::name_color_blend_end);

			{
				bool old_blend_name = read_bool(visuals_section, "blend_name", false);
				if (old_blend_name && !settings::visuals::blend)
					settings::visuals::blend = true;
			}

			settings::visuals::client_box = read_bool(visuals_section, "client_box", settings::visuals::client_box);
			read_color(visuals_section, "client_box_color", settings::visuals::client_box_color);
			settings::visuals::client_box_fill = read_bool(visuals_section, "client_box_fill", settings::visuals::client_box_fill);
			read_color(visuals_section, "client_box_fill_color", settings::visuals::client_box_fill_color);
			settings::visuals::client_name = read_bool(visuals_section, "client_name", settings::visuals::client_name);
			settings::visuals::client_avatar = read_bool(visuals_section, "client_avatar", settings::visuals::client_avatar);
			read_color(visuals_section, "client_name_color", settings::visuals::client_name_color);
			settings::visuals::client_healthbar = read_bool(visuals_section, "client_healthbar", settings::visuals::client_healthbar);
			read_color(visuals_section, "client_healthbar_color", settings::visuals::client_healthbar_color);
			settings::visuals::client_health_percent = read_bool(visuals_section, "client_health_percent", settings::visuals::client_health_percent);
			read_color(visuals_section, "client_health_percent_color", settings::visuals::client_health_percent_color);
			settings::visuals::client_armorbar = read_bool(visuals_section, "client_armorbar", settings::visuals::client_armorbar);
			read_color(visuals_section, "client_armorbar_color", settings::visuals::client_armorbar_color);
			settings::visuals::client_distance = read_bool(visuals_section, "client_distance", settings::visuals::client_distance);
			read_color(visuals_section, "client_distance_color", settings::visuals::client_distance_color);
			settings::visuals::client_tool = read_bool(visuals_section, "client_tool", settings::visuals::client_tool);
			read_color(visuals_section, "client_tool_color", settings::visuals::client_tool_color);
			settings::visuals::client_chams = read_bool(visuals_section, "client_chams", settings::visuals::client_chams);
			read_color(visuals_section, "client_chams_fill_color", settings::visuals::client_chams_fill_color);
			read_color(visuals_section, "client_chams_outline_color", settings::visuals::client_chams_outline_color);
			settings::visuals::client_flags = read_bool(visuals_section, "client_flags", settings::visuals::client_flags);
			read_color(visuals_section, "client_flags_state_colour", settings::visuals::client_flags_state_colour);
			settings::visuals::client_headless = read_bool(visuals_section, "client_headless", settings::visuals::client_headless);
			settings::visuals::client_korblox = read_bool(visuals_section, "client_korblox", settings::visuals::client_korblox);
			settings::visuals::debug_wallcheck = read_bool(visuals_section, "debug_wallcheck", settings::visuals::debug_wallcheck);
			settings::visuals::view_hitbox = read_bool(visuals_section, "view_hitbox", settings::visuals::view_hitbox);
			read_color(visuals_section, "view_hitbox_color", settings::visuals::view_hitbox_color);
			settings::visuals::fade_in_speed = read_float(visuals_section, "fade_in_speed", settings::visuals::fade_in_speed);
			settings::visuals::fade_out_speed = read_float(visuals_section, "fade_out_speed", settings::visuals::fade_out_speed);
		}

		if (!speedhack_section.empty())
		{
			settings::movement::speedhack::enabled = read_bool(speedhack_section, "enabled", settings::movement::speedhack::enabled);
			settings::movement::speedhack::mode = read_int(speedhack_section, "mode", settings::movement::speedhack::mode);
			settings::movement::speedhack::speed = read_float(speedhack_section, "speed", settings::movement::speedhack::speed);
			settings::movement::speedhack::keybind = read_int(speedhack_section, "keybind", settings::movement::speedhack::keybind);
			settings::movement::speedhack::activation_mode = read_int(speedhack_section, "activation_mode", settings::movement::speedhack::activation_mode);
		}

		if (!jumphack_section.empty())
		{
			settings::movement::jumphack::enabled = read_bool(jumphack_section, "enabled", settings::movement::jumphack::enabled);
			settings::movement::jumphack::value = read_float(jumphack_section, "value", settings::movement::jumphack::value);
			settings::movement::jumphack::keybind = read_int(jumphack_section, "keybind", settings::movement::jumphack::keybind);
			settings::movement::jumphack::activation_mode = read_int(jumphack_section, "activation_mode", settings::movement::jumphack::activation_mode);
		}

		if (!flyhack_section.empty())
		{
			settings::movement::flyhack::enabled = read_bool(flyhack_section, "enabled", settings::movement::flyhack::enabled);
			settings::movement::flyhack::mode = read_int(flyhack_section, "mode", settings::movement::flyhack::mode);
			settings::movement::flyhack::speed = read_float(flyhack_section, "speed", settings::movement::flyhack::speed);
			settings::movement::flyhack::keybind = read_int(flyhack_section, "keybind", settings::movement::flyhack::keybind);
			settings::movement::flyhack::activation_mode = read_int(flyhack_section, "activation_mode", settings::movement::flyhack::activation_mode);
		}

		if (!tickrate_section.empty())
		{
			settings::movement::tickrate::enabled = read_bool(tickrate_section, "enabled", settings::movement::tickrate::enabled);
			settings::movement::tickrate::value = read_float(tickrate_section, "value", settings::movement::tickrate::value);
		}

		if (!orbit_section.empty())
		{
			settings::movement::orbit::enabled = read_bool(orbit_section, "enabled", settings::movement::orbit::enabled);
			settings::movement::orbit::orbit_type = read_int(orbit_section, "orbit_type", settings::movement::orbit::orbit_type);
			settings::movement::orbit::speed = read_float(orbit_section, "speed", settings::movement::orbit::speed);
			settings::movement::orbit::radius = read_float(orbit_section, "radius", settings::movement::orbit::radius);
			settings::movement::orbit::height_offset = read_float(orbit_section, "height_offset", settings::movement::orbit::height_offset);
			settings::movement::orbit::spectate_target = read_bool(orbit_section, "spectate_target", settings::movement::orbit::spectate_target);
		}

		std::string antiafk_section = extract_section(exploits_section, "antiafk");
		if (!antiafk_section.empty())
		{
			settings::exploits::antiafk::enabled = read_bool(antiafk_section, "enabled", settings::exploits::antiafk::enabled);
		}

		std::string freezeplayer_section = extract_section(exploits_section, "freezeplayer");
		if (!freezeplayer_section.empty())
		{
			settings::exploits::freezeplayer::enabled = read_bool(freezeplayer_section, "enabled", settings::exploits::freezeplayer::enabled);
			settings::exploits::freezeplayer::keybind = read_int(freezeplayer_section, "keybind", settings::exploits::freezeplayer::keybind);
			settings::exploits::freezeplayer::activation_mode = read_int(freezeplayer_section, "activation_mode", settings::exploits::freezeplayer::activation_mode);
		}


		if (!fog_section.empty())
		{
			settings::lighting::fog::enabled = read_bool(fog_section, "enabled", settings::lighting::fog::enabled);
			settings::lighting::fog::fog_start = read_float(fog_section, "fog_start", settings::lighting::fog::fog_start);
			settings::lighting::fog::fog_end = read_float(fog_section, "fog_end", settings::lighting::fog::fog_end);
			settings::lighting::fog::fog_r = read_float(fog_section, "fog_r", settings::lighting::fog::fog_r);
			settings::lighting::fog::fog_g = read_float(fog_section, "fog_g", settings::lighting::fog::fog_g);
			settings::lighting::fog::fog_b = read_float(fog_section, "fog_b", settings::lighting::fog::fog_b);
		}

		if (!exposure_section.empty())
		{
			settings::lighting::exposure::enabled = read_bool(exposure_section, "enabled", settings::lighting::exposure::enabled);
			settings::lighting::exposure::exposure = read_float(exposure_section, "value", settings::lighting::exposure::exposure);
		}
		if (!shadows_section.empty())
		{
			settings::lighting::shadows::disable = read_bool(shadows_section, "disable", settings::lighting::shadows::disable);
		}

		if (!clocktime_section.empty())
		{
			settings::lighting::clocktime::enabled = read_bool(clocktime_section, "enabled", settings::lighting::clocktime::enabled);
			settings::lighting::clocktime::clock_time = read_float(clocktime_section, "clock_time", settings::lighting::clocktime::clock_time);
		}

		// Older configs stored the watermark switch in the legacy menu section.
		// Newer feature_snapshot data (when present) overrides this fallback.
		settings::ui::watermark = settings::menu::watermark;

		// Restore every saved feature setting after legacy config fields.
		try
		{
			const nlohmann::json root = nlohmann::json::parse(json);
			if (root.contains("feature_snapshot") && root["feature_snapshot"].is_object())
			{
				const nlohmann::json& feature_snapshot = root["feature_snapshot"];
				// Restore Settings tab preferences.
				apply_snapshot_value(feature_snapshot, "settings::menu::menu_keybind", settings::menu::menu_keybind);
				apply_snapshot_value(feature_snapshot, "settings::menu::panic_key", settings::menu::panic_key);
				apply_snapshot_value(feature_snapshot, "settings::menu::watermark", settings::menu::watermark);
				apply_snapshot_value(feature_snapshot, "settings::menu::streamproof", settings::menu::streamproof);
				apply_snapshot_value(feature_snapshot, "settings::menu::vsync", settings::menu::vsync);
				apply_snapshot_value(feature_snapshot, "settings::menu::hide_console", settings::menu::hide_console);
				apply_snapshot_value(feature_snapshot, "settings::menu::performance_mode", settings::menu::performance_mode);
				apply_snapshot_value(feature_snapshot, "settings::ui::watermark", settings::ui::watermark);
				apply_snapshot_value(feature_snapshot, "settings::ui::transparent", settings::ui::transparent);
				apply_snapshot_value(feature_snapshot, "settings::watermark::show_cheat_name", settings::watermark::show_cheat_name);
				apply_snapshot_value(feature_snapshot, "settings::watermark::show_display_name", settings::watermark::show_display_name);
				apply_snapshot_value(feature_snapshot, "settings::watermark::show_username", settings::watermark::show_username);
				apply_snapshot_value(feature_snapshot, "settings::watermark::show_fps", settings::watermark::show_fps);
				apply_snapshot_value(feature_snapshot, "settings::watermark::show_server_ip", settings::watermark::show_server_ip);
				apply_snapshot_value(feature_snapshot, "settings::watermark::separator_type", settings::watermark::separator_type);
				apply_snapshot_value(feature_snapshot, "settings::watermark::rainbow", settings::watermark::rainbow);
				apply_snapshot_value(feature_snapshot, "settings::watermark::rainbow_speed", settings::watermark::rainbow_speed);
				apply_snapshot_value(feature_snapshot, "settings::watermark::pos_x", settings::watermark::pos_x);
				apply_snapshot_value(feature_snapshot, "settings::watermark::pos_y", settings::watermark::pos_y);
				apply_snapshot_value(feature_snapshot, "settings::watermark::pos_initialized", settings::watermark::pos_initialized);
				apply_snapshot_value(feature_snapshot, "settings::cilent::fpscaps::enabled", settings::cilent::fpscaps::enabled);
				apply_snapshot_value(feature_snapshot, "spotify::enabled", spotify::enabled);
				try {
					if (feature_snapshot.contains("settings::watermark::text_color") &&
						feature_snapshot["settings::watermark::text_color"].is_array() &&
						feature_snapshot["settings::watermark::text_color"].size() == 4) {
						for (size_t i = 0; i < 4; ++i)
							settings::watermark::text_color[i] = feature_snapshot["settings::watermark::text_color"][i].get<float>();
					}
				} catch (...) {}

				apply_snapshot_value(feature_snapshot, "settings::aimbot::enabled", settings::aimbot::enabled);
				apply_snapshot_value(feature_snapshot, "settings::aimbot::keybind", settings::aimbot::keybind);
				apply_snapshot_value(feature_snapshot, "settings::aimbot::activation_mode", settings::aimbot::activation_mode);
				apply_snapshot_value(feature_snapshot, "settings::aimbot::mode", settings::aimbot::mode);
				apply_snapshot_value(feature_snapshot, "settings::aimbot::target_part", settings::aimbot::target_part);
				apply_snapshot_value(feature_snapshot, "settings::aimbot::air_part_enabled", settings::aimbot::air_part_enabled);
				apply_snapshot_value(feature_snapshot, "settings::aimbot::air_part", settings::aimbot::air_part);
				apply_snapshot_value(feature_snapshot, "settings::aimbot::fov", settings::aimbot::fov);
				apply_snapshot_value(feature_snapshot, "settings::aimbot::use_fov", settings::aimbot::use_fov);
				apply_snapshot_value(feature_snapshot, "settings::aimbot::draw_fov", settings::aimbot::draw_fov);
		try
		{
			if (feature_snapshot.contains("settings::aimbot::fov_circle_colour") && feature_snapshot["settings::aimbot::fov_circle_colour"].is_array() && feature_snapshot["settings::aimbot::fov_circle_colour"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::aimbot::fov_circle_colour[i] = feature_snapshot["settings::aimbot::fov_circle_colour"][i].get<float>();
					}
		}
		catch (...) {}
		try
		{
			if (feature_snapshot.contains("settings::aimbot::fov_outline_colour") && feature_snapshot["settings::aimbot::fov_outline_colour"].is_array() && feature_snapshot["settings::aimbot::fov_outline_colour"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::aimbot::fov_outline_colour[i] = feature_snapshot["settings::aimbot::fov_outline_colour"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::aimbot::smoothing", settings::aimbot::smoothing);
				apply_snapshot_value(feature_snapshot, "settings::aimbot::smoothingx", settings::aimbot::smoothingx);
				apply_snapshot_value(feature_snapshot, "settings::aimbot::smoothingy", settings::aimbot::smoothingy);
				apply_snapshot_value(feature_snapshot, "settings::aimbot::enable_prediction", settings::aimbot::enable_prediction);
				apply_snapshot_value(feature_snapshot, "settings::aimbot::prediction_x", settings::aimbot::prediction_x);
				apply_snapshot_value(feature_snapshot, "settings::aimbot::prediction_y", settings::aimbot::prediction_y);
				apply_snapshot_value(feature_snapshot, "settings::aimbot::air_prediction_enabled", settings::aimbot::air_prediction_enabled);
				apply_snapshot_value(feature_snapshot, "settings::aimbot::air_prediction_x", settings::aimbot::air_prediction_x);
				apply_snapshot_value(feature_snapshot, "settings::aimbot::air_prediction_y", settings::aimbot::air_prediction_y);
				apply_snapshot_value(feature_snapshot, "settings::aimbot::smoothing_style", settings::aimbot::smoothing_style);
				apply_snapshot_value(feature_snapshot, "settings::aimbot::teamcheck", settings::aimbot::teamcheck);
				apply_snapshot_value(feature_snapshot, "settings::aimbot::knock_check", settings::aimbot::knock_check);
				apply_snapshot_value(feature_snapshot, "settings::aimbot::sticky_aim", settings::aimbot::sticky_aim);
				apply_snapshot_value(feature_snapshot, "settings::aimbot::visible_check", settings::aimbot::visible_check);
				apply_snapshot_value(feature_snapshot, "settings::aimbot::health_check_enabled", settings::aimbot::health_check_enabled);
				apply_snapshot_value(feature_snapshot, "settings::aimbot::min_health", settings::aimbot::min_health);
				apply_snapshot_value(feature_snapshot, "settings::aimbot::triggerbot::enabled", settings::aimbot::triggerbot::enabled);
				apply_snapshot_value(feature_snapshot, "settings::aimbot::triggerbot::keybind", settings::aimbot::triggerbot::keybind);
				apply_snapshot_value(feature_snapshot, "settings::aimbot::triggerbot::activation_mode", settings::aimbot::triggerbot::activation_mode);
				apply_snapshot_value(feature_snapshot, "settings::aimbot::triggerbot::fire_mode", settings::aimbot::triggerbot::fire_mode);
				apply_snapshot_value(feature_snapshot, "settings::aimbot::triggerbot::clicks_per_second", settings::aimbot::triggerbot::clicks_per_second);
				apply_snapshot_value(feature_snapshot, "settings::aimbot::triggerbot::hold_duration", settings::aimbot::triggerbot::hold_duration);
				apply_snapshot_value(feature_snapshot, "settings::aimbot::triggerbot::reaction_ms", settings::aimbot::triggerbot::reaction_ms);
				apply_snapshot_value(feature_snapshot, "settings::aimbot::triggerbot::max_distance", settings::aimbot::triggerbot::max_distance);
				apply_snapshot_value(feature_snapshot, "settings::aimbot::triggerbot::max_distance_enabled", settings::aimbot::triggerbot::max_distance_enabled);
				apply_snapshot_value(feature_snapshot, "settings::aimbot::triggerbot::wallcheck", settings::aimbot::triggerbot::wallcheck);
				apply_snapshot_value(feature_snapshot, "settings::aimbot::offset_enabled", settings::aimbot::offset_enabled);
				apply_snapshot_value(feature_snapshot, "settings::aimbot::offset_x", settings::aimbot::offset_x);
				apply_snapshot_value(feature_snapshot, "settings::aimbot::offset_y", settings::aimbot::offset_y);
				apply_snapshot_value(feature_snapshot, "settings::aimbot::ai_silent_y_offset", settings::aimbot::ai_silent_y_offset);
				apply_snapshot_value(feature_snapshot, "settings::aimbot::crosshair", settings::aimbot::crosshair);
				apply_snapshot_value(feature_snapshot, "settings::aimbot::crosshair_dot", settings::aimbot::crosshair_dot);
				apply_snapshot_value(feature_snapshot, "settings::aimbot::crosshair_dot_size", settings::aimbot::crosshair_dot_size);
				apply_snapshot_value(feature_snapshot, "settings::aimbot::crosshair_bars", settings::aimbot::crosshair_bars);
				apply_snapshot_value(feature_snapshot, "settings::aimbot::crosshair_line_length", settings::aimbot::crosshair_line_length);
		try
		{
			if (feature_snapshot.contains("settings::aimbot::crosshair_color") && feature_snapshot["settings::aimbot::crosshair_color"].is_array() && feature_snapshot["settings::aimbot::crosshair_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::aimbot::crosshair_color[i] = feature_snapshot["settings::aimbot::crosshair_color"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::aimbot::crosshair_label", settings::aimbot::crosshair_label);
		try
		{
			if (feature_snapshot.contains("settings::aimbot::crosshair_label_text") && feature_snapshot["settings::aimbot::crosshair_label_text"].is_string())
					{
						const std::string value = feature_snapshot["settings::aimbot::crosshair_label_text"].get<std::string>();
						strncpy_s(settings::aimbot::crosshair_label_text, sizeof(settings::aimbot::crosshair_label_text), value.c_str(), _TRUNCATE);
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::rage::autokill::enabled", settings::rage::autokill::enabled);
				apply_snapshot_value(feature_snapshot, "settings::rage::autokill::keybind", settings::rage::autokill::keybind);
				apply_snapshot_value(feature_snapshot, "settings::rage::autokill::activation_mode", settings::rage::autokill::activation_mode);
				apply_snapshot_value(feature_snapshot, "settings::rage::combat_teleport::enabled", settings::rage::combat_teleport::enabled);
				apply_snapshot_value(feature_snapshot, "settings::rage::combat_teleport::keybind", settings::rage::combat_teleport::keybind);
				apply_snapshot_value(feature_snapshot, "settings::rage::combat_teleport::activation_mode", settings::rage::combat_teleport::activation_mode);
				apply_snapshot_value(feature_snapshot, "settings::rage::infiniteshot::enabled", settings::rage::infiniteshot::enabled);
				apply_snapshot_value(feature_snapshot, "settings::rage::hitsounds", settings::rage::hitsounds);
				apply_snapshot_value(feature_snapshot, "settings::rage::playerlist::enabled", settings::rage::playerlist::enabled);
				apply_snapshot_value(feature_snapshot, "settings::rage::hitsound_type", settings::rage::hitsound_type);
				apply_snapshot_value(feature_snapshot, "settings::rage::hitsound_method", settings::rage::hitsound_method);
				apply_snapshot_value(feature_snapshot, "settings::rage::rapidfire", settings::rage::rapidfire);
				apply_snapshot_value(feature_snapshot, "settings::rage::fling", settings::rage::fling);
				apply_snapshot_value(feature_snapshot, "settings::rage::fling_keybind", settings::rage::fling_keybind);
				apply_snapshot_value(feature_snapshot, "settings::rage::fling_activation_mode", settings::rage::fling_activation_mode);
				apply_snapshot_value(feature_snapshot, "settings::rage::noclip", settings::rage::noclip);
				apply_snapshot_value(feature_snapshot, "settings::rage::hit_tracers", settings::rage::hit_tracers);
		try
		{
			if (feature_snapshot.contains("settings::rage::hit_tracers_color") && feature_snapshot["settings::rage::hit_tracers_color"].is_array() && feature_snapshot["settings::rage::hit_tracers_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::rage::hit_tracers_color[i] = feature_snapshot["settings::rage::hit_tracers_color"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::rage::hit_tracers_duration", settings::rage::hit_tracers_duration);
				apply_snapshot_value(feature_snapshot, "settings::rage::snow_mode", settings::rage::snow_mode);
				apply_snapshot_value(feature_snapshot, "settings::rage::hipheight::enabled", settings::rage::hipheight::enabled);
				apply_snapshot_value(feature_snapshot, "settings::rage::hipheight::height", settings::rage::hipheight::height);
				apply_snapshot_value(feature_snapshot, "settings::rage::hitbox_expander::enabled", settings::rage::hitbox_expander::enabled);
				apply_snapshot_value(feature_snapshot, "settings::rage::hitbox_expander::target_part", settings::rage::hitbox_expander::target_part);
				apply_snapshot_value(feature_snapshot, "settings::rage::hitbox_expander::size_x", settings::rage::hitbox_expander::size_x);
				apply_snapshot_value(feature_snapshot, "settings::rage::hitbox_expander::size_y", settings::rage::hitbox_expander::size_y);
				apply_snapshot_value(feature_snapshot, "settings::rage::hitbox_expander::size_z", settings::rage::hitbox_expander::size_z);
				apply_snapshot_value(feature_snapshot, "settings::rage::hitbox_expander::knock_check", settings::rage::hitbox_expander::knock_check);
				apply_snapshot_value(feature_snapshot, "settings::rage::spin360::enabled", settings::rage::spin360::enabled);
				apply_snapshot_value(feature_snapshot, "settings::rage::spin360::speed", settings::rage::spin360::speed);
				apply_snapshot_value(feature_snapshot, "settings::rage::spin360::keybind", settings::rage::spin360::keybind);
				apply_snapshot_value(feature_snapshot, "settings::rage::spin360::activation_mode", settings::rage::spin360::activation_mode);
				apply_snapshot_value(feature_snapshot, "settings::desync::enabled", settings::desync::enabled);
				apply_snapshot_value(feature_snapshot, "settings::desync::keybind", settings::desync::keybind);
				apply_snapshot_value(feature_snapshot, "settings::desync::keybind_mode", settings::desync::keybind_mode);
				apply_snapshot_value(feature_snapshot, "settings::desync::visualizer::enabled", settings::desync::visualizer::enabled);
		try
		{
			if (feature_snapshot.contains("settings::desync::visualizer::color") && feature_snapshot["settings::desync::visualizer::color"].is_array() && feature_snapshot["settings::desync::visualizer::color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::desync::visualizer::color[i] = feature_snapshot["settings::desync::visualizer::color"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::desync::visualizer::thickness", settings::desync::visualizer::thickness);
				apply_snapshot_value(feature_snapshot, "settings::desync::visualizer::pulse", settings::desync::visualizer::pulse);
				apply_snapshot_value(feature_snapshot, "settings::magicbullet::enabled", settings::magicbullet::enabled);
				apply_snapshot_value(feature_snapshot, "settings::magicbullet::keybind", settings::magicbullet::keybind);
				apply_snapshot_value(feature_snapshot, "settings::magicbullet::activation_mode", settings::magicbullet::activation_mode);
				apply_snapshot_value(feature_snapshot, "settings::magicbullet::target_source", settings::magicbullet::target_source);
				apply_snapshot_value(feature_snapshot, "settings::magicbullet::offset_distance", settings::magicbullet::offset_distance);
				apply_snapshot_value(feature_snapshot, "settings::magicbullet::hold_ms", settings::magicbullet::hold_ms);
				apply_snapshot_value(feature_snapshot, "settings::magicbullet::tp_iterations", settings::magicbullet::tp_iterations);
				apply_snapshot_value(feature_snapshot, "settings::custom_entities::current_input", settings::custom_entities::current_input);
				apply_snapshot_value(feature_snapshot, "settings::custom_entities::show_custom_entities", settings::custom_entities::show_custom_entities);
				apply_snapshot_value(feature_snapshot, "settings::custom_entities::auto_refresh", settings::custom_entities::auto_refresh);
				apply_snapshot_value(feature_snapshot, "settings::custom_entities::refresh_rate", settings::custom_entities::refresh_rate);
				apply_snapshot_value(feature_snapshot, "settings::ui::watermark", settings::ui::watermark);
				apply_snapshot_value(feature_snapshot, "settings::watermark::show_cheat_name", settings::watermark::show_cheat_name);
				apply_snapshot_value(feature_snapshot, "settings::watermark::show_display_name", settings::watermark::show_display_name);
				apply_snapshot_value(feature_snapshot, "settings::watermark::show_username", settings::watermark::show_username);
				apply_snapshot_value(feature_snapshot, "settings::watermark::show_fps", settings::watermark::show_fps);
				apply_snapshot_value(feature_snapshot, "settings::watermark::show_server_ip", settings::watermark::show_server_ip);
				apply_snapshot_value(feature_snapshot, "settings::watermark::rainbow", settings::watermark::rainbow);
				apply_snapshot_value(feature_snapshot, "spotify::enabled", spotify::enabled);
				try
				{
					auto dex_it = feature_snapshot.find("render_config_state::dex_enabled");
					if (dex_it != feature_snapshot.end() && dex_it->is_boolean())
						render_config_state::set_dex_enabled(dex_it->get<bool>());
				}
				catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::silentaim::enabled", settings::silentaim::enabled);
				apply_snapshot_value(feature_snapshot, "settings::silentaim::keybind", settings::silentaim::keybind);
				apply_snapshot_value(feature_snapshot, "settings::silentaim::activation_mode", settings::silentaim::activation_mode);
				apply_snapshot_value(feature_snapshot, "settings::silentaim::target_part", settings::silentaim::target_part);
				apply_snapshot_value(feature_snapshot, "settings::silentaim::fov", settings::silentaim::fov);
				apply_snapshot_value(feature_snapshot, "settings::silentaim::use_fov", settings::silentaim::use_fov);
				apply_snapshot_value(feature_snapshot, "settings::silentaim::draw_fov", settings::silentaim::draw_fov);
				apply_snapshot_value(feature_snapshot, "settings::silentaim::attach_fov_to_target", settings::silentaim::attach_fov_to_target);
		try
		{
			if (feature_snapshot.contains("settings::silentaim::fov_circle_colour") && feature_snapshot["settings::silentaim::fov_circle_colour"].is_array() && feature_snapshot["settings::silentaim::fov_circle_colour"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::silentaim::fov_circle_colour[i] = feature_snapshot["settings::silentaim::fov_circle_colour"][i].get<float>();
					}
		}
		catch (...) {}
		try
		{
			if (feature_snapshot.contains("settings::silentaim::fov_outline_colour") && feature_snapshot["settings::silentaim::fov_outline_colour"].is_array() && feature_snapshot["settings::silentaim::fov_outline_colour"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::silentaim::fov_outline_colour[i] = feature_snapshot["settings::silentaim::fov_outline_colour"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::silentaim::enable_prediction", settings::silentaim::enable_prediction);
				apply_snapshot_value(feature_snapshot, "settings::silentaim::prediction_x", settings::silentaim::prediction_x);
				apply_snapshot_value(feature_snapshot, "settings::silentaim::prediction_y", settings::silentaim::prediction_y);
				apply_snapshot_value(feature_snapshot, "settings::silentaim::sticky_aim", settings::silentaim::sticky_aim);
				apply_snapshot_value(feature_snapshot, "settings::silentaim::auto_switch", settings::silentaim::auto_switch);
				apply_snapshot_value(feature_snapshot, "settings::silentaim::spoof_mouse", settings::silentaim::spoof_mouse);
				apply_snapshot_value(feature_snapshot, "settings::silentaim::use_aimbot_target", settings::silentaim::use_aimbot_target);
				apply_snapshot_value(feature_snapshot, "settings::silentaim::teamcheck", settings::silentaim::teamcheck);
				apply_snapshot_value(feature_snapshot, "settings::silentaim::guncheck", settings::silentaim::guncheck);
				apply_snapshot_value(feature_snapshot, "settings::silentaim::knock_check", settings::silentaim::knock_check);
				apply_snapshot_value(feature_snapshot, "settings::silentaim::priorities", settings::silentaim::priorities);
				apply_snapshot_value(feature_snapshot, "settings::silentaim::health_check_enabled", settings::silentaim::health_check_enabled);
				apply_snapshot_value(feature_snapshot, "settings::silentaim::min_health", settings::silentaim::min_health);
				apply_snapshot_value(feature_snapshot, "settings::silentaim::hitchance_enabled", settings::silentaim::hitchance_enabled);
				apply_snapshot_value(feature_snapshot, "settings::silentaim::hitchance", settings::silentaim::hitchance);
				apply_snapshot_value(feature_snapshot, "settings::silentaim::draw_target_dot", settings::silentaim::draw_target_dot);
		try
		{
			if (feature_snapshot.contains("settings::silentaim::target_dot_color") && feature_snapshot["settings::silentaim::target_dot_color"].is_array() && feature_snapshot["settings::silentaim::target_dot_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::silentaim::target_dot_color[i] = feature_snapshot["settings::silentaim::target_dot_color"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::silentaim::target_dot_size", settings::silentaim::target_dot_size);
				apply_snapshot_value(feature_snapshot, "settings::silentaim::draw_snap_line", settings::silentaim::draw_snap_line);
		try
		{
			if (feature_snapshot.contains("settings::silentaim::snap_line_color") && feature_snapshot["settings::silentaim::snap_line_color"].is_array() && feature_snapshot["settings::silentaim::snap_line_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::silentaim::snap_line_color[i] = feature_snapshot["settings::silentaim::snap_line_color"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::silentaim::wallbang_enabled", settings::silentaim::wallbang_enabled);
				apply_snapshot_value(feature_snapshot, "settings::silentaim::scale", settings::silentaim::scale);
				apply_snapshot_value(feature_snapshot, "settings::silentaim::triggerbot::enabled", settings::silentaim::triggerbot::enabled);
				apply_snapshot_value(feature_snapshot, "settings::silentaim::triggerbot::keybind", settings::silentaim::triggerbot::keybind);
				apply_snapshot_value(feature_snapshot, "settings::silentaim::triggerbot::activation_mode", settings::silentaim::triggerbot::activation_mode);
				apply_snapshot_value(feature_snapshot, "settings::silentaim::triggerbot::fire_mode", settings::silentaim::triggerbot::fire_mode);
				apply_snapshot_value(feature_snapshot, "settings::silentaim::triggerbot::clicks_per_second", settings::silentaim::triggerbot::clicks_per_second);
				apply_snapshot_value(feature_snapshot, "settings::silentaim::triggerbot::hold_duration", settings::silentaim::triggerbot::hold_duration);
				apply_snapshot_value(feature_snapshot, "settings::silentaim::triggerbot::reaction_ms", settings::silentaim::triggerbot::reaction_ms);
				apply_snapshot_value(feature_snapshot, "settings::silentaim::triggerbot::max_distance", settings::silentaim::triggerbot::max_distance);
				apply_snapshot_value(feature_snapshot, "settings::silentaim::triggerbot::max_distance_enabled", settings::silentaim::triggerbot::max_distance_enabled);
				apply_snapshot_value(feature_snapshot, "settings::silentaim::triggerbot::wallcheck", settings::silentaim::triggerbot::wallcheck);
				apply_snapshot_value(feature_snapshot, "settings::visuals::radar_enabled", settings::visuals::radar_enabled);
				apply_snapshot_value(feature_snapshot, "settings::visuals::radar_size", settings::visuals::radar_size);
				apply_snapshot_value(feature_snapshot, "settings::visuals::enable_enemies", settings::visuals::enable_enemies);
				apply_snapshot_value(feature_snapshot, "settings::visuals::enable_client", settings::visuals::enable_client);
				apply_snapshot_value(feature_snapshot, "settings::visuals::esp_preview", settings::visuals::esp_preview);
				apply_snapshot_value(feature_snapshot, "settings::visuals::box", settings::visuals::box);
				apply_snapshot_value(feature_snapshot, "settings::visuals::box_type", settings::visuals::box_type);
		try
		{
			if (feature_snapshot.contains("settings::visuals::box_color") && feature_snapshot["settings::visuals::box_color"].is_array() && feature_snapshot["settings::visuals::box_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::box_color[i] = feature_snapshot["settings::visuals::box_color"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::visuals::box_fill", settings::visuals::box_fill);
		try
		{
			if (feature_snapshot.contains("settings::visuals::box_fill_color") && feature_snapshot["settings::visuals::box_fill_color"].is_array() && feature_snapshot["settings::visuals::box_fill_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::box_fill_color[i] = feature_snapshot["settings::visuals::box_fill_color"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::visuals::box_fill_style", settings::visuals::box_fill_style);
				apply_snapshot_value(feature_snapshot, "settings::visuals::name", settings::visuals::name);
				apply_snapshot_value(feature_snapshot, "settings::visuals::name_type", settings::visuals::name_type);
				apply_snapshot_value(feature_snapshot, "settings::visuals::name_display_type", settings::visuals::name_display_type);
		try
		{
			if (feature_snapshot.contains("settings::visuals::name_color") && feature_snapshot["settings::visuals::name_color"].is_array() && feature_snapshot["settings::visuals::name_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::name_color[i] = feature_snapshot["settings::visuals::name_color"][i].get<float>();
					}
		}
		catch (...) {}
		try
		{
			if (feature_snapshot.contains("settings::visuals::name_color_blend_start") && feature_snapshot["settings::visuals::name_color_blend_start"].is_array() && feature_snapshot["settings::visuals::name_color_blend_start"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::name_color_blend_start[i] = feature_snapshot["settings::visuals::name_color_blend_start"][i].get<float>();
					}
		}
		catch (...) {}
		try
		{
			if (feature_snapshot.contains("settings::visuals::name_color_blend_end") && feature_snapshot["settings::visuals::name_color_blend_end"].is_array() && feature_snapshot["settings::visuals::name_color_blend_end"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::name_color_blend_end[i] = feature_snapshot["settings::visuals::name_color_blend_end"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::visuals::blend", settings::visuals::blend);
				apply_snapshot_value(feature_snapshot, "settings::visuals::avatar", settings::visuals::avatar);
				apply_snapshot_value(feature_snapshot, "settings::visuals::healthbar", settings::visuals::healthbar);
		try
		{
			if (feature_snapshot.contains("settings::visuals::healthbar_color") && feature_snapshot["settings::visuals::healthbar_color"].is_array() && feature_snapshot["settings::visuals::healthbar_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::healthbar_color[i] = feature_snapshot["settings::visuals::healthbar_color"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::visuals::health_based_healthbar", settings::visuals::health_based_healthbar);
				apply_snapshot_value(feature_snapshot, "settings::visuals::gradient_healthbar", settings::visuals::gradient_healthbar);
		try
		{
			if (feature_snapshot.contains("settings::visuals::gradient_healthbar_color_start") && feature_snapshot["settings::visuals::gradient_healthbar_color_start"].is_array() && feature_snapshot["settings::visuals::gradient_healthbar_color_start"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::gradient_healthbar_color_start[i] = feature_snapshot["settings::visuals::gradient_healthbar_color_start"][i].get<float>();
					}
		}
		catch (...) {}
		try
		{
			if (feature_snapshot.contains("settings::visuals::gradient_healthbar_color_end") && feature_snapshot["settings::visuals::gradient_healthbar_color_end"].is_array() && feature_snapshot["settings::visuals::gradient_healthbar_color_end"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::gradient_healthbar_color_end[i] = feature_snapshot["settings::visuals::gradient_healthbar_color_end"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::visuals::health_percent", settings::visuals::health_percent);
		try
		{
			if (feature_snapshot.contains("settings::visuals::health_percent_color") && feature_snapshot["settings::visuals::health_percent_color"].is_array() && feature_snapshot["settings::visuals::health_percent_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::health_percent_color[i] = feature_snapshot["settings::visuals::health_percent_color"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::visuals::armorbar", settings::visuals::armorbar);
		try
		{
			if (feature_snapshot.contains("settings::visuals::armorbar_color") && feature_snapshot["settings::visuals::armorbar_color"].is_array() && feature_snapshot["settings::visuals::armorbar_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::armorbar_color[i] = feature_snapshot["settings::visuals::armorbar_color"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::visuals::distance", settings::visuals::distance);
				apply_snapshot_value(feature_snapshot, "settings::visuals::distance_measurement", settings::visuals::distance_measurement);
		try
		{
			if (feature_snapshot.contains("settings::visuals::distance_color") && feature_snapshot["settings::visuals::distance_color"].is_array() && feature_snapshot["settings::visuals::distance_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::distance_color[i] = feature_snapshot["settings::visuals::distance_color"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::visuals::tool", settings::visuals::tool);
		try
		{
			if (feature_snapshot.contains("settings::visuals::tool_color") && feature_snapshot["settings::visuals::tool_color"].is_array() && feature_snapshot["settings::visuals::tool_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::tool_color[i] = feature_snapshot["settings::visuals::tool_color"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::visuals::esp_font", settings::visuals::esp_font);
				apply_snapshot_value(feature_snapshot, "settings::visuals::local_player", settings::visuals::local_player);
				apply_snapshot_value(feature_snapshot, "settings::visuals::chams", settings::visuals::chams);
				apply_snapshot_value(feature_snapshot, "settings::visuals::chams_type", settings::visuals::chams_type);
		try
		{
			if (feature_snapshot.contains("settings::visuals::chams_fill_color") && feature_snapshot["settings::visuals::chams_fill_color"].is_array() && feature_snapshot["settings::visuals::chams_fill_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::chams_fill_color[i] = feature_snapshot["settings::visuals::chams_fill_color"][i].get<float>();
					}
		}
		catch (...) {}
		try
		{
			if (feature_snapshot.contains("settings::visuals::chams_outline_color") && feature_snapshot["settings::visuals::chams_outline_color"].is_array() && feature_snapshot["settings::visuals::chams_outline_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::chams_outline_color[i] = feature_snapshot["settings::visuals::chams_outline_color"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::visuals::chams_fill_enabled", settings::visuals::chams_fill_enabled);
				apply_snapshot_value(feature_snapshot, "settings::visuals::chams_outline_enabled", settings::visuals::chams_outline_enabled);
				apply_snapshot_value(feature_snapshot, "settings::visuals::target_warning_icon", settings::visuals::target_warning_icon);
				apply_snapshot_value(feature_snapshot, "settings::visuals::target_warning_icon_size", settings::visuals::target_warning_icon_size);
				apply_snapshot_value(feature_snapshot, "settings::visuals::flags", settings::visuals::flags);
		try
		{
			if (feature_snapshot.contains("settings::visuals::flags_state_colour") && feature_snapshot["settings::visuals::flags_state_colour"].is_array() && feature_snapshot["settings::visuals::flags_state_colour"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::flags_state_colour[i] = feature_snapshot["settings::visuals::flags_state_colour"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::visuals::client_box", settings::visuals::client_box);
		try
		{
			if (feature_snapshot.contains("settings::visuals::client_box_color") && feature_snapshot["settings::visuals::client_box_color"].is_array() && feature_snapshot["settings::visuals::client_box_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::client_box_color[i] = feature_snapshot["settings::visuals::client_box_color"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::visuals::client_box_fill", settings::visuals::client_box_fill);
		try
		{
			if (feature_snapshot.contains("settings::visuals::client_box_fill_color") && feature_snapshot["settings::visuals::client_box_fill_color"].is_array() && feature_snapshot["settings::visuals::client_box_fill_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::client_box_fill_color[i] = feature_snapshot["settings::visuals::client_box_fill_color"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::visuals::client_name", settings::visuals::client_name);
		try
		{
			if (feature_snapshot.contains("settings::visuals::client_name_color") && feature_snapshot["settings::visuals::client_name_color"].is_array() && feature_snapshot["settings::visuals::client_name_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::client_name_color[i] = feature_snapshot["settings::visuals::client_name_color"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::visuals::client_avatar", settings::visuals::client_avatar);
				apply_snapshot_value(feature_snapshot, "settings::visuals::client_healthbar", settings::visuals::client_healthbar);
		try
		{
			if (feature_snapshot.contains("settings::visuals::client_healthbar_color") && feature_snapshot["settings::visuals::client_healthbar_color"].is_array() && feature_snapshot["settings::visuals::client_healthbar_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::client_healthbar_color[i] = feature_snapshot["settings::visuals::client_healthbar_color"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::visuals::client_health_percent", settings::visuals::client_health_percent);
		try
		{
			if (feature_snapshot.contains("settings::visuals::client_health_percent_color") && feature_snapshot["settings::visuals::client_health_percent_color"].is_array() && feature_snapshot["settings::visuals::client_health_percent_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::client_health_percent_color[i] = feature_snapshot["settings::visuals::client_health_percent_color"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::visuals::client_armorbar", settings::visuals::client_armorbar);
		try
		{
			if (feature_snapshot.contains("settings::visuals::client_armorbar_color") && feature_snapshot["settings::visuals::client_armorbar_color"].is_array() && feature_snapshot["settings::visuals::client_armorbar_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::client_armorbar_color[i] = feature_snapshot["settings::visuals::client_armorbar_color"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::visuals::client_distance", settings::visuals::client_distance);
		try
		{
			if (feature_snapshot.contains("settings::visuals::client_distance_color") && feature_snapshot["settings::visuals::client_distance_color"].is_array() && feature_snapshot["settings::visuals::client_distance_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::client_distance_color[i] = feature_snapshot["settings::visuals::client_distance_color"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::visuals::client_tool", settings::visuals::client_tool);
		try
		{
			if (feature_snapshot.contains("settings::visuals::client_tool_color") && feature_snapshot["settings::visuals::client_tool_color"].is_array() && feature_snapshot["settings::visuals::client_tool_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::client_tool_color[i] = feature_snapshot["settings::visuals::client_tool_color"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::visuals::client_chams", settings::visuals::client_chams);
		try
		{
			if (feature_snapshot.contains("settings::visuals::client_chams_fill_color") && feature_snapshot["settings::visuals::client_chams_fill_color"].is_array() && feature_snapshot["settings::visuals::client_chams_fill_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::client_chams_fill_color[i] = feature_snapshot["settings::visuals::client_chams_fill_color"][i].get<float>();
					}
		}
		catch (...) {}
		try
		{
			if (feature_snapshot.contains("settings::visuals::client_chams_outline_color") && feature_snapshot["settings::visuals::client_chams_outline_color"].is_array() && feature_snapshot["settings::visuals::client_chams_outline_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::client_chams_outline_color[i] = feature_snapshot["settings::visuals::client_chams_outline_color"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::visuals::client_flags", settings::visuals::client_flags);
		try
		{
			if (feature_snapshot.contains("settings::visuals::client_flags_state_colour") && feature_snapshot["settings::visuals::client_flags_state_colour"].is_array() && feature_snapshot["settings::visuals::client_flags_state_colour"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::client_flags_state_colour[i] = feature_snapshot["settings::visuals::client_flags_state_colour"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::visuals::client_box_type", settings::visuals::client_box_type);
				apply_snapshot_value(feature_snapshot, "settings::visuals::client_box_fill_style", settings::visuals::client_box_fill_style);
				apply_snapshot_value(feature_snapshot, "settings::visuals::client_name_type", settings::visuals::client_name_type);
				apply_snapshot_value(feature_snapshot, "settings::visuals::client_name_display_type", settings::visuals::client_name_display_type);
				apply_snapshot_value(feature_snapshot, "settings::visuals::client_blend", settings::visuals::client_blend);
		try
		{
			if (feature_snapshot.contains("settings::visuals::client_name_color_blend_start") && feature_snapshot["settings::visuals::client_name_color_blend_start"].is_array() && feature_snapshot["settings::visuals::client_name_color_blend_start"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::client_name_color_blend_start[i] = feature_snapshot["settings::visuals::client_name_color_blend_start"][i].get<float>();
					}
		}
		catch (...) {}
		try
		{
			if (feature_snapshot.contains("settings::visuals::client_name_color_blend_end") && feature_snapshot["settings::visuals::client_name_color_blend_end"].is_array() && feature_snapshot["settings::visuals::client_name_color_blend_end"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::client_name_color_blend_end[i] = feature_snapshot["settings::visuals::client_name_color_blend_end"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::visuals::client_gradient_healthbar", settings::visuals::client_gradient_healthbar);
		try
		{
			if (feature_snapshot.contains("settings::visuals::client_gradient_healthbar_color_start") && feature_snapshot["settings::visuals::client_gradient_healthbar_color_start"].is_array() && feature_snapshot["settings::visuals::client_gradient_healthbar_color_start"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::client_gradient_healthbar_color_start[i] = feature_snapshot["settings::visuals::client_gradient_healthbar_color_start"][i].get<float>();
					}
		}
		catch (...) {}
		try
		{
			if (feature_snapshot.contains("settings::visuals::client_gradient_healthbar_color_end") && feature_snapshot["settings::visuals::client_gradient_healthbar_color_end"].is_array() && feature_snapshot["settings::visuals::client_gradient_healthbar_color_end"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::client_gradient_healthbar_color_end[i] = feature_snapshot["settings::visuals::client_gradient_healthbar_color_end"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::visuals::client_distance_measurement", settings::visuals::client_distance_measurement);
				apply_snapshot_value(feature_snapshot, "settings::visuals::client_skeleton", settings::visuals::client_skeleton);
		try
		{
			if (feature_snapshot.contains("settings::visuals::client_skeleton_color") && feature_snapshot["settings::visuals::client_skeleton_color"].is_array() && feature_snapshot["settings::visuals::client_skeleton_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::client_skeleton_color[i] = feature_snapshot["settings::visuals::client_skeleton_color"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::visuals::client_skeleton_outline", settings::visuals::client_skeleton_outline);
		try
		{
			if (feature_snapshot.contains("settings::visuals::client_skeleton_outline_color") && feature_snapshot["settings::visuals::client_skeleton_outline_color"].is_array() && feature_snapshot["settings::visuals::client_skeleton_outline_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::client_skeleton_outline_color[i] = feature_snapshot["settings::visuals::client_skeleton_outline_color"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::visuals::client_headdot", settings::visuals::client_headdot);
				apply_snapshot_value(feature_snapshot, "settings::visuals::client_headdot_thickness", settings::visuals::client_headdot_thickness);
				apply_snapshot_value(feature_snapshot, "settings::visuals::client_headdot_fill", settings::visuals::client_headdot_fill);
		try
		{
			if (feature_snapshot.contains("settings::visuals::client_headdot_color") && feature_snapshot["settings::visuals::client_headdot_color"].is_array() && feature_snapshot["settings::visuals::client_headdot_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::client_headdot_color[i] = feature_snapshot["settings::visuals::client_headdot_color"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::visuals::client_headdot_outline", settings::visuals::client_headdot_outline);
		try
		{
			if (feature_snapshot.contains("settings::visuals::client_headdot_outline_color") && feature_snapshot["settings::visuals::client_headdot_outline_color"].is_array() && feature_snapshot["settings::visuals::client_headdot_outline_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::client_headdot_outline_color[i] = feature_snapshot["settings::visuals::client_headdot_outline_color"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::visuals::client_offscreen_arrows", settings::visuals::client_offscreen_arrows);
		try
		{
			if (feature_snapshot.contains("settings::visuals::client_offscreen_arrows_color") && feature_snapshot["settings::visuals::client_offscreen_arrows_color"].is_array() && feature_snapshot["settings::visuals::client_offscreen_arrows_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::client_offscreen_arrows_color[i] = feature_snapshot["settings::visuals::client_offscreen_arrows_color"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::visuals::client_water_ripple", settings::visuals::client_water_ripple);
		try
		{
			if (feature_snapshot.contains("settings::visuals::client_water_ripple_color") && feature_snapshot["settings::visuals::client_water_ripple_color"].is_array() && feature_snapshot["settings::visuals::client_water_ripple_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::client_water_ripple_color[i] = feature_snapshot["settings::visuals::client_water_ripple_color"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::visuals::client_actual_chams", settings::visuals::client_actual_chams);
		try
		{
			if (feature_snapshot.contains("settings::visuals::client_actual_chams_color") && feature_snapshot["settings::visuals::client_actual_chams_color"].is_array() && feature_snapshot["settings::visuals::client_actual_chams_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::client_actual_chams_color[i] = feature_snapshot["settings::visuals::client_actual_chams_color"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::visuals::client_glow", settings::visuals::client_glow);
		try
		{
			if (feature_snapshot.contains("settings::visuals::client_glow_color") && feature_snapshot["settings::visuals::client_glow_color"].is_array() && feature_snapshot["settings::visuals::client_glow_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::client_glow_color[i] = feature_snapshot["settings::visuals::client_glow_color"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::visuals::client_native_chams", settings::visuals::client_native_chams);
				apply_snapshot_value(feature_snapshot, "settings::visuals::client_native_chams_mode", settings::visuals::client_native_chams_mode);
		try
		{
			if (feature_snapshot.contains("settings::visuals::client_native_chams_color") && feature_snapshot["settings::visuals::client_native_chams_color"].is_array() && feature_snapshot["settings::visuals::client_native_chams_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::client_native_chams_color[i] = feature_snapshot["settings::visuals::client_native_chams_color"][i].get<float>();
					}
		}
		catch (...) {}
		try
		{
			if (feature_snapshot.contains("settings::visuals::client_native_chams_glow_color") && feature_snapshot["settings::visuals::client_native_chams_glow_color"].is_array() && feature_snapshot["settings::visuals::client_native_chams_glow_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::client_native_chams_glow_color[i] = feature_snapshot["settings::visuals::client_native_chams_glow_color"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::visuals::client_native_chams_glow", settings::visuals::client_native_chams_glow);
				apply_snapshot_value(feature_snapshot, "settings::visuals::client_native_chams_glow_strength", settings::visuals::client_native_chams_glow_strength);
				apply_snapshot_value(feature_snapshot, "settings::visuals::client_highlight_chams_enabled", settings::visuals::client_highlight_chams_enabled);
		try
		{
			if (feature_snapshot.contains("settings::visuals::client_highlight_chams_fill_color") && feature_snapshot["settings::visuals::client_highlight_chams_fill_color"].is_array() && feature_snapshot["settings::visuals::client_highlight_chams_fill_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::client_highlight_chams_fill_color[i] = feature_snapshot["settings::visuals::client_highlight_chams_fill_color"][i].get<float>();
					}
		}
		catch (...) {}
		try
		{
			if (feature_snapshot.contains("settings::visuals::client_highlight_chams_outline_color") && feature_snapshot["settings::visuals::client_highlight_chams_outline_color"].is_array() && feature_snapshot["settings::visuals::client_highlight_chams_outline_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::client_highlight_chams_outline_color[i] = feature_snapshot["settings::visuals::client_highlight_chams_outline_color"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::visuals::client_highlight_chams_outline_enabled", settings::visuals::client_highlight_chams_outline_enabled);
				apply_snapshot_value(feature_snapshot, "settings::visuals::client_highlight_chams_through_walls", settings::visuals::client_highlight_chams_through_walls);
				apply_snapshot_value(feature_snapshot, "settings::visuals::client_chams_fill_enabled", settings::visuals::client_chams_fill_enabled);
				apply_snapshot_value(feature_snapshot, "settings::visuals::client_chams_outline_enabled", settings::visuals::client_chams_outline_enabled);
				apply_snapshot_value(feature_snapshot, "settings::visuals::client_radar_enabled", settings::visuals::client_radar_enabled);
				apply_snapshot_value(feature_snapshot, "settings::visuals::client_radar_size", settings::visuals::client_radar_size);
				apply_snapshot_value(feature_snapshot, "settings::visuals::client_target_warning_icon", settings::visuals::client_target_warning_icon);
				apply_snapshot_value(feature_snapshot, "settings::visuals::client_target_warning_icon_size", settings::visuals::client_target_warning_icon_size);
				apply_snapshot_value(feature_snapshot, "settings::visuals::client_headless", settings::visuals::client_headless);
				apply_snapshot_value(feature_snapshot, "settings::visuals::client_korblox", settings::visuals::client_korblox);
				apply_snapshot_value(feature_snapshot, "settings::visuals::debug_wallcheck", settings::visuals::debug_wallcheck);
				apply_snapshot_value(feature_snapshot, "settings::visuals::view_hitbox", settings::visuals::view_hitbox);
		try
		{
			if (feature_snapshot.contains("settings::visuals::view_hitbox_color") && feature_snapshot["settings::visuals::view_hitbox_color"].is_array() && feature_snapshot["settings::visuals::view_hitbox_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::view_hitbox_color[i] = feature_snapshot["settings::visuals::view_hitbox_color"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::visuals::fade_in_speed", settings::visuals::fade_in_speed);
				apply_snapshot_value(feature_snapshot, "settings::visuals::fade_out_speed", settings::visuals::fade_out_speed);
				apply_snapshot_value(feature_snapshot, "settings::visuals::knock_check", settings::visuals::knock_check);
				apply_snapshot_value(feature_snapshot, "settings::visuals::teamcheck", settings::visuals::teamcheck);
				apply_snapshot_value(feature_snapshot, "settings::visuals::use_team_color", settings::visuals::use_team_color);
				apply_snapshot_value(feature_snapshot, "settings::visuals::ignore_whitelisted", settings::visuals::ignore_whitelisted);
				apply_snapshot_value(feature_snapshot, "settings::visuals::max_distance_enabled", settings::visuals::max_distance_enabled);
				apply_snapshot_value(feature_snapshot, "settings::visuals::max_distance", settings::visuals::max_distance);
				apply_snapshot_value(feature_snapshot, "settings::visuals::mm2_esp", settings::visuals::mm2_esp);
				apply_snapshot_value(feature_snapshot, "settings::visuals::hit_tracers_enabled", settings::visuals::hit_tracers_enabled);
				apply_snapshot_value(feature_snapshot, "settings::visuals::hit_tracers_method", settings::visuals::hit_tracers_method);
		try
		{
			if (feature_snapshot.contains("settings::visuals::hit_tracers_color") && feature_snapshot["settings::visuals::hit_tracers_color"].is_array() && feature_snapshot["settings::visuals::hit_tracers_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::hit_tracers_color[i] = feature_snapshot["settings::visuals::hit_tracers_color"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::visuals::hit_tracers_duration", settings::visuals::hit_tracers_duration);
				apply_snapshot_value(feature_snapshot, "settings::visuals::tracer", settings::visuals::tracer);
		try
		{
			if (feature_snapshot.contains("settings::visuals::tracer_color") && feature_snapshot["settings::visuals::tracer_color"].is_array() && feature_snapshot["settings::visuals::tracer_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::tracer_color[i] = feature_snapshot["settings::visuals::tracer_color"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::visuals::tracer_outline", settings::visuals::tracer_outline);
		try
		{
			if (feature_snapshot.contains("settings::visuals::tracer_outline_color") && feature_snapshot["settings::visuals::tracer_outline_color"].is_array() && feature_snapshot["settings::visuals::tracer_outline_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::tracer_outline_color[i] = feature_snapshot["settings::visuals::tracer_outline_color"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::visuals::tracer_thickness", settings::visuals::tracer_thickness);
				apply_snapshot_value(feature_snapshot, "settings::visuals::tracer_origin", settings::visuals::tracer_origin);
				apply_snapshot_value(feature_snapshot, "settings::visuals::client_tracer", settings::visuals::client_tracer);
		try
		{
			if (feature_snapshot.contains("settings::visuals::client_tracer_color") && feature_snapshot["settings::visuals::client_tracer_color"].is_array() && feature_snapshot["settings::visuals::client_tracer_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::client_tracer_color[i] = feature_snapshot["settings::visuals::client_tracer_color"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::visuals::client_tracer_outline", settings::visuals::client_tracer_outline);
		try
		{
			if (feature_snapshot.contains("settings::visuals::client_tracer_outline_color") && feature_snapshot["settings::visuals::client_tracer_outline_color"].is_array() && feature_snapshot["settings::visuals::client_tracer_outline_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::client_tracer_outline_color[i] = feature_snapshot["settings::visuals::client_tracer_outline_color"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::visuals::client_tracer_thickness", settings::visuals::client_tracer_thickness);
				apply_snapshot_value(feature_snapshot, "settings::visuals::client_tracer_origin", settings::visuals::client_tracer_origin);
				apply_snapshot_value(feature_snapshot, "settings::visuals::skeleton", settings::visuals::skeleton);
		try
		{
			if (feature_snapshot.contains("settings::visuals::skeleton_color") && feature_snapshot["settings::visuals::skeleton_color"].is_array() && feature_snapshot["settings::visuals::skeleton_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::skeleton_color[i] = feature_snapshot["settings::visuals::skeleton_color"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::visuals::skeleton_outline", settings::visuals::skeleton_outline);
		try
		{
			if (feature_snapshot.contains("settings::visuals::skeleton_outline_color") && feature_snapshot["settings::visuals::skeleton_outline_color"].is_array() && feature_snapshot["settings::visuals::skeleton_outline_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::skeleton_outline_color[i] = feature_snapshot["settings::visuals::skeleton_outline_color"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::visuals::headdot", settings::visuals::headdot);
				apply_snapshot_value(feature_snapshot, "settings::visuals::headdot_thickness", settings::visuals::headdot_thickness);
				apply_snapshot_value(feature_snapshot, "settings::visuals::headdot_fill", settings::visuals::headdot_fill);
		try
		{
			if (feature_snapshot.contains("settings::visuals::headdot_color") && feature_snapshot["settings::visuals::headdot_color"].is_array() && feature_snapshot["settings::visuals::headdot_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::headdot_color[i] = feature_snapshot["settings::visuals::headdot_color"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::visuals::headdot_outline", settings::visuals::headdot_outline);
		try
		{
			if (feature_snapshot.contains("settings::visuals::headdot_outline_color") && feature_snapshot["settings::visuals::headdot_outline_color"].is_array() && feature_snapshot["settings::visuals::headdot_outline_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::headdot_outline_color[i] = feature_snapshot["settings::visuals::headdot_outline_color"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::visuals::offscreen_arrows", settings::visuals::offscreen_arrows);
		try
		{
			if (feature_snapshot.contains("settings::visuals::offscreen_arrows_color") && feature_snapshot["settings::visuals::offscreen_arrows_color"].is_array() && feature_snapshot["settings::visuals::offscreen_arrows_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::offscreen_arrows_color[i] = feature_snapshot["settings::visuals::offscreen_arrows_color"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::visuals::water_ripple", settings::visuals::water_ripple);
		try
		{
			if (feature_snapshot.contains("settings::visuals::water_ripple_color") && feature_snapshot["settings::visuals::water_ripple_color"].is_array() && feature_snapshot["settings::visuals::water_ripple_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::water_ripple_color[i] = feature_snapshot["settings::visuals::water_ripple_color"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::visuals::actual_chams", settings::visuals::actual_chams);
		try
		{
			if (feature_snapshot.contains("settings::visuals::actual_chams_color") && feature_snapshot["settings::visuals::actual_chams_color"].is_array() && feature_snapshot["settings::visuals::actual_chams_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::actual_chams_color[i] = feature_snapshot["settings::visuals::actual_chams_color"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::visuals::glow", settings::visuals::glow);
		try
		{
			if (feature_snapshot.contains("settings::visuals::glow_color") && feature_snapshot["settings::visuals::glow_color"].is_array() && feature_snapshot["settings::visuals::glow_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::glow_color[i] = feature_snapshot["settings::visuals::glow_color"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::visuals::native_chams", settings::visuals::native_chams);
				apply_snapshot_value(feature_snapshot, "settings::visuals::native_chams_mode", settings::visuals::native_chams_mode);
		try
		{
			if (feature_snapshot.contains("settings::visuals::native_chams_color") && feature_snapshot["settings::visuals::native_chams_color"].is_array() && feature_snapshot["settings::visuals::native_chams_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::native_chams_color[i] = feature_snapshot["settings::visuals::native_chams_color"][i].get<float>();
					}
		}
		catch (...) {}
		try
		{
			if (feature_snapshot.contains("settings::visuals::native_chams_glow_color") && feature_snapshot["settings::visuals::native_chams_glow_color"].is_array() && feature_snapshot["settings::visuals::native_chams_glow_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::native_chams_glow_color[i] = feature_snapshot["settings::visuals::native_chams_glow_color"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::visuals::native_chams_glow", settings::visuals::native_chams_glow);
				apply_snapshot_value(feature_snapshot, "settings::visuals::native_chams_glow_strength", settings::visuals::native_chams_glow_strength);
				apply_snapshot_value(feature_snapshot, "settings::visuals::highlight_chams_enabled", settings::visuals::highlight_chams_enabled);
		try
		{
			if (feature_snapshot.contains("settings::visuals::highlight_chams_fill_color") && feature_snapshot["settings::visuals::highlight_chams_fill_color"].is_array() && feature_snapshot["settings::visuals::highlight_chams_fill_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::highlight_chams_fill_color[i] = feature_snapshot["settings::visuals::highlight_chams_fill_color"][i].get<float>();
					}
		}
		catch (...) {}
		try
		{
			if (feature_snapshot.contains("settings::visuals::highlight_chams_outline_color") && feature_snapshot["settings::visuals::highlight_chams_outline_color"].is_array() && feature_snapshot["settings::visuals::highlight_chams_outline_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::highlight_chams_outline_color[i] = feature_snapshot["settings::visuals::highlight_chams_outline_color"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::visuals::highlight_chams_outline_enabled", settings::visuals::highlight_chams_outline_enabled);
				apply_snapshot_value(feature_snapshot, "settings::visuals::highlight_chams_through_walls", settings::visuals::highlight_chams_through_walls);
				apply_snapshot_value(feature_snapshot, "settings::visuals::highlight_chams_teammates", settings::visuals::highlight_chams_teammates);
				apply_snapshot_value(feature_snapshot, "settings::visuals::lightning::enabled", settings::visuals::lightning::enabled);
				apply_snapshot_value(feature_snapshot, "settings::visuals::lightning::interval", settings::visuals::lightning::interval);
				apply_snapshot_value(feature_snapshot, "settings::visuals::sky_shader", settings::visuals::sky_shader);
				apply_snapshot_value(feature_snapshot, "settings::visuals::sky_shader_style", settings::visuals::sky_shader_style);
		try
		{
			if (feature_snapshot.contains("settings::visuals::sky_shader_tint") && feature_snapshot["settings::visuals::sky_shader_tint"].is_array() && feature_snapshot["settings::visuals::sky_shader_tint"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::visuals::sky_shader_tint[i] = feature_snapshot["settings::visuals::sky_shader_tint"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::movement::speedhack::enabled", settings::movement::speedhack::enabled);
				apply_snapshot_value(feature_snapshot, "settings::movement::speedhack::mode", settings::movement::speedhack::mode);
				apply_snapshot_value(feature_snapshot, "settings::movement::speedhack::speed", settings::movement::speedhack::speed);
				apply_snapshot_value(feature_snapshot, "settings::movement::speedhack::keybind", settings::movement::speedhack::keybind);
				apply_snapshot_value(feature_snapshot, "settings::movement::speedhack::activation_mode", settings::movement::speedhack::activation_mode);
				apply_snapshot_value(feature_snapshot, "settings::movement::jumphack::enabled", settings::movement::jumphack::enabled);
				apply_snapshot_value(feature_snapshot, "settings::movement::jumphack::value", settings::movement::jumphack::value);
				apply_snapshot_value(feature_snapshot, "settings::movement::jumphack::keybind", settings::movement::jumphack::keybind);
				apply_snapshot_value(feature_snapshot, "settings::movement::jumphack::activation_mode", settings::movement::jumphack::activation_mode);
				apply_snapshot_value(feature_snapshot, "settings::movement::nojumpcooldown::enabled", settings::movement::nojumpcooldown::enabled);
				apply_snapshot_value(feature_snapshot, "settings::movement::bhop::enabled", settings::movement::bhop::enabled);
				apply_snapshot_value(feature_snapshot, "settings::movement::bhop::keybind", settings::movement::bhop::keybind);
				apply_snapshot_value(feature_snapshot, "settings::movement::bhop::activation_mode", settings::movement::bhop::activation_mode);
				apply_snapshot_value(feature_snapshot, "settings::movement::flyhack::enabled", settings::movement::flyhack::enabled);
				apply_snapshot_value(feature_snapshot, "settings::movement::flyhack::mode", settings::movement::flyhack::mode);
				apply_snapshot_value(feature_snapshot, "settings::movement::flyhack::speed", settings::movement::flyhack::speed);
				apply_snapshot_value(feature_snapshot, "settings::movement::flyhack::keybind", settings::movement::flyhack::keybind);
				apply_snapshot_value(feature_snapshot, "settings::movement::flyhack::activation_mode", settings::movement::flyhack::activation_mode);
				apply_snapshot_value(feature_snapshot, "settings::movement::tickrate::enabled", settings::movement::tickrate::enabled);
				apply_snapshot_value(feature_snapshot, "settings::movement::tickrate::value", settings::movement::tickrate::value);
				apply_snapshot_value(feature_snapshot, "settings::movement::orbit::enabled", settings::movement::orbit::enabled);
				apply_snapshot_value(feature_snapshot, "settings::movement::orbit::keybind", settings::movement::orbit::keybind);
				apply_snapshot_value(feature_snapshot, "settings::movement::orbit::activation_mode", settings::movement::orbit::activation_mode);
				apply_snapshot_value(feature_snapshot, "settings::movement::orbit::orbit_type", settings::movement::orbit::orbit_type);
				apply_snapshot_value(feature_snapshot, "settings::movement::orbit::speed", settings::movement::orbit::speed);
				apply_snapshot_value(feature_snapshot, "settings::movement::orbit::radius", settings::movement::orbit::radius);
				apply_snapshot_value(feature_snapshot, "settings::movement::orbit::height_offset", settings::movement::orbit::height_offset);
				apply_snapshot_value(feature_snapshot, "settings::movement::orbit::spectate_target", settings::movement::orbit::spectate_target);
				apply_snapshot_value(feature_snapshot, "settings::movement::orbit::randomize", settings::movement::orbit::randomize);
				apply_snapshot_value(feature_snapshot, "settings::movement::orbit::randomize_x", settings::movement::orbit::randomize_x);
				apply_snapshot_value(feature_snapshot, "settings::movement::orbit::randomize_y", settings::movement::orbit::randomize_y);
				apply_snapshot_value(feature_snapshot, "settings::movement::gravity::enabled", settings::movement::gravity::enabled);
				apply_snapshot_value(feature_snapshot, "settings::movement::gravity::value", settings::movement::gravity::value);
				apply_snapshot_value(feature_snapshot, "settings::movement::freecam::enabled", settings::movement::freecam::enabled);
				apply_snapshot_value(feature_snapshot, "settings::movement::freecam::speed", settings::movement::freecam::speed);
				apply_snapshot_value(feature_snapshot, "settings::movement::freecam::sensitivity", settings::movement::freecam::sensitivity);
				apply_snapshot_value(feature_snapshot, "settings::movement::freecam::key", settings::movement::freecam::key);
				apply_snapshot_value(feature_snapshot, "settings::movement::freecam::key_mode", settings::movement::freecam::key_mode);
				apply_snapshot_value(feature_snapshot, "settings::lighting::fog::enabled", settings::lighting::fog::enabled);
				apply_snapshot_value(feature_snapshot, "settings::lighting::fog::fog_start", settings::lighting::fog::fog_start);
				apply_snapshot_value(feature_snapshot, "settings::lighting::fog::fog_end", settings::lighting::fog::fog_end);
				apply_snapshot_value(feature_snapshot, "settings::lighting::fog::fog_r", settings::lighting::fog::fog_r);
				apply_snapshot_value(feature_snapshot, "settings::lighting::fog::fog_g", settings::lighting::fog::fog_g);
				apply_snapshot_value(feature_snapshot, "settings::lighting::fog::fog_b", settings::lighting::fog::fog_b);
				apply_snapshot_value(feature_snapshot, "settings::lighting::shadows::disable", settings::lighting::shadows::disable);
				apply_snapshot_value(feature_snapshot, "settings::lighting::clocktime::enabled", settings::lighting::clocktime::enabled);
				apply_snapshot_value(feature_snapshot, "settings::lighting::clocktime::clock_time", settings::lighting::clocktime::clock_time);
				apply_snapshot_value(feature_snapshot, "settings::lighting::skybox::enabled", settings::lighting::skybox::enabled);
				apply_snapshot_value(feature_snapshot, "settings::lighting::skybox::preset_index", settings::lighting::skybox::preset_index);
				apply_snapshot_value(feature_snapshot, "settings::lighting::exposure::enabled", settings::lighting::exposure::enabled);
				apply_snapshot_value(feature_snapshot, "settings::lighting::exposure::exposure", settings::lighting::exposure::exposure);
				apply_snapshot_value(feature_snapshot, "settings::lighting::ambient::enabled", settings::lighting::ambient::enabled);
		try
		{
			if (feature_snapshot.contains("settings::lighting::ambient::color") && feature_snapshot["settings::lighting::ambient::color"].is_array() && feature_snapshot["settings::lighting::ambient::color"].size() == 3)
					{
						for (size_t i = 0; i < 3; ++i) settings::lighting::ambient::color[i] = feature_snapshot["settings::lighting::ambient::color"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::exploits::antiafk::enabled", settings::exploits::antiafk::enabled);
				apply_snapshot_value(feature_snapshot, "settings::exploits::freezeplayer::enabled", settings::exploits::freezeplayer::enabled);
				apply_snapshot_value(feature_snapshot, "settings::exploits::freezeplayer::keybind", settings::exploits::freezeplayer::keybind);
				apply_snapshot_value(feature_snapshot, "settings::exploits::freezeplayer::activation_mode", settings::exploits::freezeplayer::activation_mode);
				apply_snapshot_value(feature_snapshot, "settings::cilent::fpscaps::enabled", settings::cilent::fpscaps::enabled);
				apply_snapshot_value(feature_snapshot, "settings::troll::animchanger", settings::troll::animchanger);
				apply_snapshot_value(feature_snapshot, "settings::troll::anim_idle", settings::troll::anim_idle);
				apply_snapshot_value(feature_snapshot, "settings::troll::anim_run", settings::troll::anim_run);
				apply_snapshot_value(feature_snapshot, "settings::troll::anim_walk", settings::troll::anim_walk);
				apply_snapshot_value(feature_snapshot, "settings::troll::anim_jump", settings::troll::anim_jump);
				apply_snapshot_value(feature_snapshot, "settings::troll::anim_fall", settings::troll::anim_fall);
				apply_snapshot_value(feature_snapshot, "settings::troll::anim_climb", settings::troll::anim_climb);
				apply_snapshot_value(feature_snapshot, "settings::troll::anim_swim", settings::troll::anim_swim);
				apply_snapshot_value(feature_snapshot, "settings::npc::esp_enabled", settings::npc::esp_enabled);
				apply_snapshot_value(feature_snapshot, "settings::npc::esp_box", settings::npc::esp_box);
				apply_snapshot_value(feature_snapshot, "settings::npc::esp_skeleton", settings::npc::esp_skeleton);
				apply_snapshot_value(feature_snapshot, "settings::npc::esp_names", settings::npc::esp_names);
		try
		{
			if (feature_snapshot.contains("settings::npc::esp_color") && feature_snapshot["settings::npc::esp_color"].is_array() && feature_snapshot["settings::npc::esp_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::npc::esp_color[i] = feature_snapshot["settings::npc::esp_color"][i].get<float>();
					}
		}
		catch (...) {}
		try
		{
			if (feature_snapshot.contains("settings::npc::skeleton_color") && feature_snapshot["settings::npc::skeleton_color"].is_array() && feature_snapshot["settings::npc::skeleton_color"].size() == 4)
					{
						for (size_t i = 0; i < 4; ++i) settings::npc::skeleton_color[i] = feature_snapshot["settings::npc::skeleton_color"][i].get<float>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::npc::aimbot_enabled", settings::npc::aimbot_enabled);
				apply_snapshot_value(feature_snapshot, "settings::npc::aimbot_fov", settings::npc::aimbot_fov);
				apply_snapshot_value(feature_snapshot, "settings::npc::aimbot_part", settings::npc::aimbot_part);
				apply_snapshot_value(feature_snapshot, "settings::misc::name_spoofer", settings::misc::name_spoofer);
		try
		{
			if (feature_snapshot.contains("settings::misc::spoof_display_name") && feature_snapshot["settings::misc::spoof_display_name"].is_string())
					{
						const std::string value = feature_snapshot["settings::misc::spoof_display_name"].get<std::string>();
						strncpy_s(settings::misc::spoof_display_name, sizeof(settings::misc::spoof_display_name), value.c_str(), _TRUNCATE);
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::misc::sensitivity_enabled", settings::misc::sensitivity_enabled);
				apply_snapshot_value(feature_snapshot, "settings::misc::sensitivity", settings::misc::sensitivity);
				apply_snapshot_value(feature_snapshot, "settings::misc::camera_fov::enabled", settings::misc::camera_fov::enabled);
				apply_snapshot_value(feature_snapshot, "settings::misc::camera_fov::fov", settings::misc::camera_fov::fov);
				apply_snapshot_value(feature_snapshot, "settings::skinchanger::enabled", settings::skinchanger::enabled);
				apply_snapshot_value(feature_snapshot, "settings::skinchanger::auto_reapply", settings::skinchanger::auto_reapply);
				apply_snapshot_value(feature_snapshot, "settings::skinchanger::reapply_interval", settings::skinchanger::reapply_interval);
				apply_snapshot_value(feature_snapshot, "settings::skinchanger::probe_keybind", settings::skinchanger::probe_keybind);
		try
		{
			if (feature_snapshot.contains("settings::skinchanger::skin_selection") && feature_snapshot["settings::skinchanger::skin_selection"].is_array() && feature_snapshot["settings::skinchanger::skin_selection"].size() == 49)
					{
						for (size_t i = 0; i < 49; ++i) settings::skinchanger::skin_selection[i] = feature_snapshot["settings::skinchanger::skin_selection"][i].get<int>();
					}
		}
		catch (...) {}
				apply_snapshot_value(feature_snapshot, "settings::skinchanger::bone_claw_rifle", settings::skinchanger::bone_claw_rifle);
				apply_snapshot_value(feature_snapshot, "settings::skinchanger::crystal_scythe", settings::skinchanger::crystal_scythe);
			}
		}
		catch (...) {}

		// User presets leave Settings untouched; the internal autosave restores them on startup.
		if (name != "__autosave") {
			// Restore Settings-tab preferences after feature values have been loaded.
		settings::menu::menu_keybind = keep_menu_keybind;
		settings::menu::panic_key = keep_panic_key;
		settings::menu::watermark = keep_menu_watermark;
		settings::menu::streamproof = keep_streamproof;
		settings::menu::vsync = keep_vsync;
		settings::menu::hide_console = keep_hide_console;
		settings::menu::performance_mode = keep_performance_mode;
		settings::ui::watermark = keep_ui_watermark;
		settings::cilent::fpscaps::enabled = keep_fps_cap;
		spotify::enabled = keep_spotify;
		settings::watermark::show_cheat_name = keep_wm_cheat;
		settings::watermark::show_display_name = keep_wm_display;
		settings::watermark::show_username = keep_wm_username;
		settings::watermark::show_fps = keep_wm_fps;
		settings::watermark::show_server_ip = keep_wm_server;
		settings::watermark::rainbow = keep_wm_rainbow;
		settings::watermark::separator_type = keep_wm_separator;
		settings::watermark::rainbow_speed = keep_wm_rainbow_speed;
		settings::watermark::pos_x = keep_wm_pos_x;
		settings::watermark::pos_y = keep_wm_pos_y;
		settings::watermark::pos_initialized = keep_wm_pos_initialized;
			for (int i = 0; i < 4; ++i) settings::watermark::text_color[i] = keep_wm_text_color[i];
		}
		return true;
	}

	bool delete_config(const std::string& name)
	{
		std::string path = get_config_path(name);
		if (path.empty() || !std::filesystem::exists(path))
			return false;

		try
		{
			return std::filesystem::remove(path);
		}
		catch (...)
		{
			return false;
		}
	}

	bool config_exists(const std::string& name)
	{
		std::string path = get_config_path(name);
		return !path.empty() && std::filesystem::exists(path);
	}

	void open_file_location()
	{
		std::string dir = get_config_directory();
		if (!dir.empty() && std::filesystem::exists(dir))
		{
			ShellExecuteA(NULL, "open", dir.c_str(), NULL, NULL, SW_SHOWDEFAULT);
		}
	}
}

void external_config::ensure()
{
	namespace fs = std::filesystem;

	fs::create_directories("configs\\game");
	fs::create_directories("configs\\external");

	std::string path = "configs\\external\\config.json";
	if (!fs::exists(path))
	{
		nlohmann::json j;
		j["cheat_name"] = "noir.wtf";
		j["autoload_config"] = "";
		j["hide_console"] = true;

		std::ofstream f(path);
		if (f.is_open())
		{
			f << j.dump(4);
			f.close();
		}
	}
}

void external_config::load()
{
	ensure();

	std::string path = "configs\\external\\config.json";
	std::ifstream f(path);
	if (!f.is_open()) return;

	try
	{
		nlohmann::json j = nlohmann::json::parse(f);

		if (j.contains("cheat_name") && j["cheat_name"].is_string())
			external_config::cheat_name = j["cheat_name"].get<std::string>();

		if (j.contains("autoload_config") && j["autoload_config"].is_string())
			external_config::autoload_config = j["autoload_config"].get<std::string>();

		if (j.contains("hide_console") && j["hide_console"].is_boolean())
			external_config::hide_console = j["hide_console"].get<bool>();

	}
	catch (...) {}
}

void external_config::save()
{
	ensure();

	std::string path = "configs\\external\\config.json";
	nlohmann::json j;
	j["cheat_name"] = external_config::cheat_name;
	j["autoload_config"] = external_config::autoload_config;
	j["hide_console"] = external_config::hide_console;

	std::ofstream f(path);
	if (f.is_open())
	{
		f << j.dump(4);
		f.close();
	}
}
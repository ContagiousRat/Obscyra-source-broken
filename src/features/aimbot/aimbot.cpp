#include "aimbot.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <random>
#include <thread>
#include <game/game.h>
#include <settings.h>
#include <sdk/math/math.h>
#include <sdk/sdk.h>
#include <memory/memory.h>
#include <Offsets/Offsets.hpp>
#include <features/keybind/keybind.h>
#include <cache/bodyparts/bodyparts.h>
#include <cache/cache.h>
#include <cache/custom_entities/custom_entities.h>
#include <mutex>
#include <atomic>
#include <cctype>
#include <cstdio>
#include <wallcheck/wallcheck.h>

// Camera aimbot smooth-state reset: set to true when keybind releases or target dies
// so the thread_local state reseeds from the real camera angle on next frame.
static std::atomic<bool> g_cam_reset{ false };
// Camera mode: save/restore CameraType so Roblox's CameraModule doesn't snap the
// camera angle when the keybind is released — while Scriptable, Roblox won't touch it.
static bool s_cam_scriptable_set = false;
static int  s_cam_orig_type = -1;
static std::uint64_t s_cam_owned_instance = 0;

static std::uint64_t get_active_camera_for_aimbot()
{
	if (!game::datamodel.address)
		return 0;
	try
	{
		const std::uint64_t workspace = memory->read<std::uint64_t>(
			game::datamodel.address + Offsets::DataModel::Workspace);
		if (!workspace)
			return 0;
		return memory->read<std::uint64_t>(
			workspace + Offsets::Workspace::CurrentCamera);
	}
	catch (...)
	{
		return 0;
	}
}

static float get_world_distance_to_entity(const cache::entity_t& entity, cache::entity_t& local_player);

static bool is_player_knocked(const cache::entity_t& player)
{
	if (player.instance.address == 0)
		return false;

	rbx::model_instance_t model_instance = rbx::player_t(player.instance.address).get_model_instance();

	if (model_instance.address == 0)
		return false;

	rbx::instance_t body_effects = model_instance.find_first_child("BodyEffects");
	if (body_effects.address == 0)
	{
		std::vector<rbx::instance_t> children = model_instance.get_children();
		for (const auto& child : children)
		{
			if (child.get_name() == "BodyEffects")
			{
				body_effects = child;
				break;
			}
		}
		if (body_effects.address == 0)
			return false;
	}

	rbx::instance_t ko = body_effects.find_first_child("K.O");
	if (ko.address == 0)
		return false;

	std::string ko_class = ko.get_class_name();
	if (ko_class != "BoolValue")
		return false;

	bool value = false;

	try {
		value = memory->read<bool>(ko.address + Offsets::Misc::Value);
	}
	catch (...) {
		value = false;
	}

	return value;
}

static bool is_custom_entity_knocked(const settings::custom_entities::custom_entity_t& custom_entity)
{
	if (custom_entity.instance.address == 0)
		return false;

	rbx::instance_t instance(custom_entity.instance.address);
	std::string instance_class = instance.get_class_name();

	rbx::model_instance_t model_instance{ 0 };

	if (instance_class == "Model")
	{
		model_instance = rbx::model_instance_t(custom_entity.instance.address);
	}
	else
	{
		rbx::instance_t model_child = instance.find_first_child_by_class("Model");
		if (model_child.address == 0)
			return false;

		model_instance = rbx::model_instance_t(model_child.address);
	}

	if (model_instance.address == 0)
		return false;

	rbx::instance_t body_effects = model_instance.find_first_child("BodyEffects");
	if (body_effects.address == 0)
	{
		std::vector<rbx::instance_t> children = model_instance.get_children();
		for (const auto& child : children)
		{
			if (child.get_name() == "BodyEffects")
			{
				body_effects = child;
				break;
			}
		}

		if (body_effects.address == 0)
			return false;
	}

	rbx::instance_t ko = body_effects.find_first_child("K.O");
	if (ko.address == 0)
		return false;

	std::string ko_class = ko.get_class_name();
	if (ko_class != "BoolValue")
		return false;

	bool value = false;

	try {
		value = memory->read<bool>(ko.address + Offsets::Misc::Value);
	}
	catch (...) {
		value = false;
	}

	return value;
}

static bool is_jumping(const cache::entity_t& entity)
{
	if (entity.humanoid.address == 0)
		return false;

	rbx::humanoid_t humanoid(entity.humanoid.address);
	int humanoid_state = static_cast<int>(humanoid.get_state());

	if (humanoid_state == 3 || humanoid_state == 5)
		return true;

	auto root_it = entity.parts.find("HumanoidRootPart");
	if (root_it == entity.parts.end() || !root_it->second.address)
		return false;

	try
	{
		std::uint64_t prim_address = memory->read<std::uint64_t>(root_it->second.address + Offsets::BasePart::Primitive);
		if (!prim_address)
			return false;

		math::vector3 velocity = memory->read<math::vector3>(prim_address + Offsets::Primitive::AssemblyLinearVelocity);
		return velocity.y > 5.0f;
	}
	catch (...)
	{
		return false;
	}
}

static math::vector3 get_velocity(cache::entity_t& entity)
{
	auto root_it = entity.parts.find("HumanoidRootPart");
	if (root_it == entity.parts.end() || !root_it->second.address)
		root_it = entity.parts.find("Torso");
	if (root_it == entity.parts.end() || !root_it->second.address)
		root_it = entity.parts.find("Head");

	if (root_it == entity.parts.end() || !root_it->second.address)
	{
		return math::vector3(0.0f, 0.0f, 0.0f);
	}

	rbx::part_t part_copy = root_it->second;
	rbx::primitive_t prim = part_copy.get_primitive();

	if (!prim.address)
	{
		auto head_it = entity.parts.find("Head");
		if (head_it != entity.parts.end() && head_it->second.address)
		{
			part_copy = head_it->second;
			prim = part_copy.get_primitive();
		}

		if (!prim.address)
			return math::vector3(0.0f, 0.0f, 0.0f);
	}

	try
	{
		return memory->read<math::vector3>(prim.address + Offsets::Primitive::AssemblyLinearVelocity);
	}
	catch (...)
	{
		return math::vector3(0.0f, 0.0f, 0.0f);
	}
}

static math::vector3 apply_prediction(cache::entity_t& entity, const math::vector3& position)
{
	math::vector3 velocity = get_velocity(entity);

	float prediction_factor_x;
	float prediction_factor_y;

	if (settings::aimbot::air_prediction_enabled && is_jumping(entity))
	{
		prediction_factor_x = (20.0f - settings::aimbot::air_prediction_x) * 0.02f;
		prediction_factor_y = (20.0f - settings::aimbot::air_prediction_y) * 0.02f;
	}
	else
	{
		prediction_factor_x = (20.0f - settings::aimbot::prediction_x) * 0.02f;
		prediction_factor_y = (20.0f - settings::aimbot::prediction_y) * 0.02f;
	}

	math::vector3 predicted_offset;
	predicted_offset.x = velocity.x * prediction_factor_x;
	predicted_offset.y = velocity.y * prediction_factor_y;
	predicted_offset.z = 0.0f;

	return position + predicted_offset;
}

namespace easing {
	float linear(float t) {
		return t;
	}

	float ease_in_quad(float t) {
		return t * t;
	}

	float ease_out_quad(float t) {
		return t * (2 - t);
	}

	float ease_in_out_quad(float t) {
		return t < 0.5 ? 2 * t * t : -1 + (4 - 2 * t) * t;
	}

	float ease_in_cubic(float t) {
		return t * t * t;
	}

	float ease_out_cubic(float t) {
		return (--t) * t * t + 1;
	}

	float ease_in_out_cubic(float t) {
		return t < 0.5 ? 4 * t * t * t : (t - 1) * (2 * t - 2) * (2 * t - 2) + 1;
	}

	float ease_in_sine(float t) {
		return 1.0f - std::cosf((t * 3.14159265f) / 2.0f);
	}

	float ease_out_sine(float t) {
		return std::sinf((t * 3.14159265f) / 2.0f);
	}

	float ease_in_out_sine(float t) {
		return -(std::cosf(3.14159265f * t) - 1.0f) / 2.0f;
	}
}

static float get_distance_from_center(const math::vector2& point, const math::vector2& position)
{
	float dx{ position.x - point.x };
	float dy{ position.y - point.y };
	return std::sqrtf(dx * dx + dy * dy);
}

static bool get_target_point_for_entity
(
	const cache::entity_t& entity,
	const math::matrix4& view,
	const math::vector2& dims,
	float fov,
	float& out_distance,
	math::vector2& out_screen,
	bool fov_from_center = false   // true for camera/silent aim: FOV measured from screen center
)
{
	math::vector2 cursor_pos;
	if (fov_from_center)
	{
		// Silent aim: FOV circle is drawn at screen center, so check against screen center.
		// GetCursorPos() can't be used — cursor drifts off-center since silent aim
		// never moves it, causing targets inside the drawn circle to be rejected and
		// targets outside it to be selected.
		cursor_pos = { dims.x * 0.5f, dims.y * 0.5f };
	}
	else
	{
		POINT cursor{};
		if (!GetCursorPos(&cursor))
			return false;
		cursor_pos = { static_cast<float>(cursor.x), static_cast<float>(cursor.y) };
	}

	float best_distance = FLT_MAX;
	bool found = false;

	auto try_part = [&](const char* name)
		{
			auto it = entity.parts.find(name);
			if (it == entity.parts.end())
			{
				return;
			}

			rbx::part_t part{ it->second };
			if (!part.address)
			{
				return;
			}

			rbx::primitive_t primitive = part.get_primitive();
			if (!primitive.address)
			{
				return;
			}

			math::vector3 pos_3d;
			try
			{
				pos_3d = primitive.get_position();
				if (std::isnan(pos_3d.x) || std::isnan(pos_3d.y) || std::isnan(pos_3d.z))
					return;
				if (pos_3d.x == 0.0f && pos_3d.y == 0.0f && pos_3d.z == 0.0f)
					return;
			}
			catch (...)
			{
				return;
			}

			if (settings::aimbot::enable_prediction)
			{
				try
				{
					pos_3d = apply_prediction(const_cast<cache::entity_t&>(entity), pos_3d);
				}
				catch (...)
				{
				}
			}

			math::vector2 pos_2d{};

			if (!game::visengine.world_to_screen(pos_3d, pos_2d, dims, view))
			{
				return;
			}

			const float distance = get_distance_from_center(cursor_pos, pos_2d);

			if (settings::aimbot::use_fov && distance > fov)
			{
				return;
			}

			if (distance < best_distance)
			{
				best_distance = distance;
				out_screen = pos_2d;
				found = true;
			}
		};

	int target_part_to_use = settings::aimbot::target_part;
	if (settings::aimbot::air_part_enabled && entity.humanoid.address != 0 && is_jumping(entity))
	{
		target_part_to_use = settings::aimbot::air_part;
	}

	switch (target_part_to_use)
	{
	case 0:
		try_part("Head");
		if (!found) try_part("head");
		break;
	case 1:
		try_part("HumanoidRootPart");
		break;
	case 2:
	{
		auto part_names = bodyparts::get_part_names(entity, "Torso");
		for (const auto& name : part_names) try_part(name.c_str());
		break;
	}
	case 3:
	case 4:
	case 5:
	case 6:
	{
		const char* part_type = target_part_to_use == 3 ? "LeftArm" :
			target_part_to_use == 4 ? "RightArm" :
			target_part_to_use == 5 ? "LeftLeg" : "RightLeg";
		auto part_names = bodyparts::get_part_names(entity, part_type);
		for (const auto& name : part_names) try_part(name.c_str());
		break;
	}
	case 7:
	default:
	{
		const char* common_parts[] = { "Head", "HumanoidRootPart" };
		for (const char* name : common_parts) try_part(name);
		for (const std::string& part_type : { "Torso", "LeftArm", "RightArm", "LeftLeg", "RightLeg" })
		{
			auto part_names = bodyparts::get_part_names(entity, part_type);
			for (const auto& name : part_names) try_part(name.c_str());
		}
		break;
	}
	}

	if (!found)
	{
		return false;
	}

	out_distance = best_distance;
	return true;
}

static void mouse_aim(const math::vector2& target)
{
	// With smoothing disabled, use absolute cursor positioning rather than
	// relative mouse counts. This removes count-to-pixel scaling error and
	// prevents repeated relative corrections from accumulating.
	if (!settings::aimbot::smoothing)
	{
		const int target_x = static_cast<int>(std::lround(target.x));
		const int target_y = static_cast<int>(std::lround(target.y));
		SetCursorPos(target_x, target_y);
		return;
	}

	POINT cursor{};
	if (!GetCursorPos(&cursor))
		return;

	float delta_x = target.x - static_cast<float>(cursor.x);
	float delta_y = target.y - static_cast<float>(cursor.y);

	if (settings::misc::sensitivity_enabled)
	{
		delta_x *= settings::misc::sensitivity;
		delta_y *= settings::misc::sensitivity;
	}

	if (std::sqrtf(delta_x * delta_x + delta_y * delta_y) < 3.f)
		return;

	// Apply easing/smoothing before the rate-limiter so accumulated remainder is post-smooth.
	if (settings::aimbot::smoothing)
	{
		float tx = max(0.01f, min(1.0f, 1.0f / settings::aimbot::smoothingx));
		float ty = max(0.01f, min(1.0f, 1.0f / settings::aimbot::smoothingy));

		float sfx, sfy;
		switch (settings::aimbot::smoothing_style) {
		case 1:  sfx = easing::linear(tx);            sfy = easing::linear(ty);            break;
		case 2:  sfx = easing::ease_in_quad(tx);      sfy = easing::ease_in_quad(ty);      break;
		case 3:  sfx = easing::ease_out_quad(tx);     sfy = easing::ease_out_quad(ty);     break;
		case 4:  sfx = easing::ease_in_out_quad(tx);  sfy = easing::ease_in_out_quad(ty);  break;
		case 5:  sfx = easing::ease_in_cubic(tx);     sfy = easing::ease_in_cubic(ty);     break;
		case 6:  sfx = easing::ease_out_cubic(tx);    sfy = easing::ease_out_cubic(ty);    break;
		case 7:  sfx = easing::ease_in_out_cubic(tx); sfy = easing::ease_in_out_cubic(ty); break;
		case 8:  sfx = easing::ease_in_sine(tx);      sfy = easing::ease_in_sine(ty);      break;
		case 9:  sfx = easing::ease_out_sine(tx);     sfy = easing::ease_out_sine(ty);     break;
		case 10: sfx = easing::ease_in_out_sine(tx);  sfy = easing::ease_in_out_sine(ty);  break;
		default: sfx = tx;                             sfy = ty;                             break;
		}

		delta_x *= sfx;
		delta_y *= sfy;
	}

	else
	{
		// Relative mouse counts are not guaranteed to map 1:1 to screen pixels.
		// Use a conservative proportional correction and re-measure the target
		// on the next update. This is direct control, not temporal smoothing.
		constexpr float kDirectAimGain = 0.50f;
		delta_x *= kDirectAimGain;
		delta_y *= kDirectAimGain;

		// Bound each report so a sudden target/viewport change cannot produce
		// one enormous mouse movement, without making normal corrections feel slow.
		constexpr float kMaxDirectStep = 30.0f;
		delta_x = (std::max)(-kMaxDirectStep, (std::min)(kMaxDirectStep, delta_x));
		delta_y = (std::max)(-kMaxDirectStep, (std::min)(kMaxDirectStep, delta_y));
	}

	// Rate-limit to 8 ms, but never accumulate the full target delta while waiting.
	// mouse_aim() is called repeatedly with a fresh cursor position; adding each
	// repeated delta compounds the same movement and causes overshoot/oscillation.
	static thread_local std::chrono::steady_clock::time_point s_last_send{};

	const auto now = std::chrono::steady_clock::now();
	if (s_last_send != std::chrono::steady_clock::time_point{} &&
		std::chrono::duration_cast<std::chrono::milliseconds>(now - s_last_send).count() < 8)
	{
		return;
	}

	s_last_send = now;

	// Do not carry fractional movement between updates. A stale fraction can
	// keep pushing after the target crosses the cursor and create tiny wobble.
	const int move_x = static_cast<int>(std::round(delta_x));
	const int move_y = static_cast<int>(std::round(delta_y));

	if (move_x == 0 && move_y == 0)
		return;

	INPUT input{};
	input.type = INPUT_MOUSE;
	input.mi.dx = move_x;
	input.mi.dy = move_y;
	input.mi.dwFlags = MOUSEEVENTF_MOVE;
	SendInput(1, &input, sizeof(INPUT));
}

static void mouse_aimbot()
{
	if (aimbot::player.instance.address == 0)
	{
		return;
	}

	math::matrix4 view = game::visengine.get_viewmatrix();
	math::vector2 dims = game::visengine.get_dimensions();

	cache::entity_t local_player_snapshot;
	{
		std::lock_guard<std::mutex> lock(cache::mtx);
		local_player_snapshot = cache::cached_local_player;
	}

	float world_distance = get_world_distance_to_entity(aimbot::player, local_player_snapshot);
	if (world_distance == FLT_MAX)
	{
		return;
	}

	float distance{};
	math::vector2 target_screen{};
	if (get_target_point_for_entity(aimbot::player, view, dims, settings::aimbot::fov, distance, target_screen))
	{
		if (settings::aimbot::offset_enabled)
		{
			target_screen.x += settings::aimbot::offset_x;
			target_screen.y += settings::aimbot::offset_y;
		}
		mouse_aim(target_screen);
	}
}

static math::matrix3 look_at(const math::vector3& from, const math::vector3& to)
{
	math::vector3 forward = (to - from);
	float length = forward.length();
	if (length < 0.0001f)
	{
		return math::matrix3::identity();
	}
	forward = forward * (1.0f / length);

	math::vector3 world_up(0.0f, 1.0f, 0.0f);
	math::vector3 right = world_up.cross(forward);
	length = right.length();
	if (length < 0.0001f)
	{
		world_up = math::vector3(0.0f, 0.0f, 1.0f);
		right = world_up.cross(forward);
		length = right.length();
		if (length < 0.0001f)
		{
			return math::matrix3::identity();
		}
	}
	right = right * (1.0f / length);

	math::vector3 up = forward.cross(right);

	math::matrix3 result{};
	result.m[0][0] = -right.x;
	result.m[0][1] = up.x;
	result.m[0][2] = -forward.x;
	result.m[1][0] = -right.y;
	result.m[1][1] = up.y;
	result.m[1][2] = -forward.y;
	result.m[2][0] = -right.z;
	result.m[2][1] = up.z;
	result.m[2][2] = -forward.z;

	return result;
}

static math::matrix3 lerp_rotation(const math::matrix3& from, const math::matrix3& to, float t)
{
	math::vector3 from_forward = from.forward();
	math::vector3 to_forward = to.forward();

	math::vector3 from_right = from.right();
	math::vector3 to_right = to.right();

	math::vector3 from_up = from.up();
	math::vector3 to_up = to.up();

	math::vector3 lerped_forward = (from_forward + (to_forward - from_forward) * t).normalized();
	math::vector3 lerped_right = (from_right + (to_right - from_right) * t).normalized();
	math::vector3 lerped_up = lerped_forward.cross(lerped_right).normalized();
	lerped_right = lerped_up.cross(lerped_forward).normalized();

	math::matrix3 result{};
	result.m[0][0] = -lerped_right.x;
	result.m[0][1] = lerped_up.x;
	result.m[0][2] = -lerped_forward.x;
	result.m[1][0] = -lerped_right.y;
	result.m[1][1] = lerped_up.y;
	result.m[1][2] = -lerped_forward.y;
	result.m[2][0] = -lerped_right.z;
	result.m[2][1] = lerped_up.z;
	result.m[2][2] = -lerped_forward.z;

	return result;
}

// Write only the camera's 3x3 rotation matrix, then read it back to verify
// that the remote write reached the expected camera instance. Never touch position.
static bool write_camera_rotation_verified(std::uint64_t camera, const math::matrix3& rotation)
{
	if (!camera)
		return false;

	float rotation_data[9] = {
		rotation.m[0][0], rotation.m[0][1], rotation.m[0][2],
		rotation.m[1][0], rotation.m[1][1], rotation.m[1][2],
		rotation.m[2][0], rotation.m[2][1], rotation.m[2][2]
	};

	const std::uint64_t rotation_address = camera + Offsets::Camera::Rotation;
	memory->write_buffer(rotation_address, rotation_data, sizeof(rotation_data));

	// Read-back catches failed writes and stale/replaced camera pointers.
	const math::matrix3 observed = memory->read<math::matrix3>(rotation_address);
	float max_error = 0.0f;
	for (int row = 0; row < 3; ++row)
	{
		for (int col = 0; col < 3; ++col)
		{
			const float expected = rotation_data[row * 3 + col];
			const float actual = observed.m[row][col];
			if (!std::isfinite(actual))
				return false;
			max_error = (std::max)(max_error, std::fabs(expected - actual));
		}
	}

	if (max_error <= 0.0025f)
		return true;

	// One bounded correction for a transient lost write. Do not loop or repeatedly
	// fight the game's camera thread; a second read tells us whether it stuck.
	memory->write_buffer(rotation_address, rotation_data, sizeof(rotation_data));
	const math::matrix3 corrected = memory->read<math::matrix3>(rotation_address);
	max_error = 0.0f;
	for (int row = 0; row < 3; ++row)
	{
		for (int col = 0; col < 3; ++col)
		{
			const float expected = rotation_data[row * 3 + col];
			const float actual = corrected.m[row][col];
			if (!std::isfinite(actual))
				return false;
			max_error = (std::max)(max_error, std::fabs(expected - actual));
		}
	}

	static auto last_warning = std::chrono::steady_clock::time_point{};
	const auto now = std::chrono::steady_clock::now();
	if (max_error > 0.0025f &&
		(now - last_warning) >= std::chrono::seconds(1))
	{
		last_warning = now;
		char message[192]{};
		std::snprintf(message, sizeof(message),
			"[Obscyra Camera] Rotation read-back mismatch (camera=0x%llX, maxError=%.5f). Camera memory may be overwritten or stale.\\n",
			static_cast<unsigned long long>(camera), max_error);
		OutputDebugStringA(message);
	}

	return max_error <= 0.0025f;
}

static void camera_aimbot()
{
	if (aimbot::player.instance.address == 0 || game::datamodel.address == 0)
	{
		return;
	}

	std::uint64_t workspace = memory->read<std::uint64_t>(game::datamodel.address + Offsets::DataModel::Workspace);
	if (workspace == 0)
	{
		return;
	}

	std::uint64_t camera = memory->read<std::uint64_t>(workspace + Offsets::Workspace::CurrentCamera);
	if (camera == 0)
	{
		return;
	}

	math::vector3 target_pos;
	bool found_part = false;

	int target_part_to_use = settings::aimbot::target_part;
	if (settings::aimbot::air_part_enabled && aimbot::player.humanoid.address != 0 && is_jumping(aimbot::player))
	{
		target_part_to_use = settings::aimbot::air_part;
	}

	switch (target_part_to_use)
	{
	case 0: found_part = bodyparts::get_part_position(aimbot::player, "Head", target_pos); break;
	case 1: found_part = bodyparts::get_part_position(aimbot::player, "HumanoidRootPart", target_pos); break;
	case 2: found_part = bodyparts::get_part_position(aimbot::player, "Torso", target_pos); break;
	case 3: found_part = bodyparts::get_part_position(aimbot::player, "LeftArm", target_pos); break;
	case 4: found_part = bodyparts::get_part_position(aimbot::player, "RightArm", target_pos); break;
	case 5: found_part = bodyparts::get_part_position(aimbot::player, "LeftLeg", target_pos); break;
	case 6: found_part = bodyparts::get_part_position(aimbot::player, "RightLeg", target_pos); break;
	case 7:
	default:
	{
		std::vector<std::string> part_types = { "Head", "HumanoidRootPart", "Torso", "LeftArm", "RightArm", "LeftLeg", "RightLeg" };
		float best_distance = FLT_MAX;
		math::vector3 best_pos;
		math::vector3 nearest_camera_pos = memory->read<math::vector3>(camera + Offsets::Camera::Position);

		for (const auto& part_type : part_types)
		{
			math::vector3 pos;
			if (bodyparts::get_part_position(aimbot::player, part_type, pos))
			{
				float distance = (pos - nearest_camera_pos).length();
				if (distance < best_distance)
				{
					best_distance = distance;
					best_pos = pos;
					found_part = true;
				}
			}
		}

		if (found_part)
			target_pos = best_pos;
		break;
	}
	}

	if (!found_part)
	{
		return;
	}

	if (std::isnan(target_pos.x) || std::isnan(target_pos.y) || std::isnan(target_pos.z) ||
		(target_pos.x == 0.0f && target_pos.y == 0.0f && target_pos.z == 0.0f))
	{
		return;
	}

	math::vector3 camera_pos = memory->read<math::vector3>(camera + Offsets::Camera::Position);

	bool is_custom_entity = (aimbot::player.humanoid.address == 0);
	if (is_custom_entity)
	{
		std::uint64_t entity_key = aimbot::player.instance.address;
		auto prev_pos_it = aimbot::previous_positions.find(entity_key);
		if (prev_pos_it != aimbot::previous_positions.end())
		{
			math::vector3 prev_pos = prev_pos_it->second;
			math::vector3 pos_diff = target_pos - prev_pos;
			float pos_change = std::sqrtf(pos_diff.x * pos_diff.x + pos_diff.y * pos_diff.y + pos_diff.z * pos_diff.z);
			if (pos_change < 0.1f)
			{
				target_pos = prev_pos + pos_diff * 0.3f;
			}
			aimbot::previous_positions[entity_key] = target_pos;
		}
		else
		{
			aimbot::previous_positions[entity_key] = target_pos;
		}
	}

	if (settings::aimbot::enable_prediction)
	{
		target_pos = apply_prediction(aimbot::player, target_pos);
	}

	math::vector3 direction = target_pos - camera_pos;
	float distance = direction.length();
	if (distance < 0.1f)
	{
		return;
	}

	if (settings::aimbot::offset_enabled)
	{
		math::matrix3 current_rot = memory->read<math::matrix3>(camera + Offsets::Camera::Rotation);
		math::vector3 right = current_rot.right();
		math::vector3 up = current_rot.up();

		math::matrix4 view = game::visengine.get_viewmatrix();
		math::vector2 dims = game::visengine.get_dimensions();

		float fov_rad = 1.0472f;
		float scale_x = distance * std::tanf(fov_rad * 0.5f) * 2.0f / dims.x;
		float scale_y = distance * std::tanf(fov_rad * 0.5f) * 2.0f / dims.y;

		target_pos = target_pos + right * (settings::aimbot::offset_x * scale_x) + up * (-settings::aimbot::offset_y * scale_y);
	}

	math::matrix3 target_rot = look_at(camera_pos, target_pos);
	math::matrix3 current_rot = memory->read<math::matrix3>(camera + Offsets::Camera::Rotation);

	math::vector3 current_forward = current_rot.forward();
	math::vector3 target_forward = target_rot.forward();

	float current_yaw = std::atan2f(-current_forward.x, -current_forward.z);
	float current_pitch = std::asinf(max(-1.0f, min(1.0f, current_forward.y)));

	float target_yaw = std::atan2f(-target_forward.x, -target_forward.z);
	float target_pitch = std::asinf(max(-1.0f, min(1.0f, target_forward.y)));

	float yaw_diff = target_yaw - current_yaw;
	if (yaw_diff > 3.14159f)
	{
		yaw_diff -= 6.28318f;
	}
	else if (yaw_diff < -3.14159f)
	{
		yaw_diff += 6.28318f;
	}

	float pitch_diff = target_pitch - current_pitch;

	if (settings::misc::sensitivity_enabled)
	{
		yaw_diff *= settings::misc::sensitivity;
		pitch_diff *= settings::misc::sensitivity;
	}

	float total_angle_diff = std::sqrtf(yaw_diff * yaw_diff + pitch_diff * pitch_diff);
	if (total_angle_diff < 0.001f)
	{
		return;
	}

	if (settings::aimbot::smoothing) {
		float tx = 1.0f / settings::aimbot::smoothingx;
		float ty = 1.0f / settings::aimbot::smoothingy;

		tx = max(0.01f, min(1.0f, tx));
		ty = max(0.01f, min(1.0f, ty));

		float smooth_factor_x, smooth_factor_y;

		switch (settings::aimbot::smoothing_style) {
		case 1: smooth_factor_x = easing::linear(tx); smooth_factor_y = easing::linear(ty); break;
		case 2: smooth_factor_x = easing::ease_in_quad(tx); smooth_factor_y = easing::ease_in_quad(ty); break;
		case 3: smooth_factor_x = easing::ease_out_quad(tx); smooth_factor_y = easing::ease_out_quad(ty); break;
		case 4: smooth_factor_x = easing::ease_in_out_quad(tx); smooth_factor_y = easing::ease_in_out_quad(ty); break;
		case 5: smooth_factor_x = easing::ease_in_cubic(tx); smooth_factor_y = easing::ease_in_cubic(ty); break;
		case 6: smooth_factor_x = easing::ease_out_cubic(tx); smooth_factor_y = easing::ease_out_cubic(ty); break;
		case 7: smooth_factor_x = easing::ease_in_out_cubic(tx); smooth_factor_y = easing::ease_in_out_cubic(ty); break;
		case 8: smooth_factor_x = easing::ease_in_sine(tx); smooth_factor_y = easing::ease_in_sine(ty); break;
		case 9: smooth_factor_x = easing::ease_out_sine(tx); smooth_factor_y = easing::ease_out_sine(ty); break;
		case 10: smooth_factor_x = easing::ease_in_out_sine(tx); smooth_factor_y = easing::ease_in_out_sine(ty); break;
		default: smooth_factor_x = tx; smooth_factor_y = ty; break;
		}

		// Track our own smooth state — do NOT use current_rot from memory as
		// "current position" each frame. Roblox's CameraModule overwrites the
		// camera address at 60 Hz, so reading it back gives Roblox's value, not
		// ours: lerp resets every 16 ms → oscillation / shake.
		// Instead we own the state in thread_local and step it ourselves.
		static thread_local float tracked_yaw = 0.0f;
		static thread_local float tracked_pitch = 0.0f;
		static thread_local std::uint64_t last_target = 0;

		// If reset flag fired (keybind released or target died), force reseed
		// so the state re-anchors to the real camera angle — no jump on restart.
		if (g_cam_reset.exchange(false)) {
			tracked_yaw = current_yaw;
			tracked_pitch = current_pitch;
			last_target = 0;
		}

		// Re-seed from the actual camera whenever the target changes so we don't
		// snap from a stale angle.
		std::uint64_t cur_target = aimbot::player.instance.address;
		if (cur_target != last_target) {
			tracked_yaw = current_yaw;
			tracked_pitch = current_pitch;
			last_target = cur_target;
		}

		// Diff from our tracked position, not from memory.
		float tr_yaw_diff = target_yaw - tracked_yaw;
		if (tr_yaw_diff > 3.14159f) tr_yaw_diff -= 6.28318f;
		if (tr_yaw_diff < -3.14159f) tr_yaw_diff += 6.28318f;
		float tr_pitch_diff = target_pitch - tracked_pitch;

		tracked_yaw += tr_yaw_diff * smooth_factor_x;
		tracked_pitch += tr_pitch_diff * smooth_factor_y;
		tracked_pitch = max(-1.5533f, min(1.5533f, tracked_pitch));

		math::vector3 lerped_forward;
		lerped_forward.x = -std::sinf(tracked_yaw) * std::cosf(tracked_pitch);
		lerped_forward.y = std::sinf(tracked_pitch);
		lerped_forward.z = -std::cosf(tracked_yaw) * std::cosf(tracked_pitch);

		if (std::isnan(lerped_forward.x) || std::isnan(lerped_forward.y) || std::isnan(lerped_forward.z))
			return;

		// Rotation-only write with read-back verification. If Roblox or a stale
		// camera pointer defeats the write, the helper performs one bounded retry.
		math::matrix3 smoothed_rotation = look_at(camera_pos, camera_pos + lerped_forward * distance);
		write_camera_rotation_verified(camera, smoothed_rotation);
	}
	else {
		write_camera_rotation_verified(camera, target_rot);
	}
}

// ============================================================================
// Silent Aim (PF only) - Camera Part rotation method
// Writes a look-at rotation matrix to Camera's child "Part" primitive.
// PF reads bullet direction from this Part, so it redirects shots without
// visibly moving the camera. The m[1][1]=0.01f trick prevents visual snap.
// ============================================================================
static void pf_claudeai_aimbot()
{
	if (!game::is_phantom_forces)
		return;

	if (aimbot::player.instance.address == 0 || game::datamodel.address == 0)
		return;

	std::uint64_t workspace = memory->read<std::uint64_t>(game::datamodel.address + Offsets::DataModel::Workspace);
	if (workspace == 0)
		return;

	std::uint64_t camera = memory->read<std::uint64_t>(workspace + Offsets::Workspace::CurrentCamera);
	if (camera == 0)
		return;

	rbx::instance_t camera_instance(camera);
	rbx::instance_t camera_part_inst = camera_instance.find_first_child("Part");
	if (camera_part_inst.address == 0)
		return;

	rbx::part_t camera_part(camera_part_inst.address);
	rbx::primitive_t cam_prim = camera_part.get_primitive();
	if (cam_prim.address == 0)
		return;

	math::vector3 camera_pos = memory->read<math::vector3>(camera + Offsets::Camera::Position);

	// Get target position using selected target part
	int target_part_to_use = settings::aimbot::target_part;
	if (settings::aimbot::air_part_enabled && aimbot::player.humanoid.address != 0 && is_jumping(aimbot::player))
		target_part_to_use = settings::aimbot::air_part;

	math::vector3 target_pos;
	bool found_part = false;

	switch (target_part_to_use)
	{
	case 0: found_part = bodyparts::get_part_position(aimbot::player, "Head", target_pos); break;
	case 1: found_part = bodyparts::get_part_position(aimbot::player, "HumanoidRootPart", target_pos); break;
	case 2: found_part = bodyparts::get_part_position(aimbot::player, "Torso", target_pos); break;
	case 3: found_part = bodyparts::get_part_position(aimbot::player, "LeftArm", target_pos); break;
	case 4: found_part = bodyparts::get_part_position(aimbot::player, "RightArm", target_pos); break;
	case 5: found_part = bodyparts::get_part_position(aimbot::player, "LeftLeg", target_pos); break;
	case 6: found_part = bodyparts::get_part_position(aimbot::player, "RightLeg", target_pos); break;
	case 7:
	default:
	{
		std::vector<std::string> part_types = { "Head", "HumanoidRootPart", "Torso", "LeftArm", "RightArm", "LeftLeg", "RightLeg" };
		float best_distance = FLT_MAX;
		for (const auto& part_type : part_types)
		{
			math::vector3 pos;
			if (bodyparts::get_part_position(aimbot::player, part_type, pos))
			{
				float distance = (pos - camera_pos).length();
				if (distance < best_distance)
				{
					best_distance = distance;
					target_pos = pos;
					found_part = true;
				}
			}
		}
		break;
	}
	}

	if (!found_part)
		return;

	if (std::isnan(target_pos.x) || std::isnan(target_pos.y) || std::isnan(target_pos.z) ||
		(target_pos.x == 0.0f && target_pos.y == 0.0f && target_pos.z == 0.0f))
		return;

	if (settings::aimbot::enable_prediction)
		target_pos = apply_prediction(aimbot::player, target_pos);

	// Head offset
	target_pos.y += settings::aimbot::ai_silent_y_offset;

	auto claudeai_look_at = [](const math::vector3& from, const math::vector3& to) -> math::matrix3
		{
			math::vector3 dir = to - from;
			float len = dir.length();
			if (len < 0.0001f) return math::matrix3::identity();
			math::vector3 forward = dir * (1.0f / len);

			math::vector3 world_up(0.0f, 1.0f, 0.0f);
			math::vector3 right = world_up.cross(forward);
			len = right.length();
			if (len < 0.0001f) return math::matrix3::identity();
			right = right * (1.0f / len);

			math::vector3 up = forward.cross(right);

			math::matrix3 r{};
			r.m[0][0] = -right.x;  r.m[0][1] = up.x;  r.m[0][2] = -forward.x;
			r.m[1][0] = right.y;  r.m[1][1] = up.y;  r.m[1][2] = -forward.y;
			r.m[2][0] = -right.z;  r.m[2][1] = up.z;  r.m[2][2] = -forward.z;
			return r;
		};

	math::matrix3 target_matrix = claudeai_look_at(camera_pos, target_pos);
	target_matrix.m[1][1] = 0.01f;

	memory->write<math::matrix3>(cam_prim.address + Offsets::Primitive::Rotation, target_matrix);

	std::this_thread::sleep_for(std::chrono::milliseconds(2));
}

static float get_world_distance_to_entity(const cache::entity_t& entity, cache::entity_t& local_player)
{
	auto target_it = entity.parts.find("HumanoidRootPart");
	if (target_it == entity.parts.end() || !target_it->second.address)
		target_it = entity.parts.find("Torso");
	if (target_it == entity.parts.end() || !target_it->second.address)
		target_it = entity.parts.find("Head");

	if (target_it == entity.parts.end() || !target_it->second.address)
	{
		return FLT_MAX;
	}

	rbx::part_t target_part_copy = target_it->second;
	rbx::primitive_t target_primitive = target_part_copy.get_primitive();

	if (!target_primitive.address)
	{
		// Try falling back to Head if primitive failed on root part
		auto head_it = entity.parts.find("Head");
		if (head_it != entity.parts.end() && head_it->second.address)
		{
			target_part_copy = head_it->second;
			target_primitive = target_part_copy.get_primitive();
		}

		if (!target_primitive.address)
			return FLT_MAX;
	}

	math::vector3 target_pos;
	try
	{
		target_pos = target_primitive.get_position();
	}
	catch (...)
	{
		return FLT_MAX;
	}

	math::vector3 local_pos{};
	bool local_valid = false;

	auto local_it = local_player.parts.find("HumanoidRootPart");
	if (local_it != local_player.parts.end() && local_it->second.address)
	{
		rbx::part_t local_part_copy = local_it->second;
		rbx::primitive_t local_primitive = local_part_copy.get_primitive();
		if (local_primitive.address)
		{
			try
			{
				local_pos = local_primitive.get_position();
				local_valid = true;
			}
			catch (...) {}
		}
	}

	if (!local_valid && game::datamodel.address != 0)
	{
		std::uint64_t workspace = memory->read<std::uint64_t>(game::datamodel.address + Offsets::DataModel::Workspace);
		if (workspace != 0)
		{
			std::uint64_t camera = memory->read<std::uint64_t>(workspace + Offsets::Workspace::CurrentCamera);
			if (camera != 0)
			{
				try
				{
					local_pos = memory->read<math::vector3>(camera + Offsets::Camera::Position);
					local_valid = true;
				}
				catch (...) {}
			}
		}
	}

	if (!local_valid)
	{
		return FLT_MAX;
	}

	if (std::isnan(local_pos.x) || std::isnan(local_pos.y) || std::isnan(local_pos.z) ||
		std::isnan(target_pos.x) || std::isnan(target_pos.y) || std::isnan(target_pos.z))
		return FLT_MAX;

	if ((local_pos.x == 0.0f && local_pos.y == 0.0f && local_pos.z == 0.0f) ||
		(target_pos.x == 0.0f && target_pos.y == 0.0f && target_pos.z == 0.0f))
		return FLT_MAX;

	return local_pos.distance(target_pos);
}

static cache::entity_t get_closest_player(const math::matrix4& view, const math::vector2& dims)
{
	cache::entity_t best_player{};
	float closest = FLT_MAX;

	std::vector<cache::entity_t> entities_snapshot;
	cache::entity_t local_player_snapshot;
	{
		std::lock_guard<std::mutex> lock(cache::mtx);
		entities_snapshot = cache::cached_players;
		local_player_snapshot = cache::cached_local_player;
	}

	// camera world position — read directly from Camera instance (same source as rest of aimbot)
	// NOTE: game::visengine view matrix is a projection matrix, NOT a pure view matrix;
	// decomposing camera world pos from it produces garbage. Read the position directly.
	math::vector3 wc_cam_pos{};
	if (game::camera != 0)
		wc_cam_pos = memory->read<math::vector3>(game::camera + Offsets::Camera::Position);

	for (cache::entity_t& entity : entities_snapshot)
	{
		if (!entity.instance.address)
		{
			continue;
		}

		if (entity.instance.address == local_player_snapshot.instance.address)
		{
			continue;
		}

		if (settings::aimbot::teamcheck && entity.team != 0 && entity.team == local_player_snapshot.team)
		{
			continue;
		}

		if (settings::rage::is_whitelisted(entity.name))
		{
			continue;
		}

		// Target filter: if a player is targeted, skip everyone else
		if (settings::rage::playerlist::enabled && !settings::rage::playerlist::target_name.empty() && entity.name != settings::rage::playerlist::target_name)
		{
			continue;
		}

		if (settings::aimbot::knock_check && entity.humanoid.address != 0 && is_player_knocked(entity))
		{
			continue;
		}

		if (settings::aimbot::health_check_enabled && entity.health < settings::aimbot::min_health)
		{
			continue;
		}

		if (settings::visuals::max_distance_enabled && local_player_snapshot.instance.address != 0)
		{
			float dist = get_world_distance_to_entity(entity, local_player_snapshot);
			if (dist > settings::visuals::max_distance)
				continue;
		}

		if (local_player_snapshot.instance.address != 0)
		{
			float world_distance = get_world_distance_to_entity(entity, local_player_snapshot);
			if (world_distance == FLT_MAX)
			{
				continue;
			}
		}

		// visible check gate: skip enemies behind walls (wallbang overrides when silent aim is active)
		if (settings::aimbot::visible_check && !settings::silentaim::wallbang_enabled)
		{
			auto wb_it = entity.parts.find("HumanoidRootPart");
			if (wb_it == entity.parts.end() || !wb_it->second.address)
				wb_it = entity.parts.find("Head");
			if (wb_it != entity.parts.end() && wb_it->second.address)
			{
				try
				{
					rbx::part_t wb_part{ wb_it->second };
					rbx::primitive_t wb_prim = wb_part.get_primitive();
					if (wb_prim.address)
					{
						math::vector3 ep = wb_prim.get_position();
						if (!wallcheck->is_visible(wc_cam_pos, ep))
							continue;
					}
				}
				catch (...) {}
			}
		}

		float distance{};
		math::vector2 target_screen{};
		const bool center_based_mode = (settings::aimbot::mode != 0);
		if (!get_target_point_for_entity(entity, view, dims, settings::aimbot::fov, distance, target_screen, center_based_mode))
		{
			continue;
		}

		if (distance < closest)
		{
			closest = distance;
			best_player = entity;
		}
	}

	std::vector<settings::custom_entities::custom_container_t> containers_snapshot;
	{
		std::lock_guard<std::mutex> lock(custom_entities::containers_mtx);
		containers_snapshot = settings::custom_entities::containers;
	}

	for (const auto& container : containers_snapshot)
	{
		if (!container.enabled) continue;

		for (const auto& custom_entity : container.entities)
		{
			if (!custom_entity.enabled) continue;
			if (!custom_entity.instance.address) continue;

			if (settings::aimbot::knock_check && is_custom_entity_knocked(custom_entity))
				continue;

			if (custom_entity.root_part.position.x == 0 && custom_entity.root_part.position.y == 0 && custom_entity.root_part.position.z == 0)
				continue;

			cache::entity_t custom_wrapper{};
			custom_wrapper.instance = custom_entity.instance;
			const math::vector2 candidate_dims = game::visengine.get_dimensions();
			const math::matrix4 candidate_view = game::visengine.get_viewmatrix();
			for (const auto& part_pair : custom_entity.parts)
			{
				if (part_pair.second.part.address)
					custom_wrapper.parts[part_pair.first] = part_pair.second.part;
			}

			const char* selected_part = nullptr;
			switch (settings::aimbot::target_part)
			{
			case 0: selected_part = "Head"; break;
			case 1: selected_part = "HumanoidRootPart"; break;
			case 2: selected_part = "Torso"; break;
			case 3: selected_part = "LeftArm"; break;
			case 4: selected_part = "RightArm"; break;
			case 5: selected_part = "LeftLeg"; break;
			case 6: selected_part = "RightLeg"; break;
			default: break; // Nearest
			}

			math::vector3 target_pos{};
			bool got_target_part = false;
			if (selected_part)
				got_target_part = bodyparts::get_part_position(custom_wrapper, selected_part, target_pos);
			else
			{
				const char* nearest_parts[] = {
					"Head", "HumanoidRootPart", "Torso",
					"LeftArm", "RightArm", "LeftLeg", "RightLeg"
				};
				float best_part_distance = FLT_MAX;
				for (const char* part_type : nearest_parts)
				{
					math::vector3 candidate{};
					if (!bodyparts::get_part_position(custom_wrapper, part_type, candidate))
						continue;
					math::vector2 candidate_screen{};
					if (!game::visengine.world_to_screen(candidate, candidate_screen, candidate_dims, candidate_view))
						continue;
					const math::vector2 screen_center{ candidate_dims.x * 0.5f, candidate_dims.y * 0.5f };
					const float distance = get_distance_from_center(screen_center, candidate_screen);
					if (distance < best_part_distance)
					{
						best_part_distance = distance;
						target_pos = candidate;
						got_target_part = true;
					}
				}
			}

			if (!got_target_part)
			{
				// Some custom entity sources only expose cached Head/Root metadata.
				if (settings::aimbot::target_part == 1 &&
					custom_entity.root_part.part.address)
					target_pos = custom_entity.root_part.position;
				else if (custom_entity.head.part.address)
					target_pos = custom_entity.head.position;
				else
					continue;
			}

			if (isnan(target_pos.x) || isnan(target_pos.y) || isnan(target_pos.z) ||
				(target_pos.x == 0 && target_pos.y == 0 && target_pos.z == 0))
				continue;

			std::uint64_t entity_key = custom_entity.instance.address;
			auto prev_pos_it = aimbot::previous_positions.find(entity_key);
			if (prev_pos_it != aimbot::previous_positions.end())
			{
				math::vector3 prev_pos = prev_pos_it->second;
				math::vector3 pos_diff = target_pos - prev_pos;
				float pos_change = std::sqrtf(pos_diff.x * pos_diff.x + pos_diff.y * pos_diff.y + pos_diff.z * pos_diff.z);
				if (pos_change < 0.01f)
				{
					target_pos = prev_pos;
				}
				else
				{
					aimbot::previous_positions[entity_key] = target_pos;
				}
			}
			else
			{
				aimbot::previous_positions[entity_key] = target_pos;
			}

			math::vector2 dimensions = game::visengine.get_dimensions();
			math::matrix4 view_matrix = game::visengine.get_viewmatrix();
			math::vector2 screen_pos;
			if (!game::visengine.world_to_screen(target_pos, screen_pos, dimensions, view_matrix))
				continue;

			if (screen_pos.x < 0 || screen_pos.y < 0 || screen_pos.x > dimensions.x || screen_pos.y > dimensions.y)
				continue;

			math::vector2 cursor_pos = { dimensions.x * 0.5f, dimensions.y * 0.5f };
			float distance_2d = sqrtf((screen_pos.x - cursor_pos.x) * (screen_pos.x - cursor_pos.x) +
				(screen_pos.y - cursor_pos.y) * (screen_pos.y - cursor_pos.y));

			if (settings::aimbot::use_fov && distance_2d > settings::aimbot::fov)
				continue;

			if (distance_2d < closest)
			{
				closest = distance_2d;
				best_player = cache::entity_t{};
				best_player.instance = custom_entity.instance;
				best_player.name = custom_entity.name;
				best_player.display_name = custom_entity.name;
				best_player.humanoid = rbx::humanoid_t{ 0 };
				best_player.rig_type = 0;
				best_player.team = 0;
				best_player.health = 0.0f;
				best_player.max_health = 0.0f;
				best_player.knocked = false;

				best_player.parts.clear();
				for (const auto& part_pair : custom_entity.parts)
				{
					if (part_pair.second.part.address != 0)
					{
						try
						{
							rbx::part_t part_copy = part_pair.second.part;
							rbx::primitive_t test_prim = part_copy.get_primitive();
							if (test_prim.address != 0)
							{
								best_player.parts[part_pair.first] = part_pair.second.part;
							}
						}
						catch (...)
						{
							continue;
						}
					}
				}
			}
		}
	}

	// Target hysteresis: prefer the current target if it's still in FOV
	// to prevent flickering between players every frame
	if (aimbot::last_target.instance.address != 0 &&
		best_player.instance.address != aimbot::last_target.instance.address)
	{
		float last_distance{};
		math::vector2 last_screen{};
		bool last_still_valid = false;

		// Check if last target is still in the entity list and within FOV
		for (cache::entity_t& entity : entities_snapshot)
		{
			if (entity.instance.address == aimbot::last_target.instance.address)
			{
				if (get_target_point_for_entity(entity, view, dims, settings::aimbot::fov, last_distance, last_screen, settings::aimbot::mode != 0))
				{
					last_still_valid = true;
					// Keep last target unless new one is significantly closer (30% threshold)
					if (best_player.instance.address == 0 || last_distance < closest * 1.3f)
					{
						best_player = entity;
					}
				}
				break;
			}
		}

		if (!last_still_valid)
		{
			// Also check custom entities
			for (const auto& container : containers_snapshot)
			{
				if (!container.enabled) continue;
				for (const auto& custom_entity : container.entities)
				{
					if (!custom_entity.enabled || !custom_entity.instance.address) continue;
					if (custom_entity.instance.address == aimbot::last_target.instance.address)
					{
						last_still_valid = true;
						break;
					}
				}
				if (last_still_valid) break;
			}
		}
	}

	return best_player;
}

static bool is_target_valid(const cache::entity_t& entity)
{
	if (entity.instance.address == 0)
	{
		return false;
	}

	if (entity.instance.address == cache::cached_local_player.instance.address)
	{
		return false;
	}

	if (settings::aimbot::teamcheck && entity.team != 0 && entity.team == cache::cached_local_player.team)
	{
		return false;
	}

	if (settings::rage::is_whitelisted(entity.name))
	{
		return false;
	}

	if (settings::aimbot::knock_check && entity.humanoid.address != 0 && is_player_knocked(entity))
	{
		return false;
	}

	if (settings::aimbot::health_check_enabled && entity.health < settings::aimbot::min_health)
	{
		return false;
	}

	if (settings::visuals::max_distance_enabled && cache::cached_local_player.instance.address != 0)
	{
		float dist = get_world_distance_to_entity(entity, cache::cached_local_player);
		if (dist > settings::visuals::max_distance)
			return false;
	}

	return true;
}

void aimbot::run()
{
	using namespace std::chrono_literals;

	keybind::keybind_t aimbot_kb{};
	aimbot_kb.key = settings::aimbot::keybind;
	aimbot_kb.mode = static_cast<keybind::activation_mode>(settings::aimbot::activation_mode);

	for (;;)
	{
		if (!settings::aimbot::enabled)
		{
			aimbot::sticky_target = cache::entity_t{};
			aimbot::last_target = cache::entity_t{};
			if (s_cam_scriptable_set) {
				try {
					if (s_cam_owned_instance && s_cam_orig_type != -1)
						memory->write<int>(s_cam_owned_instance + Offsets::Camera::CameraType, s_cam_orig_type);
				}
				catch (...) {}
				s_cam_scriptable_set = false;
				s_cam_orig_type = -1;
				s_cam_owned_instance = 0;
			}
			Sleep(1);
			continue;
		}

		aimbot_kb.key = settings::aimbot::keybind;
		aimbot_kb.mode = static_cast<keybind::activation_mode>(settings::aimbot::activation_mode);

		// Watch the actual Workspace.CurrentCamera instance. Roblox can replace
		// it during respawn/camera transitions; save that instance's own type and
		// re-acquire Scriptable ownership instead of applying stale state.
		if (settings::aimbot::mode == 1) {
			const std::uint64_t active_camera = get_active_camera_for_aimbot();
			if (active_camera) {
				try {
					if (!s_cam_scriptable_set || active_camera != s_cam_owned_instance) {
						s_cam_owned_instance = active_camera;
						s_cam_orig_type = memory->read<int>(active_camera + Offsets::Camera::CameraType);
						s_cam_scriptable_set = true;
						g_cam_reset = true;
					}
					const int observed_type = memory->read<int>(active_camera + Offsets::Camera::CameraType);
					if (observed_type != 6)
						memory->write<int>(active_camera + Offsets::Camera::CameraType, 6);
				}
				catch (...) {}
			}
		}
		else if (s_cam_scriptable_set) {
			try {
				if (s_cam_owned_instance && s_cam_orig_type != -1)
					memory->write<int>(s_cam_owned_instance + Offsets::Camera::CameraType, s_cam_orig_type);
			}
			catch (...) {}
			s_cam_scriptable_set = false;
			s_cam_orig_type = -1;
			s_cam_owned_instance = 0;
		}

		if (!keybind::is_active(aimbot_kb))
		{
			// Signal camera_aimbot to reseed its smooth state — prevents the
			// unnatural angle jump when the keybind is pressed again.
			if (settings::aimbot::mode == 1)
				g_cam_reset = true;

			aimbot::sticky_target = cache::entity_t{};
			aimbot::player = cache::entity_t{};
			aimbot::last_target = cache::entity_t{};


			// Keep Scriptable camera ownership while the aimbot feature remains enabled.
			// Restoring CameraType on key release lets Roblox's cached CameraModule
			// orientation overwrite the angle we just set, causing the visible snap-back.
			// The original camera type/subject are restored only when the feature itself is disabled.

			Sleep(1);
			continue;
		}

		// Camera ownership is enforced above, before keybind handling.
		math::matrix4 view = game::visengine.get_viewmatrix();
		math::vector2 dims = game::visengine.get_dimensions();

		cache::entity_t player{};

		if (settings::aimbot::sticky_aim && aimbot::sticky_target.instance.address != 0)
		{
			cache::entity_t refreshed_target{};
			bool target_found = false;
			{
				std::lock_guard<std::mutex> lock(cache::mtx);
				for (const auto& entity : cache::cached_players)
				{
					if (entity.instance.address == aimbot::sticky_target.instance.address)
					{
						refreshed_target = entity;
						target_found = true;
						break;
					}
				}
			}

			if (!target_found)
			{
				std::vector<settings::custom_entities::custom_container_t> containers_snapshot;
				{
					std::lock_guard<std::mutex> lock(custom_entities::containers_mtx);
					containers_snapshot = settings::custom_entities::containers;
				}

				for (const auto& container : containers_snapshot)
				{
					if (!container.enabled) continue;

					for (const auto& custom_entity : container.entities)
					{
						if (!custom_entity.enabled) continue;
						if (custom_entity.instance.address != aimbot::sticky_target.instance.address) continue;

						if (settings::aimbot::knock_check && is_custom_entity_knocked(custom_entity))
							continue;

						if (custom_entity.root_part.position.x == 0 && custom_entity.root_part.position.y == 0 && custom_entity.root_part.position.z == 0)
							continue;

						refreshed_target = cache::entity_t{};
						refreshed_target.instance = custom_entity.instance;
						refreshed_target.name = custom_entity.name;
						refreshed_target.display_name = custom_entity.name;
						refreshed_target.humanoid = rbx::humanoid_t{ 0 };
						refreshed_target.rig_type = 0;
						refreshed_target.team = 0;
						refreshed_target.health = 0.0f;
						refreshed_target.max_health = 0.0f;
						refreshed_target.knocked = false;

						for (const auto& part_pair : custom_entity.parts)
						{
							if (part_pair.second.part.address != 0)
							{
								try
								{
									rbx::part_t part_copy = part_pair.second.part;
									rbx::primitive_t test_prim = part_copy.get_primitive();
									if (test_prim.address != 0)
									{
										refreshed_target.parts[part_pair.first] = part_pair.second.part;
									}
								}
								catch (...)
								{
									continue;
								}
							}
						}

						target_found = true;
						break;
					}

					if (target_found)
						break;
				}
			}

			if (target_found)
			{
				if (refreshed_target.humanoid.address == 0 || is_target_valid(refreshed_target))
				{
					player = refreshed_target;
					aimbot::sticky_target = refreshed_target;
				}
				else
				{
					aimbot::sticky_target = refreshed_target;
					aimbot::player = cache::entity_t{};
					Sleep(1);
					continue;
				}
			}
			else
			{
				aimbot::sticky_target = cache::entity_t{};
				aimbot::player = cache::entity_t{};
				Sleep(1);
				continue;
			}
		}
		else
		{
			player = get_closest_player(view, dims);
			if (settings::aimbot::sticky_aim && player.instance.address != 0)
			{
				aimbot::sticky_target = player;
			}
		}
		if (player.instance.address == 0)
		{
			aimbot::player = cache::entity_t{};
			aimbot::sticky_target = cache::entity_t{};
			aimbot::last_target = cache::entity_t{};
			Sleep(1);
			continue;
		}

		aimbot::player = player;
		aimbot::last_target = player;

		// Camera mode: skip dead/knocked targets using cached fields — no extra memory
		// reads, and cached state is stable (no rapid toggle that would thrash g_cam_reset).
		// Use health <= 0 because Rivals doesn't always set K.O when health hits 0.
		if (settings::aimbot::mode == 1 && (player.knocked || player.health <= 0.0f))
		{
			aimbot::player = cache::entity_t{};
			aimbot::sticky_target = cache::entity_t{};
			aimbot::last_target = cache::entity_t{};
			Sleep(1);
			continue;
		}

		std::vector<std::uint64_t> entities_to_keep;
		entities_to_keep.push_back(player.instance.address);
		if (aimbot::sticky_target.instance.address != 0)
		{
			entities_to_keep.push_back(aimbot::sticky_target.instance.address);
		}

		{
			std::lock_guard<std::mutex> lock(cache::mtx);
			for (const auto& entity : cache::cached_players)
			{
				if (entity.instance.address != 0)
				{
					entities_to_keep.push_back(entity.instance.address);
				}
			}
		}

		{
			std::lock_guard<std::mutex> lock(custom_entities::containers_mtx);
			for (const auto& container : settings::custom_entities::containers)
			{
				for (const auto& custom_entity : container.entities)
				{
					if (custom_entity.instance.address != 0)
					{
						entities_to_keep.push_back(custom_entity.instance.address);
					}
				}
			}
		}

		auto it = aimbot::previous_positions.begin();
		while (it != aimbot::previous_positions.end())
		{
			bool found = false;
			for (std::uint64_t addr : entities_to_keep)
			{
				if (it->first == addr)
				{
					found = true;
					break;
				}
			}
			if (!found)
			{
				it = aimbot::previous_positions.erase(it);
			}
			else
			{
				++it;
			}
		}

		if (settings::aimbot::mode == 0)
		{
			mouse_aimbot();
		}
		else if (settings::aimbot::mode == 1)
		{
			camera_aimbot();
		}
		else if (settings::aimbot::mode == 2)
		{
			pf_claudeai_aimbot();
		}

		if (settings::aimbot::mode == 0 || settings::aimbot::smoothing || settings::menu::performance_mode)
		{
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		}
	}
}
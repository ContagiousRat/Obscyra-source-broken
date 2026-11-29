// lang: C++, file: autokill.cpp, target: Windows 11, MSVC
// Teleports the local player above the nearest valid target and holds that
// position while Combat Teleport is active.

#include "autokill.h"

#include <game/game.h>
#include <cache/cache.h>
#include <sdk/sdk.h>
#include <sdk/math/math.h>
#include <memory/memory.h>
#include <Offsets/Offsets.hpp>
#include <settings.h>
#include <features/aimbot/aimbot.h>
#include <features/keybind/keybind.h>

#include <thread>
#include <chrono>
#include <mutex>

// Studs above the target's head to lock onto.
static constexpr float AUTO_KILL_HEIGHT_OFFSET = 3.5f;

// Write iterations per tick — same burst pattern used by orbit/hipheight.
static constexpr int AUTO_KILL_WRITE_ITERS = 10000;

void rage::autokill::run()
{
	// Keep this object alive across loop iterations: keybind::is_active stores
	// toggle state and the previous key-down state inside keybind_t.
	keybind::keybind_t activation_key{};
	int previous_key = -1;
	int previous_mode = -1;

	while (true)
	{
		const int configured_key = settings::rage::autokill::keybind;
		const int configured_mode = settings::rage::autokill::activation_mode;

		if (configured_key != previous_key || configured_mode != previous_mode)
		{
			activation_key.key = configured_key;
			activation_key.mode = configured_mode == 0
				? keybind::activation_mode::toggle
				: configured_mode == 1
					? keybind::activation_mode::hold
					: keybind::activation_mode::always;
			activation_key.state = false;
			activation_key.was_pressed = false;
			previous_key = configured_key;
			previous_mode = configured_mode;
		}

		// The checkbox is the master enable. When no key is assigned, it acts
		// as the activation control; otherwise use the selected keybind mode.
		bool activation_active = configured_key == 0;
		if (configured_mode == 2)
			activation_active = true;
		else if (configured_key != 0)
			activation_active = keybind::is_active(activation_key);

		if (!settings::rage::autokill::enabled || !activation_active || !game::datamodel.address)
		{
			std::this_thread::sleep_for(std::chrono::milliseconds(5));
			continue;
		}

		// Resolve a live target in priority order:
		// playerlist selection -> aimbot sticky target -> current aimbot target.
		// A dead/knocked target is skipped rather than disabling the feature.
		cache::entity_t target{};
		{
			std::lock_guard<std::mutex> lock(cache::mtx);

			auto find_live_target = [](std::uint64_t address) -> cache::entity_t
			{
				if (address == 0)
					return {};

				for (const auto& entity : cache::cached_players)
				{
					if (entity.instance.address == address &&
						entity.health > 0.f && !entity.knocked)
						return entity;
				}
				return {};
			};

			target = find_live_target(settings::rage::playerlist::selected_address);

			if (target.instance.address == 0)
				target = find_live_target(aimbot::sticky_target.instance.address);

			if (target.instance.address == 0)
				target = find_live_target(aimbot::player.instance.address);
		}

		// No live target right now: keep the feature enabled and wait for one.
		if (target.instance.address == 0)
		{
			std::this_thread::sleep_for(std::chrono::milliseconds(5));
			continue;
		}

		// ── get local root primitive ──────────────────────────────────────────
		auto local_root_it = cache::cached_local_player.parts.find("HumanoidRootPart");
		if (local_root_it == cache::cached_local_player.parts.end()
			|| local_root_it->second.address == 0)
		{
			std::this_thread::sleep_for(std::chrono::milliseconds(5));
			continue;
		}

		uintptr_t local_prim = memory->read<uintptr_t>(
			local_root_it->second.address + Offsets::BasePart::Primitive);
		if (!local_prim)
		{
			std::this_thread::sleep_for(std::chrono::milliseconds(5));
			continue;
		}

		// ── get target head primitive (fall back to UpperTorso) ───────────────
		uintptr_t target_prim = 0;

		auto head_it = target.parts.find("Head");
		if (head_it != target.parts.end() && head_it->second.address != 0)
		{
			target_prim = memory->read<uintptr_t>(
				head_it->second.address + Offsets::BasePart::Primitive);
		}

		if (!target_prim)
		{
			auto torso_it = target.parts.find("UpperTorso");
			if (torso_it != target.parts.end() && torso_it->second.address != 0)
				target_prim = memory->read<uintptr_t>(
					torso_it->second.address + Offsets::BasePart::Primitive);
		}

		if (!target_prim)
		{
			std::this_thread::sleep_for(std::chrono::milliseconds(5));
			continue;
		}

		// ── compute lock-on position ──────────────────────────────────────────
		try
		{
			math::vector3 head_pos = memory->read<math::vector3>(
				target_prim + Offsets::Primitive::Position);

			math::vector3 lock_pos{
				head_pos.x,
				head_pos.y + AUTO_KILL_HEIGHT_OFFSET,
				head_pos.z
			};

			math::matrix3 local_rot = memory->read<math::matrix3>(
				local_prim + Offsets::Primitive::Rotation);

			// Burst write — same technique as orbit to hold position against engine correction.
			for (int i = 0; i < AUTO_KILL_WRITE_ITERS; ++i)
			{
				memory->write<math::vector3>(local_prim + Offsets::Primitive::Position, lock_pos);
				memory->write<math::matrix3>(local_prim + Offsets::Primitive::Rotation, local_rot);
				memory->write<math::vector3>(local_prim + Offsets::Primitive::AssemblyLinearVelocity,
					math::vector3(0.f, 0.f, 0.f));
				memory->write<math::vector3>(local_prim + Offsets::Primitive::AssemblyAngularVelocity,
					math::vector3(0.f, 0.f, 0.f));
			}
		}
		catch (...)
		{
		}

		std::this_thread::sleep_for(std::chrono::microseconds(500));
	}
}

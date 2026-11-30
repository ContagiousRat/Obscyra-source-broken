// lang: C++17, file: voidspam.cpp, target: Windows 11, MSVC
// Randomly moves across the logged floor surface and emulates timed left-click bursts.
#include "voidspam.h"

#include <game/game.h>
#include <cache/cache.h>
#include <memory/memory.h>
#include <Offsets/Offsets.hpp>
#include <sdk/math/math.h>
#include <settings.h>
#include <features/keybind/keybind.h>
#include <features/aimbot/aimbot.h>

#include <windows.h>
#include <chrono>
#include <cmath>
#include <limits>
#include <thread>
#include <random>
#include <mutex>
#include <vector>
#include <unordered_set>

namespace rage
{
namespace voidspam
{
    namespace
    {
        constexpr float kMinimumHorizontalDistanceFromLoggedPosition = 175.f;
        constexpr float kMinimumVerticalDistanceAboveLoggedPosition = 50.f;
        constexpr float kMaximumHorizontalSearchDistance = 5000.f;
        constexpr float kSearchDistanceStep = 5.f;
        constexpr float kSearchAngleStepDegrees = 10.f;
        constexpr size_t kRequiredEmptySpots = 3;
        constexpr auto kIntermissionTeleportInterval = std::chrono::milliseconds(20);
        constexpr size_t kMaxWorkspaceInstances = 60000;
        constexpr int kTeleportWriteIterations = 10000;
        constexpr auto kAttackPhaseDuration = std::chrono::milliseconds(300);
        constexpr auto kPlayerTeleportOnlyDuration = std::chrono::milliseconds(100);
        constexpr auto kClickInterval = std::chrono::milliseconds(50); // 20 clicks per second
        constexpr float kCharacterHalfWidth = 2.f;
        constexpr float kCharacterHalfHeight = 3.f;

        bool get_local_primitive(uintptr_t& primitive)
        {
            cache::entity_t local{};
            {
                std::lock_guard<std::mutex> lock(cache::mtx);
                local = cache::cached_local_player;
            }

            const auto root = local.parts.find("HumanoidRootPart");
            if (root == local.parts.end() || root->second.address == 0)
                return false;

            primitive = memory->read<uintptr_t>(
                root->second.address + Offsets::BasePart::Primitive);
            return primitive != 0;
        }

        bool get_combat_target_head_position(math::vector3& position)
        {
            cache::entity_t target{};
            {
                std::lock_guard<std::mutex> lock(cache::mtx);
                const uint64_t selected = settings::rage::playerlist::selected_address;
                if (selected != 0)
                {
                    for (const auto& entity : cache::cached_players)
                        if (entity.instance.address == selected) { target = entity; break; }
                }
                if (!target.instance.address && aimbot::sticky_target.instance.address)
                {
                    for (const auto& entity : cache::cached_players)
                        if (entity.instance.address == aimbot::sticky_target.instance.address) { target = entity; break; }
                }
                if (!target.instance.address && aimbot::player.instance.address)
                {
                    for (const auto& entity : cache::cached_players)
                        if (entity.instance.address == aimbot::player.instance.address) { target = entity; break; }
                }
            }
            if (!target.instance.address || target.health <= 0.f || target.knocked)
                return false;
            auto part = target.parts.find("Head");
            if (part == target.parts.end() || !part->second.address)
                part = target.parts.find("UpperTorso");
            if (part == target.parts.end() || !part->second.address)
                return false;
            const uintptr_t target_primitive = memory->read<uintptr_t>(
                part->second.address + Offsets::BasePart::Primitive);
            if (!target_primitive)
                return false;
            position = memory->read<math::vector3>(
                target_primitive + Offsets::Primitive::Position);
            return true;
        }

        void write_teleport(uintptr_t primitive, const math::vector3& position,
            const math::matrix3& rotation, int iterations = 1)
        {
            const math::vector3 zero{};
            for (int i = 0; i < iterations; ++i)
            {
                memory->write<math::vector3>(primitive + Offsets::Primitive::Position, position);
                memory->write<math::matrix3>(primitive + Offsets::Primitive::Rotation, rotation);
                memory->write<math::vector3>(primitive + Offsets::Primitive::AssemblyLinearVelocity, zero);
                memory->write<math::vector3>(primitive + Offsets::Primitive::AssemblyAngularVelocity, zero);
            }
        }

        struct obstacle_t
        {
            uintptr_t address = 0;
            math::vector3 position{};
            math::vector3 half_size{};
        };

        void collect_workspace_geometry(std::vector<obstacle_t>& obstacles)
        {
            obstacles.clear();
            if (!game::workspace.address)
                return;

            // Ignore only the local character's own body parts. Every other
            // BasePart is an obstacle, regardless of CanCollide or Transparency.
            std::unordered_set<uintptr_t> local_character_parts;
            {
                cache::entity_t local{};
                std::lock_guard<std::mutex> lock(cache::mtx);
                local = cache::cached_local_player;
                for (const auto& part : local.parts)
                    if (part.second.address)
                        local_character_parts.insert(static_cast<uintptr_t>(part.second.address));
            }

            std::vector<rbx::instance_t> pending;
            pending.emplace_back(game::workspace.address);
            std::unordered_set<uintptr_t> visited;
            visited.reserve(4096);

            size_t examined = 0;
            while (!pending.empty() && examined < kMaxWorkspaceInstances)
            {
                const rbx::instance_t current = pending.back();
                pending.pop_back();
                if (!current.address || !visited.insert(static_cast<uintptr_t>(current.address)).second)
                    continue;
                ++examined;

                const uintptr_t primitive = memory->read<uintptr_t>(
                    current.address + Offsets::BasePart::Primitive);
                if (primitive && primitive != 0xFFFFFFFFFFFFFFFFull &&
                    local_character_parts.find(static_cast<uintptr_t>(current.address)) ==
                        local_character_parts.end())
                {
                    const math::vector3 position = memory->read<math::vector3>(
                        primitive + Offsets::Primitive::Position);
                    const math::vector3 size = memory->read<math::vector3>(
                        primitive + Offsets::Primitive::Size);
                    const bool valid_geometry =
                        std::isfinite(position.x) && std::isfinite(position.y) &&
                        std::isfinite(position.z) && std::isfinite(size.x) &&
                        std::isfinite(size.y) && std::isfinite(size.z) &&
                        size.x > 0.f && size.y > 0.f && size.z > 0.f &&
                        size.x < 1000000.f && size.y < 1000000.f && size.z < 1000000.f;
                    if (valid_geometry)
                        obstacles.push_back({
                            static_cast<uintptr_t>(current.address), position,
                            { size.x * 0.5f, size.y * 0.5f, size.z * 0.5f }
                        });
                }

                try
                {
                    auto children = current.get_children();
                    for (const auto& child : children)
                        if (child.address && pending.size() < kMaxWorkspaceInstances)
                            pending.push_back(child);
                }
                catch (...) {}
            }
        }

        bool point_is_clear(const std::vector<obstacle_t>& obstacles,
            const math::vector3& candidate)
        {
            const float body_min_x = candidate.x - kCharacterHalfWidth;
            const float body_max_x = candidate.x + kCharacterHalfWidth;
            const float body_min_y = candidate.y - kCharacterHalfHeight;
            const float body_max_y = candidate.y + kCharacterHalfHeight;
            const float body_min_z = candidate.z - kCharacterHalfWidth;
            const float body_max_z = candidate.z + kCharacterHalfWidth;

            for (const auto& obstacle : obstacles)
            {
                const float min_x = obstacle.position.x - obstacle.half_size.x;
                const float max_x = obstacle.position.x + obstacle.half_size.x;
                const float min_y = obstacle.position.y - obstacle.half_size.y;
                const float max_y = obstacle.position.y + obstacle.half_size.y;
                const float min_z = obstacle.position.z - obstacle.half_size.z;
                const float max_z = obstacle.position.z + obstacle.half_size.z;
                if (body_max_x > min_x && body_min_x < max_x &&
                    body_max_y > min_y && body_min_y < max_y &&
                    body_max_z > min_z && body_min_z < max_z)
                    return false;
            }
            return true;
        }

        bool find_clear_spaces(const std::vector<obstacle_t>& obstacles,
            const math::vector3& logged_position, std::vector<math::vector3>& results)
        {
            constexpr float kPi = 3.14159265358979323846f;
            constexpr float kMinimumSeparationSquared =
                kMinimumHorizontalDistanceFromLoggedPosition *
                kMinimumHorizontalDistanceFromLoggedPosition;
            const float angle_step = kSearchAngleStepDegrees * kPi / 180.f;
            const float target_y = logged_position.y +
                kMinimumVerticalDistanceAboveLoggedPosition;

            results.clear();
            results.reserve(kRequiredEmptySpots);

            // Find three clear positions at least 175 studs horizontally from
            // the logged position and at least 175 studs apart from one another.
            for (float radius = kMinimumHorizontalDistanceFromLoggedPosition;
                radius <= kMaximumHorizontalSearchDistance; radius += kSearchDistanceStep)
            {
                for (float angle = 0.f; angle < 2.f * kPi; angle += angle_step)
                {
                    const math::vector3 candidate{
                        logged_position.x + std::cos(angle) * radius,
                        target_y,
                        logged_position.z + std::sin(angle) * radius
                    };

                    if (!point_is_clear(obstacles, candidate))
                        continue;

                    bool sufficiently_separated = true;
                    for (const auto& existing : results)
                    {
                        const float dx = candidate.x - existing.x;
                        const float dz = candidate.z - existing.z;
                        if (dx * dx + dz * dz < kMinimumSeparationSquared)
                        {
                            sufficiently_separated = false;
                            break;
                        }
                    }

                    if (sufficiently_separated)
                    {
                        results.push_back(candidate);
                        if (results.size() >= kRequiredEmptySpots)
                            return true;
                    }
                }
            }

            results.clear();
            return false;
        }

        void emulate_left_click()
        {
            INPUT input[2]{};
            input[0].type = INPUT_MOUSE;
            input[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
            input[1].type = INPUT_MOUSE;
            input[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
            SendInput(2, input, sizeof(INPUT));
        }
    }

    void run()
    {
        keybind::keybind_t activation{};
        bool active = false;
        bool saved_position_valid = false;
        uintptr_t saved_primitive = 0;
        math::vector3 original_position{};
        math::matrix3 original_rotation{};
        math::matrix3 active_rotation{};
        std::vector<obstacle_t> workspace_obstacles;
        std::vector<math::vector3> empty_positions;
        size_t current_empty_position = 0;
        bool empty_positions_valid = false;
        std::mt19937 random_engine{ std::random_device{}() };
        auto next_intermission_teleport = std::chrono::steady_clock::now();

        auto phase_start = std::chrono::steady_clock::now();
        auto next_click = phase_start; 
        bool attack_phase = false;

        for (;;)
        {
            activation.key = settings::rage::voidspam::keybind;
            const int mode = settings::rage::voidspam::activation_mode;
            activation.mode = static_cast<keybind::activation_mode>(
                mode >= 0 && mode <= 2 ? mode : 0);

            bool should_run = false;
            if (settings::rage::voidspam::enabled && game::datamodel.address)
                should_run = keybind::is_active(activation);
            else
            {
                activation.state = false;
                activation.was_pressed = false;
            }

            if (should_run && !active)
            {
                try
                {
                    uintptr_t primitive = 0;
                    if (get_local_primitive(primitive))
                    {
                        saved_primitive = primitive;
                        original_position = memory->read<math::vector3>(
                            saved_primitive + Offsets::Primitive::Position);
                        original_rotation = memory->read<math::matrix3>(
                            saved_primitive + Offsets::Primitive::Rotation);
                        active_rotation = original_rotation;
                        saved_position_valid = true;
                        // Mark active immediately after capturing the original position.
                        // If no clear locations can be found, remain at the captured position
                        // rather than falling back to the old high-altitude teleport.
                        active = true;
                        attack_phase = false;
                        collect_workspace_geometry(workspace_obstacles);
                        empty_positions_valid = find_clear_spaces(
                            workspace_obstacles, original_position, empty_positions);
                        current_empty_position = 0;

                        // Start at one of the three clear locations.
                        if (empty_positions_valid)
                        {
                            write_teleport(saved_primitive, empty_positions[current_empty_position],
                                active_rotation, kTeleportWriteIterations);
                            next_intermission_teleport = std::chrono::steady_clock::now() +
                                kIntermissionTeleportInterval;
                        }

                        phase_start = std::chrono::steady_clock::now();
                        next_click = phase_start + kPlayerTeleportOnlyDuration;
                    }
                }
                catch (...)
                {
                    // Keep a captured position so the release path can still restore it.
                    if (!saved_position_valid)
                    {
                        saved_primitive = 0;
                        active = false;
                    }
                }
            }
            else if (!should_run && active)
            {
                bool restored = false;
                try
                {
                    uintptr_t current_primitive = 0;
                    if (get_local_primitive(current_primitive))
                    {
                        write_teleport(current_primitive, original_position,
                            original_rotation, kTeleportWriteIterations);
                        restored = true;
                    }
                    if (saved_primitive && saved_primitive != current_primitive)
                    {
                        write_teleport(saved_primitive, original_position,
                            original_rotation, kTeleportWriteIterations);
                        restored = true;
                    }
                }
                catch (...)
                {
                    // Keep the saved state and retry on the next pass.
                }
                if (restored)
                {
                    active = false;
                    saved_position_valid = false;
                    saved_primitive = 0;
                    workspace_obstacles.clear();
                    empty_positions.clear();
                    empty_positions_valid = false;
                    attack_phase = false;
                }
                else
                {
                    std::this_thread::sleep_for(std::chrono::milliseconds(2));
                    continue;
                }
            }

            if (!active)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
                continue;
            }

            try
            {
                const auto now = std::chrono::steady_clock::now();

                int interval_ms = settings::rage::voidspam::interval_ms;
                if (interval_ms < 100) interval_ms = 100;
                if (interval_ms > 5000) interval_ms = 5000;

                auto elapsed = now - phase_start;

                // Ground phase lasts for the configured Time between attacks.
                // Then the 300ms player-attack phase begins.
                if (!attack_phase &&
                    elapsed >= std::chrono::milliseconds(interval_ms))
                {
                    attack_phase = true;
                    phase_start = now;
                    next_click = phase_start + kPlayerTeleportOnlyDuration;
                    elapsed = std::chrono::steady_clock::duration::zero();
                }
                else if (attack_phase && elapsed >= kAttackPhaseDuration)
                {
                    attack_phase = false;
                    phase_start = now;
                    elapsed = std::chrono::steady_clock::duration::zero();
                }

                if (!attack_phase)
                {
                    // Randomly rotate among the three clear locations every 20ms.
                    if (empty_positions_valid && now >= next_intermission_teleport)
                    {
                        std::uniform_int_distribution<size_t> choose_position(
                            0, empty_positions.size() - 1);
                        size_t next_position = current_empty_position;
                        if (empty_positions.size() > 1)
                        {
                            while (next_position == current_empty_position)
                                next_position = choose_position(random_engine);
                        }
                        current_empty_position = next_position;
                        write_teleport(saved_primitive,
                            empty_positions[current_empty_position], active_rotation);
                        next_intermission_teleport = now + kIntermissionTeleportInterval;
                    }
                }
                else
                {
                    // For all 300ms of the attack phase, stay 5 studs above the target.
                    math::vector3 target_position{};
                    if (get_combat_target_head_position(target_position))
                    {
                        target_position.y += settings::rage::voidspam::target_height;
                        write_teleport(saved_primitive, target_position, active_rotation);
                    }

                    // During only the final 200ms, also emulate left clicks at 20 CPS.
                    if (elapsed >= kPlayerTeleportOnlyDuration && now >= next_click)
                    {
                        emulate_left_click();
                        next_click += kClickInterval;
                    }
                }
            }
            catch (...)
            {
                // Keep the worker alive if a transient Roblox read/write fails.
            }

            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
}
}

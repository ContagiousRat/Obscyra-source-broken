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
#include <random>
#include <thread>
#include <mutex>
#include <vector>
#include <unordered_set>

namespace rage
{
namespace voidspam
{
    namespace
    {
        constexpr float kMinimumFloorSpan = 4.f;
        constexpr float kMaximumFloorThickness = 30.f;
        constexpr float kFloorEdgeMargin = 2.f;
        constexpr float kTeleportHeightAboveFloor = 5.f;
        constexpr float kMaximumFloorDistanceFromLoggedPosition = 175.f;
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

        struct floor_surface_t
        {
            uintptr_t address = 0;
            math::vector3 position{};
            math::vector3 half_size{};
            float top_y = 0.f;
        };

        struct obstacle_t
        {
            uintptr_t address = 0;
            math::vector3 position{};
            math::vector3 half_size{};
        };

        void collect_workspace_geometry(std::vector<floor_surface_t>& floors,
            std::vector<obstacle_t>& obstacles)
        {
            floors.clear();
            obstacles.clear();
            if (!game::workspace.address)
                return;

            // The local character's own body parts overlap the starting position.
            // They must not be treated as obstacles, or the initial floor-clearance
            // check can invalidate the floor before the ground phase ever runs.
            std::unordered_set<uintptr_t> local_character_parts;
            {
                cache::entity_t local{};
                std::lock_guard<std::mutex> lock(cache::mtx);
                local = cache::cached_local_player;
                for (const auto& part : local.parts)
                {
                    if (part.second.address)
                        local_character_parts.insert(
                            static_cast<uintptr_t>(part.second.address));
                }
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

                if (!current.address || !visited.insert(
                    static_cast<uintptr_t>(current.address)).second)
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
                    const uint8_t flags = memory->read<uint8_t>(
                        primitive + Offsets::Primitive::Flags);
                    const float transparency = memory->read<float>(
                        current.address + Offsets::BasePart::Transparency);

                    const bool collidable =
                        (flags & Offsets::PrimitiveFlags::CanCollide) != 0;
                    const bool visible = std::isfinite(transparency) &&
                        transparency < 1.f;
                    const bool valid_geometry =
                        std::isfinite(position.x) && std::isfinite(position.y) &&
                        std::isfinite(position.z) && std::isfinite(size.x) &&
                        std::isfinite(size.y) && std::isfinite(size.z) &&
                        size.x > 0.f && size.y > 0.f && size.z > 0.f &&
                        size.x < 1000000.f && size.y < 1000000.f &&
                        size.z < 1000000.f;

                    if (collidable && visible && valid_geometry)
                    {
                        const math::vector3 half{
                            size.x * 0.5f, size.y * 0.5f, size.z * 0.5f
                        };
                        obstacles.push_back({
                            static_cast<uintptr_t>(current.address), position, half
                        });

                        if (size.x >= kMinimumFloorSpan &&
                            size.z >= kMinimumFloorSpan &&
                            size.y <= kMaximumFloorThickness)
                        {
                            floors.push_back({
                                static_cast<uintptr_t>(current.address),
                                position, half, position.y + half.y
                            });
                        }
                    }
                }

                try
                {
                    auto children = current.get_children();
                    for (const auto& child : children)
                        if (child.address && pending.size() < kMaxWorkspaceInstances)
                            pending.push_back(child);
                }
                catch (...)
                {
                    // Skip an unreadable branch but continue scanning the rest.
                }
            }
        }

        bool find_logged_floor(const std::vector<floor_surface_t>& floors,
            const math::vector3& logged_position, floor_surface_t& result)
        {
            bool found = false;
            float highest_floor_y = -std::numeric_limits<float>::infinity();

            for (const auto& floor : floors)
            {
                const float dx = std::fabs(logged_position.x - floor.position.x);
                const float dz = std::fabs(logged_position.z - floor.position.z);
                const float drop = logged_position.y - floor.top_y;

                // Only accept the surface directly beneath the logged position.
                // A surface above the logged position is never selected.
                if (dx > floor.half_size.x - kFloorEdgeMargin ||
                    dz > floor.half_size.z - kFloorEdgeMargin ||
                    drop < 0.f || drop > kMaximumFloorDistanceFromLoggedPosition)
                    continue;

                if (!found || floor.top_y > highest_floor_y)
                {
                    result = floor;
                    highest_floor_y = floor.top_y;
                    found = true;
                }
            }

            return found;
        }

        bool point_is_clear(const floor_surface_t& floor,
            const std::vector<obstacle_t>& obstacles,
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
                if (obstacle.address == floor.address)
                    continue;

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

        bool random_point_on_floor(const floor_surface_t& floor,
            const std::vector<obstacle_t>& obstacles,
            const math::vector3& logged_position, std::mt19937& rng,
            math::vector3& result)
        {
            const float usable_x = floor.half_size.x - kFloorEdgeMargin;
            const float usable_z = floor.half_size.z - kFloorEdgeMargin;
            if (usable_x <= 0.f || usable_z <= 0.f)
                return false;

            // Restrict the random sampling area to the part of the floor that
            // is actually within 175 studs of the logged position. Sampling the
            // entire map-sized floor first made almost every point get rejected
            // on large maps, so Voidspam could appear to stop moving.
            const float max_distance_sq =
                kMaximumFloorDistanceFromLoggedPosition *
                kMaximumFloorDistanceFromLoggedPosition;
            const float fixed_y = floor.top_y + kTeleportHeightAboveFloor;
            const float dy = fixed_y - logged_position.y;
            const float remaining_radius_sq = max_distance_sq - dy * dy;
            if (remaining_radius_sq <= 0.f)
                return false;

            const float horizontal_radius = std::sqrt(remaining_radius_sq);
            const float floor_min_x = floor.position.x - usable_x;
            const float floor_max_x = floor.position.x + usable_x;
            const float floor_min_z = floor.position.z - usable_z;
            const float floor_max_z = floor.position.z + usable_z;

            const float min_x = (std::max)(floor_min_x, logged_position.x - horizontal_radius);
            const float max_x = (std::min)(floor_max_x, logged_position.x + horizontal_radius);
            const float min_z = (std::max)(floor_min_z, logged_position.z - horizontal_radius);
            const float max_z = (std::min)(floor_max_z, logged_position.z + horizontal_radius);
            if (min_x >= max_x || min_z >= max_z)
                return false;

            std::uniform_real_distribution<float> random_x(min_x, max_x);
            std::uniform_real_distribution<float> random_z(min_z, max_z);

            for (int attempt = 0; attempt < 512; ++attempt)
            {
                const math::vector3 candidate{
                    random_x(rng),
                    fixed_y,
                    random_z(rng)
                };

                const float dx = candidate.x - logged_position.x;
                const float dz = candidate.z - logged_position.z;
                if (dx * dx + dz * dz > remaining_radius_sq)
                    continue;

                if (!point_is_clear(floor, obstacles, candidate))
                    continue;

                result = candidate;
                return true;
            }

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
        std::vector<floor_surface_t> workspace_floors;
        std::vector<obstacle_t> workspace_obstacles;
        floor_surface_t logged_floor{};
        bool logged_floor_valid = false;

        auto phase_start = std::chrono::steady_clock::now();
        auto next_click = phase_start; 
        bool attack_phase = false;

        std::random_device rd;
        std::mt19937 rng(rd());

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
                        collect_workspace_geometry(workspace_floors, workspace_obstacles);
                        logged_floor_valid = find_logged_floor(
                            workspace_floors, original_position, logged_floor);

                        // If activation begins while airborne, first place the local
                        // player over the nearest floor directly below the logged X/Z.
                        // The ground-phase timer starts only after this placement.
                        if (logged_floor_valid)
                        {
                            const math::vector3 floor_start{
                                original_position.x,
                                logged_floor.top_y + kTeleportHeightAboveFloor,
                                original_position.z
                            };
                            const float dx = floor_start.x - original_position.x;
                            const float dy = floor_start.y - original_position.y;
                            const float dz = floor_start.z - original_position.z;
                            const float max_distance_sq =
                                kMaximumFloorDistanceFromLoggedPosition *
                                kMaximumFloorDistanceFromLoggedPosition;

                            if (dx * dx + dy * dy + dz * dz <= max_distance_sq &&
                                point_is_clear(logged_floor, workspace_obstacles, floor_start))
                            {
                                write_teleport(saved_primitive, floor_start,
                                    active_rotation, kTeleportWriteIterations);
                            }
                            else
                            {
                                logged_floor_valid = false;
                            }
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
                    workspace_floors.clear();
                    workspace_obstacles.clear();
                    logged_floor_valid = false;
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
                    // Randomly move around the one floor directly beneath the logged position.
                    math::vector3 random_position{};
                    if (logged_floor_valid &&
                        random_point_on_floor(logged_floor, workspace_obstacles,
                            original_position, rng, random_position))
                        write_teleport(saved_primitive, random_position, active_rotation);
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

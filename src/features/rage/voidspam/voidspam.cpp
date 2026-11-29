// lang: C++17, file: voidspam.cpp, target: Windows 11, MSVC
// Finds the nearest clear area, then randomizes within that area while attacking the current target.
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
        constexpr float kPartClearance = 24.f;
        constexpr float kNearestSearchStep = 25.f;
        constexpr float kNearestSearchLimit = 5000.f;
        // Expand random movement to the full clear-area search range. Every
        // destination is still checked against the cached workspace bounds.
        constexpr float kLocalRandomRadius = kNearestSearchLimit;
        constexpr size_t kMaxWorkspaceInstances = 60000;
        constexpr int kTeleportWriteIterations = 10000;
        constexpr auto kTargetTeleportDuration = std::chrono::milliseconds(100);
        constexpr auto kClickDuration = std::chrono::milliseconds(200);
        constexpr auto kClickInterval = std::chrono::milliseconds(50); // 20 clicks per second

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

        struct part_bounds_t
        {
            math::vector3 position{};
            math::vector3 half_size{};
        };

        bool point_is_clear_of_parts(const math::vector3& point,
            const std::vector<part_bounds_t>& parts)
        {
            const float clearance_sq = kPartClearance * kPartClearance;
            for (const auto& part : parts)
            {
                // Distance from the candidate point to the part's axis-aligned
                // bounds. CanCollide is deliberately not read: every BasePart
                // is treated as an obstacle, including invisible/non-collidable parts.
                const float dx = (std::max)(0.f,
                    std::fabs(point.x - part.position.x) - part.half_size.x);
                const float dy = (std::max)(0.f,
                    std::fabs(point.y - part.position.y) - part.half_size.y);
                const float dz = (std::max)(0.f,
                    std::fabs(point.z - part.position.z) - part.half_size.z);
                if (dx * dx + dy * dy + dz * dz <= clearance_sq)
                    return false;
            }
            return true;
        }

        void collect_workspace_parts(std::vector<part_bounds_t>& parts)
        {
            parts.clear();
            if (!game::workspace.address)
                return;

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

                // BaseParts expose a Primitive pointer at this offset. This
                // intentionally does not inspect CanCollide/CanQuery/CanTouch.
                const uintptr_t primitive = memory->read<uintptr_t>(
                    current.address + Offsets::BasePart::Primitive);

                if (primitive && primitive != 0xFFFFFFFFFFFFFFFFull)
                {
                    const math::vector3 position = memory->read<math::vector3>(
                        primitive + Offsets::Primitive::Position);
                    const math::vector3 size = memory->read<math::vector3>(
                        primitive + Offsets::Primitive::Size);

                    if (std::isfinite(position.x) && std::isfinite(position.y) &&
                        std::isfinite(position.z) && std::isfinite(size.x) &&
                        std::isfinite(size.y) && std::isfinite(size.z) &&
                        size.x >= 0.f && size.y >= 0.f && size.z >= 0.f &&
                        size.x < 1000000.f && size.y < 1000000.f &&
                        size.z < 1000000.f)
                    {
                        parts.push_back({
                            position,
                            { size.x * 0.5f, size.y * 0.5f, size.z * 0.5f }
                        });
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

        bool find_nearest_clear_spot(const math::vector3& origin,
            const std::vector<part_bounds_t>& parts, math::vector3& result)
        {
            if (point_is_clear_of_parts(origin, parts))
            {
                result = origin;
                return true;
            }

            // Search outward in concentric rings. The first clear candidate
            // is the nearest found at this sampling resolution.
            constexpr int kDirections = 32;
            for (float radius = kNearestSearchStep;
                radius <= kNearestSearchLimit;
                radius += kNearestSearchStep)
            {
                for (int direction = 0; direction < kDirections; ++direction)
                {
                    const float angle = 6.28318530718f *
                        static_cast<float>(direction) / static_cast<float>(kDirections);
                    const math::vector3 candidate{
                        origin.x + std::cos(angle) * radius,
                        origin.y,
                        origin.z + std::sin(angle) * radius
                    };

                    if (point_is_clear_of_parts(candidate, parts))
                    {
                        result = candidate;
                        return true;
                    }
                }
            }

            return false;
        }

        bool random_point_in_clear_area(const math::vector3& center,
            const std::vector<part_bounds_t>& parts, std::mt19937& rng,
            math::vector3& result)
        {
            std::uniform_real_distribution<float> angle(0.f, 6.28318530718f);
            std::uniform_real_distribution<float> radius(0.f, 1.f);

            for (int attempt = 0; attempt < 64; ++attempt)
            {
                const float theta = angle(rng);
                const float distance = kLocalRandomRadius * std::sqrt(radius(rng));
                const math::vector3 candidate{
                    center.x + std::cos(theta) * distance,
                    center.y,
                    center.z + std::sin(theta) * distance
                };

                if (point_is_clear_of_parts(candidate, parts))
                {
                    result = candidate;
                    return true;
                }
            }

            // If the surrounding area is too constrained, remain at the
            // validated center rather than choosing an unchecked position.
            result = center;
            return point_is_clear_of_parts(center, parts);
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
        std::vector<part_bounds_t> workspace_parts;
        math::vector3 safe_spot{};
        bool safe_spot_valid = false;
        // Hold the camera at its activation position while Voidspam is active.
        bool camera_frozen = false;
        math::vector3 frozen_camera_position{};

        auto cycle_start = std::chrono::steady_clock::now();
        auto burst_start = cycle_start;
        auto next_click = cycle_start;
        bool in_burst = false;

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
                    // Freeze the camera before doing any Voidspam teleport/scanning work.
                    camera_frozen = false;
                    if (game::camera)
                    {
                        frozen_camera_position = memory->read<math::vector3>(
                            game::camera + Offsets::Camera::Position);
                        camera_frozen = true;
                        memory->write<math::vector3>(
                            game::camera + Offsets::Camera::Position, frozen_camera_position);
                    }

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
                        cycle_start = std::chrono::steady_clock::now();
                        in_burst = false;
                        collect_workspace_parts(workspace_parts);
                        safe_spot_valid = find_nearest_clear_spot(
                            original_position, workspace_parts, safe_spot);
                        if (safe_spot_valid)
                        {
                            math::vector3 initial_random{};
                            if (random_point_in_clear_area(safe_spot,
                                workspace_parts, rng, initial_random))
                                write_teleport(saved_primitive, initial_random,
                                    active_rotation, kTeleportWriteIterations);
                        }
                    }
                    else
                    {
                        camera_frozen = false;
                    }
                }
                catch (...)
                {
                    // Keep a captured position so the release path can still restore it.
                    if (!saved_position_valid)
                    {
                        saved_primitive = 0;
                        active = false;
                        camera_frozen = false;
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
                    workspace_parts.clear();
                    safe_spot_valid = false;
                    in_burst = false;
                    camera_frozen = false;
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

                if (!in_burst &&
                    now - cycle_start >= std::chrono::milliseconds(interval_ms))
                {
                    in_burst = true;
                    burst_start = now;
                    next_click = burst_start + kTargetTeleportDuration;
                }

                if (in_burst)
                {
                    const auto elapsed = now - burst_start;
                    if (elapsed < kTargetTeleportDuration + kClickDuration)
                    {
                        math::vector3 target_position{};
                        if (get_combat_target_head_position(target_position))
                        {
                            const float target_distance = (std::max)(0.f,
                                (std::min)(10.f, settings::rage::voidspam::target_height));
                            const math::vector3 above_target{
                                target_position.x, target_position.y + target_distance, target_position.z
                            };
                            write_teleport(saved_primitive, above_target,
                                active_rotation, kTeleportWriteIterations);

                            if (elapsed >= kTargetTeleportDuration && now >= next_click)
                            {
                                emulate_left_click();
                                next_click += kClickInterval;
                            }
                        }
                        else
                        {
                            if (safe_spot_valid)
                            {
                                math::vector3 random_position{};
                                if (random_point_in_clear_area(safe_spot,
                                    workspace_parts, rng, random_position))
                                    write_teleport(saved_primitive, random_position,
                                        active_rotation);
                            }
                        }
                    }
                    else
                    {
                        in_burst = false;
                        cycle_start = now;
                        if (safe_spot_valid)
                        {
                            math::vector3 random_position{};
                            if (random_point_in_clear_area(safe_spot,
                                workspace_parts, rng, random_position))
                                write_teleport(saved_primitive, random_position,
                                    active_rotation, kTeleportWriteIterations);
                        }
                    }
                }
                else
                {
                    if (safe_spot_valid)
                    {
                        math::vector3 random_position{};
                        if (random_point_in_clear_area(safe_spot,
                            workspace_parts, rng, random_position))
                            write_teleport(saved_primitive, random_position,
                                active_rotation);
                    }
                }
            }
            catch (...)
            {
                // Keep the worker alive if a transient Roblox read/write fails.
            }

            // Re-apply the saved camera position each worker tick so Roblox camera
            // updates cannot follow the character while Voidspam teleports it.
            if (active && camera_frozen && game::camera)
            {
                try
                {
                    memory->write<math::vector3>(
                        game::camera + Offsets::Camera::Position, frozen_camera_position);
                }
                catch (...)
                {
                    // Retry on the next tick.
                }
            }

            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
}
}

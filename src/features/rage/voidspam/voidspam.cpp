// lang: C++17, file: voidspam.cpp, target: Windows 11, MSVC
// Randomly selects visible, collidable floor surfaces across the map while retaining target attacks.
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
        constexpr float kMinimumFloorSpan = 4.f;
        constexpr float kMaximumFloorThickness = 30.f;
        constexpr float kFloorEdgeMargin = 2.f;
        constexpr float kTeleportHeightAboveFloor = 20.f;
        constexpr float kMaximumFloorDistanceFromLoggedPosition = 175.f;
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

        struct floor_surface_t
        {
            math::vector3 position{};
            math::vector3 half_size{};
            float top_y = 0.f;
        };

        void collect_workspace_floors(std::vector<floor_surface_t>& floors)
        {
            floors.clear();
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

                const uintptr_t primitive = memory->read<uintptr_t>(
                    current.address + Offsets::BasePart::Primitive);

                if (primitive && primitive != 0xFFFFFFFFFFFFFFFFull)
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
                    const bool floor_sized =
                        size.x >= kMinimumFloorSpan &&
                        size.z >= kMinimumFloorSpan &&
                        size.y > 0.f &&
                        size.y <= kMaximumFloorThickness;

                    if (collidable && visible && floor_sized &&
                        std::isfinite(position.x) && std::isfinite(position.y) &&
                        std::isfinite(position.z) && std::isfinite(size.x) &&
                        std::isfinite(size.y) && std::isfinite(size.z) &&
                        size.x < 1000000.f && size.y < 1000000.f &&
                        size.z < 1000000.f)
                    {
                        floors.push_back({
                            position,
                            { size.x * 0.5f, size.y * 0.5f, size.z * 0.5f },
                            position.y + size.y * 0.5f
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

        bool random_point_on_floor(const std::vector<floor_surface_t>& floors,
            const math::vector3& logged_position, std::mt19937& rng,
            math::vector3& result)
        {
            if (floors.empty())
                return false;

            std::uniform_int_distribution<size_t> choose_floor(0, floors.size() - 1);
            for (int attempt = 0; attempt < 96; ++attempt)
            {
                const auto& floor = floors[choose_floor(rng)];
                const float usable_x = floor.half_size.x - kFloorEdgeMargin;
                const float usable_z = floor.half_size.z - kFloorEdgeMargin;
                if (usable_x <= 0.f || usable_z <= 0.f)
                    continue;

                std::uniform_real_distribution<float> x_offset(-usable_x, usable_x);
                std::uniform_real_distribution<float> z_offset(-usable_z, usable_z);
                const math::vector3 candidate{
                    floor.position.x + x_offset(rng),
                    floor.top_y + kTeleportHeightAboveFloor,
                    floor.position.z + z_offset(rng)
                };

                const float dx = candidate.x - logged_position.x;
                const float dy = candidate.y - logged_position.y;
                const float dz = candidate.z - logged_position.z;
                const float max_distance_sq =
                    kMaximumFloorDistanceFromLoggedPosition *
                    kMaximumFloorDistanceFromLoggedPosition;
                if (dx * dx + dy * dy + dz * dz > max_distance_sq)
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
                        collect_workspace_floors(workspace_floors);
                        math::vector3 initial_random{};
                        if (random_point_on_floor(workspace_floors, original_position, rng, initial_random))
                            write_teleport(saved_primitive, initial_random,
                                active_rotation, kTeleportWriteIterations);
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
                    in_burst = false;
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
                        math::vector3 random_position{};
                        if (random_point_on_floor(workspace_floors, original_position, rng, random_position))
                            write_teleport(saved_primitive, random_position, active_rotation);

                        // Keep the existing click cadence during attack bursts,
                        // but never teleport away from the floor-height rule.
                        math::vector3 target_position{};
                        if (get_combat_target_head_position(target_position) &&
                            elapsed >= kTargetTeleportDuration && now >= next_click)
                        {
                            emulate_left_click();
                            next_click += kClickInterval;
                        }
                    }
                    else
                    {
                        in_burst = false;
                        cycle_start = now;
                        math::vector3 random_position{};
                        if (random_point_on_floor(workspace_floors, original_position, rng, random_position))
                            write_teleport(saved_primitive, random_position,
                                active_rotation, kTeleportWriteIterations);
                    }
                }
                else
                {
                    math::vector3 random_position{};
                    if (random_point_on_floor(workspace_floors, original_position, rng, random_position))
                        write_teleport(saved_primitive, random_position, active_rotation);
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

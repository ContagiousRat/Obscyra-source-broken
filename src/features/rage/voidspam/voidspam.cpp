// lang: C++17, file: voidspam.cpp, target: Windows 11, MSVC
// Randomly moves across the logged floor surface and emulates timed left-click bursts.
#include "voidspam.h"

#include <game/game.h>
#include <cache/cache.h>
#include <memory/memory.h>
#include <sdk/sdk.h>
#include <Offsets/Offsets.hpp>
#include <sdk/math/math.h>
#include <settings.h>
#include <features/keybind/keybind.h>
#include <features/aimbot/aimbot.h>

#include <windows.h>
#include <chrono>
#include <thread>
#include <mutex>
#include <vector>
#include <unordered_set>
#include <utility>
#include <limits>
#include <cmath>
#include <algorithm>

namespace rage
{
namespace voidspam
{
    namespace
    {
        constexpr auto kAttackPhaseDuration = std::chrono::milliseconds(300);
        constexpr auto kPlayerTeleportOnlyDuration = std::chrono::milliseconds(100);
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
            const math::matrix3& rotation)
        {
            const math::vector3 zero{};
            memory->write<math::vector3>(primitive + Offsets::Primitive::Position, position);
            memory->write<math::matrix3>(primitive + Offsets::Primitive::Rotation, rotation);
            memory->write<math::vector3>(primitive + Offsets::Primitive::AssemblyLinearVelocity, zero);
            memory->write<math::vector3>(primitive + Offsets::Primitive::AssemblyAngularVelocity, zero);
        }

        struct saved_collision_flag_t
        {
            uintptr_t primitive = 0;
            uint8_t flags = 0;
        };

        bool find_ground_surface(const math::vector3& origin, math::vector3& stand_position)
        {
            if (!game::workspace.address)
                return false;

            std::unordered_set<uintptr_t> local_part_addresses;
            {
                std::lock_guard<std::mutex> lock(cache::mtx);
                for (const auto& entry : cache::cached_local_player.parts)
                    if (entry.second.address)
                        local_part_addresses.insert(static_cast<uintptr_t>(entry.second.address));
            }

            std::vector<rbx::instance_t> pending;
            try { pending = game::workspace.get_children(); }
            catch (...) { return false; }

            constexpr size_t kMaximumInstancesToScan = 60000;
            constexpr float kMaximumGroundSearchDepth = 1000.f;
            constexpr float kRootHalfHeight = 3.f;
            size_t scanned = 0;
            float nearest_drop = (std::numeric_limits<float>::max)();
            bool found = false;

            while (!pending.empty() && scanned < kMaximumInstancesToScan)
            {
                rbx::instance_t instance = pending.back();
                pending.pop_back();
                if (!instance.address)
                    continue;

                ++scanned;
                try
                {
                    const std::string class_name = instance.get_class_name();
                    if (class_name.find("Part") != std::string::npos &&
                        local_part_addresses.find(static_cast<uintptr_t>(instance.address)) == local_part_addresses.end())
                    {
                        const uintptr_t primitive = memory->read<uintptr_t>(
                            instance.address + Offsets::BasePart::Primitive);
                        if (primitive)
                        {
                            const math::vector3 size = memory->read<math::vector3>(
                                primitive + Offsets::Primitive::Size);
                            const float transparency = memory->read<float>(
                                instance.address + Offsets::BasePart::Transparency);
                            const uint8_t flags = memory->read<uint8_t>(
                                primitive + Offsets::Primitive::Flags);

                            // Ground must be visible, collidable, broad enough to stand on,
                            // and at least 4.5 studs thick vertically (reject thin roofs).
                            if (size.x >= 6.f && size.y >= 4.5f && size.z >= 3.f &&
                                transparency < 1.f &&
                                (flags & Offsets::PrimitiveFlags::CanCollide) != 0)
                            {
                                const math::vector3 position = memory->read<math::vector3>(
                                    primitive + Offsets::Primitive::Position);
                                const float half_x = size.x * 0.5f;
                                const float half_z = size.z * 0.5f;
                                const float top_y = position.y + size.y * 0.5f;
                                const float drop = origin.y - top_y;

                                // Only accept a surface directly underneath the player's
                                // current X/Z location, not a distant platform.
                                const bool covers_player =
                                    std::fabs(origin.x - position.x) <= half_x &&
                                    std::fabs(origin.z - position.z) <= half_z;
                                if (covers_player && drop >= -2.f &&
                                    drop <= kMaximumGroundSearchDepth &&
                                    drop < nearest_drop)
                                {
                                    nearest_drop = drop;
                                    stand_position = { origin.x, top_y + kRootHalfHeight, origin.z };
                                    found = true;
                                }
                            }
                        }
                    }

                    if (scanned < kMaximumInstancesToScan)
                    {
                        auto children = instance.get_children();
                        for (auto& child : children)
                            if (child.address && scanned + pending.size() < kMaximumInstancesToScan)
                                pending.push_back(child);
                    }
                }
                catch (...) { continue; }
            }

            return found;
        }

        bool get_local_upper_torso_primitive(uintptr_t& primitive)
        {
            cache::entity_t local{};
            {
                std::lock_guard<std::mutex> lock(cache::mtx);
                local = cache::cached_local_player;
            }

            const auto torso = local.parts.find("UpperTorso");
            if (torso == local.parts.end() || !torso->second.address)
                return false;

            primitive = memory->read<uintptr_t>(
                torso->second.address + Offsets::BasePart::Primitive);
            return primitive != 0;
        }

        void apply_r15_torso_pose(uintptr_t root_primitive, uintptr_t torso_primitive,
            const math::vector3& saved_position, const math::matrix3& saved_rotation)
        {
            if (!root_primitive || !torso_primitive)
                return;

            // Approximate a folded R15 torso by turning UpperTorso upside down
            // and lowering it into the leg area. This uses the part primitive
            // because this build's offsets do not expose Motor6D.Transform.
            const math::vector3 root_position = memory->read<math::vector3>(
                root_primitive + Offsets::Primitive::Position);
            math::matrix3 flipped = saved_rotation;
            for (int row = 0; row < 3; ++row)
            {
                flipped.m[row][1] = -flipped.m[row][1];
                flipped.m[row][2] = -flipped.m[row][2];
            }

            const math::vector3 folded_position(
                root_position.x,
                root_position.y - 1.25f,
                root_position.z);

            memory->write<math::vector3>(
                torso_primitive + Offsets::Primitive::Position, folded_position);
            memory->write<math::matrix3>(
                torso_primitive + Offsets::Primitive::Rotation, flipped);
        }

        bool get_local_humanoid(uintptr_t& humanoid)
        {
            {
                std::lock_guard<std::mutex> lock(cache::mtx);
                humanoid = static_cast<uintptr_t>(cache::cached_local_player.humanoid.address);
            }
            if (!humanoid && game::local_character.address)
            {
                try { humanoid = game::local_character.find_first_child("Humanoid").address; }
                catch (...) {}
            }
            return humanoid != 0;
        }

        bool is_local_character_grounded()
        {
            uintptr_t humanoid = 0;
            if (!get_local_humanoid(humanoid))
                return false;
            try
            {
                return memory->read<int>(humanoid + Offsets::Humanoid::FloorMaterial) != 0;
            }
            catch (...) { return false; }
        }

        void set_builtin_noclip(bool enabled,
            std::vector<saved_collision_flag_t>& saved_flags)
        {
            cache::entity_t local{};
            {
                std::lock_guard<std::mutex> lock(cache::mtx);
                local = cache::cached_local_player;
            }

            for (const auto& part_pair : local.parts)
            {
                if (!part_pair.second.address)
                    continue;
                try
                {
                    const uintptr_t primitive = memory->read<uintptr_t>(
                        part_pair.second.address + Offsets::BasePart::Primitive);
                    if (!primitive)
                        continue;

                    uint8_t flags = memory->read<uint8_t>(
                        primitive + Offsets::Primitive::Flags);
                    if (enabled)
                    {
                        const auto found = std::find_if(saved_flags.begin(), saved_flags.end(),
                            [primitive](const saved_collision_flag_t& item) {
                                return item.primitive == primitive;
                            });
                        if (found == saved_flags.end())
                            saved_flags.push_back({ primitive, flags });
                        flags &= ~static_cast<uint8_t>(Offsets::PrimitiveFlags::CanCollide);
                        memory->write<uint8_t>(primitive + Offsets::Primitive::Flags, flags);
                    }
                }
                catch (...) {}
            }
        }

        void restore_builtin_noclip(std::vector<saved_collision_flag_t>& saved_flags)
        {
            for (const auto& saved : saved_flags)
            {
                try
                {
                    if (saved.primitive)
                        memory->write<uint8_t>(
                            saved.primitive + Offsets::Primitive::Flags, saved.flags);
                }
                catch (...) {}
            }
            saved_flags.clear();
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

        uintptr_t get_current_camera()
        {
            if (!game::datamodel.address) return 0;
            const uintptr_t workspace = memory->read<uintptr_t>(
                game::datamodel.address + Offsets::DataModel::Workspace);
            if (!workspace) return 0;
            return memory->read<uintptr_t>(
                workspace + Offsets::Workspace::CurrentCamera);
        }

        uintptr_t get_phantom_forces_camera_primitive(uintptr_t camera)
        {
            if (!camera) return 0;
            try
            {
                rbx::instance_t camera_instance(camera);
                const auto camera_part = camera_instance.find_first_child("Part");
                if (!camera_part.address) return 0;
                return memory->read<uintptr_t>(
                    camera_part.address + Offsets::BasePart::Primitive);
            }
            catch (...) { return 0; }
        }

        math::matrix3 make_look_at_rotation(const math::vector3& from, const math::vector3& to)
        {
            math::vector3 forward = to - from;
            float length = forward.length();
            if (length < 0.0001f) return math::matrix3::identity();
            forward = forward * (1.f / length);
            math::vector3 world_up(0.f, 1.f, 0.f);
            math::vector3 right = world_up.cross(forward);
            length = right.length();
            if (length < 0.0001f)
            {
                world_up = math::vector3(0.f, 0.f, 1.f);
                right = world_up.cross(forward);
                length = right.length();
                if (length < 0.0001f) return math::matrix3::identity();
            }
            right = right * (1.f / length);
            const math::vector3 up = forward.cross(right);
            math::matrix3 result{};
            result.m[0][0] = -right.x; result.m[0][1] = up.x; result.m[0][2] = -forward.x;
            result.m[1][0] = -right.y; result.m[1][1] = up.y; result.m[1][2] = -forward.y;
            result.m[2][0] = -right.z; result.m[2][1] = up.z; result.m[2][2] = -forward.z;
            return result;
        }

        void apply_attack_view(int mode, uintptr_t& camera, uintptr_t& camera_primitive,
            bool& original_view_valid, math::matrix3& original_view)
        {
            if (mode == 0)
            {
                INPUT input{}; input.type = INPUT_MOUSE; input.mi.dy = 32767;
                input.mi.dwFlags = MOUSEEVENTF_MOVE; SendInput(1, &input, sizeof(INPUT));
                return;
            }
            camera = get_current_camera();
            if (!camera) return;
            try
            {
                if (mode == 2)
                {
                    camera_primitive = get_phantom_forces_camera_primitive(camera);
                    if (!camera_primitive) return;
                    if (!original_view_valid)
                    {
                        original_view = memory->read<math::matrix3>(
                            camera_primitive + Offsets::Primitive::Rotation);
                        original_view_valid = true;
                    }
                    const math::vector3 camera_position = memory->read<math::vector3>(
                        camera + Offsets::Camera::Position);
                    const math::vector3 downward_direction(0.f, -1.f, 0.f);
                    const math::matrix3 downward_rotation = make_look_at_rotation(
                        camera_position, camera_position + downward_direction);
                    memory->write<math::matrix3>(camera_primitive + Offsets::Primitive::Rotation,
                        downward_rotation);
                }
                else
                {
                    if (!original_view_valid)
                    {
                        original_view = memory->read<math::matrix3>(
                            camera + Offsets::Camera::Rotation);
                        original_view_valid = true;
                    }
                    const math::vector3 camera_position = memory->read<math::vector3>(
                        camera + Offsets::Camera::Position);
                    const math::vector3 downward_direction(0.f, -1.f, 0.f);
                    const math::matrix3 downward_rotation = make_look_at_rotation(
                        camera_position, camera_position + downward_direction);
                    memory->write<math::matrix3>(camera + Offsets::Camera::Rotation,
                        downward_rotation);
                }
            }
            catch (...) {}
        }

        void restore_attack_view(int mode, uintptr_t camera, uintptr_t camera_primitive,
            bool original_view_valid, const math::matrix3& original_view)
        {
            if (mode == 0)
            {
                INPUT input{}; input.type = INPUT_MOUSE; input.mi.dy = -32767;
                input.mi.dwFlags = MOUSEEVENTF_MOVE; SendInput(1, &input, sizeof(INPUT));
                return;
            }
            if (!original_view_valid) return;
            try
            {
                if (mode == 2 && camera_primitive)
                    memory->write<math::matrix3>(camera_primitive + Offsets::Primitive::Rotation, original_view);
                else if (camera)
                    memory->write<math::matrix3>(camera + Offsets::Camera::Rotation, original_view);
            }
            catch (...) {}
        }
    }

    void run()
    {
        keybind::keybind_t activation{};
        bool active = false;
        bool waiting_for_ground = false;
        bool saved_position_valid = false;
        bool zero_gravity_active = false;
        bool restoring_position = false;
        bool return_position_reached = false;
        bool return_noclip_restored = true;
        std::chrono::steady_clock::time_point return_force_start{};
        std::chrono::steady_clock::time_point return_started{};
        uintptr_t saved_primitive = 0;
        math::vector3 original_position{};
        math::matrix3 original_rotation{};
        math::matrix3 active_rotation{};
        uintptr_t torso_primitive = 0;
        bool torso_pose_saved = false;
        math::vector3 torso_original_position{};
        math::matrix3 torso_original_rotation{};
        math::vector3 ground_position{};
        math::vector3 intermission_position{};
        bool ground_destination_set = false;
        auto ground_teleport_time = std::chrono::steady_clock::now();
        float original_gravity = 196.2f;
        std::vector<saved_collision_flag_t> original_collision_flags;
        auto next_ground_search = std::chrono::steady_clock::now();
        auto next_noclip_update = std::chrono::steady_clock::now();

        auto phase_start = std::chrono::steady_clock::now();
        auto next_click = phase_start;
        bool attack_phase = false;
        int attack_aim_mode = 0;
        uintptr_t attack_camera = 0;
        uintptr_t attack_camera_primitive = 0;
        bool attack_original_view_valid = false;
        math::matrix3 attack_original_view{};
        int return_stable_ticks = 0;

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

            if (should_run && !active && !waiting_for_ground)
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
                        waiting_for_ground = true;
                        next_ground_search = std::chrono::steady_clock::now();
                    }
                }
                catch (...) {}
            }

            // First locate a substantial floor directly below the player, move onto
            // its top surface, and wait for Roblox to confirm grounded via FloorMaterial.
            if (should_run && waiting_for_ground)
            {
                const auto now = std::chrono::steady_clock::now();
                if (now >= next_ground_search)
                {
                    try
                    {
                        uintptr_t current_primitive = 0;
                        math::vector3 current_position{};
                        if (get_local_primitive(current_primitive))
                        {
                            current_position = memory->read<math::vector3>(
                                current_primitive + Offsets::Primitive::Position);
                            saved_primitive = current_primitive;

                            if (!ground_destination_set &&
                                find_ground_surface(current_position, ground_position))
                            {
                                ground_destination_set = true;
                                ground_teleport_time = now;
                            }
                        }

                        if (ground_destination_set)
                        {
                            // Hold the ground destination once per worker tick while
                            // waiting for the game to report a grounded state.
                            write_teleport(current_primitive, ground_position, active_rotation);
                        }

                        const bool settled_at_ground =
                            ground_destination_set &&
                            now - ground_teleport_time >= std::chrono::milliseconds(150) &&
                            std::fabs(current_position.y - ground_position.y) <= 2.5f;

                        if (settled_at_ground && is_local_character_grounded())
                        {
                            // Log the grounded position, then move 5.5 studs straight down.
                            if (get_local_primitive(saved_primitive))
                            {
                                original_position = memory->read<math::vector3>(
                                    saved_primitive + Offsets::Primitive::Position);
                                original_rotation = memory->read<math::matrix3>(
                                    saved_primitive + Offsets::Primitive::Rotation);
                                active_rotation = original_rotation;
                                intermission_position = original_position;
                                intermission_position.y -= 5.5f;

                                original_gravity = rbx::humanoid_t::read_gravity();
                                if (original_gravity <= 0.f)
                                    original_gravity = 196.2f;

                                zero_gravity_active = true;
                                rbx::humanoid_t::write_gravity(0.f);
                                original_collision_flags.clear();
                                set_builtin_noclip(true, original_collision_flags);

                                torso_primitive = 0;
                                torso_pose_saved = false;
                                if (get_local_upper_torso_primitive(torso_primitive))
                                {
                                    torso_original_position = memory->read<math::vector3>(
                                        torso_primitive + Offsets::Primitive::Position);
                                    torso_original_rotation = memory->read<math::matrix3>(
                                        torso_primitive + Offsets::Primitive::Rotation);
                                    torso_pose_saved = true;
                                }

                                active = true;
                                waiting_for_ground = false;
                                ground_destination_set = false;
                                attack_phase = false;
                                write_teleport(saved_primitive, intermission_position,
                                    active_rotation);

                                phase_start = now;
                                next_click = phase_start + kPlayerTeleportOnlyDuration;
                                next_noclip_update = now + std::chrono::milliseconds(10);
                            }
                        }
                    }
                    catch (...) {}
                    if (ground_destination_set &&
                        now - ground_teleport_time > std::chrono::milliseconds(1500))
                    {
                        ground_destination_set = false;
                    }
                    next_ground_search = now + std::chrono::milliseconds(100);
                }
            }

            // Releasing Voidspam while waiting for the ground cancels the setup and
            // returns to the original position without ever enabling gravity override.
            if (!should_run && waiting_for_ground)
            {
                try
                {
                    uintptr_t current_primitive = 0;
                    if (saved_position_valid && get_local_primitive(current_primitive))
                        write_teleport(current_primitive, original_position, original_rotation);
                }
                catch (...) {}
                waiting_for_ground = false;
                ground_destination_set = false;
                saved_position_valid = false;
                saved_primitive = 0;
            }

            if (!should_run && active && !restoring_position)
            {
                restoring_position = true;
                return_position_reached = false;
                return_noclip_restored = false;
                return_stable_ticks = 0;
                return_force_start = std::chrono::steady_clock::now();
                return_started = return_force_start;
                if (attack_phase)
                    restore_attack_view(attack_aim_mode, attack_camera, attack_camera_primitive,
                        attack_original_view_valid, attack_original_view);
                attack_phase = false;

                // Restore normal physics and collisions BEFORE returning. Leaving
                // noclip enabled during the return can let the character fall
                // through the floor as soon as the teleport loop ends.
                if (zero_gravity_active)
                {
                    rbx::humanoid_t::write_gravity(original_gravity);
                    zero_gravity_active = false;
                }
            }

            // Return in continuous 500ms teleport bursts. Only after a full burst
            // do we evaluate the three independent success checks. If any check
            // fails, begin another 500ms burst and verify again.
            if (!should_run && active && restoring_position)
            {
                // Return to the exact logged standing position; the previous +2 offset
                // could leave the character hovering and keep the return lock active.
                const math::vector3 return_position = original_position;
                const auto return_now = std::chrono::steady_clock::now();
                const auto force_elapsed = return_now - return_force_start;
                uintptr_t current_primitive = 0;
                try
                {
                    if (get_local_primitive(current_primitive))
                        saved_primitive = current_primitive;

                    if (saved_primitive && force_elapsed < std::chrono::milliseconds(500))
                    {
                        // Keep applying the return position on every worker tick
                        // for the entire 0.5 second window.
                        write_teleport(saved_primitive, return_position, original_rotation);
                        if (torso_pose_saved && torso_primitive)
                            apply_r15_torso_pose(saved_primitive, torso_primitive,
                                torso_original_position, torso_original_rotation);
                        // Restore collision immediately after the first return-position teleport.
                        if (!return_noclip_restored)
                        {
                            restore_builtin_noclip(original_collision_flags);
                            return_noclip_restored = true;
                        }
                        return_stable_ticks = 0;
                    }
                    else if (current_primitive)
                    {
                        // The 500ms burst has ended. Now perform all three checks.
                        const math::vector3 actual_position = memory->read<math::vector3>(
                            current_primitive + Offsets::Primitive::Position);
                        const math::vector3 ground_delta = actual_position - original_position;
                        const bool position_verified =
                            std::fabs(ground_delta.x) <= 2.f &&
                            std::fabs(ground_delta.z) <= 2.f &&
                            std::fabs(ground_delta.y) <= 3.5f;
                        const bool grounded_verified = is_local_character_grounded();
                        const math::vector3 velocity = memory->read<math::vector3>(
                            current_primitive + Offsets::Primitive::AssemblyLinearVelocity);
                        const bool velocity_stable =
                            std::fabs(velocity.x) <= 1.5f &&
                            std::fabs(velocity.y) <= 1.5f &&
                            std::fabs(velocity.z) <= 1.5f;

                        if (position_verified && grounded_verified && velocity_stable)
                            ++return_stable_ticks;
                        else
                            return_stable_ticks = 0;

                        const bool return_timeout_fallback =
                            position_verified &&
                            return_now - return_started >= std::chrono::seconds(2);

                        // Prefer all three checks, but never hold the character in a
                        // teleport loop indefinitely when Roblox's grounded/velocity
                        // reporting is stale. Once position is confirmed after 2s,
                        // release control so normal movement and physics can resume.
                        if (return_stable_ticks >= 3 || return_timeout_fallback)
                        {
                            active = false;
                            restoring_position = false;
                            return_position_reached = false;
                            return_noclip_restored = true;
                            return_stable_ticks = 0;
                            saved_position_valid = false;
                            saved_primitive = 0;
                            attack_phase = false;
                            if (torso_pose_saved && torso_primitive)
                            {
                                memory->write<math::vector3>(
                                    torso_primitive + Offsets::Primitive::Position,
                                    torso_original_position);
                                memory->write<math::matrix3>(
                                    torso_primitive + Offsets::Primitive::Rotation,
                                    torso_original_rotation);
                            }
                            torso_pose_saved = false;
                            torso_primitive = 0;
                        }
                        else
                        {
                            // A failed check starts another full 500ms teleport burst.
                            return_force_start = return_now;
                        }
                    }
                    else
                    {
                        // No live primitive yet: retry the burst rather than
                        // treating a missing readback as a successful return.
                        return_force_start = return_now;
                        return_stable_ticks = 0;
                        if (saved_primitive)
                            write_teleport(saved_primitive, return_position, original_rotation);
                    }
                }
                catch (...)
                {
                    // Any read/write failure is a failed verification; retry.
                    return_force_start = std::chrono::steady_clock::now();
                    return_stable_ticks = 0;
                }

                std::this_thread::sleep_for(std::chrono::milliseconds(1));
                continue;
            }
            if (!active)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
                continue;
            }

            try
            {
                const auto now = std::chrono::steady_clock::now();

                // Keep built-in noclip active only while Voidspam's zero-gravity
                // phase is active. This does not change either menu feature toggle.
                if (zero_gravity_active && now >= next_noclip_update)
                {
                    set_builtin_noclip(true, original_collision_flags);
                    next_noclip_update = now + std::chrono::milliseconds(10);
                }

                int interval_ms = settings::rage::voidspam::interval_ms;
                if (interval_ms < 100) interval_ms = 100;
                if (interval_ms > 5000) interval_ms = 5000;

                auto elapsed = now - phase_start;

                if (!attack_phase &&
                    elapsed >= std::chrono::milliseconds(interval_ms))
                {
                    attack_phase = true;
                    attack_aim_mode = settings::aimbot::mode;
                    if (attack_aim_mode < 0 || attack_aim_mode > 2) attack_aim_mode = 0;
                    attack_camera = 0;
                    attack_camera_primitive = 0;
                    attack_original_view_valid = false;
                    apply_attack_view(attack_aim_mode, attack_camera, attack_camera_primitive,
                        attack_original_view_valid, attack_original_view);
                    phase_start = now;
                    next_click = phase_start + kPlayerTeleportOnlyDuration;
                    elapsed = std::chrono::steady_clock::duration::zero();
                }
                else if (attack_phase && elapsed >= kAttackPhaseDuration)
                {
                    restore_attack_view(attack_aim_mode, attack_camera, attack_camera_primitive,
                        attack_original_view_valid, attack_original_view);
                    attack_phase = false;
                    attack_camera = 0;
                    attack_camera_primitive = 0;
                    attack_original_view_valid = false;
                    phase_start = now;
                    elapsed = std::chrono::steady_clock::duration::zero();
                }

                if (!attack_phase)
                {
                    // Resolve the local root again instead of relying only on the
                    // primitive captured at activation. Character/root instances can
                    // change during an attack, leaving the saved pointer stale.
                    uintptr_t current_primitive = 0;
                    if (get_local_primitive(current_primitive))
                        saved_primitive = current_primitive;

                    // Reapply the intermission destination every worker tick. This
                    // also makes the first tick after the 300ms attack phase an
                    // immediate return to the logged position.
                    if (saved_primitive)
                        write_teleport(saved_primitive, intermission_position, active_rotation);
                }
                else
                {
                    if (attack_aim_mode != 0)
                        apply_attack_view(attack_aim_mode, attack_camera, attack_camera_primitive,
                            attack_original_view_valid, attack_original_view);
                    math::vector3 target_position{};
                    if (get_combat_target_head_position(target_position))
                    {
                        target_position.y += settings::rage::voidspam::target_height;

                        uintptr_t current_primitive = 0;
                        if (get_local_primitive(current_primitive))
                            saved_primitive = current_primitive;

                        if (saved_primitive)
                            write_teleport(saved_primitive, target_position, active_rotation);
                    }

                    if (elapsed >= kPlayerTeleportOnlyDuration && now >= next_click)
                    {
                        emulate_left_click();
                        next_click += kClickInterval;
                    }
                }

                // Keep the R15 UpperTorso folded for every active phase,
                // including intermission and attack.
                if (torso_pose_saved && torso_primitive && saved_primitive)
                    apply_r15_torso_pose(saved_primitive, torso_primitive,
                        torso_original_position, torso_original_rotation);
            }
            catch (...) {}

            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
}
}

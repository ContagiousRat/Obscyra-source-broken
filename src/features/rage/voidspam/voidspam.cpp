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
#include <thread>
#include <mutex>

namespace rage
{
namespace voidspam
{
    namespace
    {
        constexpr auto kIntermissionTeleportInterval = std::chrono::milliseconds(20);
        constexpr int kTeleportWriteIterations = 10000;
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
        math::vector3 intermission_position{};
        bool intermission_position_valid = false;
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
                        // Use one fixed intermission destination: six studs below
                        // the position captured when Voidspam was activated.
                        active = true;
                        attack_phase = false;
                        intermission_position = original_position;
                        intermission_position.y -= 6.f;
                        intermission_position_valid = true;

                        write_teleport(saved_primitive, intermission_position,
                            active_rotation, kTeleportWriteIterations);
                        next_intermission_teleport = std::chrono::steady_clock::now() +
                            kIntermissionTeleportInterval;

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
                    intermission_position_valid = false;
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
                    // Hold the fixed destination six studs below the logged position.
                    if (intermission_position_valid && now >= next_intermission_teleport)
                    {
                        write_teleport(saved_primitive, intermission_position, active_rotation);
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

// lang: C++17, file: voidspam.cpp, target: Windows 11, MSVC
// Repeatedly teleports around a high-altitude anchor, then briefly above the current aimbot target.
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

namespace rage
{
namespace voidspam
{
    namespace
    {
        
        constexpr float kRandomRadius = 10.f;
        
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

        bool is_movement_key_down()
        {
            return (GetAsyncKeyState('W') & 0x8000) ||
                (GetAsyncKeyState('A') & 0x8000) ||
                (GetAsyncKeyState('S') & 0x8000) ||
                (GetAsyncKeyState('D') & 0x8000);
        }

        bool is_movement_input_responding()
        {
            if (!is_movement_key_down())
                return false;

            cache::entity_t local{};
            {
                std::lock_guard<std::mutex> lock(cache::mtx);
                local = cache::cached_local_player;
            }

            if (!local.humanoid.address)
                return true;

            const math::vector3 direction = memory->read<math::vector3>(
                local.humanoid.address + Offsets::Humanoid::MoveDirection);
            const float movement_sq =
                direction.x * direction.x +
                direction.y * direction.y +
                direction.z * direction.z;
            return movement_sq > 0.01f;
        }

        bool is_movement_blocked()
        {
            static auto no_movement_since = std::chrono::steady_clock::time_point{};
            if (!is_movement_key_down())
            {
                no_movement_since = {};
                return false;
            }

            cache::entity_t local{};
            {
                std::lock_guard<std::mutex> lock(cache::mtx);
                local = cache::cached_local_player;
            }

            if (!local.humanoid.address)
            {
                no_movement_since = {};
                return false;
            }

            const math::vector3 direction = memory->read<math::vector3>(
                local.humanoid.address + Offsets::Humanoid::MoveDirection);
            const float movement_sq =
                direction.x * direction.x +
                direction.y * direction.y +
                direction.z * direction.z;

            if (movement_sq > 0.01f)
            {
                no_movement_since = {};
                return false;
            }

            const auto now = std::chrono::steady_clock::now();
            if (no_movement_since.time_since_epoch().count() == 0)
                no_movement_since = now;

            return now - no_movement_since >= std::chrono::milliseconds(250);
        }

        bool get_aimbot_target_position(math::vector3& position)
        {
            const cache::entity_t target = aimbot::player;
            if (!target.instance.address)
                return false;

            auto part = target.parts.find("Head");
            if (part == target.parts.end() || !part->second.address)
                part = target.parts.find("UpperTorso");
            if (part == target.parts.end() || !part->second.address)
                part = target.parts.find("HumanoidRootPart");
            if (part == target.parts.end() || !part->second.address)
                return false;

            const uintptr_t target_primitive = memory->read<uintptr_t>(
                part->second.address + Offsets::BasePart::Primitive);
            if (!target_primitive)
                return false;

            position = memory->read<math::vector3>(
                target_primitive + Offsets::Primitive::Position);
            position.y += settings::rage::voidspam::target_height;
            return true;
        }

        void write_teleport(uintptr_t primitive, const math::vector3& position)
        {
            const math::vector3 zero{};
            memory->write<math::vector3>(
                primitive + Offsets::Primitive::Position, position);
            memory->write<math::vector3>(
                primitive + Offsets::Primitive::AssemblyLinearVelocity, zero);
            memory->write<math::vector3>(
                primitive + Offsets::Primitive::AssemblyAngularVelocity, zero);
        }

        math::vector3 random_near(const math::vector3& anchor, std::mt19937& rng)
        {
            std::uniform_real_distribution<float> unit(-1.f, 1.f);
            std::uniform_real_distribution<float> radius(0.f, 1.f);

            float x = 0.f, y = 0.f, z = 0.f, length_sq = 0.f;
            do
            {
                x = unit(rng);
                y = unit(rng);
                z = unit(rng);
                length_sq = x * x + y * y + z * z;
            } while (length_sq > 1.f || length_sq < 0.000001f);

            const float distance = kRandomRadius * std::cbrt(radius(rng));
            const float scale = distance / std::sqrt(length_sq);
            return {
                anchor.x + x * scale,
                anchor.y + y * scale,
                anchor.z + z * scale
            };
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
        uintptr_t saved_primitive = 0;
        math::vector3 original_position{};
        

        auto cycle_start = std::chrono::steady_clock::now();
        auto burst_start = cycle_start;
        auto next_click = cycle_start;
        bool in_burst = false;
        bool movement_blocked = false;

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
                        math::vector3 around_position = original_position;
                    if (!get_aimbot_target_position(around_position))
                        around_position = original_position;
                    write_teleport(saved_primitive, random_near(around_position, rng));
                        cycle_start = std::chrono::steady_clock::now();
                        in_burst = false;
                        movement_blocked = false;
                        active = true;
                    }
                }
                catch (...)
                {
                    saved_primitive = 0;
                    active = false;
                }
            }
            else if (!should_run && active)
            {
                try
                {
                    uintptr_t current_primitive = 0;
                    if (get_local_primitive(current_primitive))
                        write_teleport(current_primitive, original_position);
                    else if (saved_primitive)
                        write_teleport(saved_primitive, original_position);
                }
                catch (...) {}
                active = false;
                saved_primitive = 0;
                in_burst = false;
                movement_blocked = false;
            }

            if (!active)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
                continue;
            }

            try
            {
                const auto now = std::chrono::steady_clock::now();

                if (!movement_blocked && is_movement_blocked())
                {
                    write_teleport(saved_primitive, original_position);
                    movement_blocked = true;
                    in_burst = false;
                }

                if (movement_blocked)
                {
                    if (!is_movement_input_responding())
                    {
                        std::this_thread::sleep_for(std::chrono::milliseconds(5));
                        continue;
                    }

                    original_position = memory->read<math::vector3>(
                        saved_primitive + Offsets::Primitive::Position);
                    math::vector3 around_position = original_position;
                    if (!get_aimbot_target_position(around_position))
                        around_position = original_position;
                    write_teleport(saved_primitive, random_near(around_position, rng));
                    cycle_start = now;
                    in_burst = false;
                    movement_blocked = false;
                }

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
                        if (get_aimbot_target_position(target_position))
                        {
                            write_teleport(saved_primitive, target_position);
                            if (elapsed >= kTargetTeleportDuration && now >= next_click)
                            {
                                emulate_left_click();
                                next_click += kClickInterval;
                            }
                        }
                        else
                        {
                            write_teleport(saved_primitive, random_near(original_position, rng));
                        }
                    }
                    else
                    {
                        in_burst = false;
                        cycle_start = now;
                        write_teleport(saved_primitive, original_position);
                    }
                }
                else
                {
                    write_teleport(saved_primitive, random_near(original_position, rng));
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

// lang: C++17, file: voidspam.cpp, target: Windows 11, MSVC
// Teleports to a high-altitude anchor, randomizes around it, then attacks the current aimbot target.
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
        constexpr float kAnchorHeight = 500000.f;
        constexpr float kRandomRadius = 50000.f;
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

        math::vector3 random_near(const math::vector3& center, float max_distance, std::mt19937& rng)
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

            const float distance = max_distance * std::cbrt(radius(rng));
            const float scale = distance / std::sqrt(length_sq);
            return {
                center.x + x * scale,
                center.y + y * scale,
                center.z + z * scale
            };
        }

        math::vector3 random_at_distance(const math::vector3& center, float distance, std::mt19937& rng)
        {
            if (distance <= 0.f)
                return center;

            std::uniform_real_distribution<float> unit(-1.f, 1.f);
            float x = 0.f, y = 0.f, z = 0.f, length_sq = 0.f;
            do
            {
                x = unit(rng);
                y = unit(rng);
                z = unit(rng);
                length_sq = x * x + y * y + z * z;
            } while (length_sq > 1.f || length_sq < 0.000001f);

            const float scale = distance / std::sqrt(length_sq);
            return {
                center.x + x * scale,
                center.y + y * scale,
                center.z + z * scale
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
        bool saved_position_valid = false;
        uintptr_t saved_primitive = 0;
        math::vector3 original_position{};
        math::vector3 high_anchor{};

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
                        saved_position_valid = true;
                        high_anchor = {
                            original_position.x,
                            original_position.y + kAnchorHeight,
                            original_position.z
                        };

                        // Mark active immediately after capturing the original position.
                        // If the first teleport write fails, the next loop can still restore it.
                        active = true;
                        cycle_start = std::chrono::steady_clock::now();
                        in_burst = false;
                        write_teleport(saved_primitive, high_anchor);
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
                        write_teleport(current_primitive, original_position);
                        restored = true;
                    }

                    // Also restore the primitive captured at activation in case the
                    // local-player cache has changed since Voidspam was enabled.
                    if (saved_primitive && saved_primitive != current_primitive)
                    {
                        write_teleport(saved_primitive, original_position);
                        restored = true;
                    }
                    else if (saved_primitive && !restored)
                    {
                        write_teleport(saved_primitive, original_position);
                        restored = true;
                    }
                }
                catch (...)
                {
                    // Retry restoration on the next pass instead of dropping the saved position.
                }

                if (restored)
                {
                    active = false;
                    saved_position_valid = false;
                    saved_primitive = 0;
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
                        math::vector3 target_position{};
                        if (get_aimbot_target_position(target_position))
                        {
                            const float target_distance = (std::max)(0.f,
                                (std::min)(10.f, settings::rage::voidspam::target_height));
                            write_teleport(saved_primitive,
                                random_at_distance(target_position, target_distance, rng));

                            if (elapsed >= kTargetTeleportDuration && now >= next_click)
                            {
                                emulate_left_click();
                                next_click += kClickInterval;
                            }
                        }
                        else
                        {
                            write_teleport(saved_primitive, random_near(high_anchor, kRandomRadius, rng));
                        }
                    }
                    else
                    {
                        in_burst = false;
                        cycle_start = now;
                        write_teleport(saved_primitive, high_anchor);
                    }
                }
                else
                {
                    write_teleport(saved_primitive, random_near(high_anchor, kRandomRadius, rng));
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

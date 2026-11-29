#include "bodyparts.h"
#include <cmath>
#include <sdk/math/math.h>

namespace bodyparts
{
    bool is_r15(const cache::entity_t& entity)
    {
        return entity.parts.find("UpperTorso") != entity.parts.end() &&
               entity.parts.find("LowerTorso") != entity.parts.end();
    }

    std::vector<std::string> get_part_names(const cache::entity_t& entity, const std::string& part_type)
    {
        std::vector<std::string> names;
        const bool r15 = is_r15(entity);

        if (part_type == "Head")
            names = { "Head", "head" };
        else if (part_type == "HumanoidRootPart")
            names = { "HumanoidRootPart" };
        else if (part_type == "Torso")
            names = r15 ? std::vector<std::string>{ "UpperTorso", "LowerTorso", "Torso" }
                        : std::vector<std::string>{ "Torso", "UpperTorso", "LowerTorso" };
        else if (part_type == "LeftArm")
            names = r15 ? std::vector<std::string>{ "LeftUpperArm", "LeftLowerArm", "LeftHand", "Left Arm" }
                        : std::vector<std::string>{ "Left Arm", "LeftUpperArm", "LeftLowerArm", "LeftHand" };
        else if (part_type == "RightArm")
            names = r15 ? std::vector<std::string>{ "RightUpperArm", "RightLowerArm", "RightHand", "Right Arm" }
                        : std::vector<std::string>{ "Right Arm", "RightUpperArm", "RightLowerArm", "RightHand" };
        else if (part_type == "LeftLeg")
            names = r15 ? std::vector<std::string>{ "LeftUpperLeg", "LeftLowerLeg", "LeftFoot", "Left Leg" }
                        : std::vector<std::string>{ "Left Leg", "LeftUpperLeg", "LeftLowerLeg", "LeftFoot" };
        else if (part_type == "RightLeg")
            names = r15 ? std::vector<std::string>{ "RightUpperLeg", "RightLowerLeg", "RightFoot", "Right Leg" }
                        : std::vector<std::string>{ "Right Leg", "RightUpperLeg", "RightLowerLeg", "RightFoot" };

        return names;
    }

    bool get_part_position(const cache::entity_t& entity, const std::string& part_type, math::vector3& out_pos)
    {
        for (const auto& name : get_part_names(entity, part_type))
        {
            const auto it = entity.parts.find(name);
            if (it == entity.parts.end() || !it->second.address)
                continue;

            rbx::part_t part{ it->second };
            if (!part.address)
                continue;

            rbx::primitive_t primitive = part.get_primitive();
            if (!primitive.address)
                continue;

            try
            {
                const math::vector3 position = primitive.get_position();
                if (!std::isfinite(position.x) || !std::isfinite(position.y) || !std::isfinite(position.z))
                    continue;
                if (position.x == 0.0f && position.y == 0.0f && position.z == 0.0f)
                    continue;
                out_pos = position;
                return true;
            }
            catch (...)
            {
            }
        }
        return false;
    }
}

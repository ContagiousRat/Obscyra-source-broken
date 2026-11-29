#pragma once

#include <string>
#include <vector>
#include <cache/cache.h>
#include <sdk/math/math.h>

namespace bodyparts
{
    bool is_r15(const cache::entity_t& entity);
    std::vector<std::string> get_part_names(const cache::entity_t& entity, const std::string& part_type);
    bool get_part_position(const cache::entity_t& entity, const std::string& part_type, math::vector3& out_pos);
}

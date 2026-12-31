#pragma once

#include "TransientHeat.hpp"

#include <filesystem>

namespace heat {

void export_animation(const HeatAnimation& animation, const TransientOptions& options,
                      const std::filesystem::path& path);

} // namespace heat

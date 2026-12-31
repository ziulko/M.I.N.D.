#include "TransientHeat.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <utility>

namespace heat {
namespace {

bool positive(double value) {
    return std::isfinite(value) && value > 0;
}

} // namespace

HeatAnimation simulate(const TransientOptions& options, ThermalProperties material,
                       std::span<const Thermostat> thermostats) {
    const auto start = std::chrono::steady_clock::now();
    const auto max_size = std::numeric_limits<std::size_t>::max();
    if (options.interior_points == 0 || options.interior_points > max_size - 2 ||
        options.frame_intervals == 0 || options.frame_intervals > max_size - 3 ||
        !std::isfinite(options.ambient_temperature) || !positive(options.side_metres) ||
        !positive(options.duration_seconds) || !positive(options.warmup_seconds) ||
        options.warmup_seconds > options.duration_seconds || options.time_limit.count() <= 0 ||
        thermostats.empty()) {
        throw std::invalid_argument("Invalid animation parameters.");
    }
    if (!positive(material.conductivity) || !positive(material.density) ||
        !positive(material.specific_heat)) {
        throw std::invalid_argument("Material properties must be positive and finite.");
    }

    const std::size_t width = options.interior_points + 2;
    const std::size_t frame_count = options.frame_intervals + 1;
    const std::size_t capacity = options.memory_limit_bytes / sizeof(double);
    if (width > capacity / (frame_count + 2) / width) {
        throw std::invalid_argument("The grid and animation frames exceed the memory budget.");
    }
    const std::size_t nodes = width * width;
    const std::size_t last = width - 1;
    const double diffusivity = material.conductivity / material.density / material.specific_heat;
    const double spacing = options.side_metres / static_cast<double>(last);
    const double frame_seconds = options.duration_seconds / static_cast<double>(options.frame_intervals);
    const double frame_ratio = diffusivity / spacing / spacing * frame_seconds;
    const double substeps_needed = std::max(1.0, std::ceil(frame_ratio / 0.24));
    if (!positive(diffusivity) || !positive(frame_seconds) || !positive(frame_ratio) ||
        substeps_needed >= static_cast<double>(max_size)) {
        throw std::invalid_argument("The required time step is outside the numeric range.");
    }
    const auto substeps = static_cast<std::size_t>(substeps_needed);
    const double ratio = frame_ratio / static_cast<double>(substeps);

    if (thermostats.size() > options.interior_points * options.interior_points ||
        thermostats.size() > (options.memory_limit_bytes - (frame_count + 2) * nodes * sizeof(double))
                              / sizeof(ThermostatNode)) {
        throw std::invalid_argument("Too many heaters for this grid or memory budget.");
    }

    const auto closest = [last](double position) {
        return std::clamp(static_cast<std::size_t>(std::round(position * static_cast<double>(last))),
                          std::size_t{1}, last - 1);
    };
    HeatAnimation result{width, frame_seconds, diffusivity, {}, {}};
    result.thermostats.reserve(thermostats.size());
    for (const auto& heater : thermostats) {
        if (!(heater.x > 0 && heater.x < 1 && heater.y > 0 && heater.y < 1) ||
            !std::isfinite(heater.target_temperature) ||
            heater.target_temperature < options.ambient_temperature) {
            throw std::invalid_argument("Heaters must be inside the plate with targets at or above the initial temperature.");
        }
        result.thermostats.push_back({closest(heater.y) * width + closest(heater.x),
                                      heater.target_temperature});
    }
    std::ranges::sort(result.thermostats, {}, &ThermostatNode::index);
    if (std::ranges::adjacent_find(result.thermostats, {}, &ThermostatNode::index) != result.thermostats.end()) {
        throw std::invalid_argument("Two heaters map to the same grid node. Move one or use a finer grid.");
    }

    std::vector<double> current(nodes, options.ambient_temperature);
    auto next = current;
    const auto diffuse = [&](std::size_t i, std::size_t left, std::size_t right,
                             std::size_t bottom, std::size_t top) {
        next[i] = (1 - 4 * ratio) * current[i] + ratio * current[left]
                  + ratio * current[right] + ratio * current[bottom] + ratio * current[top];
    };
    const auto diffuse_edge = [&](std::size_t x, std::size_t y) {
        // Reflect the ghost node across the boundary to enforce zero normal flux.
        const auto left = x == 0 ? 1 : x - 1;
        const auto right = x == last ? last - 1 : x + 1;
        const auto bottom = y == 0 ? 1 : y - 1;
        const auto top = y == last ? last - 1 : y + 1;
        diffuse(y * width + x, y * width + left, y * width + right,
                bottom * width + x, top * width + x);
    };
    result.temperatures.reserve(frame_count * nodes);
    result.temperatures.insert(result.temperatures.end(), current.begin(), current.end());

    for (std::size_t frame = 0; frame < options.frame_intervals; ++frame) {
        for (std::size_t step = 1; step <= substeps; ++step) {
            if (std::chrono::steady_clock::now() - start >= options.time_limit) {
                throw std::runtime_error("The animation exceeded the computation time limit.");
            }
            for (std::size_t y = 1; y < last; ++y) {
                for (std::size_t i = y * width + 1; i < y * width + last; ++i) {
                    diffuse(i, i - 1, i + 1, i - width, i + width);
                }
            }
            if (options.edges == EdgeCondition::insulated) {
                for (std::size_t x = 0; x < width; ++x) {
                    diffuse_edge(x, 0);
                    diffuse_edge(x, last);
                }
                for (std::size_t y = 1; y < last; ++y) {
                    diffuse_edge(0, y);
                    diffuse_edge(last, y);
                }
            }
            const double time = (static_cast<double>(frame) +
                                 static_cast<double>(step) / static_cast<double>(substeps))
                                / static_cast<double>(options.frame_intervals) * options.duration_seconds;
            const double progress = std::min(time / options.warmup_seconds, 1.0);
            for (const auto& thermostat : result.thermostats) {
                next[thermostat.index] = std::lerp(options.ambient_temperature,
                                                   thermostat.target_temperature, progress);
            }
            current.swap(next);
        }
        result.temperatures.insert(result.temperatures.end(), current.begin(), current.end());
    }
    return result;
}

} // namespace heat

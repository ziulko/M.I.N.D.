#pragma once

#include <chrono>
#include <cstddef>
#include <span>
#include <vector>

namespace heat {

struct ThermalProperties {
    double conductivity; // W/(m K)
    double density; // kg/m³
    double specific_heat; // J/(kg K)
};

struct Thermostat {
    double x;
    double y;
    double target_temperature;
};

enum class EdgeCondition { fixed_temperature, insulated };

struct TransientOptions {
    std::size_t interior_points = 63;
    double side_metres = 0.1;
    double ambient_temperature = 20;
    double warmup_seconds = 20;
    double duration_seconds = 120;
    std::size_t frame_intervals = 120;
    std::size_t memory_limit_bytes = 64 * 1024 * 1024;
    std::chrono::seconds time_limit{60};
    EdgeCondition edges = EdgeCondition::fixed_temperature;
};

struct ThermostatNode {
    std::size_t index;
    double target_temperature;
};

struct HeatAnimation {
    std::size_t width;
    double frame_seconds;
    double diffusivity;
    std::vector<ThermostatNode> thermostats;
    std::vector<double> temperatures; // Consecutive grids, starting at t = 0.
};

HeatAnimation simulate(const TransientOptions& options, ThermalProperties material,
                       std::span<const Thermostat> thermostats);

} // namespace heat

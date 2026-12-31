#pragma once

#include <chrono>
#include <cstddef>
#include <functional>
#include <span>
#include <vector>

namespace heat {

struct BoundaryTemperatures {
    double left;
    double right;
    double bottom;
    double top;
};

struct SolverOptions {
    std::size_t interior_points = 63;
    double relative_tolerance = 1e-8;
    std::size_t max_iterations = 10000;
    std::chrono::seconds time_limit{60};
    std::size_t memory_limit_bytes = 64 * 1024 * 1024;
    std::size_t threads = 1; // Includes the calling thread, with at most one thread per interior row.
    double conductivity = 1.0; // W/(m K)
};

struct PointHeatSource {
    double x;
    double y;
    double power_per_depth; // W/m of plate thickness
};

enum class SolveStatus { converged, iteration_limit, time_limit };

struct TemperatureField {
    std::size_t width;
    std::vector<double> values;
};

struct SolveResult {
    TemperatureField field;
    std::size_t iterations;
    double relative_residual;
    SolveStatus status;
};

// Solve -k ΔT = q on a 1 m by 1 m square with fixed edge temperatures.
// The distributed source is given in W/m³. Point sources add power to the nearest interior node.
SolveResult solve(const SolverOptions& options, BoundaryTemperatures boundary,
                  const std::function<double(double, double)>& source,
                  std::span<const PointHeatSource> point_sources = {});

} // namespace heat

#include "HeatSolver.hpp"

#include <algorithm>
#include <barrier>
#include <cmath>
#include <latch>
#include <limits>
#include <numeric>
#include <stdexcept>
#include <thread>
#include <utility>

namespace heat {
namespace {

template <typename Operation>
void run_workers(std::size_t count, const Operation& operation) {
    if (count == 1) {
        operation(0);
        return;
    }

    std::latch launched{1};
    bool started = false;
    std::vector<std::jthread> workers;
    workers.reserve(count - 1);
    try {
        for (std::size_t id = 1; id < count; ++id) {
            workers.emplace_back([&, id] {
                launched.wait();
                if (started) {
                    operation(id);
                }
            });
        }
    } catch (...) {
        launched.count_down();
        throw;
    }
    started = true;
    launched.count_down();
    operation(0);
}

double stencil(const std::vector<double>& values, std::size_t i, std::size_t width) {
    return 4 * values[i] - values[i - 1] - values[i + 1]
           - values[i - width] - values[i + width];
}

template <typename Operation>
void sum_rows(std::size_t begin, std::size_t end, std::size_t width,
              std::vector<double>& row_sums, const Operation& operation) {
    for (std::size_t y = begin; y < end; ++y) {
        const std::size_t offset = y * width;
        double sum = 0;
        for (std::size_t i = offset + 1; i < offset + width - 1; ++i) {
            sum += operation(i);
        }
        row_sums[y - 1] = sum;
    }
}

} // namespace

SolveResult solve(const SolverOptions& options, BoundaryTemperatures boundary,
                  const std::function<double(double, double)>& source,
                  std::span<const PointHeatSource> point_sources) {
    if (options.interior_points == 0 || !std::isfinite(options.relative_tolerance) ||
        options.relative_tolerance <= 0 || options.relative_tolerance >= 1 ||
        options.max_iterations == 0 || options.time_limit.count() <= 0 || options.threads == 0) {
        throw std::invalid_argument("Invalid solver parameters.");
    }
    if (!std::isfinite(options.conductivity) || options.conductivity <= 0) {
        throw std::invalid_argument("Thermal conductivity must be positive and finite.");
    }
    if (!std::isfinite(boundary.left) || !std::isfinite(boundary.right) ||
        !std::isfinite(boundary.bottom) || !std::isfinite(boundary.top)) {
        throw std::invalid_argument("Edge temperatures must be finite.");
    }

    constexpr std::size_t grid_count = 5; // Temperature, source, residual, direction, A * direction.
    const std::size_t capacity = options.memory_limit_bytes / sizeof(double);
    if (options.interior_points > std::numeric_limits<std::size_t>::max() - 2) {
        throw std::invalid_argument("The grid exceeds the memory budget.");
    }
    const std::size_t width = options.interior_points + 2;
    if (options.interior_points > capacity ||
        width > (capacity - options.interior_points) / grid_count / width) {
        throw std::invalid_argument("The grid exceeds the memory budget.");
    }

    const auto start = std::chrono::steady_clock::now();
    const std::size_t nodes = width * width;
    const std::size_t last = width - 1;
    const double step = 1.0 / static_cast<double>(last);
    std::vector<double> temperature(nodes);
    std::vector<double> forcing(nodes);
    std::vector<double> residual(nodes);
    std::vector<double> direction(nodes);
    std::vector<double> applied(nodes);
    std::vector<double> row_sums(options.interior_points);

    for (std::size_t i = 1; i < last; ++i) {
        temperature[i] = boundary.bottom;
        temperature[last * width + i] = boundary.top;
        temperature[i * width] = boundary.left;
        temperature[i * width + last] = boundary.right;
    }
    // The five-point stencil never uses corner values at interior nodes.
    temperature[0] = std::midpoint(boundary.left, boundary.bottom);
    temperature[last] = std::midpoint(boundary.right, boundary.bottom);
    temperature[last * width] = std::midpoint(boundary.left, boundary.top);
    temperature.back() = std::midpoint(boundary.right, boundary.top);

    // Evaluate the caller's source on the calling thread.
    for (std::size_t y = 1; y < last; ++y) {
        for (std::size_t x = 1; x < last; ++x) {
            forcing[y * width + x] = source(static_cast<double>(x) * step,
                                            static_cast<double>(y) * step) * step * step
                                    / options.conductivity;
        }
    }
    const auto nearest_interior_node = [&](double position) {
        return std::clamp(static_cast<std::size_t>(std::round(position * static_cast<double>(last))),
                          std::size_t{1}, last - 1);
    };
    for (const auto& point : point_sources) {
        if (!(point.x > 0 && point.x < 1 && point.y > 0 && point.y < 1) ||
            !std::isfinite(point.power_per_depth) || point.power_per_depth <= 0) {
            throw std::invalid_argument("Point sources must be inside the plate and have positive, finite power.");
        }
        const auto x = nearest_interior_node(point.x);
        const auto y = nearest_interior_node(point.y);
        // The point's power is distributed over a cell of area h², which cancels the stencil's h².
        forcing[y * width + x] += point.power_per_depth / options.conductivity;
    }
    const std::size_t rows = options.interior_points;
    const std::size_t threads = std::min(rows, options.threads);
    // Reduce in row order for every thread count.
    const auto reduce = [&] { return std::accumulate(row_sums.begin(), row_sums.end(), 0.0); };
    const auto refresh_residual = [&] {
        sum_rows(1, last, width, row_sums, [&](std::size_t i) {
            residual[i] = forcing[i] - stencil(temperature, i, width);
            return residual[i] * residual[i];
        });
        const double squared = reduce();
        if (!std::isfinite(squared)) {
            throw std::runtime_error("The calculation exceeded the numeric range.");
        }
        return squared;
    };

    double residual_squared = refresh_residual();
    const double initial_norm = std::sqrt(residual_squared);
    const double target_norm = options.relative_tolerance * initial_norm;
    std::size_t iterations = 0;
    SolveStatus status = SolveStatus::converged;

    const auto reached_limit = [&]() noexcept {
        if (std::chrono::steady_clock::now() - start >= options.time_limit) {
            status = SolveStatus::time_limit;
            return true;
        }
        if (iterations == options.max_iterations) {
            status = SolveStatus::iteration_limit;
            return true;
        }
        return false;
    };

    while (std::sqrt(residual_squared) > target_norm && !reached_limit()) {
        direction = residual;
        double alpha = 0;
        double beta = 0;
        bool numerical_failure = false;
        bool finished = false;

        const auto reduce_curvature = [&]() noexcept {
            const double curvature = reduce();
            numerical_failure = curvature <= 0 || !std::isfinite(curvature);
            if (!numerical_failure) {
                alpha = residual_squared / curvature;
            }
        };
        const auto reduce_residual = [&]() noexcept {
            const double next_squared = reduce();
            ++iterations;
            numerical_failure = !std::isfinite(next_squared);
            finished = numerical_failure || std::sqrt(next_squared) <= target_norm || reached_limit();
            beta = next_squared / residual_squared;
            residual_squared = next_squared;
        };

        // Each phase publishes both its grid writes and any reduction before the next phase.
        const auto participants = static_cast<std::ptrdiff_t>(threads);
        std::barrier curvature_ready(participants, reduce_curvature);
        std::barrier residual_ready(participants, reduce_residual);
        std::barrier direction_ready(participants);
        run_workers(threads, [&](std::size_t id) noexcept {
            const std::size_t begin = 1 + rows * id / threads;
            const std::size_t end = 1 + rows * (id + 1) / threads;
            for (;;) {
                sum_rows(begin, end, width, row_sums, [&](std::size_t i) {
                    applied[i] = stencil(direction, i, width);
                    return direction[i] * applied[i];
                });
                if (threads == 1) {
                    reduce_curvature();
                } else {
                    curvature_ready.arrive_and_wait();
                }
                if (numerical_failure) {
                    break;
                }
                sum_rows(begin, end, width, row_sums, [&](std::size_t i) {
                    temperature[i] += alpha * direction[i];
                    residual[i] -= alpha * applied[i];
                    return residual[i] * residual[i];
                });
                if (threads == 1) {
                    reduce_residual();
                } else {
                    residual_ready.arrive_and_wait();
                }
                if (finished) {
                    break;
                }
                for (std::size_t y = begin; y < end; ++y) {
                    const std::size_t offset = y * width;
                    for (std::size_t i = offset + 1; i < offset + width - 1; ++i) {
                        direction[i] = residual[i] + beta * direction[i];
                    }
                }
                if (threads > 1) {
                    direction_ready.arrive_and_wait();
                }
            }
        });
        if (numerical_failure) {
            throw std::runtime_error("The conjugate gradient step failed.");
        }
        // Confirm convergence with the true residual. Restart if it still exceeds the target.
        residual_squared = refresh_residual();
        if (status != SolveStatus::converged) {
            break;
        }
    }

    const double relative_residual = initial_norm > 0
        ? std::sqrt(residual_squared) / initial_norm : 0;
    if (relative_residual <= options.relative_tolerance) {
        status = SolveStatus::converged;
    }
    return {{width, std::move(temperature)}, iterations, relative_residual, status};
}

} // namespace heat

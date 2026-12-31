#include "HeatSolver.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <numbers>
#include <stdexcept>

namespace {

void require(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

double manufactured_solution_error(std::size_t interior_points, std::size_t threads) {
    constexpr double pi = std::numbers::pi;
    constexpr double edge = 20;
    const auto source = [](double x, double y) {
        return pi * pi * (2 * std::sin(pi * x) * std::sin(pi * y)
                       + 3.25 * std::sin(3 * pi * x) * std::sin(2 * pi * y));
    };

    heat::SolverOptions options;
    options.interior_points = interior_points;
    options.relative_tolerance = 1e-10;
    options.threads = threads;
    const auto result = heat::solve(options, {edge, edge, edge, edge}, source);
    require(result.status == heat::SolveStatus::converged, "CG did not converge");
    require(result.relative_residual <= options.relative_tolerance, "Residual exceeds tolerance");

    const auto& [width, values] = result.field;
    const double intervals = static_cast<double>(width - 1);
    double max_error = 0;
    for (std::size_t j = 0; j < width; ++j) {
        for (std::size_t i = 0; i < width; ++i) {
            const double x = static_cast<double>(i) / intervals;
            const double y = static_cast<double>(j) / intervals;
            const double exact = edge + std::sin(pi * x) * std::sin(pi * y)
                + 0.25 * std::sin(3 * pi * x) * std::sin(2 * pi * y);
            max_error = std::max(max_error, std::abs(values[j * width + i] - exact));
        }
    }
    return max_error;
}

void verify_materials_and_point_sources() {
    heat::SolverOptions options;
    options.interior_points = 2;
    options.threads = 4;
    const heat::BoundaryTemperatures cold{0, 0, 0, 0};
    const auto no_background = [](double, double) { return 0; };
    const std::array sources{heat::PointHeatSource{0.3, 0.3, 4},
                             heat::PointHeatSource{0.7, 0.7, 4}};
    const auto field = heat::solve(options, cold, no_background, sources);
    require(field.status == heat::SolveStatus::converged, "Point-source case did not converge");
    const auto& t = field.field.values;
    require(std::abs(t[5] - 4.0 / 3) < 1e-12 && std::abs(t[10] - 4.0 / 3) < 1e-12 &&
            std::abs(t[6] - 2.0 / 3) < 1e-12 && std::abs(t[9] - 2.0 / 3) < 1e-12,
            "Point power was not deposited at the expected grid nodes");

    options.conductivity = 2;
    const auto conductive = heat::solve(options, cold, no_background, sources);
    require(conductive.status == heat::SolveStatus::converged, "Conductive case did not converge");
    for (std::size_t i = 0; i < t.size(); ++i) {
        require(std::abs(conductive.field.values[i] - t[i] / 2) < 1e-12,
                "Temperature rise did not scale with inverse conductivity");
    }

    options.interior_points = 1;
    const auto combined = heat::solve(options, {20, 20, 20, 20},
                                      [](double, double) { return 16; }, sources);
    require(combined.status == heat::SolveStatus::converged &&
            combined.field.values[4] == 21.5,
            "Point sources on the same node should add to the background heating");
}

} // namespace

int main() {
    try {
        verify_materials_and_point_sources();
        const double serial_error = manufactured_solution_error(63, 1);
        for (const std::size_t threads : {1, 2, 4, 8}) {
            const double coarse_error = manufactured_solution_error(31, threads);
            const double fine_error = manufactured_solution_error(63, threads);
            require(fine_error < 0.001, "Temperature error on the finer grid is too large");
            require(coarse_error / fine_error > 3.8 && coarse_error / fine_error < 4.2,
                    "Expected second-order convergence under grid refinement");
            require(std::abs(fine_error - serial_error) < 1e-10,
                    "Parallel solution differs from the serial result");
            std::cout << threads << " thread(s), maximum temperature error: "
                      << coarse_error << " (31x31), " << fine_error << " (63x63)\n";
        }

        heat::SolverOptions one_cell;
        one_cell.interior_points = 1;
        one_cell.threads = 8;
        const auto result = heat::solve(one_cell, {10, 20, 30, 40},
                                        [](double, double) { return 16; });
        require(result.status == heat::SolveStatus::converged, "One-cell case did not converge");
        require(result.field.values == std::vector<double>{20, 30, 25, 10, 26, 20, 25, 40, 30},
                "Unexpected edge or center temperature in the one-cell case");

        heat::SolverOptions restricted;
        restricted.max_iterations = 1;
        restricted.threads = 4;
        const auto limited = heat::solve(restricted, {20, 20, 20, 20},
                                         [](double, double) { return 100; });
        require(limited.status == heat::SolveStatus::iteration_limit && limited.iterations == 1,
                "Iteration limit was not enforced");

        one_cell.memory_limit_bytes = 9 * 5 * sizeof(double) - 1;
        try {
            heat::solve(one_cell, {0, 0, 0, 0}, [](double, double) { return 0; });
            throw std::runtime_error("Memory limit was not enforced");
        } catch (const std::invalid_argument&) {
        }
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

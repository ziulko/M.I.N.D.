#include "HeatSolver.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <iomanip>
#include <iostream>
#include <locale>
#include <stdexcept>

namespace {

constexpr std::array<std::size_t, 4> thread_counts{1, 2, 4, 8};
constexpr std::size_t repetitions = 5;

struct Measurement {
    double seconds;
    std::size_t iterations;
    double residual;
};

Measurement measure(std::size_t threads) {
    heat::SolverOptions options;
    options.interior_points = 511;
    options.relative_tolerance = 1e-8;
    options.threads = threads;

    const auto start = std::chrono::steady_clock::now();
    const auto result = heat::solve(options, {20, 20, 20, 80}, [](double, double) { return 100; });
    const auto stop = std::chrono::steady_clock::now();
    if (result.status != heat::SolveStatus::converged ||
        result.relative_residual > options.relative_tolerance) {
        throw std::runtime_error("Benchmark solve did not reach the required tolerance");
    }

    return {std::chrono::duration<double>(stop - start).count(),
            result.iterations, result.relative_residual};
}

} // namespace

int main() {
    try {
        for (const auto threads : thread_counts) {
            measure(threads);
        }

        std::array<std::array<Measurement, repetitions>, thread_counts.size()> samples{};
        for (std::size_t round = 0; round < repetitions; ++round) {
            for (std::size_t i = 0; i < thread_counts.size(); ++i) {
                const std::size_t index = (round + i) % thread_counts.size();
                samples[index][round] = measure(thread_counts[index]);
            }
        }

        for (auto& series : samples) {
            std::ranges::sort(series, {}, &Measurement::seconds);
        }
        const double baseline = samples.front()[repetitions / 2].seconds;
        std::cout.imbue(std::locale::classic());
        std::cout << "threads,median_s,min_s,max_s,speedup,iterations,relative_residual\n"
                  << std::setprecision(9);
        for (std::size_t i = 0; i < thread_counts.size(); ++i) {
            const auto& series = samples[i];
            const auto& median = series[repetitions / 2];
            std::cout << thread_counts[i] << ',' << median.seconds << ','
                      << series.front().seconds << ',' << series.back().seconds << ','
                      << baseline / median.seconds << ',' << median.iterations << ','
                      << median.residual << '\n';
        }
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

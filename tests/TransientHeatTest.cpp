#include "TransientHeat.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {

void check(double actual, double expected, const char* message) {
    if (!std::isfinite(actual) || std::abs(actual - expected) > 1e-10) {
        throw std::runtime_error(message);
    }
}

} // namespace

int main() {
    try {
        heat::TransientOptions options;
        options.interior_points = 3;
        options.side_metres = 4;
        options.warmup_seconds = 2;
        options.duration_seconds = 4;
        options.frame_intervals = 4;
        const std::array heaters{heat::Thermostat{0.5, 0.5, 100}};
        const auto animation = heat::simulate(options, {1, 1, 10}, heaters);
        const auto colder = heat::simulate(options, {1, 1, 20}, heaters);
        const std::size_t nodes = animation.width * animation.width;
        const std::size_t centre = 2 * animation.width + 2;
        if (animation.temperatures.size() != 5 * nodes) {
            throw std::runtime_error("Incorrect number of frames");
        }
        check(animation.diffusivity, 0.1, "Incorrect material diffusivity");
        check(animation.temperatures[centre], 20, "Incorrect initial temperature");
        check(animation.temperatures[nodes + centre], 60, "Heater did not ramp linearly");
        check(animation.temperatures[2 * nodes + centre], 100, "Heater did not reach target");
        check(animation.temperatures[4 * nodes + centre], 100, "Heater did not hold target");
        check(animation.temperatures[nodes + centre + 1], 20, "Heat arrived before the first update");
        check(animation.temperatures[2 * nodes + centre + 1], 24, "Incorrect diffusion to adjacent node");
        check(animation.temperatures[3 * nodes + centre + 1], 30.4, "Incorrect cumulative diffusion");
        check(colder.temperatures[2 * nodes + centre + 1], 22, "Specific heat did not affect diffusion");

        auto insulated = options;
        insulated.edges = heat::EdgeCondition::insulated;
        insulated.warmup_seconds = 1;
        const std::array near_edge{heat::Thermostat{0.75, 0.75, 100}};
        const auto closed = heat::simulate(insulated, {1, 1, 10}, near_edge);
        check(closed.temperatures[2 * nodes + 3 * animation.width + 4], 36,
              "Insulated edge did not reflect the inward neighbor");
        check(closed.temperatures[3 * nodes + nodes - 1], 26.4,
              "Insulated corner did not reflect both inward neighbors");

        insulated.duration_seconds = 1000;
        insulated.frame_intervals = 1;
        const auto equilibrated = heat::simulate(insulated, {1, 1, 10}, heaters);
        const auto final = std::span(equilibrated.temperatures).last(nodes);
        if (!std::ranges::all_of(final, [](double t) { return t > 99.9 && t <= 100 + 1e-10; })) {
            throw std::runtime_error("Insulated plate did not approach the heater temperature");
        }

        options.duration_seconds = 100;
        options.frame_intervals = 1;
        const std::array two_heaters{heat::Thermostat{0.5, 0.5, 100},
                                     heat::Thermostat{0.75, 0.75, 70}};
        const auto stable = heat::simulate(options, {1, 1, 10}, two_heaters);
        check(stable.temperatures[nodes + centre], 100, "First heater lost its target");
        check(stable.temperatures[nodes + 3 * animation.width + 3], 70, "Second heater lost its target");
        check(stable.temperatures[nodes], 20, "Boundary temperature changed");
        if (!std::ranges::all_of(stable.temperatures, [](double t) {
                return t >= 20 - 1e-10 && t <= 100 + 1e-10;
            })) {
            throw std::runtime_error("Time stepping became unstable");
        }
        const std::array conflicting{heat::Thermostat{0.5, 0.5, 100},
                                      heat::Thermostat{0.51, 0.51, 70}};
        try {
            heat::simulate(options, {1, 1, 10}, conflicting);
            throw std::runtime_error("Overlapping thermostat nodes were accepted");
        } catch (const std::invalid_argument&) {
        }
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

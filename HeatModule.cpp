#include "HeatModule.hpp"
#include "HeatAnimationHtml.hpp"
#include "HeatSolver.hpp"
#include "TransientHeat.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <locale>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

heat::ThermalProperties read_material(bool transient) {
    struct Material {
        const char* name;
        heat::ThermalProperties properties;
    };
    constexpr std::array materials{Material{"Stainless steel", {16.0, 8000, 500}},
                                   Material{"Copper", {400.0, 8960, 385}},
                                   Material{"Glass", {1.0, 2500, 840}}};
    std::cout << "Select a material (thermal conductivity in W/(m K)):\n";
    for (std::size_t i = 0; i < materials.size(); ++i) {
        std::cout << '[' << i + 1 << "] " << materials[i].name
                  << " (" << materials[i].properties.conductivity << ")\n";
    }
    const auto custom = static_cast<int>(materials.size() + 1);
    std::cout << '[' << custom << "] " << (transient ? "Custom material properties"
                                                     : "Custom thermal conductivity") << '\n';
    std::cout << "Material: ";
    int choice = 0;
    if (!(std::cin >> choice) || choice < 1 || choice > custom) {
        throw std::invalid_argument("Invalid material selection.");
    }
    if (choice == custom) {
        heat::ThermalProperties properties{0, 1, 1};
        std::cout << "Thermal conductivity (W/(m K)): ";
        if (!(std::cin >> properties.conductivity) || !std::isfinite(properties.conductivity) ||
            properties.conductivity <= 0) {
            throw std::invalid_argument("Thermal conductivity must be positive and finite.");
        }
        if (transient) {
            std::cout << "Density (kg/m^3) and specific heat (J/(kg K)): ";
            if (!(std::cin >> properties.density >> properties.specific_heat)) {
                throw std::invalid_argument("Invalid material properties.");
            }
        }
        return properties;
    }
    return materials[choice - 1].properties;
}

std::vector<heat::PointHeatSource> read_point_sources() {
    long long count = 0;
    std::cout << "Number of point sources (0 for none): ";
    if (!(std::cin >> count) || count < 0) {
        throw std::invalid_argument("Invalid number of point sources.");
    }
    std::vector<heat::PointHeatSource> points;
    for (long long i = 0; i < count; ++i) {
        heat::PointHeatSource point{};
        std::cout << "Source " << i + 1 << " (x y power in W/m, e.g. 0.25 0.5 100): ";
        if (!(std::cin >> point.x >> point.y >> point.power_per_depth)) {
            throw std::invalid_argument("Invalid point source.");
        }
        points.push_back(point);
    }
    return points;
}

std::string read_output_base() {
    std::cout << "Output path without extension (e.g. temperature): ";
    std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
    std::string output_base;
    if (!std::getline(std::cin, output_base) ||
        output_base.find_first_not_of(" \t") == std::string::npos) {
        throw std::invalid_argument("Enter an output path.");
    }
    return output_base;
}

void export_csv(const heat::TemperatureField& field, const std::filesystem::path& path) {
    std::ofstream out(path);
    out.exceptions(std::ios::failbit | std::ios::badbit);
    out.imbue(std::locale::classic());
    out << std::setprecision(std::numeric_limits<double>::max_digits10);
    out << "x,y,temperature\n";
    const double intervals = static_cast<double>(field.width - 1);
    for (std::size_t y = 0; y < field.width; ++y) {
        for (std::size_t x = 0; x < field.width; ++x) {
            out << static_cast<double>(x) / intervals << ','
                << static_cast<double>(y) / intervals << ','
                << field.values[y * field.width + x] << '\n';
        }
    }
    out.close();
}

double interpolate_temperature(const heat::TemperatureField& field, double x, double y) {
    const auto left = static_cast<std::size_t>(x);
    const auto bottom = static_cast<std::size_t>(y);
    const double dx = x - static_cast<double>(left);
    const double dy = y - static_cast<double>(bottom);
    const std::size_t lower = bottom * field.width + left;
    const std::size_t upper = lower + field.width;
    return std::lerp(std::lerp(field.values[lower], field.values[lower + 1], dx),
                     std::lerp(field.values[upper], field.values[upper + 1], dx), dy);
}

void export_svg(const heat::TemperatureField& field, const std::filesystem::path& path) {
    std::ofstream out(path);
    out.exceptions(std::ios::failbit | std::ios::badbit);
    out.imbue(std::locale::classic());
    const auto [low, high] = std::minmax_element(field.values.begin(), field.values.end());
    const double range = *high - *low;
    const double color_scale = std::isfinite(range) ? 1.0 : 0.5;
    const double scaled_low = color_scale * *low;
    const double scaled_range = color_scale * *high - scaled_low;
    const std::size_t pixels = std::min<std::size_t>(4 * (field.width - 1), 256);
    const double step = static_cast<double>(field.width - 1) / static_cast<double>(pixels);
    out << "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"512\" height=\"570\" "
           "viewBox=\"0 0 512 570\">\n"
           "<title>2D temperature field</title>\n"
           "<rect width=\"512\" height=\"570\" fill=\"white\"/>\n"
           "<svg width=\"512\" height=\"512\" shape-rendering=\"crispEdges\" viewBox=\"0 0 "
        << pixels << ' ' << pixels << "\">\n";
    for (std::size_t row = 0; row < pixels; ++row) {
        const double y = (static_cast<double>(pixels - 1 - row) + 0.5) * step;
        for (std::size_t col = 0; col < pixels; ++col) {
            const double x = (static_cast<double>(col) + 0.5) * step;
            const double value = interpolate_temperature(field, x, y);
            const double fraction = scaled_range == 0 ? 0.5
                : (color_scale * value - scaled_low) / scaled_range;
            const int red = static_cast<int>(std::lround(std::lerp(49.0, 213.0, fraction)));
            const int green = static_cast<int>(std::lround(std::lerp(94.0, 58.0, fraction)));
            const int blue = static_cast<int>(std::lround(std::lerp(184.0, 48.0, fraction)));
            out << "<rect x=\"" << col << "\" y=\"" << row
                << "\" width=\"1\" height=\"1\" fill=\"rgb("
                << red << ',' << green << ',' << blue << ")\"/>\n";
        }
    }
    out << "</svg>\n"
           "<defs><linearGradient id=\"temperature\">"
        << "<stop offset=\"0%\" stop-color=\"" << (*low == *high ? "#834c74" : "#315eb8") << "\"/>"
        << "<stop offset=\"100%\" stop-color=\"" << (*low == *high ? "#834c74" : "#d53a30") << "\"/>"
           "</linearGradient></defs>\n"
           "<rect x=\"12\" y=\"522\" width=\"488\" height=\"14\" fill=\"url(#temperature)\"/>\n"
           "<g font-family=\"sans-serif\" font-size=\"14\" fill=\"#222\">\n"
           "<text x=\"12\" y=\"556\">" << std::setprecision(8) << *low << "</text>\n"
           "<text x=\"256\" y=\"556\" text-anchor=\"middle\">Temperature</text>\n"
           "<text x=\"500\" y=\"556\" text-anchor=\"end\">" << *high << "</text>\n"
           "</g></svg>\n";
    out.close();
}

} // namespace

int run_heat_module(std::size_t memory_limit_mb) {
    constexpr std::size_t bytes_per_mb = 1024 * 1024;
    if (memory_limit_mb > std::numeric_limits<std::size_t>::max() / bytes_per_mb) {
        std::cerr << "The memory budget is too large.\n";
        return 1;
    }

    heat::SolverOptions options;
    options.memory_limit_bytes = memory_limit_mb * bytes_per_mb;
    heat::BoundaryTemperatures boundary{};
    long long interior_points = 0;
    long long threads = 0;
    double source = 0;
    int timeout = 0;

    std::cout << "Interior grid points per axis (e.g. 63): ";
    std::cin >> interior_points;
    std::cout << "Number of solver threads (e.g. 1 or 4): ";
    std::cin >> threads;
    std::cout << "Edge temperatures (left right bottom top): ";
    std::cin >> boundary.left >> boundary.right >> boundary.bottom >> boundary.top;
    std::cout << "Uniform heat source (W/m^3, 0 for none): ";
    std::cin >> source;
    std::cout << "Time limit (seconds): ";
    if (!(std::cin >> timeout) || !std::isfinite(source) || interior_points <= 0 || threads <= 0 ||
        static_cast<unsigned long long>(interior_points) > std::numeric_limits<std::size_t>::max() ||
        static_cast<unsigned long long>(threads) > std::numeric_limits<std::size_t>::max()) {
        std::cerr << "Invalid input.\n";
        return 1;
    }
    options.interior_points = static_cast<std::size_t>(interior_points);
    options.threads = static_cast<std::size_t>(threads);
    options.time_limit = std::chrono::seconds(timeout);
    try {
        options.conductivity = read_material(false).conductivity;
        const auto points = read_point_sources();
        const auto output_base = read_output_base();

        const auto result = heat::solve(options, boundary, [source](double, double) { return source; }, points);
        std::cout << "Thermal conductivity: " << options.conductivity << " W/(m K)"
                  << ", point sources: " << points.size()
                  << ", threads: " << std::min(options.interior_points, options.threads)
                  << ", iterations: " << result.iterations
                  << ", relative residual: " << result.relative_residual << '\n';
        if (result.status != heat::SolveStatus::converged) {
            std::cerr << (result.status == heat::SolveStatus::time_limit
                ? "Time limit reached.\n" : "Iteration limit reached.\n");
            return 1;
        }
        std::filesystem::path csv_path(output_base);
        auto svg_path = csv_path;
        csv_path += ".csv";
        svg_path += ".svg";
        export_csv(result.field, csv_path);
        export_svg(result.field, svg_path);
        std::cout << "Saved " << output_base << ".csv and " << output_base << ".svg.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Steady-state heat solver: " << error.what() << '\n';
        return 1;
    }
}

int run_heat_animation(std::size_t memory_limit_mb) {
    constexpr std::size_t bytes_per_mb = 1024 * 1024;
    try {
        if (memory_limit_mb > std::numeric_limits<std::size_t>::max() / bytes_per_mb) {
            throw std::invalid_argument("The memory budget is too large.");
        }
        heat::TransientOptions options;
        options.memory_limit_bytes = memory_limit_mb * bytes_per_mb;
        long long points = 0;
        int timeout = 0;
        std::cout << "Interior grid points per axis (e.g. 63): ";
        std::cin >> points;
        std::cout << "Plate side (m) and initial temperature (°C, e.g. 0.1 20): ";
        std::cin >> options.side_metres >> options.ambient_temperature;
        std::cout << "Heater warm-up and total simulation time (seconds, e.g. 20 120): ";
        std::cin >> options.warmup_seconds >> options.duration_seconds;
        std::cout << "Computation time limit (seconds, e.g. 60): ";
        if (!(std::cin >> timeout) || timeout <= 0 || points <= 0 ||
            static_cast<unsigned long long>(points) > std::numeric_limits<std::size_t>::max()) {
            throw std::invalid_argument("Invalid input.");
        }
        options.interior_points = static_cast<std::size_t>(points);
        options.time_limit = std::chrono::seconds(timeout);
        std::cout << "Select the edge condition:\n"
                     "[1] Edges held at the initial temperature\n"
                     "[2] Insulated edges (zero heat flux)\n"
                     "Edge condition: ";
        int edge_choice = 0;
        if (!(std::cin >> edge_choice) || edge_choice < 1 || edge_choice > 2) {
            throw std::invalid_argument("Invalid edge condition.");
        }
        options.edges = edge_choice == 2 ? heat::EdgeCondition::insulated
                                        : heat::EdgeCondition::fixed_temperature;
        const auto material = read_material(true);
        long long count = 0;
        std::cout << "Number of heaters: ";
        if (!(std::cin >> count) || count <= 0) {
            throw std::invalid_argument("Enter at least one heater.");
        }
        std::vector<heat::Thermostat> thermostats;
        for (long long i = 0; i < count; ++i) {
            heat::Thermostat heater{};
            std::cout << "Heater " << i + 1 << " (x y target temperature in °C, e.g. 0.25 0.5 100): ";
            if (!(std::cin >> heater.x >> heater.y >> heater.target_temperature)) {
                throw std::invalid_argument("Invalid heater input.");
            }
            thermostats.push_back(heater);
        }
        const auto name = read_output_base() + ".html";
        const auto animation = heat::simulate(options, material, thermostats);
        heat::export_animation(animation, options, std::filesystem::path(name));
        std::cout << "Animation saved: " << name << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Heat animation: " << error.what() << '\n';
        return 1;
    }
}

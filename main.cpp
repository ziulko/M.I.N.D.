// main.cpp
#include "ComputationModule.hpp"
#include "HeatModule.hpp"
#include "MonteCarloPi.hpp"
#include "PrimeFinder.hpp"
#include <iostream>
#include <vector>
#include <memory>
#include <fstream>
#include <string>
#ifdef __APPLE__
#include <sys/types.h>
#include <sys/sysctl.h>
#endif

size_t get_total_memory_mb() {
#ifdef __linux__
    std::ifstream meminfo("/proc/meminfo");
    std::string label;
    size_t mem_kb = 0;
    while (meminfo >> label) {
        if (label == "MemTotal:") {
            meminfo >> mem_kb;
            break;
        } else {
            std::string dummy;
            std::getline(meminfo, dummy);
        }
    }
    return mem_kb / 1024;
#elif __APPLE__
    int64_t mem_bytes;
    size_t size = sizeof(mem_bytes);
    sysctlbyname("hw.memsize", &mem_bytes, &size, nullptr, 0);
    return static_cast<size_t>(mem_bytes / (1024 * 1024));
#else
    return 2048;
#endif
}

int main() {
    std::vector<std::unique_ptr<ComputationModule>> modules;
    modules.emplace_back(std::make_unique<MonteCarloPi>());
    modules.emplace_back(std::make_unique<PrimeFinder>());

    size_t total_ram = get_total_memory_mb();
    size_t allowed_ram = total_ram * 60 / 100;
    std::cout << "Total system RAM: " << total_ram << " MiB\n";
    std::cout << "Recommended memory limit: " << allowed_ram << " MiB (60%)\n\n";

    std::cout << "Select a module:\n";
    for (size_t i = 0; i < modules.size(); ++i) {
        std::cout << "[" << i + 1 << "] " << modules[i]->name() << "\n";
    }
    const auto heat_choice = static_cast<int>(modules.size() + 1);
    const auto animation_choice = heat_choice + 1;
    std::cout << "[" << heat_choice << "] 2D steady-state heat conduction\n";
    std::cout << "[" << animation_choice << "] 2D transient heat conduction (animation)\n";

    int choice = 0;
    std::cout << "\nModule: ";
    if (!(std::cin >> choice) || choice < 1 || choice > animation_choice) {
        std::cerr << "Invalid module selection." << std::endl;
        return 1;
    }

    size_t limit = 0;
    std::cout << "\nMemory budget (MiB): ";
    if (!(std::cin >> limit)) {
        std::cerr << "Invalid memory budget.\n";
        return 1;
    }

    if (limit > allowed_ram) {
        std::cerr << "Memory budget exceeds the recommended limit (" << allowed_ram << " MiB).\n";
        return 1;
    }

    if (choice == heat_choice) {
        return run_heat_module(limit);
    }
    if (choice == animation_choice) {
        return run_heat_animation(limit);
    }

    int param = 0;
    int timeout = 60;
    bool fixed_seed = false;
    bool full_output = false;

    std::string module_name = modules[choice - 1]->name();

    if (module_name == "Monte Carlo π Estimator") {
        std::cout << "\nDecimal places for π: ";
        std::cin >> param;

        std::cout << "\nTime limit (seconds): ";
        std::cin >> timeout;

        char use_seed;
        std::cout << "\nUse a fixed random seed (y/n)? ";
        std::cin >> use_seed;
        fixed_seed = (use_seed == 'y' || use_seed == 'Y');
    } else if (module_name == "Prime Number Finder") {
        std::cout << "\nUpper bound for the prime search: ";
        std::cin >> param;

        std::cout << "\nTime limit (seconds): ";
        std::cin >> timeout;

        char output_choice;
        std::cout << "\nPrint all primes (y) or only the last 10 (n)? ";
        std::cin >> output_choice;
        full_output = (output_choice == 'y' || output_choice == 'Y');
    }

    modules[choice - 1]->run(limit, param, timeout, fixed_seed, full_output);

    return 0;
}

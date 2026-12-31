# M.I.N.D.

**Modular Intelligence for Numeric Domains** is a C++23 console application
with four modules for numerical experiments. It covers Monte Carlo sampling,
prime enumeration, and steady-state and transient heat conduction.

[Build and run](#build-and-run) · [Modules](#modules) · [Heat conduction examples](#heat-conduction-examples) · [Solver benchmark](#steady-state-solver-benchmark)

## Build and run

Use CMake 3.24 or newer and a C++23 compiler. The project builds the interactive
program, the steady-state heat benchmark, and the solver tests.

### Configure, build and test

Run these commands from the repository root.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

### Launch the program

| Platform and generator | Command |
| --- | --- |
| Linux or macOS, single-config | `./build/M_I_N_D_` |
| Windows, single-config | `.\build\M_I_N_D_.exe` |
| Windows, Visual Studio | `.\build\Release\M_I_N_D_.exe` |

## Modules

The launch menu uses the option numbers below. Each link opens the module's
method, inputs, and output.

| Option | Module | What it does |
| --- | --- | --- |
| `1` | [Monte Carlo π estimator](#monte-carlo-estimation) | Estimates π by measuring how often randomly sampled points land inside a quarter circle. |
| `2` | [Prime number finder](#prime-number-finder) | Counts and lists primes up to an inclusive upper bound. |
| `3` | [Steady-state heat conduction](#steady-state-heat-conduction) | Solves for the equilibrium temperature of a plate and exports a CSV and SVG. |
| `4` | [Transient heat conduction](#transient-heat-conduction) | Simulates a plate warming over time and exports an interactive HTML animation. |

### Monte Carlo estimation

Select option **1** to estimate π. Worker threads sample points uniformly in
the unit square. A point lies inside the quarter circle if $x^2 + y^2 \le 1$.
Multiplying the fraction of points inside by four gives the estimate.

| Input | Example |
| --- | --- |
| Memory budget | Choose a budget in the console |
| Decimal places for π | `2` |
| Time limit per precision stage (s) | `10` |
| Use a fixed random seed | `y` |

The estimator starts with a one-decimal-place target and works toward the
requested precision. A fixed seed makes each worker start from the same
random sequence on subsequent runs. The console reports an estimate and
elapsed time for each stage, followed by the final estimate and total runtime.

### Prime number finder

Select option **2** to enumerate primes from 2 through the chosen upper bound.
The module uses a parallel sieve of Eratosthenes. Worker threads mark multiples
of candidate primes, and the remaining unmarked numbers form the result.

| Input | Example |
| --- | --- |
| Memory budget | Choose a budget in the console |
| Upper bound for the prime search | `100` |
| Time limit (s) | `10` |
| Print all primes (`y`) or the last ten (`n`) | `n` |

After a completed search, the console prints the count for the full range and
lists the selected results in ascending order.

### Steady-state heat conduction

Select option **3**. This example holds the top edge at 80 °C, keeps the other
edges at 20 °C and applies uniform heating to the interior.

| Input | Example |
| --- | --- |
| Memory budget | Choose a budget for the grid |
| Interior grid points per axis | `63` |
| Solver threads | `4` |
| Edge temperatures, left right bottom top (°C) | `20 20 20 80` |
| Uniform heat source (W/m³) | `100` |
| Computation time limit (s) | `60` |
| Material | `3` (glass) |
| Number of point sources | `0` |
| Output path without extension | `build/temperature` |

The solver discretizes $-k\Delta T=q$ on a homogeneous 1 m × 1 m plate with a
five-point stencil. It solves the resulting system using matrix-free conjugate
gradients. Persistent workers share the interior rows, with at most one thread
per row. The solver combines row sums in a fixed order and checks its grid
buffers and row sums against the memory budget before allocating them. Each
axis has two boundary nodes in addition to the requested interior nodes.

The solver checks the time budget between iterations and stops at a relative
residual of $10^{-8}$ or when it reaches the time or iteration limit. After
convergence, it writes every node to `temperature.csv` as `x,y,temperature`.
The SVG interpolates between the nodes on a display grid of up to 256 × 256
samples.

Fixed edge temperatures can supply or absorb heat. Adjacent edges at different
temperatures create steep gradients near their shared corner. The stencil uses
the edge values beside each interior node. The SVG and CSV show the average of
the two adjacent edge temperatures at each corner.

#### Point sources

Set the uniform source to `0` to heat with point sources alone. Enter one
`x y power` triple per source. For example, `0.25 0.5 100` and
`0.75 0.5 100` place two equal sources halfway up the plate. Coordinates
are measured from the left and bottom as fractions of the plate side and must
lie strictly between 0 and 1.

Enter power per metre of plate thickness, in W/m. A 1 W heater on a
0.01 m thick plate corresponds to 100 W/m in this model. The solver deposits
that power at the nearest interior node and adds the powers of sources that
share a node. Peak temperatures near idealized point sources depend on the
grid spacing.

For identical heating and edge temperatures, higher conductivity produces a
smaller temperature rise from the sources. With fixed edge temperatures and
zero sources, the boundary values determine the temperature field and
conductivity sets the heat flux for that field.

### Transient heat conduction

Select option **4**. This example starts a copper plate at 20 °C and ramps two
heaters to 100 °C in 20 seconds. They hold that temperature for the rest of the
simulation, while heat continues spreading through the plate.

| Input | Example |
| --- | --- |
| Memory budget | Choose a budget for the grid and animation frames |
| Interior grid points per axis | `63` |
| Plate side (m) and initial temperature (°C) | `0.1 20` |
| Heater warm-up and total simulation time (s) | `20 240` |
| Computation time limit (s) | `60` |
| Edge condition | `1` (fixed at the initial temperature) or `2` (insulated) |
| Material | `2` (copper) |
| Number of heaters | `2` |
| First heater, x y target (°C) | `0.25 0.5 100` |
| Second heater, x y target (°C) | `0.75 0.5 100` |
| Output path without extension | `build/heat-animation` |

Heater positions use the same coordinates as point sources. Each heater controls
the temperature at its nearest interior node, so give each heater a distinct
node. Open the exported HTML in a browser to play, pause or scrub the 121 stored
frames. The color scale stays fixed throughout the animation. Playback compresses
the simulated interval into eight seconds, and the timeline shows physical time.

The solver advances the heat equation $\partial T/\partial t = \alpha\Delta T$,
where $\alpha = k/(\rho c_p)$. It uses a five-point stencil and explicit time
steps sized to keep $\alpha\Delta t/h^2 \le 0.24$. Fixed-temperature edges
stay at the initial temperature. Insulated edges have zero outward heat flux,
and their temperatures evolve with the rest of the plate.

## Materials

Each simulation uses one homogeneous material with constant properties. The
steady-state solver needs the thermal conductivity $k$. The transient solver
also uses density $\rho$ and specific heat $c_p$. Select `4` in the material
menu to enter custom properties.

| Preset | Material | $k$ (W/(m·K)) | $\rho$ (kg/m³) | $c_p$ (J/(kg·K)) |
| --- | --- | ---: | ---: | ---: |
| `1` | Stainless steel | 16 | 8000 | 500 |
| `2` | Copper | 400 | 8960 | 385 |
| `3` | Glass | 1 | 2500 | 840 |

The presets are rounded room-temperature values. Properties vary with material
grade and temperature.
[University of Illinois conductivity table](https://courses.physics.illinois.edu/phys524/fa2023/phys524_units/5/Cooling_ThermalManagement.pdf#page=14),
[TU Dublin conductivity table](https://eleceng.tudublin.ie/jmcgrory/mech_build_ser_dt009_singlesemester_v1.pdf#page=30),
[Ferrotec material property table](https://ferrotec.com.sg/product/thermo/technical_reference_guide/14/),
[Iowa State University heat capacity table](https://faculty.sites.iastate.edu/tec/files/inline-files/L37%20-%20Thermal%20Properties%20part%201.pdf#page=8).

## Heat conduction examples

### Steady-state maps for copper and glass

Both plates have 100 W/m point sources at `(0.25, 0.5)` and `(0.75, 0.5)`.
All edges are held at 20 °C. Each map uses its own temperature scale. The peak
is 20.21 °C in copper and 102.10 °C in glass.

| Copper | Glass |
| :---: | :---: |
| ![Copper temperature map with two point sources and a 20.00–20.21 °C scale](docs/media/steady-copper.png) | ![Glass temperature map with two point sources and a 20.0–102.1 °C scale](docs/media/steady-glass.png) |

### Transient heating in copper and glass

The GIFs show 120 seconds on a common 20–100 °C scale. Both heaters reach
100 °C in 20 seconds, and the edges stay at 20 °C.

| Copper | Glass |
| :---: | :---: |
| ![Copper warming around two 100 °C heaters over 120 seconds](docs/media/heat-copper-equal.gif) | ![Glass warming around two 100 °C heaters over 120 seconds](docs/media/heat-glass-equal.gif) |
| [Two 100 °C heaters (HTML)](docs/media/heat-copper-equal.html) | [Two 100 °C heaters (HTML)](docs/media/heat-glass-equal.html) |
| [100 °C and 75 °C heaters (HTML)](docs/media/heat-copper-unequal.html) | [100 °C and 75 °C heaters (HTML)](docs/media/heat-glass-unequal.html) |

### Fixed-temperature and insulated edges in copper

Both panels use the same copper plate, heater positions and 20–100 °C scale.
The shared clock runs from 0 to 240 seconds. The left panel holds the perimeter
at 20 °C. In the right panel, the insulated perimeter warms with the rest of the
plate.

![Synchronized copper simulations over 240 seconds with fixed-temperature edges on the left and insulated edges on the right](docs/media/heat-copper-boundary-comparison.gif)

Download the HTML for either scenario and open it in a browser to use the time
slider. [Fixed-temperature edges](docs/media/heat-copper-fixed-20.html) ·
[Insulated edges](docs/media/heat-copper-insulated.html)

### Console session

This console session shows the inputs for the insulated copper example. Memory
values and the output path are redacted.

![English M.I.N.D. console session selecting copper, insulated edges and two 100 °C heaters](docs/media/heat-console-en.png)

## Steady-state solver benchmark

The Release benchmark solves a plate with 511 × 511 interior points (513 × 513
including the edges). All runs use edge temperatures of `20 20 20 80`, a uniform
source of 100 W/m³, unit conductivity, zero point sources and a relative
residual tolerance of `1e-8`. The timing includes initialization and thread
startup and shutdown. It excludes file export.

### Run the benchmark

```sh
cmake --build build --config Release --target heat_benchmark
```

| Platform and generator | Command |
| --- | --- |
| Linux or macOS, single-config | `./build/heat_benchmark` |
| Windows, single-config | `.\build\heat_benchmark.exe` |
| Windows, Visual Studio | `.\build\Release\heat_benchmark.exe` |

### Results before and after the synchronization change

Both versions ran in the same Linux container with the same compiler and
settings. The benchmark ran one warm-up and five timed solves for each thread
count, rotating the order between rounds.

| Threads | Before, median (min–max), s | After, median (min–max), s | Before / after | After vs. 1 thread |
| ---: | ---: | ---: | ---: | ---: |
| 1 | 0.541 (0.535–0.551) | 0.547 (0.544–0.563) | 0.99× | 1.00× |
| 2 | 0.419 (0.411–0.453) | 0.361 (0.343–0.387) | 1.16× | 1.51× |
| 4 | 0.530 (0.524–0.567) | 0.346 (0.340–0.370) | 1.53× | 1.58× |
| 8 | 0.903 (0.893–0.910) | 0.491 (0.487–0.505) | 1.84× | 1.11× |

Every run converged in 1,315 iterations at a relative residual of approximately
`9.996e-9`. Four threads gave the lowest median for this grid and environment.

The updated solver performs reductions at barrier completion and cuts the
number of barriers in a typical iteration from six to three. A separate
five-run Linux `getrusage` measurement found that voluntary context switches per
solve fell from 23,286 to 11,462 with four threads and from 54,343 to 26,436
with eight. With eight threads, system CPU time fell from 1.163 s to 0.553 s
per solve.

## Verification

- **Steady state** checks convergence against an analytical temperature field
  using 1, 2, 4 and 8 threads. Halving the grid spacing reduces the maximum
  temperature error by approximately a factor of four. Additional cases check
  material scaling, point-source placement and resource limits.
- **Transient** checks heater ramp and hold behavior, the effect of specific
  heat, numerical stability, insulated edges and corner temperatures.

## Repository layout

| Path | Purpose |
| --- | --- |
| [`main.cpp`](main.cpp), [`HeatModule.cpp`](HeatModule.cpp) | Interactive console and heat module options |
| [`HeatSolver.cpp`](HeatSolver.cpp), [`TransientHeat.cpp`](TransientHeat.cpp) | Steady-state and transient numerical solvers |
| [`HeatAnimationHtml.cpp`](HeatAnimationHtml.cpp) | Interactive HTML export |
| [`MonteCarloPi.hpp`](MonteCarloPi.hpp), [`PrimeFinder.hpp`](PrimeFinder.hpp) | Original numerical modules |
| [`benchmarks/`](benchmarks/), [`tests/`](tests/) | Benchmark and CTest cases |
| [`docs/media/`](docs/media/) | Example maps, animations and console image |

## Roadmap

Planned modules include numerical integration, root finding and matrix
operations. Planned diagnostics include visual resource profiles and run
summaries for time, memory, precision and thread usage. Suggestions and bug
reports are welcome through issues.

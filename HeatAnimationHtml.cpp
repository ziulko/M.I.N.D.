#include "HeatAnimationHtml.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>
#include <stdexcept>

namespace heat {

void export_animation(const HeatAnimation& animation, const TransientOptions& options,
                      const std::filesystem::path& path) {
    const double cold = options.ambient_temperature;
    const double hot = std::ranges::max(animation.thermostats, {},
                                        &ThermostatNode::target_temperature).target_temperature;
    const double scale = std::isfinite(hot - cold) ? 1.0 : 0.5;
    const double range = hot * scale - cold * scale;
    const auto pixel = [&](std::size_t offset) {
        const double t = animation.temperatures[offset];
        if (!std::isfinite(t)) {
            throw std::runtime_error("The temperature exceeded the numeric range.");
        }
        return range == 0 ? 0u : static_cast<unsigned>(std::lround(255 *
            std::clamp((t * scale - cold * scale) / range, 0.0, 1.0)));
    };

    std::ofstream out(path);
    out.exceptions(std::ios::failbit | std::ios::badbit);
    out.imbue(std::locale::classic());
    out << std::setprecision(std::numeric_limits<double>::max_digits10);
    out << R"html(<!doctype html>
<html lang="pl">
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Przewodzenie ciepła w czasie</title>
<style>
  :root { color-scheme: dark; font-family: system-ui, sans-serif; background: #101623; color: #eef1f7; }
  body { margin: 0; }
  main { width: min(94vw, 40rem); margin: 2rem auto; }
  h1 { font-size: clamp(1.25rem, 4vw, 1.8rem); margin: 0 0 0.7rem; }
  p { color: #bdc9dc; margin: 0.65rem 0; }
  canvas { display: block; width: 100%; height: auto; border: 1px solid #49566b; border-radius: 0.45rem; }
  .scale { height: 0.6rem; margin-top: 0.85rem; border-radius: 1rem;
           background: linear-gradient(90deg, #182f64, #187e98, #da7052, #fff2a1); }
  .row { display: flex; justify-content: space-between; align-items: center; gap: 0.8rem; }
  .controls { margin-top: 0.8rem; }
  button { font: inherit; padding: 0.45rem 0.8rem; border-radius: 0.35rem; cursor: pointer; }
  input { min-width: 0; flex: 1; }
  output { font-variant-numeric: tabular-nums; white-space: nowrap; }
</style>
<main>
  <h1>Przewodzenie ciepła w czasie</h1>
  <p id="properties"></p>
  <canvas id="plate" width="640" height="640" aria-label="Mapa temperatury płytki"></canvas>
  <div class="scale" aria-hidden="true"></div>
  <div class="row"><span id="cold"></span><span id="hot"></span></div>
  <div class="row controls">
    <button id="play" type="button">Odtwórz</button>
    <input id="timeline" type="range" min="0" value="0" aria-label="Czas modelu">
    <output id="time" for="timeline"></output>
  </div>
  <p id="heaters"></p>
</main>
<script>
)html";
    out << "const width=" << animation.width << ", frameSeconds=" << animation.frame_seconds
        << ", duration=" << options.duration_seconds << ", warmup=" << options.warmup_seconds
        << ", low=" << cold << ", high=" << hot << ", side=" << options.side_metres
        << ", diffusivity=" << animation.diffusivity << ";\n"
        << "const edges='"
        << (options.edges == EdgeCondition::insulated ? "Krawędzie izolowane" : "Krawędzie w stałej temperaturze")
        << "';\n";
    out << "const thermostats=[";
    for (const auto& thermostat : animation.thermostats) {
        out << '[' << thermostat.index << ',' << thermostat.target_temperature << "],";
    }
    out << "];\nconst frames=[\n";
    constexpr char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    const std::size_t nodes = animation.width * animation.width;
    for (std::size_t start = 0; start < animation.temperatures.size(); start += nodes) {
        const std::size_t end = start + nodes;
        out << '"';
        for (std::size_t i = start; i < end; i += 3) {
            const unsigned a = pixel(i);
            const unsigned b = i + 1 < end ? pixel(i + 1) : 0;
            const unsigned c = i + 2 < end ? pixel(i + 2) : 0;
            out << alphabet[a >> 2] << alphabet[((a & 3) << 4) | (b >> 4)]
                << (i + 1 < end ? alphabet[((b & 15) << 2) | (c >> 6)] : '=')
                << (i + 2 < end ? alphabet[c & 63] : '=');
        }
        out << "\",\n";
    }
    out << R"html(];
const get = id => document.getElementById(id);
const canvas = get('plate');
const view = canvas.getContext('2d');
const pixels = document.createElement('canvas');
pixels.width = pixels.height = width;
const raster = pixels.getContext('2d');
const image = raster.createImageData(width, width);
const palette = Array.from({length: 256}, (_, value) => {
  const stops = [[24, 47, 100], [24, 126, 152], [218, 112, 82], [255, 242, 161]];
  const at = value * 3 / 255;
  const i = Math.min(2, Math.floor(at));
  return stops[i].map((c, channel) => Math.round(c + (stops[i + 1][channel] - c) * (at - i)));
});
const timeline = get('timeline');
const play = get('play');
const last = frames.length - 1;
const number = new Intl.NumberFormat('pl', {maximumFractionDigits: 2});
timeline.max = last;
get('properties').textContent = `Bok płytki ${number.format(side)} m · Dyfuzyjność ${diffusivity.toExponential(3)} m²/s · ${edges}`;
get('cold').textContent = `${number.format(low)}°C`;
get('hot').textContent = `${number.format(high)}°C`;
const cell = canvas.width / width;

function draw(frame) {
  const data = atob(frames[frame]);
  for (let y = 0; y < width; ++y) {
    for (let x = 0; x < width; ++x) {
      const source = (width - 1 - y) * width + x;
      const i = 4 * (y * width + x);
      image.data.set(palette[data.charCodeAt(source)], i);
      image.data[i + 3] = 255;
    }
  }
  raster.putImageData(image, 0, 0);
  view.drawImage(pixels, 0, 0, canvas.width, canvas.height);
  view.strokeStyle = '#ffffff';
  view.lineWidth = 1.5;
  for (const [index] of thermostats) {
    const x = index % width;
    const y = width - 1 - Math.floor(index / width);
    view.beginPath();
    view.arc((x + 0.5) * cell, (y + 0.5) * cell, Math.max(3, cell / 2), 0, 2 * Math.PI);
    view.stroke();
  }
  const seconds = frame === last ? duration : frame * frameSeconds;
  const progress = Math.min(seconds / warmup, 1);
  get('time').textContent = `t = ${number.format(seconds)} s`;
  get('heaters').textContent = `Grzejniki · ${thermostats.map(([, target]) =>
    `${number.format((1 - progress) * low + progress * target)} / ${number.format(target)}°C`).join(' · ')}`;
  timeline.value = frame;
}

let request = 0;
function pause() {
  cancelAnimationFrame(request);
  request = 0;
  play.textContent = 'Odtwórz';
}
play.addEventListener('click', () => {
  if (request) {
    pause();
    return;
  }
  const initial = Number(timeline.value) === last ? 0 : Number(timeline.value);
  let previous = -1;
  const start = performance.now();
  play.textContent = 'Wstrzymaj';
  function tick(now) {
    const frame = Math.min(last, initial + Math.floor((now - start) * last / 8000));
    if (frame !== previous) {
      draw(frame);
      previous = frame;
    }
    if (frame === last) pause();
    else request = requestAnimationFrame(tick);
  }
  request = requestAnimationFrame(tick);
});
timeline.addEventListener('input', () => {
  pause();
  draw(Number(timeline.value));
});
draw(0);
</script>
</html>
)html";
    out.close();
}

} // namespace heat

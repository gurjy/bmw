# BMW M4 2021 — PBR Renderer with Dynamic Sunset

A real-time physically-based renderer for the BMW M4 2021 model written in C using [raylib 6.0](https://github.com/raysan5/raylib). Features a procedural atmospheric sunset sky that the car paint reflects in real time (IBL), with multiple factory paint colors selectable at runtime.

![BMW M4 PBR](https://img.shields.io/badge/renderer-PBR-blue) ![language](https://img.shields.io/badge/language-C-orange) ![raylib](https://img.shields.io/badge/raylib-6.0-green)

---

## ✨ Features

- **Full PBR Pipeline** — Cook-Torrance BRDF with GGX normal distribution, Smith geometry, Schlick Fresnel
- **Clearcoat Layer** — Second specular lobe for realistic automotive paint depth
- **Analytic IBL** — Car body reflects the procedural sky in real time (no pre-baked cubemaps)
- **Procedural Sunset Sky** — Physics-based atmospheric scattering:
  - Rayleigh scattering (blue zenith)
  - Mie scattering (warm horizon, sun glow)
  - Solar disk with angular falloff
  - Star field at night
  - Smooth day → sunset → night cycle
- **Real GLB Materials** — 57 PBR materials extracted from the glTF 2.0 file (metallic, roughness, clearcoat, emissive, alpha mode)
- **Per-Mesh Rendering** — Each of the 202 meshes uses its correct material (not just `materials[0]`)
- **5 Factory Paint Colors** — Switch at runtime (keys 1–5):
  1. Carbon Black
  2. Marina Bay Blue (default)
  3. Frozen Silver
  4. San Marino Red
  5. Sunset Orange
- **Realistic Car Physics** — Drag, roll resistance, bicycle steering model, handbrake drift
- **3 Camera Modes** — FOLLOW (chase cam), ORBITAL (mouse orbit), FREE FLY (free camera) — switch with TAB
- **Procedural Road** — Infinite asphalt plane that follows the car
- **Cross-Platform** — Uses FetchContent for automatic raylib dependency management
- **No External Dependencies** — All shaders inline, single C file + headers

---

## 🎮 Controls

| Key / Action | Effect |
|--------------|--------|
| `W` / `↑` | Accelerate |
| `S` / `↓` | Brake / Reverse |
| `A` / `←` | Steer left |
| `D` / `→` | Steer right |
| `SPACE` | Handbrake (drift) |
| `1` – `5` | Switch paint color |
| `TAB` | Switch camera mode (FOLLOW → ORBITAL → FREE) |
| Mouse drag | Orbit camera (ORBITAL mode) / Look around (FREE mode) |
| Scroll wheel | Zoom (ORBITAL/FOLLOW) / FOV (FREE) |
| `SHIFT` | Speed boost (FREE mode) |
| `Q` / `E` | Up / Down (FREE mode) |
| `ESC` | Quit |

---

## 📦 Build

### Prerequisites
- **C compiler** (MinGW-w64 / MSVC / GCC / Clang)
- **CMake** ≥ 3.15
- **Git** (for FetchContent to download raylib)

### Build Commands
```bash
cd bmw-m4-pbr
cmake -B build
cmake --build build --config Release
```

The executable appears at `build/bmw_m4_app.exe` (Windows) or `build/bmw_m4_app` (Linux/macOS).

### Assets
The `assets/` folder (containing `bmw_m4.glb` and textures) is automatically copied to the build directory during compilation. For distribution, the assets folder must be alongside the executable.

---

## 📦 Release / Distribution

### GitHub Releases (Recommended)
Pre-built packages are available on the [Releases](https://github.com/gurjy/bmw-m4-pbr/releases) page. Download the ZIP for your platform, extract, and run.

### Creating a Release
```bash
# Tag a new version (increments patch by default)
git tag -a v1.0.0 -m "Release v1.0.0"
git push origin v1.0.0

# GitHub Actions will build and upload artifacts automatically
```

### CPack (Local Packaging)
```bash
cd build
cpack -G ZIP
```
Creates `bmw_m4_app-<version>-<platform>-<arch>.zip` with executable + assets.

---

## 🏗 Project Structure

```
.
├── assets/
│   ├── bmw_m4.glb           # Source model (glTF 2.0 binary)
│   └── textures/            # 18 RGB textures (albedo/emissive)
├── src/
│   ├── main.c               # Renderer (~600 lines, self-contained)
│   ├── win32_error.c        # Windows error dialog for missing assets
│   ├── matdata.h            # 57 PBR materials from GLB (generated)
│   ├── mattex.h             # Material → texture index map (generated)
│   ├── version.h.in         # Version template (CMake)
│   └── meshmat.h.tmp        # Mesh → material index (generated)
├── gen_matdata.py           # Extract PBR params from GLB → matdata.h
├── gen_mattex.py            # Extract texture indices → mattex.h
├── gen_meshmat.py           # Extract mesh→material order → meshmat.h
├── CMakeLists.txt
├── .gitignore
└── README.md
```

---

## 🔬 Technical Details

### PBR Shader (`pbrVS` / `pbrFS` in `main.c`)
- **BRDF**: Cook-Torrance with GGX NDF, Smith-GGX geometry, Schlick Fresnel
- **Clearcoat**: Thin-film approximation with separate roughness
- **IBL**: Single `SkyColor()` call for reflection + diffuse ambient
- **Tone mapping**: Reinhard-ish `x/(x+1)` + gamma 2.2
- **No texture slots for cubemap** — sky is a pure GLSL function shared with sky dome

### Sky Model (`SkyColor()` in GLSL)
```glsl
vec3 SkyColor(vec3 viewDir, vec3 sunDir) {
    // Rayleigh (zenith) + Mie (horizon/sun) + solar disk + stars
    // Driven by sunDir.y (elevation) — fully analytic, no textures
}
```
- Sun elevation drives color temperature, horizon warmth, disk intensity
- Stars fade in when `sunDir.y < -0.08`

### Material Pipeline
1. `gen_matdata.py` reads `assets/bmw_m4.glb` → `src/matdata.h` (57 `GMat` structs)
2. `gen_mattex.py` reads texture indices → `src/mattex.h`
3. `gen_meshmat.py` reads primitive order → `src/meshmat.h.tmp`
4. `main.c` includes headers and uploads per-material uniforms before each `DrawMesh()`

### Camera System
- **FOLLOW**: Spring-damped chase camera behind car, adjustable distance (scroll wheel)
- **ORBITAL**: Mouse orbit around car, zoom with scroll wheel
- **FREE**: WASD+QE movement, mouse look, SHIFT for speed

### Physics Model
- Bicycle model steering: `angularVel = speed * tan(steerAngle) / wheelbase`
- Drag force: `F_drag = -C_d * v * |v|`
- Rolling resistance: `F_roll = -C_rr * v`
- Handbrake: Additional rear braking force for drifting

---

## 📸 Screenshots

*(Add your own screenshots here — the app renders at 1280×720 by default)*

---

## 🚀 Release / Binary

Pre-built Windows binaries are available on the [Releases](https://github.com/gurjy/bmw-m4-pbr/releases) page. Download `bmw_m4_app-<version>-Windows-x86_64.zip`, extract, and run `bmw_m4_app.exe`.

---

## 📄 License

MIT License — free to use, modify, and distribute.

---

## 🙏 Credits

- **Model**: BMW M4 2021 (glTF 2.0)
- **Renderer**: raylib 6.0 by @raysan5
- **Atmospheric scattering**: Simplified Hosek/Wilkie model
- **PBR reference**: "Real-Time Rendering, 4th Ed.", Karis (2013), Lagarde (2014)
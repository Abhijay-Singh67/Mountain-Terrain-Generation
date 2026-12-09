# Procedural Terrain Generation & Erosion

A C++ and OpenGL project that starts with noise-generated terrain and reshapes it using hydraulic and thermal erosion.

![Shaded terrain from an erosion experiment](<ThermalErrodedTerrain.png>)

I had worked with OpenGL before, but terrain generation was new to me. I wanted to go beyond making a landscape out of noise and understand how simple rules for moving water and sediment could change its shape. This project grew from a basic Perlin terrain into an erosion demo with a fly camera, comparison modes, and an interactive replay of the terrain changes.

The terrain-generation and erosion algorithms are implemented in the project rather than delegated to a terrain library. OpenGL handles the visualization, while the terrain calculations run on the CPU.

## What it does

- Generates a heightfield using custom 2D Perlin noise and multiple noise octaves.
- Shapes the initial landscape with ridge folding, a radial falloff, and nonlinear height adjustments.
- Applies particle-based hydraulic erosion, including sediment pickup, transport, deposition, and evaporation.
- Applies thermal erosion to redistribute material from slopes above a talus-angle threshold.
- Lets you switch between the original terrain, hydraulic-only result, combined result, and erosion replay.
- Includes shaded and wireframe views, keyboard-controlled playback, a small custom HUD, and PNG screenshots.

**A note on the replay:** the source version computes the erosion before entering the render loop, records the changes, and then plays them back interactively. “Live Replay” refers to watching those recorded changes—not solving a fluid simulation in real time.

## From noise to eroded terrain

These screenshots show stages and experiments from development. They use different terrain generations and viewpoints, so they are a visual walkthrough rather than a matched before-and-after measurement.

### Starting with Perlin noise

The first step was getting a smooth heightfield onto the screen. Each grid point becomes a vertex, with its height sampled from the noise function.

![Perlin terrain in wireframe](<Perlin_Terrain.png>)

### Adding detail with fBm

Combining noise at different scales adds smaller hills and surface variation on top of the larger features. The wireframe makes the difference in detail easy to see.

![Multi-octave terrain in wireframe](<FractalBrownianTerrain.png>)

### Hydraulic erosion

Droplets reshape the surface by removing material and depositing it elsewhere. These views show one of the hydraulic erosion results, both shaded and as a mesh.

![Hydraulically eroded terrain](<ErrodedTerrain.png>)

![Hydraulically eroded terrain in wireframe](<Erroded_Wireframe.png>)

### Thermal erosion

Thermal relaxation adds another way of changing the landscape: material moves away from slopes that are too steep under the chosen talus rule. The screenshot at the top shows a shaded erosion experiment; this view exposes the underlying mesh.

![Terrain from a thermal erosion experiment in wireframe](<ThermalErrodedWireframe.png>)

<details>
<summary>More wireframe experiments</summary>

These additional captures show the terrain mesh during development. Their exact settings are not stored with the images.

![Additional terrain wireframe experiment](<screenshot_20261208_234518.png>)

![Additional erosion wireframe experiment](<screenshot_20261209_151015.png>)

</details>

## How it works

### Terrain generation

The noise implementation in [perlin.h](<src/perlin.h>) uses a shuffled permutation table, eight gradient directions, corner dot products, and the quintic fade function to blend smoothly between lattice cells.

The current generator combines **five octaves**, doubling the frequency and halving the amplitude at each octave. The sum is normalized by its accumulated amplitude. On top of that, the lowest-frequency octave is ridge-folded, a Gaussian-style radial envelope emphasizes the center of the range, and a nonlinear height mapping adjusts the balance between peaks and valleys.

The viewer calls the un-eroded mode **“Raw Perlin,”** but in the current version it shows this shaped, multi-octave terrain—not just a single octave.

### Hydraulic erosion

Each droplet tracks its position, direction, speed, water, and carried sediment. Bilinear interpolation provides the height and gradient between grid vertices. The droplet follows a downhill direction blended with inertia and moves one grid unit per path step.

Its sediment capacity depends on the height drop, speed, and remaining water. If it has spare capacity, it removes material using a weighted circular brush. If it carries too much sediment, or moves uphill, it deposits material across the four surrounding vertices. Speed responds to the height change, and water decreases through evaporation.

The brush spreads removal over several nodes instead of digging into just one vertex. This is a practical erosion model for procedural terrain, not a calibrated hydrology solver.

### Thermal erosion

The thermal pass checks the **eight neighboring nodes** around each point. A transfer is triggered when the height difference exceeds `tan(talusAngle) × neighborDistance`, with diagonal neighbors using their longer distance.

Material is distributed in proportion to each neighbor's excess slope. Each iteration reads the old heights and accumulates changes into a separate copy, avoiding a left-to-right update bias. In the current pipeline, thermal erosion runs **after** the hydraulic pass.

Both erosion models and the bake/replay code live in [erosion.h](<src/erosion.h>).

### Rendering and playback

The heightfield is rendered as an indexed triangle mesh. Vertex normals are calculated by accumulating neighboring unit face normals and normalizing the result. During replay, changed heights and recalculated normals are uploaded to a dynamic vertex buffer.

The [fragment shader](<src/shader.fs>) blends grass and rock colors using elevation and slope, then adds warm directional lighting, cool fill, and a subtle Blinn–Phong-style highlight on rocky faces. The terrain colors are procedural; they do not come from image textures.

The custom [HUD](<src/hud.h>) uses a small bitmap-font atlas to display the current mode, replay status, speed, and controls.

## Current settings

| Setting | Default |
| --- | --- |
| Heightfield | 256 × 256 nodes, unit spacing |
| Mesh | 65,536 vertices / 130,050 triangles |
| Noise | 5 octaves, base frequency 0.014 |
| Height shaping | Base height 12, intensity 34 |
| Hydraulic pass | 60,000 droplets, up to 96 steps each |
| Erosion brush radius | 3 grid units |
| Thermal pass | 35 iterations, 32° talus angle |
| Hydraulic replay rate | 25,000 recorded transfer events per second at 1× |

Generator settings and pass counts are set in [main.cpp](<src/main.cpp>); erosion coefficients are in [erosion.h](<src/erosion.h>). Changing these requires rebuilding. The playback speed is adjustable while running; it changes how quickly the recording is shown, not the erosion parameters.

## Controls

| Input | Action |
| --- | --- |
| **W / A / S / D** | Move the fly camera |
| **Mouse** | Look around |
| **Mouse wheel** | Adjust field of view |
| **E** | Cycle replay → hydraulic + thermal → hydraulic only → initial terrain |
| **Space** | Pause or resume replay |
| **Up / Down** | Increase or decrease replay speed |
| **R** | Rewind the current replay |
| **Z** | Toggle wireframe |
| **H** | Show or hide the controls legend |
| **P** | Save a timestamped PNG screenshot |
| **Escape** | Exit |

Replay advances only while its mode is selected. Switching to a comparison view preserves its position. Reset rewinds the recording without generating a new landscape or resetting the camera, playback speed, or pause state.

## Building and running

The supplied build setup targets **Windows with MinGW-w64**, a C++17 compiler, and a GPU/driver supporting **OpenGL 3.3 core**. GLFW, GLAD, and GLM are included in the source package.

Run these commands in PowerShell from the project folder containing `src`, `include`, and `lib`:

```powershell
New-Item -ItemType Directory -Force build | Out-Null

g++ -std=c++17 -O2 -Iinclude -Llib src/main.cpp src/stb_image.cpp src/glad.c -lglfw3 -lgdi32 -lopengl32 -o build/main.exe

.\build\main.exe
```

If `g++` is not on your PATH, use the full path to your MinGW compiler. The bundled GLFW libraries need to match your compiler architecture. VS Code users can also use the included build task and launch configuration; ensure the compiler uses C++17 or newer.

**Keep the working directory at the project root.** The shader paths are relative to it. Startup also writes or overwrites `terrain_bake.erode` there, and screenshots are saved there. There can be a noticeable delay before the viewer becomes interactive because the source version generates and bakes the entire erosion sequence first.

A separate Windows demo package contains `TerrainErosion.exe`, the shaders, and a bake recording. To try that package, extract it and launch the executable from its own folder, keeping those files together.

## Project layout

```text
src/
├── main.cpp          # Terrain generation, mesh setup, controls, render loop
├── perlin.h          # Custom 2D gradient noise
├── erosion.h         # Hydraulic/thermal erosion and binary replay
├── camera.h          # Fly camera
├── shader.h          # Shader loading, compilation, and uniforms
├── shader.vs         # Position and normal transformations
├── shader.fs         # Terrain palette and lighting
├── hud.h             # Bitmap text and overlay panels
├── glad.c            # OpenGL function loader
├── stb_image.cpp     # Screenshot writer implementation
└── stb_image_write.h
include/              # Dependency headers
lib/                  # Bundled Windows GLFW libraries
```

## Scope and possible next steps

This is a graphics and terrain-generation experiment, not a full water simulation. There is no persistent water-depth field, lake filling, visible droplet trails, or GPU compute erosion in this version. The heightfield representation also rules out caves and overhangs.

Terrain generation and droplet spawning use random seeds on each launch. The bake stores transfer events and thermal deltas, but not the original terrain or RNG state, so it is not a self-contained save file. Replay is intended for visualization rather than guaranteed exact reconstruction of the computed result. The hydraulic boundary handling can also discard remaining sediment near the edges; strict material conservation is not currently enforced across the whole run. Thermal playback currently applies one recorded iteration per eligible render frame.

Useful extensions would be fixed-seed presets, runtime parameter controls, stronger replay validation and save metadata, and moving suitable passes to compute shaders. For now, the focus is on understanding the terrain changes and being able to inspect the result from different stages and angles.

## References and dependencies

- [LearnOpenGL](https://learnopengl.com/) — OpenGL rendering, camera, shader, and lighting foundations.
- [GLFW](https://www.glfw.org/) — Window/context creation and input.
- [GLAD](https://glad.dav1d.de/) — OpenGL function loading.
- [GLM](https://github.com/g-truc/glm) — Vector and matrix math.
- [stb_image_write](https://github.com/nothings/stb) — PNG screenshot output.

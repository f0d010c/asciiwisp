<div align="center">
  <img src="assets/readme/asciiwisp.png" width="72" alt="AsciiWisp icon">
  <h1>AsciiWisp</h1>
  <p><strong>A native procedural ASCII wallpaper engine for Windows.</strong></p>
  <p><a href="https://github.com/f0d010c/asciiwisp/releases/latest"><strong>Download for Windows</strong></a></p>
  <p>
    <img src="assets/readme/c17.svg" alt="C17" height="28">
    <img src="assets/readme/opengl.svg" alt="OpenGL 3.3" height="28">
    <img src="assets/readme/glsl.svg" alt="GLSL" height="28">
    <img src="assets/readme/d3d11.svg" alt="Direct3D 11" height="28">
    <img src="assets/readme/win32.svg" alt="Win32" height="28">
  </p>
  <p>
    <a href="#scenes">Scenes</a> ·
    <a href="#getting-started">Getting started</a> ·
    <a href="#customization">Customization</a> ·
    <a href="#performance">Performance</a> ·
    <a href="#architecture">Architecture</a>
  </p>
  <img src="assets/readme/whispering-grove.webp" width="100%" alt="Animation of a glowing procedural ASCII tree swaying in the wind, with falling leaves and twinkling stars">
</div>

AsciiWisp generates animated environments directly on the Windows desktop, behind the desktop icons. Every scene is built from ASCII glyphs, mathematical functions, seeded procedural generation and GPU shaders. Trees sway in the wind, galaxies rotate, oceans roll and auroras move in real time.

The engine is written in C17 from the ground up, with an emphasis on efficient resource use and practical graphics and systems programming.

## Scenes

Every scene can be regenerated with a new seed. Saved seeds let you return to your favorite variations.

<table>
  <tr>
    <td width="50%" valign="top">
      <img src="assets/readme/whispering-grove.png" width="100%" alt="Whispering Grove"><br>
      <strong>Whispering Grove</strong><br>
      Branching trees, luminous foliage, falling leaves, fireflies and changing seasons.
    </td>
    <td width="50%" valign="top">
      <img src="assets/readme/spiral-night.png" width="100%" alt="Spiral Night"><br>
      <strong>Spiral Night</strong><br>
      Rotating spiral arms, dark dust lanes and a luminous galactic core.
    </td>
  </tr>
  <tr>
    <td valign="top">
      <img src="assets/readme/tempest-sea.png" width="100%" alt="Tempest Sea"><br>
      <strong>Tempest Sea</strong><br>
      Rolling waves, rain and intermittent lightning.
    </td>
    <td valign="top">
      <img src="assets/readme/midnight-metropolis.png" width="100%" alt="Midnight Metropolis"><br>
      <strong>Midnight Metropolis</strong><br>
      Neon skyscrapers, falling rain and shimmering reflections.
    </td>
  </tr>
  <tr>
    <td valign="top">
      <img src="assets/readme/veil-nebula.png" width="100%" alt="Veil Nebula"><br>
      <strong>Veil Nebula</strong><br>
      Flowing stellar gas clouds and a scattered field of stars.
    </td>
    <td valign="top">
      <img src="assets/readme/ember-caldera.png" width="100%" alt="Ember Caldera"><br>
      <strong>Ember Caldera</strong><br>
      Volcanic terrain, radiant lava and drifting embers.
    </td>
  </tr>
  <tr>
    <td valign="top">
      <img src="assets/readme/polar-lights.png" width="100%" alt="Polar Lights"><br>
      <strong>Polar Lights</strong><br>
      Animated aurora ribbons, mountain silhouettes and a reflective lake.
    </td>
    <td valign="top">
      <img src="assets/readme/sakura-bloom.png" width="100%" alt="Sakura Bloom"><br>
      <strong>Sakura Bloom</strong><br>
      A broad cherry blossom canopy, drifting pink petals and soft spring light.
    </td>
  </tr>
</table>

<sub>All screenshots are captured from AsciiWisp's renderer.</sub>

## Getting started

### Download

Download the Windows x64 setup executable from the [latest release](https://github.com/f0d010c/asciiwisp/releases/latest) and run it. The installer includes both renderers, adds a Start menu shortcut and installs AsciiWisp for your Windows account. Administrator privileges and a separate Visual C++ runtime installation are unnecessary.

A portable ZIP is also available. Extract the entire archive to a writable folder and run `AsciiWisp.exe`. Keep `AsciiWispD3D11.exe` in the same folder to enable renderer switching.

Windows 10 or 11 and an OpenGL 3.3 or Direct3D 11-compatible graphics driver are required. If the wallpaper flickers with OpenGL, select Direct3D 11 in Settings.

Release executables are unsigned, so Windows SmartScreen may show a prompt. To uninstall the installed version, use Windows Settings > Apps. Local settings, seed history and presets are retained.

### Prerequisites for building from source

| Requirement | Purpose |
| --- | --- |
| Windows 10 or 11 | Win32 desktop and tray integration |
| OpenGL 3.3 or Direct3D 11-compatible graphics driver | GPU rendering |
| Visual Studio 2022 Build Tools | MSVC C17 compiler and Windows SDK |
| CMake 3.21+ and Git | Build configuration and dependency retrieval |

GLFW is fetched by CMake at a pinned version. The generated GLAD loader is already included in the repository.

### Build and launch

Open PowerShell in your desired project directory.

~~~powershell
git clone https://github.com/f0d010c/asciiwisp.git
cd asciiwisp
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --parallel
.\build\Release\AsciiWisp.exe --wallpaper
~~~

AsciiWisp attaches to the primary desktop behind its icons and adds a golden tree icon to the system tray.

The build produces a second executable, `AsciiWispD3D11.exe`, for the same scenes and settings using the Direct3D 11 renderer. With both executables in the same folder, choose **Renderer** in Settings or the tray menu. AsciiWisp restarts with the selected renderer and remembers the selection for future launches.

Existing installations can reuse their `settings.ini`, `seed_history.txt` and `presets` directory alongside the new executables.

You can also select a renderer when launching from the command line.

~~~powershell
.\build\Release\AsciiWisp.exe --stop
.\build\Release\AsciiWisp.exe --wallpaper --renderer=d3d11
# For OpenGL, use --renderer=opengl instead.
~~~

| Action | How |
| --- | --- |
| Open settings | Left-click the tray icon |
| Quick controls | Right-click the tray icon |
| See the wallpaper in a window | Run with `--preview` |
| Open settings from preview | Press F1 |
| Exit | Right-click the tray icon and select Exit wallpaper, or press Ctrl+Alt+Shift+G |

The executable also supports these commands.

~~~powershell
.\build\Release\AsciiWisp.exe --settings
.\build\Release\AsciiWisp.exe --preview
.\build\Release\AsciiWisp.exe --stop
~~~

## Customization

The native dark settings panel applies changes live. Use the optional preview to see your adjustments in a separate window.

- **Appearance** — scene selection, character density, brightness and glyph glow.
- **Motion** — scene-specific movement speed and cursor influence.
- **Whispering Grove** — palettes and an automatic seasonal color cycle. Sakura Bloom has a dedicated cherry blossom palette.
- **Seeds** — regenerate scenes and revisit previously generated variations.
- **Performance** — visible and partial frame-rate limits.
- **Startup** — launch automatically with Windows.

### Static mode

Enable **Static mode** in Settings or use **Static wallpaper** in the tray menu to freeze the current frame. The engine stops animation updates and continuous rendering while retaining the scene in memory. Disable the toggle to resume from the same animation time during the current session.

Visual changes can still trigger a redraw while static.

### Presets

Select **Presets...** in Settings to save or load a named INI file. Presets contain the scene, visual settings, frame limits, pause state and each scene's remembered seed.

| File | Purpose |
| --- | --- |
| [current.ini](presets/current.ini) | Saved configuration snapshot |
| [Spiral night.ini](presets/Spiral%20night.ini) | Named galaxy preset |
| `settings.ini` | Automatically maintained local configuration |
| `seed_history.txt` | Local history of previously generated seeds |

The [presets directory](presets/) can be version-controlled or shared. The live configuration and seed history are kept alongside the executable. Importing a preset preserves existing seed history. Windows startup is a separate per-user preference.

## Performance

AsciiWisp adjusts its rendering rate to desktop visibility and monitor refresh rate. Its default targets are:

| Desktop state | Target |
| --- | ---: |
| Fully visible | Up to 180 FPS |
| Partially covered | 60 FPS |
| Fully covered | Suspended |
| Fullscreen application covering the desktop | Suspended |
| Monitor off or session locked | Suspended |
| System inactivity | Suspended |
| Static mode | 0 continuous FPS |

Frame limits are configurable and capped by the primary monitor's refresh rate. A 60 Hz laptop therefore needs at most 60 FPS of continuous rendering.

### Desktop benchmark

**Hardware** — Ryzen 7 5700X, Radeon RX 6650 XT, 2560 × 1440 at 180 Hz.

Measured the installed Release build of AsciiWisp 1.0.0, using Whispering Grove with the settings panel closed. Each mode was sampled approximately once per second for 15 samples.

| Metric | Animated | Static |
| --- | ---: | ---: |
| CPU utilization | 0.529% | 0.013% |
| GPU utilization (3D engine) | 5.794% | 0.004% |
| Working set (RAM) | 123.52 MiB | 123.86 MiB |
| Private committed memory | 125.32 MiB | 125.65 MiB |

CPU is normalized to total system processing capacity. GPU usage is the wallpaper process's Windows GPU engine utilization averaged over the samples. The animated sample included changes between the 180 and 60 FPS visibility targets. The static sample also included brief visibility changes. These measurements reflect actual desktop use, including adaptive frame-rate behavior.

Static mode nearly eliminates ongoing CPU and GPU work by retaining the scene and waiting for events. Memory remains allocated to support instant resumption. The original targets of under 2% GPU utilization and 50 MB RAM during animation still need optimization and hardware validation.

### Rendering strategy

- Instanced drawing of characters using a GDI-generated glyph texture atlas.
- Static scene data uploaded when generating a scene, with shared shader effects compiled for GLSL and HLSL.
- Frame parameters uploaded through one shared uniform layout on either graphics backend.
- A small streaming buffer for dynamic forest particles.
- Frame timing based on elapsed time and waitable timers.
- Optional live settings preview with its own graphics resources, released when disabled.

## Architecture

~~~mermaid
flowchart TD
    A["Application · main.c"] --> D["Desktop integration"]
    A --> S["Settings & presets"]
    A --> T["Frame scheduler"]
    A --> P["Native settings panel"]
    S --> G["Scene generation"]
    T --> U["Simulation & particles"]
    G --> R["ASCII renderer"]
    U --> R
    R --> GL["OpenGL 3.3 · GLSL"]
    R --> DX["Direct3D 11 · HLSL"]
    D --> T
    GL --> W["Windows desktop"]
    DX --> W
~~~

The source is grouped by responsibility. Headers sit alongside the implementation of each module.

```text
src/
  app/       Application lifecycle and settings preview
  config/    Settings, presets and seed history
  platform/  Windows desktop integration
  render/    GPU backends, shared rendering code and shaders
  scene/     Procedural environments and animation
  ui/        Settings window and tray menu
```

| Module | Responsibility |
| --- | --- |
| [main.c](src/app/main.c) | Application lifecycle, frame scheduling and profiling |
| [tray.c](src/ui/tray.c) | Tray icon, menu and commands |
| [preview.c](src/app/preview.c) | Live settings preview and its renderer lifecycle |
| [scene.c](src/scene/scene.c) | Forest and sakura generation, leaf and petal simulation, shared scene utilities |
| [environments.c](src/scene/environments.c) | The six additional procedural environments |
| [render_common.c](src/render/render_common.c) | Shared glyph atlas, frame uniforms and scene rebuilding |
| [shaders](src/render/shaders/) | Shared glyph animation and shading, with OpenGL and Direct3D entry points |
| [renderer.c](src/render/renderer.c) | OpenGL instanced rendering, uniform buffers and GPU resource lifetime |
| [renderer_d3d11.c](src/render/renderer_d3d11.c) | Direct3D 11 instanced rendering, constant buffers and GPU resource lifetime |
| [renderer_backend.c](src/render/renderer_backend.c) | Renderer selection, persistence and executable paths |
| [desktop.c](src/platform/desktop.c) | Explorer attachment, visibility detection and idle checks |
| [settings.c](src/config/settings.c) | Configuration, seed history and portable presets |
| [panel.c](src/ui/panel.c) | Native dark settings interface |

### Technology

C17 handles engine logic, memory and simulation. OpenGL 3.3 with GLSL and Direct3D 11 with HLSL are alternative rendering backends. GLFW creates windows and the OpenGL context, GLAD loads OpenGL functions, and Win32 integrates with Explorer and the operating system. GDI creates the glyph atlas.

## Development status

AsciiWisp currently supports eight procedural environments, desktop integration, live settings, presets, static mode and adaptive rendering. All eight scene generators have been rendered and inspected. Static mode has been verified to resume at the exact same simulation timestamp. Preset loading has been tested with valid and invalid files.

The current implementation targets the primary monitor. Explorer attachment depends on Windows shell behavior, and a standard preview window is available if desktop attachment fails. Both renderers have been tested on Windows, including an AMD laptop. Performance across different hardware remains an area for further testing.

Future work includes additional environments, broader display support and ongoing CPU, GPU and memory optimization.

## License

AsciiWisp is available under the [MIT license](LICENSE). See [third-party notices](licenses/README.md) for bundled dependencies.

## Building the Windows installer

After building the Release configuration using the commands above, compile `installer/AsciiWisp.iss` with Inno Setup 6.7.3 or later. The setup executable is generated in `build/dist/`.

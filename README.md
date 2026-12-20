# Glyphscape

A native, procedural ASCII wallpaper engine for Windows, written in C17 and OpenGL 3.3.

![Scene gallery](Scene%20Gallery.png)

## Scenes

- **Whispering Grove** — branching trees, glowing foliage, wind, falling leaves, fireflies and seasonal colors.
- **Spiral Night** — rotating spiral arms, dark dust lanes and a luminous galactic core in a fixed viewing plane.
- **Tempest Sea** — animated storm waves, rainfall and occasional lightning.
- **Midnight Metropolis** — neon buildings, rain and shimmering reflections.
- **Veil Nebula** — flowing stellar gas clouds and stars.
- **Ember Caldera** — volcanic terrain, glowing lava, ash and rising embers.
- **Polar Lights** — animated aurora ribbons, mountain silhouettes and a reflective lake.

## Build

Requires Windows, Visual Studio 2022 Build Tools with the C/C++ toolset and Windows SDK, CMake 3.21 or later, and Git. GLFW is fetched at a fixed release. The generated GLAD source is included.

    cmake -S . -B build -G "Visual Studio 17 2022" -A x64
    cmake --build build --config Release --parallel

The executable is build/Release/AsciiWallpaper.exe.

## Run

    .\build\Release\AsciiWallpaper.exe --wallpaper

Glyphscape attaches to the Explorer desktop layer. Left-click its golden tree tray icon to open the dark settings panel. Right-click for quick controls. The app supports an optional live preview and a persistent Static mode that pauses continuous rendering. Disabling Static mode resumes the same simulation in the current session.

    .\build\Release\AsciiWallpaper.exe --settings
    .\build\Release\AsciiWallpaper.exe --preview
    .\build\Release\AsciiWallpaper.exe --stop

Press F1 in preview mode to open Settings.

## Presets

Select **Presets...** in Settings, then **Save preset...** or **Load preset...**. Each named INI file contains the selected scene, seed, remembered seed per scene, visual settings, frame limits and pause state.

The app opens the repository's presets directory by default when running a development build. A standalone executable uses a presets directory alongside itself. The committed presets/current.ini is a snapshot of the owner's current configuration. Other named presets can be added to the same folder and committed when desired.

Local seed history remains in seed_history.txt beside the executable. Importing a preset preserves existing seed history and records its remembered seeds. Windows startup is a separate per-user preference.

## Configuration and performance

Glyphscape saves live configuration to settings.ini beside the executable. Generated builds, local state, diagnostics and machine-specific shortcuts are excluded from Git.

Visible rendering is capped at the primary monitor's refresh rate. Frame rates can be chosen from 30 to 180 FPS in Settings, with a separate partially covered target. Fully covered desktops, locked sessions, display power-off and inactivity suspend rendering. Static mode renders again when settings change or the desktop becomes visible.

The renderer uploads static glyph data once per scene and animates them with GLSL. Forest particles update a small streaming buffer. The optional settings preview has a separate context and releases its resources when disabled.

The primary Windows monitor is supported. Explorer desktop attachment relies on shell behavior and remains dependent on Windows versions. Preview mode is available if desktop attachment fails.

## Source structure

- src/main.c — application lifecycle, tray commands, frame scheduling and profiling.
- src/scene.c — procedural forest, leaf simulation, and common scene utilities.
- src/environments.c — six other procedural environments.
- src/renderer.c — GDI-generated ASCII atlas, instanced OpenGL rendering and shaders.
- src/desktop.c — Explorer attachment, desktop visibility and idle checks.
- src/settings.c — local configuration, seed history and portable presets.
- src/panel.c — native dark settings panel.
- assets/ — embedded multi-resolution application icon.
- external/glad/ — generated OpenGL loader.

## Validation

All seven scene generators were rendered and visually inspected. Static mode was verified to resume from exactly the same animation time, and preset saving and loading were tested against valid and invalid files.

On an RX 6650 XT and a 2560×1440, 180 Hz display, a previous 25-second preview sustained approximately 179.8 FPS and 0.39% CPU, with separate active GPU samples around 4.2–4.8% 3D utilization. The desktop process used approximately 140 MiB working set with Settings closed in a recent measurement. RAM and GPU usage depend on resolution and graphics drivers. The original 50 MB memory target remains unmet.

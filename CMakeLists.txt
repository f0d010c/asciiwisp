cmake_minimum_required(VERSION 3.21)
project(AsciiWisp VERSION 1.1.0 LANGUAGES C)
set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
# Keep the release portable on Windows without a separate Visual C++ runtime.
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    set(USE_MSVC_RUNTIME_LIBRARY_DLL OFF CACHE BOOL "Use MSVC runtime library DLL" FORCE)
endif()
include(FetchContent)
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_Declare(glfw GIT_REPOSITORY https://github.com/glfw/glfw.git GIT_TAG 3.5.1 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(glfw)
add_library(glad STATIC external/glad/src/gl.c)
target_include_directories(glad PUBLIC external/glad/include)
# Embed shader files at build time so both portable executables remain self-contained.
set(SHADER_DIR "${CMAKE_CURRENT_SOURCE_DIR}/src/render/shaders")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${SHADER_DIR}/frame.glsl"
    "${SHADER_DIR}/vertex_effects.glsl"
    "${SHADER_DIR}/fragment_effects.glsl"
    "${SHADER_DIR}/opengl.vert"
    "${SHADER_DIR}/opengl.frag"
    "${SHADER_DIR}/direct3d.hlsl")
file(READ "${SHADER_DIR}/frame.glsl" FRAME_FIELDS)
file(READ "${SHADER_DIR}/vertex_effects.glsl" VERTEX_EFFECTS)
file(READ "${SHADER_DIR}/fragment_effects.glsl" FRAGMENT_EFFECTS)
function(embed_shader variable filename)
    file(READ "${SHADER_DIR}/${filename}" source)
    string(REPLACE "#include \"frame.glsl\"" "${FRAME_FIELDS}" source "${source}")
    string(REPLACE "#include \"vertex_effects.glsl\"" "${VERTEX_EFFECTS}" source "${source}")
    string(REPLACE "#include \"fragment_effects.glsl\"" "${FRAGMENT_EFFECTS}" source "${source}")
    string(REPLACE "\r\n" "\n" source "${source}")
    string(REPLACE "\\" "\\\\" source "${source}")
    string(REPLACE "\"" "\\\"" source "${source}")
    string(REPLACE "\n" "\\n\"\n\"" source "${source}")
    set(${variable} "\"${source}\"" PARENT_SCOPE)
endfunction()
embed_shader(OPENGL_VERTEX opengl.vert)
embed_shader(OPENGL_FRAGMENT opengl.frag)
embed_shader(D3D_SHADER direct3d.hlsl)
configure_file("${SHADER_DIR}/embedded_shaders.h.in" generated/embedded_shaders.h @ONLY)

set(ASCIIWISP_SOURCES
    src/app/main.c
    src/app/preview.c
    src/ui/tray.c
    src/ui/panel.c
    src/render/render_common.c
    src/render/renderer_backend.c
    src/scene/scene.c
    src/scene/silverwood.c
    src/scene/design.c
    src/ui/library.c
    src/ui/gallery.c
    src/ui/thumbnail.c
    src/scene/environments.c
    src/platform/desktop.c
    src/config/settings.c
    assets/app.rc
)
add_executable(AsciiWisp WIN32 ${ASCIIWISP_SOURCES} src/render/renderer.c)
add_executable(AsciiWispD3D11 WIN32 ${ASCIIWISP_SOURCES} src/render/renderer_d3d11.c)
foreach(target AsciiWisp AsciiWispD3D11)
    target_include_directories(${target} PRIVATE src assets "${CMAKE_CURRENT_BINARY_DIR}/generated")
    target_link_libraries(${target} PRIVATE glfw gdi32 msimg32 user32 shell32 dwmapi wtsapi32 advapi32 psapi comctl32 uxtheme comdlg32 windowscodecs ole32)
    target_compile_definitions(${target} PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /wd4100)
    endif()
endforeach()
target_link_libraries(AsciiWisp PRIVATE glad)
target_compile_definitions(AsciiWispD3D11 PRIVATE ASCIIWISP_D3D11)
target_link_libraries(AsciiWispD3D11 PRIVATE d3d11 dxgi d3dcompiler dxguid)

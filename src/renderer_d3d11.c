#define COBJMACROS
#define GLFW_INCLUDE_NONE
#define GLFW_EXPOSE_NATIVE_WIN32
#include "renderer.h"
#include "render_common.h"
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <dxgi.h>
#include <limits.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

typedef struct D3DRendererState
{
    ID3D11Device *device;
    ID3D11DeviceContext *context;
    IDXGISwapChain *swap_chain;
    ID3D11RenderTargetView *target;
    ID3D11VertexShader *vertex_shader;
    ID3D11PixelShader *pixel_shader;
    ID3D11InputLayout *layout;
    ID3D11Buffer *constants;
    ID3D11Buffer *glyphs;
    ID3D11Buffer *particles;
    ID3D11ShaderResourceView *atlas;
    ID3D11SamplerState *sampler;
    ID3D11BlendState *blend;
    ID3D11RasterizerState *rasterizer;
    FILE *log;
} D3DRendererState;

_Static_assert(
    sizeof(RenderUniforms) == 64,
    "HLSL constant buffer layout must match RenderUniforms"
);

// The Direct3D shaders mirror the effects in the OpenGL renderer.
static const char *shader_source =
    "cbuffer Frame : register(b0)\n"
    "{\n"
    "    float2 resolution;\n"
    "    float2 cell;\n"
    "    float clockTime;\n"
    "    float wind;\n"
    "    float glow;\n"
    "    float brightness;\n"
    "    float2 mousePos;\n"
    "    float mouseStrength;\n"
    "    float seasonMix;\n"
    "    float3 seasonTint;\n"
    "    float padding;\n"
    "};\n"
    "\n"
    "Texture2D<float2> atlas : register(t0);\n"
    "SamplerState atlasSampler : register(s0);\n"
    "\n"
    "struct Input\n"
    "{\n"
    "    float3 positionGlyph : POSITION;\n"
    "    float4 tint : COLOR;\n"
    "    float2 kindPhase : TEXCOORD0;\n"
    "};\n"
    "\n"
    "struct Output\n"
    "{\n"
    "    float4 position : SV_Position;\n"
    "    float2 uv : TEXCOORD0;\n"
    "    float4 color : COLOR0;\n"
    "    nointerpolation float kind : TEXCOORD1;\n"
    "};\n"
    "\n"
    "static const float2 corners[4] = { float2(0, 0), float2(1, 0), float2(0, 1), float2(1, 1) };\n"
    "\n"
    "float wrap(float value, float period)\n"
    "{\n"
    "    return value - period * floor(value / period);\n"
    "}\n"
    "\n"
    "float2 rotateVector(float2 v, float c, float s)\n"
    "{\n"
    "    return float2(v.x * c - v.y * s, v.x * s + v.y * c);\n"
    "}\n"
    "\n"
    "Output vertex_main(Input input, uint vertex : SV_VertexID)\n"
    "{\n"
    "    Output output;\n"
    "    float2 corner = corners[vertex];\n"
    "    float2 pos = input.positionGlyph.xy;\n"
    "    float kind = input.kindPhase.x;\n"
    "    float phase = input.kindPhase.y;\n"
    "    float height = clamp(.875 - pos.y / resolution.y, 0.0, .8);\n"
    "    if (kind > .5 && kind < 2.5)\n"
    "    {\n"
    "        float gust =\n"
    "            sin(clockTime * .52 - pos.x / resolution.y * 5.7 + pos.y / resolution.y * 4.2) +\n"
    "            .45 * sin(clockTime * 1.1 - pos.x / resolution.y * 7.0);\n"
    "        pos.x += gust * height * height * resolution.y * .018 * wind;\n"
    "        float2 fromMouse = pos - mousePos;\n"
    "        float proximity = max(0.0, 1.0 - length(fromMouse) / (resolution.y * .14));\n"
    "        pos += fromMouse * proximity * proximity * mouseStrength * .035 * height;\n"
    "        if (kind > 1.5)\n"
    "            pos.y += sin(clockTime * 1.13 + phase) * .55 * wind;\n"
    "    }\n"
    "    float motionTime = clockTime * wind;\n"
    "    float normalizedY = pos.y / resolution.y;\n"
    "    if (kind == 7.0)\n"
    "    {\n"
    "        float travel =\n"
    "            sin(motionTime * 1.35 - pos.x / resolution.x * 12.0 + normalizedY * 23.0 + phase * .21);\n"
    "        pos.y += travel * cell.y * (.24 + .32 * normalizedY);\n"
    "        pos.x += sin(motionTime * .7 + phase) * cell.x * .14;\n"
    "    }\n"
    "    if (kind == 8.0)\n"
    "    {\n"
    "        float speed = .48 + .35 * (.5 + .5 * sin(phase));\n"
    "        pos.y = wrap(pos.y + motionTime * resolution.y * speed, resolution.y);\n"
    "        pos.x = wrap(pos.x - motionTime * resolution.y * (.025 + .015 * sin(phase)), resolution.x);\n"
    "    }\n"
    "    if (kind == 10.0 || kind == 16.0)\n"
    "    {\n"
    "        pos.x += sin(motionTime * .17 + pos.y / resolution.y * 5.7 + phase * .38) * cell.x * 1.20;\n"
    "        pos.y += sin(motionTime * .13 + phase + pos.x / resolution.x * 4.4) * cell.y * .60;\n"
    "    }\n"
    "    if (kind == 12.0)\n"
    "    {\n"
    "        pos.y = resolution.y * .14 + wrap(\n"
    "                                         pos.y - resolution.y * .14 -\n"
    "                                             motionTime * resolution.y * (.052 + .02 * sin(phase)),\n"
    "                                         resolution.y * .70\n"
    "                                     );\n"
    "        pos.x += sin(motionTime * .78 + phase + pos.y / resolution.y * 8.0) * resolution.y * .045;\n"
    "    }\n"
    "    if (kind == 13.0)\n"
    "    {\n"
    "        float ribbon = sin(motionTime * .36 - pos.x / resolution.x * 8.0 + phase * .16) +\n"
    "                       .40 * sin(motionTime * .68 + pos.x / resolution.x * 17.0);\n"
    "        pos.y += ribbon * resolution.y * .016;\n"
    "        pos.x += sin(motionTime * .19 + pos.y / resolution.y * 4.6) * cell.x * .9;\n"
    "    }\n"
    "    if (kind == 14.0)\n"
    "        pos.x += sin(motionTime * 1.3 + phase) * cell.x * .22;\n"
    "    if (kind == 17.0)\n"
    "    {\n"
    "        float angle = motionTime * .014;\n"
    "        float2 center = float2(resolution.x * .50, resolution.y * .50);\n"
    "        float c = cos(angle), s = sin(angle);\n"
    "        float2 fromCenter = pos - center;\n"
    "        float2 disk = float2(\n"
    "            dot(fromCenter, float2(.9781476, .2079117)),\n"
    "            dot(fromCenter, float2(-.2079117, .9781476)) * 1.90\n"
    "        );\n"
    "        disk = rotateVector(disk, c, s);\n"
    "        disk.y /= 1.90;\n"
    "        pos = center + rotateVector(disk, .9781476, .2079117);\n"
    "    }\n"
    "    if (kind == 7.0 || kind == 10.0 || kind == 13.0 || kind == 17.0)\n"
    "    {\n"
    "        float2 away = pos - mousePos;\n"
    "        float nearMouse = max(0.0, 1.0 - length(away) / (resolution.y * .12));\n"
    "        pos += away * nearMouse * nearMouse * mouseStrength * .05;\n"
    "    }\n"
    "    float2 scale = cell * float2(1.38, 1.35);\n"
    "    if (kind == 8.0)\n"
    "        scale *= float2(.90, 1.55);\n"
    "    float2 offset = (corner - .5) * scale;\n"
    "    if (kind > 3.5 && kind < 4.5)\n"
    "    {\n"
    "        float c = cos(phase), s = sin(phase);\n"
    "        offset = rotateVector(offset, c, s) * .91;\n"
    "    }\n"
    "    if (kind == 6.0 || kind == 12.0)\n"
    "        offset *= 1.5;\n"
    "    float2 pixel = pos + offset;\n"
    "    output.position =\n"
    "        float4(pixel.x / resolution.x * 2.0 - 1.0, 1.0 - pixel.y / resolution.y * 2.0, 0, 1);\n"
    "    float ch = clamp(input.positionGlyph.z - 32.0, 0.0, 95.0);\n"
    "    float2 tile = float2(wrap(ch, 16.0), floor(ch / 16.0));\n"
    "    output.uv = (tile + lerp(float2(.02, .02), float2(.98, .98), corner)) / float2(16.0, 6.0);\n"
    "    float4 color = input.tint;\n"
    "    if (kind > 1.5 && kind < 2.5)\n"
    "    {\n"
    "        color.a *= .93 + .07 * sin(clockTime * 1.1 + phase);\n"
    "        color.rgb *= .94 + .12 * sin(clockTime * .65 + phase * 2.3);\n"
    "    }\n"
    "    if ((kind > 1.5 && kind < 2.5) || (kind > 3.5 && kind < 4.5))\n"
    "    {\n"
    "        float lum = max(color.r, max(color.g, color.b));\n"
    "        color.rgb = lerp(color.rgb, seasonTint * lum, seasonMix);\n"
    "    }\n"
    "    if (kind > 2.5 && kind < 3.5)\n"
    "    {\n"
    "        float star = sin(clockTime * (.6 + .15 * sin(phase)) + phase);\n"
    "        color.a *= .58 + .42 * star * star;\n"
    "    }\n"
    "    if (kind == 7.0)\n"
    "    {\n"
    "        float crest = .5 + .5 * sin(motionTime * 1.4 + phase + pos.x / resolution.x * 15.0);\n"
    "        color.rgb *= .78 + .32 * crest;\n"
    "    }\n"
    "    if (kind == 8.0)\n"
    "        color.a *= .78 + .22 * sin(motionTime + phase);\n"
    "    if (kind == 9.0)\n"
    "        color.a *= .84 + .16 * abs(sin(clockTime * .67 + phase));\n"
    "    if (kind == 10.0 || kind == 16.0)\n"
    "        color.a *= .82 + .18 * sin(motionTime * .32 + phase);\n"
    "    if (kind == 11.0)\n"
    "    {\n"
    "        float heat = .66 + .34 * sin(motionTime * 2.7 - normalizedY * 21.0 + phase * .17);\n"
    "        color.rgb *= .78 + .32 * heat;\n"
    "        color.a *= .87 + .13 * heat;\n"
    "    }\n"
    "    if (kind == 12.0)\n"
    "    {\n"
    "        float y = pos.y / resolution.y;\n"
    "        color.a *= smoothstep(.14, .28, y) * (1.0 - smoothstep(.72, .84, y));\n"
    "        color.a *= .68 + .32 * abs(sin(clockTime * 2.3 + phase));\n"
    "    }\n"
    "    if (kind == 13.0)\n"
    "    {\n"
    "        float pulse =\n"
    "            .5 + .5 * sin(motionTime * .55 - pos.x / resolution.x * 10.0 + normalizedY * 8.0);\n"
    "        color.rgb *= .84 + .25 * pulse;\n"
    "        color.a *= .72 + .28 * pulse;\n"
    "    }\n"
    "    if (kind == 14.0)\n"
    "        color.a *= .71 + .29 * abs(sin(motionTime * 1.5 + phase));\n"
    "    if (kind == 15.0)\n"
    "    {\n"
    "        float flash = pow(max(0.0, sin(motionTime * .43 + .9)), 64.0);\n"
    "        color.a *= flash;\n"
    "    }\n"
    "    if (kind == 17.0)\n"
    "        color.a *= .86 + .14 * abs(sin(motionTime * .7 + phase));\n"
    "    output.color = color;\n"
    "    output.kind = kind;\n"
    "    return output;\n"
    "}\n"
    "\n"
    "float4 pixel_main(Output input) : SV_Target\n"
    "{\n"
    "    float2 mask = atlas.Sample(atlasSampler, input.uv);\n"
    "    float kind = input.kind;\n"
    "    float strength = kind == 6.0    ? 1.8\n"
    "                     : kind == 5.0  ? .25\n"
    "                     : kind == 8.0  ? .45\n"
    "                     : kind == 16.0 ? .46\n"
    "                     : kind == 15.0 ? 1.9\n"
    "                     : kind > 1.5   ? 1.12\n"
    "                                    : .42;\n"
    "    float opacity = saturate(mask.r + mask.g * glow * strength) * input.color.a;\n"
    "    float3 rgb = saturate(input.color.rgb * brightness * (.76 + .38 * mask.r));\n"
    "    return float4(rgb, opacity);\n"
    "}\n";

static bool checked(D3DRendererState *state, HRESULT result, const char *operation)
{
    if (SUCCEEDED(result))
    {
        return true;
    }
    if (state->log)
    {
        fprintf(state->log, "Direct3D 11 %s failed: 0x%08lX\n", operation, (unsigned long)result);
        fflush(state->log);
    }
    return false;
}

static ID3DBlob *compile_shader(D3DRendererState *state, const char *entry, const char *target)
{
    ID3DBlob *code = NULL, *errors = NULL;
    HRESULT result = D3DCompile(
        shader_source,
        strlen(shader_source),
        "AsciiWisp D3D11 shader",
        NULL,
        NULL,
        entry,
        target,
        D3DCOMPILE_ENABLE_STRICTNESS | D3DCOMPILE_OPTIMIZATION_LEVEL3,
        0,
        &code,
        &errors
    );
    if (errors)
    {
        if (state->log)
        {
            fprintf(state->log, "%s\n", (const char *)ID3D10Blob_GetBufferPointer(errors));
        }
        ID3D10Blob_Release(errors);
    }
    if (!checked(state, result, "shader compilation"))
    {
        if (code)
        {
            ID3D10Blob_Release(code);
        }
        return NULL;
    }
    return code;
}

static bool create_shaders(D3DRendererState *state)
{
    ID3DBlob *vs = compile_shader(state, "vertex_main", "vs_4_0");
    ID3DBlob *ps = compile_shader(state, "pixel_main", "ps_4_0");
    if (!vs || !ps)
    {
        if (vs)
        {
            ID3D10Blob_Release(vs);
        }
        if (ps)
        {
            ID3D10Blob_Release(ps);
        }
        return false;
    }
    D3D11_INPUT_ELEMENT_DESC layout[] = { { "POSITION",
                                            0,
                                            DXGI_FORMAT_R32G32B32_FLOAT,
                                            0,
                                            (UINT)offsetof(Glyph, x),
                                            D3D11_INPUT_PER_INSTANCE_DATA,
                                            1 },
                                          { "COLOR",
                                            0,
                                            DXGI_FORMAT_R32G32B32A32_FLOAT,
                                            0,
                                            (UINT)offsetof(Glyph, red),
                                            D3D11_INPUT_PER_INSTANCE_DATA,
                                            1 },
                                          { "TEXCOORD",
                                            0,
                                            DXGI_FORMAT_R32G32_FLOAT,
                                            0,
                                            (UINT)offsetof(Glyph, kind),
                                            D3D11_INPUT_PER_INSTANCE_DATA,
                                            1 } };
    bool ok = checked(
                  state,
                  ID3D11Device_CreateVertexShader(
                      state->device,
                      ID3D10Blob_GetBufferPointer(vs),
                      ID3D10Blob_GetBufferSize(vs),
                      NULL,
                      &state->vertex_shader
                  ),
                  "vertex shader"
              ) &&
              checked(
                  state,
                  ID3D11Device_CreatePixelShader(
                      state->device,
                      ID3D10Blob_GetBufferPointer(ps),
                      ID3D10Blob_GetBufferSize(ps),
                      NULL,
                      &state->pixel_shader
                  ),
                  "pixel shader"
              ) &&
              checked(
                  state,
                  ID3D11Device_CreateInputLayout(
                      state->device,
                      layout,
                      (UINT)(sizeof layout / sizeof layout[0]),
                      ID3D10Blob_GetBufferPointer(vs),
                      ID3D10Blob_GetBufferSize(vs),
                      &state->layout
                  ),
                  "input layout"
              );
    ID3D10Blob_Release(vs);
    ID3D10Blob_Release(ps);
    return ok;
}

static bool create_atlas(D3DRendererState *state)
{
    unsigned char *pixels = renderer_atlas_pixels();
    if (!pixels)
    {
        return false;
    }
    D3D11_TEXTURE2D_DESC desc = { 0 };
    desc.Width = ATLAS_W;
    desc.Height = ATLAS_H;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA data = { 0 };
    data.pSysMem = pixels;
    data.SysMemPitch = ATLAS_W * 2;
    ID3D11Texture2D *texture = NULL;
    HRESULT result = ID3D11Device_CreateTexture2D(state->device, &desc, &data, &texture);
    free(pixels);
    if (!checked(state, result, "glyph atlas"))
    {
        return false;
    }
    result = ID3D11Device_CreateShaderResourceView(
        state->device,
        (ID3D11Resource *)texture,
        NULL,
        &state->atlas
    );
    ID3D11Texture2D_Release(texture);
    return checked(state, result, "glyph atlas view");
}

static bool create_states(D3DRendererState *state)
{
    D3D11_BUFFER_DESC uniform_desc = { 0 };
    uniform_desc.ByteWidth = sizeof(RenderUniforms);
    uniform_desc.Usage = D3D11_USAGE_DEFAULT;
    uniform_desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    D3D11_SAMPLER_DESC sampler = { 0 };
    sampler.Filter = D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
    sampler.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler.ComparisonFunc = D3D11_COMPARISON_NEVER;
    sampler.MaxAnisotropy = 1;
    D3D11_BLEND_DESC blend = { 0 };
    blend.RenderTarget[0].BlendEnable = TRUE;
    blend.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
    blend.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    blend.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    blend.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_SRC_ALPHA;
    blend.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    blend.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    blend.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    D3D11_RASTERIZER_DESC rasterizer = { 0 };
    rasterizer.FillMode = D3D11_FILL_SOLID;
    rasterizer.CullMode = D3D11_CULL_NONE;
    rasterizer.DepthClipEnable = TRUE;
    return checked(
               state,
               ID3D11Device_CreateBuffer(state->device, &uniform_desc, NULL, &state->constants),
               "constants"
           ) &&
           checked(
               state,
               ID3D11Device_CreateSamplerState(state->device, &sampler, &state->sampler),
               "sampler"
           ) &&
           checked(
               state,
               ID3D11Device_CreateBlendState(state->device, &blend, &state->blend),
               "blend state"
           ) &&
           checked(
               state,
               ID3D11Device_CreateRasterizerState(state->device, &rasterizer, &state->rasterizer),
               "rasterizer state"
           );
}

static bool resize_target(D3DRendererState *state, int width, int height)
{
    ID3D11DeviceContext_OMSetRenderTargets(state->context, 0, NULL, NULL);
    if (state->target)
    {
        ID3D11RenderTargetView_Release(state->target);
        state->target = NULL;
    }
    if (!checked(
            state,
            IDXGISwapChain_ResizeBuffers(
                state->swap_chain,
                0,
                (UINT)width,
                (UINT)height,
                DXGI_FORMAT_UNKNOWN,
                0
            ),
            "resize"
        ))
    {
        return false;
    }
    ID3D11Texture2D *back_buffer = NULL;
    if (!checked(
            state,
            IDXGISwapChain_GetBuffer(
                state->swap_chain,
                0,
                &IID_ID3D11Texture2D,
                (void **)&back_buffer
            ),
            "back buffer"
        ))
    {
        return false;
    }
    HRESULT result = ID3D11Device_CreateRenderTargetView(
        state->device,
        (ID3D11Resource *)back_buffer,
        NULL,
        &state->target
    );
    ID3D11Texture2D_Release(back_buffer);
    return checked(state, result, "render target");
}

void renderer_window_hints(void)
{
    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
}

bool renderer_create(Renderer *renderer, GLFWwindow *window, FILE *log)
{
    memset(renderer, 0, sizeof *renderer);
    renderer->window = window;
    D3DRendererState *state = calloc(1, sizeof *state);
    if (!state)
    {
        return false;
    }
    renderer->d3d = state;
    state->log = log;
    DXGI_SWAP_CHAIN_DESC swap = { 0 };
    swap.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    swap.SampleDesc.Count = 1;
    swap.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    swap.BufferCount = 2;
    swap.OutputWindow = glfwGetWin32Window(window);
    swap.Windowed = TRUE;
    // The desktop-hosted window uses the bitblt presentation path.
    swap.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    const D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_0,
                                         D3D_FEATURE_LEVEL_10_1,
                                         D3D_FEATURE_LEVEL_10_0 };
    D3D_FEATURE_LEVEL level;
    HRESULT result = D3D11CreateDeviceAndSwapChain(
        NULL,
        D3D_DRIVER_TYPE_HARDWARE,
        NULL,
        D3D11_CREATE_DEVICE_BGRA_SUPPORT,
        levels,
        (UINT)(sizeof levels / sizeof levels[0]),
        D3D11_SDK_VERSION,
        &swap,
        &state->swap_chain,
        &state->device,
        &level,
        &state->context
    );
    if (!checked(state, result, "device and swap chain") || !create_shaders(state) ||
        !create_atlas(state) || !create_states(state))
    {
        renderer_destroy(renderer);
        return false;
    }
    IDXGIFactory *factory = NULL;
    if (SUCCEEDED(IDXGISwapChain_GetParent(state->swap_chain, &IID_IDXGIFactory, (void **)&factory)
        ))
    {
        IDXGIFactory_MakeWindowAssociation(factory, swap.OutputWindow, DXGI_MWA_NO_ALT_ENTER);
        IDXGIFactory_Release(factory);
    }
    if (log)
    {
        fprintf(
            log,
            "Direct3D 11 | feature level %x | DXGI bitblt presentation\n",
            (unsigned)level
        );
        fflush(log);
    }
    return true;
}

static bool create_glyph_buffer(
    D3DRendererState *state,
    const Glyph *glyphs,
    size_t count,
    bool dynamic,
    ID3D11Buffer **buffer
)
{
    *buffer = NULL;
    if (!count)
    {
        return true;
    }
    if (count > UINT_MAX / sizeof(Glyph))
    {
        return false;
    }
    D3D11_BUFFER_DESC desc = { 0 };
    desc.ByteWidth = (UINT)(count * sizeof(Glyph));
    desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    desc.Usage = dynamic ? D3D11_USAGE_DYNAMIC : D3D11_USAGE_IMMUTABLE;
    desc.CPUAccessFlags = dynamic ? D3D11_CPU_ACCESS_WRITE : 0;
    D3D11_SUBRESOURCE_DATA data = { 0 };
    data.pSysMem = glyphs;
    return checked(
        state,
        ID3D11Device_CreateBuffer(state->device, &desc, dynamic ? NULL : &data, buffer),
        "glyph buffer"
    );
}

bool renderer_upload(Renderer *renderer, const Scene *scene)
{
    D3DRendererState *state = renderer->d3d;
    ID3D11Buffer *glyphs = NULL, *particles = NULL;
    if (!create_glyph_buffer(state, scene->glyphs, scene->count, false, &glyphs) ||
        !create_glyph_buffer(state, NULL, scene->particle_count, true, &particles))
    {
        if (glyphs)
        {
            ID3D11Buffer_Release(glyphs);
        }
        if (particles)
        {
            ID3D11Buffer_Release(particles);
        }
        return false;
    }
    if (!state->target || scene->width != renderer->width || scene->height != renderer->height)
    {
        if (!resize_target(state, scene->width, scene->height))
        {
            if (glyphs)
            {
                ID3D11Buffer_Release(glyphs);
            }
            if (particles)
            {
                ID3D11Buffer_Release(particles);
            }
            return false;
        }
    }
    if (state->glyphs)
    {
        ID3D11Buffer_Release(state->glyphs);
    }
    if (state->particles)
    {
        ID3D11Buffer_Release(state->particles);
    }
    state->glyphs = glyphs;
    state->particles = particles;
    renderer->width = scene->width;
    renderer->height = scene->height;
    renderer->cell_width = scene->cell_width;
    renderer->cell_height = scene->cell_height;
    renderer->static_count = scene->count;
    renderer->particle_count = scene->particle_count;
    return true;
}

static void draw_instances(D3DRendererState *state, ID3D11Buffer *buffer, size_t count)
{
    if (!count)
    {
        return;
    }
    UINT stride = sizeof(Glyph), offset = 0;
    ID3D11DeviceContext_IASetVertexBuffers(state->context, 0, 1, &buffer, &stride, &offset);
    ID3D11DeviceContext_DrawInstanced(state->context, 4, (UINT)count, 0, 0);
}

bool renderer_draw(Renderer *renderer, const Scene *scene, const Settings *options)
{
    D3DRendererState *state = renderer->d3d;
    if (!state || !state->target)
    {
        return false;
    }
    RenderUniforms uniforms;
    renderer_frame_uniforms(&uniforms, scene, options);
    float color[4];
    renderer_clear_color(color, scene->scene_id);
    D3D11_VIEWPORT viewport = { 0, 0, (float)renderer->width, (float)renderer->height, 0, 1 };
    ID3D11DeviceContext_OMSetRenderTargets(state->context, 1, &state->target, NULL);
    ID3D11DeviceContext_ClearRenderTargetView(state->context, state->target, color);
    ID3D11DeviceContext_RSSetViewports(state->context, 1, &viewport);
    ID3D11DeviceContext_RSSetState(state->context, state->rasterizer);
    ID3D11DeviceContext_OMSetBlendState(state->context, state->blend, NULL, UINT_MAX);
    ID3D11DeviceContext_IASetInputLayout(state->context, state->layout);
    ID3D11DeviceContext_IASetPrimitiveTopology(
        state->context,
        D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP
    );
    ID3D11DeviceContext_VSSetShader(state->context, state->vertex_shader, NULL, 0);
    ID3D11DeviceContext_PSSetShader(state->context, state->pixel_shader, NULL, 0);
    ID3D11DeviceContext_UpdateSubresource(
        state->context,
        (ID3D11Resource *)state->constants,
        0,
        NULL,
        &uniforms,
        0,
        0
    );
    ID3D11DeviceContext_VSSetConstantBuffers(state->context, 0, 1, &state->constants);
    ID3D11DeviceContext_PSSetConstantBuffers(state->context, 0, 1, &state->constants);
    ID3D11DeviceContext_PSSetShaderResources(state->context, 0, 1, &state->atlas);
    ID3D11DeviceContext_PSSetSamplers(state->context, 0, 1, &state->sampler);
    draw_instances(state, state->glyphs, renderer->static_count);
    if (renderer->particle_count)
    {
        D3D11_MAPPED_SUBRESOURCE mapped;
        if (!checked(
                state,
                ID3D11DeviceContext_Map(
                    state->context,
                    (ID3D11Resource *)state->particles,
                    0,
                    D3D11_MAP_WRITE_DISCARD,
                    0,
                    &mapped
                ),
                "particle update"
            ))
        {
            return false;
        }
        memcpy(mapped.pData, scene->particle_glyphs, renderer->particle_count * sizeof(Glyph));
        ID3D11DeviceContext_Unmap(state->context, (ID3D11Resource *)state->particles, 0);
        draw_instances(state, state->particles, renderer->particle_count);
    }
    return true;
}

bool renderer_present(Renderer *renderer)
{
    D3DRendererState *state = renderer->d3d;
    return checked(state, IDXGISwapChain_Present(state->swap_chain, 0, 0), "present");
}

bool renderer_read_bgr(Renderer *renderer, unsigned char *pixels, size_t stride)
{
    D3DRendererState *state = renderer->d3d;
    ID3D11Texture2D *source = NULL, *staging = NULL;
    if (stride < (size_t)renderer->width * 3)
    {
        return false;
    }
    if (!checked(
            state,
            IDXGISwapChain_GetBuffer(state->swap_chain, 0, &IID_ID3D11Texture2D, (void **)&source),
            "capture source"
        ))
    {
        return false;
    }
    D3D11_TEXTURE2D_DESC desc;
    ID3D11Texture2D_GetDesc(source, &desc);
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    desc.MiscFlags = 0;
    if (!checked(
            state,
            ID3D11Device_CreateTexture2D(state->device, &desc, NULL, &staging),
            "capture texture"
        ))
    {
        ID3D11Texture2D_Release(source);
        return false;
    }
    ID3D11DeviceContext_CopyResource(
        state->context,
        (ID3D11Resource *)staging,
        (ID3D11Resource *)source
    );
    ID3D11Texture2D_Release(source);
    D3D11_MAPPED_SUBRESOURCE mapped;
    bool ok = checked(
        state,
        ID3D11DeviceContext_Map(
            state->context,
            (ID3D11Resource *)staging,
            0,
            D3D11_MAP_READ,
            0,
            &mapped
        ),
        "capture readback"
    );
    if (ok)
    {
        for (int y = 0; y < renderer->height; y++)
        {
            const unsigned char *row =
                (const unsigned char *)mapped.pData + (size_t)y * mapped.RowPitch;
            unsigned char *dest = pixels + (size_t)(renderer->height - 1 - y) * stride;
            for (int x = 0; x < renderer->width; x++)
            {
                dest[x * 3] = row[x * 4 + 2];
                dest[x * 3 + 1] = row[x * 4 + 1];
                dest[x * 3 + 2] = row[x * 4];
            }
            memset(dest + (size_t)renderer->width * 3, 0, stride - (size_t)renderer->width * 3);
        }
        ID3D11DeviceContext_Unmap(state->context, (ID3D11Resource *)staging, 0);
    }
    ID3D11Texture2D_Release(staging);
    return ok;
}

void renderer_destroy(Renderer *renderer)
{
    D3DRendererState *state = renderer->d3d;
    if (!state)
    {
        return;
    }
    if (state->context)
    {
        ID3D11DeviceContext_ClearState(state->context);
    }
    if (state->glyphs)
    {
        ID3D11Buffer_Release(state->glyphs);
    }
    if (state->particles)
    {
        ID3D11Buffer_Release(state->particles);
    }
    if (state->constants)
    {
        ID3D11Buffer_Release(state->constants);
    }
    if (state->target)
    {
        ID3D11RenderTargetView_Release(state->target);
    }
    if (state->atlas)
    {
        ID3D11ShaderResourceView_Release(state->atlas);
    }
    if (state->sampler)
    {
        ID3D11SamplerState_Release(state->sampler);
    }
    if (state->blend)
    {
        ID3D11BlendState_Release(state->blend);
    }
    if (state->rasterizer)
    {
        ID3D11RasterizerState_Release(state->rasterizer);
    }
    if (state->layout)
    {
        ID3D11InputLayout_Release(state->layout);
    }
    if (state->vertex_shader)
    {
        ID3D11VertexShader_Release(state->vertex_shader);
    }
    if (state->pixel_shader)
    {
        ID3D11PixelShader_Release(state->pixel_shader);
    }
    if (state->swap_chain)
    {
        IDXGISwapChain_Release(state->swap_chain);
    }
    if (state->context)
    {
        ID3D11DeviceContext_Release(state->context);
    }
    if (state->device)
    {
        ID3D11Device_Release(state->device);
    }
    free(state);
    memset(renderer, 0, sizeof *renderer);
}

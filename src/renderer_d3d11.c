#define COBJMACROS
#define GLFW_INCLUDE_NONE
#define GLFW_EXPOSE_NATIVE_WIN32
#include "renderer.h"
#include "render_common.h"
#include "embedded_shaders.h"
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

// Direct3D resources all expose the IUnknown Release method.
static void release_com(void *object)
{
    if (object)
    {
        IUnknown_Release((IUnknown *)object);
    }
}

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
        release_com(code);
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
        release_com(vs);
        release_com(ps);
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
        release_com(glyphs);
        release_com(particles);
        return false;
    }
    if (!state->target || scene->width != renderer->width || scene->height != renderer->height)
    {
        if (!resize_target(state, scene->width, scene->height))
        {
            release_com(glyphs);
            release_com(particles);
            return false;
        }
    }
    release_com(state->glyphs);
    release_com(state->particles);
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
    release_com(state->glyphs);
    release_com(state->particles);
    release_com(state->constants);
    release_com(state->target);
    release_com(state->atlas);
    release_com(state->sampler);
    release_com(state->blend);
    release_com(state->rasterizer);
    release_com(state->layout);
    release_com(state->vertex_shader);
    release_com(state->pixel_shader);
    release_com(state->swap_chain);
    release_com(state->context);
    release_com(state->device);
    free(state);
    memset(renderer, 0, sizeof *renderer);
}

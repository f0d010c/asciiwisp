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

typedef struct D3DRendererState {
    ID3D11Device *device;
    ID3D11DeviceContext *context;
    IDXGISwapChain *swap_chain;
    ID3D11RenderTargetView *target;
    ID3D11VertexShader *vertex_shader;
    ID3D11PixelShader *pixel_shader;
    ID3D11InputLayout *layout;
    ID3D11Buffer *constants,*glyphs,*particles;
    ID3D11ShaderResourceView *atlas;
    ID3D11SamplerState *sampler;
    ID3D11BlendState *blend;
    ID3D11RasterizerState *rasterizer;
    FILE *log;
} D3DRendererState;

_Static_assert(sizeof(RenderUniforms)==64,"HLSL constant buffer layout must match RenderUniforms");

static const char *shader_source=
    "cbuffer Frame : register(b0) {\n"
    " float2 resolution; float2 cell;\n"
    " float clockTime; float wind; float glow; float brightness;\n"
    " float2 mousePos; float mouseStrength; float seasonMix;\n"
    " float3 seasonTint; float padding;\n"
    "};\n"
    "Texture2D<float2> atlas : register(t0); SamplerState atlasSampler : register(s0);\n"
    "struct Input { float3 positionGlyph : POSITION; float4 tint : COLOR; float2 kindPhase : TEXCOORD0; };\n"
    "struct Output { float4 position : SV_Position; float2 uv : TEXCOORD0; float4 color : COLOR0; nointerpolation float kind : TEXCOORD1; };\n"
    "static const float2 corners[4] = { float2(0,0), float2(1,0), float2(0,1), float2(1,1) };\n"
    "float wrap(float value,float period) { return value-period*floor(value/period); }\n"
    "float2 rotateVector(float2 v,float c,float s) { return float2(v.x*c-v.y*s,v.x*s+v.y*c); }\n"
    "Output vertex_main(Input input,uint vertex : SV_VertexID) {\n"
    " Output output; float2 corner=corners[vertex]; float2 pos=input.positionGlyph.xy;\n"
    " float kind=input.kindPhase.x; float phase=input.kindPhase.y; float height=clamp(.875-pos.y/resolution.y,0.0,.8);\n"
    " if(kind>.5&&kind<2.5){float gust=sin(clockTime*.52-pos.x/resolution.y*5.7+pos.y/resolution.y*4.2)"
    " +.45*sin(clockTime*1.1-pos.x/resolution.y*7.0);\n"
    " pos.x+=gust*height*height*resolution.y*.018*wind;\n"
    " float2 fromMouse=pos-mousePos; float proximity=max(0.0,1.0-length(fromMouse)/(resolution.y*.14));\n"
    " pos+=fromMouse*proximity*proximity*mouseStrength*.035*height;\n"
    " if(kind>1.5)pos.y+=sin(clockTime*1.13+phase)*.55*wind;}\n"
    " float motionTime=clockTime*wind; float normalizedY=pos.y/resolution.y;\n"
    " if(kind==7.0){float travel=sin(motionTime*1.35-pos.x/resolution.x*12.0+normalizedY*23.0+phase*.21);"
    " pos.y+=travel*cell.y*(.24+.32*normalizedY);pos.x+=sin(motionTime*.7+phase)*cell.x*.14;}\n"
    " if(kind==8.0){float speed=.48+.35*(.5+.5*sin(phase));"
    " pos.y=wrap(pos.y+motionTime*resolution.y*speed,resolution.y);"
    " pos.x=wrap(pos.x-motionTime*resolution.y*(.025+.015*sin(phase)),resolution.x);}\n"
    " if(kind==10.0||kind==16.0){pos.x+=sin(motionTime*.17+pos.y/resolution.y*5.7+phase*.38)*cell.x*1.20;"
    " pos.y+=sin(motionTime*.13+phase+pos.x/resolution.x*4.4)*cell.y*.60;}\n"
    " if(kind==12.0){pos.y=resolution.y*.14+wrap(pos.y-resolution.y*.14-motionTime*resolution.y*(.052+.02*sin(phase)),resolution.y*.70);"
    " pos.x+=sin(motionTime*.78+phase+pos.y/resolution.y*8.0)*resolution.y*.045;}\n"
    " if(kind==13.0){float ribbon=sin(motionTime*.36-pos.x/resolution.x*8.0+phase*.16)+.40*sin(motionTime*.68+pos.x/resolution.x*17.0);"
    " pos.y+=ribbon*resolution.y*.016;pos.x+=sin(motionTime*.19+pos.y/resolution.y*4.6)*cell.x*.9;}\n"
    " if(kind==14.0)pos.x+=sin(motionTime*1.3+phase)*cell.x*.22;\n"
    " if(kind==17.0){float angle=motionTime*.014;"
    " float2 center=float2(resolution.x*.50,resolution.y*.50);float c=cos(angle),s=sin(angle);"
    " float2 fromCenter=pos-center;"
    " float2 disk=float2(dot(fromCenter,float2(.9781476,.2079117)),dot(fromCenter,float2(-.2079117,.9781476))*1.90);"
    " disk=rotateVector(disk,c,s);disk.y/=1.90;"
    " pos=center+rotateVector(disk,.9781476,.2079117);}\n"
    " if(kind==7.0||kind==10.0||kind==13.0||kind==17.0){float2 away=pos-mousePos;"
    " float nearMouse=max(0.0,1.0-length(away)/(resolution.y*.12));pos+=away*nearMouse*nearMouse*mouseStrength*.05;}\n"
    " float2 scale=cell*float2(1.38,1.35);if(kind==8.0)scale*=float2(.90,1.55);\n"
    " float2 offset=(corner-.5)*scale;\n"
    " if(kind>3.5&&kind<4.5){float c=cos(phase),s=sin(phase);offset=rotateVector(offset,c,s)*.91;}\n"
    " if(kind==6.0||kind==12.0)offset*=1.5;\n"
    " float2 pixel=pos+offset;\n"
    " output.position=float4(pixel.x/resolution.x*2.0-1.0,1.0-pixel.y/resolution.y*2.0,0,1);\n"
    " float ch=clamp(input.positionGlyph.z-32.0,0.0,95.0);float2 tile=float2(wrap(ch,16.0),floor(ch/16.0));\n"
    " output.uv=(tile+lerp(float2(.02,.02),float2(.98,.98),corner))/float2(16.0,6.0);\n"
    " float4 color=input.tint; if(kind>1.5&&kind<2.5){color.a*=.93+.07*sin(clockTime*1.1+phase);"
    " color.rgb*=.94+.12*sin(clockTime*.65+phase*2.3);}\n"
    " if((kind>1.5&&kind<2.5)||(kind>3.5&&kind<4.5)){float lum=max(color.r,max(color.g,color.b));"
    " color.rgb=lerp(color.rgb,seasonTint*lum,seasonMix);}\n"
    " if(kind>2.5&&kind<3.5){float star=sin(clockTime*(.6+.15*sin(phase))+phase);color.a*=.58+.42*star*star;}\n"
    " if(kind==7.0){float crest=.5+.5*sin(motionTime*1.4+phase+pos.x/resolution.x*15.0);color.rgb*=.78+.32*crest;}\n"
    " if(kind==8.0)color.a*=.78+.22*sin(motionTime+phase);\n"
    " if(kind==9.0)color.a*=.84+.16*abs(sin(clockTime*.67+phase));\n"
    " if(kind==10.0||kind==16.0)color.a*=.82+.18*sin(motionTime*.32+phase);\n"
    " if(kind==11.0){float heat=.66+.34*sin(motionTime*2.7-normalizedY*21.0+phase*.17);"
    " color.rgb*=.78+.32*heat;color.a*=.87+.13*heat;}\n"
    " if(kind==12.0){float y=pos.y/resolution.y;color.a*=smoothstep(.14,.28,y)*(1.0-smoothstep(.72,.84,y));"
    " color.a*=.68+.32*abs(sin(clockTime*2.3+phase));}\n"
    " if(kind==13.0){float pulse=.5+.5*sin(motionTime*.55-pos.x/resolution.x*10.0+normalizedY*8.0);"
    " color.rgb*=.84+.25*pulse;color.a*=.72+.28*pulse;}\n"
    " if(kind==14.0)color.a*=.71+.29*abs(sin(motionTime*1.5+phase));\n"
    " if(kind==15.0){float flash=pow(max(0.0,sin(motionTime*.43+.9)),64.0);color.a*=flash;}\n"
    " if(kind==17.0)color.a*=.86+.14*abs(sin(motionTime*.7+phase));\n"
    " output.color=color;output.kind=kind;return output;\n"
    "}\n"
    "float4 pixel_main(Output input) : SV_Target {\n"
    " float2 mask=atlas.Sample(atlasSampler,input.uv);float kind=input.kind;\n"
    " float strength=kind==6.0?1.8:kind==5.0?.25:kind==8.0?.45:kind==16.0?.46:kind==15.0?1.9:kind>1.5?1.12:.42;\n"
    " float opacity=saturate(mask.r+mask.g*glow*strength)*input.color.a;\n"
    " float3 rgb=saturate(input.color.rgb*brightness*(.76+.38*mask.r));\n"
    " return float4(rgb,opacity);}\n";

static bool checked(D3DRendererState *d,HRESULT result,const char *operation)
{
    if(SUCCEEDED(result))return true;
    if(d->log){fprintf(d->log,"Direct3D 11 %s failed: 0x%08lX\n",operation,(unsigned long)result);fflush(d->log);}
    return false;
}

static ID3DBlob *compile_shader(D3DRendererState *d,const char *entry,const char *target)
{
    ID3DBlob *code=NULL,*errors=NULL;
    HRESULT result=D3DCompile(shader_source,strlen(shader_source),"Glyphscape D3D11 shader",NULL,NULL,entry,target,
        D3DCOMPILE_ENABLE_STRICTNESS|D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&code,&errors);
    if(errors){if(d->log)fprintf(d->log,"%s\n",(const char *)ID3D10Blob_GetBufferPointer(errors));ID3D10Blob_Release(errors);}
    if(!checked(d,result,"shader compilation")){if(code)ID3D10Blob_Release(code);return NULL;}
    return code;
}

static bool create_shaders(D3DRendererState *d)
{
    ID3DBlob *vs=compile_shader(d,"vertex_main","vs_4_0");
    ID3DBlob *ps=compile_shader(d,"pixel_main","ps_4_0");
    if(!vs||!ps){if(vs)ID3D10Blob_Release(vs);if(ps)ID3D10Blob_Release(ps);return false;}
    D3D11_INPUT_ELEMENT_DESC layout[]={
        {"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,(UINT)offsetof(Glyph,x),D3D11_INPUT_PER_INSTANCE_DATA,1},
        {"COLOR",0,DXGI_FORMAT_R32G32B32A32_FLOAT,0,(UINT)offsetof(Glyph,red),D3D11_INPUT_PER_INSTANCE_DATA,1},
        {"TEXCOORD",0,DXGI_FORMAT_R32G32_FLOAT,0,(UINT)offsetof(Glyph,kind),D3D11_INPUT_PER_INSTANCE_DATA,1}
    };
    bool ok=checked(d,ID3D11Device_CreateVertexShader(d->device,ID3D10Blob_GetBufferPointer(vs),ID3D10Blob_GetBufferSize(vs),NULL,&d->vertex_shader),"vertex shader")&&
        checked(d,ID3D11Device_CreatePixelShader(d->device,ID3D10Blob_GetBufferPointer(ps),ID3D10Blob_GetBufferSize(ps),NULL,&d->pixel_shader),"pixel shader")&&
        checked(d,ID3D11Device_CreateInputLayout(d->device,layout,(UINT)(sizeof layout/sizeof layout[0]),ID3D10Blob_GetBufferPointer(vs),ID3D10Blob_GetBufferSize(vs),&d->layout),"input layout");
    ID3D10Blob_Release(vs);ID3D10Blob_Release(ps);
    return ok;
}

static bool create_atlas(D3DRendererState *d)
{
    unsigned char *pixels=renderer_atlas_pixels();if(!pixels)return false;
    D3D11_TEXTURE2D_DESC desc={0};desc.Width=ATLAS_W;desc.Height=ATLAS_H;desc.MipLevels=1;desc.ArraySize=1;
    desc.Format=DXGI_FORMAT_R8G8_UNORM;desc.SampleDesc.Count=1;desc.Usage=D3D11_USAGE_IMMUTABLE;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA data={0};data.pSysMem=pixels;data.SysMemPitch=ATLAS_W*2;
    ID3D11Texture2D *texture=NULL;
    HRESULT result=ID3D11Device_CreateTexture2D(d->device,&desc,&data,&texture);free(pixels);
    if(!checked(d,result,"glyph atlas"))return false;
    result=ID3D11Device_CreateShaderResourceView(d->device,(ID3D11Resource *)texture,NULL,&d->atlas);
    ID3D11Texture2D_Release(texture);
    return checked(d,result,"glyph atlas view");
}

static bool create_states(D3DRendererState *d)
{
    D3D11_BUFFER_DESC uniform_desc={0};uniform_desc.ByteWidth=sizeof(RenderUniforms);
    uniform_desc.Usage=D3D11_USAGE_DEFAULT;uniform_desc.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
    D3D11_SAMPLER_DESC sampler={0};sampler.Filter=D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
    sampler.AddressU=D3D11_TEXTURE_ADDRESS_CLAMP;sampler.AddressV=D3D11_TEXTURE_ADDRESS_CLAMP;sampler.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler.ComparisonFunc=D3D11_COMPARISON_NEVER;sampler.MaxAnisotropy=1;
    D3D11_BLEND_DESC blend={0};blend.RenderTarget[0].BlendEnable=TRUE;
    blend.RenderTarget[0].SrcBlend=D3D11_BLEND_SRC_ALPHA;blend.RenderTarget[0].DestBlend=D3D11_BLEND_INV_SRC_ALPHA;
    blend.RenderTarget[0].BlendOp=D3D11_BLEND_OP_ADD;blend.RenderTarget[0].SrcBlendAlpha=D3D11_BLEND_SRC_ALPHA;
    blend.RenderTarget[0].DestBlendAlpha=D3D11_BLEND_INV_SRC_ALPHA;blend.RenderTarget[0].BlendOpAlpha=D3D11_BLEND_OP_ADD;
    blend.RenderTarget[0].RenderTargetWriteMask=D3D11_COLOR_WRITE_ENABLE_ALL;
    D3D11_RASTERIZER_DESC rasterizer={0};rasterizer.FillMode=D3D11_FILL_SOLID;rasterizer.CullMode=D3D11_CULL_NONE;rasterizer.DepthClipEnable=TRUE;
    return checked(d,ID3D11Device_CreateBuffer(d->device,&uniform_desc,NULL,&d->constants),"constants")&&
        checked(d,ID3D11Device_CreateSamplerState(d->device,&sampler,&d->sampler),"sampler")&&
        checked(d,ID3D11Device_CreateBlendState(d->device,&blend,&d->blend),"blend state")&&
        checked(d,ID3D11Device_CreateRasterizerState(d->device,&rasterizer,&d->rasterizer),"rasterizer state");
}

static bool resize_target(D3DRendererState *d,int width,int height)
{
    ID3D11DeviceContext_OMSetRenderTargets(d->context,0,NULL,NULL);
    if(d->target){ID3D11RenderTargetView_Release(d->target);d->target=NULL;}
    if(!checked(d,IDXGISwapChain_ResizeBuffers(d->swap_chain,0,(UINT)width,(UINT)height,DXGI_FORMAT_UNKNOWN,0),"resize"))return false;
    ID3D11Texture2D *back_buffer=NULL;
    if(!checked(d,IDXGISwapChain_GetBuffer(d->swap_chain,0,&IID_ID3D11Texture2D,(void **)&back_buffer),"back buffer"))return false;
    HRESULT result=ID3D11Device_CreateRenderTargetView(d->device,(ID3D11Resource *)back_buffer,NULL,&d->target);
    ID3D11Texture2D_Release(back_buffer);
    return checked(d,result,"render target");
}

void renderer_window_hints(void){glfwWindowHint(GLFW_CLIENT_API,GLFW_NO_API);}

bool renderer_create(Renderer *r,GLFWwindow *window,FILE *log)
{
    memset(r,0,sizeof *r);r->window=window;
    D3DRendererState *d=calloc(1,sizeof *d);if(!d)return false;r->d3d=d;d->log=log;
    DXGI_SWAP_CHAIN_DESC swap={0};swap.BufferDesc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
    swap.SampleDesc.Count=1;swap.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;swap.BufferCount=2;
    swap.OutputWindow=glfwGetWin32Window(window);swap.Windowed=TRUE;swap.SwapEffect=DXGI_SWAP_EFFECT_DISCARD;
    const D3D_FEATURE_LEVEL levels[]={D3D_FEATURE_LEVEL_11_0,D3D_FEATURE_LEVEL_10_1,D3D_FEATURE_LEVEL_10_0};
    D3D_FEATURE_LEVEL level;
    HRESULT result=D3D11CreateDeviceAndSwapChain(NULL,D3D_DRIVER_TYPE_HARDWARE,NULL,D3D11_CREATE_DEVICE_BGRA_SUPPORT,
        levels,(UINT)(sizeof levels/sizeof levels[0]),D3D11_SDK_VERSION,&swap,&d->swap_chain,&d->device,&level,&d->context);
    if(!checked(d,result,"device and swap chain")||!create_shaders(d)||!create_atlas(d)||!create_states(d)){
        renderer_destroy(r);return false;
    }
    IDXGIFactory *factory=NULL;
    if(SUCCEEDED(IDXGISwapChain_GetParent(d->swap_chain,&IID_IDXGIFactory,(void **)&factory))){
        IDXGIFactory_MakeWindowAssociation(factory,swap.OutputWindow,DXGI_MWA_NO_ALT_ENTER);
        IDXGIFactory_Release(factory);
    }
    if(log){fprintf(log,"Direct3D 11 | feature level %x | DXGI bitblt presentation\n",(unsigned)level);fflush(log);}
    return true;
}

static bool create_glyph_buffer(D3DRendererState *d,const Glyph *glyphs,size_t count,bool dynamic,ID3D11Buffer **buffer)
{
    *buffer=NULL;if(!count)return true;
    if(count>UINT_MAX/sizeof(Glyph))return false;
    D3D11_BUFFER_DESC desc={0};desc.ByteWidth=(UINT)(count*sizeof(Glyph));desc.BindFlags=D3D11_BIND_VERTEX_BUFFER;
    desc.Usage=dynamic?D3D11_USAGE_DYNAMIC:D3D11_USAGE_IMMUTABLE;
    desc.CPUAccessFlags=dynamic?D3D11_CPU_ACCESS_WRITE:0;
    D3D11_SUBRESOURCE_DATA data={0};data.pSysMem=glyphs;
    return checked(d,ID3D11Device_CreateBuffer(d->device,&desc,dynamic?NULL:&data,buffer),"glyph buffer");
}

bool renderer_upload(Renderer *r,const Scene *s)
{
    D3DRendererState *d=r->d3d;
    ID3D11Buffer *glyphs=NULL,*particles=NULL;
    if(!create_glyph_buffer(d,s->glyphs,s->count,false,&glyphs)||!create_glyph_buffer(d,NULL,s->particle_count,true,&particles)){
        if(glyphs)ID3D11Buffer_Release(glyphs);if(particles)ID3D11Buffer_Release(particles);return false;
    }
    if(!d->target||s->width!=r->width||s->height!=r->height){
        if(!resize_target(d,s->width,s->height)){
            if(glyphs)ID3D11Buffer_Release(glyphs);if(particles)ID3D11Buffer_Release(particles);return false;
        }
    }
    if(d->glyphs)ID3D11Buffer_Release(d->glyphs);if(d->particles)ID3D11Buffer_Release(d->particles);
    d->glyphs=glyphs;d->particles=particles;
    r->width=s->width;r->height=s->height;r->cell_width=s->cell_width;r->cell_height=s->cell_height;
    r->static_count=s->count;r->particle_count=s->particle_count;
    return true;
}

static void draw_instances(D3DRendererState *d,ID3D11Buffer *buffer,size_t count)
{
    if(!count)return;
    UINT stride=sizeof(Glyph),offset=0;
    ID3D11DeviceContext_IASetVertexBuffers(d->context,0,1,&buffer,&stride,&offset);
    ID3D11DeviceContext_DrawInstanced(d->context,4,(UINT)count,0,0);
}

bool renderer_draw(Renderer *r,const Scene *s,const Settings *options)
{
    D3DRendererState *d=r->d3d;if(!d||!d->target)return false;
    RenderUniforms uniforms;renderer_frame_uniforms(&uniforms,s,options);
    float color[4];renderer_clear_color(color,s->scene_id);
    D3D11_VIEWPORT viewport={0,0,(float)r->width,(float)r->height,0,1};
    ID3D11DeviceContext_OMSetRenderTargets(d->context,1,&d->target,NULL);
    ID3D11DeviceContext_ClearRenderTargetView(d->context,d->target,color);
    ID3D11DeviceContext_RSSetViewports(d->context,1,&viewport);
    ID3D11DeviceContext_RSSetState(d->context,d->rasterizer);
    ID3D11DeviceContext_OMSetBlendState(d->context,d->blend,NULL,UINT_MAX);
    ID3D11DeviceContext_IASetInputLayout(d->context,d->layout);
    ID3D11DeviceContext_IASetPrimitiveTopology(d->context,D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    ID3D11DeviceContext_VSSetShader(d->context,d->vertex_shader,NULL,0);
    ID3D11DeviceContext_PSSetShader(d->context,d->pixel_shader,NULL,0);
    ID3D11DeviceContext_UpdateSubresource(d->context,(ID3D11Resource *)d->constants,0,NULL,&uniforms,0,0);
    ID3D11DeviceContext_VSSetConstantBuffers(d->context,0,1,&d->constants);
    ID3D11DeviceContext_PSSetConstantBuffers(d->context,0,1,&d->constants);
    ID3D11DeviceContext_PSSetShaderResources(d->context,0,1,&d->atlas);
    ID3D11DeviceContext_PSSetSamplers(d->context,0,1,&d->sampler);
    draw_instances(d,d->glyphs,r->static_count);
    if(r->particle_count){
        D3D11_MAPPED_SUBRESOURCE mapped;
        if(!checked(d,ID3D11DeviceContext_Map(d->context,(ID3D11Resource *)d->particles,0,D3D11_MAP_WRITE_DISCARD,0,&mapped),"particle update"))return false;
        memcpy(mapped.pData,s->particle_glyphs,r->particle_count*sizeof(Glyph));
        ID3D11DeviceContext_Unmap(d->context,(ID3D11Resource *)d->particles,0);
        draw_instances(d,d->particles,r->particle_count);
    }
    return true;
}

bool renderer_present(Renderer *r)
{
    D3DRendererState *d=r->d3d;
    return checked(d,IDXGISwapChain_Present(d->swap_chain,0,0),"present");
}

bool renderer_read_bgr(Renderer *r,unsigned char *pixels,size_t stride)
{
    D3DRendererState *d=r->d3d;ID3D11Texture2D *source=NULL,*staging=NULL;
    if(stride<(size_t)r->width*3)return false;
    if(!checked(d,IDXGISwapChain_GetBuffer(d->swap_chain,0,&IID_ID3D11Texture2D,(void **)&source),"capture source"))return false;
    D3D11_TEXTURE2D_DESC desc;ID3D11Texture2D_GetDesc(source,&desc);
    desc.Usage=D3D11_USAGE_STAGING;desc.BindFlags=0;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;desc.MiscFlags=0;
    if(!checked(d,ID3D11Device_CreateTexture2D(d->device,&desc,NULL,&staging),"capture texture")){
        ID3D11Texture2D_Release(source);return false;
    }
    ID3D11DeviceContext_CopyResource(d->context,(ID3D11Resource *)staging,(ID3D11Resource *)source);
    ID3D11Texture2D_Release(source);
    D3D11_MAPPED_SUBRESOURCE mapped;
    bool ok=checked(d,ID3D11DeviceContext_Map(d->context,(ID3D11Resource *)staging,0,D3D11_MAP_READ,0,&mapped),"capture readback");
    if(ok){
        for(int y=0;y<r->height;y++){
            const unsigned char *row=(const unsigned char *)mapped.pData+(size_t)y*mapped.RowPitch;
            unsigned char *dest=pixels+(size_t)(r->height-1-y)*stride;
            for(int x=0;x<r->width;x++){dest[x*3]=row[x*4+2];dest[x*3+1]=row[x*4+1];dest[x*3+2]=row[x*4];}
            memset(dest+(size_t)r->width*3,0,stride-(size_t)r->width*3);
        }
        ID3D11DeviceContext_Unmap(d->context,(ID3D11Resource *)staging,0);
    }
    ID3D11Texture2D_Release(staging);return ok;
}

void renderer_destroy(Renderer *r)
{
    D3DRendererState *d=r->d3d;if(!d)return;
    if(d->context)ID3D11DeviceContext_ClearState(d->context);
    if(d->glyphs)ID3D11Buffer_Release(d->glyphs);
    if(d->particles)ID3D11Buffer_Release(d->particles);
    if(d->constants)ID3D11Buffer_Release(d->constants);
    if(d->target)ID3D11RenderTargetView_Release(d->target);
    if(d->atlas)ID3D11ShaderResourceView_Release(d->atlas);
    if(d->sampler)ID3D11SamplerState_Release(d->sampler);
    if(d->blend)ID3D11BlendState_Release(d->blend);
    if(d->rasterizer)ID3D11RasterizerState_Release(d->rasterizer);
    if(d->layout)ID3D11InputLayout_Release(d->layout);
    if(d->vertex_shader)ID3D11VertexShader_Release(d->vertex_shader);
    if(d->pixel_shader)ID3D11PixelShader_Release(d->pixel_shader);
    if(d->swap_chain)IDXGISwapChain_Release(d->swap_chain);
    if(d->context)ID3D11DeviceContext_Release(d->context);
    if(d->device)ID3D11Device_Release(d->device);
    free(d);memset(r,0,sizeof *r);
}

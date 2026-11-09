#include "NgxPreviewABI.h"
#include <d3d11.h>
#include <d3dcompiler.h>
#include <dxgi1_2.h>
#include <wrl/client.h>
#include <DirectXPackedVector.h>
#include <nvsdk_ngx_helpers.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <mutex>
#include <stdexcept>
#include <vector>

using Microsoft::WRL::ComPtr;
namespace fs = std::filesystem;
namespace
{
void Require(bool ok, const char* message) { if (!ok) throw std::runtime_error(message); }
void Check(HRESULT hr, const char* stage) { Require(SUCCEEDED(hr), stage); }
void Ngx(NVSDK_NGX_Result code, const char* stage)
{
    if (NVSDK_NGX_SUCCEED(code)) return;
    char buffer[160]{};
    std::snprintf(buffer, sizeof(buffer), "%s failed (NGX 0x%08X)", stage, unsigned(code));
    throw std::runtime_error(buffer);
}

// worker의 전용 device·immediate context·NGX 상태다. 예외가 어느 지점에서 나도 만든 것만 역순으로 반환한다.
struct Session final
{
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    NVSDK_NGX_Parameter* params = nullptr;
    NVSDK_NGX_Handle* feature = nullptr;
    bool initialized = false;
    ~Session()
    {
        if (feature) NVSDK_NGX_D3D11_ReleaseFeature(feature);
        if (params) NVSDK_NGX_D3D11_DestroyParameters(params);
        if (initialized) NVSDK_NGX_D3D11_Shutdown1(device.Get());
    }
};

ComPtr<ID3D11Texture2D> Texture(ID3D11Device* device, unsigned width, unsigned height, DXGI_FORMAT format, UINT bind)
{
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = width; desc.Height = height; desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
    desc.Format = format; desc.BindFlags = bind;
    ComPtr<ID3D11Texture2D> result;
    Check(device->CreateTexture2D(&desc, nullptr, &result), "Allocate preview texture");
    return result;
}

// 고정 직교 카메라에서 같은 메시를 서브픽셀만 옮겨 다시 래스터한다.
// 시점·정점이 프레임 간 불변이므로 jitter를 제외한 전경과 배경의 실제 motion은 모두 0이다.
constexpr char Shader[] = R"(
cbuffer Sample : register(b0) { float2 jitterNdc; float2 reserved; }
struct Surface { float4 p:SV_Position; float3 local:TEXCOORD0; };
Surface VS(float3 pos:POSITION) {
    float3 f=normalize(float3(-1.2,-.8,1.5));
    float3 r=normalize(cross(float3(0,1,0), f)), u=cross(f,r);
    Surface s; s.p=float4(dot(pos,r)/1.05+jitterNdc.x, dot(pos,u)/1.05+jitterNdc.y,.5+.4*dot(pos,f),1);
    s.local=pos; return s;
}
struct Targets { float4 color:SV_Target0; float depth:SV_Target1; };
Targets PS(Surface s) {
    float3 n=normalize(cross(ddx(s.local),ddy(s.local))); float3 view=normalize(float3(-1.2,-.8,1.5));
    if(dot(n,view)>0) n=-n;
    Targets t; t.color=float4((.12+.85*saturate(dot(n,normalize(float3(-.6,1,-.35)))))*float3(.84,.90,1),1);
    t.depth=s.p.z;return t;
})";

ComPtr<ID3DBlob> Compile(const char* entry, const char* profile)
{
    ComPtr<ID3DBlob> blob, errors;
    Check(D3DCompile(Shader, sizeof(Shader)-1, "Static mesh preview", nullptr, nullptr, entry, profile,
        D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &blob, &errors), "Compile static mesh raster shader");
    return blob;
}

ComPtr<ID3D11Buffer> Buffer(ID3D11Device* device, UINT bytes, UINT bind, const void* values)
{
    D3D11_BUFFER_DESC desc{}; desc.ByteWidth = bytes; desc.BindFlags = bind;
    D3D11_SUBRESOURCE_DATA data{values, 0, 0};
    ComPtr<ID3D11Buffer> buffer;
    Check(device->CreateBuffer(&desc, values ? &data : nullptr, &buffer), "Allocate preview buffer");
    return buffer;
}

float Halton(unsigned index, unsigned base)
{
    float fraction = 1, result = 0;
    while (index) { fraction /= base; result += fraction * (index % base); index /= base; }
    return result;
}

void Run(LUID luid, const float* vertices, uint32_t verticesCount, const uint32_t* indices, uint32_t indexCount,
    uint32_t side, bool dlaa, uint32_t* pixels, char* status, uint32_t capacity)
{
    Require(vertices && verticesCount && indices && indexCount && indexCount % 3 == 0 && pixels &&
        side >= 64 && side <= 2048 && verticesCount <= UINT_MAX / 12 && indexCount <= UINT_MAX / 4, "Invalid mesh or extent");
    ComPtr<IDXGIFactory1> factory;
    Check(CreateDXGIFactory1(IID_PPV_ARGS(&factory)), "Open DXGI adapter list");
    ComPtr<IDXGIAdapter1> adapter;
    for (UINT i=0;;++i)
    {
        Check(factory->EnumAdapters1(i, adapter.ReleaseAndGetAddressOf()), "Find game adapter");
        DXGI_ADAPTER_DESC1 desc{}; Check(adapter->GetDesc1(&desc), "Read adapter LUID");
        if (desc.AdapterLuid.LowPart == luid.LowPart && desc.AdapterLuid.HighPart == luid.HighPart) break;
    }
    Session s;
    Check(D3D11CreateDevice(adapter.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION,
        &s.device, nullptr, &s.context), "Create private D3D11 preview device");
    wchar_t local[32768]{};
    const DWORD count = GetEnvironmentVariableW(L"LOCALAPPDATA", local, static_cast<DWORD>(std::size(local)));
    Require(count && count < std::size(local), "LOCALAPPDATA unavailable");
    const fs::path dir = fs::path(local) / L"LostArk/Graphics/NgxPreview";
    wchar_t sdkDir[32768]{};
    const DWORD sdkLength = GetPrivateProfileStringW(L"SDK", L"FeatureDirectory", L"", sdkDir,
        static_cast<DWORD>(std::size(sdkDir)), (dir / L"settings.ini").c_str());
    Require(sdkLength && sdkLength < std::size(sdkDir)-1 && fs::is_regular_file(fs::path(sdkDir) / L"nvngx_dlss.dll"),
        "NVIDIA SDK feature directory unavailable; rebuild the optional bridge");
    const wchar_t* paths[]{sdkDir};
    NVSDK_NGX_FeatureCommonInfo info{}; info.PathListInfo = {paths, 1};
    const auto cache = dir / L"cache";
    fs::create_directories(cache);
    Ngx(NVSDK_NGX_D3D11_Init_with_ProjectID("7cd87636-b62a-4b51-9796-64a2e59c5512", NVSDK_NGX_ENGINE_TYPE_CUSTOM,
        "1.0", cache.c_str(), s.device.Get(), &info), "Initialize NVIDIA runtime");
    s.initialized = true;
    Ngx(NVSDK_NGX_D3D11_GetCapabilityParameters(&s.params), "Query NVIDIA capabilities");
    int support=0; Ngx(s.params->Get(NVSDK_NGX_Parameter_SuperSampling_Available,&support), "Query DLSS support");
    Require(support != 0, "DLSS is unavailable on the selected game adapter");
    const auto mode = dlaa ? NVSDK_NGX_PerfQuality_Value_DLAA : NVSDK_NGX_PerfQuality_Value_MaxQuality;
    UINT w=0,h=0,maxW=0,maxH=0,minW=0,minH=0; float sharp=0;
    Ngx(NGX_DLSS_GET_OPTIMAL_SETTINGS(s.params,side,side,mode,&w,&h,&maxW,&maxH,&minW,&minH,&sharp), "Select render extent");
    Require(w && h && w <= side && h <= side, "NVIDIA returned an invalid input extent");
    NVSDK_NGX_DLSS_Create_Params create{}; create.Feature={w,h,side,side,mode};
    create.InFeatureCreateFlags=NVSDK_NGX_DLSS_Feature_Flags_IsHDR | NVSDK_NGX_DLSS_Feature_Flags_MVLowRes |
        NVSDK_NGX_DLSS_Feature_Flags_AutoExposure;
    Ngx(NGX_D3D11_CREATE_DLSS_EXT(s.context.Get(), &s.feature,s.params,&create), "Create DLSS feature");
    auto* d=s.device.Get(); auto* ctx=s.context.Get();
    auto color=Texture(d,w,h,DXGI_FORMAT_R16G16B16A16_FLOAT,D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE);
    auto z=Texture(d,w,h,DXGI_FORMAT_R32_FLOAT,D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE);
    auto mv=Texture(d,w,h,DXGI_FORMAT_R16G16_FLOAT,D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE);
    auto dsvTex=Texture(d,w,h,DXGI_FORMAT_D32_FLOAT,D3D11_BIND_DEPTH_STENCIL);
    auto output=Texture(d,side,side,DXGI_FORMAT_R16G16B16A16_FLOAT,D3D11_BIND_UNORDERED_ACCESS|D3D11_BIND_SHADER_RESOURCE);
    ComPtr<ID3D11RenderTargetView> colorR,zR,mvR;
    Check(d->CreateRenderTargetView(color.Get(),nullptr,&colorR), "Create color target");
    Check(d->CreateRenderTargetView(z.Get(),nullptr,&zR), "Create NDC depth target");
    Check(d->CreateRenderTargetView(mv.Get(),nullptr,&mvR), "Create motion target");
    ComPtr<ID3D11DepthStencilView> dsv; Check(d->CreateDepthStencilView(dsvTex.Get(),nullptr,&dsv), "Create depth test target");
    const float zero[4]={},background[4]={.016f,.021f,.032f,1},farZ[4]={1,1,1,1};
    ctx->ClearRenderTargetView(mvR.Get(),zero);
    auto vsBytes=Compile("VS","vs_5_0"), psBytes=Compile("PS","ps_5_0");
    ComPtr<ID3D11VertexShader> vs; ComPtr<ID3D11PixelShader> ps; ComPtr<ID3D11InputLayout> layout;
    Check(d->CreateVertexShader(vsBytes->GetBufferPointer(),vsBytes->GetBufferSize(),nullptr,&vs),"Create vertex shader");
    Check(d->CreatePixelShader(psBytes->GetBufferPointer(),psBytes->GetBufferSize(),nullptr,&ps),"Create pixel shader");
    D3D11_INPUT_ELEMENT_DESC pos{"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0};
    Check(d->CreateInputLayout(&pos,1,vsBytes->GetBufferPointer(),vsBytes->GetBufferSize(),&layout),"Create mesh layout");
    auto vb=Buffer(d,verticesCount*12,D3D11_BIND_VERTEX_BUFFER,vertices);
    auto ib=Buffer(d,indexCount*4,D3D11_BIND_INDEX_BUFFER,indices);
    auto cb=Buffer(d,16,D3D11_BIND_CONSTANT_BUFFER,nullptr);
    D3D11_RASTERIZER_DESC rd{};rd.CullMode=D3D11_CULL_NONE;rd.FillMode=D3D11_FILL_SOLID;rd.DepthClipEnable=TRUE;
    ComPtr<ID3D11RasterizerState> raster; Check(d->CreateRasterizerState(&rd,&raster),"Create two-sided rasterizer");
    const D3D11_VIEWPORT vp{0,0,float(w),float(h),0,1};
    const unsigned samples=std::clamp(static_cast<unsigned>(std::ceil(8.*side*side/(double(w)*h))),8u,64u);
    for(unsigned i=0;i<samples;i++)
    {
        const float jx=Halton(i+1,2)-.5f, jy=Halton(i+1,3)-.5f;
        // 주어진 픽셀 중심에서 (jx,jy)만큼 떨어진 샘플을 얻도록 모델의 투영을 반대 방향으로 옮긴다.
        const float jitter[4]={-2*jx/w,2*jy/h,0,0};
        ctx->ClearState(); ctx->UpdateSubresource(cb.Get(),0,nullptr,jitter,0,0);
        UINT stride=12,offset=0; ID3D11Buffer* vertex=vb.Get(); ID3D11Buffer* constant=cb.Get();
        ctx->IASetInputLayout(layout.Get());ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ctx->IASetVertexBuffers(0,1,&vertex,&stride,&offset);ctx->IASetIndexBuffer(ib.Get(),DXGI_FORMAT_R32_UINT,0);
        ctx->RSSetState(raster.Get());ctx->RSSetViewports(1,&vp);
        ctx->VSSetShader(vs.Get(),nullptr,0);ctx->VSSetConstantBuffers(0,1,&constant);ctx->PSSetShader(ps.Get(),nullptr,0);
        ID3D11RenderTargetView* outputs[]={colorR.Get(),zR.Get()};
        ctx->OMSetRenderTargets(2,outputs,dsv.Get());ctx->ClearRenderTargetView(colorR.Get(),background);
        ctx->ClearRenderTargetView(zR.Get(),farZ);ctx->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,1,0);
        ctx->DrawIndexed(indexCount,0,0);ctx->OMSetRenderTargets(0,nullptr,nullptr);
        NVSDK_NGX_D3D11_DLSS_Eval_Params eval{};
        eval.Feature.pInColor=color.Get(); eval.Feature.pInOutput=output.Get(); eval.pInDepth=z.Get();eval.pInMotionVectors=mv.Get();
        eval.InJitterOffsetX=jx;eval.InJitterOffsetY=jy;eval.InRenderSubrectDimensions={w,h};
        eval.InReset=(i==0);eval.InPreExposure=eval.InExposureScale=eval.InMVScaleX=eval.InMVScaleY=1;
        eval.InFrameTimeDeltaInMsec=16.667f;
        Ngx(NGX_D3D11_EVALUATE_DLSS_EXT(ctx,s.feature,s.params,&eval),"Evaluate DLSS");
    }
    D3D11_TEXTURE2D_DESC td{};output->GetDesc(&td);td.Usage=D3D11_USAGE_STAGING;td.BindFlags=0;td.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> read;Check(d->CreateTexture2D(&td,nullptr,&read),"Create output readback");
    ctx->CopyResource(read.Get(),output.Get());D3D11_MAPPED_SUBRESOURCE map{};
    Check(ctx->Map(read.Get(),0,D3D11_MAP_READ,0,&map),"Read evaluated output");
    for(unsigned y=0;y<side;y++)
    {
        auto* row=reinterpret_cast<const DirectX::PackedVector::HALF*>(static_cast<const char*>(map.pData)+y*map.RowPitch);
        for(unsigned x=0;x<side;x++)
        {
            uint32_t pixel=0xff000000;
            for(unsigned k=0;k<3;k++){
                const float linear=std::clamp(DirectX::PackedVector::XMConvertHalfToFloat(row[4*x+k]),0.f,1.f);
                const float srgb=linear<=.0031308f?12.92f*linear:1.055f*std::pow(linear,1.f/2.4f)-.055f;
                pixel|=static_cast<uint32_t>(std::lround(srgb*255.f))<<(8*k);
            }
            pixels[y*side+x]=pixel;
        }
    }
    ctx->Unmap(read.Get(),0);
    std::snprintf(status,capacity,"%s: %ux%u -> %ux%u, %u evaluated samples",dlaa?"DLAA":"DLSS Quality",w,h,side,side,samples);
}
}

extern "C" __declspec(dllexport) HRESULT __cdecl LostArkEvaluateStaticMeshV1(LUID adapter,const float* vertices,
    uint32_t vertexCount,const uint32_t* indices,uint32_t indexCount,uint32_t side,bool dlaa,uint32_t* pixels,char* status,uint32_t capacity)
{
    if(!status || !capacity) return E_INVALIDARG;
    try {
        // NGX 호출은 스레드 안전하지 않으므로 이 모듈에서 시작한 preview는 장치 수명 전체에 걸쳐 직렬화한다.
        static std::mutex lock;
        const std::lock_guard guard(lock);
        Run(adapter,vertices,vertexCount,indices,indexCount,side,dlaa,pixels,status,capacity);
        return S_OK;
    } catch (const std::exception& e) {std::snprintf(status,capacity,"%s",e.what());return E_FAIL;}
    catch (...) {std::snprintf(status,capacity,"Unknown NGX preview failure");return E_FAIL;}
}

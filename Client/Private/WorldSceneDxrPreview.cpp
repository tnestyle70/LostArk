#ifdef _DEBUG
#include "WorldSceneDxrPreview.h"
#include "Model.h"
#include "imgui.h"
#include <d3d12.h>
#include <dxgi1_4.h>
#include <array>
#include <chrono>
#include <cfloat>
#include <cstring>
#include <cmath>
#include <cstdio>
#include <limits>
#include <stdexcept>
#include "WorldSceneDxrPreviewShader.h"
#include "../../Tools/RenderingPipeline/NgxModelPreview/NgxPreviewABI.h"
#include <filesystem>
#include <memory>

#pragma comment(lib, "d3d12.lib")

namespace Client
{
namespace
{
constexpr UINT kSide = 256;
struct MeshInput
{
    std::vector<DirectX::XMFLOAT3> vertices;
    std::vector<uint32_t> indices;
};

void Check(HRESULT result, const char* operation)
{
    if (SUCCEEDED(result)) return;
    char message[200]{};
    std::snprintf(message, sizeof(message), "%s (HRESULT 0x%08lX)", operation, static_cast<unsigned long>(result));
    throw std::runtime_error(message);
}

// 모델 소유 포인터는 클릭한 프레임 안에서만 읽는다. 정점은 실제 index로 참조한 위치를 기준으로
// 정규화해 모델마다 다른 단위, 매우 작은 원본, 원점에서 떨어진 모델을 같은 카메라로 조사한다.
MeshInput CopyGeometry(const Engine::CModel::STATIC_OCCLUSION_MESH& source)
{
    if (!source.positions || source.vertexCount == 0 || source.strideBytes < sizeof(DirectX::XMFLOAT3) ||
        source.indices.empty() || source.indices.size() % 3 || source.indices.size() > UINT32_MAX)
        throw std::runtime_error("Static triangle data is unavailable.");
    MeshInput mesh;
    mesh.vertices.resize(source.vertexCount);
    mesh.indices.assign(source.indices.begin(), source.indices.end());
    const auto* bytes = reinterpret_cast<const unsigned char*>(source.positions);
    for (size_t i = 0; i < mesh.vertices.size(); ++i)
        std::memcpy(&mesh.vertices[i], bytes + i * source.strideBytes, sizeof(DirectX::XMFLOAT3));
    double lo[3] = {DBL_MAX, DBL_MAX, DBL_MAX}, hi[3] = {-DBL_MAX, -DBL_MAX, -DBL_MAX};
    for (const auto index : mesh.indices)
    {
        if (index >= mesh.vertices.size()) throw std::runtime_error("Static triangle index is invalid.");
        const auto& v = mesh.vertices[index];
        const double xyz[] = {v.x, v.y, v.z};
        for (int axis = 0; axis < 3; ++axis)
        {
            if (!std::isfinite(xyz[axis])) throw std::runtime_error("Non-finite static triangle position.");
            lo[axis] = std::min(lo[axis], xyz[axis]);
            hi[axis] = std::max(hi[axis], xyz[axis]);
        }
    }
    const double radius = 0.5 * std::hypot(hi[0]-lo[0], hi[1]-lo[1], hi[2]-lo[2]);
    if (!(radius > 0)) throw std::runtime_error("The mesh has zero extent.");
    for (auto& vertex : mesh.vertices)
    {
        vertex = {static_cast<float>((vertex.x - (lo[0] + hi[0]) * 0.5) / radius),
                  static_cast<float>((vertex.y - (lo[1] + hi[1]) * 0.5) / radius),
                  static_cast<float>((vertex.z - (lo[2] + hi[2]) * 0.5) / radius)};
    }
    return mesh;
}

ComPtr<ID3D12Resource> Buffer(ID3D12Device* device, UINT64 bytes, D3D12_HEAP_TYPE type,
    D3D12_RESOURCE_STATES state, D3D12_RESOURCE_FLAGS flags = D3D12_RESOURCE_FLAG_NONE, const void* data = nullptr)
{
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = type;
    heap.CreationNodeMask = heap.VisibleNodeMask = 1;
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    desc.Width = bytes;
    desc.Height = desc.DepthOrArraySize = desc.MipLevels = desc.SampleDesc.Count = 1;
    desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    desc.Flags = flags;
    ComPtr<ID3D12Resource> result;
    Check(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, state,
        nullptr, IID_PPV_ARGS(&result)), "Allocate DXR buffer");
    if (data)
    {
        void* mapped = nullptr;
        D3D12_RANGE noRead{};
        Check(result->Map(0, &noRead, &mapped), "Map DXR input");
        std::memcpy(mapped, data, static_cast<size_t>(bytes));
        result->Unmap(0, nullptr);
    }
    return result;
}

struct Acceleration
{
    ComPtr<ID3D12Resource> structure, scratch;
};
// BLAS와 TLAS 모두 build 결과가 다음 단계의 GPU 입력이다. 각각 별도 scratch를 소유하고
// UAV barrier를 넣어 같은 command list의 TLAS build 및 RayQuery가 완성된 결과를 읽게 한다.
Acceleration BuildAS(ID3D12Device5* device, ID3D12GraphicsCommandList4* list,
    const D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_INPUTS& input)
{
    D3D12_RAYTRACING_ACCELERATION_STRUCTURE_PREBUILD_INFO info{};
    device->GetRaytracingAccelerationStructurePrebuildInfo(&input, &info);
    Acceleration as{
        Buffer(device, info.ResultDataMaxSizeInBytes, D3D12_HEAP_TYPE_DEFAULT,
            D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS),
        Buffer(device, info.ScratchDataSizeInBytes, D3D12_HEAP_TYPE_DEFAULT,
            D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS)};
    D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_DESC build{};
    build.Inputs = input;
    build.DestAccelerationStructureData = as.structure->GetGPUVirtualAddress();
    build.ScratchAccelerationStructureData = as.scratch->GetGPUVirtualAddress();
    list->BuildRaytracingAccelerationStructure(&build, 0, nullptr);
    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
    barrier.UAV.pResource = as.structure.Get();
    list->ResourceBarrier(1, &barrier);
    return as;
}

// 사용자가 선택한 모델만 독립된 동일 GPU queue에서 한 번 추적한다. Engine의 프레임, swap chain,
// scene 깊이와 resource state를 빌리지 않는다. 모든 COM 자원은 fence 완료까지 이 작업이 소유한다.
std::filesystem::path NgxBridgePath()
{
    wchar_t local[32768]{};
    const DWORD count = GetEnvironmentVariableW(L"LOCALAPPDATA", local, static_cast<DWORD>(std::size(local)));
    if (!count || count >= std::size(local)) return {};
    return std::filesystem::path(local) / L"LostArk/Graphics/NgxPreview/LostArkNgxPreview.dll";
}

enum class PreviewMethod { Dxr, Dlaa, DlssQuality };

std::vector<uint32_t> Trace(ComPtr<IDXGIAdapter> adapter, const MeshInput& mesh)
{
    ComPtr<ID3D12Device5> device;
    Check(D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&device)), "Open DXR device on display adapter");
    D3D12_FEATURE_DATA_D3D12_OPTIONS5 options{};
    D3D12_FEATURE_DATA_SHADER_MODEL sm{D3D_SHADER_MODEL_6_5};
    if (FAILED(device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS5, &options, sizeof(options))) ||
        options.RaytracingTier < D3D12_RAYTRACING_TIER_1_1 ||
        FAILED(device->CheckFeatureSupport(D3D12_FEATURE_SHADER_MODEL, &sm, sizeof(sm))) || sm.HighestShaderModel < D3D_SHADER_MODEL_6_5)
        throw std::runtime_error("This adapter needs DXR Tier 1.1 and Shader Model 6.5.");

    const D3D12_COMMAND_QUEUE_DESC queueDesc{};
    ComPtr<ID3D12CommandQueue> queue;
    Check(device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&queue)), "Create preview queue");
    ComPtr<ID3D12CommandAllocator> allocator;
    Check(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&allocator)), "Create allocator");
    ComPtr<ID3D12GraphicsCommandList4> list;
    Check(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator.Get(), nullptr, IID_PPV_ARGS(&list)), "Open preview commands");

    std::array<D3D12_ROOT_PARAMETER, 5> params{};
    for (UINT i = 0; i < 3; ++i)
    {
        params[i].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
        params[i].Descriptor.ShaderRegister = i;
    }
    params[3].ParameterType = D3D12_ROOT_PARAMETER_TYPE_UAV;
    params[4].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    params[4].Constants.Num32BitValues = 1;
    D3D12_ROOT_SIGNATURE_DESC rootDesc{};
    rootDesc.NumParameters = static_cast<UINT>(params.size());
    rootDesc.pParameters = params.data();
    ComPtr<ID3DBlob> signature;
    Check(D3D12SerializeRootSignature(&rootDesc, D3D_ROOT_SIGNATURE_VERSION_1, &signature, nullptr), "Serialize preview bindings");
    ComPtr<ID3D12RootSignature> root;
    Check(device->CreateRootSignature(0, signature->GetBufferPointer(), signature->GetBufferSize(), IID_PPV_ARGS(&root)), "Create preview bindings");
    D3D12_COMPUTE_PIPELINE_STATE_DESC psoDesc{};
    psoDesc.pRootSignature = root.Get();
    psoDesc.CS = {g_WorldSceneDxrPreview, sizeof(g_WorldSceneDxrPreview)};
    ComPtr<ID3D12PipelineState> pipeline;
    Check(device->CreateComputePipelineState(&psoDesc, IID_PPV_ARGS(&pipeline)), "Create ray-query pipeline");

    auto vertices = Buffer(device.Get(), mesh.vertices.size()*sizeof(mesh.vertices.front()), D3D12_HEAP_TYPE_UPLOAD,
        D3D12_RESOURCE_STATE_GENERIC_READ, D3D12_RESOURCE_FLAG_NONE, mesh.vertices.data());
    auto indices = Buffer(device.Get(), mesh.indices.size()*sizeof(uint32_t), D3D12_HEAP_TYPE_UPLOAD,
        D3D12_RESOURCE_STATE_GENERIC_READ, D3D12_RESOURCE_FLAG_NONE, mesh.indices.data());
    D3D12_RAYTRACING_GEOMETRY_DESC geometry{};
    geometry.Type = D3D12_RAYTRACING_GEOMETRY_TYPE_TRIANGLES;
    geometry.Flags = D3D12_RAYTRACING_GEOMETRY_FLAG_OPAQUE;
    geometry.Triangles.VertexFormat = DXGI_FORMAT_R32G32B32_FLOAT;
    geometry.Triangles.VertexCount = static_cast<UINT>(mesh.vertices.size());
    geometry.Triangles.VertexBuffer = {vertices->GetGPUVirtualAddress(), sizeof(mesh.vertices.front())};
    geometry.Triangles.IndexFormat = DXGI_FORMAT_R32_UINT;
    geometry.Triangles.IndexCount = static_cast<UINT>(mesh.indices.size());
    geometry.Triangles.IndexBuffer = indices->GetGPUVirtualAddress();
    D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_INPUTS build{};
    build.Type = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL;
    build.Flags = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_BUILD;
    build.NumDescs = 1;
    build.pGeometryDescs = &geometry;
    auto bottom = BuildAS(device.Get(), list.Get(), build);
    D3D12_RAYTRACING_INSTANCE_DESC instance{};
    instance.Transform[0][0] = instance.Transform[1][1] = instance.Transform[2][2] = 1;
    instance.InstanceMask = 255;
    instance.AccelerationStructure = bottom.structure->GetGPUVirtualAddress();
    auto instances = Buffer(device.Get(), sizeof(instance), D3D12_HEAP_TYPE_UPLOAD,
        D3D12_RESOURCE_STATE_GENERIC_READ, D3D12_RESOURCE_FLAG_NONE, &instance);
    build.Type = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL;
    build.InstanceDescs = instances->GetGPUVirtualAddress();
    auto top = BuildAS(device.Get(), list.Get(), build);

    constexpr UINT bytes = kSide * kSide * sizeof(uint32_t);
    auto image = Buffer(device.Get(), bytes, D3D12_HEAP_TYPE_DEFAULT, D3D12_RESOURCE_STATE_UNORDERED_ACCESS,
        D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
    auto readback = Buffer(device.Get(), bytes, D3D12_HEAP_TYPE_READBACK, D3D12_RESOURCE_STATE_COPY_DEST);
    list->SetComputeRootSignature(root.Get());
    list->SetPipelineState(pipeline.Get());
    list->SetComputeRootShaderResourceView(0, top.structure->GetGPUVirtualAddress());
    list->SetComputeRootShaderResourceView(1, vertices->GetGPUVirtualAddress());
    list->SetComputeRootShaderResourceView(2, indices->GetGPUVirtualAddress());
    list->SetComputeRootUnorderedAccessView(3, image->GetGPUVirtualAddress());
    list->SetComputeRoot32BitConstant(4, kSide, 0);
    list->Dispatch(kSide / 8, kSide / 8, 1);
    D3D12_RESOURCE_BARRIER transition{};
    transition.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    transition.Transition = {image.Get(), D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
        D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COPY_SOURCE};
    list->ResourceBarrier(1, &transition);
    list->CopyBufferRegion(readback.Get(), 0, image.Get(), 0, bytes);
    Check(list->Close(), "Close preview commands");
    ComPtr<ID3D12Fence> fence;
    Check(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)), "Create completion fence");
    ID3D12CommandList* commands[]{list.Get()};
    queue->ExecuteCommandLists(1, commands);
    Check(queue->Signal(fence.Get(), 1), "Signal preview completion");
    Check(fence->SetEventOnCompletion(1, nullptr), "Wait for preview completion");
    Check(device->GetDeviceRemovedReason(), "Read preview device state");
    std::vector<uint32_t> pixels(kSide * kSide);
    void* mapped = nullptr;
    D3D12_RANGE readRange{0, bytes};
    Check(readback->Map(0, &readRange, &mapped), "Read ray-query output");
    std::memcpy(pixels.data(), mapped, bytes);
    D3D12_RANGE noWrite{};
    readback->Unmap(0, &noWrite);
    return pixels;
}

// 동일한 선택 ID/ticket에 DXR과 NGX가 서로 다른 결과를 남긴다. 별도 D3D 장치 생성도 원래 adapter LUID를 따른다.
std::pair<std::vector<uint32_t>, std::string> BuildPreview(ComPtr<ID3D11Device> display, MeshInput mesh, PreviewMethod method)
{
    ComPtr<IDXGIDevice> dxgi;
    Check(display.As(&dxgi), "Find display device");
    ComPtr<IDXGIAdapter> adapter;
    Check(dxgi->GetAdapter(&adapter), "Find display adapter");
    if (method == PreviewMethod::Dxr)
        return {Trace(adapter, mesh), "DXR: mesh-local opaque triangles, directional light and self-shadows."};
    const auto path = NgxBridgePath();
    using Module = std::unique_ptr<std::remove_pointer_t<HMODULE>, decltype(&FreeLibrary)>;
    Module module(path.empty() ? nullptr : LoadLibraryExW(path.c_str(), nullptr,
        LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32), &FreeLibrary);
    if (!module) throw std::runtime_error("Install the optional local bridge with Install-NgxModelPreview.ps1.");
    auto evaluate = reinterpret_cast<LostArkNgxPreviewFn>(GetProcAddress(module.get(), "LostArkEvaluateStaticMeshV1"));
    if (!evaluate) throw std::runtime_error("The installed preview bridge needs to be rebuilt.");
    DXGI_ADAPTER_DESC desc{};
    Check(adapter->GetDesc(&desc), "Read adapter ID");
    static_assert(sizeof(DirectX::XMFLOAT3) == sizeof(float) * 3);
    std::vector<uint32_t> pixels(kSide * kSide);
    char status[256]{};
    if (FAILED(evaluate(desc.AdapterLuid, &mesh.vertices.front().x, static_cast<uint32_t>(mesh.vertices.size()),
        mesh.indices.data(), static_cast<uint32_t>(mesh.indices.size()), kSide, method == PreviewMethod::Dlaa,
        pixels.data(), status, sizeof(status))))
        throw std::runtime_error(status);
    return {std::move(pixels),status};
}
}

void CWorldSceneDxrPreview::BeginFrame()
{
    if (m_DrawListView && (!ImGui::GetCurrentContext() || ImGui::GetFrameCount() != m_DrawFrame))
        m_DrawListView.Reset();
}

void CWorldSceneDxrPreview::Invalidate()
{
    ++m_Ticket;
    m_Model.reset();
    m_View.Reset();
    m_Status.clear();
}

void CWorldSceneDxrPreview::Draw(const std::shared_ptr<Engine::CModel>& model, uint32_t mesh, uint64_t placement, bool deploy)
{
    if (m_Model.lock() != model || m_Mesh != mesh || m_Placement != placement || m_Deploy != deploy)
    {
        Invalidate();
        m_Model = model;
        m_Mesh = mesh;
        m_Placement = placement;
        m_Deploy = deploy;
    }
    if (m_Work.valid() && m_Work.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
    {
        try
        {
            auto [pixels, resultLabel] = m_Work.get();
            if (m_Submitted == m_Ticket)
            {
                D3D11_TEXTURE2D_DESC desc{};
                desc.Width = desc.Height = kSide;
                desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
                desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
                desc.Usage = D3D11_USAGE_IMMUTABLE;
                desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
                const D3D11_SUBRESOURCE_DATA data{pixels.data(), kSide * sizeof(uint32_t), 0};
                ComPtr<ID3D11Texture2D> texture;
                Check(m_Device->CreateTexture2D(&desc, &data, &texture), "Create preview texture");
                ComPtr<ID3D11ShaderResourceView> view;
                Check(m_Device->CreateShaderResourceView(texture.Get(), nullptr, &view), "Create preview view");
                m_View = std::move(view);
                m_ResultLabel = std::move(resultLabel);
                m_Status.clear();
            }
        }
        catch (const std::exception& e) { if (m_Submitted == m_Ticket) m_Status = e.what(); }
    }

    Engine::CModel::STATIC_OCCLUSION_MESH source;
    const bool available = model->Try_GetStaticOcclusionMesh(mesh, source);
    ImGui::BeginDisabled(!available || m_Work.valid());
    const auto submit = [&](PreviewMethod method)
    {
        try
        {
            m_Work = std::async(std::launch::async, BuildPreview, m_Device, CopyGeometry(source), method);
            m_Submitted = m_Ticket;
            m_Status.clear();
        }
        catch (const std::exception& e) { m_Status = e.what(); }
    };
    if (ImGui::Button("Trace mesh and self-shadows (DXR)")) submit(PreviewMethod::Dxr);
    if (ImGui::Button("Evaluate DLAA (static mesh)")) submit(PreviewMethod::Dlaa);
    if (ImGui::Button("Evaluate DLSS Quality (static mesh)")) submit(PreviewMethod::DlssQuality);
    ImGui::EndDisabled();
    if (!available) ImGui::TextDisabled("Requires static LOD0 triangle data.");
    if (m_Work.valid()) ImGui::TextDisabled("Rendering selected geometry...");
    if (!m_Status.empty()) ImGui::TextWrapped("%s", m_Status.c_str());
    if (m_View)
    {
        m_DrawFrame = ImGui::GetFrameCount();
        m_DrawListView = m_View;
        ImGui::Image(m_View.Get(), ImVec2(static_cast<float>(kSide), static_cast<float>(kSide)));
        ImGui::TextWrapped("%s", m_ResultLabel.c_str());
    }
}
}
#endif

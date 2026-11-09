#include <DirectXPackedVector.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <d3d12.h>
#include <dxgi1_6.h>
#include <filesystem>
#include <fstream>
#include <nvsdk_ngx_helpers.h>
#include <stdexcept>
#include <string>
#include <vector>
#include <windows.h>
#include <wrl/client.h>

using DirectX::PackedVector::HALF;
using Microsoft::WRL::ComPtr;
namespace fs = std::filesystem;

namespace
{
void Check(HRESULT result, const char *step)
{
    if (FAILED(result))
        throw std::runtime_error(std::string(step) + " failed: " + std::to_string(result));
}
void Ngx(NVSDK_NGX_Result result, const char *step)
{
    std::printf("%s=0x%08X\n", step, unsigned(result));
    if (NVSDK_NGX_FAILED(result))
        throw std::runtime_error(step);
}

// 한 번의 캡처 비교만 수행하는 별도 장치다. 제품 swap chain·창·렌더링 설정을 건드리지 않는다.
struct ReplayDevice final
{
    ComPtr<ID3D12Device> device;
    ComPtr<ID3D12CommandQueue> queue;
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> list;
    ComPtr<ID3D12Fence> fence;
    UINT64 serial = 0;
    NVSDK_NGX_Parameter *params = nullptr;
    NVSDK_NGX_Handle *feature = nullptr;
    bool initialized = false;

    ReplayDevice()
    {
        ComPtr<IDXGIFactory1> factory;
        Check(CreateDXGIFactory1(IID_PPV_ARGS(&factory)), "DXGI factory");
        for (UINT i = 0;; ++i)
        {
            ComPtr<IDXGIAdapter1> adapter;
            Check(factory->EnumAdapters1(i, &adapter), "Find NVIDIA adapter");
            DXGI_ADAPTER_DESC1 desc{};
            Check(adapter->GetDesc1(&desc), "Adapter description");
            if (desc.VendorId != 0x10de || (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE))
                continue;
            Check(D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&device)),
                  "Create D3D12 device");
            char name[512]{};
            WideCharToMultiByte(CP_UTF8, 0, desc.Description, -1, name, sizeof(name), nullptr, nullptr);
            std::printf("adapter=%s\n", name);
            break;
        }
        D3D12_COMMAND_QUEUE_DESC desc{};
        Check(device->CreateCommandQueue(&desc, IID_PPV_ARGS(&queue)), "Direct queue");
        Check(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&allocator)), "Allocator");
        Check(
            device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator.Get(), nullptr, IID_PPV_ARGS(&list)),
            "Command list");
        Check(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)), "Fence");
    }
    ~ReplayDevice()
    {
        if (feature)
            NVSDK_NGX_D3D12_ReleaseFeature(feature);
        if (params)
            NVSDK_NGX_D3D12_DestroyParameters(params);
        if (initialized)
            NVSDK_NGX_D3D12_Shutdown1(device.Get());
    }
    void Submit()
    {
        Check(list->Close(), "Close list");
        ID3D12CommandList *lists[]{list.Get()};
        queue->ExecuteCommandLists(1, lists);
        Check(queue->Signal(fence.Get(), ++serial), "Signal fence");
        HANDLE event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (!event)
            throw std::runtime_error("Create fence event");
        HRESULT result = fence->SetEventOnCompletion(serial, event);
        if (SUCCEEDED(result) && WaitForSingleObject(event, 60000) != WAIT_OBJECT_0)
            result = HRESULT_FROM_WIN32(ERROR_TIMEOUT);
        CloseHandle(event);
        Check(result, "Wait for GPU");
        Check(device->GetDeviceRemovedReason(), "Device status");
        Check(allocator->Reset(), "Reset allocator");
        Check(list->Reset(allocator.Get(), nullptr), "Reset list");
    }
    ComPtr<ID3D12Resource> Texture(UINT width, UINT height, DXGI_FORMAT format, bool output)
    {
        D3D12_HEAP_PROPERTIES heap{};
        heap.Type = D3D12_HEAP_TYPE_DEFAULT;
        D3D12_RESOURCE_DESC desc{};
        desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        desc.Width = width;
        desc.Height = height;
        desc.DepthOrArraySize = desc.MipLevels = 1;
        desc.Format = format;
        desc.SampleDesc.Count = 1;
        desc.Flags = output ? D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS : D3D12_RESOURCE_FLAG_NONE;
        ComPtr<ID3D12Resource> texture;
        Check(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
                                              output ? D3D12_RESOURCE_STATE_UNORDERED_ACCESS
                                                     : D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,
                                              nullptr, IID_PPV_ARGS(&texture)),
              "Create frame texture");
        return texture;
    }
    // D3D12의 RowPitch를 지켜 업로드/읽기 행을 옮긴 후 다음 평가가 기대하는 자원 상태로 복원한다.
    void Transfer(ID3D12Resource *texture, void *data, UINT stride, bool upload)
    {
        const auto textureDesc = texture->GetDesc();
        D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint{};
        UINT rows = 0;
        UINT64 rowBytes = 0, bytes = 0;
        device->GetCopyableFootprints(&textureDesc, 0, 1, 0, &footprint, &rows, &rowBytes, &bytes);
        if (stride != rowBytes)
            throw std::runtime_error("Invalid transfer pitch");
        D3D12_HEAP_PROPERTIES heap{};
        heap.Type = upload ? D3D12_HEAP_TYPE_UPLOAD : D3D12_HEAP_TYPE_READBACK;
        D3D12_RESOURCE_DESC desc{};
        desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        desc.Width = bytes;
        desc.Height = 1;
        desc.DepthOrArraySize = desc.MipLevels = 1;
        desc.SampleDesc.Count = 1;
        desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        ComPtr<ID3D12Resource> buffer;
        Check(
            device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
                                            upload ? D3D12_RESOURCE_STATE_GENERIC_READ : D3D12_RESOURCE_STATE_COPY_DEST,
                                            nullptr, IID_PPV_ARGS(&buffer)),
            "Create transfer buffer");
        const auto copyRows = [&] {
            unsigned char *mapped = nullptr;
            Check(buffer->Map(0, nullptr, reinterpret_cast<void **>(&mapped)), "Map transfer buffer");
            for (UINT row = 0; row < rows; ++row)
            {
                auto *gpuRow = mapped + footprint.Offset + row * footprint.Footprint.RowPitch;
                auto *cpuRow = static_cast<unsigned char *>(data) + size_t(row) * stride;
                std::memcpy(upload ? gpuRow : cpuRow, upload ? cpuRow : gpuRow, stride);
            }
            buffer->Unmap(0, nullptr);
        };
        if (upload)
            copyRows();
        D3D12_TEXTURE_COPY_LOCATION mem{}, image{};
        mem.pResource = buffer.Get();
        mem.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        mem.PlacedFootprint = footprint;
        image.pResource = texture;
        image.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        D3D12_RESOURCE_BARRIER transition{};
        transition.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        transition.Transition = {texture, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
                                 upload ? D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE
                                        : D3D12_RESOURCE_STATE_UNORDERED_ACCESS,
                                 upload ? D3D12_RESOURCE_STATE_COPY_DEST : D3D12_RESOURCE_STATE_COPY_SOURCE};
        list->ResourceBarrier(1, &transition);
        list->CopyTextureRegion(upload ? &image : &mem, 0, 0, 0, upload ? &mem : &image, nullptr);
        std::swap(transition.Transition.StateBefore, transition.Transition.StateAfter);
        list->ResourceBarrier(1, &transition);
        Submit();
        if (!upload)
            copyRows();
    }
};

void ReadExact(const fs::path &path, void *data, size_t bytes)
{
    std::ifstream file(path, std::ios::binary);
    if (fs::file_size(path) != bytes || !file.read(static_cast<char *>(data), bytes))
        throw std::runtime_error("Unexpected capture input length");
}

void EvaluatePair(const fs::path &featureDir, const fs::path &pack, const fs::path &output, bool dlaa)
{
    unsigned w = 0, h = 0;
    if (!(std::ifstream(pack / L"dimensions.txt") >> w >> h) || !w || !h || w > 8192 || h > 8192)
        throw std::runtime_error("Invalid capture dimensions");
    const UINT targetW = dlaa ? w : w + (w + 1) / 2, targetH = dlaa ? h : h + (h + 1) / 2;
    ReplayDevice gpu;
    const wchar_t *paths[]{featureDir.c_str()};
    NVSDK_NGX_FeatureCommonInfo info{};
    info.PathListInfo = {paths, 1};
    const auto cache = pack / L"ngx-cache";
    fs::create_directory(cache);
    Ngx(NVSDK_NGX_D3D12_Init_with_ProjectID("7cd87636-b62a-4b51-9796-64a2e59c5512", NVSDK_NGX_ENGINE_TYPE_CUSTOM, "1.0",
                                            cache.c_str(), gpu.device.Get(), &info),
        "init");
    gpu.initialized = true;
    Ngx(NVSDK_NGX_D3D12_GetCapabilityParameters(&gpu.params), "capabilities");
    int available = 0;
    Ngx(gpu.params->Get(NVSDK_NGX_Parameter_SuperSampling_Available, &available), "querySupport");
    if (!available)
        throw std::runtime_error("NGX Super Sampling is unavailable on this adapter");
    const auto mode = dlaa ? NVSDK_NGX_PerfQuality_Value_DLAA : NVSDK_NGX_PerfQuality_Value_MaxQuality;
    UINT optW = 0, optH = 0, maxW = 0, maxH = 0, minW = 0, minH = 0;
    float sharpness = 0;
    Ngx(NGX_DLSS_GET_OPTIMAL_SETTINGS(gpu.params, targetW, targetH, mode, &optW, &optH, &maxW, &maxH, &minW, &minH,
                                      &sharpness),
        "optimalExtent");
    if (w < minW || h < minH || w > maxW || h > maxH)
        throw std::runtime_error("Capture extent falls outside the chosen NGX mode range");
    std::printf("capture=%ux%u optimal=%ux%u target=%ux%u\n", w, h, optW, optH, targetW, targetH);
    NVSDK_NGX_DLSS_Create_Params create{};
    create.Feature = {w, h, targetW, targetH, mode};
    // 디스플레이용 SDR 캡처다. 실제 HDR 장면용 플래그·자동 노출이나 존재하지 않는 jitter를 추가하지 않는다.
    create.InFeatureCreateFlags = NVSDK_NGX_DLSS_Feature_Flags_MVLowRes;
    Ngx(NGX_D3D12_CREATE_DLSS_EXT(gpu.list.Get(), 1, 1, &gpu.feature, gpu.params, &create), "createFeature");
    gpu.Submit();
    const auto color = gpu.Texture(w, h, DXGI_FORMAT_R16G16B16A16_FLOAT, false);
    const auto depth = gpu.Texture(w, h, DXGI_FORMAT_R32_FLOAT, false);
    const auto motion = gpu.Texture(w, h, DXGI_FORMAT_R16G16_FLOAT, false);
    const auto result = gpu.Texture(targetW, targetH, DXGI_FORMAT_R16G16B16A16_FLOAT, true);
    unsigned resetSecond = 0;
    if (!(std::ifstream(pack / L"history.txt") >> resetSecond) || resetSecond > 1)
        throw std::runtime_error("Invalid history-reset metadata");
    const size_t pixels = size_t(w) * h;
    std::vector<unsigned char> rgba(pixels * 4);
    std::vector<HALF> fp16(pixels * 4), flow(pixels * 2), readback(size_t(targetW) * targetH * 4);
    std::vector<float> z(pixels);
    for (unsigned i = 0; i < 2; i++)
    {
        const std::string index = std::to_string(i);
        ReadExact(pack / (index + ".rgba"), rgba.data(), rgba.size());
        ReadExact(pack / (index + ".r32"), z.data(), z.size() * sizeof(float));
        ReadExact(pack / (index + ".rg16"), flow.data(), flow.size() * sizeof(HALF));
        for (size_t k = 0; k < rgba.size(); k++)
            fp16[k] = DirectX::PackedVector::XMConvertFloatToHalf(rgba[k] / 255.f);
        gpu.Transfer(color.Get(), fp16.data(), w * 8, true);
        gpu.Transfer(depth.Get(), z.data(), w * 4, true);
        gpu.Transfer(motion.Get(), flow.data(), w * 4, true);
        NVSDK_NGX_D3D12_DLSS_Eval_Params eval{};
        eval.Feature.pInColor = color.Get();
        eval.Feature.pInOutput = result.Get();
        eval.pInDepth = depth.Get();
        eval.pInMotionVectors = motion.Get();
        eval.InRenderSubrectDimensions = {w, h};
        eval.InPreExposure = eval.InExposureScale = eval.InMVScaleX = eval.InMVScaleY = 1.f;
        eval.InReset = i == 0 || resetSecond;
        Ngx(NGX_D3D12_EVALUATE_DLSS_EXT(gpu.list.Get(), gpu.feature, gpu.params, &eval), "evaluate");
        gpu.Submit();
        gpu.Transfer(result.Get(), readback.data(), targetW * 8, false);
        // 이 캡처에는 UI alpha가 없고 NGX의 alpha upscaling도 끄므로 RGB readback만 보존한다.
        for (size_t channel = 3; channel < readback.size(); channel += 4)
            readback[channel] = DirectX::PackedVector::XMConvertFloatToHalf(1.f);
        std::ofstream file(output / (index + ".rgba16f"), std::ios::binary);
        file.exceptions(std::ios::badbit | std::ios::failbit);
        file.write(reinterpret_cast<const char *>(readback.data()), readback.size() * sizeof(HALF));
        file.close();
    }
    std::ofstream receipt(output / L"dimensions.txt");
    receipt.exceptions(std::ios::badbit | std::ios::failbit);
    receipt << optW << " " << optH << " " << targetW << " " << targetH << "\n";
    receipt.close();
}
} // namespace

int wmain(int argc, wchar_t **argv)
{
    try
    {
        if (argc != 5 || (std::wstring(argv[1]) != L"quality" && std::wstring(argv[1]) != L"dlaa"))
            throw std::invalid_argument("Expected mode, feature directory, input pack and new staging directory");
        EvaluatePair(fs::absolute(argv[2]), fs::absolute(argv[3]), fs::absolute(argv[4]),
                     std::wstring(argv[1]) == L"dlaa");
        return 0;
    }
    catch (const std::exception &error)
    {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}

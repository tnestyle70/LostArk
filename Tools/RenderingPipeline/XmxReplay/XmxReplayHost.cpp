#include "XmxPort.h"

static void hr(HRESULT code)
{
    if (FAILED(code))
    {
        char x[40];
        sprintf_s(x, "HRESULT 0x%08lX", code);
        throw std::runtime_error(x);
    }
}
// 명시적 입력/출력 전송마다 GPU fence를 기다리는 오프라인 장치다. 대기 시간은 게임 지연 측정값이 아니다.
struct GPU
{
    ComPtr<ID3D12Device> device;
    ComPtr<ID3D12CommandQueue> q;
    ComPtr<ID3D12CommandAllocator> alloc;
    ComPtr<ID3D12GraphicsCommandList> list;
    ComPtr<ID3D12Fence> fence;
    UINT64 serial = 0;
    GPU()
    {
        ComPtr<IDXGIFactory1> factory;
        hr(CreateDXGIFactory1(IID_PPV_ARGS(&factory)));
        ComPtr<IDXGIAdapter1> adapter;
        for (unsigned i = 0;; ++i)
        {
            hr(factory->EnumAdapters1(i, adapter.ReleaseAndGetAddressOf()));
            DXGI_ADAPTER_DESC1 desc{};
            hr(adapter->GetDesc1(&desc));
            if (desc.VendorId == 0x10de)
            {
                char n[200]{};
                WideCharToMultiByte(CP_UTF8, 0, desc.Description, -1, n, sizeof(n), nullptr, nullptr);
                printf("GPU=%s\n", n);
                break;
            }
        }
        hr(D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&device)));
        D3D12_COMMAND_QUEUE_DESC desc{};
        hr(device->CreateCommandQueue(&desc, IID_PPV_ARGS(&q)));
        hr(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&alloc)));
        hr(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, alloc.Get(), nullptr, IID_PPV_ARGS(&list)));
        hr(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)));
    }
    void run()
    {
        hr(list->Close());
        ID3D12CommandList *lists[] = {list.Get()};
        q->ExecuteCommandLists(1, lists);
        hr(q->Signal(fence.Get(), ++serial));
        HANDLE ev = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        hr(fence->SetEventOnCompletion(serial, ev));
        auto result = WaitForSingleObject(ev, 60000);
        CloseHandle(ev);
        if (result != WAIT_OBJECT_0)
            throw std::runtime_error("GPU timeout");
        hr(device->GetDeviceRemovedReason());
        hr(alloc->Reset());
        hr(list->Reset(alloc.Get(), nullptr));
    }
    ComPtr<ID3D12Resource> texture(unsigned width, unsigned height, DXGI_FORMAT f, D3D12_RESOURCE_STATES state,
                                   D3D12_RESOURCE_FLAGS flags)
    {
        D3D12_RESOURCE_DESC d{};
        d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        d.Width = width;
        d.Height = height;
        d.DepthOrArraySize = d.MipLevels = 1;
        d.Format = f;
        d.SampleDesc = {1, 0};
        auto res = g::Texture(device.Get(), d, state, flags);
        if (!res)
            throw std::runtime_error("Texture allocation");
        return res;
    }
    ComPtr<ID3D12Resource> buf(UINT64 bytes, D3D12_HEAP_TYPE kind)
    {
        D3D12_HEAP_PROPERTIES heap{};
        heap.Type = kind;
        D3D12_RESOURCE_DESC b{};
        b.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        b.Width = bytes;
        b.Height = b.DepthOrArraySize = b.MipLevels = 1;
        b.SampleDesc = {1, 0};
        b.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        ComPtr<ID3D12Resource> result;
        hr(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &b,
                                           kind == D3D12_HEAP_TYPE_UPLOAD ? D3D12_RESOURCE_STATE_GENERIC_READ
                                                                          : D3D12_RESOURCE_STATE_COPY_DEST,
                                           nullptr, IID_PPV_ARGS(&result)));
        return result;
    }
    void transfer(ID3D12Resource *tex, void *pixels, unsigned stride, D3D12_RESOURCE_STATES state, bool upload)
    {
        auto desc = tex->GetDesc();
        D3D12_PLACED_SUBRESOURCE_FOOTPRINT foot{};
        UINT rows;
        UINT64 rowSize, bytes;
        device->GetCopyableFootprints(&desc, 0, 1, 0, &foot, &rows, &rowSize, &bytes);
        auto buffer = buf(bytes, upload ? D3D12_HEAP_TYPE_UPLOAD : D3D12_HEAP_TYPE_READBACK);
        if (upload)
        {
            unsigned char *dst;
            hr(buffer->Map(0, nullptr, (void **)&dst));
            for (unsigned y = 0; y < rows; ++y)
                memcpy(dst + foot.Offset + y * foot.Footprint.RowPitch, (char *)pixels + y * stride, stride);
            buffer->Unmap(0, nullptr);
        }
        D3D12_TEXTURE_COPY_LOCATION image{};
        image.pResource = tex;
        image.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        D3D12_TEXTURE_COPY_LOCATION mem{};
        mem.pResource = buffer.Get();
        mem.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        mem.PlacedFootprint = foot;
        const auto copying = upload ? D3D12_RESOURCE_STATE_COPY_DEST : D3D12_RESOURCE_STATE_COPY_SOURCE;
        g::Barrier(list.Get(), tex, state, copying);
        list->CopyTextureRegion(upload ? &image : &mem, 0, 0, 0, upload ? &mem : &image, nullptr);
        g::Barrier(list.Get(), tex, copying, state);
        run();
        if (!upload)
        {
            unsigned char *src;
            hr(buffer->Map(0, nullptr, (void **)&src));
            for (unsigned y = 0; y < rows; ++y)
                memcpy((char *)pixels + y * stride, src + foot.Offset + y * foot.Footprint.RowPitch, stride);
            buffer->Unmap(0, nullptr);
        }
    }
};
// 각 호출은 하나의 프레임 쌍만 처리한다. 입력은 이전/현재 RGBA8·R32 NDC depth·RG16 motion과 row-major projection이다.
void ReadExact(const std::filesystem::path &path, void *data, size_t bytes)
{
    std::ifstream input(path, std::ios::binary);
    if (std::filesystem::file_size(path) != bytes || !input.read(static_cast<char *>(data), bytes))
        throw std::runtime_error("Unexpected packed file length: " + path.filename().string());
}
void WriteImage(const std::filesystem::path &path, const std::vector<uint32_t> &pixels)
{
    if (std::filesystem::exists(path))
        throw std::runtime_error("Output already exists");
    std::ofstream out(path, std::ios::binary);
    out.exceptions(std::ios::badbit | std::ios::failbit);
    out.write(reinterpret_cast<const char *>(pixels.data()), pixels.size() * sizeof(uint32_t));
    out.close();
}
void Replay(unsigned multiplier, const std::filesystem::path &pack)
{
    unsigned width = 0, height = 0;
    std::ifstream dimensions(pack / "dimensions.txt");
    if (multiplier < 2 || multiplier > 6 || !(dimensions >> width >> height) || !width || !height || width > 8192 ||
        height > 8192)
        throw std::invalid_argument("Invalid frame count or capture extent");
    if (!g::Preflight())
        throw std::runtime_error("Intel release preflight failed");
    GPU gpu;
    auto color = gpu.texture(width, height, DXGI_FORMAT_R8G8B8A8_UNORM, g::kBackbufferState, D3D12_RESOURCE_FLAG_NONE);
    auto depth = gpu.texture(width, height, DXGI_FORMAT_R32_FLOAT, g::kInputState, D3D12_RESOURCE_FLAG_NONE);
    auto motion = gpu.texture(width, height, DXGI_FORMAT_R16G16_FLOAT, g::kInputState, D3D12_RESOURCE_FLAG_NONE);
    auto output = gpu.texture(width, height, DXGI_FORMAT_R8G8B8A8_UNORM, g::kOutputState,
                              D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
    NVSDK_NGX_Parameter params;
    params.data["DLSSG.Backbuffer"] = color.Get();
    params.data["DLSSG.Depth"] = depth.Get();
    params.data["DLSSG.MVecs"] = motion.Get();
    params.data["DLSSG.OutputInterpolated"] = output.Get();
    params.data["DLSSG.MultiFrameCount"] = multiplier - 1;
    params.data["DLSSG.MvecScaleX"] = 1.f;
    params.data["DLSSG.MvecScaleY"] = 1.f;
    float projection[16]{};
    params.data["DLSSG.CameraViewToClip"] = static_cast<void *>(projection);
    const size_t size = size_t(width) * height;
    std::vector<uint32_t> rgba(size), result(size), velocity(size);
    std::vector<float> ndcDepth(size);
    const auto prefix = "x" + std::to_string(multiplier) + "-";
    for (unsigned frame = 0; frame < 2; ++frame)
    {
        const auto id = std::to_string(frame);
        ReadExact(pack / (id + ".rgba"), rgba.data(), size * 4);
        ReadExact(pack / (id + ".r32"), ndcDepth.data(), size * 4);
        ReadExact(pack / (id + ".rg16"), velocity.data(), size * 4);
        ReadExact(pack / (id + ".projection"), projection, sizeof(projection));
        WriteImage(prefix + "input" + id + ".rgba", rgba);
        gpu.transfer(color.Get(), rgba.data(), width * 4, g::kBackbufferState, true);
        gpu.transfer(depth.Get(), ndcDepth.data(), width * 4, g::kInputState, true);
        gpu.transfer(motion.Get(), velocity.data(), width * 4, g::kInputState, true);
        params.data["DLSSG.Reset"] = frame == 0 ? 1u : 0u;
        // 첫 번째 실프레임은 이전 샘플이 없어 생성의 근거로 쓰지 않는다.
        const auto outputs = frame ? multiplier - 1 : 1;
        for (unsigned index = 1; index <= outputs; ++index)
        {
            params.data["DLSSG.MultiFrameIndex"] = index;
            g::g_last_generated_tick.store(0);
            if (!g::Generate(gpu.list.Get(), &params))
                throw std::runtime_error(g::Snapshot().failure);
            if (g::Get().maxFrames != g::kMaxFrames)
                throw std::runtime_error("The ported multi-frame model was not admitted.");
            gpu.run();
            const bool generated = g::g_last_generated_tick.load() != 0;
            if (frame)
            {
                if (!generated)
                    throw std::runtime_error("Upstream generator repeated the real frame");
                gpu.transfer(output.Get(), result.data(), width * 4, g::kOutputState, false);
                WriteImage(prefix + "generated" + std::to_string(index) + ".rgba", result);
            }
            std::printf("frame=%u output=%u generated=%u capacity=%u\n", frame, index, generated, g::Get().maxFrames);
        }
    }
}
int wmain(int argc, wchar_t **argv)
{
    try
    {
        if (argc != 3)
            throw std::invalid_argument("Usage: XmxReplayHost <multiplier> <frame-pair directory>");
        Replay(std::stoul(argv[1]), argv[2]);
        return 0;
    }
    catch (const std::exception &error)
    {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}

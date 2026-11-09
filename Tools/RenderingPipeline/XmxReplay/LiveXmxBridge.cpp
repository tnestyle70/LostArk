#define LOSTARK_XMX_LIVE 1
#include "XmxPort.h"
#include "../../../Engine/Public/LiveXmxABI.h"
#include <array>
#include <cstdio>
#include <cmath>
#include <future>
#include <chrono>
#include <fstream>
#include <limits>
#include <span>

namespace
{
std::mutex generatorMutex;
// Intel 모델은 동일 프로세스에서 한 번만 게시한다. DLL의 정적 callback을 쓰는 shader/model hook도 같은 수명이다.
bool librariesReady = false, permanentlyFailed = false, destructionFailed = false;
std::future<std::string>& PreparationTask()
{
    // 프로세스 종료의 DLL loader lock 아래에서 future 소멸자가 worker를 join하지 않게 한다.
    // 일반 종료는 Release의 nonblocking poll이 future를 회수한다.
    static auto* task = new std::future<std::string>;
    return *task;
}
struct PreparationPending {};
uint64_t lastFrame = 0;
uint32_t lastMultiplier = 0;

void Require(bool valid, const char* why)
{
    if (!valid) throw std::runtime_error(why);
}

void VerifyFile(const std::filesystem::path& path, uintmax_t size, const char* hash)
{
    Require(std::filesystem::is_regular_file(path) && std::filesystem::file_size(path) == size, "Unexpected runtime file or size");
    std::ifstream source(path, std::ios::binary);
    std::vector<unsigned char> bytes(static_cast<size_t>(size));
    Require(bool(source.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(size))), "Cannot read runtime file");
    sha256_util::Digest digest{};
    Require(sha256_util::Compute(bytes.data(), bytes.size(), digest) && sha256_util::LowerHex(digest) == hash,
        "Runtime file SHA-256 mismatch");
}

void LoadPrivateRuntime()
{
    if (librariesReady) return;
    Require(!permanentlyFailed, "XMX initialization failed; restart to retry");
    HMODULE self = nullptr;
    Require(GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        reinterpret_cast<LPCWSTR>(&LoadPrivateRuntime), &self) != FALSE, "Cannot locate live bridge");
    wchar_t name[32768]{};
    const auto n = GetModuleFileNameW(self, name, static_cast<DWORD>(std::size(name)));
    Require(n > 0 && n < std::size(name), "Cannot locate provider directory");
    const auto folder = std::filesystem::path(name).parent_path();
    const auto fg = folder / L"libxess_fg.dll", ll = folder / L"libxell.dll";
    VerifyFile(fg, 22957432, "ec5e0c65e075570c6ede72618bb666d0be0c2e10b2ea9762c0fe8cb8e375ab27");
    VerifyFile(ll, 415368, "d2030dcd694fda8f2ec7e044b13e6db8f0b56d4ba9113a5efad334e3f3ded8c7");
    VerifyFile(folder / L"renodx-mfgunlock.addon64", 10631680, "05e83998d98b5fcc888aab6036a3ed37cc077857eb86b6544781921a959cea3a");
    Require(!GetModuleHandleW(L"libxess_fg.dll") && !GetModuleHandleW(L"libxell.dll"),
        "Intel FG runtime already owned by another module; keep the existing provider");
    constexpr auto flags = LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32;
    // ShaderPort의 decode trampoline은 프로세스 내 callback을 보관한다. 모듈 교체는 새 실행에서 맡고,
    // 화면 크기·레벨 전환 때는 Release가 GPU context와 이전 texture만 반납한다.
    Require(GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
        reinterpret_cast<LPCWSTR>(&LoadPrivateRuntime), &self) != FALSE, "Cannot pin generator callbacks");
    permanentlyFailed = true;
    Require(LoadLibraryExW(ll.c_str(), nullptr, flags) && LoadLibraryExW(fg.c_str(), nullptr, flags),
        "Cannot load the verified Intel runtime");
    librariesReady = true;
    permanentlyFailed = false;
}

// upstream은 resize 시 기존 context를 보관한다. 이 소비자는 caller가 GPU를 비운 뒤에만
// 해당 버전의 destroy entry를 호출하여 재시작·창 크기 변경에서 history/모델 자원을 누적하지 않는다.
void DestroyIdleContext()
{
    auto& state = g::Get();
    if (state.context)
    {
        const int result = g::Guarded(reinterpret_cast<unsigned char*>(state.fg) + g::kDestroyRva,
            state.context, nullptr, nullptr);
        if (result != 0)
        {
            permanentlyFailed = true;
            destructionFailed = true;
            throw std::runtime_error("The idle Intel generator context could not be retired");
        }
    }
    state.context = nullptr;
    state.frames = {};
    state.outputs = {};
    state.retired.clear();
    state.device.Reset();
    state.width = state.height = state.flags = state.current = 0;
    state.format = DXGI_FORMAT_UNKNOWN;
    state.outputDesc = {};
    state.failed = false;
    lastFrame = 0;
    lastMultiplier = 0;
}

// worker만 원본 context 상태를 만지는 동안 Record와 Release는 wait_for(0)로 즉시 반환한다.
// 호출자가 이전 제출 fence를 확인했으므로 크기가 달라진 context도 worker에서 안전하게 반납할 수 있다.
void PollPreparation()
{
    auto& preparing = PreparationTask();
    if (!preparing.valid()) return;
    if (preparing.wait_for(std::chrono::seconds(0)) != std::future_status::ready) throw PreparationPending{};
    const auto error = preparing.get();
    if (!error.empty())
    {
        permanentlyFailed = true;
        throw std::runtime_error(error);
    }
}

void Prepare(ComPtr<ID3D12Device> device, const D3D12_RESOURCE_DESC& desc)
{
    const auto& state = g::Get();
    if (state.context && state.width == desc.Width && state.height == desc.Height && state.device.Get() == device.Get())
        return;
    PreparationTask() = std::async(std::launch::async, [device = std::move(device), desc]() -> std::string {
        try
        {
            LoadPrivateRuntime();
            if (g::Get().context) DestroyIdleContext();
            // 원본 Prepare는 list의 device를 조회한다. 제품 render list는 worker에 빌려주지 않는다.
            ComPtr<ID3D12CommandAllocator> allocator;
            ComPtr<ID3D12GraphicsCommandList> list;
            Require(SUCCEEDED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&allocator))) &&
                SUCCEEDED(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator.Get(), nullptr,
                    IID_PPV_ARGS(&list))), "Cannot create generator initialization list");
            NVSDK_NGX_Parameter defaults;
            if (!g::Prepare(list.Get(), &defaults, desc)) throw std::runtime_error(g::Snapshot().failure);
            Require(g::Get().maxFrames == g::kMaxFrames, "Verified Intel multi-frame model was not admitted");
            Require(SUCCEEDED(list->Close()), "Generator initialization list rejected");
            return {};
        }
        catch (const std::exception& e) { return e.what(); }
        catch (...) { return "Unexpected generator initialization failure"; }
    });
    throw PreparationPending{};
}

void CheckTexture(ID3D12Resource* resource, ID3D12Device* device, DXGI_FORMAT format,
    uint64_t w, UINT h, bool requireUav)
{
    Require(resource != nullptr, "Missing live frame resource");
    const auto desc = resource->GetDesc();
    Require(desc.Dimension == D3D12_RESOURCE_DIMENSION_TEXTURE2D && desc.Width == w && desc.Height == h &&
        desc.Format == format && desc.DepthOrArraySize == 1 && desc.MipLevels == 1 && desc.SampleDesc.Count == 1 &&
        (!requireUav || (desc.Flags & D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS)), "Mismatched live texture format or extent");
    ComPtr<ID3D12Device> owner;
    Require(SUCCEEDED(resource->GetDevice(IID_PPV_ARGS(&owner))) && owner.Get() == device, "Texture belongs to another device");
}

// 외부 자원의 상태만 소유한다. 실패한 생성도 이미 기록한 명령과 함께 원래 COMMON 상태로 되돌린다.
struct TextureTransitions final
{
    ID3D12GraphicsCommandList* list;
    std::array<std::pair<ID3D12Resource*, D3D12_RESOURCE_STATES>, 9> uses{};
    size_t count = 0;
    void Add(ID3D12Resource* resource, D3D12_RESOURCE_STATES state)
    {
        for (size_t i = 0; i < count; ++i) Require(resource != uses[i].first, "Aliased live frame textures");
        g::Barrier(list, resource, D3D12_RESOURCE_STATE_COMMON, state);
        uses[count++] = {resource, state};
    }
    ~TextureTransitions()
    {
        while (count)
        {
            const auto& [resource, state] = uses[--count];
            g::Barrier(list, resource, state, D3D12_RESOURCE_STATE_COMMON);
        }
    }
};

uint32_t Record(ID3D12GraphicsCommandList* list, const XMX_LIVE_INPUT& in)
{
    PollPreparation();
    Require(!permanentlyFailed, "XMX runtime retired after a native failure");
    Require(list && list->GetType() == D3D12_COMMAND_LIST_TYPE_DIRECT && in.Size == sizeof(XMX_LIVE_INPUT) &&
        in.Multiplier >= 2 && in.Multiplier <= 6 && in.FrameId && !in.Reserved && in.Color, "Invalid live XMX submission");
    for (const auto element : in.Projection) Require(std::isfinite(element), "Invalid projection matrix");
    const auto desc = in.Color->GetDesc();
    Require(desc.Width > 0 && desc.Width <= D3D12_REQ_TEXTURE2D_U_OR_V_DIMENSION && desc.Height > 0 &&
        desc.Height <= D3D12_REQ_TEXTURE2D_U_OR_V_DIMENSION, "Invalid live viewport");
    ComPtr<ID3D12Device> device;
    Require(SUCCEEDED(list->GetDevice(IID_PPV_ARGS(&device))), "Missing D3D12 device");
    CheckTexture(in.Color, device.Get(), DXGI_FORMAT_R8G8B8A8_UNORM, desc.Width, desc.Height, false);
    CheckTexture(in.Hudless, device.Get(), DXGI_FORMAT_R8G8B8A8_UNORM, desc.Width, desc.Height, false);
    CheckTexture(in.Depth, device.Get(), DXGI_FORMAT_R32_FLOAT, desc.Width, desc.Height, false);
    CheckTexture(in.Motion, device.Get(), DXGI_FORMAT_R16G16_FLOAT, desc.Width, desc.Height, false);
    const unsigned outputs = in.Multiplier - 1;
    for (unsigned i=0;i<outputs;++i)
        CheckTexture(in.Outputs[i], device.Get(), DXGI_FORMAT_R8G8B8A8_UNORM, desc.Width, desc.Height, true);
    Prepare(device, desc);
    auto& state = g::Get();
    const bool reset = in.Reset || !lastFrame || in.FrameId != lastFrame + 1 || lastMultiplier != in.Multiplier;
    TextureTransitions states{list};
    states.Add(in.Color, g::kBackbufferState);
    states.Add(in.Hudless, g::kInputState);
    states.Add(in.Depth, g::kInputState);
    states.Add(in.Motion, g::kInputState);
    for(unsigned i=0;i<outputs;++i) states.Add(in.Outputs[i], g::kOutputState);

    NVSDK_NGX_Parameter parameters;
    parameters.data["DLSSG.Backbuffer"] = in.Color;
    parameters.data["DLSSG.HUDLess"] = in.Hudless;
    parameters.data["DLSSG.Depth"] = in.Depth;
    parameters.data["DLSSG.MVecs"] = in.Motion;
    parameters.data["DLSSG.MultiFrameCount"] = outputs;
    parameters.data["DLSSG.Reset"] = reset ? 1u : 0u;
    parameters.data["DLSSG.MvecScaleX"] = 1.f;
    parameters.data["DLSSG.MvecScaleY"] = 1.f;
    parameters.data["DLSSG.CameraViewToClip"] = static_cast<void*>(const_cast<float*>(in.Projection));
    // 초기화/컷/누락 뒤 첫 실프레임은 origin으로만 잡는다. 이번 명령에 실제 네트워크 출력이
    // 전부 기록되었을 때만 개수를 넘겨 복사 fallback이나 부분 성공을 생성 프레임으로 Present하지 않는다.
    lastFrame = 0;
    const uint32_t records = reset ? 1u : outputs;
    for (unsigned i=0;i<records;++i)
    {
        parameters.data["DLSSG.MultiFrameIndex"] = i + 1;
        parameters.data["DLSSG.OutputInterpolated"] = in.Outputs[i];
        g::g_last_generated_tick.store(0, std::memory_order_relaxed);
        if (!g::Generate(list, &parameters))
            throw std::runtime_error(g::Snapshot().failure.empty() ? "XMX frame submission failed" : g::Snapshot().failure);
        Require(state.maxFrames == g::kMaxFrames, "The verified multi-frame model was not admitted");
        Require(reset || g::g_last_generated_tick.load(std::memory_order_relaxed) != 0, "Generator repeated a real frame");
    }
    lastFrame = in.FrameId;
    lastMultiplier = in.Multiplier;
    return reset ? 0u : outputs;
}
}

extern "C" __declspec(dllexport) HRESULT __cdecl LostArkXmxRecordV1(ID3D12GraphicsCommandList* list,
    const XMX_LIVE_INPUT* input, uint32_t* generated, char* status, uint32_t capacity)
{
    if (!input || !generated || !status || !capacity) return E_POINTER;
    *generated=0; status[0]=0;
    std::lock_guard guard(generatorMutex);
    try { *generated=Record(list,*input); return S_OK; }
    catch(const PreparationPending&) { std::snprintf(status,capacity,"Preparing XMX resources"); return S_FALSE; }
    catch(const std::exception& e) { std::snprintf(status,capacity,"%s",e.what()); return E_FAIL; }
    catch(...) { std::snprintf(status,capacity,"Unexpected live generator failure"); return E_FAIL; }
}

extern "C" __declspec(dllexport) HRESULT __cdecl LostArkXmxReleaseV1(char* status,uint32_t capacity)
{
    if (!status || !capacity) return E_POINTER;
    status[0]=0;
    std::lock_guard guard(generatorMutex);
    try
    {
        // 실패 반환에서도 유효한 native context가 생겼다면 아래에서 반납한다.
        try { PollPreparation(); } catch (const std::exception&) {}
        Require(!destructionFailed,"XMX native teardown previously failed; restart required");
        DestroyIdleContext();
        try { mfgunlock::xemfg::RestorePort(); }
        catch (...) { destructionFailed = permanentlyFailed = true; throw; }
        auto& state = g::Get();
        state.published = false;
        state.maxFrames = 1;
        state.fg = nullptr;
        return S_OK;
    }
    catch(const PreparationPending&) { std::snprintf(status,capacity,"XMX preparation is finishing"); return S_FALSE; }
    catch(const std::exception& e) { std::snprintf(status,capacity,"%s",e.what()); return E_FAIL; }
    catch(...) { std::snprintf(status,capacity,"Unexpected live generator retirement failure"); return E_FAIL; }
}

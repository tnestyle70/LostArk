#include "LiveXmxPresenter.h"
#include <bcrypt.h>
#include <dxgi1_4.h>
#include <filesystem>
#include <cstdio>
#include <cwctype>
#include <chrono>
#include <cstring>
#pragma comment(lib, "bcrypt.lib")

namespace Engine
{
    namespace
    {
        // 사용자별 등록 당시의 DLL 해시를 실제로 로드할 파일과 대조한다. 검사 중 동일 경로의
        // 교체를 막기 위해 LoadLibraryEx 반환까지 읽기 공유만 허용한 핸들을 유지한다.
        struct File final
        {
            HANDLE handle = INVALID_HANDLE_VALUE;
            ~File()
            {
                if (handle != INVALID_HANDLE_VALUE)
                    CloseHandle(handle);
            }
        };
        bool MatchDigest(HANDLE file, const wchar_t* expected)
        {
            BCRYPT_ALG_HANDLE alg = nullptr;
            BCRYPT_HASH_HANDLE hash = nullptr;
            bool ok = BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) >= 0;
            if (ok)
                ok = BCryptCreateHash(alg, &hash, nullptr, 0, nullptr, 0, 0) >= 0;
            UCHAR chunk[32768], digest[32];
            while (ok)
            {
                DWORD size = 0;
                if (!ReadFile(file, chunk, sizeof(chunk), &size, nullptr))
                {
                    ok = false;
                    break;
                }
                if (!size)
                    break;
                ok = BCryptHashData(hash, chunk, size, 0) >= 0;
            }
            if (ok)
                ok = BCryptFinishHash(hash, digest, sizeof(digest), 0) >= 0;
            if (hash)
                BCryptDestroyHash(hash);
            if (alg)
                BCryptCloseAlgorithmProvider(alg, 0);
            if (!ok || wcslen(expected) != 64)
                return false;
            constexpr wchar_t hex[] = L"0123456789abcdef";
            for (size_t i = 0; i < sizeof(digest); ++i)
                if (hex[digest[i] >> 4] != towlower(expected[2 * i]) ||
                    hex[digest[i] & 15] != towlower(expected[2 * i + 1]))
                    return false;
            return true;
        }

        HRESULT OpenBridge(HMODULE& module, XMX_LIVE_RECORD& record, XMX_LIVE_RELEASE& release)
        {
            wchar_t local[32768]{}, dll[32768]{}, expected[80]{};
            const DWORD size = GetEnvironmentVariableW(L"LOCALAPPDATA", local, _countof(local));
            if (!size || size >= _countof(local))
                return HRESULT_FROM_WIN32(ERROR_PATH_NOT_FOUND);
            const std::filesystem::path ini = std::filesystem::path(local) / L"LostArk/Graphics/XmxReplay/settings.ini";
            const DWORD length =
                GetPrivateProfileStringW(L"Replay", L"LiveBridge", L"", dll, _countof(dll), ini.c_str());
            if (!length || length >= _countof(dll) - 1 || !std::filesystem::path(dll).is_absolute())
                return HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND);
            if (GetPrivateProfileStringW(L"Replay",
                                         L"LiveBridgeSha256",
                                         L"",
                                         expected,
                                         _countof(expected),
                                         ini.c_str()) != 64)
                return TRUST_E_BAD_DIGEST;
            File source{CreateFileW(dll,
                                    GENERIC_READ,
                                    FILE_SHARE_READ,
                                    nullptr,
                                    OPEN_EXISTING,
                                    FILE_ATTRIBUTE_NORMAL,
                                    nullptr)};
            if (source.handle == INVALID_HANDLE_VALUE)
                return HRESULT_FROM_WIN32(GetLastError());
            if (!MatchDigest(source.handle, expected))
                return TRUST_E_BAD_DIGEST;
            HMODULE handle =
                LoadLibraryExW(dll, nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
            if (!handle)
                return HRESULT_FROM_WIN32(GetLastError());
            auto enter = reinterpret_cast<XMX_LIVE_RECORD>(GetProcAddress(handle, "LostArkXmxRecordV1"));
            auto leave = reinterpret_cast<XMX_LIVE_RELEASE>(GetProcAddress(handle, "LostArkXmxReleaseV1"));
            if (!enter || !leave)
            {
                FreeLibrary(handle);
                return E_NOINTERFACE;
            }
            module = handle;
            record = enter;
            release = leave;
            return S_OK;
        }
    }

    CLiveXmxPresenter::CLiveXmxPresenter(ID3D11Device* device, ID3D11DeviceContext* context, ID3D12CommandQueue* queue)
        : m_Device(device), m_Context(context), m_Queue(queue)
    {
    }

    CLiveXmxPresenter::~CLiveXmxPresenter()
    {
        if (!m_Module && !m_Loading.valid())
            return;
        // 외부 DLL의 I/O/초기화·rollback·DLL detach와 GPU fence는 종료 시 하나의 예산을 공유한다.
        // 제한을 넘겨도 실행 중인 코드나 GPU 자원을 언로드하고 프로세스를 계속 돌릴 수 없으므로
        // Loader와 동일하게 현 프로세스만 ERROR_TIMEOUT으로 종료한다.
        const auto fail = [](DWORD code) noexcept
        {
            OutputDebugStringA("[Live XMX] Cannot safely retire graphics provider during shutdown.\n");
            if (!TerminateProcess(GetCurrentProcess(), code))
                std::abort();
            std::abort();
        };
        try
        {
            auto shutdown = std::async(std::launch::async,
                                       [this]
                                       {
                                           if (m_Fence && m_Fence->GetCompletedValue() < m_FenceValue &&
                                               FAILED(m_Fence->SetEventOnCompletion(m_FenceValue, nullptr)))
                                               return false;
                                           if (m_Loading.valid())
                                           {
                                               const auto loaded = m_Loading.get();
                                               if (loaded.module)
                                                   FreeLibrary(loaded.module);
                                           }
                                           while (!m_ReleaseFailed && !ReleaseModel())
                                               Sleep(2);
                                           // 실패한 복원은 후킹 코드가 아직 유효할 수 있어 프로세스 수명까지 모듈을 유지한다.
                                           if (m_Module && !m_ReleaseFailed)
                                               FreeLibrary(m_Module);
                                           return true;
                                       });
            if (shutdown.wait_for(std::chrono::seconds(5)) != std::future_status::ready)
                fail(ERROR_TIMEOUT);
            if (!shutdown.get())
                fail(ERROR_GEN_FAILURE);
        }
        catch (...)
        {
            fail(ERROR_GEN_FAILURE);
        }
    }

    HRESULT CLiveXmxPresenter::Initialize()
    {
        if (!m_Module)
        {
            if (!m_Loading.valid())
            {
                try
                {
                    m_Loading = std::async(std::launch::async,
                                           []
                                           {
                                               BRIDGE loaded{};
                                               try
                                               {
                                                   loaded.result =
                                                       OpenBridge(loaded.module, loaded.record, loaded.release);
                                               }
                                               catch (...)
                                               {
                                                   loaded.result = E_FAIL;
                                               }
                                               return loaded;
                                           });
                }
                catch (...)
                {
                    return E_OUTOFMEMORY;
                }
            }
            if (m_Loading.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            {
                strcpy_s(m_Status, "Verifying registered LiveBridge");
                return S_FALSE;
            }
            const auto loaded = m_Loading.get();
            if (FAILED(loaded.result))
                return loaded.result;
            m_Module = loaded.module;
            m_Record = loaded.record;
            m_Release = loaded.release;
        }
        if (m_List)
            return S_OK;
        ComPtr<ID3D12Device> gpu;
        HRESULT result = m_Device.As(&m_Interop);
        if (SUCCEEDED(result))
            result = m_Queue->GetDevice(IID_PPV_ARGS(&gpu));
        // Unwrap은 11On12 내부 queue가 아직 제출하지 않은 신호를 외부 queue에서 기다릴 수 있다.
        // 같은 queue에 wait를 삽입하면 그 뒤에 놓인 signal까지 막으므로 같은 장치의 별도 direct queue를 사용한다.
        ComPtr<ID3D12CommandQueue> generatorQueue;
        D3D12_COMMAND_QUEUE_DESC queueDesc{};
        if (SUCCEEDED(result))
            result = gpu->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&generatorQueue));
        if (SUCCEEDED(result))
            result = gpu->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&m_Fence));
        if (SUCCEEDED(result))
            result = gpu->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&m_Allocator));
        ComPtr<ID3D12GraphicsCommandList> list;
        if (SUCCEEDED(result))
            result = gpu->CreateCommandList(0,
                                            D3D12_COMMAND_LIST_TYPE_DIRECT,
                                            m_Allocator.Get(),
                                            nullptr,
                                            IID_PPV_ARGS(&list));
        if (SUCCEEDED(result))
            result = list->Close();
        if (SUCCEEDED(result))
        {
            m_List = std::move(list);
            m_Queue = std::move(generatorQueue);
        }
        return result;
    }

    bool CLiveXmxPresenter::ReleaseModel()
    {
        if (m_ReleaseFailed)
            return false;
        if (m_DirtyModel && m_Release)
        {
            if (!m_Releasing.valid())
            {
                // 같은 DLL의 새 Record는 이 future가 끝날 때까지 보류한다. 사용자 프레임은 대기하지 않는다.
                auto release = m_Release;
                try
                {
                    m_Releasing = std::async(std::launch::async,
                                             [release]
                                             {
                                                 RELEASE_RESULT state{};
                                                 do
                                                 {
                                                     try
                                                     {
                                                         state.result = release(state.detail, sizeof(state.detail));
                                                     }
                                                     catch (...)
                                                     {
                                                         state.result = E_UNEXPECTED;
                                                     }
                                                     if (state.result == S_FALSE)
                                                         Sleep(5);
                                                 } while (state.result == S_FALSE);
                                                 state.detail[sizeof(state.detail) - 1] = 0;
                                                 return state;
                                             });
                }
                catch (...)
                {
                    m_ReleaseFailed = m_Failed = true;
                    strcpy_s(m_Status, "Cannot start XMX retirement");
                    return false;
                }
            }
            m_ReleasePending = true;
            if (m_Releasing.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
                return false;
            const auto released = m_Releasing.get();
            if (FAILED(released.result))
            {
                m_ReleaseFailed = m_Failed = true;
                m_ReleasePending = false;
                snprintf(m_Status,
                         sizeof(m_Status),
                         "XMX release failed (0x%08lX), restart required: %.250s",
                         static_cast<unsigned long>(released.result),
                         released.detail);
                return false;
            }
        }
        m_DirtyModel = m_ReleasePending = false;
        m_LastFrame = 0;
        m_Reset = true;
        return true;
    }

    void CLiveXmxPresenter::Retire()
    {
        if (m_Fence && m_Fence->GetCompletedValue() < m_FenceValue)
            return;
        m_InFlight = {};
        if (m_ReleasePending)
        {
            if (!ReleaseModel())
                return;
            m_Whole.Reset();
            m_Outputs = {};
            m_Width = m_Height = 0;
        }
    }

    void CLiveXmxPresenter::BeginFrame()
    {
        // 앞선 draw가 Render_End까지 가지 못하면 그 장면의 자원을 다음 입력과 섞지 않는다.
        if (m_Request)
            Cancel();
        Retire();
    }

    void CLiveXmxPresenter::Cancel()
    {
        m_Request = false;
        m_Failed = m_ReleaseFailed;
        m_Reset = true;
        m_Staged = {};
        m_ReleasePending = !m_ReleaseFailed && (m_DirtyModel || m_Whole);
        if (!m_ReleaseFailed)
            strcpy_s(m_Status, "Live XMX disabled");
        Retire();
    }

    HRESULT CLiveXmxPresenter::Stage(uint64_t frame,
                                     uint32_t multiplier,
                                     bool reset,
                                     const XMFLOAT4X4& projection,
                                     ID3D11Texture2D* color,
                                     ID3D11Texture2D* depth,
                                     ID3D11Texture2D* motion)
    {
        m_Staged = {};
        m_Request = false;
        if (multiplier < 2 || multiplier > 6)
            return E_INVALIDARG;
        ID3D11Texture2D* inputs[] = {color, depth, motion};
        constexpr DXGI_FORMAT formats[] = {DXGI_FORMAT_R8G8B8A8_UNORM, DXGI_FORMAT_R32_FLOAT, DXGI_FORMAT_R16G16_FLOAT};
        UINT width = 0, height = 0;
        for (unsigned i = 0; i < 3; ++i)
        {
            if (!inputs[i])
                return E_INVALIDARG;
            D3D11_TEXTURE2D_DESC desc{};
            inputs[i]->GetDesc(&desc);
            if (!i)
            {
                width = desc.Width;
                height = desc.Height;
            }
            ComPtr<ID3D11Device> owner;
            inputs[i]->GetDevice(&owner);
            if (owner != m_Device || desc.Format != formats[i] || desc.Width != width || desc.Height != height ||
                desc.MipLevels != 1 || desc.ArraySize != 1 || desc.SampleDesc.Count != 1)
                return E_INVALIDARG;
        }
        m_Frame = frame;
        m_Request = true;
        m_Reset |= reset || m_LastFrame + 1 != frame || m_PreviousMultiplier != multiplier;
        m_Multiplier = multiplier;
        m_Projection = projection;
        for (unsigned i = 0; i < 3; ++i)
            m_Staged[i] = inputs[i];
        return S_OK;
    }

    HRESULT CLiveXmxPresenter::PrepareTextures(const D3D11_TEXTURE2D_DESC& desc)
    {
        D3D11_TEXTURE2D_DESC input{};
        m_Staged[0]->GetDesc(&input);
        if (input.Width != desc.Width || input.Height != desc.Height || desc.Format != DXGI_FORMAT_R8G8B8A8_UNORM)
            return E_INVALIDARG;
        if (m_Width != desc.Width || m_Height != desc.Height)
        {
            if (!ReleaseModel())
                return S_FALSE;
            m_Outputs = {};
            m_Whole.Reset();
            m_Width = desc.Width;
            m_Height = desc.Height;
        }
        input.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        input.Usage = D3D11_USAGE_DEFAULT;
        input.CPUAccessFlags = input.MiscFlags = 0;
        if (!m_Whole)
        {
            const auto result = m_Device->CreateTexture2D(&input, nullptr, &m_Whole);
            if (FAILED(result))
                return result;
        }
        input.BindFlags |= D3D11_BIND_UNORDERED_ACCESS;
        for (uint32_t i = 0; i < m_Multiplier - 1; ++i)
        {
            if (m_Outputs[i])
                continue;
            const auto result = m_Device->CreateTexture2D(&input, nullptr, &m_Outputs[i]);
            if (FAILED(result))
                return result;
        }
        return S_OK;
    }

    // 11On12가 모든 입력을 COMMON으로 전환하고 대기를 보간 전용 direct queue에 예약한다. Record가 일부 명령을
    // 기록한 뒤 실패해도 목록을 제출하고 fence를 반환한다. 미완료 GPU에서 provider/allocator를 재사용하지 않는다.
    HRESULT CLiveXmxPresenter::Record(uint32_t& generated)
    {
        HRESULT result = m_Allocator->Reset();
        if (SUCCEEDED(result))
            result = m_List->Reset(m_Allocator.Get(), nullptr);
        if (FAILED(result))
            return result;
        constexpr size_t firstOutput = 4;
        const size_t count = firstOutput + m_Multiplier - 1;
        ID3D11Texture2D* textures[9]{m_Whole.Get(), m_Staged[0].Get(), m_Staged[1].Get(), m_Staged[2].Get()};
        for (size_t i = firstOutput; i < count; ++i)
            textures[i] = m_Outputs[i - firstOutput].Get();
        size_t borrowed = 0;
        for (; borrowed < count; ++borrowed)
        {
            result = m_Interop->UnwrapUnderlyingResource(textures[borrowed],
                                                         m_Queue.Get(),
                                                         IID_PPV_ARGS(&m_InFlight[borrowed]));
            if (FAILED(result))
                break;
        }
        m_Context->Flush();
        bool recorded = false;
        if (SUCCEEDED(result))
        {
            XMX_LIVE_INPUT input{};
            input.FrameId = m_Frame;
            input.Multiplier = m_Multiplier;
            input.Reset = m_Reset;
            input.Color = m_InFlight[0].Get();
            input.Hudless = m_InFlight[1].Get();
            input.Depth = m_InFlight[2].Get();
            input.Motion = m_InFlight[3].Get();
            for (size_t i = firstOutput; i < count; ++i)
                input.Outputs[i - firstOutput] = m_InFlight[i].Get();
            std::memcpy(input.Projection, &m_Projection, sizeof(input.Projection));
            m_DirtyModel = recorded = true;
            m_Status[0] = 0;
            try
            {
                result = m_Record(m_List.Get(), &input, &generated, m_Status, sizeof(m_Status));
            }
            catch (...)
            {
                result = E_UNEXPECTED;
            }
            m_Status[sizeof(m_Status) - 1] = 0;
        }
        const HRESULT closed = m_List->Close();
        bool submitted = false;
        if (SUCCEEDED(closed) && recorded)
        {
            ID3D12CommandList* commands[]{m_List.Get()};
            m_Queue->ExecuteCommandLists(1, commands);
            const HRESULT signaled = m_Queue->Signal(m_Fence.Get(), m_FenceValue + 1);
            if (SUCCEEDED(signaled))
            {
                ++m_FenceValue;
                submitted = true;
            }
            else
                result = signaled;
        }
        else if (FAILED(closed))
            result = closed;
        ID3D12Fence* fence = m_Fence.Get();
        for (size_t i = 0; i < borrowed; ++i)
        {
            const HRESULT returned = m_Interop->ReturnUnderlyingResource(textures[i],
                                                                         submitted ? 1u : 0u,
                                                                         submitted ? &m_FenceValue : nullptr,
                                                                         submitted ? &fence : nullptr);
            if (FAILED(returned))
                result = returned;
        }
        return result;
    }

    HRESULT CLiveXmxPresenter::Present(IDXGISwapChain* chain, ID3D11RenderTargetView* target)
    {
        m_Count = 0;
        auto real = [&](UINT interval)
        {
            const HRESULT result = chain->Present(interval, 0);
            if (result == S_OK)
                ++m_Count;
            else
                m_Reset = true;
            return result;
        };
        if (!m_Request)
        {
            Cancel();
            return real(0);
        }
        m_Request = false;
        Retire();
        if (m_Failed)
        {
            m_Staged = {};
            return real(0);
        }
        if (m_ReleasePending)
        {
            m_Staged = {};
            return real(0);
        }
        if (m_Fence && m_Fence->GetCompletedValue() < m_FenceValue)
        {
            m_Reset = true;
            m_Staged = {};
            strcpy_s(m_Status, "Previous XMX work is in flight; presenting the real frame");
            return real(1);
        }
        HRESULT result = Initialize();
        if (result == S_FALSE)
        {
            m_Staged = {};
            return real(0);
        }
        ComPtr<ID3D11Resource> surface;
        target->GetResource(&surface);
        ComPtr<ID3D11Texture2D> back;
        if (SUCCEEDED(result))
            result = surface.As(&back);
        const char* operation = "Load registered LiveBridge / initialize queue";
        if (SUCCEEDED(result))
        {
            operation = "Prepare XMX presentation textures";
            D3D11_TEXTURE2D_DESC desc{};
            back->GetDesc(&desc);
            result = PrepareTextures(desc);
            if (result == S_FALSE)
            {
                m_Staged = {};
                return real(0);
            }
        }
        uint32_t generated = 0;
        if (SUCCEEDED(result))
        {
            m_Context->OMSetRenderTargets(0, nullptr, nullptr);
            m_Context->CopyResource(m_Whole.Get(), back.Get());
            m_Context->Flush();
            operation = "Record XMX frame";
            result = Record(generated);
            if (SUCCEEDED(result) && generated && generated != m_Multiplier - 1)
                result = E_UNEXPECTED;
        }
        m_Staged = {};
        if (FAILED(result))
        {
            char detail[sizeof(m_Status)]{};
            if (operation[0] == 'R')
                strcpy_s(detail, m_Status);
            snprintf(m_Status,
                     sizeof(m_Status),
                     "%.76s: 0x%08lX %.250s",
                     operation,
                     static_cast<unsigned long>(result),
                     detail);
            m_ReleasePending = m_Failed = m_Reset = true;
            return real(0);
        }
        if (result == S_FALSE)
        {
            m_Reset = true;
            return real(0);
        }
        m_LastFrame = m_Frame;
        m_PreviousMultiplier = m_Multiplier;
        m_Reset = false;
        // 각 중간 프레임은 한 번의 vblank를 요청한다. 큐가 가득 차면 남은 합성 프레임은 버리고
        // 보관한 실제 HUD 프레임을 마지막에 복원한다. 표시율·입력 지연은 실제 모니터에서 따로 측정한다.
        for (uint32_t i = 0; i < generated; ++i)
        {
            m_Context->CopyResource(back.Get(), m_Outputs[i].Get());
            const HRESULT shown = chain->Present(1, DXGI_PRESENT_DO_NOT_WAIT);
            if (shown != S_OK)
            {
                if (FAILED(shown) && shown != DXGI_ERROR_WAS_STILL_DRAWING)
                {
                    m_Reset = true;
                    snprintf(m_Status,
                             sizeof(m_Status),
                             "Intermediate Present: 0x%08lX",
                             static_cast<unsigned long>(shown));
                }
                break;
            }
            ++m_Count;
        }
        if (generated)
            m_Context->CopyResource(back.Get(), m_Whole.Get());
        const HRESULT displayed = real(1);
        if (!m_Status[0] && displayed == S_OK)
            snprintf(m_Status,
                     sizeof(m_Status),
                     "XMX %ux: %u intermediates generated, %u submitted plus the real frame",
                     m_Multiplier,
                     generated,
                     m_Count - 1u);
        return displayed;
    }
}

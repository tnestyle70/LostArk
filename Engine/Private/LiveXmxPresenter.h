#pragma once
#include "Engine_Defines.h"
#include "LiveXmxABI.h"
#include <d3d11on12.h>
#include <array>
#include <future>

namespace Engine
{
    // 프레임 제공과 표시가 같은 render thread에서 순차 실행된다. DLL은 자체 swap chain을 만들지 않는다.
    class CLiveXmxPresenter final
    {
    public:
        CLiveXmxPresenter(ID3D11Device* device, ID3D11DeviceContext* context, ID3D12CommandQueue* queue);
        ~CLiveXmxPresenter();
        HRESULT Stage(uint64_t frame,
                      uint32_t multiplier,
                      bool reset,
                      const XMFLOAT4X4& projection,
                      ID3D11Texture2D* color,
                      ID3D11Texture2D* depth,
                      ID3D11Texture2D* motion);
        HRESULT Present(IDXGISwapChain* chain, ID3D11RenderTargetView* target);
        void BeginFrame();
        void Cancel();
        const char* Status() const
        {
            return m_Status;
        }
        uint32_t LastCount() const
        {
            return m_Count;
        }

    private:
        HRESULT Initialize();
        HRESULT PrepareTextures(const D3D11_TEXTURE2D_DESC& desc);
        HRESULT Record(uint32_t& generated);
        void Retire();
        bool ReleaseModel();
        struct BRIDGE final
        {
            HMODULE module = nullptr;
            XMX_LIVE_RECORD record = nullptr;
            XMX_LIVE_RELEASE release = nullptr;
            HRESULT result = E_FAIL;
        };
        struct RELEASE_RESULT
        {
            HRESULT result = E_FAIL;
            char detail[256]{};
        };
        std::future<BRIDGE> m_Loading;
        std::future<RELEASE_RESULT> m_Releasing;
        ComPtr<ID3D11Device> m_Device;
        ComPtr<ID3D11DeviceContext> m_Context;
        ComPtr<ID3D11On12Device2> m_Interop;
        ComPtr<ID3D12CommandQueue> m_Queue;
        ComPtr<ID3D12CommandAllocator> m_Allocator;
        ComPtr<ID3D12GraphicsCommandList> m_List;
        ComPtr<ID3D12Fence> m_Fence;
        HMODULE m_Module = nullptr;
        XMX_LIVE_RECORD m_Record = nullptr;
        XMX_LIVE_RELEASE m_Release = nullptr;
        ComPtr<ID3D11Texture2D> m_Whole;
        std::array<ComPtr<ID3D11Texture2D>, 5> m_Outputs;
        std::array<ComPtr<ID3D11Texture2D>, 3> m_Staged;
        std::array<ComPtr<ID3D12Resource>, 9> m_InFlight;
        XMFLOAT4X4 m_Projection{};
        uint64_t m_Frame = 0, m_LastFrame = 0, m_FenceValue = 0;
        uint32_t m_Multiplier = 0, m_PreviousMultiplier = 0, m_Count = 0;
        uint32_t m_Width = 0, m_Height = 0;
        bool m_Request = false, m_Reset = true, m_DirtyModel = false, m_ReleasePending = false, m_Failed = false,
             m_ReleaseFailed = false;
        char m_Status[384] = "Live XMX ready to request";
    };
}

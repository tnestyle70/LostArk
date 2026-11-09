#pragma once

#include "TemporalFrameView.h"
#include <wrl/client.h>

namespace Engine
{
    class CGraphic_Device;

    // 현재 월드의 UI 이전 입력을 같은 immediate context에서 준비한다.
    // 두 실제 프레임 사이에만 남는 색/깊이 이력이며 게임 시뮬레이션의 변환을 변경하지 않는다.
    class CLiveFrameInputs final
    {
    public:
        HRESULT Stage(const TEMPORAL_FRAME_VIEW& frame, CGraphic_Device& graphics, uint32_t multiplier);
        void Invalidate() noexcept
        {
            m_LastFrame = 0;
        }
        HRESULT LastInputResult() const noexcept
        {
            return m_InputResult;
        }

    private:
        template <typename T> using Ptr = Microsoft::WRL::ComPtr<T>;
        struct Surface
        {
            Ptr<ID3D11Texture2D> texture;
            Ptr<ID3D11ShaderResourceView> srv;
            Ptr<ID3D11UnorderedAccessView> uav;
        };
        struct Surfaces
        {
            Surface color[2], depth[2], tiles, motion;
            uint32_t width = 0, height = 0;
        };
        HRESULT Prepare(ID3D11Device* device, uint32_t width, uint32_t height);
        static HRESULT CreateSurface(
            ID3D11Device* device, uint32_t width, uint32_t height, DXGI_FORMAT format, bool write, Surface& out);
        HRESULT BuildInputs(const TEMPORAL_FRAME_VIEW& frame, bool& reset);

        Surfaces m_Surfaces;
        Ptr<ID3D11ComputeShader> m_TileShader, m_ResolveShader;
        Ptr<ID3D11Buffer> m_Constants;
        Ptr<ID3D11SamplerState> m_Sampler;
        uint64_t m_LastFrame = 0;
        uint32_t m_LastLevel = 0, m_Write = 0;
        DirectX::XMFLOAT4X4 m_PreviousView{}, m_PreviousProjection{};
        HRESULT m_InputResult = S_OK;
    };
}

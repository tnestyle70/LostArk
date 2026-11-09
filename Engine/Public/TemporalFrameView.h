#pragma once

#include <cstdint>
#include <d3d11.h>
#include <DirectXMath.h>

namespace Engine
{
    // 현재 월드의 display overlay까지 소비하고 UI를 그리기 전이다. COM 자원은 콜백 동안만 빌린다.
    struct TEMPORAL_FRAME_VIEW final
    {
        std::uint64_t FrameId;
        std::uint32_t Level;
        const DirectX::XMFLOAT4X4& View;
        const DirectX::XMFLOAT4X4& Projection;
        ID3D11DeviceContext* Context;
        ID3D11Resource* HudlessColor;
        ID3D11Resource* PackedDepth;
        float DeltaSeconds = 0.f;
        ID3D11ShaderResourceView* PackedDepthView = nullptr;
    };

    // 읽기 전용 소비 지점이다. callback 실패가 게임 렌더에 전파되거나 장면 GPU 상태를 바꾸면 안 된다.
    class ITemporalFrameObserver
    {
    public:
        virtual ~ITemporalFrameObserver() = default;
        virtual void Observe(const TEMPORAL_FRAME_VIEW& frame) noexcept = 0;
    };
}

#pragma once

#include <d3d11.h>
#include <wrl/client.h>
#include <cstdint>
#include "DisplayPreviewSettings.h"

namespace Engine
{
    // 프레임 사이에 유지할 값은 1x1 EV 두 장뿐이다. 이전 값을 읽는 동안 다른 텍스처에 쓰고
    // dispatch 후 교대하므로 CPU 대기 및 동일 자원의 SRV/UAV 동시 바인딩이 필요 없다.
    class CDisplayExposureMeter final
    {
    public:
        HRESULT Update(ID3D11Device* device, ID3D11DeviceContext* context, ID3D11ShaderResourceView* scene,
            const DISPLAY_PREVIEW_SETTINGS& settings, float deltaSeconds);
        const Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>& Exposure() const { return m_SRVs[m_Read]; }
    private:
        HRESULT Initialize(ID3D11Device* device);
        Microsoft::WRL::ComPtr<ID3D11ComputeShader> m_Shader;
        Microsoft::WRL::ComPtr<ID3D11Buffer> m_Constants;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_SRVs[2];
        Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_UAVs[2];
        HRESULT m_Init = S_FALSE;
        unsigned int m_Read = 0;
        bool m_Valid = false;
        uint64_t m_Scene = 0;
        uint32_t m_Profile = 0;
    };
}

#include "DisplayExposureMeter.h"
#include "AutoExposureShader.h"

namespace Engine
{
    namespace
    {
        struct MeterConstants
        {
            float minEV, maxEV, brightenTime, darkenTime, deltaSeconds;
            uint32_t reset;
            float padding[2];
        };
        static_assert(sizeof(MeterConstants) == 32);
    }

    HRESULT CDisplayExposureMeter::Initialize(ID3D11Device* device)
    {
        HRESULT result = device->CreateComputeShader(g_AutoExposure, sizeof(g_AutoExposure), nullptr, &m_Shader);
        if (FAILED(result)) return result;
        D3D11_BUFFER_DESC cb{};
        cb.ByteWidth = sizeof(MeterConstants);
        cb.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        result = device->CreateBuffer(&cb, nullptr, &m_Constants);
        if (FAILED(result)) return result;
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = desc.Height = desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
        desc.Format = DXGI_FORMAT_R32_FLOAT;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS;
        const float neutral = 0.f;
        const D3D11_SUBRESOURCE_DATA initial{&neutral, sizeof(neutral), 0};
        for (unsigned int i = 0; i < 2; ++i)
        {
            Microsoft::WRL::ComPtr<ID3D11Texture2D> history;
            result = device->CreateTexture2D(&desc, &initial, &history);
            if (FAILED(result)) return result;
            result = device->CreateShaderResourceView(history.Get(), nullptr, &m_SRVs[i]);
            if (FAILED(result)) return result;
            result = device->CreateUnorderedAccessView(history.Get(), nullptr, &m_UAVs[i]);
            if (FAILED(result)) return result;
        }
        return S_OK;
    }

    // Render_Final이 월드의 HDR 합성 직후 호출한다. profile/scene마다 첫 샘플을 새 기준으로 쓰며
    // 초기화가 실패하면 호출자가 평소 노출로 계속 그린다. 같은 프레임에 CPU로 측광 결과를 읽지 않는다.
    HRESULT CDisplayExposureMeter::Update(ID3D11Device* device, ID3D11DeviceContext* context,
        ID3D11ShaderResourceView* scene, const DISPLAY_PREVIEW_SETTINGS& settings, float deltaSeconds)
    {
        if (!scene || !device || !context) return E_INVALIDARG;
        if (m_Init == S_FALSE) m_Init = Initialize(device);
        if (FAILED(m_Init)) return m_Init;
        const bool reset = !m_Valid || m_Scene != settings.SceneGeneration || m_Profile != settings.ProfileSlot;
        const MeterConstants constants{settings.MinEV, settings.MaxEV, settings.BrightenSeconds, settings.DarkenSeconds,
            deltaSeconds, reset ? 1u : 0u, {}};
        context->UpdateSubresource(m_Constants.Get(), 0, nullptr, &constants, 0, 0);
        const unsigned int write = 1u - m_Read;
        ID3D11ShaderResourceView* reads[] = {scene, m_SRVs[m_Read].Get()};
        context->CSSetShader(m_Shader.Get(), nullptr, 0);
        context->CSSetConstantBuffers(0, 1, m_Constants.GetAddressOf());
        context->CSSetShaderResources(0, 2, reads);
        context->CSSetUnorderedAccessViews(0, 1, m_UAVs[write].GetAddressOf(), nullptr);
        context->Dispatch(1,1,1);
        ID3D11ShaderResourceView* emptyReads[2]{};
        ID3D11UnorderedAccessView* emptyWrite{};
        ID3D11Buffer* emptyCB{};
        context->CSSetUnorderedAccessViews(0, 1, &emptyWrite, nullptr);
        context->CSSetShaderResources(0, 2, emptyReads);
        context->CSSetConstantBuffers(0, 1, &emptyCB);
        context->CSSetShader(nullptr, nullptr, 0);
        m_Read = write;
        m_Scene = settings.SceneGeneration;
        m_Profile = settings.ProfileSlot;
        m_Valid = true;
        return S_OK;
    }
}

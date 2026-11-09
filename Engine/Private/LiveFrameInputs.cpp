#include "LiveFrameInputs.h"
#include "Graphic_Device.h"
#include "LiveFrameTileShader.h"
#include "LiveFrameResolveShader.h"

#include <d3d11_1.h>
#include <cmath>

namespace Engine
{
    namespace
    {
        using namespace DirectX;
        struct MotionConstants
        {
            XMFLOAT4X4 clipToPrevious;
            uint32_t width, height, reset, padding;
        };
        static_assert(sizeof(MotionConstants) == 80);

        // 시간축 입력은 렌더 그래프를 관찰하는 선택 기능이다. 건드린 compute 슬롯과
        // D3D11.1 상수 버퍼 범위를 원래대로 돌려 다음 렌더 패스의 상태를 보존한다.
        class ScopedMotionBindings final
        {
        public:
            explicit ScopedMotionBindings(ID3D11DeviceContext* context) : m_Context(context)
            {
                m_Context->CSGetShader(&m_Shader, m_Instances, &m_InstanceCount);
                m_Context->CSGetShaderResources(0, 5, m_Views);
                m_Context->CSGetUnorderedAccessViews(0, 2, m_Targets);
                m_Context->CSGetSamplers(0, 1, &m_Sampler);
                if (SUCCEEDED(m_Context->QueryInterface(IID_PPV_ARGS(m_Context1.GetAddressOf()))))
                    m_Context1->CSGetConstantBuffers1(0, 1, &m_Buffer, &m_FirstConstant, &m_ConstantCount);
                else
                    m_Context->CSGetConstantBuffers(0, 1, &m_Buffer);
            }
            ~ScopedMotionBindings()
            {
                // 먼저 임시 UAV를 풀어 원래 SRV를 다시 설정할 때 alias 자동 해제가 일어나지 않게 한다.
                ID3D11UnorderedAccessView* empty[2]{};
                m_Context->CSSetUnorderedAccessViews(0, 2, empty, nullptr);
                m_Context->CSSetShaderResources(0, 5, m_Views);
                m_Context->CSSetUnorderedAccessViews(0, 2, m_Targets, nullptr);
                m_Context->CSSetSamplers(0, 1, &m_Sampler);
                if (m_Context1)
                    m_Context1->CSSetConstantBuffers1(0, 1, &m_Buffer, &m_FirstConstant, &m_ConstantCount);
                else
                    m_Context->CSSetConstantBuffers(0, 1, &m_Buffer);
                m_Context->CSSetShader(m_Shader, m_Instances, m_InstanceCount);
                for (auto* view : m_Views)
                    if (view)
                        view->Release();
                for (auto* target : m_Targets)
                    if (target)
                        target->Release();
                for (UINT i = 0; i < m_InstanceCount; ++i)
                    if (m_Instances[i])
                        m_Instances[i]->Release();
                if (m_Shader)
                    m_Shader->Release();
                if (m_Sampler)
                    m_Sampler->Release();
                if (m_Buffer)
                    m_Buffer->Release();
            }
            ScopedMotionBindings(const ScopedMotionBindings&) = delete;
            ScopedMotionBindings& operator=(const ScopedMotionBindings&) = delete;

        private:
            ID3D11DeviceContext* m_Context;
            Microsoft::WRL::ComPtr<ID3D11DeviceContext1> m_Context1;
            ID3D11ComputeShader* m_Shader{};
            ID3D11ClassInstance* m_Instances[D3D11_SHADER_MAX_INTERFACES]{};
            UINT m_InstanceCount = D3D11_SHADER_MAX_INTERFACES;
            ID3D11ShaderResourceView* m_Views[5]{};
            ID3D11UnorderedAccessView* m_Targets[2]{};
            ID3D11SamplerState* m_Sampler{};
            ID3D11Buffer* m_Buffer{};
            UINT m_FirstConstant{}, m_ConstantCount{};
        };

        bool Finite(const XMFLOAT4X4& matrix)
        {
            for (const auto& row : matrix.m)
                for (float x : row)
                    if (!std::isfinite(x))
                        return false;
            return true;
        }

        // 위치 단위는 월드 m, 회전은 두 카메라의 전방 내적이다. 순간이동·급격한 시점 교체를
        // 보간하지 않으며 연속적인 작은 카메라 이동은 실제 투영으로 보상한다.
        bool CameraCut(const XMFLOAT4X4& previousView,
                       const XMFLOAT4X4& currentView,
                       const XMFLOAT4X4& previousProjection,
                       const XMFLOAT4X4& currentProjection)
        {
            const auto last = XMMatrixInverse(nullptr, XMLoadFloat4x4(&previousView));
            const auto now = XMMatrixInverse(nullptr, XMLoadFloat4x4(&currentView));
            const float distance = XMVectorGetX(XMVector3LengthSq(last.r[3] - now.r[3]));
            const float forward = XMVectorGetX(XMVector3Dot(last.r[2], now.r[2]));
            const float up = XMVectorGetX(XMVector3Dot(last.r[1], now.r[1]));
            const float fovRatio = currentProjection._22 / previousProjection._22;
            return !std::isfinite(distance) || distance > 25.f || forward < .7071f || up < .7071f ||
                   !std::isfinite(fovRatio) || fovRatio < .8f || fovRatio > 1.25f;
        }
    }

    HRESULT CLiveFrameInputs::CreateSurface(
        ID3D11Device* device, uint32_t width, uint32_t height, DXGI_FORMAT format, bool write, Surface& out)
    {
        D3D11_TEXTURE2D_DESC d{};
        d.Width = width;
        d.Height = height;
        d.MipLevels = d.ArraySize = d.SampleDesc.Count = 1;
        d.Format = format;
        d.BindFlags = D3D11_BIND_SHADER_RESOURCE | (write ? D3D11_BIND_UNORDERED_ACCESS : 0);
        HRESULT hr = device->CreateTexture2D(&d, nullptr, out.texture.GetAddressOf());
        if (SUCCEEDED(hr))
            hr = device->CreateShaderResourceView(out.texture.Get(), nullptr, out.srv.GetAddressOf());
        if (SUCCEEDED(hr) && write)
            hr = device->CreateUnorderedAccessView(out.texture.Get(), nullptr, out.uav.GetAddressOf());
        return hr;
    }

    HRESULT CLiveFrameInputs::Prepare(ID3D11Device* device, uint32_t width, uint32_t height)
    {
        HRESULT hr;
        if (!m_Sampler)
        {
            Ptr<ID3D11ComputeShader> tile, resolve;
            Ptr<ID3D11Buffer> constants;
            D3D11_BUFFER_DESC cb{};
            cb.ByteWidth = sizeof(MotionConstants);
            cb.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
            D3D11_SAMPLER_DESC sampler{};
            sampler.Filter = D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
            sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
            sampler.ComparisonFunc = D3D11_COMPARISON_NEVER;
            sampler.MaxLOD = D3D11_FLOAT32_MAX;
            if (FAILED(hr = device->CreateComputeShader(g_LiveFrameTile,
                                                        sizeof(g_LiveFrameTile),
                                                        nullptr,
                                                        tile.GetAddressOf())) ||
                FAILED(hr = device->CreateComputeShader(g_LiveFrameResolve,
                                                        sizeof(g_LiveFrameResolve),
                                                        nullptr,
                                                        resolve.GetAddressOf())) ||
                FAILED(hr = device->CreateBuffer(&cb, nullptr, constants.GetAddressOf())) ||
                FAILED(hr = device->CreateSamplerState(&sampler, m_Sampler.GetAddressOf())))
                return hr;
            m_TileShader = std::move(tile);
            m_ResolveShader = std::move(resolve);
            m_Constants = std::move(constants);
        }
        if (m_Surfaces.width == width && m_Surfaces.height == height)
            return S_OK;
        // resize는 필요한 모든 view를 만들었을 때만 과거 이력과 교체한다.
        Surfaces staged;
        for (uint32_t i = 0; i < 2; ++i)
        {
            if (FAILED(hr = CreateSurface(device, width, height, DXGI_FORMAT_R8G8B8A8_UNORM, false, staged.color[i])) ||
                FAILED(hr = CreateSurface(device, width, height, DXGI_FORMAT_R32_FLOAT, true, staged.depth[i])))
                return hr;
        }
        if (FAILED(hr = CreateSurface(device,
                                      (width + 7) / 8,
                                      (height + 7) / 8,
                                      DXGI_FORMAT_R32G32B32A32_FLOAT,
                                      true,
                                      staged.tiles)) ||
            FAILED(hr = CreateSurface(device, width, height, DXGI_FORMAT_R16G16_FLOAT, true, staged.motion)))
            return hr;
        staged.width = width;
        staged.height = height;
        m_Surfaces = std::move(staged);
        Invalidate();
        return S_OK;
    }

    HRESULT CLiveFrameInputs::BuildInputs(const TEMPORAL_FRAME_VIEW& frame, bool& reset)
    {
        using namespace DirectX;
        if (!frame.HudlessColor || !frame.PackedDepth || !frame.Context || !Finite(frame.View) ||
            !Finite(frame.Projection))
            return E_INVALIDARG;
        Ptr<ID3D11Texture2D> color, packed;
        HRESULT hr;
        if (FAILED(hr = frame.HudlessColor->QueryInterface(IID_PPV_ARGS(color.GetAddressOf()))) ||
            FAILED(hr = frame.PackedDepth->QueryInterface(IID_PPV_ARGS(packed.GetAddressOf()))))
            return hr;
        D3D11_TEXTURE2D_DESC colorDesc{}, depthDesc{};
        color->GetDesc(&colorDesc);
        packed->GetDesc(&depthDesc);
        if (!colorDesc.Width || !colorDesc.Height || colorDesc.Format != DXGI_FORMAT_R8G8B8A8_UNORM ||
            depthDesc.Format != DXGI_FORMAT_R32G32B32A32_FLOAT || colorDesc.Width != depthDesc.Width ||
            colorDesc.Height != depthDesc.Height || colorDesc.ArraySize != 1 || colorDesc.MipLevels != 1 ||
            colorDesc.SampleDesc.Count != 1 || depthDesc.SampleDesc.Count != 1)
            return E_INVALIDARG;
        Ptr<ID3D11Device> device;
        frame.Context->GetDevice(device.GetAddressOf());
        if (FAILED(hr = Prepare(device.Get(), colorDesc.Width, colorDesc.Height)))
            return hr;
        if (!frame.PackedDepthView)
            return E_INVALIDARG;

        const XMMATRIX currentVP = XMLoadFloat4x4(&frame.View) * XMLoadFloat4x4(&frame.Projection);
        const XMMATRIX inverseVP = XMMatrixInverse(nullptr, currentVP);
        if (XMMatrixIsNaN(inverseVP) || XMMatrixIsInfinite(inverseVP))
            return E_INVALIDARG;
        reset = !m_LastFrame || frame.FrameId != m_LastFrame + 1 || frame.Level != m_LastLevel ||
                !std::isfinite(frame.DeltaSeconds) || frame.DeltaSeconds > .25f ||
                CameraCut(m_PreviousView, frame.View, m_PreviousProjection, frame.Projection);
        MotionConstants params{};
        params.width = colorDesc.Width;
        params.height = colorDesc.Height;
        params.reset = reset;
        XMStoreFloat4x4(&params.clipToPrevious,
                        reset ? XMMatrixIdentity()
                              : inverseVP * XMLoadFloat4x4(&m_PreviousView) * XMLoadFloat4x4(&m_PreviousProjection));
        if (!Finite(params.clipToPrevious))
            return E_INVALIDARG;

        // 그래픽 장치는 이 복사본만 차용한다. 뒤에 그리는 HUD와 ImGui가 이전 입력을 오염시키지 않는다.
        auto& surfaces = m_Surfaces;
        auto* context = frame.Context;
        context->CopyResource(surfaces.color[m_Write].texture.Get(), color.Get());
        const ScopedMotionBindings oldBindings(context);
        context->UpdateSubresource(m_Constants.Get(), 0, nullptr, &params, 0, 0);
        context->CSSetConstantBuffers(0, 1, m_Constants.GetAddressOf());
        context->CSSetSamplers(0, 1, m_Sampler.GetAddressOf());
        ID3D11ShaderResourceView* inputs[] = {surfaces.color[m_Write].srv.Get(),
                                              surfaces.color[1 - m_Write].srv.Get(),
                                              frame.PackedDepthView,
                                              surfaces.depth[1 - m_Write].srv.Get()};
        context->CSSetShaderResources(0, 4, inputs);
        context->CSSetShader(m_TileShader.Get(), nullptr, 0);
        context->CSSetUnorderedAccessViews(0, 1, surfaces.tiles.uav.GetAddressOf(), nullptr);
        context->Dispatch((colorDesc.Width + 63) / 64, (colorDesc.Height + 63) / 64, 1);
        ID3D11UnorderedAccessView* targets[] = {surfaces.depth[m_Write].uav.Get(), surfaces.motion.uav.Get()};
        context->CSSetUnorderedAccessViews(0, 2, targets, nullptr);
        context->CSSetShaderResources(4, 1, surfaces.tiles.srv.GetAddressOf());
        context->CSSetShader(m_ResolveShader.Get(), nullptr, 0);
        context->Dispatch((colorDesc.Width + 7) / 8, (colorDesc.Height + 7) / 8, 1);
        return S_OK;
    }

    HRESULT CLiveFrameInputs::Stage(const TEMPORAL_FRAME_VIEW& frame, CGraphic_Device& graphics, uint32_t multiplier)
    {
        bool reset = false;
        m_InputResult = BuildInputs(frame, reset);
        if (FAILED(m_InputResult))
        {
            Invalidate();
            return m_InputResult;
        }
        // 장치/provider의 상태 메시지는 장치가 소유한다. 입력 준비의 오류가 그 상태를 숨기지 않는다.
        const HRESULT staged = graphics.Stage_LiveXmx(frame.FrameId,
                                                      multiplier,
                                                      reset,
                                                      frame.Projection,
                                                      m_Surfaces.color[m_Write].texture.Get(),
                                                      m_Surfaces.depth[m_Write].texture.Get(),
                                                      m_Surfaces.motion.texture.Get());
        if (FAILED(staged))
        {
            Invalidate();
            return staged;
        }
        m_LastFrame = frame.FrameId;
        m_LastLevel = frame.Level;
        m_PreviousView = frame.View;
        m_PreviousProjection = frame.Projection;
        m_Write = 1 - m_Write;
        return S_OK;
    }
}

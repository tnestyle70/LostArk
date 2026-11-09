#include "Renderer.h"
#include "DisplayExposureMeter.h"
#include "TemporalFrameView.h"
#include "GpuSceneVisibility.h"
#include "OcclusionCuller.h"
#include "BlendSortKey.h"
#include "DirectXTK/DDSTextureLoader.h"
#include "Engine_RenderTypes.h"
#include "Engine_VertexTypes.h"
#include "Material.h"
#include "Render_OutputContract.h"
#include "Profiler.h"

#include <cmath>
#include <fstream>
#include <chrono>
#include <iomanip>
#include <typeinfo>
#include <filesystem>

namespace
{
	void WriteRendererFailure(
        const char* stage, const HRESULT result, const char* objectType = nullptr) noexcept
    {
        try
        {
            static unsigned int records = 0u;
            if (records >= 256u) return;
            ++records;
            wchar_t modulePath[32768]{};
            const DWORD length = GetModuleFileNameW(nullptr, modulePath, 32768u);
            std::filesystem::path path = "RendererExit.user.log";
            if (length > 0u && length < 32768u)
                path = std::filesystem::path(modulePath).parent_path().parent_path().parent_path() /
                    L"Default" / L"RendererExit.user.log";
            std::error_code error;
            const auto bytes = std::filesystem::file_size(path, error);
            const bool rotate = !error && bytes >= 1024u * 1024u;
            std::ofstream output(path, std::ios::binary | (rotate ? std::ios::trunc : std::ios::app));
            if (!output) return;
            const auto unixMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::system_clock::now().time_since_epoch()).count();
            output << "utc_ms=" << unixMs << " pid=" << GetCurrentProcessId() << " tick=" << GetTickCount64()
                << " stage=" << (stage ? stage : "unknown") << " hr=0x" << std::hex
                << std::uppercase << static_cast<unsigned long>(result) << std::dec;
            if (objectType) output << " object=" << objectType;
            output << '\n';
        }
        catch (...) { }
    }
}
#include "GameInstance.h"
#include "Presentation_Manager.h"
#include "Transform.h"

#include <algorithm>
#include <cfloat>
#include <cstring>
#include <cmath>

namespace
{
	constexpr uint32_t DEFERRED_PASS_SCENE_RESOLVE =
		ETOUI(DEFERRED::SCENE_RESOLVE);
	constexpr uint32_t DEFERRED_PASS_RGB_NOISE =
		ETOUI(DEFERRED::PRESENTATION_RGB_NOISE);
	constexpr uint32_t DEFERRED_PASS_ZOOM_BLUR =
		ETOUI(DEFERRED::PRESENTATION_ZOOM_BLUR);
	constexpr uint32_t DEFERRED_PASS_FILM_NOISE =
		ETOUI(DEFERRED::PRESENTATION_FILM_NOISE);
	constexpr uint32_t DEFERRED_PASS_TEXTURED_OVERLAY =
		PRESENTATION_TEXTURED_OVERLAY_PASS_INDEX;
	constexpr uint32_t DEFERRED_PASS_CHROMATIC_ABERRATION =
		ETOUI(DEFERRED::PRESENTATION_CHROMATIC_ABERRATION);

	static_assert(8u == DEFERRED_PASS_SCENE_RESOLVE);
	static_assert(9u == DEFERRED_PASS_RGB_NOISE);
	static_assert(10u == DEFERRED_PASS_ZOOM_BLUR);
	static_assert(11u == DEFERRED_PASS_FILM_NOISE);
	static_assert(14u == DEFERRED_PASS_TEXTURED_OVERLAY);
	static_assert(12u == ETOUI(DEFERRED::SSAO_RAW));
	static_assert(13u == ETOUI(DEFERRED::SSAO_BLUR));
	static_assert(15u == DEFERRED_PASS_CHROMATIC_ABERRATION);
	static_assert(16u == ETOUI(DEFERRED::SPOT));
	static_assert(17u == ETOUI(DEFERRED::PRESENTATION_DISPLAY_OVERLAY));
	static_assert(18u == ETOUI(DEFERRED::SOURCE_LIGHT_MASK));
	static_assert(19u == ETOUI(DEFERRED::SOURCE_DIRECTIONAL));
	static_assert(20u == ETOUI(DEFERRED::SOURCE_POINT));
	static_assert(21u == ETOUI(DEFERRED::SOURCE_SPOT));
	static_assert(28u == ETOUI(DEFERRED::SOURCE_LUT_BAKE));
	static_assert(29u == ETOUI(DEFERRED::SOURCE_LUT_BAKE_NEUTRAL));
	static_assert(30u == ETOUI(DEFERRED::PORTRAIT_RESOLVE));
	static_assert(31u == ETOUI(DEFERRED::END));

	bool_t IsFiniteInRange(const f32_t fValue, const f32_t fMinimum,
		const f32_t fMaximum)
	{
		return std::isfinite(fValue) &&
			fValue >= fMinimum && fValue <= fMaximum;
	}


	bool_t IsValidSourcePostProcess(const SOURCE_POST_PROCESS_SETTINGS& source)
	{
		const auto vectorInRange = [](const float3_t& v, float minimum, float maximum)
		{ return IsFiniteInRange(v.x, minimum, maximum) && IsFiniteInRange(v.y, minimum, maximum) && IsFiniteInRange(v.z, minimum, maximum); };
		if (!IsFiniteInRange(source.fToneScale, 0.000001f, 64.f) ||
			!IsFiniteInRange(source.fToneRange, 0.000001f, 128.f) ||
			!IsFiniteInRange(source.fToneToe, 0.f, 1.f) ||
			!IsFiniteInRange(source.fDesaturation, 0.f, 1.f) ||
			!vectorInRange(source.vHighlights, 0.000001f, 64.f) ||
			!vectorInRange(source.vMidtones, 0.000001f, 64.f) ||
			!vectorInRange(source.vShadows, -64.f, 64.f) ||
			!vectorInRange(source.vColorize, 0.f, 64.f) || source.LutLayers.size() > 32u) return false;
		float weight = 0.f;
		for (const auto& layer : source.LutLayers)
		{
			if (!IsFiniteInRange(layer.fWeight, 0.f, 1.f)) return false;
			weight += layer.fWeight;
		}
		return source.LutLayers.empty() || fabsf(weight - 1.f) < 0.0001f;
	}

	// 최종 합성과 효과의 역보정이 같은 source tone 입력을 사용하도록 packing을 공유한다.
	float4_t PackSourceToneCurve(const SOURCE_POST_PROCESS_SETTINGS& source)
	{
		const float scale = (std::max)(0.000001f, source.fToneScale);
		const float inverseScale = 1.f / scale;
		const float curveA = .22f * inverseScale;
		const float curveB = 1.f / (source.fToneRange / (source.fToneRange + curveA));
		return float4_t(curveA, curveB, sqrtf(curveB * curveA * inverseScale) - curveA, scale);
	}

	bool_t SameSourceGrading(const SOURCE_POST_PROCESS_SETTINGS& a, const SOURCE_POST_PROCESS_SETTINGS& b)
	{
		const auto equal = [](const float3_t& x, const float3_t& y) { return x.x == y.x && x.y == y.y && x.z == y.z; };
		if (a.fDesaturation != b.fDesaturation || !equal(a.vHighlights,b.vHighlights) ||
			!equal(a.vMidtones,b.vMidtones) || !equal(a.vShadows,b.vShadows) ||
			!equal(a.vColorize,b.vColorize) || a.LutLayers.size() != b.LutLayers.size()) return false;
		for (size_t i = 0u; i < a.LutLayers.size(); ++i)
			if (a.LutLayers[i].pLut != b.LutLayers[i].pLut || a.LutLayers[i].fWeight != b.LutLayers[i].fWeight) return false;
		return true;
	}


	struct ScopedSourceLutState final
	{
		ID3D11DeviceContext* context;
		ID3D11RenderTargetView* targets[8]{};
		ComPtr<ID3D11DepthStencilView> depth;
		D3D11_VIEWPORT viewports[16]{}; UINT viewportCount=16u;
		ComPtr<ID3D11VertexShader> vs; ComPtr<ID3D11PixelShader> ps; ComPtr<ID3D11GeometryShader> gs;
		ComPtr<ID3D11InputLayout> layout; ComPtr<ID3D11Buffer> vertex,index;
		UINT stride=0u,offset=0u,indexOffset=0u; DXGI_FORMAT indexFormat=DXGI_FORMAT_UNKNOWN;
		D3D11_PRIMITIVE_TOPOLOGY topology=D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;
		ComPtr<ID3D11BlendState> blend; float blendFactor[4]{}; UINT sampleMask=0u;
		ComPtr<ID3D11DepthStencilState> depthState; UINT stencilRef=0u;
		ComPtr<ID3D11RasterizerState> raster;
		ID3D11ShaderResourceView* resources[128]{}; ID3D11SamplerState* samplers[16]{};
		ID3D11Buffer* psBuffers[14]{}; ID3D11Buffer* vsBuffers[14]{};
		explicit ScopedSourceLutState(ID3D11DeviceContext* value) : context(value)
		{
			context->OMGetRenderTargets(8u,targets,depth.GetAddressOf());
			context->RSGetViewports(&viewportCount,viewports);
			context->VSGetShader(vs.GetAddressOf(),nullptr,nullptr); context->PSGetShader(ps.GetAddressOf(),nullptr,nullptr);
			context->GSGetShader(gs.GetAddressOf(),nullptr,nullptr); context->IAGetInputLayout(layout.GetAddressOf());
			context->IAGetVertexBuffers(0u,1u,vertex.GetAddressOf(),&stride,&offset);
			context->IAGetIndexBuffer(index.GetAddressOf(),&indexFormat,&indexOffset); context->IAGetPrimitiveTopology(&topology);
			context->OMGetBlendState(blend.GetAddressOf(),blendFactor,&sampleMask);
			context->OMGetDepthStencilState(depthState.GetAddressOf(),&stencilRef); context->RSGetState(raster.GetAddressOf());
			context->PSGetShaderResources(0u,128u,resources); context->PSGetSamplers(0u,16u,samplers);
			context->PSGetConstantBuffers(0u,14u,psBuffers); context->VSGetConstantBuffers(0u,14u,vsBuffers);
		}
		~ScopedSourceLutState()
		{
			ID3D11ShaderResourceView* empty[128]{}; context->PSSetShaderResources(0u,128u,empty);
			context->OMSetRenderTargets(8u,targets,depth.Get()); context->RSSetViewports(viewportCount,viewports);
			context->VSSetShader(vs.Get(),nullptr,0u); context->PSSetShader(ps.Get(),nullptr,0u); context->GSSetShader(gs.Get(),nullptr,0u);
			context->IASetInputLayout(layout.Get()); ID3D11Buffer* vb=vertex.Get(); context->IASetVertexBuffers(0u,1u,&vb,&stride,&offset);
			context->IASetIndexBuffer(index.Get(),indexFormat,indexOffset); context->IASetPrimitiveTopology(topology);
			context->OMSetBlendState(blend.Get(),blendFactor,sampleMask); context->OMSetDepthStencilState(depthState.Get(),stencilRef);
			context->RSSetState(raster.Get()); context->PSSetShaderResources(0u,128u,resources); context->PSSetSamplers(0u,16u,samplers);
			context->PSSetConstantBuffers(0u,14u,psBuffers); context->VSSetConstantBuffers(0u,14u,vsBuffers);
			for(auto* p:targets) if(p)p->Release(); for(auto* p:resources) if(p)p->Release();
			for(auto* p:samplers) if(p)p->Release(); for(auto* p:psBuffers) if(p)p->Release(); for(auto* p:vsBuffers) if(p)p->Release();
		}
	};

	bool_t IsValidRenderQualitySettings(
		const RENDER_QUALITY_SETTINGS& Settings)
	{
		return
			Settings.iTextureMinMip <= 3u &&
			IsValidSourcePostProcess(Settings.SourcePostProcess) &&
            IsFiniteInRange(Settings.fSSGIStrength, 0.f, 2.f) &&
            IsFiniteInRange(Settings.fSSGIRadius, 0.1f, 20.f) &&
            (Settings.iSSGISampleCount == 4u || Settings.iSSGISampleCount == 8u || Settings.iSSGISampleCount == 16u) &&
            IsFiniteInRange(Settings.fSSRStrength, 0.f, 2.f) &&
            IsFiniteInRange(Settings.fSSRMaxDistance, 0.1f, 100.f) &&
            IsFiniteInRange(Settings.fSSRThickness, 0.01f, 2.f) &&
            (Settings.iSSRStepCount == 16u || Settings.iSSRStepCount == 32u || Settings.iSSRStepCount == 64u) &&
            (Settings.iSSAOSampleCount == 4u || Settings.iSSAOSampleCount == 8u ||
                Settings.iSSAOSampleCount == 12u) &&
			IsFiniteInRange(Settings.vBloomTint.x, 0.f, 1.f) &&
			IsFiniteInRange(Settings.vBloomTint.y, 0.f, 1.f) &&
			IsFiniteInRange(Settings.vBloomTint.z, 0.f, 1.f) &&
			IsFiniteInRange(Settings.vBloomTint.w, 1.f, 1.f) &&
			IsFiniteInRange(Settings.fSceneDesaturation, 0.f, 1.f) &&
			Settings.iColorFilterType >= 0 && Settings.iColorFilterType <= 3 &&
			IsFiniteInRange(Settings.fColorFilterStrength, 0.f, 1.f) &&
			IsFiniteInRange(Settings.fSSAORadius, 0.01f, 8.f) &&
			IsFiniteInRange(Settings.fSSAOBias, 0.f, 1.f) &&
			IsFiniteInRange(Settings.fSSAOIntensity, 0.f, 4.f) &&
			IsFiniteInRange(Settings.fSSAOPower, 0.1f, 8.f) &&
			IsFiniteInRange(Settings.fSSAODistanceFade, 1.f, 1000.f) &&
			Settings.fSSAOBias < Settings.fSSAORadius &&
			Settings.fSSAODistanceFade >= Settings.fSSAORadius &&
			IsFiniteInRange(Settings.fBloomThreshold, 0.f, 64.f) &&
			IsFiniteInRange(Settings.fBloomSoftKnee, 0.f, 1.f) &&
			IsFiniteInRange(Settings.fBloomIntensity, 0.f, 16.f) &&
			IsFiniteInRange(Settings.fBloomScatter, 0.25f, 4.f) &&
			IsFiniteInRange(Settings.fExposure, 0.01f, 32.f) &&
			IsFiniteInRange(Settings.fWhitePoint, 1.f, 64.f) &&
			IsFiniteInRange(Settings.fGamma, 1.f, 3.f) &&
			IsFiniteInRange(Settings.fFXAASubpixel, 0.f, 1.f) &&
			IsFiniteInRange(Settings.fFXAAEdgeThreshold, 0.0312f, 0.333f) &&
			IsFiniteInRange(Settings.fFXAAEdgeThresholdMin, 0.0156f, 0.0833f);
	}
}

CRenderer::CRenderer(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext)
	: m_pDevice { pDevice }
	, m_pContext { pContext }
{

}

CRenderer::~CRenderer()
{
}

HRESULT CRenderer::Initialize()
{
	float2_t		vViewportSize = CGameInstance::Get().Get_ViewportSize();
	m_vShadowTexelSize = float2_t(
		1.f / static_cast<f32_t>(m_iShadowMapSize),
		1.f / static_cast<f32_t>(m_iShadowMapSize));
	m_iBloomWidth = max(1u, static_cast<uint32_t>(vViewportSize.x) / 2u);
	m_iBloomHeight = max(1u, static_cast<uint32_t>(vViewportSize.y) / 2u);
	m_vBloomTexelSize = float2_t(
		1.f / static_cast<f32_t>(m_iBloomWidth),
		1.f / static_cast<f32_t>(m_iBloomHeight));
	m_iSSAOWidth = max(1u, static_cast<uint32_t>(vViewportSize.x) / 2u);
	m_iSSAOHeight = max(1u, static_cast<uint32_t>(vViewportSize.y) / 2u);
	m_vSSAOTexelSize = float2_t(
		1.f / static_cast<f32_t>(m_iSSAOWidth),
		1.f / static_cast<f32_t>(m_iSSAOHeight));

	/* For.Target_Diffuse */
	if (FAILED(CGameInstance::Get().Add_RenderTarget(TEXT("Target_Diffuse"), vViewportSize.x, vViewportSize.y,
		DXGI_FORMAT_R8G8B8A8_UNORM, float4_t(1.f, 1.f, 1.f, 0.f))))
		return E_FAIL;

	/* For.Target_Normal */
	if (FAILED(CGameInstance::Get().Add_RenderTarget(TEXT("Target_Normal"), vViewportSize.x, vViewportSize.y,
		DXGI_FORMAT_R16G16B16A16_UNORM, float4_t(1.f, 1.f, 1.f, 1.f))))
		return E_FAIL;

	/* For.Target_Shade */
	if (FAILED(CGameInstance::Get().Add_RenderTarget(TEXT("Target_Shade"), vViewportSize.x, vViewportSize.y,
		DXGI_FORMAT_R16G16B16A16_FLOAT, float4_t(0.f, 0.f, 0.f, 0.f))))
		return E_FAIL;

	/* For.Target_Depth */
	if (FAILED(CGameInstance::Get().Add_RenderTarget(TEXT("Target_Depth"), vViewportSize.x, vViewportSize.y,
		DXGI_FORMAT_R32G32B32A32_FLOAT, float4_t(1.f, 1.f, 1.f, 0.f))))
		return E_FAIL;

	/* For.Target_Specular */
	if (FAILED(CGameInstance::Get().Add_RenderTarget(TEXT("Target_Specular"), vViewportSize.x, vViewportSize.y,
		DXGI_FORMAT_R16G16B16A16_FLOAT, float4_t(0.f, 0.f, 0.f, 0.f))))
		return E_FAIL;

	/* Material input RGB is separate from accumulated light specular. */
	if (FAILED(CGameInstance::Get().Add_RenderTarget(TEXT("Target_MaterialSpecular"), vViewportSize.x, vViewportSize.y,
		DXGI_FORMAT_R16G16B16A16_FLOAT, float4_t(0.f, 0.f, 0.f, 0.f))))
		return E_FAIL;

    // 원본 캐릭터 직접광 계산에는 UV와 전체 tangent basis가 필요하다.
    if (FAILED(CGameInstance::Get().Add_RenderTarget(TEXT("Target_CharacterSurface"), vViewportSize.x, vViewportSize.y,
        DXGI_FORMAT_R32G32B32A32_FLOAT, float4_t(0.f, 0.f, 0.f, 0.f))) ||
        FAILED(CGameInstance::Get().Add_RenderTarget(TEXT("Target_CharacterGeometry"), vViewportSize.x, vViewportSize.y,
        DXGI_FORMAT_R16G16B16A16_FLOAT, float4_t(0.f, 0.f, 0.f, 0.f))))
        return E_FAIL;

	/* For.Target_PickPos */
	if (FAILED(CGameInstance::Get().Add_RenderTarget(TEXT("Target_PickPos"), vViewportSize.x, vViewportSize.y,
		DXGI_FORMAT_R32G32B32A32_FLOAT, float4_t(0.f, 0.f, 0.f, 0.f))))
		return E_FAIL;

	/* For.Target_Emissive */
	if (FAILED(CGameInstance::Get().Add_RenderTarget(TEXT("Target_Emissive"), vViewportSize.x, vViewportSize.y,
		DXGI_FORMAT_R16G16B16A16_FLOAT, float4_t(0.f, 0.f, 0.f, 0.f))))
		return E_FAIL;

	/* For.Target_SceneHDR */
	/* Scene colour before tone mapping. FP16 so values above 1 survive. */
	if (FAILED(CGameInstance::Get().Add_RenderTarget(TEXT("Target_SceneHDR"), vViewportSize.x, vViewportSize.y,
		DXGI_FORMAT_R16G16B16A16_FLOAT, float4_t(0.f, 0.f, 0.f, 0.f))))
		return E_FAIL;

	// 모든 이펙트가 하나의 전체 해상도 contribution target을 공유한다.
	if (FAILED(CGameInstance::Get().Add_RenderTarget(TEXT("Target_SceneBloom"), vViewportSize.x, vViewportSize.y,
		DXGI_FORMAT_R16G16B16A16_FLOAT, float4_t(0.f, 0.f, 0.f, 0.f))))
		return E_FAIL;

	/* 굴절 이펙트는 이 snapshot을 읽고 결과는 SceneHDR에 쓴다. */
	if (FAILED(CGameInstance::Get().Add_RenderTarget(TEXT("Target_EffectSceneColor"), vViewportSize.x, vViewportSize.y,
		DXGI_FORMAT_R16G16B16A16_FLOAT, float4_t(0.f, 0.f, 0.f, 0.f))))
		return E_FAIL;

	if (FAILED(CGameInstance::Get().Add_RenderTarget(TEXT("Target_EffectSceneBloom"), vViewportSize.x, vViewportSize.y,
		DXGI_FORMAT_R16G16B16A16_FLOAT, float4_t(0.f, 0.f, 0.f, 0.f))))
		return E_FAIL;

	/* 부호 있는 변위의 RG는 일반 이펙트, BA는 receiver를 분리한 noise용이다. */
	if (FAILED(CGameInstance::Get().Add_RenderTarget(TEXT("Target_Distortion"), vViewportSize.x, vViewportSize.y,
		DXGI_FORMAT_R16G16B16A16_FLOAT, float4_t(0.f, 0.f, 0.f, 0.f))))
		return E_FAIL;

	/* Half-resolution ambient occlusion: raw estimate plus bilateral resolve. */
	if (FAILED(CGameInstance::Get().Add_RenderTarget(TEXT("Target_SSAORaw"), m_iSSAOWidth, m_iSSAOHeight,
		DXGI_FORMAT_R16_FLOAT, float4_t(1.f, 1.f, 1.f, 1.f))))
		return E_FAIL;
	if (FAILED(CGameInstance::Get().Add_RenderTarget(TEXT("Target_SSAOBlur"), m_iSSAOWidth, m_iSSAOHeight,
		DXGI_FORMAT_R16_FLOAT, float4_t(1.f, 1.f, 1.f, 1.f))))
		return E_FAIL;

	/* Half-resolution bloom chain. R11G11B10 preserves positive HDR energy. */
	if (FAILED(CGameInstance::Get().Add_RenderTarget(TEXT("Target_BloomExtract"), m_iBloomWidth, m_iBloomHeight,
		DXGI_FORMAT_R11G11B10_FLOAT, float4_t(0.f, 0.f, 0.f, 0.f))))
		return E_FAIL;
	if (FAILED(CGameInstance::Get().Add_RenderTarget(TEXT("Target_BloomPing"), m_iBloomWidth, m_iBloomHeight,
		DXGI_FORMAT_R11G11B10_FLOAT, float4_t(0.f, 0.f, 0.f, 0.f))))
		return E_FAIL;
	if (FAILED(CGameInstance::Get().Add_RenderTarget(TEXT("Target_BloomResult"), m_iBloomWidth, m_iBloomHeight,
		DXGI_FORMAT_R11G11B10_FLOAT, float4_t(0.f, 0.f, 0.f, 0.f))))
		return E_FAIL;

	if (FAILED(Ready_Shadow_Resources()))
		return E_FAIL;
	if (FAILED(Ready_Bloom_DSV()))
		return E_FAIL;
	if (FAILED(Ready_SSAO_DSV()))
		return E_FAIL;
	if (FAILED(Ready_ScenePostTargets(
		static_cast<uint32_t>(vViewportSize.x),
		static_cast<uint32_t>(vViewportSize.y))))
	{
		return E_FAIL;
	}



	/* MRT_GameObject */
	if (FAILED(CGameInstance::Get().Add_MRT(TEXT("MRT_GameObject"), TEXT("Target_Diffuse"))))
		return E_FAIL;
	if (FAILED(CGameInstance::Get().Add_MRT(TEXT("MRT_GameObject"), TEXT("Target_Normal"))))
		return E_FAIL;
	if (FAILED(CGameInstance::Get().Add_MRT(TEXT("MRT_GameObject"), TEXT("Target_Depth"))))
		return E_FAIL;
	if (FAILED(CGameInstance::Get().Add_MRT(TEXT("MRT_GameObject"), TEXT("Target_PickPos"))))
		return E_FAIL;
	if (FAILED(CGameInstance::Get().Add_MRT(TEXT("MRT_GameObject"), TEXT("Target_Emissive"))))
		return E_FAIL;
	if (FAILED(CGameInstance::Get().Add_MRT(TEXT("MRT_GameObject"), TEXT("Target_MaterialSpecular"))))
		return E_FAIL;
    if (FAILED(CGameInstance::Get().Add_MRT(TEXT("MRT_GameObject"), TEXT("Target_CharacterSurface"))))
        return E_FAIL;
    if (FAILED(CGameInstance::Get().Add_MRT(TEXT("MRT_GameObject"), TEXT("Target_CharacterGeometry"))))
        return E_FAIL;

	/* MRT_LightAcc */
	if (FAILED(CGameInstance::Get().Add_MRT(TEXT("MRT_LightAcc"), TEXT("Target_Shade"))))
		return E_FAIL;
	if (FAILED(CGameInstance::Get().Add_MRT(TEXT("MRT_LightAcc"), TEXT("Target_Specular"))))
		return E_FAIL;

	/* MRT_SceneHDR */
	if (FAILED(CGameInstance::Get().Add_MRT(TEXT("MRT_SceneHDR"), TEXT("Target_SceneHDR"))))
		return E_FAIL;
	if (FAILED(CGameInstance::Get().Add_MRT(TEXT("MRT_SceneHDR"), TEXT("Target_Distortion"))))
		return E_FAIL;
	if (FAILED(CGameInstance::Get().Add_MRT(TEXT("MRT_SceneHDR"), TEXT("Target_SceneBloom"))))
		return E_FAIL;

	/* Half-resolution bloom ping-pong targets. */
	if (FAILED(CGameInstance::Get().Add_MRT(TEXT("MRT_BloomExtract"), TEXT("Target_BloomExtract"))))
		return E_FAIL;
	if (FAILED(CGameInstance::Get().Add_MRT(TEXT("MRT_BloomPing"), TEXT("Target_BloomPing"))))
		return E_FAIL;
	if (FAILED(CGameInstance::Get().Add_MRT(TEXT("MRT_BloomResult"), TEXT("Target_BloomResult"))))
		return E_FAIL;

	/* Half-resolution SSAO raw and bilateral targets. */
	if (FAILED(CGameInstance::Get().Add_MRT(TEXT("MRT_SSAORaw"), TEXT("Target_SSAORaw"))))
		return E_FAIL;
	if (FAILED(CGameInstance::Get().Add_MRT(TEXT("MRT_SSAOBlur"), TEXT("Target_SSAOBlur"))))
		return E_FAIL;

	m_pVIBuffer = CVIBuffer_Rect::Create(m_pDevice, m_pContext);
	if (nullptr == m_pVIBuffer)
		return E_FAIL;

	m_pShader = CShader::Create(m_pDevice, m_pContext, TEXT("../Bin/ShaderFiles/Shader_Deferred.hlsl"), VTXTEX::Elements, VTXTEX::iNumElements);
	if (nullptr == m_pShader)
		return E_FAIL;
	
	XMStoreFloat4x4(&m_WorldMatrix, XMMatrixScaling(vViewportSize.x, vViewportSize.y, 1.f));
	XMStoreFloat4x4(&m_ViewMatrix, XMMatrixIdentity());
	XMStoreFloat4x4(&m_ProjMatrix,
		XMMatrixOrthographicLH(vViewportSize.x, vViewportSize.y, 0.f, 1.f));

#ifdef _DEBUG
	//if (FAILED(CGameInstance::Get().Ready_RT_DebugDesc(TEXT("Target_Diffuse"), 150.f, 150.f, 300.f, 300.f)))
	//	return E_FAIL;
	//if (FAILED(CGameInstance::Get().Ready_RT_DebugDesc(TEXT("Target_Normal"), 150.f, 450.f, 300.f, 300.f)))
	//	return E_FAIL;
	//if (FAILED(CGameInstance::Get().Ready_RT_DebugDesc(TEXT("Target_Shade"), 450.f, 150.f, 300.f, 300.f)))
	//	return E_FAIL;
	//if (FAILED(CGameInstance::Get().Ready_RT_DebugDesc(TEXT("Target_Specular"), 450.f, 450.f, 300.f, 300.f)))
	//	return E_FAIL;
#endif

	return S_OK;
}

HRESULT CRenderer::Stage_ViewportResize(uint32_t width, uint32_t height,
    const CTarget_Manager& targets, VIEWPORT_RESIZE_STATE& output) const
{
    if (width == 0u || height == 0u || width > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION ||
        height > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION) return E_INVALIDARG;
    VIEWPORT_RESIZE_STATE staged;
    staged.Width = width;
    staged.Height = height;
    const uint32_t halfWidth = max(1u, width / 2u), halfHeight = max(1u, height / 2u);
    const wchar_t* fullTargets[] = {
        L"Target_Diffuse", L"Target_Normal", L"Target_Shade", L"Target_Depth",
        L"Target_Specular", L"Target_MaterialSpecular", L"Target_CharacterSurface",
        L"Target_CharacterGeometry", L"Target_PickPos", L"Target_Emissive",
        L"Target_SceneHDR", L"Target_SceneBloom", L"Target_EffectSceneColor",
        L"Target_EffectSceneBloom", L"Target_Distortion"
    };
    const wchar_t* halfTargets[] = {
        L"Target_SSAORaw", L"Target_SSAOBlur", L"Target_BloomExtract",
        L"Target_BloomPing", L"Target_BloomResult"
    };
    vector<CTarget_Manager::RESIZE_REQUEST> requests;
    requests.reserve(size(fullTargets) + size(halfTargets));
    for (const auto* tag : fullTargets) requests.push_back({tag, width, height});
    for (const auto* tag : halfTargets) requests.push_back({tag, halfWidth, halfHeight});
    HRESULT result = targets.Stage_Resize(requests, staged.Targets);
    if (FAILED(result)) return result;

    const auto stageDepth = [this](uint32_t w, uint32_t h,
        ComPtr<ID3D11DepthStencilView>& depth) -> HRESULT
    {
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = w; desc.Height = h;
        desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1u;
        desc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
        desc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
        ComPtr<ID3D11Texture2D> texture;
        HRESULT hr = m_pDevice->CreateTexture2D(&desc, nullptr, texture.GetAddressOf());
        if (SUCCEEDED(hr)) hr = m_pDevice->CreateDepthStencilView(texture.Get(), nullptr, depth.GetAddressOf());
        return hr;
    };
    result = stageDepth(halfWidth, halfHeight, staged.BloomDSV);
    if (SUCCEEDED(result)) result = stageDepth(halfWidth, halfHeight, staged.SSAODSV);
    if (SUCCEEDED(result)) result = stageDepth(width, height, staged.SourceLightMaskDSV);
    if (FAILED(result)) return result;

    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = width; desc.Height = height;
    desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1u;
    desc.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    for (size_t index = 0u; index < 2u; ++index)
    {
        ComPtr<ID3D11Texture2D> bloom;
        result = m_pDevice->CreateTexture2D(&desc, nullptr, staged.ScenePostTextures[index].GetAddressOf());
        if (SUCCEEDED(result)) result = m_pDevice->CreateRenderTargetView(staged.ScenePostTextures[index].Get(),
            nullptr, staged.ScenePostRTVs[index].GetAddressOf());
        if (SUCCEEDED(result)) result = m_pDevice->CreateShaderResourceView(staged.ScenePostTextures[index].Get(),
            nullptr, staged.ScenePostSRVs[index].GetAddressOf());
        if (SUCCEEDED(result)) result = m_pDevice->CreateTexture2D(&desc, nullptr, bloom.GetAddressOf());
        if (SUCCEEDED(result)) result = m_pDevice->CreateRenderTargetView(bloom.Get(), nullptr,
            staged.SceneBloomPostRTVs[index].GetAddressOf());
        if (SUCCEEDED(result)) result = m_pDevice->CreateShaderResourceView(bloom.Get(), nullptr,
            staged.SceneBloomPostSRVs[index].GetAddressOf());
        if (FAILED(result)) return result;
    }
    output = std::move(staged);
    return S_OK;
}

void CRenderer::Commit_ViewportResize(CTarget_Manager& targets, VIEWPORT_RESIZE_STATE& staged) noexcept
{
    const auto previous = CGameInstance::Get().Get_ViewportSize();
    targets.Commit_Resize(staged.Targets, static_cast<f32_t>(staged.Width) - previous.x,
        static_cast<f32_t>(staged.Height) - previous.y);
    m_pBloomDSV.Swap(staged.BloomDSV);
    m_pSSAODSV.Swap(staged.SSAODSV);
    m_pSourceLightMaskDSV.Swap(staged.SourceLightMaskDSV);
    m_iSourceLightMaskWidth = staged.Width; m_iSourceLightMaskHeight = staged.Height;
    m_iSourceLightMaskFailedWidth = m_iSourceLightMaskFailedHeight = 0u;
    m_pPickingRTV.Reset();
    m_pPickingTexture.Reset();
    m_pPickingDSV.Reset();
    m_pPickingDepthTexture.Reset();
    m_PickingDepthDesc = {};
    m_PickingDSVDesc = {};
    m_bPickingDepthCaptured = false;
    m_iBloomWidth = m_iSSAOWidth = max(1u, staged.Width / 2u);
    m_iBloomHeight = m_iSSAOHeight = max(1u, staged.Height / 2u);
    m_vBloomTexelSize = m_vSSAOTexelSize = float2_t(1.f / m_iBloomWidth, 1.f / m_iBloomHeight);
    for (size_t index = 0u; index < 2u; ++index)
    {
        m_pScenePostTextures[index].Swap(staged.ScenePostTextures[index]);
        m_pScenePostRTVs[index].Swap(staged.ScenePostRTVs[index]);
        m_pScenePostSRVs[index].Swap(staged.ScenePostSRVs[index]);
        m_pSceneBloomPostRTVs[index].Swap(staged.SceneBloomPostRTVs[index]);
        m_pSceneBloomPostSRVs[index].Swap(staged.SceneBloomPostSRVs[index]);
    }
    m_iScenePostWidth = staged.Width; m_iScenePostHeight = staged.Height;
    m_iScenePostFinalTarget = 0u;
    // 대기 중인 scene-color capture 요청은 크기 변경 뒤 다음 draw로 넘긴다.
    XMStoreFloat4x4(&m_WorldMatrix, XMMatrixScaling(static_cast<f32_t>(staged.Width),
        static_cast<f32_t>(staged.Height), 1.f));
    XMStoreFloat4x4(&m_ProjMatrix, XMMatrixOrthographicLH(static_cast<f32_t>(staged.Width),
        static_cast<f32_t>(staged.Height), 0.f, 1.f));
    // quality·원본 LUT·scene 환경·고정 해상도 그림자 자원은 크기 변경 때 유지한다.
}

HRESULT CRenderer::Request_Portrait(PORTRAIT_REQUEST Request)
{
	if (nullptr == Request.pDestination || 0u == Request.iWidth || 0u == Request.iHeight ||
		!Request.DrawSubject)
	{
		return E_INVALIDARG;
	}

	m_PortraitRequests.push_back(std::move(Request));

	return S_OK;
}

HRESULT CRenderer::Add_RenderObject(RENDERGROUP eRenderGroupID, shared_ptr<CGameObject> pRenderObject)
{
	if (nullptr == pRenderObject ||
		eRenderGroupID >= RENDERGROUP::END)
		return E_FAIL;

	m_RenderObjects[ETOUI(eRenderGroupID)].push_back(std::move(pRenderObject));
    if (CProfiler* profiler = CGameInstance::Get().Get_Profiler())
    {
        switch (eRenderGroupID)
        {
        case RENDERGROUP::PRIORITY: profiler->Add_Counter(EProfilerCounter::RenderSubmissionsPriority); break;
        case RENDERGROUP::SHADOW: profiler->Add_Counter(EProfilerCounter::RenderSubmissionsShadow); break;
        case RENDERGROUP::NONBLEND: profiler->Add_Counter(EProfilerCounter::RenderSubmissionsNonBlend); break;
        case RENDERGROUP::BLEND: profiler->Add_Counter(EProfilerCounter::RenderSubmissionsBlend); break;
        default: break; // Other queues are not included in these four counters.
        }
    }

	return S_OK;
}

HRESULT CRenderer::Apply_MaterialRenderSettings(const MATERIAL_RENDER_SETTINGS& settings)
{
	if (static_cast<uint32_t>(settings.eDebugView) >= static_cast<uint32_t>(MATERIAL_DEBUG_VIEW::END))
		return E_INVALIDARG;
	const auto& pbr = settings.MapPBR;
	for (const auto value : { pbr.vContributionScale.x, pbr.vContributionScale.y,
		pbr.vContributionScale.z, pbr.vContributionScale.w })
		if (!IsFiniteInRange(value, 0.f, 4.f)) return E_INVALIDARG;
	if (!IsFiniteInRange(pbr.vSurfaceParameters.x, 0.f, 4.f) ||
		!IsFiniteInRange(pbr.vSurfaceParameters.y, -1.f, 1.f) ||
        !IsFiniteInRange(pbr.fCubeDiffuseScale, 0.f, 4.f) ||
		(pbr.vSurfaceParameters.z != 0.f && pbr.vSurfaceParameters.z != 1.f) ||
		pbr.vSurfaceParameters.w != 0.f) return E_INVALIDARG;
	m_MaterialRenderSettings = settings;
	return S_OK;
}


HRESULT CRenderer::Stage_SourceGradingLut(const SOURCE_POST_PROCESS_SETTINGS& source, f32_t gamma,
	ComPtr<ID3D11ShaderResourceView>& output)
{
	if (!m_pShader || !m_pVIBuffer) return E_FAIL;
	D3D11_TEXTURE2D_DESC desc{};
	desc.Width=256u; desc.Height=16u; desc.MipLevels=desc.ArraySize=desc.SampleDesc.Count=1u;
	desc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
	desc.Usage=D3D11_USAGE_IMMUTABLE; desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
	std::array<ComPtr<ID3D11ShaderResourceView>,4u> inputs;
	ID3D11ShaderResourceView* inputViews[4]{};
	float4_t weights{};
	float neutralWeight=source.LutLayers.empty()?1.f:0.f;
	size_t inputIndex=0u;
	for (const auto& layer : source.LutLayers)
	{
		if (!layer.pLut) { neutralWeight+=layer.fWeight; continue; }
		if (inputIndex>=inputs.size()) return E_INVALIDARG;
		std::array<uint32_t,4096u> pixels{};
		for(size_t i=0u;i<pixels.size();++i)
		{
			const auto& p=layer.pLut->Pixels[i];
			if(!IsFiniteInRange(p.x,0.f,1.f)||!IsFiniteInRange(p.y,0.f,1.f)||!IsFiniteInRange(p.z,0.f,1.f)||!IsFiniteInRange(p.w,0.f,1.f))return E_INVALIDARG;
			const auto byte=[](float v){return static_cast<uint32_t>(std::nearbyintf(v*255.f));};
			pixels[i]=byte(p.z)|(byte(p.y)<<8u)|(byte(p.x)<<16u)|(byte(p.w)<<24u);
		}
		D3D11_SUBRESOURCE_DATA initial{}; initial.pSysMem=pixels.data(); initial.SysMemPitch=256u*sizeof(uint32_t);
		ComPtr<ID3D11Texture2D> texture;
		HRESULT result=m_pDevice->CreateTexture2D(&desc,&initial,texture.GetAddressOf());
		if(SUCCEEDED(result))result=m_pDevice->CreateShaderResourceView(texture.Get(),nullptr,inputs[inputIndex].GetAddressOf());
		if(FAILED(result))return result;
		inputViews[inputIndex]=inputs[inputIndex].Get();
		(&weights.x)[inputIndex]=layer.fWeight; ++inputIndex;
	}
	desc.Usage=D3D11_USAGE_DEFAULT; desc.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
	ComPtr<ID3D11Texture2D> target;
	ComPtr<ID3D11RenderTargetView> rtv;
	ComPtr<ID3D11ShaderResourceView> staged;
	HRESULT result=m_pDevice->CreateTexture2D(&desc,nullptr,target.GetAddressOf());
	if(SUCCEEDED(result))result=m_pDevice->CreateRenderTargetView(target.Get(),nullptr,rtv.GetAddressOf());
	if(SUCCEEDED(result))result=m_pDevice->CreateShaderResourceView(target.Get(),nullptr,staged.GetAddressOf());
	if(FAILED(result))return result;
	const float d=source.fDesaturation;
	const float4_t parameters[7]={
		{source.vShadows.x,source.vShadows.y,source.vShadows.z,1.f-d},
		{1.f/source.vHighlights.x,1.f/source.vHighlights.y,1.f/source.vHighlights.z,0.f},
		{source.vMidtones.x,source.vMidtones.y,source.vMidtones.z,0.f},
		{.3f*d,.59f*d,.11f*d,0.f},
		{source.vColorize.x,source.vColorize.y,source.vColorize.z,0.f},
		{1.f,1.f,1.f,1.f/(std::max)(gamma,.0001f)},
		{0.f,0.f,0.f,0.f}};
	{
		ScopedSourceLutState restore(m_pContext.Get());
		ID3D11RenderTargetView* destination=rtv.Get();
		m_pContext->OMSetRenderTargets(1u,&destination,nullptr);
		SetUp_ViewportDesc(256u,16u);
		if(FAILED(m_pShader->Bind_Textures("g_SourceLutInputs",inputViews,4u)) ||
			FAILED(m_pShader->Bind_RawValue("g_vSourceLutWeights",&weights,sizeof(weights))) ||
			FAILED(m_pShader->Bind_RawValue("g_fSourceNeutralLutWeight",&neutralWeight,sizeof(neutralWeight))) ||
			FAILED(m_pShader->Bind_RawValue("g_vSourceGradingParameters",parameters,sizeof(parameters))) ||
			FAILED(m_pShader->Begin(ETOUI(inputIndex == 0u ? DEFERRED::SOURCE_LUT_BAKE_NEUTRAL : DEFERRED::SOURCE_LUT_BAKE))) ||
			FAILED(m_pVIBuffer->Bind_Resources()) || FAILED(m_pVIBuffer->Render())) result=E_FAIL;
		else result=m_pDevice->GetDeviceRemovedReason();
		ID3D11ShaderResourceView* empty[4]{};
		if(FAILED(m_pShader->Bind_Textures("g_SourceLutInputs",empty,4u)))result=E_FAIL;
	}
	if(FAILED(result))return result;
	output=std::move(staged);
	return S_OK;
}

HRESULT CRenderer::Apply_RenderQualitySettings(
	const RENDER_QUALITY_SETTINGS& Settings)
{
	if (!IsValidRenderQualitySettings(Settings))
		return E_INVALIDARG;

    // 설정 commit 전에 선택 program을 읽는다. 누락·오류면 이전 profile을 유지하고 실험을 거절한다.
    if ((Settings.bSSGIEnabled || Settings.bSSREnabled) && !m_pScreenSpaceLightingShader)
    {
        auto stagedShader = CShader::Create(m_pDevice, m_pContext,
            TEXT("../Bin/ShaderFiles/Shader_ScreenSpaceLighting.hlsl"), VTXTEX::Elements, VTXTEX::iNumElements);
        if (!stagedShader) return E_FAIL;
        m_pScreenSpaceLightingShader = std::move(stagedShader);
    }

	ComPtr<ID3D11ShaderResourceView> stagedLut;
	if (Settings.SourcePostProcess.bEnabled)
	{
		for (auto entry = m_SourceGradingCache.begin(); entry != m_SourceGradingCache.end(); ++entry)
			if (entry->fGamma == Settings.fGamma && SameSourceGrading(entry->Settings, Settings.SourcePostProcess))
			{
				stagedLut = entry->pTexture;
				auto recent = *entry;
				m_SourceGradingCache.erase(entry);
				m_SourceGradingCache.push_back(std::move(recent));
				break;
			}
		if (!stagedLut)
		{
			const HRESULT result = Stage_SourceGradingLut(Settings.SourcePostProcess,
				Settings.fGamma, stagedLut);
			if (FAILED(result)) return result;
			// profile·region rollback에 쓸 이전 자원을 유지한다. 상한 있는 cache가 key와 불변 원본 pixel을 보관한다.
			m_SourceGradingCache.push_back({Settings.SourcePostProcess, Settings.fGamma, stagedLut});
			if (m_SourceGradingCache.size() > 8u) m_SourceGradingCache.erase(m_SourceGradingCache.begin());
		}
	}
	m_pSourceGradingLut = stagedLut;
	// masked 정적 그림자는 색상 pass와 같은 surface mip을 읽는다.
	if (m_RenderQualitySettings.iTextureMinMip != Settings.iTextureMinMip)
		m_bStaticShadowCacheValid = false;
	m_RenderQualitySettings = Settings;
	return S_OK;
}

HRESULT CRenderer::Bind_ActiveSceneColorTransform(CShader* shader) const
{
	if (nullptr == shader) return E_INVALIDARG;
	const auto& source = m_RenderQualitySettings.SourcePostProcess;
	const int32_t enabled = source.bEnabled ? 1 : 0;
	if (enabled != 0 && !m_pSourceGradingLut) return E_FAIL;
	const float4_t curve = PackSourceToneCurve(source);
	const float exposure = m_RenderQualitySettings.fExposure;
	// Render thread가 commit한 설정과 LUT를 함께 차용한다. 실패는 호출자의 draw를 중단하며,
	// source OFF도 매번 바인딩해 이전 occurrence의 활성 상태나 LUT가 남지 않게 한다.
	if (FAILED(shader->Bind_RawValue("g_iSourcePostProcessEnabled", &enabled, sizeof(enabled))) ||
		FAILED(shader->Bind_RawValue("g_vSourceToneCurve", &curve, sizeof(curve))) ||
		FAILED(shader->Bind_RawValue("g_fSourceToneToe", &source.fToneToe, sizeof(source.fToneToe))) ||
		FAILED(shader->Bind_RawValue("g_fToneMapExposure", &exposure, sizeof(exposure))) ||
		FAILED(shader->Bind_Texture("g_SourceGradingLut", m_pSourceGradingLut))) return E_FAIL;
	return S_OK;
}

namespace
{
	bool_t IsValidHeightFogSettings(const HEIGHT_FOG_SETTINGS& Settings)
	{
		const auto finite = [](const f32_t value) { return std::isfinite(value); };
		return finite(Settings.vColor.x) && finite(Settings.vColor.y) &&
			finite(Settings.vColor.z) && finite(Settings.vColor.w) &&
			Settings.vColor.x >= 0.f && Settings.vColor.y >= 0.f &&
			Settings.vColor.z >= 0.f &&
			finite(Settings.fDensity) && Settings.fDensity >= 0.f &&
			finite(Settings.fHeightFalloff) && Settings.fHeightFalloff > 0.f &&
			finite(Settings.fTopHeight) &&
			finite(Settings.fStartDistance) && Settings.fStartDistance >= 0.f &&
			finite(Settings.fMaximumOpacity) &&
			Settings.fMaximumOpacity >= 0.f && Settings.fMaximumOpacity <= 1.f &&
			finite(Settings.fDriftSpeed) && Settings.fDriftSpeed >= 0.f &&
			finite(Settings.fDriftHeightAmplitude) &&
			Settings.fDriftHeightAmplitude >= 0.f &&
			finite(Settings.fDriftDensityAmplitude) &&
			Settings.fDriftDensityAmplitude >= 0.f &&
			finite(Settings.fCoveragePercent) &&
			Settings.fCoveragePercent >= 0.f &&
			Settings.fCoveragePercent <= 1.f &&
			finite(Settings.fWindDirectionX) &&
			finite(Settings.fWindDirectionZ) &&
			finite(Settings.fWindSpeed) && Settings.fWindSpeed >= 0.f &&
			finite(Settings.fPatchScale) && Settings.fPatchScale > 0.f &&
			finite(Settings.fPatchSoftness) &&
			Settings.fPatchSoftness > 0.f &&
			Settings.fPatchSoftness <= 0.5f &&
            finite(Settings.vInscatteringColor.x) && Settings.vInscatteringColor.x >= 0.f &&
            finite(Settings.vInscatteringColor.y) && Settings.vInscatteringColor.y >= 0.f &&
            finite(Settings.vInscatteringColor.z) && Settings.vInscatteringColor.z >= 0.f &&
            finite(Settings.vFogLightDirection.x) && finite(Settings.vFogLightDirection.y) &&
            finite(Settings.vFogLightDirection.z) && finite(Settings.vFogLightDirection.w) &&
            Settings.vFogLightDirection.w >= -1.f && Settings.vFogLightDirection.w <= 1.f &&
            (!Settings.bSourceExponential ||
                Settings.vFogLightDirection.x * Settings.vFogLightDirection.x +
                Settings.vFogLightDirection.y * Settings.vFogLightDirection.y +
                Settings.vFogLightDirection.z * Settings.vFogLightDirection.z > 0.000001f);
	}
}

// RenderingProfileService가 Resources의 RGBM DDS cube와 색·회전을 후보로 준비한다. SRV 검증 실패 시 outState와 활성 환경을 유지한다.
// 같은 경로는 기존 ComPtr를 공유하며 forceReload일 때만 다시 읽는다. SH 계수는 호출자가 후보에 별도로 채운 뒤 Commit한다.
HRESULT CRenderer::Stage_RenderEnvironment(const wstring_t& cubePath,
    const float4_t& color, const float4_t& rotationIntensity,
    RENDER_ENVIRONMENT_STATE& outState, bool_t forceReload) const
{
    const float values[] = {color.x, color.y, color.z, color.w,
        rotationIntensity.x, rotationIntensity.y, rotationIntensity.z, rotationIntensity.w};
    for (float value : values) if (!std::isfinite(value)) return E_INVALIDARG;
    if (color.x < 0.f || color.y < 0.f || color.z < 0.f || color.w < 0.f ||
        color.x > 64.f || color.y > 64.f || color.z > 64.f || color.w > 64.f ||
        rotationIntensity.z < 0.f || rotationIntensity.z > 64.f ||
        rotationIntensity.w != 0.f ||
        std::abs(rotationIntensity.x * rotationIntensity.x +
            rotationIntensity.y * rotationIntensity.y - 1.f) > .001f) return E_INVALIDARG;
    RENDER_ENVIRONMENT_STATE staged;
    staged.strCubePath = cubePath;
    staged.vColor = color;
    staged.vRotationIntensity = rotationIntensity;
    if (!cubePath.empty() && !forceReload && cubePath == m_RenderEnvironment.strCubePath &&
        m_RenderEnvironment.pCube)
    {
        // 같은 scene의 quality·분위기 편집에서는 준비한 cube를 유지한다.
        staged.pCube = m_RenderEnvironment.pCube;
    }
    else if (!cubePath.empty())
    {
        if (FAILED(CreateDDSTextureFromFileEx(m_pDevice.Get(), cubePath.c_str(), 0,
            D3D11_USAGE_DEFAULT, D3D11_BIND_SHADER_RESOURCE, 0, 0,
            DDS_LOADER_DEFAULT, nullptr, staged.pCube.GetAddressOf()))) return E_FAIL;
        D3D11_SHADER_RESOURCE_VIEW_DESC desc{};
        staged.pCube->GetDesc(&desc);
        if (desc.ViewDimension != D3D11_SRV_DIMENSION_TEXTURECUBE ||
            desc.TextureCube.MipLevels == 0u ||
            (desc.Format != DXGI_FORMAT_BC1_UNORM && desc.Format != DXGI_FORMAT_BC2_UNORM &&
             desc.Format != DXGI_FORMAT_BC3_UNORM && desc.Format != DXGI_FORMAT_R8G8B8A8_UNORM &&
             desc.Format != DXGI_FORMAT_B8G8R8A8_UNORM))
            return E_INVALIDARG;
    }
    outState = std::move(staged);
    return S_OK;
}

// 준비된 cube의 COM 참조와 값 데이터를 Renderer의 활성 환경으로 복사한다. 파일 저장이나 cube/SH 재생성은 수행하지 않는다.
void CRenderer::Commit_RenderEnvironment(const RENDER_ENVIRONMENT_STATE& state)
{
    m_RenderEnvironment = state;
}

RENDER_ENVIRONMENT_STATE CRenderer::Get_RenderEnvironment() const
{
    return m_RenderEnvironment;
}

HRESULT CRenderer::Bind_HeightFog(CShader* shader) const
{
    if (!shader) return E_INVALIDARG;
	const uint32_t iFogEnabled = m_HeightFogSettings.bEnabled ? 1u : 0u;
	const float2_t vFogWind(
		m_HeightFogSettings.fWindDirectionX,
		m_HeightFogSettings.fWindDirectionZ);
    const uint32_t sourceModel = m_HeightFogSettings.bSourceExponential ? 1u : 0u;
    if (FAILED(shader->Bind_RawValue("g_iSourceExponentialFog", &sourceModel, sizeof(sourceModel))) ||
        FAILED(shader->Bind_RawValue("g_vFogInscatteringColor", &m_HeightFogSettings.vInscatteringColor, sizeof(float4_t))) ||
        FAILED(shader->Bind_RawValue("g_vFogLightDirection", &m_HeightFogSettings.vFogLightDirection, sizeof(float4_t))) ||
		FAILED(shader->Bind_RawValue("g_iHeightFogEnabled",
			&iFogEnabled, sizeof(iFogEnabled))) ||
		FAILED(shader->Bind_RawValue("g_vHeightFogColor",
			&m_HeightFogSettings.vColor, sizeof(float4_t))) ||
		FAILED(shader->Bind_RawValue("g_fHeightFogDensity",
			&m_HeightFogSettings.fDensity, sizeof(f32_t))) ||
		FAILED(shader->Bind_RawValue("g_fHeightFogFalloff",
			&m_HeightFogSettings.fHeightFalloff, sizeof(f32_t))) ||
		FAILED(shader->Bind_RawValue("g_fHeightFogTopHeight",
			&m_HeightFogSettings.fTopHeight, sizeof(f32_t))) ||
		FAILED(shader->Bind_RawValue("g_fHeightFogStartDistance",
			&m_HeightFogSettings.fStartDistance, sizeof(f32_t))) ||
		FAILED(shader->Bind_RawValue("g_fHeightFogMaximumOpacity",
			&m_HeightFogSettings.fMaximumOpacity, sizeof(f32_t))) ||
		FAILED(shader->Bind_RawValue("g_fHeightFogDriftSpeed",
			&m_HeightFogSettings.fDriftSpeed, sizeof(f32_t))) ||
		FAILED(shader->Bind_RawValue("g_fHeightFogDriftHeight",
			&m_HeightFogSettings.fDriftHeightAmplitude, sizeof(f32_t))) ||
		FAILED(shader->Bind_RawValue("g_fHeightFogDriftDensity",
			&m_HeightFogSettings.fDriftDensityAmplitude, sizeof(f32_t))) ||
		FAILED(shader->Bind_RawValue("g_fFogCoverage",
			&m_HeightFogSettings.fCoveragePercent, sizeof(f32_t))) ||
		FAILED(shader->Bind_RawValue("g_vFogWindDirection",
			&vFogWind, sizeof(vFogWind))) ||
		FAILED(shader->Bind_RawValue("g_fFogWindSpeed",
			&m_HeightFogSettings.fWindSpeed, sizeof(f32_t))) ||
		FAILED(shader->Bind_RawValue("g_fFogPatchScale",
			&m_HeightFogSettings.fPatchScale, sizeof(f32_t))) ||
		FAILED(shader->Bind_RawValue("g_fFogPatchSoftness",
			&m_HeightFogSettings.fPatchSoftness, sizeof(f32_t))) ||
		FAILED(shader->Bind_RawValue("g_fPresentationClock",
			&m_fPresentationClock, sizeof(m_fPresentationClock))))
	{
		return E_FAIL;
	}
    return S_OK;
}

HRESULT CRenderer::Apply_HeightFog(const HEIGHT_FOG_SETTINGS& Settings)
{
	if (!IsValidHeightFogSettings(Settings))
		return E_INVALIDARG;

	m_HeightFogSettings = Settings;
	return S_OK;
}

void CRenderer::Advance_PresentationClock(f32_t fTimeDelta)
{
	if (!std::isfinite(fTimeDelta) || fTimeDelta < 0.f)
		return;

	/* 위상을 감아 장시간 실행에서도 sine 입력의 float 정밀도 손실을 줄인다. */
	m_fDisplayDeltaSeconds = fTimeDelta;
	constexpr f32_t CLOCK_WRAP_SECONDS = 3600.f;
	m_fPresentationClock = fmodf(
		m_fPresentationClock + fTimeDelta, CLOCK_WRAP_SECONDS);
}

HRESULT CRenderer::Draw(const bool staticOcclusionAllowed, const DISPLAY_PREVIEW_SETTINGS* displayPreview,
    ITemporalFrameObserver* frameObserver)
{
    ++m_iWorldDrawId;
    m_bPickingDepthCaptured = false;
    // Priority sky and later forward water share this frame clock.
    CMaterial::Reset_SourceCharacterFrame(m_fPresentationClock);
	CPresentation_Manager& Presentation = CPresentation_Manager::Get();
	auto FailFrame = [this, &Presentation](
		const char* stage, const HRESULT hResult) -> HRESULT
	{
		WriteRendererFailure(stage, hResult);
        m_bPickingDepthCaptured = false;
        CMaterial::Reset_SourceCharacterFrame(m_fPresentationClock);
		m_bSceneColorSnapshotRequested = false;
        m_bSceneEnvironmentReplaced = false;
		Presentation.Clear_Frame();
		for (auto& RenderGroup : m_RenderObjects)
			RenderGroup.clear();
		return FAILED(hResult) ? hResult : E_FAIL;
	};
	CProfiler* const pProfiler = CGameInstance::Get().Get_Profiler();
	CProfilerScope drawScope(pProfiler, "Render.Draw");
	CProfilerGpuScope gpuDrawScope(pProfiler, "Render.Draw");
	HRESULT hResult = S_OK;
	{
		CProfilerScope scope(pProfiler, "Render.SubmitFrameProviders");
		hResult = Presentation.Submit_FrameProviders();
	}
	if (FAILED(hResult))
		return FailFrame("Submit_FrameProviders", hResult);
	const float2_t vViewportSize = CGameInstance::Get().Get_ViewportSize();
	if (vViewportSize.x <= 0.f || vViewportSize.y <= 0.f)
	{
		return FailFrame("Viewport", E_INVALIDARG);
	}
	hResult = Ready_ScenePostTargets(
		static_cast<uint32_t>(vViewportSize.x),
		static_cast<uint32_t>(vViewportSize.y));
	if (FAILED(hResult))
		return FailFrame("Ready_ScenePostTargets", hResult);
	{
		CProfilerScope scope(pProfiler, "Render.FinalCameraSubmission");
		CGameInstance::Get().Submit_FinalCameraObjects();
	}
	{
		CProfilerScope scope(pProfiler, "Render.Shadow");
		CProfilerGpuScope gpuScope(pProfiler, "Render.Shadow", true);
		hResult = Render_Shadow();
	}
	if (FAILED(hResult))
		return FailFrame("Render_Shadow", hResult);
	/* portrait는 world 전에 G-buffer를 차용한다. 이후 world Begin_MRT가 target을 비우며 portrait 실패는 queue만 버리고 world frame을 계속한다. */
	{
		CProfilerScope scope(pProfiler, "Render.Portraits");
		CProfilerGpuScope gpuScope(pProfiler, "Render.Portraits", true);
		if (FAILED(Render_Portraits()))
			m_PortraitRequests.clear();
	}
	{
		CProfilerScope scope(pProfiler, "Render.NonBlend");
		CProfilerGpuScope gpuScope(pProfiler, "Render.NonBlend", true);
		hResult = Render_NonBlend(staticOcclusionAllowed);
	}
	if (FAILED(hResult))
		return FailFrame("Render_NonBlend", hResult);
	// forward 이펙트·UI가 depth를 쓰기 전에 opaque depth만 보관한다.
	hResult = Capture_PickingDepth();
	if (FAILED(hResult))
		return FailFrame("Capture_PickingDepth", hResult);
	if (m_RenderQualitySettings.bSSAOEnabled)
	{
		CProfilerScope scope(pProfiler, "Render.SSAO");
		CProfilerGpuScope gpuScope(pProfiler, "Render.SSAO", true);
		hResult = Render_SSAO();
		if (FAILED(hResult))
			return FailFrame("Render_SSAO", hResult);
	}
	{
		CProfilerScope scope(pProfiler, "Render.Lights");
		CProfilerGpuScope gpuScope(pProfiler, "Render.Lights", true);
		hResult = Render_Lights();
	}
	if (FAILED(hResult))
		return FailFrame("Render_Lights", hResult);

	/* 조명·이펙트의 1 초과 HDR 값을 FP16에 유지하고 sky·배경도 같은 target에 합친 뒤 tone mapping한다. */
	hResult = CGameInstance::Get().Begin_MRT(TEXT("MRT_SceneHDR"));
	if (FAILED(hResult))
		return FailFrame("Begin_MRT_SceneHDR", hResult);
	HRESULT hSceneResult = S_OK;
	HRESULT hEndSceneResult = S_OK;
	{
		CRenderOutputContractScope SceneOutputScope(
			RENDER_OUTPUT_CONTRACT::
			SCENE_HDR_RT0_SCENE_COLOR_RT1_DISTORTION,
			m_pContext.Get());
		CProfilerScope scope(pProfiler, "Render.SceneHDR");
		CProfilerGpuScope gpuScope(pProfiler, "Render.SceneHDR");
		hSceneResult = Render_Priority();
		if (SUCCEEDED(hSceneResult))
			hSceneResult = Render_Combined();
        if (SUCCEEDED(hSceneResult) && (m_RenderQualitySettings.bSSGIEnabled || m_RenderQualitySettings.bSSREnabled))
            hSceneResult = Render_ScreenSpaceLighting();
		if (SUCCEEDED(hSceneResult))
			hSceneResult = Render_NonLight();
		if (SUCCEEDED(hSceneResult))
			hSceneResult = Render_SceneReplacements();
		if (SUCCEEDED(hSceneResult) && m_bSceneColorSnapshotRequested)
		{
			hSceneResult = Capture_SceneColorSnapshot();
		}
		if (SUCCEEDED(hSceneResult))
			hSceneResult = Render_Blend();

		// 명시적으로 선택한 cinematic UI는 scene 후처리에 참여하고 일반 HUD는 최종 합성 뒤 display 공간에 그린다.
		for (const auto& object : m_RenderObjects[ETOUI(RENDERGROUP::SCENE_UI)])
            if (object && SUCCEEDED(hSceneResult))
            {
                // 선택적 presentation UI의 실패가 world frame 전체를 버리지 않게 한다.
                const HRESULT uiResult = object->Render_Group(RENDERGROUP::SCENE_UI);
                if (FAILED(uiResult)) WriteRendererFailure("Render_SceneUI_Isolated", uiResult);
            }
		m_RenderObjects[ETOUI(RENDERGROUP::SCENE_UI)].clear();

		/* HDR MRT에 진입한 뒤에는 back buffer·DSV 쌍을 항상 복원한다. */
		hEndSceneResult = CGameInstance::Get().End_MRT();
	}
	if (FAILED(hSceneResult) || FAILED(hEndSceneResult))
		return FailFrame(
			FAILED(hSceneResult) ? "Render_Scene" : "End_MRT_SceneHDR",
			FAILED(hSceneResult) ? hSceneResult : hEndSceneResult);

	{
		CProfilerScope scope(pProfiler, "Render.ScreenPosts");
		CProfilerGpuScope gpuScope(pProfiler, "Render.ScreenPosts");
		hResult = Render_ScreenPosts();
	}
	if (FAILED(hResult))
		return FailFrame("Render_ScreenPosts", hResult);

	if (m_RenderQualitySettings.bBloomEnabled)
	{
		CProfilerScope scope(pProfiler, "Render.Bloom");
		CProfilerGpuScope gpuScope(pProfiler, "Render.Bloom");
		hResult = Render_Bloom();
		if (FAILED(hResult))
			return FailFrame("Render_Bloom", hResult);
	}

	/* The one and only place tone mapping and gamma are applied. */
	{
		CProfilerScope scope(pProfiler, "Render.Final");
		CProfilerGpuScope gpuScope(pProfiler, "Render.Final");
		hResult = Render_Final(false, displayPreview);
	}
	if (FAILED(hResult))
		return FailFrame("Render_Final", hResult);

	{
		CProfilerScope scope(pProfiler, "Render.DisplayOverlays");
		CProfilerGpuScope gpuScope(pProfiler, "Render.DisplayOverlays");
		hResult = Render_DisplayOverlays();
	}
	if (FAILED(hResult))
		return FailFrame("Render_DisplayOverlays", hResult);

    // 요청한 프레임에서만 현재 backbuffer와 같은 world draw의 G-buffer를 동기적으로 제공한다.
    if (frameObserver)
    {
        auto& game = CGameInstance::Get();
        ComPtr<ID3D11RenderTargetView> output;
        m_pContext->OMGetRenderTargets(1, output.GetAddressOf(), nullptr);
        ComPtr<ID3D11Resource> color, depth;
        if (output) output->GetResource(color.GetAddressOf());
        const auto depthView = game.Get_RT_SRV(TEXT("Target_Depth"));
        if (depthView) depthView->GetResource(depth.GetAddressOf());
        frameObserver->Observe({m_iWorldDrawId, game.Get_CurrentLevelID(),
            *game.Get_Transform(D3DTS::VIEW), *game.Get_Transform(D3DTS::PROJ),
            m_pContext.Get(), color.Get(), depth.Get(), m_fDisplayDeltaSeconds, depthView.Get()});
    }

	/* UI는 display 공간에서 저작하므로 HDR target 밖에서 그린다. */
	{
		CProfilerScope scope(pProfiler, "Render.UI");
		CProfilerGpuScope gpuScope(pProfiler, "Render.UI", true);
		hResult = Render_UI();
	}
	if (FAILED(hResult))
		return FailFrame("Render_UI", hResult);

	{
		CProfilerScope scope(pProfiler, "Render.Debug");
		CProfilerGpuScope gpuScope(pProfiler, "Render.Debug");
		hResult = Render_Debug();
	}
	if (FAILED(hResult))
		return FailFrame("Render_Debug", hResult);

	// PickPos의 deferred 표면 정보를 모두 사용한 뒤 다음 입력 프레임용 forward receiver 위치로 교체한다.
	{
		CProfilerScope scope(pProfiler, "Render.Picking");
		CProfilerGpuScope gpuScope(pProfiler, "Render.Picking");
		hResult = Render_Picking();
	}
	if (FAILED(hResult))
		return FailFrame("Render_Picking", hResult);

	m_bSceneColorSnapshotRequested = false;
    m_bSceneEnvironmentReplaced = false;
	Presentation.Clear_Frame();
	return S_OK;
}


HRESULT CRenderer::Add_DebugComponent(shared_ptr<CComponent> pDebugComponent)
{
	m_DebugComponent.push_back(pDebugComponent);
	return S_OK;
}


HRESULT CRenderer::Render_Priority()
{
    CProfiler* const profiler = CGameInstance::Get().Get_Profiler();
    CProfilerScope cpuScope(profiler, "Render.Priority");
    CProfilerGpuScope gpuScope(profiler, "Render.Priority");
	// callback이 queue에 추가할 수 있어 iterator·원소 참조를 유지하지 않고 index로 순회한다. 객체 수명은 queue가 유지한다.
	for (size_t renderIndex = 0; renderIndex < m_RenderObjects[ETOUI(RENDERGROUP::PRIORITY)].size(); ++renderIndex)
	{
		CGameObject* const pRenderObject = m_RenderObjects[ETOUI(RENDERGROUP::PRIORITY)][renderIndex].get();
		if (nullptr != pRenderObject)
			pRenderObject->Render_Group(RENDERGROUP::PRIORITY);
	}

	m_RenderObjects[ETOUI(RENDERGROUP::PRIORITY)].clear();

	return S_OK;
}

HRESULT CRenderer::Render_Shadow()
{
    auto& objects = m_RenderObjects[ETOUI(RENDERGROUP::SHADOW)];
    if (!m_pShadowDSV || !m_pShadowSRV || !m_pShadowDepthTexture || !m_iShadowMapSize)
    {
        m_bStaticShadowCacheValid = false;
        objects.clear();
        return E_FAIL;
    }

    auto& game = CGameInstance::Get();
    const auto* view = game.Get_ShadowLightTransform(D3DTS::VIEW);
    const auto* projection = game.Get_ShadowLightTransform(D3DTS::PROJ);
    const bool enabled = game.Is_ShadowLightEnabled();
    const bool sourceMaterials = m_MaterialRenderSettings.bUseSourceMaterials;
    const bool allowCache = m_RenderOptimization.StaticShadowCacheEnabled && enabled && view && projection &&
        m_pStaticShadowDepthTexture && !m_bSceneEnvironmentReplaced;
    m_CandidateStaticShadowCasters.clear();
    m_StaticShadowFlags.assign(objects.size(), 0u);
    if (allowCache)
    {
        CProfilerScope scope(game.Get_Profiler(), "Render.Shadow.CacheAdmission");
        for (size_t i = 0; i < objects.size(); ++i)
        {
            uint64_t revision = 0u;
            if (objects[i] && objects[i]->Try_GetStaticShadowRevision(revision) && revision)
            {
                m_StaticShadowFlags[i] = 1u;
                m_CandidateStaticShadowCasters.push_back({objects[i], objects[i].get(), revision});
            }
        }
    }
    const bool hasStatic = !m_CandidateStaticShadowCasters.empty();
    bool reuse = hasStatic && m_bStaticShadowCacheValid &&
        sourceMaterials == m_bStaticShadowSourceMaterials &&
        0 == std::memcmp(view, &m_StaticShadowView, sizeof(*view)) &&
        0 == std::memcmp(projection, &m_StaticShadowProjection, sizeof(*projection)) &&
        m_CandidateStaticShadowCasters.size() == m_StaticShadowCasters.size();
    for (size_t i = 0; reuse && i < m_StaticShadowCasters.size(); ++i)
    {
        const auto& previous = m_StaticShadowCasters[i];
        const auto& current = m_CandidateStaticShadowCasters[i];
        reuse = previous.Identity == current.Identity && previous.Revision == current.Revision &&
            !previous.Owner.owner_before(current.Owner) && !current.Owner.owner_before(previous.Owner);
    }
    if (enabled)
    {
        if (CProfiler* profiler = game.Get_Profiler())
        {
            profiler->Add_Counter(reuse ? EProfilerCounter::ShadowCacheHits : EProfilerCounter::ShadowCacheMisses);
            profiler->Add_Counter(EProfilerCounter::ShadowStaticCasters, m_CandidateStaticShadowCasters.size());
            profiler->Add_Counter(EProfilerCounter::ShadowDynamicCasters, objects.size() - m_CandidateStaticShadowCasters.size());
        }
    }
    if (!reuse) m_bStaticShadowCacheValid = false;
    if (!hasStatic) m_StaticShadowCasters.clear();

    D3D11_VIEWPORT originalViewports[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE]{};
    UINT viewportCount = _countof(originalViewports);
    m_pContext->RSGetViewports(&viewportCount, originalViewports);
    if (FAILED(game.Begin_DepthOnly(m_pShadowDSV)))
    {
        m_bStaticShadowCacheValid = false;
        objects.clear();
        return E_FAIL;
    }

    // target manager의 저장된 출력 쌍을 유지한다. CopyResource 동안 depth만 unbind해 새 pass 시작에 의한 clear를 피한다.
    const auto copyDepth = [&](ID3D11Texture2D* destination, ID3D11Texture2D* source)
    {
        CProfilerScope scope(game.Get_Profiler(), "Render.Shadow.CacheCopy");
        CProfilerGpuScope gpuScope(game.Get_Profiler(), "Render.Shadow.CacheCopy");
        m_pContext->OMSetRenderTargets(0u, nullptr, nullptr);
        m_pContext->CopyResource(destination, source);
        m_pContext->OMSetRenderTargets(0u, nullptr, m_pShadowDSV.Get());
    };
    const auto drawObjects = [&](bool staticPass) -> HRESULT
    {
        for (size_t i = 0; i < objects.size(); ++i)
        {
            const bool isStatic = i < m_StaticShadowFlags.size() && m_StaticShadowFlags[i] != 0u;
            if (isStatic != staticPass) continue;
            // Hold this object across a callback that may append to the queue.
            const auto object = objects[i];
            if (object && FAILED(object->Render_Shadow()))
            {
                WriteRendererFailure("Render_Shadow_Object", E_FAIL, typeid(*object).name());
                return E_FAIL;
            }
        }
        return S_OK;
    };

    HRESULT result = S_OK;
    if (enabled)
    {
        SetUp_ViewportDesc(m_iShadowMapSize, m_iShadowMapSize);
        if (reuse)
            copyDepth(m_pShadowDepthTexture.Get(), m_pStaticShadowDepthTexture.Get());
        else if (hasStatic)
        {
            CProfilerScope scope(game.Get_Profiler(), "Render.Shadow.StaticBuild");
            CProfilerGpuScope gpuScope(game.Get_Profiler(), "Render.Shadow.StaticBuild");
            result = drawObjects(true);
            if (SUCCEEDED(result))
            {
                copyDepth(m_pStaticShadowDepthTexture.Get(), m_pShadowDepthTexture.Get());
                m_StaticShadowCasters.swap(m_CandidateStaticShadowCasters);
                m_StaticShadowView = *view;
                m_StaticShadowProjection = *projection;
                m_bStaticShadowSourceMaterials = sourceMaterials;
                m_bStaticShadowCacheValid = true;
            }
        }
        if (SUCCEEDED(result))
        {
            CProfilerScope scope(game.Get_Profiler(), "Render.Shadow.Dynamic");
            CProfilerGpuScope gpuScope(game.Get_Profiler(), "Render.Shadow.Dynamic");
            result = drawObjects(false);
        }
    }
    objects.clear();
    const HRESULT endResult = game.End_DepthOnly();
    m_pContext->RSSetViewports(viewportCount, viewportCount ? originalViewports : nullptr);
    if (FAILED(result) || FAILED(endResult))
    {
        m_bStaticShadowCacheValid = false;
        return E_FAIL;
    }
    return S_OK;
}

HRESULT CRenderer::Apply_RenderOptimizationSettings(const RENDER_OPTIMIZATION_SETTINGS& settings)
{
    if (settings.FrustumEnabled == m_RenderOptimization.FrustumEnabled &&
        settings.MeshLodEnabled == m_RenderOptimization.MeshLodEnabled &&
        settings.MapInstancingEnabled == m_RenderOptimization.MapInstancingEnabled &&
        settings.IdenticalBatchEnabled == m_RenderOptimization.IdenticalBatchEnabled &&
        settings.LightingBankEnabled == m_RenderOptimization.LightingBankEnabled &&
        settings.StaticShadowCacheEnabled == m_RenderOptimization.StaticShadowCacheEnabled &&
        settings.NpcPoseReuseEnabled == m_RenderOptimization.NpcPoseReuseEnabled &&
        settings.ParticleRootCacheEnabled == m_RenderOptimization.ParticleRootCacheEnabled &&
        settings.ParticleWorkersEnabled == m_RenderOptimization.ParticleWorkersEnabled) return S_OK;
    // 호출자의 revision만으로 변경을 확정하지 않는다. 동일한 반복 적용은 준비된 cache를 유지한다.
    const uint64_t revision = m_RenderOptimization.Revision + 1u;
    m_RenderOptimization = settings;
    m_RenderOptimization.Revision = revision ? revision : 1u;
    m_OcclusionCacheValid = false;
    m_bStaticShadowCacheValid = false;
    return S_OK;
}

HRESULT CRenderer::Apply_MapVisibilitySettings(const MAP_VISIBILITY_SETTINGS& settings)
{
    if (!std::isfinite(settings.DistanceScale) || settings.DistanceScale < .25f || settings.DistanceScale > 4.f ||
        !std::isfinite(settings.DistanceMaxPixels) || settings.DistanceMaxPixels < 4.f || settings.DistanceMaxPixels > 128.f)
        return E_INVALIDARG;
    if (settings.GpuVisibilityEnabled == m_MapVisibility.GpuVisibilityEnabled &&
        settings.GpuHiZEnabled == m_MapVisibility.GpuHiZEnabled &&
        settings.OcclusionEnabled == m_MapVisibility.OcclusionEnabled &&
        settings.DistanceEnabled == m_MapVisibility.DistanceEnabled &&
        settings.ParallelPreparationEnabled == m_MapVisibility.ParallelPreparationEnabled && settings.DistanceScale == m_MapVisibility.DistanceScale &&
        settings.DistanceMaxPixels == m_MapVisibility.DistanceMaxPixels) return S_OK;
    const uint64_t revision = m_MapVisibility.Revision + 1u;
    m_MapVisibility = settings;
    m_MapVisibility.Revision = revision ? revision : 1u;
    return S_OK;
}

void CRenderer::Cull_StaticOcclusion()
{
    auto& game = CGameInstance::Get();
    auto& objects = m_RenderObjects[ETOUI(RENDERGROUP::NONBLEND)];
    if (!m_MapVisibility.OcclusionEnabled || m_bSceneEnvironmentReplaced || objects.empty()) return;
    const auto* view = game.Get_Transform(D3DTS::VIEW);
    const auto* projection = game.Get_Transform(D3DTS::PROJ);
    const auto viewport = game.Get_ViewportSize();
    if (!view || !projection || viewport.x <= 0.f || viewport.y <= 0.f) return;
    CProfiler* profiler = game.Get_Profiler();
    CProfilerScope scope(profiler, "Render.MapOcclusion");
    try
    {
        m_OcclusionCandidates.clear(); m_OccluderOrder.clear();
        m_OcclusionHidden.assign(objects.size(), 0u);
        m_OcclusionVisibleQueue.clear();
        for (size_t i = 0; i < objects.size(); ++i)
        {
            if (!objects[i]) continue;
            CGameObject::STATIC_OCCLUSION_DESC desc{};
            if (!objects[i]->Try_GetStaticOcclusionDesc(desc) || !desc.Draws || !desc.Indices || !desc.Revision) continue;
            const vector_t minimum = XMLoadFloat3(&desc.BoundsMin), maximum = XMLoadFloat3(&desc.BoundsMax);
            if (XMVector3IsNaN(minimum) || XMVector3IsInfinite(minimum) || XMVector3IsNaN(maximum) ||
                XMVector3IsInfinite(maximum) || !XMVector3LessOrEqual(minimum, maximum)) continue;
            float3_t center{};
            XMStoreFloat3(&center, XMVector3TransformCoord((minimum + maximum) * .5f, XMLoadFloat4x4(view)));
            const float radius = XMVectorGetX(XMVector3Length(maximum - minimum)) * .5f;
            const float depth = (std::max)(.1f, center.z - radius);
            const float area = radius * radius * projection->_11 * projection->_22 / (depth * depth);
            const size_t slot = m_OcclusionCandidates.size();
            m_OcclusionCandidates.push_back({i, desc, area / std::sqrt(float((std::max)(1u, desc.OccluderTriangles)))});
            // 화면 점유가 너무 작으면 rasterization을 생략한다. near-plane을 크게 가로지르는 경계는 kernel에서 clip·거부한다.
            if (desc.OccluderTriangles && std::isfinite(area) && area >= .002f) m_OccluderOrder.push_back(slot);
        }
        if (profiler) profiler->Add_Counter(EProfilerCounter::MapOcclusionCandidates, m_OcclusionCandidates.size());
        if (m_OcclusionCandidates.size() < 8u || m_OccluderOrder.empty()) return;
        bool reuse = m_OcclusionCacheValid && m_OcclusionCache.size() == m_OcclusionCandidates.size() &&
            m_OcclusionSettingsRevision == m_MapVisibility.Revision &&
            !std::memcmp(view, &m_OcclusionView, sizeof(*view)) && !std::memcmp(projection, &m_OcclusionProjection, sizeof(*projection)) &&
            viewport.x == m_OcclusionViewport.x && viewport.y == m_OcclusionViewport.y;
        for (size_t i = 0; reuse && i < m_OcclusionCandidates.size(); ++i)
        {
            const auto& candidate = m_OcclusionCandidates[i];
            const auto& previous = m_OcclusionCache[i];
            const auto& owner = objects[candidate.Index];
            reuse = !previous.Owner.owner_before(owner) && !owner.owner_before(previous.Owner) &&
                !std::memcmp(&candidate.Desc, &previous.Desc, sizeof(candidate.Desc));
        }
        if (reuse)
        {
            if (profiler) profiler->Add_Counter(EProfilerCounter::MapOcclusionCacheHits);
            for (size_t i = 0; i < m_OcclusionCandidates.size(); ++i)
                if (m_OcclusionCache[i].Hidden) m_OcclusionHidden[m_OcclusionCandidates[i].Index] = 1u;
        }
        else
        {
            m_OcclusionCacheValid = false;
            if (!m_OcclusionCuller) m_OcclusionCuller = std::make_unique<COcclusionCuller>();
            if (!m_OcclusionCuller->Begin(*view, *projection, uint32_t(viewport.x), uint32_t(viewport.y))) return;
            std::stable_sort(m_OccluderOrder.begin(), m_OccluderOrder.end(), [&](size_t a, size_t b) {
                return m_OcclusionCandidates[a].Score > m_OcclusionCandidates[b].Score;
            });
            constexpr uint32_t triangleBudget = 100000u, maximumOccluders = 64u;
            const auto started = std::chrono::steady_clock::now();
            uint32_t occluders = 0u;
            {
                CProfilerScope rasterScope(profiler, "Render.MapOcclusion.Rasterize");
                for (const size_t slot : m_OccluderOrder)
                {
                    if (occluders >= maximumOccluders || m_OcclusionCuller->GetInputTriangles() >= triangleBudget) break;
                    // 일부 depth만 채운 경우 가림 제거 기회만 줄어든다. 이전 카메라의 hidden 집합은 재사용하지 않는다.
                    if (std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count() > 1.5) break;
                    const auto& candidate = m_OcclusionCandidates[slot];
                    const auto count = objects[candidate.Index]->Rasterize_StaticOccluder(*m_OcclusionCuller,
                        (std::min)(16384u, triangleBudget - m_OcclusionCuller->GetInputTriangles()));
                    if (count) { ++occluders; m_OcclusionHidden[candidate.Index] = 2u; }
                }
            }
            if (profiler)
            {
                profiler->Add_Counter(EProfilerCounter::MapOcclusionOccluders, occluders);
                profiler->Add_Counter(EProfilerCounter::MapOcclusionRasterizedTriangles, m_OcclusionCuller->GetRasterizedTriangles());
            }
            // 같은 카메라에서 depth가 없어 모두 visible이었던 결과도 cache한다.
        }
        uint64_t rejected = 0u, draws = 0u, indices = 0u, tested = 0u;
        {
            CProfilerScope queryScope(profiler, "Render.MapOcclusion.Test");
            for (const auto& candidate : m_OcclusionCandidates)
            {
                if (m_OcclusionHidden[candidate.Index] == 2u) continue;
                if (!reuse) ++tested;
                if (reuse ? m_OcclusionHidden[candidate.Index] != 1u :
                    !m_OcclusionCuller->TestBounds(candidate.Desc.BoundsMin, candidate.Desc.BoundsMax)) continue;
                m_OcclusionHidden[candidate.Index] = 1u;
                ++rejected; draws += candidate.Desc.Draws; indices += candidate.Desc.Indices;
            }
        }
        if (profiler)
        {
            profiler->Add_Counter(EProfilerCounter::MapOcclusionTested, tested);
        }
        if (!reuse)
        {
            m_OcclusionCache.clear(); m_OcclusionCache.reserve(m_OcclusionCandidates.size());
            for (const auto& candidate : m_OcclusionCandidates)
                m_OcclusionCache.push_back({objects[candidate.Index], candidate.Desc, m_OcclusionHidden[candidate.Index] == 1u});
            m_OcclusionView = *view; m_OcclusionProjection = *projection; m_OcclusionViewport = viewport;
            m_OcclusionSettingsRevision = m_MapVisibility.Revision;
            m_OcclusionCacheValid = true;
        }
        if (!rejected) return;
        // 모든 검사를 끝낸 뒤 안정된 queue를 commit한다. 원래 그림자·forward queue와 소유 참조, 인접 instance batch는 유지한다.
        m_OcclusionVisibleQueue.reserve(objects.size() - size_t(rejected));
        for (size_t i = 0; i < objects.size(); ++i)
            if (m_OcclusionHidden[i] != 1u) m_OcclusionVisibleQueue.push_back(objects[i]);
        objects.swap(m_OcclusionVisibleQueue);
        m_OcclusionVisibleQueue.clear();
        if (profiler)
        {
            profiler->Add_Counter(EProfilerCounter::MapOcclusionRejectedBatches, rejected);
            profiler->Add_Counter(EProfilerCounter::MapOcclusionSourceDraws, draws);
            profiler->Add_Counter(EProfilerCounter::MapOcclusionRejectedIndices, indices);
        }
    }
    catch (...) { m_OcclusionVisibleQueue.clear(); } // Keep the original queue on preparation failure.
}

void CRenderer::Register_GpuSceneVisibility(const shared_ptr<CGpuSceneVisibility>& scene)
{
    if (!scene) return;
    for (auto it = m_GpuScenes.begin(); it != m_GpuScenes.end();)
    {
        auto existing = it->lock();
        if (!existing) it = m_GpuScenes.erase(it);
        else { if (existing == scene) return; ++it; }
    }
    m_GpuScenes.emplace_back(scene);
}

void CRenderer::Unregister_GpuSceneVisibility(const CGpuSceneVisibility* scene)
{
    std::erase_if(m_GpuScenes, [scene](const auto& weak)
    { const auto locked = weak.lock(); return !locked || locked.get() == scene; });
}

bool CRenderer::Prepare_GpuSceneVisibility(bool staticOcclusionAllowed)
{
    if (m_GpuScenes.empty()) return false;
    auto& game = CGameInstance::Get();
    CProfiler* profiler = game.Get_Profiler();
    CProfilerScope scope(profiler, "Render.GpuScene.Prepare");
    std::vector<shared_ptr<CGpuSceneVisibility>> scenes;
    for (auto it = m_GpuScenes.begin(); it != m_GpuScenes.end();)
    {
        if (auto scene = it->lock()) { scene->Invalidate_Frame(); scenes.push_back(std::move(scene)); ++it; }
        else it = m_GpuScenes.erase(it);
    }
    if (!m_MapVisibility.GpuVisibilityEnabled) return false;
    const auto* view = game.Get_Transform(D3DTS::VIEW);
    const auto* projection = game.Get_Transform(D3DTS::PROJ);
    const auto* camera = game.Get_CamPosition();
    const auto viewport = game.Get_ViewportSize();
    if (!view || !projection || !camera || viewport.x <= 0 || viewport.y <= 0) return false;
    CGpuSceneVisibility::FRAME frame;
    frame.View = *view; frame.Projection = *projection;
    frame.Camera = {camera->x,camera->y,camera->z};
    frame.Width = static_cast<uint32_t>(viewport.x); frame.Height = static_cast<uint32_t>(viewport.y);
    if (++m_GpuVisibilityFrame == 0u) ++m_GpuVisibilityFrame;
    frame.FrameId = m_GpuVisibilityFrame;
    frame.DistanceEnabled = m_MapVisibility.DistanceEnabled;
    frame.DistanceScale = m_MapVisibility.DistanceScale;
    frame.MeshLodEnabled = m_RenderOptimization.MeshLodEnabled;
    frame.FrustumEnabled = m_RenderOptimization.FrustumEnabled;
    frame.HiZEnabled = staticOcclusionAllowed && m_MapVisibility.OcclusionEnabled && m_MapVisibility.GpuHiZEnabled;
    std::erase_if(scenes,[&frame](const auto& scene) { return scene->Prepare_Frame(frame) != S_OK; });
    if (scenes.empty()) return false;

    ID3D11ShaderResourceView* depth = nullptr;
    uint32_t mipCount = 0u;
    uint64_t ownerCount = 0u, binCount = 0u;
    for (const auto& scene : scenes)
    { ownerCount += scene->Get_Statistics().ActiveOwners; binCount += scene->Get_Statistics().Bins; }
    // 상주 맵 전체 크기는 기본 카메라에서도 같으므로 HiZ 이득 판단에 쓰지 않는다.
    // mesh별 active lane 중 같은 instance는 한 번만 세고 기존 가림자 draw/triangle 예산을 함께 제한한다.
    if (frame.HiZEnabled && ownerCount >= 128u && binCount >= 8u)
    {
        CProfilerScope depthScope(profiler,"Render.GpuScene.StaticDepthHiZ");
        CProfilerGpuScope depthGpuScope(profiler,"Render.GpuScene.StaticDepthHiZ",true);
        if (!m_GpuHiZ && !m_GpuHiZUnavailable)
        {
            auto candidate = std::make_unique<CGpuVisibilityHiZ>(m_pDevice.Get(),m_pContext.Get());
            if (SUCCEEDED(candidate->Initialize())) m_GpuHiZ = std::move(candidate);
            else m_GpuHiZUnavailable = true;
        }
        struct Candidate { shared_ptr<CGameObject> Object; CGameObject::STATIC_OCCLUSION_DESC Desc; float Score; };
        std::vector<Candidate> candidates;
        if (m_GpuHiZ)
        {
            for (const auto& object : m_RenderObjects[ETOUI(RENDERGROUP::NONBLEND)])
            {
                CGameObject::STATIC_OCCLUSION_DESC desc{};
                if (!object || !object->Try_GetVisibilityDepthDesc(desc) || !desc.OccluderTriangles || !desc.Draws || desc.Draws > 32u) continue;
                const float3_t center{(desc.BoundsMin.x+desc.BoundsMax.x)*.5f,(desc.BoundsMin.y+desc.BoundsMax.y)*.5f,(desc.BoundsMin.z+desc.BoundsMax.z)*.5f};
                const float dx = desc.BoundsMax.x-desc.BoundsMin.x, dy = desc.BoundsMax.y-desc.BoundsMin.y, dz = desc.BoundsMax.z-desc.BoundsMin.z;
                const float ex = center.x-camera->x, ey = center.y-camera->y, ez = center.z-camera->z;
                const float score = (dx*dx+dy*dy+dz*dz)/std::max(1.f,ex*ex+ey*ey+ez*ez)/std::sqrt(static_cast<float>(desc.OccluderTriangles));
                if (std::isfinite(score) && score > 0.f) candidates.push_back({object,desc,score});
            }
            std::stable_sort(candidates.begin(),candidates.end(),[](const auto& a,const auto& b) { return a.Score > b.Score; });
            if (!candidates.empty() && SUCCEEDED(m_GpuHiZ->Begin_Depth(frame.Width,frame.Height)))
            {
                uint32_t triangles = 0u, draws = 0u;
                bool valid = true;
                const auto begin = std::chrono::steady_clock::now();
                for (const auto& candidate : candidates)
                {
                    if (draws+candidate.Desc.Draws > 32u || triangles >= 80000u) continue;
                    uint32_t drawn = 0u;
                    const HRESULT hr = candidate.Object->Render_VisibilityDepth(80000u-triangles,drawn);
                    if (FAILED(hr) || drawn > 80000u-triangles) { valid = false; break; }
                    if (hr == S_OK && drawn) { triangles += drawn; draws += candidate.Desc.Draws; }
                    if (std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count() >= 2.) break;
                }
                if (m_GpuHiZ->End_Depth(valid && triangles != 0u) == S_OK)
                { depth = m_GpuHiZ->Get_SRV(); mipCount = m_GpuHiZ->Get_MipCount(); }
            }
        }
    }
    bool dispatched = false;
    {
        CProfilerScope dispatchScope(profiler,"Render.GpuScene.Dispatch");
        CProfilerGpuScope dispatchGpuScope(profiler,"Render.GpuScene.Dispatch");
        for (const auto& scene : scenes)
        {
            if (scene->Dispatch(frame,depth,mipCount) == S_OK) dispatched = true;
            else scene->Invalidate_Frame();
        }
    }
    return dispatched;
}

HRESULT CRenderer::Render_NonBlend(const bool staticOcclusionAllowed)
{
    // GPU는 호환 cohort만 소유한다. 준비 성공으로 잔여 CPU 배치의 기존 가림까지
    // 건너뛰지 않는다. GPU-ready callback은 객체의 descriptor가 명시적으로 거절한다.
    Prepare_GpuSceneVisibility(staticOcclusionAllowed);
    if (staticOcclusionAllowed) Cull_StaticOcclusion();
    CMaterial::Reset_SourceCharacterFrame(m_fPresentationClock);
	/* Diffuse + Normal */
	if (FAILED(CGameInstance::Get().Begin_MRT(TEXT("MRT_GameObject"))))
		return E_FAIL;

	auto& NonBlendObjects =
		m_RenderObjects[ETOUI(RENDERGROUP::NONBLEND)];
	auto& DeferredOverlayObjects =
		m_RenderObjects[ETOUI(RENDERGROUP::DEFERRED_OVERLAY)];
	for (size_t renderIndex = 0; renderIndex < NonBlendObjects.size();)
	{
		CGameObject* const pRenderObject = NonBlendObjects[renderIndex].get();
		if (nullptr == pRenderObject) { ++renderIndex; continue; }
		const auto remaining = std::span<const std::shared_ptr<CGameObject>>(
			NonBlendObjects.data() + renderIndex, NonBlendObjects.size() - renderIndex);
		size_t consumed = 0u;
		const HRESULT result = pRenderObject->Render_AdjacentNonBlend(remaining, consumed);
		if (FAILED(result) || consumed == 0u || consumed > remaining.size())
		{
			NonBlendObjects.clear();
			DeferredOverlayObjects.clear();
			(void)CGameInstance::Get().End_MRT();
			return FAILED(result) ? result : E_UNEXPECTED;
		}
		renderIndex += consumed;
	}

	/* 모든 opaque 객체 뒤에 Target_Emissive를 포함한 game-object MRT가 바인딩된 상태로 deferred overlay를 그린다. */
	for (size_t renderIndex = 0; renderIndex < DeferredOverlayObjects.size(); ++renderIndex)
	{
		CGameObject* const pRenderObject = DeferredOverlayObjects[renderIndex].get();
		if (nullptr != pRenderObject)
			pRenderObject->Render_DeferredOverlay();
	}

	NonBlendObjects.clear();
	DeferredOverlayObjects.clear();

	if (FAILED(CGameInstance::Get().End_MRT()))
		return E_FAIL;

	return S_OK;
}

HRESULT CRenderer::Render_SSAO()
{
	if (nullptr == m_pSSAODSV || 0u == m_iSSAOWidth || 0u == m_iSSAOHeight)
		return E_FAIL;

	D3D11_VIEWPORT OriginalViewports[
		D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE]{};
	UINT iViewportCount = _countof(OriginalViewports);
	m_pContext->RSGetViewports(&iViewportCount, OriginalViewports);
	SetUp_ViewportDesc(m_iSSAOWidth, m_iSSAOHeight);

	HRESULT hResult = Render_SSAOPass(
		TEXT("MRT_SSAORaw"), DEFERRED::SSAO_RAW);
	if (SUCCEEDED(hResult))
	{
		hResult = Render_SSAOPass(
			TEXT("MRT_SSAOBlur"), DEFERRED::SSAO_BLUR);
	}

	if (0u < iViewportCount)
		m_pContext->RSSetViewports(iViewportCount, OriginalViewports);
	else
		m_pContext->RSSetViewports(0u, nullptr);

	return hResult;
}

HRESULT CRenderer::Render_SSAOPass(
	const wstring_t& strMRTTag, const DEFERRED ePass)
{
	if (DEFERRED::SSAO_RAW != ePass && DEFERRED::SSAO_BLUR != ePass)
		return E_INVALIDARG;
	if (FAILED(CGameInstance::Get().Begin_MRT(strMRTTag, m_pSSAODSV)))
		return E_FAIL;

	HRESULT hResult = S_OK;
	HRESULT hBindAO = S_OK;
    const uint32_t horizonAOEnabled = m_RenderQualitySettings.bHorizonAOEnabled ? 1u : 0u;
	if (DEFERRED::SSAO_BLUR == ePass)
	{
		hBindAO = CGameInstance::Get().Bind_RT_SRV(
			TEXT("Target_SSAORaw"), m_pShader, "g_SSAOTexture");
	}

	if (FAILED(hBindAO) ||
		FAILED(CGameInstance::Get().Bind_RT_SRV(
			TEXT("Target_Depth"), m_pShader, "g_DepthTexture")) ||
		FAILED(CGameInstance::Get().Bind_RT_SRV(
			TEXT("Target_Normal"), m_pShader, "g_NormalTexture")) ||
        FAILED(CGameInstance::Get().Bind_RT_SRV(
            TEXT("Target_CharacterGeometry"), m_pShader, "g_CharacterGeometryTexture")) ||
		FAILED(m_pShader->Bind_RawValue(
			"g_vSSAOTexelSize", &m_vSSAOTexelSize,
			sizeof(m_vSSAOTexelSize))) ||
		FAILED(m_pShader->Bind_RawValue(
            "g_iSSAOSampleCount", &m_RenderQualitySettings.iSSAOSampleCount,
            sizeof(m_RenderQualitySettings.iSSAOSampleCount))) ||
        FAILED(m_pShader->Bind_RawValue(
            "g_iHorizonAOEnabled", &horizonAOEnabled, sizeof(horizonAOEnabled))) ||
        FAILED(m_pShader->Bind_RawValue(
			"g_fSSAORadius", &m_RenderQualitySettings.fSSAORadius,
			sizeof(m_RenderQualitySettings.fSSAORadius))) ||
		FAILED(m_pShader->Bind_RawValue(
			"g_fSSAOBias", &m_RenderQualitySettings.fSSAOBias,
			sizeof(m_RenderQualitySettings.fSSAOBias))) ||
		FAILED(m_pShader->Bind_RawValue(
			"g_fSSAOIntensity", &m_RenderQualitySettings.fSSAOIntensity,
			sizeof(m_RenderQualitySettings.fSSAOIntensity))) ||
		FAILED(m_pShader->Bind_RawValue(
			"g_fSSAOPower", &m_RenderQualitySettings.fSSAOPower,
			sizeof(m_RenderQualitySettings.fSSAOPower))) ||
		FAILED(m_pShader->Bind_RawValue(
			"g_fSSAODistanceFade", &m_RenderQualitySettings.fSSAODistanceFade,
			sizeof(m_RenderQualitySettings.fSSAODistanceFade))) ||
		FAILED(m_pShader->Bind_Matrix(
			"g_CameraViewMatrix",
			CGameInstance::Get().Get_Transform(D3DTS::VIEW))) ||
		FAILED(m_pShader->Bind_Matrix(
			"g_CameraProjMatrix",
			CGameInstance::Get().Get_Transform(D3DTS::PROJ))) ||
		FAILED(m_pShader->Bind_Matrix(
			"g_ProjMatrixInverse",
			CGameInstance::Get().Get_InverseTransform(D3DTS::PROJ))) ||
		FAILED(m_pShader->Bind_Matrix("g_WorldMatrix", &m_WorldMatrix)) ||
		FAILED(m_pShader->Bind_Matrix("g_ViewMatrix", &m_ViewMatrix)) ||
		FAILED(m_pShader->Bind_Matrix("g_ProjMatrix", &m_ProjMatrix)) ||
		FAILED(m_pShader->Begin(ETOUI(ePass))) ||
		FAILED(m_pVIBuffer->Bind_Resources()) ||
		FAILED(m_pVIBuffer->Render()))
	{
		hResult = E_FAIL;
	}

	/* Balance Begin_MRT even when a shader bind or draw fails. */
	if (FAILED(CGameInstance::Get().End_MRT()))
		hResult = E_FAIL;

	return hResult;
}

/* world 전에 같은 target을 portrait 카메라로 렌더한다. 조명·SourceCharacter pass·tone mapping은 world의 기존 함수를 재사용한다. */
HRESULT CRenderer::Render_Portraits()
{
	if (m_PortraitRequests.empty())
		return S_OK;

	const float4x4_t PreviousView = *CGameInstance::Get().Get_Transform(D3DTS::VIEW);
	const float4x4_t PreviousProjection = *CGameInstance::Get().Get_Transform(D3DTS::PROJ);
	if (!m_pPortraitBlendState)
	{
		D3D11_BLEND_DESC Blend{};
		auto& Target = Blend.RenderTarget[0];
		Target.BlendEnable = TRUE;
		Target.SrcBlend = D3D11_BLEND_SRC_ALPHA;
		Target.DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
		Target.BlendOp = D3D11_BLEND_OP_ADD;
		Target.SrcBlendAlpha = D3D11_BLEND_ONE;
		Target.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
		Target.BlendOpAlpha = D3D11_BLEND_OP_ADD;
		Target.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
		if (FAILED(m_pDevice->CreateBlendState(&Blend, &m_pPortraitBlendState))) return E_FAIL;
	}
	uint32_t iPreviousViewportCount = D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
	D3D11_VIEWPORT PreviousViewports[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE]{};
	m_pContext->RSGetViewports(&iPreviousViewportCount, PreviousViewports);
	/* portrait resolve가 남긴 target을 복원해야 이후 world Begin_MRT가 portrait texture를 back buffer로 저장하지 않는다. */
	ID3D11RenderTargetView* PreviousRTVs[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT]{};
	ComPtr<ID3D11DepthStencilView> pPreviousDSV;
	m_pContext->OMGetRenderTargets(_countof(PreviousRTVs), PreviousRTVs, &pPreviousDSV);
	/* portrait가 G-buffer를 덮어쓰므로 이전 world SSAO를 사용할 수 없다. portrait 렌더 동안 SSAO 사용을 끈다. */
	const bool_t bPreviousSSAO = m_RenderQualitySettings.bSSAOEnabled;
	m_RenderQualitySettings.bSSAOEnabled = false;

	HRESULT hLastFailure = S_OK;
	for (const PORTRAIT_REQUEST& Request : m_PortraitRequests)
	{
		// 각 요청은 전체 크기 target을 차용한다. 이전 resolve가 바꾼 작은 viewport·depth 바인딩을 다시 설정한다.
		m_pContext->OMSetRenderTargets(_countof(PreviousRTVs), PreviousRTVs, pPreviousDSV.Get());
		SetUp_ViewportDesc(m_iScenePostWidth, m_iScenePostHeight);
		CGameInstance::Get().Set_Transform(D3DTS::VIEW, XMLoadFloat4x4(&Request.ViewMatrix));
		CGameInstance::Get().Set_Transform(D3DTS::PROJ, XMLoadFloat4x4(&Request.ProjMatrix));
		/* portrait 카메라의 역행렬·위치를 다시 계산해 world 카메라 기준으로 조명·합성되는 것을 막는다. */
		CGameInstance::Get().Refresh_CameraState();

		/* 공유 depth를 Begin_MRT에 전달해 비우고 이전 portrait의 depth가 다음 대상을 가리지 않게 한다. */
		if (FAILED(CGameInstance::Get().Begin_MRT(TEXT("MRT_GameObject"), pPreviousDSV)))
		{
			hLastFailure = E_FAIL;
			continue;
		}
		const HRESULT hSubject = Request.DrawSubject();
		const HRESULT hEndGeometry = CGameInstance::Get().End_MRT();
		if (FAILED(hSubject) || FAILED(hEndGeometry))
		{
			hLastFailure = FAILED(hSubject) ? hSubject : hEndGeometry;
			continue;
		}

		/* world와 같은 Render_Lights를 호출해 SourceCharacter mask·재질별 조명까지 처리하고 이번 대상의 재질 목록을 소비한다. */
		const HRESULT hLights = Render_Lights();
		if (FAILED(hLights))
		{
			hLastFailure = hLights;
			continue;
		}

		/* Shade·Specular 조명 항을 G-buffer와 결합해 tone mapping 전의 FP16 SceneHDR을 만든다. */
		if (FAILED(CGameInstance::Get().Begin_MRT(TEXT("MRT_SceneHDR"))))
		{
			hLastFailure = E_FAIL;
			continue;
		}
		HRESULT hCombined = Render_Combined(true);
		// 대상 depth를 유지한 채 world와 같은 opaque-forward·반투명 program을 쓴다. SceneHDR alpha에는 UI coverage를 누적한다.
		if (SUCCEEDED(hCombined) && Request.DrawForward)
			hCombined = Request.DrawForward(RENDERGROUP::NONLIGHT, nullptr);
		if (SUCCEEDED(hCombined) && Request.DrawForward)
			hCombined = Request.DrawForward(RENDERGROUP::BLEND, m_pPortraitBlendState.Get());
		const HRESULT hEndScene = CGameInstance::Get().End_MRT();
		if (FAILED(hCombined) || FAILED(hEndScene))
		{
			hLastFailure = FAILED(hCombined) ? hCombined : hEndScene;
			continue;
		}

		/* 목적 target·작은 viewport로 전체 대상을 축소 resolve한다. world tone curve를 재사용하고 대상 밖 pixel은 버려 UI 배경을 보인다. */
		ID3D11RenderTargetView* pPortraitTarget = Request.pDestination.Get();
		m_pContext->OMSetRenderTargets(1u, &pPortraitTarget, nullptr);
		D3D11_VIEWPORT DestinationViewport{};
		DestinationViewport.TopLeftX = 0.f;
		DestinationViewport.TopLeftY = 0.f;
		DestinationViewport.Width = static_cast<f32_t>(Request.iWidth);
		DestinationViewport.Height = static_cast<f32_t>(Request.iHeight);
		DestinationViewport.MinDepth = 0.f;
		DestinationViewport.MaxDepth = 1.f;
		m_pContext->RSSetViewports(1u, &DestinationViewport);
		const HRESULT hResolve = Render_Final(true);
		if (FAILED(hResolve))
			hLastFailure = hResolve;
	}

	m_RenderQualitySettings.bSSAOEnabled = bPreviousSSAO;
	m_PortraitRequests.clear();
	CGameInstance::Get().Set_Transform(D3DTS::VIEW, XMLoadFloat4x4(&PreviousView));
	CGameInstance::Get().Set_Transform(D3DTS::PROJ, XMLoadFloat4x4(&PreviousProjection));
	CGameInstance::Get().Refresh_CameraState();
	m_pContext->OMSetRenderTargets(_countof(PreviousRTVs), PreviousRTVs, pPreviousDSV.Get());
	for (auto* pTarget : PreviousRTVs) if (pTarget) pTarget->Release();
	m_pContext->RSSetViewports(iPreviousViewportCount,
		iPreviousViewportCount ? PreviousViewports : nullptr);
	/* world 시작 전에 공유 depth를 비운다. depth를 전달하지 않은 Begin_MRT는 이전 portrait의 depth를 지우지 않는다. */
	if (pPreviousDSV)
		m_pContext->ClearDepthStencilView(pPreviousDSV.Get(),
			D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.f, 0);

	return hLastFailure;
}

// G-buffer의 표면 입력과 scene/transient 광원을 연결해 Shade·Specular에 누적한다. marker별 PBR·native character 계산은 Deferred shader가 선택한다.
HRESULT CRenderer::Render_Lights()
{
	/* Shade */
	if (FAILED(CGameInstance::Get().Begin_MRT(TEXT("MRT_LightAcc"))))
		return E_FAIL;

	HRESULT hResult = S_OK;
    const uint32_t noSourceCharacter = 0u;
    const auto& pbrComparison = m_MaterialRenderSettings.MapPBR;
    const float4_t pbrContributions = pbrComparison.Is_Active(CGameInstance::Get().Get_CurrentLevelID()) ?
        pbrComparison.vContributionScale : float4_t(1.f, 1.f, 1.f, 1.f);
    const HRESULT hBindPBR = m_pShader->Bind_RawValue("g_MapPBRContributionScale", &pbrContributions,
        sizeof(pbrContributions));
	const bool_t bShadowEnabled =
		CGameInstance::Get().Is_ShadowLightEnabled();
	const uint32_t iSSAOEnabled =
		m_RenderQualitySettings.bSSAOEnabled ? 1u : 0u;
	HRESULT hBindAO = S_OK;
	if (0u != iSSAOEnabled)
	{
		hBindAO = CGameInstance::Get().Bind_RT_SRV(
			TEXT("Target_SSAOBlur"), m_pShader, "g_SSAOTexture");
	}
    if (FAILED(hBindPBR) || FAILED(m_pShader->Bind_RawValue("g_SourceCharacterProgram", &noSourceCharacter, sizeof(noSourceCharacter))) ||
        FAILED(m_pShader->Bind_RawValue("g_SourceCharacterRow", &noSourceCharacter, sizeof(noSourceCharacter))) ||
        FAILED(m_pShader->Bind_Matrix("g_SourceCharacterViewMatrix", CGameInstance::Get().Get_Transform(D3DTS::VIEW))) ||
        FAILED(m_pShader->Bind_Matrix("g_SourceCharacterProjMatrix", CGameInstance::Get().Get_Transform(D3DTS::PROJ))) ||
        FAILED(CGameInstance::Get().Bind_RT_SRV(TEXT("Target_Emissive"), m_pShader, "g_EmissiveTexture")) ||
        FAILED(CGameInstance::Get().Bind_RT_SRV(TEXT("Target_CharacterSurface"), m_pShader, "g_CharacterSurfaceTexture")) ||
        FAILED(CGameInstance::Get().Bind_RT_SRV(TEXT("Target_CharacterGeometry"), m_pShader, "g_CharacterGeometryTexture")) ||
        FAILED(hBindAO) ||
		FAILED(m_pShader->Bind_Texture(
			"g_LightDepthTexture", m_pShadowSRV)) ||
		FAILED(CGameInstance::Get().
			Bind_ShadowLight_LightingResources(m_pShader)) ||
		FAILED(m_pShader->Bind_RawValue(
			"g_vShadowTexelSize", &m_vShadowTexelSize,
			sizeof(m_vShadowTexelSize))) ||
		FAILED(m_pShader->Bind_RawValue(
			"g_iSSAOEnabled", &iSSAOEnabled, sizeof(iSSAOEnabled))) ||
		FAILED(CGameInstance::Get().Bind_RT_SRV(TEXT("Target_Normal"), m_pShader, "g_NormalTexture")) ||
		FAILED(CGameInstance::Get().Bind_RT_SRV(TEXT("Target_Depth"), m_pShader, "g_DepthTexture")) ||
		FAILED(CGameInstance::Get().Bind_RT_SRV(TEXT("Target_MaterialSpecular"), m_pShader, "g_MaterialSpecularTexture")) ||
		FAILED(CGameInstance::Get().Bind_RT_SRV(TEXT("Target_PickPos"), m_pShader, "g_GeometricNormalTexture")) ||
		FAILED(m_pShader->Bind_Matrix("g_WorldMatrix", &m_WorldMatrix)) ||
		FAILED(m_pShader->Bind_Matrix("g_ViewMatrix", &m_ViewMatrix)) ||
		FAILED(m_pShader->Bind_Matrix("g_ProjMatrix", &m_ProjMatrix)) ||
		FAILED(m_pShader->Bind_Matrix("g_ViewMatrixInverse", CGameInstance::Get().Get_InverseTransform(D3DTS::VIEW))) ||
		FAILED(m_pShader->Bind_Matrix("g_ProjMatrixInverse", CGameInstance::Get().Get_InverseTransform(D3DTS::PROJ))) ||
		FAILED(m_pShader->Bind_RawValue("g_vCamPosition", CGameInstance::Get().Get_CamPosition(), sizeof(float4_t))) ||
		FAILED(m_pVIBuffer->Bind_Resources()) ||
		FAILED(CGameInstance::Get().Render_Lights(
			m_pShader, m_pVIBuffer, bShadowEnabled)))
	{
		hResult = E_FAIL;
	}

    // 일반 pass는 marker 5를 건너뛴다. 보이는 mesh draw가 제출한 재질에만 source light pass를 수행한다.
    const uint32_t sourceCount = CMaterial::Get_SourceCharacterFrameCount();
    if (SUCCEEDED(hResult) && sourceCount != 0u)
    {
        // scene stencil은 이펙트 outline이 사용하므로 marker 5 mask는 별도 DSV에 쓴다. 실패하면 원래 light target을 복원한다.
        ID3D11RenderTargetView* rawTargets[2]{};
        ComPtr<ID3D11DepthStencilView> originalDepth;
        m_pContext->OMGetRenderTargets(2u, rawTargets, originalDepth.GetAddressOf());
        ComPtr<ID3D11RenderTargetView> targets[2];
        for (uint32_t index = 0u; index < 2u; ++index) targets[index].Attach(rawTargets[index]);
        D3D11_TEXTURE2D_DESC targetDesc{};
        if (targets[0])
        {
            ComPtr<ID3D11Resource> resource;
            ComPtr<ID3D11Texture2D> texture;
            targets[0]->GetResource(resource.GetAddressOf());
            if (resource && SUCCEEDED(resource.As(&texture))) texture->GetDesc(&targetDesc);
        }
        bool_t useSourceMask = false;
        if (targetDesc.SampleDesc.Count == 1u &&
            S_OK == Ready_SourceLightMask(targetDesc.Width, targetDesc.Height))
        {
            m_pContext->ClearDepthStencilView(m_pSourceLightMaskDSV.Get(), D3D11_CLEAR_STENCIL, 1.f, 0u);
            m_pContext->OMSetRenderTargets(0u, nullptr, m_pSourceLightMaskDSV.Get());
            HRESULT maskResult = m_pShader->Begin(ETOUI(DEFERRED::SOURCE_LIGHT_MASK));
            if (SUCCEEDED(maskResult)) maskResult = m_pVIBuffer->Render();
            useSourceMask = SUCCEEDED(maskResult);
            if (!useSourceMask)
            {
                m_iSourceLightMaskFailedWidth = targetDesc.Width;
                m_iSourceLightMaskFailedHeight = targetDesc.Height;
                WriteRendererFailure("SourceLightMask_DrawFallback", maskResult);
            }
            m_pContext->OMSetRenderTargets(2u, rawTargets,
                useSourceMask ? m_pSourceLightMaskDSV.Get() : originalDepth.Get());
        }
        for (uint32_t index = 0u; SUCCEEDED(hResult) && index < sourceCount; ++index)
        {
            if (FAILED(CMaterial::Bind_SourceCharacterLight(m_pShader, index)) ||
                FAILED(CGameInstance::Get().Render_Lights(m_pShader, m_pVIBuffer, bShadowEnabled,
                    LIGHT_RECEIVER::SOURCE_CHARACTER, useSourceMask))) hResult = E_FAIL;
        }
        m_pContext->OMSetRenderTargets(2u, rawTargets, originalDepth.Get());
    }
    if (FAILED(m_pShader->Bind_RawValue("g_SourceCharacterProgram", &noSourceCharacter, sizeof(noSourceCharacter))) ||
        FAILED(m_pShader->Bind_RawValue("g_SourceCharacterRow", &noSourceCharacter, sizeof(noSourceCharacter))))
        hResult = E_FAIL;
    CMaterial::Reset_SourceCharacterFrame(m_fPresentationClock);

	/* light 바인딩·draw가 실패해도 back buffer를 복원한다. */
	if (FAILED(CGameInstance::Get().End_MRT()))
		hResult = E_FAIL;

	return hResult;
}

// 누적 직접광과 표면 단계의 간접광을 SceneHDR로 합친다. project SH는 저장된 계수만 평가하며 native PBR indirect 선택 시 중복 추가를 끈다.
HRESULT CRenderer::Render_Combined(bool_t bPortrait)
{
	const uint32_t portrait = bPortrait ? 1u : 0u;
	if (FAILED(m_pShader->Bind_RawValue("g_iPortraitCapture", &portrait, sizeof(portrait)))) return E_FAIL;
    CProfiler* const profiler = CGameInstance::Get().Get_Profiler();
    CProfilerScope cpuScope(profiler, "Render.Combined");
    CProfilerGpuScope gpuScope(profiler, "Render.Combined");
    const uint32_t dynamicBakedShadow = CGameInstance::Get().Is_ShadowLightEnabled() &&
        m_bStaticShadowCacheValid && m_pStaticShadowSRV ? 1u : 0u;
    const auto& comparison = m_MaterialRenderSettings.MapPBR;
    const float diffuseScale = comparison.Is_Active(CGameInstance::Get().Get_CurrentLevelID()) ?
        comparison.fCubeDiffuseScale : 1.f;
    const float cubeDiffuseIntensity = m_RenderEnvironment.pCube && !m_RenderEnvironment.bUseSourcePBRIndirect ?
        m_RenderEnvironment.fDiffuseIntensity * m_RenderEnvironment.vRotationIntensity.z * diffuseScale : 0.f;
    if (FAILED(m_pShader->Bind_RawValue("g_CubeDiffuseSH", m_RenderEnvironment.vDiffuseSH.data(),
            sizeof(m_RenderEnvironment.vDiffuseSH))) ||
        FAILED(m_pShader->Bind_RawValue("g_CubeDiffuseIntensity", &cubeDiffuseIntensity, sizeof(cubeDiffuseIntensity))) ||
        FAILED(m_pShader->Bind_RawValue("g_CubeDiffuseColor", &m_RenderEnvironment.vColor, sizeof(float4_t))) ||
        FAILED(m_pShader->Bind_RawValue("g_CubeDiffuseRotation", &m_RenderEnvironment.vRotationIntensity, sizeof(float4_t))) ||
        FAILED(CGameInstance::Get().Bind_RT_SRV(TEXT("Target_Normal"), m_pShader, "g_NormalTexture")) ||
        FAILED(CGameInstance::Get().Bind_RT_SRV(TEXT("Target_MaterialSpecular"), m_pShader, "g_MaterialSpecularTexture")))
        return E_FAIL;
    if (FAILED(m_pShader->Bind_RawValue("g_iDynamicBakedShadowEnabled",
            &dynamicBakedShadow, sizeof(dynamicBakedShadow))) ||
        FAILED(m_pShader->Bind_Texture("g_StaticLightDepthTexture",
            m_pStaticShadowSRV ? m_pStaticShadowSRV : m_pShadowSRV)) ||
        FAILED(m_pShader->Bind_Texture("g_LightDepthTexture", m_pShadowSRV)) ||
        FAILED(CGameInstance::Get().Bind_RT_SRV(TEXT("Target_CharacterGeometry"),
            m_pShader, "g_CharacterGeometryTexture")) ||
        FAILED(CGameInstance::Get().Bind_RT_SRV(TEXT("Target_PickPos"),
            m_pShader, "g_GeometricNormalTexture"))) return E_FAIL;
	if (FAILED(CGameInstance::Get().Bind_RT_SRV(TEXT("Target_Diffuse"), m_pShader, "g_DiffuseTexture")))
		return E_FAIL;
	if (FAILED(CGameInstance::Get().Bind_RT_SRV(TEXT("Target_Shade"), m_pShader, "g_ShadeTexture")))
		return E_FAIL;
	if (FAILED(CGameInstance::Get().Bind_RT_SRV(TEXT("Target_Specular"), m_pShader, "g_SpecularTexture")))
		return E_FAIL;
	if (FAILED(CGameInstance::Get().Bind_RT_SRV(TEXT("Target_Emissive"), m_pShader, "g_EmissiveTexture")))
		return E_FAIL;
	if (FAILED(m_pShader->Bind_Matrix("g_WorldMatrix", &m_WorldMatrix)))
		return E_FAIL;
	if (FAILED(m_pShader->Bind_Matrix("g_ViewMatrix", &m_ViewMatrix)))
		return E_FAIL;
	if (FAILED(m_pShader->Bind_Matrix("g_ProjMatrix", &m_ProjMatrix)))
		return E_FAIL;

	/* height fog가 depth로 world 위치를 복원하므로 조명 pass와 같은 역행렬·카메라를 바인딩한다. */
	if (FAILED(CGameInstance::Get().Bind_RT_SRV(
			TEXT("Target_Depth"), m_pShader, "g_DepthTexture")) ||
		FAILED(m_pShader->Bind_Matrix("g_ViewMatrixInverse",
			CGameInstance::Get().Get_InverseTransform(D3DTS::VIEW))) ||
		FAILED(m_pShader->Bind_Matrix("g_ProjMatrixInverse",
			CGameInstance::Get().Get_InverseTransform(D3DTS::PROJ))) ||
		FAILED(m_pShader->Bind_RawValue("g_vCamPosition",
			CGameInstance::Get().Get_CamPosition(), sizeof(float4_t))) ||
		FAILED(Bind_HeightFog(m_pShader.get()))) return E_FAIL;

	if (FAILED(m_pShader->Begin(ETOUI(DEFERRED::COMBINED))))
		return E_FAIL;

	if (FAILED(m_pVIBuffer->Bind_Resources()))
		return E_FAIL;

	if (FAILED(m_pVIBuffer->Render()))
		return E_FAIL;

	return S_OK;
}

HRESULT CRenderer::Ready_SSGIHalfTarget(uint32_t width, uint32_t height)
{
    if (width == 0u || height == 0u || width > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION ||
        height > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION) return E_INVALIDARG;
    const uint32_t halfWidth = (width + 1u) / 2u, halfHeight = (height + 1u) / 2u;
    if (m_iSSGIHalfWidth == halfWidth && m_iSSGIHalfHeight == halfHeight &&
        m_pSSGIHalfTexture && m_pSSGIHalfRTV && m_pSSGIHalfSRV) return S_OK;
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = halfWidth; desc.Height = halfHeight;
    desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1u;
    desc.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<ID3D11RenderTargetView> target;
    ComPtr<ID3D11ShaderResourceView> resource;
    HRESULT result = m_pDevice->CreateTexture2D(&desc, nullptr, texture.GetAddressOf());
    if (SUCCEEDED(result)) result = m_pDevice->CreateRenderTargetView(texture.Get(), nullptr, target.GetAddressOf());
    if (SUCCEEDED(result)) result = m_pDevice->CreateShaderResourceView(texture.Get(), nullptr, resource.GetAddressOf());
    if (FAILED(result)) return result;
    // 크기 변경용 scratch 자원이 모두 준비된 뒤에만 교체한다.
    m_pSSGIHalfTexture = std::move(texture);
    m_pSSGIHalfRTV = std::move(target);
    m_pSSGIHalfSRV = std::move(resource);
    m_iSSGIHalfWidth = halfWidth; m_iSSGIHalfHeight = halfHeight;
    return S_OK;
}

HRESULT CRenderer::Render_ScreenSpaceLighting()
{
    const auto& quality = m_RenderQualitySettings;
    if (!quality.bSSGIEnabled && !quality.bSSREnabled) return S_OK;
    if (!m_pScreenSpaceLightingShader || !m_pVIBuffer) return E_FAIL;
    auto& game = CGameInstance::Get();
    CProfiler* const profiler = game.Get_Profiler();
    CProfilerScope cpuScope(profiler, "Render.ScreenSpaceLighting");
    auto shader = m_pScreenSpaceLightingShader;
    const auto scene = game.Get_RT_SRV(TEXT("Target_SceneHDR"));
    const auto bloom = game.Get_RT_SRV(TEXT("Target_SceneBloom"));
    if (!scene || !bloom) return E_FAIL;

    // 출력 바인딩 전에 모든 자원을 검증한다. scratch도 viewport 크기 변경의 준비·commit 절차에 포함된다.
    ComPtr<ID3D11Resource> originalScene, originalBloom, scratchBloom[2];
    scene->GetResource(originalScene.GetAddressOf());
    bloom->GetResource(originalBloom.GetAddressOf());
    D3D11_TEXTURE2D_DESC sceneDesc{};
    ComPtr<ID3D11Texture2D> sceneTexture;
    if (FAILED(originalScene.As(&sceneTexture))) return E_FAIL;
    sceneTexture->GetDesc(&sceneDesc);
    const auto compatible = [&sceneDesc](ID3D11Resource* resource)
    {
        ComPtr<ID3D11Texture2D> texture;
        if (!resource || FAILED(resource->QueryInterface(IID_PPV_ARGS(texture.GetAddressOf())))) return false;
        D3D11_TEXTURE2D_DESC desc{};
        texture->GetDesc(&desc);
        return desc.Width == sceneDesc.Width && desc.Height == sceneDesc.Height &&
            desc.Format == DXGI_FORMAT_R16G16B16A16_FLOAT && desc.Format == sceneDesc.Format &&
            desc.MipLevels == 1u && desc.ArraySize == 1u && desc.SampleDesc.Count == 1u &&
            desc.SampleDesc.Quality == sceneDesc.SampleDesc.Quality;
    };
    if (!compatible(originalScene.Get()) || !compatible(originalBloom.Get())) return E_INVALIDARG;
    const bool halfSSGI = quality.bSSGIEnabled && quality.bSSGIHalfResolution;
    if (halfSSGI && FAILED(Ready_SSGIHalfTarget(sceneDesc.Width, sceneDesc.Height))) return E_FAIL;
    for (size_t index = 0; index < 2u; ++index)
    {
        if (!m_pScenePostRTVs[index] || !m_pScenePostSRVs[index] ||
            !m_pSceneBloomPostRTVs[index] || !m_pSceneBloomPostSRVs[index]) return E_FAIL;
        m_pSceneBloomPostSRVs[index]->GetResource(scratchBloom[index].GetAddressOf());
        if (!compatible(m_pScenePostTextures[index].Get()) || !compatible(scratchBloom[index].Get()) ||
            m_pScenePostTextures[index].Get() == originalScene.Get() ||
            scratchBloom[index].Get() == originalBloom.Get()) return E_INVALIDARG;
    }

    struct RestoreOutputs final
    {
        ID3D11DeviceContext* Context;
        ID3D11RenderTargetView* Outputs[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT]{};
        ComPtr<ID3D11DepthStencilView> Depth;
        D3D11_VIEWPORT Viewports[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE]{};
        UINT ViewportCount = D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
        shared_ptr<CShader> Shader;
        ~RestoreOutputs()
        {
            ID3D11ShaderResourceView* empty[D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT]{};
            Context->PSSetShaderResources(0, _countof(empty), empty);
            for (const char* name : { "g_DepthTexture", "g_NormalTexture", "g_MaterialSpecularTexture",
                "g_DiffuseTexture", "g_RadianceTexture", "g_SceneHDRTexture", "g_SceneBloomTexture",
                "g_SSGIHalfTexture" })
                Shader->Bind_Texture(name, nullptr);
            Context->OMSetRenderTargets(_countof(Outputs), Outputs, Depth.Get());
            Context->RSSetViewports(ViewportCount, Viewports);
            for (auto* output : Outputs) if (output) output->Release();
        }
    } restore{m_pContext.Get()};
    restore.Shader = shader;
    m_pContext->OMGetRenderTargets(_countof(restore.Outputs), restore.Outputs, restore.Depth.GetAddressOf());
    m_pContext->RSGetViewports(&restore.ViewportCount, restore.Viewports);
    ComPtr<ID3D11Resource> activeScene, activeBloom;
    if (restore.Outputs[0]) restore.Outputs[0]->GetResource(activeScene.GetAddressOf());
    if (restore.Outputs[2]) restore.Outputs[2]->GetResource(activeBloom.GetAddressOf());
    if (activeScene.Get() != originalScene.Get() || activeBloom.Get() != originalBloom.Get()) return E_INVALIDARG;
    CRenderOutputContractScope temporaryOutput(RENDER_OUTPUT_CONTRACT::NONE, m_pContext.Get());
    const float2_t inverseSize(1.f / sceneDesc.Width, 1.f / sceneDesc.Height);
    const uint32_t bloomEnabled = quality.bBloomEnabled ? 1u : 0u;
    const uint32_t ssrRefinementEnabled = quality.bSSRRefinementEnabled ? 1u : 0u;
    const uint32_t ssrRoughnessFilterEnabled = quality.bSSRRoughnessFilterEnabled ? 1u : 0u;
    const auto bind = [&shader](const char* name, const auto& value)
    { return shader->Bind_RawValue(name, &value, sizeof(value)); };
    if (FAILED(shader->Bind_Matrix("g_WorldMatrix", &m_WorldMatrix)) ||
        FAILED(shader->Bind_Matrix("g_ViewMatrix", &m_ViewMatrix)) ||
        FAILED(shader->Bind_Matrix("g_ProjMatrix", &m_ProjMatrix)) ||
        FAILED(shader->Bind_Matrix("g_CameraViewMatrix", game.Get_Transform(D3DTS::VIEW))) ||
        FAILED(shader->Bind_Matrix("g_CameraProjMatrix", game.Get_Transform(D3DTS::PROJ))) ||
        FAILED(shader->Bind_Matrix("g_CameraProjMatrixInverse", game.Get_InverseTransform(D3DTS::PROJ))) ||
        FAILED(game.Bind_RT_SRV(TEXT("Target_Depth"), shader, "g_DepthTexture")) ||
        FAILED(game.Bind_RT_SRV(TEXT("Target_Normal"), shader, "g_NormalTexture")) ||
        FAILED(game.Bind_RT_SRV(TEXT("Target_MaterialSpecular"), shader, "g_MaterialSpecularTexture")) ||
        FAILED(game.Bind_RT_SRV(TEXT("Target_Diffuse"), shader, "g_DiffuseTexture")) ||
        FAILED(shader->Bind_Texture("g_RadianceTexture", scene)) ||
        FAILED(bind("g_vInverseSceneSize", inverseSize)) ||
        FAILED(bind("g_iSSGIRayCount", quality.iSSGISampleCount)) ||
        FAILED(bind("g_fSSGIRadius", quality.fSSGIRadius)) ||
        FAILED(bind("g_fSSGIStrength", quality.fSSGIStrength)) ||
        FAILED(bind("g_iSSRStepCount", quality.iSSRStepCount)) ||
        FAILED(bind("g_iSSRRefinementEnabled", ssrRefinementEnabled)) ||
        FAILED(bind("g_iSSRRoughnessFilterEnabled", ssrRoughnessFilterEnabled)) ||
        FAILED(bind("g_fSSRMaxDistance", quality.fSSRMaxDistance)) ||
        FAILED(bind("g_fSSRThickness", quality.fSSRThickness)) ||
        FAILED(bind("g_fSSRStrength", quality.fSSRStrength)) ||
        FAILED(bind("g_iBloomEnabled", bloomEnabled)) ||
        FAILED(bind("g_fBloomThreshold", quality.fBloomThreshold)) ||
        FAILED(bind("g_fBloomSoftKnee", quality.fBloomSoftKnee)) ||
        FAILED(bind("g_fBloomIntensity", quality.fBloomIntensity))) return E_FAIL;

    ID3D11ShaderResourceView* empty[D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT]{};
    auto baseScene = scene;
    auto baseBloom = bloom;
    uint32_t writtenTargets = 0u;
    SetUp_ViewportDesc(sceneDesc.Width, sceneDesc.Height);
    for (uint32_t pass = 0u; pass < 2u; ++pass)
    {
        if ((pass == 0u && !quality.bSSGIEnabled) || (pass == 1u && !quality.bSSREnabled)) continue;
        const char* name = pass == 0u ? "Render.SSGI" : "Render.SSR";
        CProfilerScope passCpu(profiler, name);
        CProfilerGpuScope passGpu(profiler, name, true);
        if (pass == 0u && halfSSGI)
        {
            CProfilerScope gatherCpu(profiler, "Render.SSGI.GatherHalf");
            CProfilerGpuScope gatherGpu(profiler, "Render.SSGI.GatherHalf", true);
            m_pContext->PSSetShaderResources(0, _countof(empty), empty);
            if (FAILED(shader->Bind_Texture("g_SSGIHalfTexture", nullptr))) return E_FAIL;
            ID3D11RenderTargetView* gatherTarget = m_pSSGIHalfRTV.Get();
            m_pContext->OMSetRenderTargets(1u, &gatherTarget, nullptr);
            SetUp_ViewportDesc(m_iSSGIHalfWidth, m_iSSGIHalfHeight);
            if (FAILED(shader->Begin(2u)) || FAILED(m_pVIBuffer->Bind_Resources()) ||
                FAILED(m_pVIBuffer->Render())) return E_FAIL;
            m_pContext->OMSetRenderTargets(0u, nullptr, nullptr);
            SetUp_ViewportDesc(sceneDesc.Width, sceneDesc.Height);
        }
        const uint32_t destination = writtenTargets;
        m_pContext->PSSetShaderResources(0, _countof(empty), empty);
        ID3D11RenderTargetView* outputs[3] = {
            m_pScenePostRTVs[destination].Get(), nullptr, m_pSceneBloomPostRTVs[destination].Get() };
        m_pContext->OMSetRenderTargets(3u, outputs, nullptr);
        const bool halfResolve = pass == 0u && halfSSGI;
        CProfilerScope resolveCpu(halfResolve ? profiler : nullptr, "Render.SSGI.ResolveHalf");
        CProfilerGpuScope resolveGpu(halfResolve ? profiler : nullptr, "Render.SSGI.ResolveHalf", true);
        if (FAILED(shader->Bind_Texture("g_SceneHDRTexture", baseScene)) ||
            FAILED(shader->Bind_Texture("g_SceneBloomTexture", baseBloom)) ||
            (halfResolve && FAILED(shader->Bind_Texture("g_SSGIHalfTexture", m_pSSGIHalfSRV))) ||
            FAILED(shader->Begin(halfResolve ? 3u : pass)) || FAILED(m_pVIBuffer->Bind_Resources()) ||
            FAILED(m_pVIBuffer->Render())) return E_FAIL;
        baseScene = m_pScenePostSRVs[destination];
        baseBloom = m_pSceneBloomPostSRVs[destination];
        ++writtenTargets;
    }
    m_pContext->OMSetRenderTargets(0, nullptr, nullptr);
    m_pContext->PSSetShaderResources(0, _countof(empty), empty);
    if (FAILED(m_pDevice->GetDeviceRemovedReason())) return E_FAIL;
    {
        CProfilerScope copyCpu(profiler, "Render.ScreenSpaceLighting.Copy");
        CProfilerGpuScope copyGpu(profiler, "Render.ScreenSpaceLighting.Copy");
        // 두 pass 모두 성공해야 commit하며 distortion target·저작 조명 입력은 유지한다.
        m_pContext->CopyResource(originalScene.Get(), m_pScenePostTextures[writtenTargets - 1u].Get());
        m_pContext->CopyResource(originalBloom.Get(), scratchBloom[writtenTargets - 1u].Get());
        if (profiler)
        {
            profiler->Add_Counter(EProfilerCounter::SceneColorCopies, 2u);
            profiler->Add_Counter(EProfilerCounter::SceneColorCopyBytes,
                static_cast<uint64_t>(sceneDesc.Width) * sceneDesc.Height * 16u);
        }
    }
    return m_pDevice->GetDeviceRemovedReason();
}


HRESULT CRenderer::Render_NonLight()
{
    CProfiler* const profiler = CGameInstance::Get().Get_Profiler();
    CProfilerScope cpuScope(profiler, "Render.NonLight");
    CProfilerGpuScope gpuScope(profiler, "Render.NonLight");
	HRESULT hFirstFailure = S_OK;
	for (size_t renderIndex = 0; renderIndex < m_RenderObjects[ETOUI(RENDERGROUP::NONLIGHT)].size(); ++renderIndex)
	{
		CGameObject* const pRenderObject = m_RenderObjects[ETOUI(RENDERGROUP::NONLIGHT)][renderIndex].get();
		if (nullptr != pRenderObject)
		{
			const HRESULT hResult = pRenderObject->Render_Group(RENDERGROUP::NONLIGHT);
			if (FAILED(hResult) && SUCCEEDED(hFirstFailure))
			{
				WriteRendererFailure(
					"Render_NonLight_Object",
					hResult,
					typeid(*pRenderObject).name());
				hFirstFailure = hResult;
			}
		}
	}

	m_RenderObjects[ETOUI(RENDERGROUP::NONLIGHT)].clear();

	return hFirstFailure;
}

HRESULT CRenderer::Refresh_SceneColorSnapshot()
{
	if (CRenderOutputContract::Get_Active() !=
			RENDER_OUTPUT_CONTRACT::SCENE_HDR_RT0_SCENE_COLOR_RT1_DISTORTION ||
		!CRenderOutputContract::Matches_ActiveRenderTargets(m_pContext.Get()))
		return E_INVALIDARG;
	return Capture_SceneColorSnapshot();
}

HRESULT CRenderer::Capture_SceneColorSnapshot()
{
    CProfiler* const profiler = CGameInstance::Get().Get_Profiler();
    CProfilerScope snapshotScope(profiler, "Render.SceneColorSnapshot");
	const auto sourceSRV = CGameInstance::Get().Get_RT_SRV(TEXT("Target_SceneHDR"));
	const auto snapshotSRV = CGameInstance::Get().Get_RT_SRV(TEXT("Target_EffectSceneColor"));
	if (!sourceSRV || !snapshotSRV)
		return E_FAIL;
	ComPtr<ID3D11Resource> sourceResource, snapshotResource;
	sourceSRV->GetResource(sourceResource.GetAddressOf());
	snapshotSRV->GetResource(snapshotResource.GetAddressOf());
	ComPtr<ID3D11Texture2D> sourceTexture, snapshotTexture;
	if (!sourceResource || !snapshotResource || sourceResource.Get() == snapshotResource.Get() ||
		FAILED(sourceResource.As(&sourceTexture)) || FAILED(snapshotResource.As(&snapshotTexture)))
		return E_FAIL;
	const auto bloomSnapshotSRV = CGameInstance::Get().Get_RT_SRV(TEXT("Target_EffectSceneBloom"));
	ComPtr<ID3D11Resource> bloomSnapshotResource;
	ComPtr<ID3D11Texture2D> bloomSnapshotTexture;
	if (!bloomSnapshotSRV) return E_FAIL;
	bloomSnapshotSRV->GetResource(bloomSnapshotResource.GetAddressOf());
	if (!bloomSnapshotResource || FAILED(bloomSnapshotResource.As(&bloomSnapshotTexture))) return E_FAIL;
	D3D11_TEXTURE2D_DESC sourceDesc{}, snapshotDesc{};
	sourceTexture->GetDesc(&sourceDesc);
	snapshotTexture->GetDesc(&snapshotDesc);
	if (sourceDesc.Width != snapshotDesc.Width || sourceDesc.Height != snapshotDesc.Height ||
		sourceDesc.Format != snapshotDesc.Format || sourceDesc.MipLevels != snapshotDesc.MipLevels ||
		sourceDesc.ArraySize != snapshotDesc.ArraySize ||
		sourceDesc.SampleDesc.Count != snapshotDesc.SampleDesc.Count ||
		sourceDesc.SampleDesc.Quality != snapshotDesc.SampleDesc.Quality)
		return E_INVALIDARG;

	// Copy outside the output binding, then restore all MRTs and the same DSV.
	// Begin_MRT would clear the accumulated scene, so it must not be used here.
	ID3D11RenderTargetView* outputs[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT]{};
	ComPtr<ID3D11DepthStencilView> depth;
	m_pContext->OMGetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT,
		outputs, depth.GetAddressOf());
	ComPtr<ID3D11Resource> activeSceneResource;
	if (outputs[0]) outputs[0]->GetResource(activeSceneResource.GetAddressOf());
	if (activeSceneResource.Get() != sourceResource.Get())
	{
		for (auto* output : outputs)
			if (output) output->Release();
		return E_INVALIDARG;
	}
	m_pContext->OMSetRenderTargets(0, nullptr, nullptr);
	ID3D11ShaderResourceView* emptySRVs[D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT]{};
	m_pContext->PSSetShaderResources(0, D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT, emptySRVs);
    HRESULT result = E_FAIL;
    {
        CProfilerGpuScope copyScope(profiler, "Render.SceneColorCopy");
        result = CGameInstance::Get().Copy_RT_Resource(
            TEXT("Target_SceneHDR"), snapshotTexture);
        if (SUCCEEDED(result))
            result = CGameInstance::Get().Copy_RT_Resource(TEXT("Target_SceneBloom"), bloomSnapshotTexture);
    }
    if (SUCCEEDED(result) && profiler)
    {
        profiler->Add_Counter(EProfilerCounter::SceneColorCopies, 2u);
        // 두 target은 RGBA16F다. 복사한 논리 데이터량만 세며 read·write 버스 왕복량이나 driver 할당량은 아니다.
        uint64_t pixels = 0;
        uint32_t width = sourceDesc.Width;
        uint32_t height = sourceDesc.Height;
        for (uint32_t mip = 0; mip < sourceDesc.MipLevels; ++mip)
        {
            pixels += static_cast<uint64_t>(width) * height;
            width = (std::max)(1u, width / 2);
            height = (std::max)(1u, height / 2);
        }
        profiler->Add_Counter(EProfilerCounter::SceneColorCopyBytes,
            pixels * 16u * sourceDesc.ArraySize * sourceDesc.SampleDesc.Count);
    }
	m_pContext->OMSetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT,
		outputs, depth.Get());
	for (auto* output : outputs)
		if (output) output->Release();
	return result;
}

HRESULT CRenderer::Render_Blend()
{
    CProfiler* const profiler = CGameInstance::Get().Get_Profiler();
    CProfilerScope cpuScope(profiler, "Render.Blend");
    CProfilerGpuScope gpuScope(profiler, "Render.Blend", true);
	HRESULT hFirstFailure = S_OK;

	/* 반투명 draw는 낮은 우선순위부터, 동률이면 먼 순서로 정렬한다. 원래 queue·거리 동률의 제출 순서는 유지하며 단일 렌더 thread가 static 임시 배열을 재사용한다. */
	struct BLEND_ENTRY final
	{
		Engine::BLEND_SORT_KEY key;
		CGameObject* pObject;
	};
	static vector<BLEND_ENTRY> SortedBlendObjects;
	SortedBlendObjects.clear();
	auto& BlendObjects = m_RenderObjects[ETOUI(RENDERGROUP::BLEND)];
	SortedBlendObjects.reserve(BlendObjects.size());
	const float4_t* pCamPosition = CGameInstance::Get().Get_CamPosition();
	const vector_t vCamera =
		nullptr != pCamPosition ? XMLoadFloat4(pCamPosition) : XMVectorZero();
	for (size_t renderIndex = 0; renderIndex < BlendObjects.size(); ++renderIndex)
	{
		CGameObject* const pRenderObject = BlendObjects[renderIndex].get();
		if (nullptr == pRenderObject)
			continue;
		/* Transform이 없어도 그리기는 수행한다. 거리 정렬을 할 수 없으므로 먼저 배치한다. */
		f32_t fDistanceSquared = FLT_MAX;
		if (nullptr != pCamPosition)
		{
			const shared_ptr<CTransform> pTransform =
				dynamic_pointer_cast<CTransform>(
					pRenderObject->Get_Component(g_strTransformComTag));
			if (nullptr != pTransform)
			{
				const vector_t vDelta =
					pTransform->Get_State(STATE::POSITION) - vCamera;
				fDistanceSquared =
					XMVectorGetX(XMVector3LengthSq(vDelta));
				if (!std::isfinite(fDistanceSquared))
					fDistanceSquared = FLT_MAX;
			}
		}
		SortedBlendObjects.push_back(
			{ { pRenderObject->Get_BlendSortPriority(), fDistanceSquared }, pRenderObject });
	}
	std::stable_sort(
		SortedBlendObjects.begin(), SortedBlendObjects.end(),
		[](const BLEND_ENTRY& lhs, const BLEND_ENTRY& rhs)
		{
			return Engine::BlendSortBefore(lhs.key, rhs.key);
		});
	for (const BLEND_ENTRY& Entry : SortedBlendObjects)
	{
		const HRESULT hResult = Entry.pObject->Render_Group(RENDERGROUP::BLEND);
		if (FAILED(hResult) && SUCCEEDED(hFirstFailure))
		{
			WriteRendererFailure(
				"Render_Blend_Object",
				hResult,
				typeid(*Entry.pObject).name());
			hFirstFailure = hResult;
		}
	}
	BlendObjects.clear();
	SortedBlendObjects.clear();
	return hFirstFailure;
}

HRESULT CRenderer::Render_ScreenPostPass(
	ComPtr<ID3D11ShaderResourceView> pSourceSRV,
	ComPtr<ID3D11RenderTargetView> pDestinationRTV,
	const uint32_t iPassIndex,
	ComPtr<ID3D11ShaderResourceView> pBloomSourceSRV,
	ComPtr<ID3D11RenderTargetView> pBloomDestinationRTV,
	const PRESENTATION_SCREEN_POST_DESC* pPostDesc)
{
	if (nullptr == pDestinationRTV || nullptr == pBloomDestinationRTV)
		return E_FAIL;
	if (FAILED(m_pShader->Bind_RawValue("g_fSceneBloomIntensity", &m_RenderQualitySettings.fBloomIntensity, sizeof(float))) ||
		FAILED(m_pShader->Bind_RawValue("g_fEffectBloomThreshold", &m_RenderQualitySettings.fBloomThreshold, sizeof(float))) ||
		FAILED(m_pShader->Bind_RawValue("g_fEffectBloomSoftKnee", &m_RenderQualitySettings.fBloomSoftKnee, sizeof(float))))
		return E_FAIL;
	if (nullptr != pSourceSRV)
	{
		ComPtr<ID3D11Resource> pSourceResource;
		ComPtr<ID3D11Resource> pDestinationResource;
		pSourceSRV->GetResource(&pSourceResource);
		pDestinationRTV->GetResource(&pDestinationResource);
		if (nullptr == pSourceResource || nullptr == pDestinationResource ||
			pSourceResource.Get() == pDestinationResource.Get())
		{
			return E_FAIL;
		}
	}

	ID3D11ShaderResourceView* pNullSRVs[
		D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT]{};
	m_pContext->PSSetShaderResources(
		0u, _countof(pNullSRVs), pNullSRVs);
	ID3D11RenderTargetView* destinations[3] = {
		pDestinationRTV.Get(), nullptr, pBloomDestinationRTV.Get() };
	m_pContext->OMSetRenderTargets(3u, destinations, nullptr);
	const float4_t vClear{};
	m_pContext->ClearRenderTargetView(destinations[0], &vClear.x);
	m_pContext->ClearRenderTargetView(destinations[2], &vClear.x);

	if (nullptr != pPostDesc && nullptr != pPostDesc->pMaterial)
	{
		PRESENTATION_SCREEN_POST_MATERIAL_INPUT Input;
		Input.pSceneColor = pSourceSRV;
		Input.pSceneBloom = pBloomSourceSRV;
		Input.pSceneDepth = CGameInstance::Get().Get_RT_SRV(TEXT("Target_Depth"));
		Input.World = m_WorldMatrix;
		Input.View = m_ViewMatrix;
		Input.Projection = m_ProjMatrix;
		if (nullptr == Input.pSceneColor || nullptr == Input.pSceneBloom || nullptr == Input.pSceneDepth)
			return E_FAIL;
		const HRESULT hBind = pPostDesc->pMaterial->Bind(Input);
		if (hBind != S_OK)
			return hBind; // S_FALSE is a suppressed pass: do not draw stale shader state.
		if (FAILED(m_pVIBuffer->Bind_Resources()) || FAILED(m_pVIBuffer->Render()))
			return E_FAIL;
		return S_OK;
	}
	if (nullptr == pPostDesc)
	{
		if (FAILED(CGameInstance::Get().Bind_RT_SRV(
				TEXT("Target_SceneHDR"), m_pShader,
				"g_SceneHDRTexture")) ||
			FAILED(CGameInstance::Get().Bind_RT_SRV(
				TEXT("Target_Distortion"), m_pShader,
				"g_DistortionTexture")) ||
			FAILED(CGameInstance::Get().Bind_RT_SRV(
				TEXT("Target_Depth"), m_pShader, "g_DepthTexture")) ||
			FAILED(CGameInstance::Get().Bind_RT_SRV(
				TEXT("Target_PickPos"), m_pShader, "g_GeometricNormalTexture")) ||
			FAILED(CGameInstance::Get().Bind_RT_SRV(
				TEXT("Target_SceneBloom"), m_pShader, "g_SceneBloomTexture")))
		{
			return E_FAIL;
		}
	}
	else
	{
		if (nullptr == pSourceSRV || nullptr == pBloomSourceSRV ||
			FAILED(m_pShader->Bind_Texture("g_PostBloomTexture", pBloomSourceSRV)) ||
			FAILED(m_pShader->Bind_Texture(
				"g_PostProcessTexture", pSourceSRV)) ||
			FAILED(m_pShader->Bind_RawValue(
				"g_fPresentationTime", &pPostDesc->fSampleTimeSeconds,
				sizeof(pPostDesc->fSampleTimeSeconds))) ||
			FAILED(m_pShader->Bind_RawValue(
				"g_fPresentationIntensity", &pPostDesc->fIntensity,
				sizeof(pPostDesc->fIntensity))) ||
			FAILED(m_pShader->Bind_RawValue(
				"g_fPresentationSecondaryIntensity",
				&pPostDesc->fSecondaryIntensity,
				sizeof(pPostDesc->fSecondaryIntensity))) ||
			FAILED(m_pShader->Bind_RawValue(
				"g_fPresentationFrequency", &pPostDesc->fFrequency,
				sizeof(pPostDesc->fFrequency))) ||
			FAILED(m_pShader->Bind_RawValue(
				"g_iPresentationSeed", &pPostDesc->iRandomSeed,
				sizeof(pPostDesc->iRandomSeed))) ||
			FAILED(m_pShader->Bind_RawValue(
				"g_vPresentationTint", &pPostDesc->vTint,
				sizeof(pPostDesc->vTint))))
		{
			return E_FAIL;
		}
	}

	if (FAILED(m_pShader->Bind_Matrix("g_WorldMatrix", &m_WorldMatrix)) ||
		FAILED(m_pShader->Bind_Matrix("g_ViewMatrix", &m_ViewMatrix)) ||
		FAILED(m_pShader->Bind_Matrix("g_ProjMatrix", &m_ProjMatrix)) ||
		FAILED(m_pShader->Begin(iPassIndex)) ||
		FAILED(m_pVIBuffer->Bind_Resources()) ||
		FAILED(m_pVIBuffer->Render()))
	{
		return E_FAIL;
	}
	return S_OK;
}

HRESULT CRenderer::Render_SceneReplacements()
{
    const auto& posts = CPresentation_Manager::Get().Get_ScreenPosts();
    const bool hasReplacement = std::any_of(posts.begin(), posts.end(), [](const auto& post) {
        return post.pMaterial && post.pMaterial->Replaces_SceneBeforeBlend();
    });
    if (!hasReplacement) return S_OK;
    auto color = CGameInstance::Get().Get_RT_SRV(TEXT("Target_SceneHDR"));
    auto bloom = CGameInstance::Get().Get_RT_SRV(TEXT("Target_SceneBloom"));
    if (!color || !bloom) return E_FAIL;
    ID3D11RenderTargetView* saved[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT]{};
    ID3D11DepthStencilView* depth = nullptr;
    m_pContext->OMGetRenderTargets(_countof(saved), saved, &depth);
    HRESULT result = S_OK;
    for (const auto& post : posts)
    {
        if (!post.pMaterial || !post.pMaterial->Replaces_SceneBeforeBlend()) continue;
        result = Render_ScreenPostPass(color, m_pScenePostRTVs[0], 0u,
            bloom, m_pSceneBloomPostRTVs[0], &post);
        if (FAILED(result)) break;
        if (result == S_FALSE) continue;
        ID3D11ShaderResourceView* clear[D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT]{};
        m_pContext->PSSetShaderResources(0u, _countof(clear), clear);
        m_pContext->OMSetRenderTargets(0u, nullptr, nullptr);
        const auto copy = [this](ID3D11ShaderResourceView* source, ID3D11ShaderResourceView* destination) {
            ComPtr<ID3D11Resource> sourceResource, destinationResource;
            source->GetResource(&sourceResource); destination->GetResource(&destinationResource);
            ComPtr<ID3D11Texture2D> sourceTexture, destinationTexture;
            if (!sourceResource || !destinationResource || sourceResource.Get() == destinationResource.Get() ||
                FAILED(sourceResource.As(&sourceTexture)) || FAILED(destinationResource.As(&destinationTexture))) return E_FAIL;
            D3D11_TEXTURE2D_DESC a{}, b{};
            sourceTexture->GetDesc(&a); destinationTexture->GetDesc(&b);
            if (a.Width != b.Width || a.Height != b.Height || a.Format != b.Format ||
                a.ArraySize != b.ArraySize || a.MipLevels != b.MipLevels ||
                a.SampleDesc.Count != b.SampleDesc.Count || a.SampleDesc.Quality != b.SampleDesc.Quality) return E_FAIL;
            m_pContext->CopyResource(destinationResource.Get(), sourceResource.Get());
            return S_OK;
        };
        result = copy(m_pScenePostSRVs[0].Get(), color.Get());
        if (SUCCEEDED(result)) result = copy(m_pSceneBloomPostSRVs[0].Get(), bloom.Get());
        if (FAILED(result)) break;
    }
    ID3D11ShaderResourceView* clear[D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT]{};
    m_pContext->PSSetShaderResources(0u, _countof(clear), clear);
    m_pContext->OMSetRenderTargets(_countof(saved), saved, depth);
    for (auto* target : saved) if (target) target->Release();
    if (depth) depth->Release();
    return result;
}

HRESULT CRenderer::Render_ScreenPosts()
{
	CPresentation_Manager& Presentation = CPresentation_Manager::Get();
	ComPtr<ID3D11RenderTargetView> pOriginalRTV;
	ComPtr<ID3D11DepthStencilView> pOriginalDSV;
	m_pContext->OMGetRenderTargets(
		1u, pOriginalRTV.GetAddressOf(), pOriginalDSV.GetAddressOf());
	D3D11_VIEWPORT OriginalViewports[
		D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE]{};
	UINT iViewportCount = _countof(OriginalViewports);
	m_pContext->RSGetViewports(&iViewportCount, OriginalViewports);
	SetUp_ViewportDesc(m_iScenePostWidth, m_iScenePostHeight);

	HRESULT hResult = Render_ScreenPostPass(
		nullptr, m_pScenePostRTVs[0], DEFERRED_PASS_SCENE_RESOLVE,
		nullptr, m_pSceneBloomPostRTVs[0]);
	const vector<PRESENTATION_SCREEN_POST_DESC>& ScreenPosts =
		Presentation.Get_ScreenPosts();
	size_t composedPostCount = 0u;
	for (size_t iPost = 0u;
		SUCCEEDED(hResult) && iPost < ScreenPosts.size(); ++iPost)
	{
		const PRESENTATION_SCREEN_POST_DESC& Post = ScreenPosts[iPost];
		if (Post.pMaterial && Post.pMaterial->Replaces_SceneBeforeBlend()) continue;
		const PRESENTATION_SCREEN_POST_PLAN_STEP Step =
			Build_PresentationScreenPostPlanStep(composedPostCount);
		uint32_t iPassIndex = {};
		switch (Post.eProfile)
		{
		case PRESENTATION_SCREEN_POST_PROFILE::RGB_NOISE_RECONSTRUCTED:
			iPassIndex = DEFERRED_PASS_RGB_NOISE;
			break;
		case PRESENTATION_SCREEN_POST_PROFILE::ZOOM_BLUR_RECONSTRUCTED:
			iPassIndex = DEFERRED_PASS_ZOOM_BLUR;
			break;
		case PRESENTATION_SCREEN_POST_PROFILE::FILM_NOISE_RECONSTRUCTED:
			iPassIndex = DEFERRED_PASS_FILM_NOISE;
			break;
		case PRESENTATION_SCREEN_POST_PROFILE::CHROMATIC_ABERRATION_RECONSTRUCTED:
			iPassIndex = DEFERRED_PASS_CHROMATIC_ABERRATION;
			break;
		case PRESENTATION_SCREEN_POST_PROFILE::PREPARED_MATERIAL:
			iPassIndex = 0u;
			break;
		default:
			hResult = E_FAIL;
			continue;
		}
		hResult = Render_ScreenPostPass(
			m_pScenePostSRVs[Step.iSourceTarget],
			m_pScenePostRTVs[Step.iDestinationTarget],
			iPassIndex, m_pSceneBloomPostSRVs[Step.iSourceTarget],
			m_pSceneBloomPostRTVs[Step.iDestinationTarget], &Post);
		if (hResult == S_OK)
			++composedPostCount;
	}
	const vector<PRESENTATION_SCREEN_OVERLAY_DESC>& ScreenOverlays =
		Presentation.Get_ScreenOverlays();
	size_t hdrOverlayCount = 0u;
	for (size_t iOverlay = 0u;
		SUCCEEDED(hResult) && iOverlay < ScreenOverlays.size(); ++iOverlay)
	{
		const PRESENTATION_SCREEN_OVERLAY_DESC& Overlay =
			ScreenOverlays[iOverlay];
		if (Overlay.bDisplaySpace)
			continue;
		const PRESENTATION_SCREEN_POST_PLAN_STEP Step =
			Build_PresentationScreenOverlayPlanStep(
				composedPostCount, hdrOverlayCount++);
		ComPtr<ID3D11ShaderResourceView> pSourceSRV =
			m_pScenePostSRVs[Step.iSourceTarget];
		ComPtr<ID3D11RenderTargetView> pDestinationRTV =
			m_pScenePostRTVs[Step.iDestinationTarget];
		if (nullptr == pSourceSRV || nullptr == pDestinationRTV ||
			nullptr == Overlay.pTexture)
		{
			hResult = E_FAIL;
			break;
		}
		ComPtr<ID3D11Resource> pSourceResource;
		ComPtr<ID3D11Resource> pDestinationResource;
		ComPtr<ID3D11Resource> pOverlayResource;
		pSourceSRV->GetResource(&pSourceResource);
		pDestinationRTV->GetResource(&pDestinationResource);
		Overlay.pTexture->GetResource(&pOverlayResource);
		if (nullptr == pSourceResource || nullptr == pDestinationResource ||
			nullptr == pOverlayResource ||
			pSourceResource.Get() == pDestinationResource.Get() ||
			pOverlayResource.Get() == pDestinationResource.Get())
		{
			hResult = E_FAIL;
			break;
		}

		ID3D11ShaderResourceView* pNullSRVs[
			D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT]{};
		m_pContext->PSSetShaderResources(
			0u, _countof(pNullSRVs), pNullSRVs);
		ID3D11RenderTargetView* destinations[3] = { pDestinationRTV.Get(),
			nullptr, m_pSceneBloomPostRTVs[Step.iDestinationTarget].Get() };
		m_pContext->OMSetRenderTargets(3u, destinations, nullptr);
		const float4_t vClear{};
		m_pContext->ClearRenderTargetView(destinations[0], &vClear.x);
		m_pContext->ClearRenderTargetView(destinations[2], &vClear.x);
		if (FAILED(m_pShader->Bind_Texture("g_PostProcessTexture", pSourceSRV)) ||
			FAILED(m_pShader->Bind_Texture("g_PostBloomTexture", m_pSceneBloomPostSRVs[Step.iSourceTarget])) ||
			FAILED(Render_ScreenOverlay(Overlay)))
			hResult = E_FAIL;
	}
	m_iScenePostFinalTarget = PresentationScreenCompositionFinalTarget(
		composedPostCount, hdrOverlayCount);

	ID3D11ShaderResourceView* pNullSRVs[
		D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT]{};
	m_pContext->PSSetShaderResources(
		0u, _countof(pNullSRVs), pNullSRVs);
	ID3D11RenderTargetView* pOriginal = pOriginalRTV.Get();
	m_pContext->OMSetRenderTargets(
		nullptr == pOriginal ? 0u : 1u,
		nullptr == pOriginal ? nullptr : &pOriginal,
		pOriginalDSV.Get());
	if (0u < iViewportCount)
		m_pContext->RSSetViewports(iViewportCount, OriginalViewports);
	else
		m_pContext->RSSetViewports(0u, nullptr);
	Presentation.Clear_ScreenPosts();
	return hResult;
}

HRESULT CRenderer::Render_ScreenOverlay(
	const PRESENTATION_SCREEN_OVERLAY_DESC& Overlay)
{
	const uint32_t iCoverageChannel =
		static_cast<uint32_t>(Overlay.eCoverageChannel);
	const uint32_t iFilter = static_cast<uint32_t>(Overlay.eFilter);
	const uint32_t iAddress = static_cast<uint32_t>(Overlay.eAddress);
	if (FAILED(m_pShader->Bind_RawValue("g_fEffectBloomIntensity", &Overlay.fBloomIntensity, sizeof(Overlay.fBloomIntensity))) ||
		FAILED(m_pShader->Bind_Texture(
			"g_PresentationOverlayTexture", Overlay.pTexture)) ||
		FAILED(m_pShader->Bind_RawValue(
			"g_fPresentationTime", &Overlay.fSampleTimeSeconds,
			sizeof(Overlay.fSampleTimeSeconds))) ||
		FAILED(m_pShader->Bind_RawValue(
			"g_vPresentationOverlayPosition", &Overlay.vPosition,
			sizeof(Overlay.vPosition))) ||
		FAILED(m_pShader->Bind_RawValue(
			"g_vPresentationOverlayScale", &Overlay.vScale,
			sizeof(Overlay.vScale))) ||
		FAILED(m_pShader->Bind_RawValue(
			"g_fPresentationOverlayRotationDegrees",
			&Overlay.fRotationDegrees,
			sizeof(Overlay.fRotationDegrees))) ||
		FAILED(m_pShader->Bind_RawValue(
			"g_fPresentationOverlayAngularVelocityDegreesPerSecond",
			&Overlay.fAngularVelocityDegreesPerSecond,
			sizeof(Overlay.fAngularVelocityDegreesPerSecond))) ||
		FAILED(m_pShader->Bind_RawValue(
			"g_vPresentationOverlayUvDriftPerSecond",
			&Overlay.vUvDriftPerSecond,
			sizeof(Overlay.vUvDriftPerSecond))) ||
		FAILED(m_pShader->Bind_RawValue(
			"g_vPresentationOverlayTint", &Overlay.vTint,
			sizeof(Overlay.vTint))) ||
		FAILED(m_pShader->Bind_RawValue(
			"g_fPresentationOverlayAlpha", &Overlay.fAlpha,
			sizeof(Overlay.fAlpha))) ||
		FAILED(m_pShader->Bind_RawValue(
			"g_iPresentationOverlayCoverageChannel",
			&iCoverageChannel, sizeof(iCoverageChannel))) ||
		FAILED(m_pShader->Bind_RawValue(
			"g_iPresentationOverlayFilter", &iFilter,
			sizeof(iFilter))) ||
		FAILED(m_pShader->Bind_RawValue(
			"g_iPresentationOverlayAddress", &iAddress,
			sizeof(iAddress))) ||
		FAILED(m_pShader->Bind_Matrix(
			"g_WorldMatrix", &m_WorldMatrix)) ||
		FAILED(m_pShader->Bind_Matrix(
			"g_ViewMatrix", &m_ViewMatrix)) ||
		FAILED(m_pShader->Bind_Matrix(
			"g_ProjMatrix", &m_ProjMatrix)) ||
		FAILED(m_pShader->Begin(Overlay.bDisplaySpace ?
			ETOUI(DEFERRED::PRESENTATION_DISPLAY_OVERLAY) :
			DEFERRED_PASS_TEXTURED_OVERLAY)) ||
		FAILED(m_pVIBuffer->Bind_Resources()) ||
		FAILED(m_pVIBuffer->Render()))
	{
		return E_FAIL;
	}
	return S_OK;
}

HRESULT CRenderer::Render_DisplayOverlays()
{
	CPresentation_Manager& Presentation = CPresentation_Manager::Get();
	HRESULT result = S_OK;
	for (const auto& overlay : Presentation.Get_ScreenOverlays())
	{
		if (!overlay.bDisplaySpace)
			continue;
		// scene SRV를 읽지 않고 최종 display 위에 alpha blend한다.
		if (FAILED(m_pShader->Bind_Texture("g_PostProcessTexture", nullptr)) ||
			FAILED(Render_ScreenOverlay(overlay)))
		{
			result = E_FAIL;
			break;
		}
	}
	ID3D11ShaderResourceView* nullSrvs[D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT]{};
	m_pContext->PSSetShaderResources(0u, _countof(nullSrvs), nullSrvs);
	Presentation.Clear_ScreenOverlays();
	return result;
}

HRESULT CRenderer::Render_Bloom()
{
	D3D11_VIEWPORT OriginalViewports[
		D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE]{};
	UINT iViewportCount = _countof(OriginalViewports);
	m_pContext->RSGetViewports(&iViewportCount, OriginalViewports);

	SetUp_ViewportDesc(m_iBloomWidth, m_iBloomHeight);

	HRESULT hResult = Render_BloomPass(
		TEXT("MRT_BloomExtract"),
		m_pSceneBloomPostSRVs[m_iScenePostFinalTarget],
		DEFERRED::BLOOM_EXTRACT);
	if (SUCCEEDED(hResult))
	{
		hResult = Render_BloomPass(
			TEXT("MRT_BloomPing"), nullptr,
			DEFERRED::BLOOM_BLUR_H);
	}
	if (SUCCEEDED(hResult))
	{
		hResult = Render_BloomPass(
			TEXT("MRT_BloomResult"), nullptr,
			DEFERRED::BLOOM_BLUR_V);
	}

	/* 절반 해상도 pass 전에 있던 viewport를 모두 복원한다. */
	if (0 < iViewportCount)
		m_pContext->RSSetViewports(iViewportCount, OriginalViewports);
	else
		m_pContext->RSSetViewports(0, nullptr);

	return hResult;
}

HRESULT CRenderer::Render_BloomPass(const wstring_t& strMRTTag,
	ComPtr<ID3D11ShaderResourceView> pSourceSRV, DEFERRED ePass)
{
	if (FAILED(CGameInstance::Get().Begin_MRT(strMRTTag, m_pBloomDSV)))
		return E_FAIL;

	HRESULT hResult = S_OK;
	HRESULT hBindSource = S_OK;
	if (nullptr != pSourceSRV)
		hBindSource = m_pShader->Bind_Texture(
			"g_PostProcessTexture", pSourceSRV);
	else if (DEFERRED::BLOOM_BLUR_H == ePass)
		hBindSource = CGameInstance::Get().Bind_RT_SRV(
			TEXT("Target_BloomExtract"), m_pShader,
			"g_PostProcessTexture");
	else if (DEFERRED::BLOOM_BLUR_V == ePass)
		hBindSource = CGameInstance::Get().Bind_RT_SRV(
			TEXT("Target_BloomPing"), m_pShader,
			"g_PostProcessTexture");
	else
		hBindSource = E_FAIL;
	if (FAILED(hBindSource) ||
		FAILED(m_pShader->Bind_RawValue(
			"g_vBloomTexelSize", &m_vBloomTexelSize,
			sizeof(m_vBloomTexelSize))) ||
		FAILED(m_pShader->Bind_RawValue(
			"g_fBloomThreshold", &m_RenderQualitySettings.fBloomThreshold,
			sizeof(m_RenderQualitySettings.fBloomThreshold))) ||
		FAILED(m_pShader->Bind_RawValue(
			"g_fBloomSoftKnee", &m_RenderQualitySettings.fBloomSoftKnee,
			sizeof(m_RenderQualitySettings.fBloomSoftKnee))) ||
		FAILED(m_pShader->Bind_RawValue(
			"g_fBloomScatter", &m_RenderQualitySettings.fBloomScatter,
			sizeof(m_RenderQualitySettings.fBloomScatter))) ||
		FAILED(m_pShader->Bind_Matrix("g_WorldMatrix", &m_WorldMatrix)) ||
		FAILED(m_pShader->Bind_Matrix("g_ViewMatrix", &m_ViewMatrix)) ||
		FAILED(m_pShader->Bind_Matrix("g_ProjMatrix", &m_ProjMatrix)) ||
		FAILED(m_pShader->Begin(ETOUI(ePass))) ||
		FAILED(m_pVIBuffer->Bind_Resources()) ||
		FAILED(m_pVIBuffer->Render()))
	{
		hResult = E_FAIL;
	}

	/* 바인딩·draw가 실패해도 render target의 시작·종료 상태를 맞춘다. */
	if (FAILED(CGameInstance::Get().End_MRT()))
		hResult = E_FAIL;

	return hResult;
}

/* portrait는 SceneHDR을 직접 읽어 별도로 resolve한다. bloom·재질 debug를 제외하고 배경을 투명하게 남기는 pass를 사용한다. */
HRESULT CRenderer::Render_Final(bool_t bPortrait, const DISPLAY_PREVIEW_SETTINGS* displayPreview)
{
    // 월드 draw의 지역 복사본만 조정한다. 잘못된 후보와 초상화는 원래 장면으로 렌더한다.
    const bool preview = !bPortrait && displayPreview && displayPreview->IsValid();
    const auto& quality = m_RenderQualitySettings;
    float exposure = quality.fExposure;
    float4_t bloomTint = quality.vBloomTint;
    uint32_t displayEnabled = preview ? 1u : 0u;
    ComPtr<ID3D11ShaderResourceView> adaptedEV;
    if (!bPortrait)
    {
        if (preview && displayPreview->AutoExposure)
        {
            if (!m_DisplayMeter) m_DisplayMeter = std::make_unique<CDisplayExposureMeter>();
            m_DisplayMeterStatus = m_DisplayMeter->Update(m_pDevice.Get(), m_pContext.Get(),
                m_pScenePostSRVs[m_iScenePostFinalTarget].Get(), *displayPreview, m_fDisplayDeltaSeconds);
            if (SUCCEEDED(m_DisplayMeterStatus))
            {
                adaptedEV = m_DisplayMeter->Exposure();
                displayEnabled |= 2u;
            }
        }
        else
        {
            m_DisplayMeter.reset();
            m_DisplayMeterStatus = S_FALSE;
        }
    }
    if (FAILED(m_pShader->Bind_Texture("g_DisplayAdaptedEV", adaptedEV))) return E_FAIL;
    if (FAILED(m_pShader->Bind_RawValue("g_iDisplayPreview", &displayEnabled, sizeof(displayEnabled)))) return E_FAIL;
    if (preview)
    {
        const auto& look = *displayPreview;
        exposure *= std::exp2(look.ExposureEV);
        bloomTint.x *= look.BloomGain;
        bloomTint.y *= look.BloomGain;
        bloomTint.z *= look.BloomGain;
        const float4_t grading{look.Shadows, look.Highlights, look.Contrast, look.Saturation};
        const float4_t lens{look.Sharpening, look.ChromaticPixels, look.Vignette, look.FilmGrain};
        const float2_t highlightsAndTime{look.HighlightSaturation, m_fPresentationClock};
        if (FAILED(m_pShader->Bind_RawValue("g_vDisplayGrade", &grading, sizeof(grading))) ||
            FAILED(m_pShader->Bind_RawValue("g_vDisplayLens", &lens, sizeof(lens))) ||
            FAILED(m_pShader->Bind_RawValue("g_vDisplayHighlightTime", &highlightsAndTime, sizeof(highlightsAndTime))))
            return E_FAIL;
    }
	const uint32_t portrait = bPortrait ? 1u : 0u;
	if (FAILED(m_pShader->Bind_RawValue("g_iPortraitCapture", &portrait, sizeof(portrait)))) return E_FAIL;
	const uint32_t materialView = bPortrait ? 0u :
		static_cast<uint32_t>(m_MaterialRenderSettings.eDebugView);
	if (FAILED(CGameInstance::Get().Bind_RT_SRV(TEXT("Target_Shade"), m_pShader, "g_ShadeTexture"))) return E_FAIL;
	if (FAILED(m_pShader->Bind_RawValue("g_MaterialDebugView", &materialView, sizeof(materialView))) ||
		FAILED(CGameInstance::Get().Bind_RT_SRV(TEXT("Target_Diffuse"), m_pShader, "g_DiffuseTexture")) ||
		FAILED(CGameInstance::Get().Bind_RT_SRV(TEXT("Target_Normal"), m_pShader, "g_NormalTexture")) ||
		FAILED(CGameInstance::Get().Bind_RT_SRV(TEXT("Target_Depth"), m_pShader, "g_DepthTexture")) ||
        FAILED(CGameInstance::Get().Bind_RT_SRV(TEXT("Target_CharacterSurface"), m_pShader, "g_CharacterSurfaceTexture")) ||
        FAILED(CGameInstance::Get().Bind_RT_SRV(TEXT("Target_CharacterGeometry"), m_pShader, "g_CharacterGeometryTexture")) ||
		FAILED(CGameInstance::Get().Bind_RT_SRV(TEXT("Target_Specular"), m_pShader, "g_SpecularTexture")))
		return E_FAIL;
	const uint32_t iBloomEnabled =
		!bPortrait && m_RenderQualitySettings.bBloomEnabled ? 1u : 0u;
	const uint32_t iFXAAEnabled =
		m_RenderQualitySettings.bFXAAEnabled ? 1u : 0u;
	const float2_t vInverseSceneSize = {
		1.f / static_cast<f32_t>((max)(1u, m_iScenePostWidth)),
		1.f / static_cast<f32_t>((max)(1u, m_iScenePostHeight)) };

	const auto& source = m_RenderQualitySettings.SourcePostProcess;
	const int32_t sourceEnabled = source.bEnabled ? 1 : 0;
	const float4_t sourceCurve = PackSourceToneCurve(source);
	if (FAILED(m_pShader->Bind_RawValue("g_iSourcePostProcessEnabled", &sourceEnabled, sizeof(sourceEnabled))) ||
		FAILED(m_pShader->Bind_RawValue("g_vSourceToneCurve", &sourceCurve, sizeof(sourceCurve))) ||
		FAILED(m_pShader->Bind_RawValue("g_fSourceToneToe", &source.fToneToe, sizeof(source.fToneToe))) ||
		FAILED(m_pShader->Bind_Texture("g_SourceGradingLut", m_pSourceGradingLut))) return E_FAIL;

	if (FAILED(bPortrait ?
			CGameInstance::Get().Bind_RT_SRV(TEXT("Target_SceneHDR"),
				m_pShader, "g_SceneHDRTexture") :
			m_pShader->Bind_Texture("g_SceneHDRTexture",
				m_pScenePostSRVs[m_iScenePostFinalTarget])))
		return E_FAIL;
	if (FAILED(CGameInstance::Get().Bind_RT_SRV(TEXT("Target_BloomResult"), m_pShader, "g_BloomTexture")))
		return E_FAIL;
	if (FAILED(m_pShader->Bind_RawValue(
			"g_iBloomEnabled", &iBloomEnabled, sizeof(iBloomEnabled))) ||
		FAILED(m_pShader->Bind_RawValue(
			"g_fToneMapExposure", &exposure, sizeof(exposure))) ||
		FAILED(m_pShader->Bind_RawValue(
			"g_fToneMapWhitePoint", &m_RenderQualitySettings.fWhitePoint,
			sizeof(m_RenderQualitySettings.fWhitePoint))) ||
		FAILED(m_pShader->Bind_RawValue(
			"g_fToneMapGamma", &m_RenderQualitySettings.fGamma,
			sizeof(m_RenderQualitySettings.fGamma))) ||
		FAILED(m_pShader->Bind_RawValue(
			"g_vSceneBloomTint", &bloomTint, sizeof(bloomTint))) ||
		FAILED(m_pShader->Bind_RawValue(
			"g_fSceneDesaturation", &m_RenderQualitySettings.fSceneDesaturation,
			sizeof(m_RenderQualitySettings.fSceneDesaturation))) ||
		FAILED(m_pShader->Bind_RawValue(
			"g_iColorFilterType", &m_RenderQualitySettings.iColorFilterType,
			sizeof(m_RenderQualitySettings.iColorFilterType))) ||
		FAILED(m_pShader->Bind_RawValue(
			"g_fColorFilterStrength", &m_RenderQualitySettings.fColorFilterStrength,
			sizeof(m_RenderQualitySettings.fColorFilterStrength))) ||
		FAILED(m_pShader->Bind_RawValue(
			"g_iFXAAEnabled", &iFXAAEnabled, sizeof(iFXAAEnabled))) ||
		FAILED(m_pShader->Bind_RawValue(
			"g_fFXAASubpixel", &m_RenderQualitySettings.fFXAASubpixel,
			sizeof(m_RenderQualitySettings.fFXAASubpixel))) ||
		FAILED(m_pShader->Bind_RawValue(
			"g_fFXAAEdgeThreshold", &m_RenderQualitySettings.fFXAAEdgeThreshold,
			sizeof(m_RenderQualitySettings.fFXAAEdgeThreshold))) ||
		FAILED(m_pShader->Bind_RawValue(
			"g_fFXAAEdgeThresholdMin", &m_RenderQualitySettings.fFXAAEdgeThresholdMin,
			sizeof(m_RenderQualitySettings.fFXAAEdgeThresholdMin))) ||
		FAILED(m_pShader->Bind_RawValue(
			"g_vInverseSceneSize", &vInverseSceneSize,
			sizeof(vInverseSceneSize))))
	{
		return E_FAIL;
	}

	if (FAILED(m_pShader->Bind_Matrix("g_WorldMatrix", &m_WorldMatrix)))
		return E_FAIL;
	if (FAILED(m_pShader->Bind_Matrix("g_ViewMatrix", &m_ViewMatrix)))
		return E_FAIL;
	if (FAILED(m_pShader->Bind_Matrix("g_ProjMatrix", &m_ProjMatrix)))
		return E_FAIL;

	if (FAILED(m_pShader->Begin(ETOUI(bPortrait ?
			DEFERRED::PORTRAIT_RESOLVE : DEFERRED::FINAL))))
		return E_FAIL;

	if (FAILED(m_pVIBuffer->Bind_Resources()))
		return E_FAIL;

	if (FAILED(m_pVIBuffer->Render()))
		return E_FAIL;

	return S_OK;
}

HRESULT CRenderer::Render_UI()
{
	/* UI는 Get_UISortLayer 순서로 그리고 같은 layer에서는 제출 순서를 유지한다. 렌더 스레드가 static scratch를 프레임마다 재사용한다. */
	static std::vector<CGameObject*> SortedUIObjects;
	SortedUIObjects.clear();
	SortedUIObjects.reserve(m_RenderObjects[ETOUI(RENDERGROUP::UI)].size());
	for (size_t renderIndex = 0; renderIndex < m_RenderObjects[ETOUI(RENDERGROUP::UI)].size(); ++renderIndex)
	{
		CGameObject* const pRenderObject = m_RenderObjects[ETOUI(RENDERGROUP::UI)][renderIndex].get();
		if (nullptr != pRenderObject)
			SortedUIObjects.push_back(pRenderObject);
	}
	std::stable_sort(SortedUIObjects.begin(), SortedUIObjects.end(),
		[](const CGameObject* pLeft, const CGameObject* pRight)
		{
			return pLeft->Get_UISortLayer() < pRight->Get_UISortLayer();
		});
	for (CGameObject* const pRenderObject : SortedUIObjects)
		pRenderObject->Render_Group(RENDERGROUP::UI);

	m_RenderObjects[ETOUI(RENDERGROUP::UI)].clear();

	return S_OK;
}

HRESULT CRenderer::Capture_PickingDepth()
{
	m_bPickingDepthCaptured = false;
	if (m_RenderObjects[ETOUI(RENDERGROUP::PICKING)].empty())
		return S_OK;

	ScopedSourceLutState restore(m_pContext.Get());
	if (!restore.depth)
		return E_FAIL;
	ComPtr<ID3D11Resource> resource;
	restore.depth->GetResource(resource.GetAddressOf());
	ComPtr<ID3D11Texture2D> texture;
	HRESULT result = resource.As(&texture);
	if (FAILED(result))
		return result;
	D3D11_TEXTURE2D_DESC desc{};
	texture->GetDesc(&desc);
	desc.Usage = D3D11_USAGE_DEFAULT;
	desc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
	desc.CPUAccessFlags = 0u;
	desc.MiscFlags = 0u;
	D3D11_DEPTH_STENCIL_VIEW_DESC viewDesc{};
	restore.depth->GetDesc(&viewDesc);
	if (!m_pPickingDepthTexture || !m_pPickingDSV ||
		std::memcmp(&desc, &m_PickingDepthDesc, sizeof(desc)) != 0 ||
		std::memcmp(&viewDesc, &m_PickingDSVDesc, sizeof(viewDesc)) != 0)
	{
		ComPtr<ID3D11Texture2D> stagedTexture;
		ComPtr<ID3D11DepthStencilView> stagedView;
		result = m_pDevice->CreateTexture2D(&desc, nullptr, stagedTexture.GetAddressOf());
		if (SUCCEEDED(result))
			result = m_pDevice->CreateDepthStencilView(stagedTexture.Get(), &viewDesc,
				stagedView.GetAddressOf());
		if (FAILED(result))
			return result;
		m_pPickingDepthTexture = std::move(stagedTexture);
		m_pPickingDSV = std::move(stagedView);
		m_PickingDepthDesc = desc;
		m_PickingDSVDesc = viewDesc;
	}

	ID3D11ShaderResourceView* empty[D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT]{};
	m_pContext->PSSetShaderResources(0u, D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT, empty);
	m_pContext->OMSetRenderTargets(0u, nullptr, nullptr);
	m_pContext->CopyResource(m_pPickingDepthTexture.Get(), texture.Get());
	m_bPickingDepthCaptured = true;
	return S_OK;
}

HRESULT CRenderer::Render_Picking()
{
	auto& objects = m_RenderObjects[ETOUI(RENDERGROUP::PICKING)];
	if (objects.empty())
		return S_OK;

	const auto source = CGameInstance::Get().Get_RT_SRV(TEXT("Target_PickPos"));
	if (!source)
		return E_FAIL;
	ComPtr<ID3D11Resource> resource;
	source->GetResource(resource.GetAddressOf());
	ComPtr<ID3D11Texture2D> texture;
	HRESULT result = resource.As(&texture);
	if (FAILED(result))
		return result;
	D3D11_TEXTURE2D_DESC targetDesc{};
	texture->GetDesc(&targetDesc);
	if (texture.Get() != m_pPickingTexture.Get() || !m_pPickingRTV)
	{
		ComPtr<ID3D11RenderTargetView> view;
		result = m_pDevice->CreateRenderTargetView(texture.Get(), nullptr, view.GetAddressOf());
		if (FAILED(result))
			return result;
		m_pPickingTexture = texture;
		m_pPickingRTV = std::move(view);
	}

	if (!m_bPickingDepthCaptured || !m_pPickingDSV ||
		m_PickingDepthDesc.Width != targetDesc.Width ||
		m_PickingDepthDesc.Height != targetDesc.Height ||
		m_PickingDepthDesc.SampleDesc.Count != targetDesc.SampleDesc.Count ||
		m_PickingDepthDesc.SampleDesc.Quality != targetDesc.SampleDesc.Quality)
		return E_FAIL;

	ScopedSourceLutState restore(m_pContext.Get());
	// Begin_MRT clears every attached target, which would erase opaque picks.
	// The opaque-depth snapshot excludes later UI/effects; writes to this private
	// DSV resolve the nearest receiver without changing the visual scene's depth.
	ID3D11ShaderResourceView* empty[D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT]{};
	m_pContext->PSSetShaderResources(0u, D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT, empty);
	ID3D11RenderTargetView* target = m_pPickingRTV.Get();
	m_pContext->OMSetRenderTargets(1u, &target, m_pPickingDSV.Get());
	SetUp_ViewportDesc(targetDesc.Width, targetDesc.Height);
	for (const auto& object : objects)
	{
		if (!object)
			continue;
		result = object->Render_Group(RENDERGROUP::PICKING);
		if (FAILED(result))
			return result; // Draw's FailFrame clears every queue after state restoration.
	}
	objects.clear();
	m_bPickingDepthCaptured = false;
	return S_OK;
}

HRESULT CRenderer::Ready_SourceLightMask(uint32_t width, uint32_t height)
{
    if (width == 0u || height == 0u) return S_FALSE;
    if (width == m_iSourceLightMaskFailedWidth && height == m_iSourceLightMaskFailedHeight)
        return S_FALSE;
    if (m_pSourceLightMaskDSV && width == m_iSourceLightMaskWidth && height == m_iSourceLightMaskHeight)
        return S_OK;
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = width;
    desc.Height = height;
    desc.MipLevels = desc.ArraySize = 1u;
    desc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    desc.SampleDesc.Count = 1u;
    desc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<ID3D11DepthStencilView> depth;
    HRESULT result = m_pDevice->CreateTexture2D(&desc, nullptr, texture.GetAddressOf());
    if (SUCCEEDED(result)) result = m_pDevice->CreateDepthStencilView(texture.Get(), nullptr, depth.GetAddressOf());
    if (FAILED(result))
    {
        m_iSourceLightMaskFailedWidth = width;
        m_iSourceLightMaskFailedHeight = height;
        WriteRendererFailure("SourceLightMask_ResourceFallback", result);
        return S_FALSE;
    }
    m_pSourceLightMaskDSV = std::move(depth);
    m_iSourceLightMaskWidth = width;
    m_iSourceLightMaskHeight = height;
    return S_OK;
}

HRESULT CRenderer::Ready_Shadow_Resources()
{
	D3D11_TEXTURE2D_DESC TextureDesc{};
	TextureDesc.Width = m_iShadowMapSize;
	TextureDesc.Height = m_iShadowMapSize;
	TextureDesc.MipLevels = 1;
	TextureDesc.ArraySize = 1;
	TextureDesc.Format = DXGI_FORMAT_R32_TYPELESS;
	TextureDesc.SampleDesc.Count = 1;
	TextureDesc.Usage = D3D11_USAGE_DEFAULT;
	TextureDesc.BindFlags =
		D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;

	ComPtr<ID3D11Texture2D> pStagedTexture;
	if (FAILED(m_pDevice->CreateTexture2D(
		&TextureDesc, nullptr, pStagedTexture.GetAddressOf())))
		return E_FAIL;

	D3D11_DEPTH_STENCIL_VIEW_DESC DSVDesc{};
	DSVDesc.Format = DXGI_FORMAT_D32_FLOAT;
	DSVDesc.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
	DSVDesc.Texture2D.MipSlice = 0;
	ComPtr<ID3D11DepthStencilView> pStagedDSV;
	if (FAILED(m_pDevice->CreateDepthStencilView(
		pStagedTexture.Get(), &DSVDesc, pStagedDSV.GetAddressOf())))
		return E_FAIL;

	D3D11_SHADER_RESOURCE_VIEW_DESC SRVDesc{};
	SRVDesc.Format = DXGI_FORMAT_R32_FLOAT;
	SRVDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
	SRVDesc.Texture2D.MostDetailedMip = 0;
	SRVDesc.Texture2D.MipLevels = 1;
	ComPtr<ID3D11ShaderResourceView> pStagedSRV;
	if (FAILED(m_pDevice->CreateShaderResourceView(
		pStagedTexture.Get(), &SRVDesc, pStagedSRV.GetAddressOf())))
	{
		return E_FAIL;
	}

	m_pShadowDepthTexture = std::move(pStagedTexture);
	m_pShadowDSV = std::move(pStagedDSV);
	m_pShadowSRV = std::move(pStagedSRV);
    m_bStaticShadowCacheValid = false;
    m_StaticShadowCasters.clear();
    m_CandidateStaticShadowCasters.clear();
    m_pStaticShadowDepthTexture.Reset();
    m_pStaticShadowSRV.Reset();
    // 정적 cache로 이동하는 occluder와 RNM에 이미 구운 그림자를 구분한다. 조회 실패 시 일반 그림자 경로를 유지한다.
    TextureDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    if (SUCCEEDED(m_pDevice->CreateTexture2D(&TextureDesc, nullptr,
        m_pStaticShadowDepthTexture.GetAddressOf())))
        (void)m_pDevice->CreateShaderResourceView(m_pStaticShadowDepthTexture.Get(),
            &SRVDesc, m_pStaticShadowSRV.GetAddressOf());
	return S_OK;
}

HRESULT CRenderer::Ready_Bloom_DSV()
{
	ComPtr<ID3D11Texture2D> pDepthStencilTexture = { nullptr };

	D3D11_TEXTURE2D_DESC TextureDesc{};
	TextureDesc.Width = m_iBloomWidth;
	TextureDesc.Height = m_iBloomHeight;
	TextureDesc.MipLevels = 1;
	TextureDesc.ArraySize = 1;
	TextureDesc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
	TextureDesc.SampleDesc.Count = 1;
	TextureDesc.Usage = D3D11_USAGE_DEFAULT;
	TextureDesc.BindFlags = D3D11_BIND_DEPTH_STENCIL;

	if (FAILED(m_pDevice->CreateTexture2D(
		&TextureDesc, nullptr, pDepthStencilTexture.GetAddressOf())))
	{
		return E_FAIL;
	}

	if (FAILED(m_pDevice->CreateDepthStencilView(
		pDepthStencilTexture.Get(), nullptr, m_pBloomDSV.GetAddressOf())))
	{
		return E_FAIL;
	}

	return S_OK;
}

HRESULT CRenderer::Ready_SSAO_DSV()
{
	ComPtr<ID3D11Texture2D> pDepthStencilTexture = { nullptr };

	D3D11_TEXTURE2D_DESC TextureDesc{};
	TextureDesc.Width = m_iSSAOWidth;
	TextureDesc.Height = m_iSSAOHeight;
	TextureDesc.MipLevels = 1;
	TextureDesc.ArraySize = 1;
	TextureDesc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
	TextureDesc.SampleDesc.Count = 1;
	TextureDesc.Usage = D3D11_USAGE_DEFAULT;
	TextureDesc.BindFlags = D3D11_BIND_DEPTH_STENCIL;

	if (FAILED(m_pDevice->CreateTexture2D(
		&TextureDesc, nullptr, pDepthStencilTexture.GetAddressOf())))
	{
		return E_FAIL;
	}

	if (FAILED(m_pDevice->CreateDepthStencilView(
		pDepthStencilTexture.Get(), nullptr, m_pSSAODSV.GetAddressOf())))
	{
		return E_FAIL;
	}

	return S_OK;
}

HRESULT CRenderer::Ready_ScenePostTargets(
	const uint32_t iWidth, const uint32_t iHeight)
{
	if (0u == iWidth || 0u == iHeight)
		return E_FAIL;
	if (m_iScenePostWidth == iWidth && m_iScenePostHeight == iHeight &&
		nullptr != m_pScenePostTextures[0] &&
		nullptr != m_pScenePostTextures[1] &&
		nullptr != m_pScenePostRTVs[0] &&
		nullptr != m_pScenePostRTVs[1] &&
		nullptr != m_pScenePostSRVs[0] &&
		nullptr != m_pScenePostSRVs[1] &&
		nullptr != m_pSceneBloomPostSRVs[0] && nullptr != m_pSceneBloomPostSRVs[1])
	{
		return S_OK;
	}

	ComPtr<ID3D11Texture2D> StagedTextures[2];
	ComPtr<ID3D11RenderTargetView> StagedRTVs[2];
	ComPtr<ID3D11ShaderResourceView> StagedSRVs[2];
	ComPtr<ID3D11Texture2D> StagedBloomTextures[2];
	ComPtr<ID3D11RenderTargetView> StagedBloomRTVs[2];
	ComPtr<ID3D11ShaderResourceView> StagedBloomSRVs[2];
	D3D11_TEXTURE2D_DESC TextureDesc{};
	TextureDesc.Width = iWidth;
	TextureDesc.Height = iHeight;
	TextureDesc.MipLevels = 1u;
	TextureDesc.ArraySize = 1u;
	TextureDesc.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
	TextureDesc.SampleDesc.Count = 1u;
	TextureDesc.Usage = D3D11_USAGE_DEFAULT;
	TextureDesc.BindFlags =
		D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
	for (size_t iTarget = 0u; iTarget < 2u; ++iTarget)
	{
		if (FAILED(m_pDevice->CreateTexture2D(
				&TextureDesc, nullptr,
				StagedTextures[iTarget].GetAddressOf())) ||
			FAILED(m_pDevice->CreateRenderTargetView(
				StagedTextures[iTarget].Get(), nullptr,
				StagedRTVs[iTarget].GetAddressOf())) ||
			FAILED(m_pDevice->CreateShaderResourceView(
				StagedTextures[iTarget].Get(), nullptr,
				StagedSRVs[iTarget].GetAddressOf())) ||
			FAILED(m_pDevice->CreateTexture2D(&TextureDesc, nullptr, StagedBloomTextures[iTarget].GetAddressOf())) ||
			FAILED(m_pDevice->CreateRenderTargetView(StagedBloomTextures[iTarget].Get(), nullptr, StagedBloomRTVs[iTarget].GetAddressOf())) ||
			FAILED(m_pDevice->CreateShaderResourceView(StagedBloomTextures[iTarget].Get(), nullptr, StagedBloomSRVs[iTarget].GetAddressOf())))
		{
			return E_FAIL;
		}
	}

	for (size_t iTarget = 0u; iTarget < 2u; ++iTarget)
	{
		m_pScenePostTextures[iTarget] = std::move(StagedTextures[iTarget]);
		m_pScenePostRTVs[iTarget] = std::move(StagedRTVs[iTarget]);
		m_pScenePostSRVs[iTarget] = std::move(StagedSRVs[iTarget]);
		m_pSceneBloomPostRTVs[iTarget] = std::move(StagedBloomRTVs[iTarget]);
		m_pSceneBloomPostSRVs[iTarget] = std::move(StagedBloomSRVs[iTarget]);
	}
	m_iScenePostWidth = iWidth;
	m_iScenePostHeight = iHeight;
	m_iScenePostFinalTarget = 0u;
	XMStoreFloat4x4(&m_WorldMatrix,
		XMMatrixScaling(static_cast<f32_t>(iWidth),
			static_cast<f32_t>(iHeight), 1.f));
	XMStoreFloat4x4(&m_ProjMatrix,
		XMMatrixOrthographicLH(static_cast<f32_t>(iWidth),
			static_cast<f32_t>(iHeight), 0.f, 1.f));
	return S_OK;
}

void CRenderer::SetUp_ViewportDesc(uint32_t iWidth, uint32_t iHeight)
{
	D3D11_VIEWPORT			ViewPortDesc;
	ZeroMemory(&ViewPortDesc, sizeof(D3D11_VIEWPORT));
	ViewPortDesc.TopLeftX = 0;
	ViewPortDesc.TopLeftY = 0;
	ViewPortDesc.Width = static_cast<f32_t>(iWidth);
	ViewPortDesc.Height = static_cast<f32_t>(iHeight);
	ViewPortDesc.MinDepth = 0.f;
	ViewPortDesc.MaxDepth = 1.f;

	m_pContext->RSSetViewports(1, &ViewPortDesc);
}


HRESULT CRenderer::Render_Debug()
{
	if (m_DebugComponent.empty())
		return S_OK;
	for (auto& pDebugComponent : m_DebugComponent)
	{
		if (nullptr != pDebugComponent)
			pDebugComponent->Render();
	}
	m_DebugComponent.clear();

	if (FAILED(m_pShader->Bind_Matrix("g_ViewMatrix", &m_ViewMatrix)))
		return E_FAIL;
	if (FAILED(m_pShader->Bind_Matrix("g_ProjMatrix", &m_ProjMatrix)))
		return E_FAIL;

	if (FAILED(m_pVIBuffer->Bind_Resources()))
		return E_FAIL;

	//if (FAILED(CGameInstance::Get().Render_MRT(TEXT("MRT_GameObject"), m_pShader, m_pVIBuffer)))
	//	return E_FAIL;

	//if (FAILED(CGameInstance::Get().Render_MRT(TEXT("MRT_LightAcc"), m_pShader, m_pVIBuffer)))
	//	return E_FAIL;

	return S_OK;
}


unique_ptr<CRenderer> CRenderer::Create(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext)
{
	auto pInstance = unique_ptr<CRenderer>(new CRenderer(pDevice, pContext));

	if (FAILED(pInstance->Initialize()))
	{
		MSG_BOX("Failed to Created : CRenderer");
		return nullptr;
	}

	return pInstance;
}

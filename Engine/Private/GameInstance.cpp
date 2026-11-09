#include "Input_Device.h" // Load DirectInput before Engine::POINT enters global lookup.
#include "GameInstance.h"
#include "Engine_InitTypes.h"
#include "Engine_RenderTypes.h"

#include "Shadow.h"
#include "Picking.h"
#include "Frustum.h"
#include "Renderer.h"
#include "PipeLine.h"
#include "Font_Manager.h"
#ifdef _WIN64
#include "Sound/Sound_Manager.h"
#endif
#include "Light_Manager.h"
#include "Timer_Manager.h"
#include "Level_Manager.h"
#include "Target_Manager.h"
#include "Object_Manager.h"
#include "Graphic_Device.h"
#include "LiveFrameInputs.h"
#include "Prototype_Manager.h"
#include "Profiler.h"
#include "Physics_Manager.h"

#include <atomic>
#include <chrono>

namespace
{
	std::atomic_bool g_isNonInteractiveErrorMode = false;
}

void Engine::Set_NonInteractiveErrorMode(const bool isEnabled)
{
	g_isNonInteractiveErrorMode.store(isEnabled, std::memory_order_release);
}

bool Engine::Is_NonInteractiveErrorMode()
{
	return g_isNonInteractiveErrorMode.load(std::memory_order_acquire);
}

int Engine::Show_EngineMessage(const wchar_t* pMessage)
{
	const wchar_t* pResolvedMessage = nullptr != pMessage ? pMessage : L"Engine error";

	if (Is_NonInteractiveErrorMode())
	{
		OutputDebugStringW(pResolvedMessage);
		OutputDebugStringW(L"\n");
		return IDOK;
	}

	return MessageBoxW(nullptr, pResolvedMessage, L"System Message", MB_OK);
}

CGameInstance::CGameInstance()
{
}

CGameInstance::~CGameInstance()
{
}

// Client 초기화가 서비스 생성을 요청한다. 실패하면 부분 생성 서비스와 출력 장치 참조를 함께 정리한다.
HRESULT CGameInstance::Initialize_Engine(const ENGINE_DESC& EngineDesc,
	ComPtr<ID3D11Device>& pOutDevice, ComPtr<ID3D11DeviceContext>& pOutContext)
{
	Set_NonInteractiveErrorMode(EngineDesc.bNonInteractiveErrors);
	pOutDevice.Reset();
	pOutContext.Reset();
	Release_Engine();

	const auto FailInitialization = [this, &pOutDevice, &pOutContext](
		const HRESULT hResult) -> HRESULT
	{
		Release_Engine();
		pOutDevice.Reset();
		pOutContext.Reset();
		return FAILED(hResult) ? hResult : E_FAIL;
	};

	//viewport 
	m_vViewportDesc = float2_t(EngineDesc.iWinSizeX, EngineDesc.iWinSizeY);

	m_pGraphic_Device = CGraphic_Device::Create(EngineDesc.hWnd, EngineDesc.eWinMode,
		EngineDesc.eDriverType, EngineDesc.iWinSizeX, EngineDesc.iWinSizeY,
		pOutDevice, pOutContext);
	if (nullptr == m_pGraphic_Device)
		return FailInitialization(E_FAIL);

	m_pInput_Device = CInput_Device::Create(EngineDesc.hInstance, EngineDesc.hWnd);
	if (nullptr == m_pInput_Device)
		return FailInitialization(E_FAIL);

#ifdef _WIN64
	m_pSound_Manager = CSound_Manager::Create();
	if (nullptr == m_pSound_Manager)
		return FailInitialization(E_FAIL);
#endif

	m_pTarget_Manager = CTarget_Manager::Create(pOutDevice, pOutContext);
	if (nullptr == m_pTarget_Manager)
		return FailInitialization(E_FAIL);

	m_pRenderer = CRenderer::Create(pOutDevice, pOutContext);
	if (nullptr == m_pRenderer)
		return FailInitialization(E_FAIL);

	m_pTimer_Manager = CTimer_Manager::Create();
	if (nullptr == m_pTimer_Manager)
		return FailInitialization(E_FAIL);

	m_pPrototype_Manager = CPrototype_Manager::Create(EngineDesc.iNumLevels);
	if (nullptr == m_pPrototype_Manager)
		return FailInitialization(E_FAIL);

	m_pObject_Manager = CObject_Manager::Create(EngineDesc.iNumLevels);
	if (nullptr == m_pObject_Manager)
		return FailInitialization(E_FAIL);

	m_pLevel_Manager = CLevel_Manager::Create();
	if (nullptr == m_pLevel_Manager)
		return FailInitialization(E_FAIL);

	m_pPipeLine = CPipeLine::Create();
	if (nullptr == m_pPipeLine)
		return FailInitialization(E_FAIL);

	m_pLight_Manager = CLight_Manager::Create();
	if (nullptr == m_pLight_Manager)
		return FailInitialization(E_FAIL);

	m_pFont_Manager = CFont_Manager::Create(pOutDevice, pOutContext);
	if (nullptr == m_pFont_Manager)
		return FailInitialization(E_FAIL);

	m_pPicking = CPicking::Create(pOutDevice, pOutContext, EngineDesc.hWnd);
	if (nullptr == m_pPicking)
		return FailInitialization(E_FAIL);

	m_pShadow = CShadow::Create();
	if (nullptr == m_pShadow)
		return FailInitialization(E_FAIL);

	m_pFrustum = CFrustum::Create();
	if (nullptr == m_pFrustum)
		return FailInitialization(E_FAIL);

	m_pPhysics_Manager = CPhysics_Manager::Create(EngineDesc.iNumLevels);
	if (nullptr == m_pPhysics_Manager)
		return FailInitialization(E_FAIL);

	m_pProfiler = std::make_unique<CProfiler>();
	const HRESULT hProfilerResult =
		m_pProfiler->Initialize(pOutDevice, pOutContext);
	if (FAILED(hProfilerResult))
		return FailInitialization(hProfilerResult);

	return S_OK;
}

HRESULT CGameInstance::Resize_Viewport(uint32_t width, uint32_t height)
{
    if (!m_pGraphic_Device || !m_pTarget_Manager || !m_pRenderer || width == 0u || height == 0u ||
        width > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION || height > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION)
        return E_INVALIDARG;
    if (m_vViewportDesc.x == static_cast<f32_t>(width) && m_vViewportDesc.y == static_cast<f32_t>(height))
    {
        m_pTarget_Manager->Release_OutputReferences();
        return m_pGraphic_Device->Resize_BackBuffer(width, height);
    }
    try
    {
        CRenderer::VIEWPORT_RESIZE_STATE staged;
        HRESULT result = m_pRenderer->Stage_ViewportResize(width, height, *m_pTarget_Manager, staged);
        if (FAILED(result)) return result;
        m_pTarget_Manager->Release_OutputReferences();
        result = m_pGraphic_Device->Resize_BackBuffer(width, height);
        if (FAILED(result)) return result;
        // GPU 자원 준비가 모두 성공한 뒤 새 크기를 한 번에 공개한다.
        m_pRenderer->Commit_ViewportResize(*m_pTarget_Manager, staged);
        m_vViewportDesc = float2_t(static_cast<f32_t>(width), static_cast<f32_t>(height));
        return S_OK;
    }
    catch (const std::bad_alloc&)
    {
        return E_OUTOFMEMORY;
    }
}

HRESULT CGameInstance::Set_FullscreenMode(bool fullscreen, uint32_t width, uint32_t height)
{
    return m_pGraphic_Device ? m_pGraphic_Device->Set_FullscreenMode(fullscreen, width, height) : E_FAIL;
}

void CGameInstance::Update_Engine(f32_t fTimeDelta)
{
	/* Renderer의 안개 시계를 프레임마다 한 번 갱신해 각 화면 pass가 같은 시간을 사용한다. */
	m_pRenderer->Advance_PresentationClock(fTimeDelta);

	CProfiler* const pProfiler = m_pProfiler.get();
	{
		CProfilerScope scope(pProfiler, "Engine.Input.Update");
		m_pInput_Device->Update();
	}
#ifdef _WIN64
	{
		CProfilerScope scope(pProfiler, "Engine.Sound.Update");
		m_pSound_Manager->Update();
	}
#endif
	{
		CProfilerScope scope(pProfiler, "Engine.PriorityUpdate");
		m_pObject_Manager->Priority_Update(fTimeDelta);
	}

	{
		CProfilerScope scope(pProfiler, "Engine.Camera.Update");
		Refresh_CameraState();
	}

	{
		CProfilerScope scope(pProfiler, "Engine.ObjectUpdate");
		m_pObject_Manager->Update(fTimeDelta);
	}
	{
		CProfilerScope scope(pProfiler, "Engine.Physics");
		m_pPhysics_Manager->Update(fTimeDelta);
	}
	{
		CProfilerScope scope(pProfiler, "Engine.PostPhysicsUpdate");
		m_pObject_Manager->Post_Physics_Update(fTimeDelta);
	}

	/* Level의 확정 Transform·추적 카메라를 먼저 갱신한 뒤 렌더 제출과 frustum 판정을 수행한다. */
	{
		CProfilerScope scope(pProfiler, "Engine.LevelUpdate");
		m_pLevel_Manager->Update(fTimeDelta);
	}
	{
		CProfilerScope scope(pProfiler, "Engine.LateUpdate");
		m_pObject_Manager->Late_Update(fTimeDelta);
	}
}

void CGameInstance::Submit_FinalCameraObjects()
{
	m_pObject_Manager->Submit_FinalCamera();
}

void CGameInstance::Refresh_CameraState()
{
	m_pPipeLine->Update();
	m_pFrustum->Update_InWorldSpace();
}

HRESULT CGameInstance::Render_Begin(const float4_t* pClearColor)
{
    m_CountLiveWorld = false;
	if (FAILED(m_pGraphic_Device->Clear_BackBuffer_View(pClearColor)))
		return E_FAIL;

	if (FAILED(m_pGraphic_Device->Clear_DepthStencil_View()))
		return E_FAIL;

	return S_OK;
}

HRESULT CGameInstance::Render(const bool staticOcclusionAllowed)
{
	return Render(staticOcclusionAllowed, nullptr);
}

HRESULT CGameInstance::Render(const bool staticOcclusionAllowed, const DISPLAY_PREVIEW_SETTINGS* displayPreview,
    ITemporalFrameObserver* frameObserver, const bool allowLiveGeneration)
{
    // 같은 pre-HUD 지점에서만 두 소비자를 호출한다. 일반 draw는 observer가 없어 GPU 입력을 만들지 않는다.
    class WorldFrameObserver final : public ITemporalFrameObserver
    {
    public:
        WorldFrameObserver(CLiveFrameInputs* live, CGraphic_Device* graphics,
            uint32_t multiplier, ITemporalFrameObserver* capture)
            : m_Live(live), m_Graphics(graphics), m_Multiplier(multiplier), m_Capture(capture) {}
        void Observe(const TEMPORAL_FRAME_VIEW& frame) noexcept override
        {
            if (m_Live) (void)m_Live->Stage(frame,*m_Graphics,m_Multiplier);
            if (m_Capture) m_Capture->Observe(frame);
        }
    private:
        CLiveFrameInputs* m_Live;
        CGraphic_Device* m_Graphics;
        uint32_t m_Multiplier;
        ITemporalFrameObserver* m_Capture;
    };
    auto* live = allowLiveGeneration ? m_LiveFrameInputs.get() : nullptr;
    if (!live && m_LiveFrameInputs) m_LiveFrameInputs->Invalidate();
    WorldFrameObserver observer(live,m_pGraphic_Device.get(),m_LiveXmxMultiplier,frameObserver);
    HRESULT result = m_pRenderer->Draw(staticOcclusionAllowed, displayPreview, live ? &observer : frameObserver);
    if (SUCCEEDED(result))
        result = m_pLevel_Manager->Render();
    if (FAILED(result))
    {
        // 월드가 UI/Present까지 닫히지 못하면 후보를 폐기하고 다음 성공 프레임부터 새 이력을 시작한다.
        if (live)
        {
            live->Invalidate();
            m_pGraphic_Device->Cancel_LiveXmx();
        }
        return result;
    }
    m_CountLiveWorld = live != nullptr;
    return S_OK;
}

bool CGameInstance::Supports_LiveXmx() const
{
    return m_pGraphic_Device && m_pGraphic_Device->Supports_LiveXmx();
}

HRESULT CGameInstance::Set_LiveXmxMultiplier(uint32_t multiplier)
{
    if (!multiplier || multiplier > 6) return E_INVALIDARG;
    if (multiplier == m_LiveXmxMultiplier) return S_OK;
    if (multiplier > 1 && !Supports_LiveXmx()) return DXGI_ERROR_UNSUPPORTED;
    if (multiplier > 1 && !m_LiveFrameInputs)
    {
        m_LiveFrameInputs.reset(new (std::nothrow) CLiveFrameInputs());
        if (!m_LiveFrameInputs) return E_OUTOFMEMORY;
    }
    if (m_pGraphic_Device) m_pGraphic_Device->Cancel_LiveXmx();
    if (multiplier == 1) m_LiveFrameInputs.reset();
    else m_LiveFrameInputs->Invalidate();
    Reset_LiveXmxRates();
    m_LiveXmxMultiplier = multiplier;
    return S_OK;
}

const char* CGameInstance::Get_LiveXmxStatus() const
{
    if (m_LiveFrameInputs && FAILED(m_LiveFrameInputs->LastInputResult()))
        return m_LiveFrameInputs->LastInputResult() == E_INVALIDARG ?
            "Unsupported color/depth, extent or camera. Rendering the real frame." :
            "Could not prepare or stage temporal inputs. Rendering the real frame.";
    return m_pGraphic_Device ? m_pGraphic_Device->Get_LiveXmxStatus() : "No graphics device.";
}

uint32_t CGameInstance::Get_LastLiveXmxPresentCount() const
{
    return m_pGraphic_Device ? m_pGraphic_Device->Get_LastLiveXmxPresentCount() : 0;
}

void CGameInstance::Reset_LiveXmxRates() noexcept
{
    m_LiveRateStart = 0.0;
    m_LiveRateDraws = m_LiveRatePresents = 0;
    m_LiveRenderedRate = m_LiveSubmittedRate = 0.f;
}

bool CGameInstance::Get_LiveXmxRates(float& renderedPerSecond, float& submittedPerSecond) const
{
    renderedPerSecond = m_LiveRenderedRate;
    submittedPerSecond = m_LiveSubmittedRate;
    return m_LiveRenderedRate > 0.f;
}

HRESULT CGameInstance::Render_End()
{
    const HRESULT result = m_pGraphic_Device->Present();
    if (!m_CountLiveWorld || result != S_OK)
    {
        if (m_LiveRateStart != 0.0) Reset_LiveXmxRates();
        return result;
    }
    m_CountLiveWorld = false;
    const double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    if (m_LiveRateStart == 0.0)
    {
        m_LiveRateStart = now;
        return result;
    }
    ++m_LiveRateDraws;
    m_LiveRatePresents += m_pGraphic_Device->Get_LastLiveXmxPresentCount();
    const double elapsed = now - m_LiveRateStart;
    if (elapsed >= 1.0)
    {
        m_LiveRenderedRate = static_cast<float>(m_LiveRateDraws / elapsed);
        m_LiveSubmittedRate = static_cast<float>(m_LiveRatePresents / elapsed);
        m_LiveRateStart = now;
        m_LiveRateDraws = m_LiveRatePresents = 0;
    }
    return result;
}

HRESULT CGameInstance::Clear_Resources(uint32_t iClearLevelID)
{
	if (FAILED(m_pObject_Manager->Clear(iClearLevelID)))
		return E_FAIL;

	if (FAILED(m_pPrototype_Manager->Clear(iClearLevelID)))
		return E_FAIL;

	if (FAILED(m_pPhysics_Manager->Clear(iClearLevelID)))
		return E_FAIL;

	return S_OK;
	
}

int8_t CGameInstance::Get_DIKeyState(uint8_t byKeyID)
{
	return m_pInput_Device->Get_DIKeyState(byKeyID);
}

bool_t CGameInstance::Get_DIKeyPressed(uint8_t byKeyID)
{
	return m_pInput_Device->Get_DIKeyPressed(byKeyID);
}

int8_t CGameInstance::Get_DIKeyStateRaw(uint8_t byKeyID) const
{
	return nullptr != m_pInput_Device ?
		m_pInput_Device->Get_DIKeyStateRaw(byKeyID) : 0;
}

bool_t CGameInstance::Get_DIKeyPressedRaw(uint8_t byKeyID) const
{
	return nullptr != m_pInput_Device &&
		m_pInput_Device->Get_DIKeyPressedRaw(byKeyID);
}

int8_t CGameInstance::Get_DIMouseState(DIM eMouse)
{
	return m_pInput_Device->Get_DIMouseState(eMouse);
}

int8_t CGameInstance::Get_DIMouseStateRaw(DIM eMouse) const
{
	return nullptr != m_pInput_Device ?
		m_pInput_Device->Get_DIMouseStateRaw(eMouse) : 0;
}

int32_t CGameInstance::Get_DIMouseMove(DIMM eMouseState)
{
	return m_pInput_Device->Get_DIMouseMove(eMouseState);
}

void CGameInstance::SetInputBlocked(bool_t bKeyboardBlocked, bool_t bMouseBlocked)
{
	if (nullptr != m_pInput_Device)
		m_pInput_Device->SetInputBlocked(bKeyboardBlocked, bMouseBlocked);
}

void CGameInstance::SetMouseButtonBlocked(DIM eMouse, bool_t blocked)
{
	if (nullptr != m_pInput_Device)
		m_pInput_Device->SetMouseButtonBlocked(eMouse, blocked);
}

bool_t CGameInstance::IsKeyboardInputBlocked() const
{
	return nullptr != m_pInput_Device && m_pInput_Device->IsKeyboardInputBlocked();
}

bool_t CGameInstance::IsMouseInputBlocked() const
{
	return nullptr != m_pInput_Device && m_pInput_Device->IsMouseInputBlocked();
}

#ifdef _WIN64
uint64_t CGameInstance::Play_SoundCue(const wstring_t& path, f32_t volume, uint32_t ageMs, bool_t paused, f32_t playbackRate, uint32_t endMs)
{ return m_pSound_Manager ? m_pSound_Manager->Play_SoundCue(path, volume, ageMs, paused, playbackRate, endMs) : 0u; }
bool_t CGameInstance::Get_SoundDurationMs(const wstring_t& path, uint32_t& durationMs)
{ return m_pSound_Manager && m_pSound_Manager->Get_SoundDurationMs(path, durationMs); }
bool_t CGameInstance::Is_SoundCueActive(uint64_t handle) const
{ return m_pSound_Manager && m_pSound_Manager->Is_SoundCueActive(handle); }
void CGameInstance::Pause_SoundCue(uint64_t handle, bool_t paused)
{ if (m_pSound_Manager) m_pSound_Manager->Pause_SoundCue(handle, paused); }
void CGameInstance::Set_SoundCuePlaybackRate(uint64_t handle, f32_t rate)
{ if (m_pSound_Manager) m_pSound_Manager->Set_SoundCuePlaybackRate(handle, rate); }
void CGameInstance::Seek_SoundCue(uint64_t handle, uint32_t ageMs)
{ if (m_pSound_Manager) m_pSound_Manager->Seek_SoundCue(handle, ageMs); }
bool_t CGameInstance::Synchronize_SoundCue(uint64_t handle, uint32_t ageMs, uint32_t maxDriftMs)
{ return m_pSound_Manager && m_pSound_Manager->Synchronize_SoundCue(handle, ageMs, maxDriftMs); }
void CGameInstance::Stop_SoundCue(uint64_t handle)
{ if (m_pSound_Manager) m_pSound_Manager->Stop_SoundCue(handle); }

HRESULT CGameInstance::Play_Sound(const wstring_t& strSoundFilePath, f32_t fVolume)
{
	return m_pSound_Manager->Play_Sound(strSoundFilePath, fVolume);
}

HRESULT CGameInstance::Play_Sound(const wstring_t& strSoundFilePath, f32_t fVolume, SOUND_CATEGORY eCategory)
{
    return m_pSound_Manager ? 
		m_pSound_Manager->Play_Sound(strSoundFilePath, fVolume, eCategory) : E_FAIL;
}

HRESULT CGameInstance::Prepare_Sound(const wstring_t& strSoundFilePath, bool_t bLoop)
{
    return m_pSound_Manager ? 
		m_pSound_Manager->Prepare_Sound(strSoundFilePath, bLoop) : E_FAIL;
}

HRESULT CGameInstance::Play_LoopingSound(const wstring_t& strSoundFilePath, f32_t fVolume)
{
	return nullptr != m_pSound_Manager ?
		m_pSound_Manager->Play_LoopingSound(strSoundFilePath, fVolume) : E_FAIL;
}

void CGameInstance::Stop_LoopingSound()
{
	if (nullptr != m_pSound_Manager)
		m_pSound_Manager->Stop_LoopingSound();
}

HRESULT CGameInstance::Play_Music(const wstring_t& strSoundFilePath,
	f32_t fVolume, const bool_t bLoop)
{
	return m_pSound_Manager->Play_Music(strSoundFilePath, fVolume, bLoop);
}

void CGameInstance::Stop_Music()
{
	m_pSound_Manager->Stop_Music();
}

HRESULT CGameInstance::Apply_SoundCategoryVolume(
	const SOUND_CATEGORY eCategory, const f32_t fVolume)
{
	return m_pSound_Manager->Apply_CategoryVolume(eCategory, fVolume);
}

f32_t CGameInstance::Get_SoundCategoryVolume(const SOUND_CATEGORY eCategory) const
{
	return m_pSound_Manager->Get_CategoryVolume(eCategory);
}

void CGameInstance::Set_SoundMuteOnFocusLoss(const bool_t bMute)
{
	m_pSound_Manager->Set_MuteOnFocusLoss(bMute);
}
#endif

f32_t CGameInstance::Get_TimeDelta(const wstring_t& strTimerTag)
{
	return m_pTimer_Manager->Get_TimeDelta(strTimerTag);
}

HRESULT CGameInstance::Add_Timer(const wstring_t& strTimerTag)
{
	return m_pTimer_Manager->Add_Timer(strTimerTag);
}

void CGameInstance::Update_TimeDelta(const wstring_t& strTimerTag)
{
	m_pTimer_Manager->Update_TimeDelta(strTimerTag);
}

HRESULT CGameInstance::Change_Level(uint32_t iCurrentLevelID, unique_ptr<class CLevel> pNewLevel)
{
	return m_pLevel_Manager->Change_Level(iCurrentLevelID, move(pNewLevel));
}

uint32_t CGameInstance::Get_CurrentLevelID() const
{
	return nullptr == m_pLevel_Manager ? 0u : m_pLevel_Manager->Get_CurrentLevelID();
}

HRESULT CGameInstance::Add_Prototype(uint32_t iLevelIndex, const wstring_t& strPrototypeTag, unique_ptr<class CPrototype> pPrototype)
{
	return m_pPrototype_Manager->Add_Prototype(iLevelIndex, strPrototypeTag, move(pPrototype));
}

HRESULT CGameInstance::Add_Prototypes(
	const uint32_t iLevelIndex,
	vector<pair<wstring_t, unique_ptr<CPrototype>>>&& prototypes)
{
	return m_pPrototype_Manager->Add_Prototypes(
		iLevelIndex,
		std::move(prototypes));
}

shared_ptr<CPrototype> CGameInstance::Clone_Prototype(uint32_t iLevelIndex, const wstring_t& strPrototypeTag, void* pArg)
{
	return m_pPrototype_Manager->Clone_Prototype(iLevelIndex, strPrototypeTag, pArg);
}

shared_ptr<CGameObject> CGameInstance::Get_GameObject(
	uint32_t iLevelIndex,
	const wstring_t& strLayerTag,
	uint32_t iIndex)
{
	return m_pObject_Manager->Get_GameObject(
		iLevelIndex,
		strLayerTag,
		iIndex);
}

shared_ptr<CComponent> CGameInstance::Get_Component(uint32_t iLevelIndex, const wstring_t& strLayerTag, const wstring_t& strComponentTag, uint32_t iIndex)
{
	return m_pObject_Manager->Get_Component(iLevelIndex, strLayerTag, strComponentTag, iIndex);
}

shared_ptr<CComponent> CGameInstance::Get_Component(uint32_t iLevelIndex, const wstring_t& strLayerTag, const wstring_t& strPartTag, const wstring_t& strComponentTag, uint32_t iIndex)
{
	return m_pObject_Manager->Get_Component(iLevelIndex, strLayerTag, strPartTag, strComponentTag, iIndex);
}

HRESULT CGameInstance::Add_GameObject_to_Layer(uint32_t iPrototypeLevelIndex, const wstring_t& strPrototypeTag, uint32_t iLayerLevelIndex, const wstring_t& strLayerTag, void* pArg, shared_ptr<CGameObject>* pOutGameObject)
{
	return m_pObject_Manager->Add_GameObject_to_Layer(iPrototypeLevelIndex, strPrototypeTag, iLayerLevelIndex, strLayerTag, pArg, pOutGameObject);
}

HRESULT CGameInstance::Remove_GameObject_from_Layer(uint32_t iLevelIndex, const wstring_t& strLayerTag, const shared_ptr<CGameObject>& pGameObject)
{
	return m_pObject_Manager->Remove_GameObject_from_Layer(iLevelIndex, strLayerTag, pGameObject);
}

HRESULT CGameInstance::Add_RenderObject(RENDERGROUP eRenderGroupID, shared_ptr<CGameObject> pRenderObject)
{
	return m_pRenderer->Add_RenderObject(eRenderGroupID, std::move(pRenderObject));
}

HRESULT CGameInstance::Request_Portrait(ComPtr<ID3D11RenderTargetView> pDestination,
	uint32_t iWidth, uint32_t iHeight,
	const float4x4_t& ViewMatrix, const float4x4_t& ProjMatrix,
	function<HRESULT()> DrawSubject,
	function<HRESULT(RENDERGROUP, ID3D11BlendState*)> DrawForward)
{
	if (nullptr == m_pRenderer)
		return E_FAIL;

	CRenderer::PORTRAIT_REQUEST		Request{};
	Request.pDestination = std::move(pDestination);
	Request.iWidth = iWidth;
	Request.iHeight = iHeight;
	Request.ViewMatrix = ViewMatrix;
	Request.ProjMatrix = ProjMatrix;
	Request.DrawSubject = std::move(DrawSubject);
	Request.DrawForward = std::move(DrawForward);

	return m_pRenderer->Request_Portrait(std::move(Request));
}

void CGameInstance::Request_SceneColorSnapshot()
{
	if (m_pRenderer)
		m_pRenderer->Request_SceneColorSnapshot();
}

HRESULT CGameInstance::Refresh_SceneColorSnapshot()
{
	return m_pRenderer ? m_pRenderer->Refresh_SceneColorSnapshot() : E_FAIL;
}

void CGameInstance::Request_SceneEnvironmentReplacement()
{
    if (m_pRenderer) m_pRenderer->Request_SceneEnvironmentReplacement();
}

bool_t CGameInstance::Is_SceneEnvironmentReplaced() const
{
    return m_pRenderer && m_pRenderer->Is_SceneEnvironmentReplaced();
}

void CGameInstance::Register_GpuSceneVisibility(const shared_ptr<CGpuSceneVisibility>& scene)
{
    if (m_pRenderer) m_pRenderer->Register_GpuSceneVisibility(scene);
}

void CGameInstance::Unregister_GpuSceneVisibility(const CGpuSceneVisibility* scene)
{
    if (m_pRenderer) m_pRenderer->Unregister_GpuSceneVisibility(scene);
}

MAP_VISIBILITY_SETTINGS CGameInstance::Get_MapVisibilitySettings() const
{
    return m_pRenderer ? m_pRenderer->Get_MapVisibilitySettings() : MAP_VISIBILITY_SETTINGS{};
}
HRESULT CGameInstance::Apply_MapVisibilitySettings(const MAP_VISIBILITY_SETTINGS& settings)
{
    return m_pRenderer ? m_pRenderer->Apply_MapVisibilitySettings(settings) : E_FAIL;
}

RENDER_OPTIMIZATION_SETTINGS CGameInstance::Get_RenderOptimizationSettings() const
{
    return m_pRenderer ? m_pRenderer->Get_RenderOptimizationSettings() : RENDER_OPTIMIZATION_SETTINGS{};
}
HRESULT CGameInstance::Apply_RenderOptimizationSettings(const RENDER_OPTIMIZATION_SETTINGS& settings)
{
    return m_pRenderer ? m_pRenderer->Apply_RenderOptimizationSettings(settings) : E_FAIL;
}

HRESULT CGameInstance::Get_DisplayExposureStatus() const
{
    return m_pRenderer ? m_pRenderer->Get_DisplayExposureStatus() : S_FALSE;
}

RENDER_QUALITY_SETTINGS CGameInstance::Get_RenderQualitySettings() const
{
	return m_pRenderer->Get_RenderQualitySettings();
}

uint32_t CGameInstance::Get_TextureMinMip() const
{
	return m_pRenderer ? m_pRenderer->Get_RenderQualitySettings().iTextureMinMip : 0u;
}

HRESULT CGameInstance::Apply_RenderQualitySettings(
	const RENDER_QUALITY_SETTINGS& Settings)
{
	return m_pRenderer->Apply_RenderQualitySettings(Settings);
}

MATERIAL_RENDER_SETTINGS CGameInstance::Get_MaterialRenderSettings() const
{
	return m_pRenderer->Get_MaterialRenderSettings();
}

HRESULT CGameInstance::Apply_MaterialRenderSettings(const MATERIAL_RENDER_SETTINGS& settings)
{
	return m_pRenderer->Apply_MaterialRenderSettings(settings);
}

HEIGHT_FOG_SETTINGS CGameInstance::Get_HeightFogSettings() const
{
	return m_pRenderer->Get_HeightFogSettings();
}

HRESULT CGameInstance::Stage_RenderEnvironment(const wstring_t& cubePath,
    const float4_t& color, const float4_t& rotationIntensity,
    RENDER_ENVIRONMENT_STATE& outState, bool_t forceReload) const
{
    return m_pRenderer ? m_pRenderer->Stage_RenderEnvironment(
        cubePath, color, rotationIntensity, outState, forceReload) : E_FAIL;
}

void CGameInstance::Commit_RenderEnvironment(const RENDER_ENVIRONMENT_STATE& state)
{
    if (m_pRenderer) m_pRenderer->Commit_RenderEnvironment(state);
}

RENDER_ENVIRONMENT_STATE CGameInstance::Get_RenderEnvironment() const
{
    return m_pRenderer ? m_pRenderer->Get_RenderEnvironment() : RENDER_ENVIRONMENT_STATE{};
}

HRESULT CGameInstance::Bind_HeightFog(CShader* shader) const
{
    return m_pRenderer->Bind_HeightFog(shader);
}

HRESULT CGameInstance::Bind_ActiveSceneColorTransform(CShader* shader) const
{
    return m_pRenderer ? m_pRenderer->Bind_ActiveSceneColorTransform(shader) : E_FAIL;
}

HRESULT CGameInstance::Apply_HeightFog(
	const HEIGHT_FOG_SETTINGS& Settings)
{
	return m_pRenderer->Apply_HeightFog(Settings);
}

HRESULT CGameInstance::Add_DebugComponent(shared_ptr<CComponent> pDebugComponent)
{
	return m_pRenderer->Add_DebugComponent(pDebugComponent);
}

void CGameInstance::Set_Transform(D3DTS eType, fmatrix_t TransformMatrix)
{
	m_pPipeLine->Set_Transform(eType, TransformMatrix);
}

const float4_t* CGameInstance::Get_CamPosition()
{
	return m_pPipeLine->Get_CamPosition();
}

const float4x4_t* CGameInstance::Get_Transform(D3DTS eType)
{
	return 	m_pPipeLine->Get_Transform(eType);
}

const float4x4_t* CGameInstance::Get_InverseTransform(D3DTS eType)
{
	return 	m_pPipeLine->Get_InverseTransform(eType);
}

HRESULT CGameInstance::Bind_CamPosition(shared_ptr<class CShader> pShader, const char_t* pConstantName)
{
	return 	m_pPipeLine->Bind_CamPos_ShaderResource(pShader, pConstantName);
}

HRESULT CGameInstance::Bind_Transform(shared_ptr<class CShader> pShader, const char_t* pConstantName, D3DTS eType)
{
	return 	m_pPipeLine->Bind_ShaderResource(pShader, pConstantName, eType);
}

HRESULT CGameInstance::Bind_InverseTransform(shared_ptr<class CShader> pShader, const char_t* pConstantName, D3DTS eType)
{
	return 	m_pPipeLine->Bind_Inverse_ShaderResource(pShader, pConstantName, eType);
}

HRESULT CGameInstance::Add_Light(const LIGHT_DESC& LightDesc)
{
	return m_pLight_Manager->Add_Light(LightDesc);
}

const vector<LIGHT_DESC>& CGameInstance::Get_SceneLights() const
{
	return m_pLight_Manager->Get_SceneLights();
}

HRESULT CGameInstance::Render_Lights(
	shared_ptr<class CShader> pShader,
	shared_ptr<class CVIBuffer_Rect> pVIBuffer,
	bool_t bEnableSceneDirectionalShadow, LIGHT_RECEIVER ePassReceiver, bool_t bSourceLightMask)
{
	return m_pLight_Manager->Render_Lights(
		pShader, pVIBuffer, bEnableSceneDirectionalShadow, ePassReceiver, bSourceLightMask);
}

HRESULT CGameInstance::Add_Font(const wstring& strFontTag, const tchar_t* pFontFilePath)
{
	return m_pFont_Manager->Add_Font(strFontTag, pFontFilePath);	
}

void CGameInstance::Draw_Text(const wstring& strFontTag, const tchar_t* pText, const float2_t& vPosition, fvector_t vColor, f32_t fRotation, const float2_t& vOrigin, f32_t fScale)
{
	return m_pFont_Manager->Draw(strFontTag, pText, vPosition, vColor, fRotation, vOrigin, fScale);
}

float2_t CGameInstance::Measure_Text(const wstring& strFontTag, const tchar_t* pText)
{
	return m_pFont_Manager->Measure(strFontTag, pText);
}

void CGameInstance::Set_TextClipOutRect(f32_t fX, f32_t fY, f32_t fWidth, f32_t fHeight)
{
	m_pFont_Manager->Set_ClipOutRect(fX, fY, fWidth, fHeight);
}

void CGameInstance::Add_TextClipOutRect(
	const f32_t fX, const f32_t fY, const f32_t fWidth, const f32_t fHeight)
{
	m_pFont_Manager->Add_ClipOutRect(fX, fY, fWidth, fHeight);
}

void CGameInstance::Clear_TextClipOutRect()
{
	m_pFont_Manager->Clear_ClipOutRect();
}

void CGameInstance::Set_TextClipInRect(
	const f32_t fX, const f32_t fY, const f32_t fWidth, const f32_t fHeight)
{
	m_pFont_Manager->Set_ClipInRect(fX, fY, fWidth, fHeight);
}

void CGameInstance::Clear_TextClipInRect()
{
	m_pFont_Manager->Clear_ClipInRect();
}

HRESULT CGameInstance::Add_RenderTarget(const wstring_t& strTargetTag, uint32_t iWidth, uint32_t iHeight, DXGI_FORMAT ePixelFormat, const float4_t& vClearColor)
{
	return m_pTarget_Manager->Add_RenderTarget(strTargetTag, iWidth, iHeight, ePixelFormat, vClearColor);	
}

HRESULT CGameInstance::Add_MRT(const wstring_t& strMRTTag, const wstring_t& strTargetTag)
{
	return m_pTarget_Manager->Add_MRT(strMRTTag, strTargetTag);
}

HRESULT CGameInstance::Begin_MRT(const wstring_t& strMRTTag, ComPtr<ID3D11DepthStencilView> pDSV)
{
	return m_pTarget_Manager->Begin_MRT(strMRTTag, pDSV);
}

HRESULT CGameInstance::End_MRT()
{
	return m_pTarget_Manager->End_MRT();
}

HRESULT CGameInstance::Begin_DepthOnly(
	ComPtr<ID3D11DepthStencilView> pDSV)
{
	return m_pTarget_Manager->Begin_DepthOnly(pDSV);
}

HRESULT CGameInstance::End_DepthOnly()
{
	return m_pTarget_Manager->End_DepthOnly();
}

HRESULT CGameInstance::Bind_RT_SRV(const wstring_t& strTargetTag, shared_ptr<class CShader> pShader, const char_t* pConstantName)
{
	return m_pTarget_Manager->Bind_SRV(strTargetTag, pShader, pConstantName);
}

ComPtr<ID3D11ShaderResourceView> CGameInstance::Get_RT_SRV(
	const wstring_t& strTargetTag) const
{
	return m_pTarget_Manager->Get_SRV(strTargetTag);
}

HRESULT CGameInstance::Copy_RT_Resource(const wstring_t& strTargetTag, ComPtr<ID3D11Texture2D> pTexture2D)
{
	return m_pTarget_Manager->Copy_Resource(strTargetTag, pTexture2D);
}

#ifdef _DEBUG

HRESULT CGameInstance::Ready_RT_DebugDesc(const wstring_t& strTargetTag, f32_t fX, f32_t fY, f32_t fSizeX, f32_t fSizeY)
{
	return m_pTarget_Manager->Ready_DebugDesc(strTargetTag, fX, fY, fSizeX, fSizeY);	
}

HRESULT CGameInstance::Render_MRT(const wstring_t& strMRTTag, shared_ptr<class CShader> pShader, shared_ptr<class CVIBuffer_Rect> pVIBuffer)
{
	return m_pTarget_Manager->Render_MRT(strMRTTag, pShader, pVIBuffer);
}

#endif

bool_t CGameInstance::Picking(float4_t& vOut)
{
	return m_pPicking->Picking(vOut);	
}

HRESULT CGameInstance::Apply_Shadow_Light(
	const SHADOW_LIGHT_DESC& ShadowLightDesc)
{
	return m_pShadow->Apply_Shadow_Light(ShadowLightDesc);
}

HRESULT CGameInstance::Add_Shadow_Light(
	const SHADOW_LIGHT_DESC& ShadowLightDesc)
{
	return Apply_Shadow_Light(ShadowLightDesc);
}

bool_t CGameInstance::Is_ShadowLightEnabled() const
{
	return m_pShadow->Is_Enabled();
}

const SHADOW_LIGHT_DESC& CGameInstance::Get_ShadowLightDesc() const
{
	return m_pShadow->Get_Desc();
}

const float4x4_t* CGameInstance::Get_ShadowLightTransform(D3DTS eType) const
{
	return m_pShadow ? m_pShadow->Get_Transform(eType) : nullptr;
}

HRESULT CGameInstance::Bind_ShadowLight_ShaderResource(shared_ptr<class CShader> pShader, const char_t* pConstantName, D3DTS eType)
{
	return m_pShadow->Bind_ShaderResource(pShader, pConstantName, eType);
}

HRESULT CGameInstance::Bind_ShadowLight_LightingResources(
	shared_ptr<class CShader> pShader)
{
	return m_pShadow->Bind_LightingShaderResources(pShader);
}

void CGameInstance::Update_Frustum_InLocalSpace(fmatrix_t WorldMatrix)
{
	m_pFrustum->Update_InLocalSpace(WorldMatrix);
}

bool_t CGameInstance::isIn_Frustum_InLocalSpace(fvector_t vLocalPoint, f32_t fRange)
{
	return m_pFrustum->isIn_Frustum_InLocalSpace(vLocalPoint, fRange);
}

bool_t CGameInstance::isIn_Frustum_InWorldSpace(fvector_t vWorldPoint, f32_t fRange)
{
	return m_pFrustum->isIn_Frustum_InWorldSpace(vWorldPoint, fRange);
}

void CGameInstance::Release_Engine()
{
	/* Level 소멸자가 카메라를 복원하고 Loading worker를 합류시킬 때 필요한 Pipeline·Renderer를 먼저 해제하지 않는다. */
	m_pLevel_Manager.reset();
	m_pProfiler.reset();
	m_pFrustum.reset();
	m_pShadow.reset();
	m_pPicking.reset();
	m_pTarget_Manager.reset();
	m_pFont_Manager.reset();
	m_pLight_Manager.reset();
	m_pPipeLine.reset();
	m_pRenderer.reset();
	m_pObject_Manager.reset();
	m_pPhysics_Manager.reset();
	m_pPrototype_Manager.reset();
	m_pTimer_Manager.reset();
#ifdef _WIN64
	m_pSound_Manager.reset();
#endif
	m_pInput_Device.reset();
    m_LiveFrameInputs.reset();
    m_LiveXmxMultiplier = 1;
    Reset_LiveXmxRates();
	if (nullptr != m_pGraphic_Device)
		m_pGraphic_Device->Shutdown();
	m_pGraphic_Device.reset();
}

uint64_t CGameInstance::Request_Picking()
{
    return m_pPicking ? m_pPicking->Request_Picking() : 0u;
}
HRESULT CGameInstance::Poll_Picking(const uint64_t requestId, float4_t& vOut)
{
    return m_pPicking ? m_pPicking->Poll_Picking(requestId, vOut) : E_ABORT;
}
void CGameInstance::Cancel_Picking(const uint64_t requestId)
{
    if (m_pPicking) m_pPicking->Cancel_Picking(requestId);
}

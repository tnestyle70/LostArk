#ifdef _DEBUG
#include <WinSock2.h>
#include "RenderingBenchmark.h"
#include "DirectXTK/ScreenGrab.h"
#include "imgui.h"
#include <shellapi.h>
#include "GameInstance.h"

#include <fstream>
#include <iomanip>
#include <locale>

namespace
{
    // 원래 행렬은 DirectX row-vector 기준이다. 파일에도 같은 행 순서로 적어 좌표 변환을 두 번 하지 않는다.
    void WriteMatrix(std::ostream& out, const DirectX::XMFLOAT4X4& matrix)
    {
        out << '[';
        for (int row = 0; row < 4; ++row)
            for (int col = 0; col < 4; ++col)
                out << (row || col ? "," : "") << matrix(row, col);
        out << ']';
    }

    D3D11_TEXTURE2D_DESC TextureDescription(ID3D11Resource* resource)
    {
        Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
        D3D11_TEXTURE2D_DESC desc{};
        if (resource && SUCCEEDED(resource->QueryInterface(IID_PPV_ARGS(texture.GetAddressOf()))))
            texture->GetDesc(&desc);
        return desc;
    }
}

// ImGui가 명시한 요청마다 배타적으로 새 디렉터리를 만든다. 두 번째 프레임을 모두 쓴 뒤에만 최종 이름으로 공개한다.
void Client::CRenderingBenchmark::Start_TemporalCapture(const CRenderingProfileService& profiles)
{
    if (!m_TemporalStaging.empty()) return;
    try
    {
        const auto stamp = Make_DefaultPath();
        const auto destination = stamp.parent_path() / (L"temporal_" + stamp.stem().wstring());
        const auto staging = std::filesystem::path(destination.wstring() + L".partial");
        std::filesystem::create_directories(destination.parent_path());
        if (std::filesystem::exists(destination) || !std::filesystem::create_directory(staging))
        { m_TemporalStatus = "Capture directory already exists."; return; }
        m_TemporalDestination = destination;
        m_TemporalStaging = staging;
        m_iTemporalProfileOwner = profiles.Get_ProfileGeneration();
        m_iTemporalLevel = Engine::CGameInstance::Get().Get_CurrentLevelID();
        m_iTemporalFirstFrame = 0;
        m_TemporalStatus = "Waiting for two consecutive world draws.";
    }
    catch (const std::exception& error) { m_TemporalStatus = error.what(); }
}

// Cancel은 이번 요청에서 이름을 정해 만든 파일만 지운다. 다른 작업이 추가한 파일이 있으면 빈 폴더 삭제가 실패해 보존된다.
void Client::CRenderingBenchmark::Cancel_TemporalCapture(const char* reason) noexcept
{
    if (m_TemporalStaging.empty()) return;
    try
    {
        std::error_code error;
        for (const auto* name : {L"0-color.dds", L"0-depth.dds", L"0.json", L"1-color.dds", L"1-depth.dds", L"1.json"})
            std::filesystem::remove(m_TemporalStaging / name, error);
        std::filesystem::remove(m_TemporalStaging, error);
        m_TemporalStatus = reason;
    }
    catch (...) {}
    m_TemporalStaging.clear();
    m_TemporalDestination.clear();
}

Engine::ITemporalFrameObserver* Client::CRenderingBenchmark::Get_TemporalObserver(const CRenderingProfileService& profiles)
{
    if (m_TemporalStaging.empty()) return nullptr;
    if (!m_bToolVisible || m_iTemporalProfileOwner != profiles.Get_ProfileGeneration() ||
        m_iTemporalLevel != Engine::CGameInstance::Get().Get_CurrentLevelID())
    {
        Cancel_TemporalCapture("Scene or workbench changed. Capture cancelled.");
        return nullptr;
    }
    return this;
}

// SaveDDS는 읽기용 staging 복사본을 사용한다. UI 조작 시에만 두 번 동기 readback하며 결과를 FPS 측정에 넣지 않는다.
// 실패한 파일/비연속 frame은 capture만 취소하고 원래 게임 렌더는 계속한다.
void Client::CRenderingBenchmark::Observe(const Engine::TEMPORAL_FRAME_VIEW& frame) noexcept
{
    try
    {
        const auto color = TextureDescription(frame.HudlessColor);
        const auto depth = TextureDescription(frame.PackedDepth);
        const bool second = m_iTemporalFirstFrame != 0;
        if (!frame.FrameId || frame.Level != m_iTemporalLevel || !color.Width || !color.Height ||
            color.Format != DXGI_FORMAT_R8G8B8A8_UNORM || depth.Format != DXGI_FORMAT_R32G32B32A32_FLOAT ||
            color.Width != depth.Width || color.Height != depth.Height ||
            (second && (frame.FrameId != m_iTemporalFirstFrame + 1 ||
                color.Width != m_iTemporalWidth || color.Height != m_iTemporalHeight)))
        { Cancel_TemporalCapture("Frame ID, format, extent or owner changed. Capture cancelled."); return; }

        const auto prefix = second ? L"1" : L"0";
        const auto file = [&](const wchar_t* suffix) { return m_TemporalStaging / (std::wstring(prefix) + suffix); };
        if (FAILED(DirectX::SaveDDSTextureToFile(frame.Context, frame.HudlessColor, file(L"-color.dds").c_str())) ||
            FAILED(DirectX::SaveDDSTextureToFile(frame.Context, frame.PackedDepth, file(L"-depth.dds").c_str())))
        { Cancel_TemporalCapture("D3D11 DDS readback failed."); return; }

        {
            std::ofstream out(file(L".json"), std::ios::binary);
            out.exceptions(std::ios::failbit | std::ios::badbit);
            out.imbue(std::locale::classic());
            out << std::setprecision(9) << "{\n  \"frameId\": " << frame.FrameId << ", \"level\": " << frame.Level
                << ", \"width\": " << color.Width << ", \"height\": " << color.Height
                << ", \"jitterPixels\": [0,0], \"depthChannel\": \"r: D3D NDC z\",\n  \"view\": ";
            WriteMatrix(out, frame.View);
            out << ",\n  \"projection\": ";
            WriteMatrix(out, frame.Projection);
            out << "\n}\n";
            out.close();
        }
        if (!second)
        {
            m_iTemporalFirstFrame = frame.FrameId;
            m_iTemporalWidth = color.Width;
            m_iTemporalHeight = color.Height;
            return;
        }
        const auto utf8 = m_TemporalDestination.u8string();
        const string message = "Frame pair saved to " + string(utf8.begin(), utf8.end());
        std::filesystem::rename(m_TemporalStaging, m_TemporalDestination);
        m_LastTemporalPair.swap(m_TemporalDestination);
        m_TemporalStaging.clear();
        m_TemporalDestination.clear();
        m_TemporalStatus = message;
    }
    catch (...) { Cancel_TemporalCapture("Frame pair write failed."); }
}
#endif
#ifdef _DEBUG
namespace
{
    std::filesystem::path XmxProviderSetting(const std::filesystem::path& ini, const wchar_t* field)
    {
        wchar_t value[32768]{};
        const auto n = GetPrivateProfileStringW(L"Replay", field, L"", value, static_cast<DWORD>(std::size(value)), ini.c_str());
        if (!n || n >= std::size(value) - 1) return {};
        return std::filesystem::path(value);
    }

    // Win32 파일명에는 따옴표가 들어갈 수 없다. 일반 파일/마지막 구분자가 없는 실제 디렉터리만 인수로 허용한다.
    std::wstring XmxPathArgument(const std::filesystem::path& path)
    {
        const auto name = path.native();
        if (!path.is_absolute() || name.empty() || name.back() == L'\\' || name.back() == L'/' || name.find(L'"') != name.npos)
            throw std::runtime_error("Replay requires fully qualified file and directory paths.");
        return L"\"" + name + L"\"";
    }
}

// 명시적인 Generate 버튼만 외부 연구 process를 시작한다. 게임 device·swapchain·렌더링 옵션은 넘기지 않는다.
void Client::CRenderingBenchmark::Start_XmxReplay()
{
    if (m_XmxProcess) return;
    try
    {
        wchar_t local[32768]{};
        const auto n = GetEnvironmentVariableW(L"LOCALAPPDATA", local, static_cast<DWORD>(std::size(local)));
        if (!n || n >= std::size(local)) throw std::runtime_error("LOCALAPPDATA unavailable.");
        const auto ini = std::filesystem::path(local) / L"LostArk/Graphics/XmxReplay/settings.ini";
        const auto python = XmxProviderSetting(ini, L"Python");
        const auto script = XmxProviderSetting(ini, L"Script");
        const auto generator = XmxProviderSetting(ini, L"Generator");
        if (!std::filesystem::is_regular_file(python) || !std::filesystem::is_regular_file(script) ||
            !std::filesystem::is_regular_file(generator))
            throw std::runtime_error("Register a local generator using Tools/RenderingPipeline/Register-XmxReplay.ps1.");
        const auto source = m_bXmxUseSample ? XmxProviderSetting(ini, L"Sample") : m_LastTemporalPair;
        if (!std::filesystem::is_directory(source)) throw std::runtime_error("Capture a frame pair or select the registered Bern wall sample.");
        const auto stamp = Make_DefaultPath();
        const auto output = stamp.parent_path() / (L"xmx_" + stamp.stem().wstring());
        std::wstring command = XmxPathArgument(python) + L" " + XmxPathArgument(script) +
            L" --generator " + XmxPathArgument(generator) + (m_bXmxUseSample ? L" --sample " : L" --capture ") +
            XmxPathArgument(source) + L" --multiplier " + std::to_wstring(m_iXmxMultiplier) + L" --output " + XmxPathArgument(output);
        STARTUPINFOW startup{}; startup.cb = sizeof(startup);
        PROCESS_INFORMATION process{};
        m_XmxPending = output;
        if (!CreateProcessW(python.c_str(), command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr,
            script.parent_path().c_str(), &startup, &process)) throw std::runtime_error("Could not start registered replay interpreter.");
        CloseHandle(process.hThread);
        m_XmxProcess = process.hProcess;
        m_iXmxSubmitted = m_iXmxMultiplier;
        m_XmxStatus = "Generating offline frames...";
    }
    catch (const std::exception& error) { m_XmxStatus = error.what(); }
}

void Client::CRenderingBenchmark::Close_XmxProcess() noexcept
{
    if (m_XmxProcess) CloseHandle(m_XmxProcess);
    m_XmxProcess = nullptr;
}

// 이 창을 닫아도 사용자가 요청한 외부 분석은 자체 폴더에서 완료한다. UI는 다음 방문에 완료된 결과만 채택한다.
void Client::CRenderingBenchmark::Render_XmxReplay()
{
    std::error_code ec;
    if (m_XmxProcess && WaitForSingleObject(m_XmxProcess, 0) == WAIT_OBJECT_0)
    {
        DWORD code = 1;
        if (GetExitCodeProcess(m_XmxProcess, &code) && code == 0 && std::filesystem::is_regular_file(m_XmxPending / L"replay.json", ec))
        {
            m_XmxResult = m_XmxPending;
            m_iXmxResultMultiplier = m_iXmxSubmitted;
            m_iXmxSelectedFrame = 1;
            m_XmxStatus = "Offline intermediate frames are ready.";
        }
        else
        {
            m_XmxStatus = "Generation failed. Inspect failure.txt or generator.log in the failed run folder.";
        }
        Close_XmxProcess();
    }
    ImGui::SeparatorText("XMX Frame Generation / Offline Replay");
    int source = m_bXmxUseSample ? 1 : 0;
    ImGui::BeginDisabled(m_XmxProcess != nullptr);
    if (ImGui::Combo("Input pair", &source, "Last world capture\0Bern wall sample\0")) m_bXmxUseSample = source == 1;
    ImGui::SliderInt("Multiplier", &m_iXmxMultiplier, 2, 6, "%dx", ImGuiSliderFlags_AlwaysClamp);
    ImGui::BeginDisabled(!m_bXmxUseSample && m_LastTemporalPair.empty());
    if (ImGui::Button("Generate intermediate frames")) Start_XmxReplay();
    ImGui::EndDisabled();
    ImGui::EndDisabled();
    if (!m_XmxStatus.empty()) ImGui::TextWrapped("%s", m_XmxStatus.c_str());
    const auto open = [&](const std::filesystem::path& path)
    {
        if (reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL)) <= 32)
            m_XmxStatus = "Windows could not open the selected result.";
    };
    if (!m_XmxResult.empty())
    {
        if (m_iXmxResultMultiplier > 2)
            ImGui::SliderInt("Generated frame", &m_iXmxSelectedFrame, 1, m_iXmxResultMultiplier - 1, "%d", ImGuiSliderFlags_AlwaysClamp);
        if (ImGui::Button("Open generated frame"))
            open(m_XmxResult / (L"x" + std::to_wstring(m_iXmxResultMultiplier) + L"-generated" + std::to_wstring(m_iXmxSelectedFrame) + L".png"));
        ImGui::SameLine();
        if (ImGui::Button("Open result folder")) open(m_XmxResult);
    }
    const auto failed = std::filesystem::path(m_XmxPending.wstring() + L".failed");
    if (!m_XmxPending.empty() && std::filesystem::is_directory(failed, ec) && ImGui::Button("Open failed run"))
        open(failed);
}
#endif

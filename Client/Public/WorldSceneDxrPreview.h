#pragma once

#ifdef _DEBUG
#include "Engine_Defines.h"
#include <future>

namespace Engine { class CModel; }
namespace Client
{
// World Scene Tool이 보이는 선택의 SRV만 소유한다. 작업자는 클릭 당시 복사한 기하만 접근하며,
// 선택/레벨이 바뀐 결과는 ticket 검사에서 폐기하므로 다음 placement에 표시되지 않는다.
class CWorldSceneDxrPreview final
{
public:
    explicit CWorldSceneDxrPreview(ComPtr<ID3D11Device> device) : m_Device(std::move(device)) {}
    void Invalidate();
    void BeginFrame();
    void Draw(const std::shared_ptr<Engine::CModel>& model, uint32_t mesh, uint64_t placement, bool deploy);
private:
    ComPtr<ID3D11Device> m_Device;
    ComPtr<ID3D11ShaderResourceView> m_View;
    // ImGui가 현재 프레임에 빌린 texture ID는 창을 닫더라도 GPU draw를 제출할 때까지 살아 있어야 한다.
    ComPtr<ID3D11ShaderResourceView> m_DrawListView;
    int m_DrawFrame = -1;
    std::weak_ptr<Engine::CModel> m_Model;
    uint64_t m_Placement = 0, m_Ticket = 0, m_Submitted = 0;
    uint32_t m_Mesh = UINT32_MAX;
    bool m_Deploy = false;
    std::string m_Status, m_ResultLabel;
    std::future<std::pair<std::vector<uint32_t>, std::string>> m_Work;
};
}
#endif

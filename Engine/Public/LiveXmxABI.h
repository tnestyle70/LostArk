#pragma once
#include <d3d12.h>
#include <cstdint>
#include <cstddef>

// 선택형 XMX 모듈과 Engine의 x64 ABI. 모든 resource 포인터는 Record 호출 동안 빌린다.
// 제출/완료까지의 GPU 수명과 queue는 Engine이 소유한다. 진입·반환 시 모든 텍스처는 COMMON이다.
struct XMX_LIVE_INPUT final
{
    std::uint32_t Size = sizeof(XMX_LIVE_INPUT);
    std::uint32_t Multiplier = 2;
    std::uint64_t FrameId = 0;
    std::uint32_t Reset = 0;
    std::uint32_t Reserved = 0;
    ID3D12Resource* Color = nullptr;     // 제품 UI와 ImGui를 포함한 실제 RGBA8 프레임.
    ID3D12Resource* Hudless = nullptr;   // 같은 world draw의 UI 이전 RGBA8.
    ID3D12Resource* Depth = nullptr;     // R32_FLOAT, D3D NDC, 일반 깊이.
    ID3D12Resource* Motion = nullptr;    // RG16_FLOAT, 현재 픽셀에서 이전 픽셀로 (+x 오른쪽, +y 아래).
    ID3D12Resource* Outputs[5]{};        // Multiplier-1개, RGBA8 UAV, 프레임 순서.
    float Projection[16]{};              // 현재 jitter 없는 row-major 카메라 행렬.
};
static_assert(sizeof(XMX_LIVE_INPUT) == 160 && offsetof(XMX_LIVE_INPUT, Projection) == 96);

// S_OK이면 생성된 출력 수를 반환한다. 기준 프레임 확보/리셋은 0이다.
// S_FALSE이면 background 초기화 중이며 목록에 명령을 기록하지 않는다.
// FAILED는 생성 표시를 중지한다. 이미 기록된 명령은 실행·fence 완료 후 Release해야 한다.
using XMX_LIVE_RECORD = HRESULT (__cdecl*)(ID3D12GraphicsCommandList*, const XMX_LIVE_INPUT*,
    std::uint32_t* generated, char* status, std::uint32_t statusCapacity);
// module/queue를 사용 중인 Record가 없고 모든 관련 GPU 명령이 완료된 뒤에만 호출한다.
// Release가 S_FALSE이면 worker가 아직 준비 중이다. 완료할 때까지 재호출한 뒤 모듈 참조를 놓는다.
using XMX_LIVE_RELEASE = HRESULT (__cdecl*)(char* status, std::uint32_t statusCapacity);

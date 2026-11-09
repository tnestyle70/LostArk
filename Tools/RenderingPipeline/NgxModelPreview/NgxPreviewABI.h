#pragma once
#include <dxgi.h>
#include <cstdint>

// 고정 카메라/정규화된 static triangle만 허용하는 선택형 모듈의 ABI다.
// 버전이 다른 DLL은 export 이름이 달라 호출하지 않는다. 색은 caller가 소유한 RGBA8 버퍼로 복사한다.
using LostArkNgxPreviewFn = HRESULT (__cdecl*)(LUID, const float*, std::uint32_t,
    const std::uint32_t*, std::uint32_t, std::uint32_t, bool, std::uint32_t*, char*, std::uint32_t);

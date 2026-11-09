#pragma once
#include "GeneratorParameters.h"
#include "xemfg/vendor/host_unlock.h"
#include "xemfg/vendor/port/port_support.h"
#include "xemfg/vendor/port/model_port.h"
#include "xemfg/vendor/port/shader_port.h"
#include <algorithm>
#include <cstdio>
#include <d3d12.h>
#include <directxpackedvector.h>
#include <dxgi1_6.h>
#include <iostream>
#include <map>
#include <memory>
#include <string>
#include <variant>
#include <vector>
#include <windows.h>
namespace xess_mod
{
void WriteLog(const char *stage, const std::string &fields) noexcept
{
    std::printf("port %s %.180s\n", stage, fields.c_str());
}
} // namespace xess_mod
namespace mfgunlock::xemfg
{
#ifdef LOSTARK_XMX_LIVE
struct LivePortOwner final
{
    std::unique_ptr<ShaderPort> shaders;
    std::unique_ptr<ModelPort> model;
    std::unique_ptr<xess_host_unlock::Unlock> counts;
};
LivePortOwner& PortOwner()
{
    // 동일 프로세스에서 하나만 두는 owner다. Windows DLL detach 시점에는 Intel 내부 테이블이
    // 소멸했을 수 있으므로 CRT 소멸자에서 해당 테이블을 쓰지 않고, GPU idle Release에서 명시 복원한다.
    static LivePortOwner* owner = new LivePortOwner;
    return *owner;
}
void RestorePort()
{
    auto& owner = PortOwner();
    if (owner.counts) owner.counts->Restore();
    if (owner.model) owner.model->restore();
    owner.counts.reset();
    owner.model.reset();
    owner.shaders.reset();
}
#endif
// 공식 addon은 PE 리소스로만 연다. 실제 생성기와 모델 검증은 pinned upstream 소스를 사용한다.
bool PublishMultiFrameModel(HMODULE fg, HMODULE ll, HMODULE self, std::string &error) noexcept
{
    try
    {
        wchar_t exe[32768]{};
        auto n = GetModuleFileNameW(self, exe, static_cast<DWORD>(std::size(exe)));
        if (!n || n >= std::size(exe))
            throw std::runtime_error("Unknown replay installation path.");
        const auto addon = std::filesystem::path(exe).parent_path() / L"renodx-mfgunlock.addon64";
        static HMODULE payload =
            LoadLibraryExW(addon.c_str(), nullptr, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
        if (!payload)
            throw std::runtime_error("Verified release addon payload is unavailable.");
#ifdef LOSTARK_XMX_LIVE
        auto& owner = PortOwner();
        if (owner.counts) return true;
        // 세 단계 중 하나라도 실패하면 이미 적용한 shader/model을 scoped destructor가 복원한다.
        auto candidateShaders = std::make_unique<ShaderPort>(fg, payload);
        auto candidateModel = std::make_unique<ModelPort>(fg, true, true);
        auto candidateCounts = std::make_unique<xess_host_unlock::Unlock>(fg, ll, 5, false);
        owner.shaders = std::move(candidateShaders);
        owner.model = std::move(candidateModel);
        owner.counts = std::move(candidateCounts);
        return true;
#else
        static auto shaders = std::make_unique<ShaderPort>(fg, payload);
        static auto model = std::make_unique<ModelPort>(fg, true, true);
        static auto unlock = std::make_unique<xess_host_unlock::Unlock>(fg, ll, 5, false);
        return shaders && model && unlock;
#endif
    }
    catch (const std::exception &e)
    {
        error = e.what();
    }
    catch (...)
    {
        error = "Cannot publish model";
    }
    return false;
}
} // namespace mfgunlock::xemfg
#define MFGUNLOCK_NATIVE_XEMFG 1
#include "xmx_generator.hpp"
namespace g = mfgunlock::xmx::generator;
using Microsoft::WRL::ComPtr;

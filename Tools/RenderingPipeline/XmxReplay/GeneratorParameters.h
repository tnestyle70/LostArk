#pragma once
// 외부 NGX hook을 설치하지 않고 원본 generator가 읽는 입력만 제공한다. ReShade 로그는 콘솔에 남긴다.
#include <cstdio>
#include <d3d12.h>
#include <map>
#include <string>
#include <variant>
namespace reshade::log
{
enum class level
{
    info
};
inline void message(level, const char *text)
{
    std::puts(text);
}
} // namespace reshade::log
inline constexpr int NVSDK_NGX_Result_Success = 1;
struct NVSDK_NGX_Parameter
{
    std::map<std::string, std::variant<unsigned, int, float, ID3D12Resource *, void *>> data;
    template <class T> int Get(const char *name, T *output) const
    {
        const auto it = data.find(name);
        if (it == data.end())
            return -1;
        if (const auto *value = std::get_if<T>(&it->second))
        {
            *output = *value;
            return 1;
        }
        return -1;
    }
};

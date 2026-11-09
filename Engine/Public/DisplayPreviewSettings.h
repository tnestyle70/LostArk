#pragma once

#include <cmath>
#include <cstdint>

namespace Engine
{
    // 월드의 한 번의 최종 합성에 빌려 주는 SDR 미리보기 값이다. 중립값은 현재 장면의 표시색을 유지한다.
    struct DISPLAY_PREVIEW_SETTINGS final
    {
        // 같은 프로필 값이라도 장면 또는 탭 선택이 바뀌면 이전 눈 적응을 이어받지 않는다.
        uint64_t SceneGeneration = 0;
        uint32_t ProfileSlot = 0;
        bool AutoExposure = false;
        float MinEV = -3.f, MaxEV = 3.f, BrightenSeconds = 0.8f, DarkenSeconds = 0.3f;
        float ExposureEV = 0.f, BloomGain = 1.f;
        float Shadows = 0.f, Highlights = 0.f, Contrast = 1.f, Saturation = 1.f, HighlightSaturation = 1.f;
        float Sharpening = 0.f, ChromaticPixels = 0.f, Vignette = 0.f, FilmGrain = 0.f;

        // ImGui 이외의 호출자도 같은 단위와 범위를 지켜야 HDR 곡선과 공간 필터의 입력이 유한하다.
        bool IsValid() const noexcept
        {
            const auto within = [](float x, float low, float high)
            { return std::isfinite(x) && x >= low && x <= high; };
            return within(MinEV, -8.f, 8.f) && within(MaxEV, MinEV, 8.f) &&
                within(BrightenSeconds, 0.02f, 8.f) && within(DarkenSeconds, 0.02f, 8.f) &&
                within(ExposureEV, -3.f, 3.f) && within(BloomGain, 0.f, 2.f) &&
                within(Shadows, -1.f, 1.f) && within(Highlights, -1.f, 1.f) &&
                within(Contrast, 0.f, 2.f) && within(Saturation, 0.f, 2.f) &&
                within(HighlightSaturation, 0.f, 2.f) && within(Sharpening, 0.f, 1.f) &&
                within(ChromaticPixels, 0.f, 4.f) && within(Vignette, 0.f, 1.f) && within(FilmGrain, 0.f, 1.f);
        }
    };
}

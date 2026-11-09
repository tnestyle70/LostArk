Texture2D<float4> SceneHDR : register(t0);
Texture2D<float> PreviousEV : register(t1);
RWTexture2D<float> AdaptedEV : register(u0);
cbuffer Meter : register(b0)
{
    float minEV, maxEV, brightenSeconds, darkenSeconds;
    float deltaSeconds;
    uint resetHistory;
    float2 padding;
};
groupshared float2 Partial[256];

// 화면 전체에 균등하게 분포한 32x32 위치에서 선형 HDR 휘도의 log2 평균을 구한다.
// 한 그룹의 병렬 합산이 끝나면 한 lane만 EV를 기록한다. HUD와 표시 감마는 이 입력 뒤에서 합성된다.
[numthreads(16,16,1)]
void Main(uint3 id : SV_GroupThreadID, uint lane : SV_GroupIndex)
{
    uint width, height;
    SceneHDR.GetDimensions(width, height);
    float2 accum = 0;
    [unroll] for (uint y = 0; y < 2; ++y)
    [unroll] for (uint x = 0; x < 2; ++x)
    {
        uint2 grid = id.xy + uint2(x,y) * 16;
        uint2 pixel = ((grid * 2u + 1u) * uint2(width,height)) / 64u;
        float3 rgb = SceneHDR.Load(int3(pixel,0)).rgb;
        if (all(isfinite(rgb)))
        {
            float luma = dot(max(rgb,0), float3(0.2126, 0.7152, 0.0722));
            accum += float2(log2(max(luma, 1e-5)), 1);
        }
    }
    Partial[lane] = accum;
    GroupMemoryBarrierWithGroupSync();
    [unroll] for (uint span = 128; span > 0; span /= 2)
    {
        if (lane < span) Partial[lane] += Partial[lane + span];
        GroupMemoryBarrierWithGroupSync();
    }
    if (lane == 0)
    {
        float previous = resetHistory ? 0.0 : PreviousEV.Load(int3(0,0,0));
        float target = (Partial[0].y > 0) ? log2(0.18) - Partial[0].x / Partial[0].y : previous;
        target = clamp(target,minEV,maxEV);
        // 시간 상수 한 번이 지나면 log 노출 오차의 약 63%가 사라진다. 낮은 휘도에 들어가는
        // 방향과 밝은 곳으로 나오는 방향을 따로 조절하고 새 장면의 첫 프레임은 즉시 수렴시킨다.
        float seconds = target > previous ? brightenSeconds : darkenSeconds;
        float weight = resetHistory ? 1.0 : 1.0 - exp(-deltaSeconds / seconds);
        AdaptedEV[uint2(0,0)] = clamp(lerp(previous,target,weight),minEV,maxEV);
    }
}

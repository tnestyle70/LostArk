// 출력 벡터는 현재 픽셀 중심에서 이전 프레임의 대응 위치까지의 변위(화면 픽셀)다.
// 카메라 재투영이 설명하지 못하는 움직임은 HUD가 없는 두 실제 색 영상에서 추정한다.
cbuffer MotionConstants : register(b0)
{
    row_major float4x4 CurrentClipToPrevious;
    uint2 Extent;
    uint ResetHistory;
    uint Padding;
};

Texture2D<float4> CurrentColor : register(t0);
Texture2D<float4> PreviousColor : register(t1);
Texture2D<float4> PackedDepth : register(t2);
Texture2D<float> PreviousDepth : register(t3);
SamplerState LinearClamp : register(s0);

float SceneDepth(uint2 pixel)
{
    float z = PackedDepth.Load(int3(pixel, 0)).r;
    return isfinite(z) && z >= 0.0 && z <= 1.0 ? z : 1.0;
}

float2 CameraMotion(float2 pixel, float z, out bool visible)
{
    float2 ndc = (pixel / float2(Extent) * 2.0 - 1.0) * float2(1.0, -1.0);
    float4 previousClip = mul(float4(ndc, z, 1.0), CurrentClipToPrevious);
    visible = previousClip.w > 1e-6 && all(isfinite(previousClip));
    if (!visible) return 0.0;
    float3 p = previousClip.xyz / previousClip.w;
    float2 previous = (p.xy * float2(.5, -.5) + .5) * float2(Extent);
    visible = all(previous >= .5) && all(previous <= float2(Extent) - .5) && p.z >= 0.0 && p.z <= 1.0;
    if (!visible) return 0.0;
    visible = abs(PreviousDepth.Load(int3(uint2(previous),0)) - p.z) < .0015;
    return previous - pixel;
}

float Luma(float3 rgb) { return dot(rgb, float3(.2126, .7152, .0722)); }

#ifdef XMX_FLOW_TILES
RWTexture2D<float4> TileResult : register(u0);

// 각 8x8 블록에서 가장 작은 광도 차이를 갖는 이전 위치를 찾는다.
// 카메라 가설의 오차가 작은 정적 블록은 탐색을 생략한다.
float PatchCost(float2 center, float2 delta, float samples[9])
{
    float2 target = center + delta;
    if (any(target < .5) || any(target > float2(Extent) - .5)) return 10.0;
    float sum = 0;
    [unroll] for (int y = 0; y < 3; ++y)
    [unroll] for (int x = 0; x < 3; ++x)
    {
        float2 pos = target + float2(x - 1, y - 1) * 2;
        float other = Luma(PreviousColor.SampleLevel(LinearClamp, pos / float2(Extent), 0).rgb);
        sum += abs(samples[y * 3 + x] - other);
    }
    return sum / 9.0;
}

void Consider(float2 center, float2 candidate, float samples[9], inout float bestCost, inout float2 best)
{
    float cost = PatchCost(center,candidate,samples);
    if (cost < bestCost) { bestCost = cost; best = candidate; }
}

[numthreads(8,8,1)]
void Main(uint3 tid : SV_DispatchThreadID)
{
    if (any(tid.xy >= (Extent + 7) / 8)) return;
    uint2 pixel = min(tid.xy * 8 + 4, Extent - 1);
    float2 center = float2(pixel) + .5;
    float z = SceneDepth(pixel);
    if (ResetHistory) { TileResult[tid.xy] = float4(0,0,0,z); return; }
    bool visible;
    float2 camera = CameraMotion(center,z,visible);
    float samples[9];
    float low = 1, high = 0;
    [unroll] for (int y = 0; y < 3; ++y)
    [unroll] for (int x = 0; x < 3; ++x)
    {
        int2 p = clamp(int2(pixel) + int2(x - 1,y - 1) * 2, int2(0,0), int2(Extent)-1);
        float luma = Luma(CurrentColor.Load(int3(p,0)).rgb);
        samples[y * 3 + x] = luma;
        low = min(low,luma);
        high = max(high,luma);
    }
    float baseCost = visible ? PatchCost(center,camera,samples) : 1.0;
    if (high-low < .035 || baseCost < .022)
    {
        TileResult[tid.xy] = float4(camera,0,z);
        return;
    }
    float2 best = visible ? camera : float2(0,0);
    float bestCost = baseCost;
    Consider(center,0,samples,bestCost,best);
    // 큰 이동의 시작 후보와 작은 이동의 정밀 탐색은 같은 패치 비용을 사용한다.
    float2 origin = best;
    [loop] for (int cy = -2; cy <= 2; ++cy)
    [loop] for (int cx = -2; cx <= 2; ++cx)
        Consider(center, origin + float2(cx,cy) * 8,samples,bestCost,best);
    [loop] for (int step = 4; step >= 1; step >>= 1)
    {
        float2 anchor = best;
        [unroll] for (int y = -1; y <= 1; ++y)
        [unroll] for (int x = -1; x <= 1; ++x)
            Consider(center,anchor + float2(x,y) * step,samples,bestCost,best);
    }
    bool accepted = bestCost < .055 && bestCost + .012 < baseCost;
    TileResult[tid.xy] = float4(best,accepted ? 1.0 : 0.0,z);
}
#else
Texture2D<float4> TileMotion : register(t4);
RWTexture2D<float> OutputDepth : register(u0);
RWTexture2D<float2> OutputMotion : register(u1);

[numthreads(8,8,1)]
void Main(uint3 tid : SV_DispatchThreadID)
{
    uint2 pixel = tid.xy;
    if (any(pixel >= Extent)) return;
    float z = SceneDepth(pixel);
    OutputDepth[pixel] = z;
    if (ResetHistory) { OutputMotion[pixel] = 0; return; }
    float2 center = float2(pixel) + .5;
    bool visible;
    float2 camera = CameraMotion(center,z,visible);
    float2 result = visible ? camera : float2(0,0);
    float4 tile = TileMotion.Load(int3(pixel / 8,0));
    // 깊이 경계와 가림 해제에서 이웃 물체의 움직임을 복사하지 않도록 픽셀 단위로 한 번 더 대조한다.
    float2 target = center + tile.xy;
    if (tile.z > .5 && abs(tile.w-z) < .002 && all(target >= .5) && all(target <= float2(Extent)-.5))
    {
        float3 current = CurrentColor.Load(int3(pixel,0)).rgb;
        float imageError = Luma(abs(current - PreviousColor.SampleLevel(LinearClamp,target / float2(Extent),0).rgb));
        float cameraError = visible ? Luma(abs(current - PreviousColor.SampleLevel(LinearClamp,(center+camera)/float2(Extent),0).rgb)) : 1.0;
        if (imageError < .09 && imageError <= cameraError + .01) result = tile.xy;
    }
    OutputMotion[pixel] = clamp(result,-65504.0,65504.0);
}
#endif

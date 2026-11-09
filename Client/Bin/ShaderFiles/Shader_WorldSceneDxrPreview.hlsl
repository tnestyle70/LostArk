RaytracingAccelerationStructure Scene : register(t0);
StructuredBuffer<float3> Vertices : register(t1);
StructuredBuffer<uint> Indices : register(t2);
RWStructuredBuffer<uint> Output : register(u0);
cbuffer Preview : register(b0) { uint side; };

// CPU가 실제 선택 메시의 중심을 원점에 놓고 반경 1 안에 맞춘다. 동일 좌표계에서
// 정사영 주시선과 빛을 향한 가시성 광선을 추적해 자체 차폐를 관찰할 수 있게 한다.
[numthreads(8, 8, 1)]
void CSMain(uint3 thread : SV_DispatchThreadID)
{
    if (thread.x >= side || thread.y >= side) return;
    float3 forward = normalize(float3(-1.2, -0.8, 1.5));
    float3 right = normalize(cross(float3(0, 1, 0), forward));
    float3 up = cross(forward, right);
    float2 uv = ((thread.xy + 0.5) / side * 2.0 - 1.0) * 1.05;
    RayDesc ray;
    ray.Origin = -forward * 2.0 + right * uv.x - up * uv.y;
    ray.Direction = forward;
    ray.TMin = 0;
    ray.TMax = 4.0;
    RayQuery<RAY_FLAG_FORCE_OPAQUE> hit;
    hit.TraceRayInline(Scene, RAY_FLAG_NONE, 255, ray);
    while (hit.Proceed()) {}
    uint color = 0xff282321;
    if (hit.CommittedStatus() == COMMITTED_TRIANGLE_HIT)
    {
        uint first = hit.CommittedPrimitiveIndex() * 3;
        float3 a = Vertices[Indices[first]];
        float3 normal = normalize(cross(Vertices[Indices[first + 1]] - a, Vertices[Indices[first + 2]] - a));
        if (dot(normal, ray.Direction) > 0) normal = -normal;
        float3 light = normalize(float3(-0.6, 1.0, -0.35));
        float diffuse = saturate(dot(light, normal));
        if (diffuse > 0)
        {
            RayDesc shadow;
            shadow.Origin = ray.Origin + ray.Direction * hit.CommittedRayT() + normal * 0.00002;
            shadow.Direction = light;
            shadow.TMin = 0.00001;
            shadow.TMax = 2.1;
            RayQuery<RAY_FLAG_FORCE_OPAQUE | RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH> occlusion;
            occlusion.TraceRayInline(Scene, RAY_FLAG_NONE, 255, shadow);
            while (occlusion.Proceed()) {}
            if (occlusion.CommittedStatus() == COMMITTED_TRIANGLE_HIT) diffuse = 0;
        }
        uint shade = (uint)round(255.0 * sqrt(0.07 + 0.84 * diffuse));
        color = 0xff000000 | shade | (shade << 8) | (shade << 16);
    }
    Output[thread.y * side + thread.x] = color;
}

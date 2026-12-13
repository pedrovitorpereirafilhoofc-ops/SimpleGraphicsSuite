#ifndef SIMPLEGRAPHICSSUITE_SSGI_HLSLI
#define SIMPLEGRAPHICSSUITE_SSGI_HLSLI

float3 SGS_ReconstructViewPosition(
    float2 uv, float rawDepth, row_major float4x4 invProjection)
{
    float2 ndc = float2(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0);
    float4 viewPosition = mul(float4(ndc, rawDepth, 1.0), invProjection);
    return viewPosition.xyz / max(viewPosition.w, 1e-6);
}

float3 SGS_ApplySSGI(
    Texture2D<float4> colorTexture,
    SamplerState colorSampler,
    Texture2D<float4> depthTexture,
    float2 uv,
    float2 inputPosition,
    float2 invTexel,
    row_major float4x4 invProjection,
    row_major float4x4 projection)
{
    const float rawDepth = depthTexture.Sample(colorSampler, uv).x;
    if (rawDepth <= 0.001)
        return 0.0.xxx;

    float3 viewPosition = SGS_ReconstructViewPosition(uv, rawDepth, invProjection);
    if (!isfinite(viewPosition.x) || !isfinite(viewPosition.y) || !isfinite(viewPosition.z))
        return 0.0.xxx;

    const float2 rightUV = uv + float2(invTexel.x, 0.0);
    const float2 downUV = uv + float2(0.0, invTexel.y);
    const float rightDepth = depthTexture.Sample(colorSampler, rightUV).x;
    const float downDepth = depthTexture.Sample(colorSampler, downUV).x;
    if (rightDepth <= 0.001 || downDepth <= 0.001)
        return 0.0.xxx;

    float3 rightPosition = SGS_ReconstructViewPosition(rightUV, rightDepth, invProjection);
    float3 downPosition = SGS_ReconstructViewPosition(downUV, downDepth, invProjection);
    float3 normal = normalize(cross(rightPosition - viewPosition, downPosition - viewPosition));
    if (!isfinite(normal.x) || !isfinite(normal.y) || !isfinite(normal.z) ||
        dot(normal, normal) < 1e-4)
        return 0.0.xxx;
    if (dot(normal, viewPosition) < 0.0)
        normal = -normal;

    float3 tangent = normalize(cross(normal,
        abs(normal.y) > 0.9 ? float3(1.0, 0.0, 0.0) : float3(0.0, 1.0, 0.0)));
    float3 bitangent = cross(normal, tangent);

    const float traceRadius = 24.0 + abs(viewPosition.z) * 0.012;
    const float stepSize = traceRadius / 8.0;
    const float seed = SGS_Hash12(inputPosition);
    float3 indirect = 0.0.xxx;
    float weightSum = 0.0;

    [unroll]
    for (int rayIndex = 0; rayIndex < 4; ++rayIndex) {
        const float angle = seed * 6.2831853 + rayIndex * 1.5707963;
        float3 rayDirection = normalize(normal +
            tangent * cos(angle) * 0.55 + bitangent * sin(angle) * 0.55);
        const float rayWeight = max(dot(normal, rayDirection), 0.0);
        if (rayWeight <= 0.0)
            continue;

        [unroll]
        for (int stepIndex = 1; stepIndex <= 8; ++stepIndex) {
            float3 rayPosition = viewPosition + rayDirection * (stepSize * stepIndex);
            float4 rayClip = mul(float4(rayPosition, 1.0), projection);
            if (rayClip.w <= 0.0)
                break;

            rayClip /= rayClip.w;
            float2 rayUV = float2(rayClip.x * 0.5 + 0.5, 0.5 - rayClip.y * 0.5);
            if (any(rayUV < 0.0) || any(rayUV > 1.0))
                break;

            const float candidateDepth = depthTexture.Sample(colorSampler, rayUV).x;
            if (candidateDepth <= 0.001)
                continue;

            float3 candidatePosition =
                SGS_ReconstructViewPosition(rayUV, candidateDepth, invProjection);
            const float depthDelta = candidatePosition.z - rayPosition.z;
            const float thickness = 0.35 + stepSize * stepIndex * 0.04;

            if (depthDelta > thickness)
                break;

            if (abs(depthDelta) <= thickness) {
                const float fade = 1.0 - (stepIndex - 1.0) / 8.0;
                const float weight = rayWeight * fade;
                indirect += colorTexture.Sample(colorSampler, rayUV).rgb * weight;
                weightSum += weight;
                break;
            }
        }
    }

    return indirect / max(weightSum, 1e-4);
}

#endif

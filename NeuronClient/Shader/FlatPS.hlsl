// The flat pipeline's pixel stage (ADR-012): a sun, light from the sky and the ground, and fog by distance.
// Every vertex of a triangle carries the same normal, so a face is lit as one flat facet.

cbuffer Frame : register(b0)
{
  row_major float4x4 g_viewProjection;
  float3 g_cameraPosition;
  float g_fogPerMeter;
  float3 g_towardSun;
  float g_unused0;
  float3 g_sunColor;
  float g_unused1;
  float3 g_skyColor;
  float g_unused2;
  float3 g_groundColor;
  float g_unused3;
  float3 g_fogColor;
  float g_fogEndMeters;
  row_major float4x4 g_worldToStillShadow;
  row_major float4x4 g_worldToMovingShadow;
  float2 g_stillShadowTexel;
  float2 g_movingShadowTexel;
};

struct PixelInput
{
  float4 clipPosition : SV_Position;
  float3 worldPosition : WORLDPOSITION;
  float3 worldNormal : NORMAL;
  float4 color : COLOR;
};

// The two shadow maps (ADR-048): of what never moves, and of the bodies near the camera. Nearer the sun is more.
Texture2D<float> g_stillShadow : register(t0);
Texture2D<float> g_movingShadow : register(t1);
SamplerComparisonState g_shadowSampler : register(s0);

// How far to step off a face before asking the map, in meters: along the normal by as much as the sun
// grazes the face, and toward the sun. A few texels of each map, or a lit face would shade itself.
static const float3 STILL_SHADOW_STEP = float3(0.14f, 0.02f, 0.05f);
static const float3 MOVING_SHADOW_STEP = float3(0.045f, 0.01f, 0.02f);

// How much of the sun reaches a place, as one map has it. Outside the map it all does.
float LitIn(Texture2D<float> _map, float4x4 _worldToMap, float2 _texel, float3 _step, float3 _place, float3 _normal, float _sunlight)
{
  float grazing = sqrt(saturate(1.0f - _sunlight * _sunlight));
  float3 place = _place + _normal * (_step.x * grazing + _step.y) + g_towardSun * _step.z;
  float3 seen = mul(float4(place, 1.0f), _worldToMap).xyz;
  // The shadows go out over the last part of the map instead of ending at a line.
  float inside = saturate((1.0f - max(abs(seen.x), abs(seen.y))) * 16.0f);
  [branch] if (inside <= 0.0f)
  {
    return 1.0f;
  }
  float2 spot = seen.xy * float2(0.5f, -0.5f) + 0.5f;
  // Four looks half a texel apart, each a blend of four texels, for an edge that is soft and not a staircase.
  float lit = _map.SampleCmpLevelZero(g_shadowSampler, spot + _texel * float2(-0.5f, -0.5f), seen.z) +
              _map.SampleCmpLevelZero(g_shadowSampler, spot + _texel * float2(0.5f, -0.5f), seen.z) +
              _map.SampleCmpLevelZero(g_shadowSampler, spot + _texel * float2(-0.5f, 0.5f), seen.z) +
              _map.SampleCmpLevelZero(g_shadowSampler, spot + _texel * float2(0.5f, 0.5f), seen.z);
  return lerp(1.0f, lit * 0.25f, inside);
}

// How much of the sun reaches a place. A face that is turned away from it has none to lose.
float LitBySun(float3 _place, float3 _normal, float _sunlight)
{
  [branch] if (_sunlight <= 0.0f)
  {
    return 0.0f;
  }
  return min(LitIn(g_stillShadow, g_worldToStillShadow, g_stillShadowTexel, STILL_SHADOW_STEP, _place, _normal, _sunlight),
             LitIn(g_movingShadow, g_worldToMovingShadow, g_movingShadowTexel, MOVING_SHADOW_STEP, _place, _normal, _sunlight));
}

float4 main(PixelInput _input) : SV_Target
{
  float3 normal = normalize(_input.worldNormal);

  // Vertex colors are authored as sRGB and lit in linear light. The render target encodes on write.
  float3 albedo = pow(abs(_input.color.rgb), 2.2f);

  float facing = saturate(dot(normal, g_towardSun));
  float sunlight = facing * LitBySun(_input.worldPosition, normal, facing);
  float3 ambient = lerp(g_groundColor, g_skyColor, normal.y * 0.5f + 0.5f);
  // Alpha is how much of the color the scene lights. At zero the face is a light of its own: a lamp, a glowing strip.
  float3 lit = albedo * lerp(float3(1.0f, 1.0f, 1.0f), ambient + g_sunColor * sunlight, _input.color.a);

  float distanceMeters = length(_input.worldPosition - g_cameraPosition);
  float fog = 1.0f - exp(-distanceMeters * g_fogPerMeter);
  // Toward the end of sight the fog closes, so that the farthest land goes into the sky and has no edge.
  float closing = g_fogEndMeters > 0.0f ? smoothstep(g_fogEndMeters * 0.5f, g_fogEndMeters, distanceMeters) : 0.0f;
  fog = lerp(fog, 1.0f, closing);
  return float4(lerp(lit, g_fogColor, fog), 1.0f);
}

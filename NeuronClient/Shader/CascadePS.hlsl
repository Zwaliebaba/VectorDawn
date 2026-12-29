// The falling water's pixel stage (ADR-105): a facet has one color, which the vertex stage has lit, and lies in the fog.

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
};

struct PixelInput
{
  float4 clipPosition : SV_Position;
  float3 worldPosition : WORLDPOSITION;
  nointerpolation float4 color : COLOR; // and how much of what lies behind it hides
};

float4 main(PixelInput _input) : SV_Target
{
  float distanceMeters = length(_input.worldPosition - g_cameraPosition);
  float fog = 1.0f - exp(-distanceMeters * g_fogPerMeter);
  float closing = g_fogEndMeters > 0.0f ? smoothstep(g_fogEndMeters * 0.5f, g_fogEndMeters, distanceMeters) : 0.0f;
  // Blended over what lies behind it, by the last number. The mean of the two is no light of its own (ADR-049).
  return float4(lerp(_input.color.rgb, g_fogColor, lerp(fog, 1.0f, closing)) * _input.color.a, _input.color.a);
}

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
};

struct PixelInput
{
  float4 clipPosition : SV_Position;
  float3 worldPosition : WORLDPOSITION;
  float3 worldNormal : NORMAL;
  float4 color : COLOR;
};

float4 main(PixelInput _input) : SV_Target
{
  float3 normal = normalize(_input.worldNormal);

  // Vertex colors are authored as sRGB and lit in linear light. The render target encodes on write.
  float3 albedo = pow(abs(_input.color.rgb), 2.2f);

  float sunlight = saturate(dot(normal, g_towardSun));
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

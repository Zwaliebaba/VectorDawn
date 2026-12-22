// The skinned pipeline's pixel stage (ADR-019): the flat pipeline's sun, sky, ground and fog, with the
// color of the part being drawn, a highlight where the sun reflects toward the camera, and a glow.
// The normal is the one the mesh was authored with, so a curved plate shades as a curve.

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

cbuffer Material : register(b2)
{
  float3 g_diffuse;
  float g_specularPower;
  float3 g_specular;
  float g_unused5;
  float3 g_emissive;
  float g_unused6;
};

struct PixelInput
{
  float4 clipPosition : SV_Position;
  float3 worldPosition : WORLDPOSITION;
  float3 worldNormal : NORMAL;
};

float4 main(PixelInput _input) : SV_Target
{
  float3 normal = normalize(_input.worldNormal);
  float3 toCamera = g_cameraPosition - _input.worldPosition;
  float distanceMeters = length(toCamera);
  float3 towardCamera = toCamera / max(distanceMeters, 0.0001f);

  // Material colors are authored as sRGB and lit in linear light. The render target encodes on write.
  float3 albedo = pow(abs(g_diffuse), 2.2f);
  float3 shine = pow(abs(g_specular), 2.2f);
  float3 glow = pow(abs(g_emissive), 2.2f);

  float sunlight = saturate(dot(normal, g_towardSun));
  float3 ambient = lerp(g_groundColor, g_skyColor, normal.y * 0.5f + 0.5f);

  // The highlight is brightest where the normal is halfway between the sun and the camera, and a face
  // the sun does not reach has none.
  float3 halfway = g_towardSun + towardCamera;
  halfway = halfway / max(length(halfway), 0.0001f);
  float highlight = pow(abs(saturate(dot(normal, halfway))), max(g_specularPower, 1.0f)) * step(0.0001f, sunlight);

  float3 lit = albedo * (ambient + g_sunColor * sunlight) + shine * g_sunColor * highlight + glow;

  float fog = 1.0f - exp(-distanceMeters * g_fogPerMeter);
  // Toward the end of sight the fog closes, so that the farthest land goes into the sky and has no edge.
  float closing = g_fogEndMeters > 0.0f ? smoothstep(g_fogEndMeters * 0.5f, g_fogEndMeters, distanceMeters) : 0.0f;
  fog = lerp(fog, 1.0f, closing);
  return float4(lerp(lit, g_fogColor, fog), 1.0f);
}

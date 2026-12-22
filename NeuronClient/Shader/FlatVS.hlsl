// The flat pipeline's vertex stage (ADR-012): a mesh vertex to clip space, with what the pixel stage lights by.
// The two constant buffers are declared in both stages, because Shader/ holds no include files.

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

cbuffer Object : register(b1)
{
  row_major float4x4 g_world;
};

struct VertexInput
{
  float3 position : POSITION;
  float3 normal : NORMAL;
  float4 color : COLOR;
};

struct VertexOutput
{
  float4 clipPosition : SV_Position;
  float3 worldPosition : WORLDPOSITION;
  float3 worldNormal : NORMAL;
  float4 color : COLOR;
};

VertexOutput main(VertexInput _input)
{
  VertexOutput result;
  float4 worldPosition = mul(float4(_input.position, 1.0f), g_world);
  result.clipPosition = mul(worldPosition, g_viewProjection);
  result.worldPosition = worldPosition.xyz;
  result.worldNormal = mul(_input.normal, (float3x3)g_world);
  result.color = _input.color;
  return result;
}

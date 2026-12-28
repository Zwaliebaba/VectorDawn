// The skinned pipeline's vertex stage (ADR-019): a vertex moved by up to four bones, then to clip space.
// Each bone's matrix takes a vertex from where the mesh was made all the way to the world, so there is no
// world matrix here. The constant buffers are declared in both stages, because Shader/ holds no include files.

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

cbuffer Bones : register(b1)
{
  row_major float4x4 g_bones[32];
};

struct VertexInput
{
  float3 position : POSITION;
  float3 normal : NORMAL;
  uint4 bones : BLENDINDICES;
  float4 weights : BLENDWEIGHT;
};

struct VertexOutput
{
  float4 clipPosition : SV_Position;
  float3 worldPosition : WORLDPOSITION;
  float3 worldNormal : NORMAL;
  float3 light : LIGHT;
};

VertexOutput main(VertexInput _input)
{
  float4x4 toWorld = g_bones[_input.bones.x] * _input.weights.x + g_bones[_input.bones.y] * _input.weights.y +
                     g_bones[_input.bones.z] * _input.weights.z + g_bones[_input.bones.w] * _input.weights.w;

  VertexOutput result;
  float4 worldPosition = float4(mul(float4(_input.position, 1.0f), toWorld).xyz, 1.0f);
  result.clipPosition = mul(worldPosition, g_viewProjection);
  result.worldPosition = worldPosition.xyz;
  result.worldNormal = mul(_input.normal, (float3x3)toWorld);
  result.light = float3(0.0f, 0.0f, 0.0f); // only a body that comes apart has one of its own (BreakVS)
  return result;
}

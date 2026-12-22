// A skinned mesh as the sun sees it (ADR-048): the vertex stage of a depth map, which has no pixel stage.
// Bones move a vertex exactly as in SkinnedVS.hlsl, or a body would shade itself.

cbuffer View : register(b0)
{
  row_major float4x4 g_worldToMap;
};

cbuffer Bones : register(b2)
{
  row_major float4x4 g_bones[32];
};

struct VertexInput
{
  float3 position : POSITION;
  uint4 bones : BLENDINDICES;
  float4 weights : BLENDWEIGHT;
};

float4 main(VertexInput _input) : SV_Position
{
  float4x4 toWorld = g_bones[_input.bones.x] * _input.weights.x + g_bones[_input.bones.y] * _input.weights.y +
                     g_bones[_input.bones.z] * _input.weights.z + g_bones[_input.bones.w] * _input.weights.w;
  float3 worldPosition = mul(float4(_input.position, 1.0f), toWorld).xyz;
  return mul(float4(worldPosition, 1.0f), g_worldToMap);
}

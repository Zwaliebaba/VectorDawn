// A mesh as the sun sees it (ADR-048): the vertex stage of a depth map, which has no pixel stage.

cbuffer View : register(b0)
{
  row_major float4x4 g_worldToMap;
};

cbuffer Object : register(b1)
{
  row_major float4x4 g_world;
};

float4 main(float3 _position : POSITION) : SV_Position
{
  return mul(mul(float4(_position, 1.0f), g_world), g_worldToMap);
}

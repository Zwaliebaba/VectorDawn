// Many copies of one mesh as the sun sees them (ADR-048, ADR-078): the vertex stage of a depth map, which
// has no pixel stage. A copy is placed as FaceCopiesVS.hlsl places it.

cbuffer View : register(b0)
{
  row_major float4x4 g_worldToMap;
};

struct VertexInput
{
  float3 position : POSITION;
  // Neuron::MeshCopy, field for field, once for each copy.
  float4 copyPlaceAndScale : COPYPLACE;
  float copyTurn : COPYTURN;
};

float4 main(VertexInput _input) : SV_Position
{
  float sine;
  float cosine;
  sincos(_input.copyTurn, sine, cosine);
  float3 turned = float3(_input.position.x * cosine + _input.position.z * sine, _input.position.y,
                         _input.position.z * cosine - _input.position.x * sine);
  return mul(float4(turned * _input.copyPlaceAndScale.w + _input.copyPlaceAndScale.xyz, 1.0f), g_worldToMap);
}

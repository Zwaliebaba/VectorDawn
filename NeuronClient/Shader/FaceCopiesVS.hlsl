// The face pipeline's vertex stage for many copies of one mesh (ADR-078): a corner of the mesh to clip
// space, for the copy this is. Each copy is larger or smaller, turned around +Y and moved, as
// Neuron::PlaceInCopy does it. The pixel stage is FacePS.hlsl, which turns the face's normal by the same turn.
// The constant buffer is declared in both stages, because Shader/ holds no include files.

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

struct VertexInput
{
  float3 position : POSITION;
  // Neuron::MeshCopy, field for field, once for each copy.
  float4 copyPlaceAndScale : COPYPLACE;
  float copyTurn : COPYTURN;
};

struct VertexOutput
{
  float4 clipPosition : SV_Position;
  float3 worldPosition : WORLDPOSITION;
  nointerpolation float2 turn : TURN;
  float3 tilePlace : TILEPLACE; // where a tile lies: on the mesh as it was made, so that it goes along with a copy that moves
};

VertexOutput main(VertexInput _input)
{
  VertexOutput result;
  float sine;
  float cosine;
  sincos(_input.copyTurn, sine, cosine);
  float3 turned = float3(_input.position.x * cosine + _input.position.z * sine, _input.position.y,
                         _input.position.z * cosine - _input.position.x * sine);
  float3 worldPosition = turned * _input.copyPlaceAndScale.w + _input.copyPlaceAndScale.xyz;
  result.clipPosition = mul(float4(worldPosition, 1.0f), g_viewProjection);
  result.worldPosition = worldPosition;
  result.turn = float2(cosine, sine);
  result.tilePlace = _input.position * _input.copyPlaceAndScale.w;
  return result;
}

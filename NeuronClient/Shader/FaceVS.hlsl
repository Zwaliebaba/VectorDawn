// The face pipeline's vertex stage (ADR-068): a corner of a mesh to clip space. What a face is lit by is not
// here: the pixel stage reads it from the face's record.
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
};

struct VertexOutput
{
  float4 clipPosition : SV_Position;
  float3 worldPosition : WORLDPOSITION;
  // The cosine and sine of a copy's turn (FaceCopiesVS.hlsl). One mesh that stands as it was made has no turn.
  nointerpolation float2 turn : TURN;
  float3 tilePlace : TILEPLACE; // where a tile lies: on the mesh as it was made, so that it goes along with a copy that moves
};

VertexOutput main(VertexInput _input)
{
  VertexOutput result;
  float4 worldPosition = mul(float4(_input.position, 1.0f), g_world);
  result.clipPosition = mul(worldPosition, g_viewProjection);
  result.worldPosition = worldPosition.xyz;
  result.turn = float2(1.0f, 0.0f);
  result.tilePlace = _input.position;
  return result;
}

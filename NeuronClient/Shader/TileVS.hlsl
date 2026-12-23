// The tile pipeline's vertex stage (ADR-055): a vertex of a tile of the ground to clip space. Where a vertex is
// within its tile is the same for every tile, and its height is the tile's own.
// The constant buffers are declared in both stages, because Shader/ holds no include files.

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

cbuffer Tile : register(b1)
{
  float2 g_tileFirst; // the world position of the tile's first sample, east and north
  uint g_firstFace;   // the record of the first triangle of this draw
  uint g_unused4;
};

struct VertexInput
{
  float2 place : PLACE;
  float height : HEIGHT;
};

struct VertexOutput
{
  float4 clipPosition : SV_Position;
  float3 worldPosition : WORLDPOSITION;
};

VertexOutput main(VertexInput _input)
{
  VertexOutput result;
  float3 worldPosition = float3(g_tileFirst.x + _input.place.x, _input.height, g_tileFirst.y + _input.place.y);
  result.clipPosition = mul(float4(worldPosition, 1.0f), g_viewProjection);
  result.worldPosition = worldPosition;
  return result;
}

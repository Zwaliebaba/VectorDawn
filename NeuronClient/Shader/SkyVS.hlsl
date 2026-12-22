// The sky pipeline's vertex stage (ADR-047): one triangle that covers the picture, as far away as depth goes,
// with the direction the camera looks in at every point of it. There is no vertex buffer: the corners are
// (-1, -1), (-1, 3) and (3, -1) in clip space, by their number.

cbuffer Sky : register(b0)
{
  float3 g_forward;
  float g_unused0;
  float3 g_right; // to the right edge of the picture, one meter ahead
  float g_unused1;
  float3 g_up; // and to its upper edge
  float g_unused2;
  float3 g_towardSun;
  float g_unused3;
  float3 g_horizonColor;
  float g_unused4;
  float3 g_zenithColor;
  float g_unused5;
  float3 g_cloudLitColor;
  float g_unused6;
  float3 g_cloudShadeColor;
  float g_unused7;
};

struct VertexOutput
{
  float4 clipPosition : SV_Position;
  float3 ray : RAY;
};

VertexOutput main(uint _corner : SV_VertexID)
{
  float2 corner = float2(_corner == 2 ? 3.0f : -1.0f, _corner == 1 ? 3.0f : -1.0f);
  VertexOutput result;
  // Reversed depth: zero is the far plane, so only what nothing was drawn over is sky.
  result.clipPosition = float4(corner, 0.0f, 1.0f);
  result.ray = g_forward + g_right * corner.x + g_up * corner.y;
  return result;
}

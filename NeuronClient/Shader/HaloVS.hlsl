// The halo pipeline's vertex stage (ADR-049): one triangle that covers the target, with the place in the
// texture that is read at every point of it. There is no vertex buffer: the corners are (-1, -1), (-1, 3)
// and (3, -1) in clip space, by their number.

struct VertexOutput
{
  float4 clipPosition : SV_Position;
  float2 spot : TEXCOORD;
};

VertexOutput main(uint _corner : SV_VertexID)
{
  float2 corner = float2(_corner == 2 ? 3.0f : -1.0f, _corner == 1 ? 3.0f : -1.0f);
  VertexOutput result;
  result.clipPosition = float4(corner, 0.0f, 1.0f);
  result.spot = corner * float2(0.5f, -0.5f) + 0.5f;
  return result;
}

// The overlay pipeline's vertex stage (ADR-022): a position in the picture's pixels to clip space.
// Pixels count from the top left corner, x to the right and y downward.

cbuffer Picture : register(b0)
{
  float2 g_clipPerPixel;
};

struct VertexInput
{
  float2 position : POSITION;
  float4 color : COLOR;
};

struct VertexOutput
{
  float4 clipPosition : SV_Position;
  float4 color : COLOR;
};

VertexOutput main(VertexInput _input)
{
  VertexOutput result;
  result.clipPosition = float4(_input.position.x * g_clipPerPixel.x - 1.0f, 1.0f - _input.position.y * g_clipPerPixel.y, 0.0f, 1.0f);
  result.color = _input.color;
  return result;
}

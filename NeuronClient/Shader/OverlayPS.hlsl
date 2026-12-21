// The overlay pipeline's pixel stage (ADR-022): the vertex color, and nothing else.

struct PixelInput
{
  float4 clipPosition : SV_Position;
  float4 color : COLOR;
};

float4 main(PixelInput _input) : SV_Target
{
  // Vertex colors are authored as sRGB and blended in linear light. The render target encodes on write.
  // How opaque a color is was never encoded, and is passed on as it is.
  return float4(pow(abs(_input.color.rgb), 2.2f), _input.color.a);
}

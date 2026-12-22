// The effect pipeline's pixel stage (ADR-025): the light of the triangle and its cover. The blend dims what
// is behind by the cover and adds the light.

struct PixelInput
{
  float4 clipPosition : SV_Position;
  float4 light : COLOR;
};

float4 main(PixelInput _input) : SV_Target
{
  // Already linear light. The render target encodes on write.
  return _input.light;
}

// The effect pipeline's vertex stage (ADR-025): a point of light in the world to clip space, dimmed by the fog
// between it and the camera. Fog takes light and cover away from an effect and adds none of its own.
// Where the point is in its texture, and in which layer, goes through untouched (ADR-027).

cbuffer View : register(b0)
{
  row_major float4x4 g_viewProjection;
  float3 g_cameraPosition;
  float g_fogPerMeter;
};

struct VertexInput
{
  float3 position : POSITION;
  float4 light : COLOR;
  float3 texturePoint : TEXCOORD;
};

struct VertexOutput
{
  float4 clipPosition : SV_Position;
  float4 light : COLOR;
  float3 texturePoint : TEXCOORD;
};

VertexOutput main(VertexInput _input)
{
  VertexOutput result;
  result.clipPosition = mul(float4(_input.position, 1.0f), g_viewProjection);
  float distanceMeters = length(_input.position - g_cameraPosition);
  result.light = float4(_input.light.rgb, saturate(_input.light.a)) * exp(-distanceMeters * g_fogPerMeter);
  result.texturePoint = _input.texturePoint;
  return result;
}

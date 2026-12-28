// The vertex stage of the mist at the foot of a fall (ADR-100): a few soft sheets that stand over the
// landing and turn to the eye around their upright.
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

// Neuron::Cascade and the time, field for field.
cbuffer Cascade : register(b1)
{
  float3 g_lip; // the middle of the line the water comes over
  float g_halfWidth;
  float2 g_along;   // along that line, as X and Z, of length one
  float2 g_outward; // across it, the way the water goes, of length one
  float g_run;      // how far out from the lip it lands
  float g_foot;     // and how high that is
  float g_pool;     // how high the water stands that it lands in
  float g_hasPool;  // zero when it lands on rock
  float g_scale;    // how large its pieces are; one for a fall a dozen meters wide
  float g_seconds;
};

static const uint SHEETS = 14u; // also in CascadePipeline.cpp
static const float RADIUS_METERS = 2.6f;

struct VertexOutput
{
  float4 clipPosition : SV_Position;
  float3 worldPosition : WORLDPOSITION;
  float2 corner : CORNER; // from -1 to 1 both ways
  nointerpolation float seed : SEED;
};

VertexOutput main(uint _vertex : SV_VertexID, uint _sheet : SV_InstanceID)
{
  static const float2 CORNERS[6] = {float2(-1, 1), float2(1, 1), float2(-1, -1), float2(-1, -1), float2(1, 1), float2(1, -1)};
  float2 corner = CORNERS[_vertex];
  // Scattered by the golden ratio, which leaves no two alike and none crowded.
  float seed = frac(float(_sheet) * 0.61803399f);
  float along = ((float(_sheet) + 0.5f) / float(SHEETS) * 2.0f - 1.0f) * g_halfWidth * 1.05f;
  float outward = g_run + (0.8f + 2.4f * seed) * g_scale + 0.3f * g_scale * sin(g_seconds * 0.4f + seed * 40.0f);
  float radius = RADIUS_METERS * g_scale * (0.8f + 0.5f * frac(seed * 7.0f));

  float2 level = g_lip.xz + g_along * along + g_outward * outward;
  float2 toEye = g_cameraPosition.xz - level;
  toEye /= max(length(toEye), 0.001f);
  level += float2(-toEye.y, toEye.x) * corner.x * radius;

  VertexOutput result;
  float4 worldPosition = float4(level.x, g_foot + radius * (0.35f + 0.8f * corner.y), level.y, 1.0f);
  result.clipPosition = mul(worldPosition, g_viewProjection);
  result.worldPosition = worldPosition.xyz;
  result.corner = corner;
  result.seed = seed;
  return result;
}

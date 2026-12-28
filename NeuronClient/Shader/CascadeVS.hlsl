// The falling water's vertex stage (ADR-100): four sheets, each bent as water bends that comes over an edge,
// and the plane of the pool they land in. Nothing comes from the input assembler: the draw counts corners,
// and instances count the sheets, the pool being the last.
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

static const float GRAVITY = 9.81f;

static const uint SHEETS = 4u; // also in CascadePS
static const uint ROWS = 24u;  // also in CascadePipeline.cpp

static const float SHEETS_APART_METERS = 0.32f;
static const float FIRST_SHEET_METERS = -0.1f;
static const float WIDER_METERS = 0.6f; // beyond the fall's own width, for an edge that is not a line

static const float FOAM_BEFORE_METERS = 1.5f; // behind where the water lands
static const float FOAM_REACH_METERS = 13.0f; // and before it
static const float FOAM_WIDER_METERS = 4.0f;
static const float FOAM_LIFT_METERS = 0.03f;

struct VertexOutput
{
  float4 clipPosition : SV_Position;
  float3 worldPosition : WORLDPOSITION;
  // Along the fall in meters, and the seconds the water has fallen; or the meters out from where it lands, on the pool.
  float2 place : PLACE;
  nointerpolation uint sheet : SHEET;
};

VertexOutput main(uint _vertex : SV_VertexID, uint _sheet : SV_InstanceID)
{
  static const uint2 CORNERS[6] = {uint2(0, 0), uint2(1, 0), uint2(0, 1), uint2(0, 1), uint2(1, 0), uint2(1, 1)};
  uint2 corner = CORNERS[_vertex % 6u];
  float side = float(corner.x) * 2.0f - 1.0f;
  float part = float(_vertex / 6u + corner.y) / float(ROWS);

  float along;
  float outward;
  float height;
  float2 place;
  if (_sheet < SHEETS)
  {
    // Rows are even in time and not in height, so that time runs straight between two of them.
    float fallSeconds = sqrt(2.0f * (g_lip.y - g_foot) / GRAVITY);
    float seconds = fallSeconds * part;
    along = side * (g_halfWidth + WIDER_METERS * g_scale);
    outward = (FIRST_SHEET_METERS + SHEETS_APART_METERS * float(_sheet)) * g_scale + g_run * part;
    height = g_lip.y - 0.5f * GRAVITY * seconds * seconds;
    place = float2(along, seconds);
  }
  else
  {
    along = side * (g_halfWidth + FOAM_WIDER_METERS * g_scale);
    float reach = lerp(-FOAM_BEFORE_METERS, FOAM_REACH_METERS, part) * g_scale;
    outward = g_run + reach;
    height = g_pool + FOAM_LIFT_METERS;
    place = float2(along, reach);
  }

  VertexOutput result;
  float2 level = g_lip.xz + g_along * along + g_outward * outward;
  float4 worldPosition = float4(level.x, height, level.y, 1.0f);
  result.clipPosition = mul(worldPosition, g_viewProjection);
  result.worldPosition = worldPosition.xyz;
  result.place = place;
  result.sheet = _sheet;
  return result;
}

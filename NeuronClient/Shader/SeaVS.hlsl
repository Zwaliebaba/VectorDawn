// The sea's vertex stage (ADR-107). The sea is rings of square cells around the camera, each ring's cells twice as large as
// those of the ring inside it, and its corners go round as those of water do (Gerstner's waves). All of it is made from the
// number of the vertex, the ring's number and the time. A corner works out its whole triangle, for the way the facet faces.
// The constant buffers are declared in both stages, because Shader/ holds no include files.

// Neuron::PointLight, field for field, and Neuron::MAX_POINT_LIGHTS.
struct FightLight
{
  float3 place;
  float reach;
  float3 color;
  float unused;
};

static const uint MOST_FIGHT_LIGHTS = 12;
static const uint MOST_SHADES = 12; // Neuron::MAX_GROUND_SHADES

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
  row_major float4x4 g_worldToStillShadow;
  row_major float4x4 g_worldToMovingShadow;
  float2 g_stillShadowTexel;
  float2 g_movingShadowTexel;
  float2 g_groundLightFirst;
  float g_groundLightPerMeter;
  uint g_groundLightBlocks;
  FightLight g_fightLights[MOST_FIGHT_LIGHTS];
  float3 g_zenithColor;
  uint g_fightLightCount;
  float4 g_shades[MOST_SHADES]; // Neuron::GroundShade: the middle of a ball, and its radius
  uint g_shadeCount;
};

// Neuron::SeaPipeline's constants, field for field.
cbuffer Sea : register(b1)
{
  float g_seconds;
  float g_seaHeight;     // of the still sea
  float g_cellMeters;    // the side of a cell nearest to the camera
  uint g_ringCells;      // how many cells a ring is wide
  float2 g_depthFirst;   // where the map of the depth starts, as X and Z
  float g_depthPerMeter; // how many of its places a meter has
  uint g_depthSide;      // and how many a side has
};

StructuredBuffer<float> g_depths : register(t2);

// How deep the still sea is at a place. Past the edge of the map it is as at its edge.
float DepthAt(float2 _place)
{
  float2 at = clamp((_place - g_depthFirst) * g_depthPerMeter, 0.0f, float(g_depthSide) - 1.001f);
  uint2 low = uint2(at);
  float2 within = at - float2(low);
  uint first = low.y * g_depthSide + low.x;
  return lerp(lerp(g_depths[first], g_depths[first + 1u], within.x),
              lerp(g_depths[first + g_depthSide], g_depths[first + g_depthSide + 1u], within.x), within.y);
}

struct VertexOutput
{
  float4 clipPosition : SV_Position;
  float3 worldPosition : WORLDPOSITION;
  nointerpolation float3 normal : NORMAL;
  nointerpolation float pick : PICK;       // by chance, from 0 to 1, for each facet
  nointerpolation float gathered : GATHERED; // how much the waves push the water together there: crests break where it is most
  nointerpolation float rise : RISE;       // over the still sea, in meters
};

// A number from 0 to 1 that looks drawn by chance, the same for the same cell.
float Chance(int _x, int _y)
{
  uint hash = uint(_x) * 0x9E3779B9u + uint(_y) * 0x85EBCA6Bu + 0x27D4EB2Fu;
  hash ^= hash >> 16;
  hash *= 0x7FEB352Du;
  hash ^= hash >> 15;
  hash *= 0x846CA68Bu;
  hash ^= hash >> 16;
  return float(hash & 0xFFFFu) / 65535.0f;
}

float Noise(float2 _at)
{
  float2 cell = floor(_at);
  float2 within = _at - cell;
  within = within * within * (3.0f - 2.0f * within);
  int2 corner = int2(cell);
  return lerp(lerp(Chance(corner.x, corner.y), Chance(corner.x + 1, corner.y), within.x),
              lerp(Chance(corner.x, corner.y + 1), Chance(corner.x + 1, corner.y + 1), within.x), within.y);
}

static const uint WAVES = 6u;
// From crest to crest, how high a crest stands, and which way it runs as X and Z: toward the land, each a little off the others.
static const float4 WAVE[WAVES] = {float4(118.0f, 1.55f, 0.94f, 0.34f),  float4(71.0f, 0.95f, 0.97f, -0.26f),
                                   float4(43.0f, 0.62f, 0.80f, 0.60f),   float4(26.0f, 0.40f, 0.99f, 0.10f),
                                   float4(15.5f, 0.24f, 0.72f, -0.69f),  float4(9.2f, 0.13f, 0.88f, 0.47f)};
static const float GRAVITY = 9.81f;
static const float PACE = 0.85f;       // of the speed that water has: slower looks larger
static const float STEEPEST = 0.30f;   // how far a corner goes sideways: at 1 a crest is a cusp
static const float CALM_DEPTH = 0.8f;  // no wave where it is less deep, which is where somebody wades (ADR-082)
static const float LAND_DEPTH = -2.5f; // where the map says this, the ground hides the sea
static const float LARGEST_HIDDEN_CELL = 8.0f; // a larger cell may reach over land to the water behind it

// A corner of the sea that is `_far` from the camera, and how much the water is pushed together there.
float3 CornerAt(float2 _place, float _far, out float _gathered)
{
  float depth = DepthAt(_place);
  float3 corner = float3(_place.x, g_seaHeight, _place.y);
  _gathered = 0.0f;
  // Waves come in sets: here the sea is higher for a while, and there lower.
  float sets = 0.65f + 0.7f * Noise(_place * 0.006f - g_seconds * float2(0.03f, 0.01f));
  for (uint index = 0u; index < WAVES; ++index)
  {
    float4 wave = WAVE[index];
    float perMeter = 6.2831853f / wave.x;
    // The longer a wave, the sooner it feels the ground. Far off, where a cell is no smaller than the wave, it is left out.
    float height = wave.y * sets * saturate((depth - CALM_DEPTH) / (wave.x * 0.085f + 0.4f)) * (1.0f - smoothstep(wave.x * 7.0f, wave.x * 13.0f, _far));
    float upward;
    float sideways;
    sincos(perMeter * dot(wave.zw, _place) - sqrt(GRAVITY * perMeter) * PACE * g_seconds + float(index) * 2.1f, upward, sideways);
    float sharp = min(1.17f / float(WAVES), STEEPEST) / (perMeter * wave.y);
    corner.xz += wave.zw * (sharp * height * sideways);
    corner.y += height * upward;
    _gathered += sharp * height * perMeter * upward;
  }
  return corner;
}

// The corner of a cell. Where a ring meets the next, every other corner of its edge lies between two corners of the larger
// cells, and has to lie on the line between them, or the sea would have a slit there.
float3 CornerOf(int2 _corner, int2 _middle, float _cell, float2 _eye, out float _gathered)
{
  int2 from = _corner - _middle;
  int reach = int(g_ringCells) / 2;
  int2 between = int2(0, 0);
  if (abs(from.x) == reach && (from.y & 1) != 0)
  {
    between.y = 1;
  }
  if (abs(from.y) == reach && (from.x & 1) != 0)
  {
    between.x = 1;
  }
  float2 place = float2(_corner) * _cell;
  if (all(between == 0))
  {
    return CornerAt(place, length(place - _eye), _gathered);
  }
  float2 step = float2(between) * _cell;
  float gatheredBefore;
  float gatheredAfter;
  float3 before = CornerAt(place - step, length(place - step - _eye), gatheredBefore);
  float3 after = CornerAt(place + step, length(place + step - _eye), gatheredAfter);
  _gathered = 0.5f * (gatheredBefore + gatheredAfter);
  return 0.5f * (before + after);
}

VertexOutput main(uint _vertex : SV_VertexID, uint _ring : SV_InstanceID)
{
  // The six corners of a cell as two triangles, cut one way in every other cell and the other way in the rest.
  static const int2 CORNERS[2][6] = {{int2(0, 0), int2(0, 1), int2(1, 0), int2(1, 0), int2(0, 1), int2(1, 1)},
                                     {int2(0, 0), int2(1, 1), int2(1, 0), int2(0, 0), int2(0, 1), int2(1, 1)}};
  VertexOutput result;
  result.clipPosition = float4(0.0f, 0.0f, -1.0f, 1.0f); // behind the camera, which is how a triangle is left out
  result.worldPosition = float3(0.0f, 0.0f, 0.0f);
  result.normal = float3(0.0f, 1.0f, 0.0f);
  result.pick = 0.0f;
  result.gathered = 0.0f;
  result.rise = 0.0f;

  float cellMeters = g_cellMeters * float(1u << _ring);
  float2 eye = g_cameraPosition.xz;
  // A ring moves by two of its cells at a time, so that its edge stays on corners of the ring around it.
  int2 middle = int2(floor(eye / (2.0f * cellMeters))) * 2;
  uint number = _vertex / 6u;
  int2 cell = int2(number % g_ringCells, number / g_ringCells) - int(g_ringCells) / 2 + middle;
  if (_ring > 0u)
  {
    int2 from = cell - int2(floor(eye / cellMeters));
    int hole = int(g_ringCells) / 4;
    if (all(from >= -hole) && all(from < hole))
    {
      return result; // the ring inside lies here
    }
  }
  float2 center = (float2(cell) + 0.5f) * cellMeters;
  if (mul(float4(center.x, g_seaHeight, center.y, 1.0f), g_viewProjection).w < -2.0f * cellMeters - 10.0f)
  {
    return result; // behind the camera
  }

  uint first = _vertex % 6u / 3u * 3u;
  int cut = (cell.x + cell.y) & 1;
  int2 corners[3];
  float deepest = -1000.0f;
  for (uint index = 0u; index < 3u; ++index)
  {
    corners[index] = cell + CORNERS[cut][first + index];
    deepest = max(deepest, DepthAt(float2(corners[index]) * cellMeters));
  }
  if (deepest < LAND_DEPTH && cellMeters < LARGEST_HIDDEN_CELL)
  {
    return result;
  }
  float3 places[3];
  float gathered[3];
  for (uint corner = 0u; corner < 3u; ++corner)
  {
    places[corner] = CornerOf(corners[corner], middle, cellMeters, eye, gathered[corner]);
  }
  float3 normal = normalize(cross(places[1] - places[0], places[2] - places[0]));
  uint own = _vertex % 3u;
  result.clipPosition = mul(float4(places[own], 1.0f), g_viewProjection);
  result.worldPosition = places[own];
  result.normal = normal.y < 0.0f ? -normal : normal;
  result.pick = Chance(cell.x * 2 + int(first / 3u), cell.y);
  result.gathered = (gathered[0] + gathered[1] + gathered[2]) / 3.0f;
  result.rise = (places[0].y + places[1].y + places[2].y) / 3.0f - g_seaHeight;
  return result;
}

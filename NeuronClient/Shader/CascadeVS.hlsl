// The falling water's vertex stage (ADR-105). Everything is triangles that are worked out from the draw's counters,
// the fall and the time: sheets whose corners the water carries, lumps that leave them, drops that leap where they
// land, and flakes of foam that drift out on the pool. A triangle is one facet, so each of its corners works out all
// three, and with them the facet's one color. One that is not there at this moment is put outside the picture.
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

// Neuron::Cascade, the time and what is drawn of it, field for field.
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
  float g_scale;    // how large its pieces are; one for a fall about nine meters wide
  float g_seconds;
  uint g_columns; // of a sheet
  uint g_part;    // which of the pieces below this draw is
};

static const uint PART_SHEETS = 0u; // also in CascadePipeline.cpp, all four
static const uint PART_LUMPS = 1u;
static const uint PART_DROPS = 2u;
static const uint PART_FLAKES = 3u;

static const float GRAVITY = 9.81f;
static const float STEP_SECONDS = 0.105f; // also in Cascade.h
static const uint SHEETS = 4u;            // also in Cascade.h
// How much water has to come over the lip for each sheet to be closed there, from the rock outward.
static const float SHEET_NEEDS[SHEETS] = {0.22f, 0.38f, 0.49f, 0.57f};
static const float SHEETS_APART_METERS = 0.42f;

static const float THIN_HIDES = 0.05f; // of what lies behind one sheet, where it is about to tear, and where it is thick
static const float THICK_HIDES = 0.88f;

static const float FOAM_LIFT_METERS = 0.03f;
static const float FOAM_REACH_METERS = 9.0f;

// White water, its shade, and water that has no air in it yet, as sRGB.
static const float3 WHITE = float3(0.93f, 0.965f, 0.98f);
static const float3 SHADE = float3(0.60f, 0.76f, 0.84f);
static const float3 GLASS = float3(0.20f, 0.47f, 0.52f);

struct VertexOutput
{
  float4 clipPosition : SV_Position;
  float3 worldPosition : WORLDPOSITION;
  nointerpolation float4 color : COLOR; // and how much of what lies behind it hides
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

float3 Linear(float3 _srgb)
{
  return pow(abs(_srgb), 2.2f);
}

VertexOutput Nothing()
{
  VertexOutput result;
  result.clipPosition = float4(0.0f, 0.0f, -1.0f, 1.0f);
  result.worldPosition = float3(0.0f, 0.0f, 0.0f);
  result.color = float4(0.0f, 0.0f, 0.0f, 0.0f);
  return result;
}

VertexOutput Shown(float3 _worldPosition, float3 _color, float _hides)
{
  VertexOutput result;
  result.clipPosition = mul(float4(_worldPosition, 1.0f), g_viewProjection);
  result.worldPosition = _worldPosition;
  result.color = float4(_color, _hides);
  return result;
}

// White water is lit from both sides, for the sun goes some way through it.
float3 LitWater(float3 _albedo, float3 _normal, float _open)
{
  float3 ambient = lerp(g_groundColor, g_skyColor, _normal.y * 0.5f + 0.5f);
  float sun = saturate((dot(_normal, g_towardSun) + 0.25f) / 1.25f);
  return _albedo * _open * (ambient * 1.25f + g_sunColor * (sun * 0.62f + 0.12f));
}

float3 InFall(float _along, float _outward, float _height)
{
  float2 level = g_lip.xz + g_along * _along + g_outward * _outward;
  return float3(level.x, _height, level.y);
}

float FallSeconds()
{
  return sqrt(2.0f * max(g_lip.y - g_foot, 0.1f) / GRAVITY);
}

float LandingHeight()
{
  return max(g_foot, g_hasPool != 0.0f ? g_pool : g_foot);
}

// How much water comes over the lip at a place along it and at a moment: strands that stay, and surges that pass.
float Surge(float _along, float _bornSeconds)
{
  float place = _along / g_scale + g_lip.x;
  return 0.42f * Noise(float2(place * 0.42f, 3.7f)) + 0.36f * Noise(float2(place * 0.5f + 9.0f, _bornSeconds * 1.5f)) +
         0.22f * Noise(float2(place * 1.9f, _bornSeconds * 5.0f + 5.0f));
}

// Where the water comes in strands and where the rock shows between them. It is the same for all the sheets, or each would
// close the gaps of the others. The strands wander slowly.
float Strand(float _along, float _bornSeconds)
{
  float place = _along / g_scale + g_lip.x;
  return 0.65f * Noise(float2(place * 1.15f, _bornSeconds * 0.45f)) + 0.35f * Noise(float2(place * 2.9f + 17.0f, _bornSeconds * 1.3f));
}

struct SheetCorner
{
  float along;
  float3 place;
  float thick;
  float age;
  float edge;
};

// A corner keeps the moment it came over the lip, and falls from there: so a sheet stretches as falling water does.
SheetCorner SheetCornerAt(int _column, int _born, int _sheet)
{
  SheetCorner corner;
  float wide = 2.0f * g_halfWidth / float(g_columns);
  float along = (float(_column) + 0.5f * float(_born & 1) + 0.42f * (Chance(_column + _sheet * 57, _born) - 0.5f)) * wide - g_halfWidth;
  corner.along = along;
  float bornSeconds = float(_born) * STEP_SECONDS;
  float fallSeconds = FallSeconds();
  corner.age =
    clamp(g_seconds - bornSeconds + (Chance(_column * 3 + _sheet, _born + 11) - 0.5f) * STEP_SECONDS * 0.8f, 0.0f, fallSeconds);
  float share = corner.age / fallSeconds;
  corner.thick = Surge(along + float(_sheet) * 2.3f, bornSeconds);
  corner.edge = 1.0f - smoothstep(g_halfWidth * 0.66f, g_halfWidth, abs(along));
  float relief = (corner.thick - 0.4f) * 1.45f * g_scale * smoothstep(0.0f, 0.35f, share);
  float outward = (-0.25f + SHEETS_APART_METERS * float(_sheet)) * g_scale * saturate(share * 4.0f + 0.3f) +
                  g_run * share * (0.9f + 0.25f * corner.thick) + relief;
  corner.place = InFall(along * (1.0f + 0.10f * share), outward, g_lip.y - 0.5f * GRAVITY * corner.age * corner.age);
  return corner;
}

VertexOutput SheetVertex(uint _vertex, uint _sheet)
{
  static const uint2 CORNERS[6] = {uint2(0, 0), uint2(1, 0), uint2(0, 1), uint2(1, 0), uint2(1, 1), uint2(0, 1)};
  uint quad = _vertex / 6u;
  uint side = _vertex % 6u / 3u;
  int column = int(quad % g_columns);
  int born = int(floor(g_seconds / STEP_SECONDS)) + 1 - int(quad / g_columns);
  SheetCorner corners[3];
  for (uint index = 0u; index < 3u; ++index)
  {
    uint2 corner = CORNERS[side * 3u + index];
    corners[index] = SheetCornerAt(column + int(corner.x), born - int(corner.y), int(_sheet));
  }
  float age = (corners[0].age + corners[1].age + corners[2].age) / 3.0f;
  float thick = (corners[0].thick + corners[1].thick + corners[2].thick) / 3.0f;
  float edge = (corners[0].edge + corners[1].edge + corners[2].edge) / 3.0f;
  float share = age / FallSeconds();
  // A sheet tears where little water came over, more so the farther it has fallen, and toward the sides.
  float pick = Chance(column * 2 + int(side) + int(_sheet) * 97, born);
  float needs = SHEET_NEEDS[_sheet] + (_sheet == 0u ? 0.10f : 0.05f) * share + (pick - 0.5f) * 0.10f + (1.0f - edge) * 0.42f;
  if (thick < needs || age <= 0.0f)
  {
    return Nothing();
  }
  float3 normal = cross(corners[1].place - corners[0].place, corners[2].place - corners[0].place);
  normal /= max(length(normal), 1.0e-6f);
  if (dot(normal, float3(g_outward.x, 0.35f, g_outward.y)) < 0.0f)
  {
    normal = -normal;
  }
  // Clear where it bends over the lip, and white once there is air in it.
  float airy = saturate(age * 1.9f - 0.15f + (thick - 0.45f) * 1.2f + float(_sheet) * 0.18f);
  float body = saturate((thick - SHEET_NEEDS[_sheet]) * 2.6f + 0.15f * float(_sheet) + (pick - 0.5f) * 0.32f);
  float3 albedo = lerp(Linear(GLASS), lerp(Linear(SHADE), Linear(WHITE), body), airy);
  // Thin water lets the rock behind it through, and thick white water does not.
  float between = 0.0f;
  for (uint corner = 0u; corner < 3u; ++corner)
  {
    between += Strand(corners[corner].along, float(born) * STEP_SECONDS) / 3.0f;
  }
  float hides = lerp(THIN_HIDES, THICK_HIDES, smoothstep(0.44f, 0.64f, between + 0.35f * (thick - needs) + 0.10f * (pick - 0.5f))) * lerp(0.6f, 1.0f, airy);
  float open = lerp(0.62f, 1.0f, saturate(0.33f * float(_sheet) + body * 0.5f));
  return Shown(corners[_vertex % 3u].place, LitWater(albedo, normal, open), hides);
}

// A lump of water that has left the sheets: a long shard that points the way it falls.
VertexOutput LumpVertex(uint _vertex, int _lump)
{
  float fallSeconds = FallSeconds();
  float turns = g_seconds / (fallSeconds * 1.02f + 0.5f * Chance(_lump, 1)) + Chance(_lump, 2);
  int turn = int(floor(turns));
  float age = frac(turns) * (fallSeconds * 1.02f + 0.5f * Chance(_lump, 1));
  float along = (Chance(_lump, turn + 100) * 2.0f - 1.0f) * g_halfWidth * 0.97f;
  float surge = Surge(along, g_seconds - age);
  float height = g_lip.y - 0.5f * GRAVITY * age * age + 0.25f * Chance(_lump, turn + 5) * age;
  if (surge < 0.42f + 0.2f * Chance(_lump, turn + 9) || age < 0.12f || height < g_foot)
  {
    return Nothing();
  }
  float push = (0.6f + 1.9f * Chance(_lump, turn + 7)) * 0.55f;
  float sway = (Chance(_lump, turn + 13) - 0.5f) * 1.1f;
  float outSpeed = g_run / fallSeconds + push * sqrt(g_scale);
  float3 middle = InFall(along + sway * age, (0.5f + 0.6f * surge) * g_scale + outSpeed * age, height);
  float speed = GRAVITY * age;
  float2 level = g_outward * outSpeed + g_along * sway;
  float3 way = normalize(float3(level.x, -speed - 0.3f, level.y));
  float3 side = normalize(cross(way, float3(g_outward.x, 0.01f, g_outward.y)));
  float3 front = cross(side, way);
  float chance = Chance(_lump, 3);
  float wide = (0.07f + 0.17f * chance * chance) * g_scale * saturate(age * 4.0f);
  float tall = wide * (1.6f + speed * 0.32f);

  float3 ring[4] = {side * wide, front * wide, -side * wide, -front * wide};
  uint face = _vertex / 3u;
  float3 corners[3] = {ring[face % 4u], ring[(face + 1u) % 4u], face < 4u ? way * tall * 0.55f : -way * tall * 1.45f};
  float3 normal = cross(corners[1] - corners[0], corners[2] - corners[0]);
  normal /= max(length(normal), 1.0e-9f);
  if (dot(normal, corners[0] + corners[1]) < 0.0f)
  {
    normal = -normal;
  }
  float3 albedo = lerp(Linear(SHADE), Linear(WHITE), 0.45f + 0.55f * Chance(_lump, turn));
  return Shown(middle + corners[_vertex % 3u], LitWater(albedo, normal, 1.0f), 0.85f);
}

// What leaps where the water lands: many low, a few high, slowed by the air, and more of it where much comes down.
VertexOutput DropVertex(uint _vertex, int _drop)
{
  float hard = sqrt(max(g_lip.y - g_foot, 1.0f) / 18.0f) * sqrt(min(g_scale, 2.0f));
  float high = pow(Chance(_drop, 1), 2.6f);
  float upSpeed = (1.6f + 8.2f * high) * hard;
  float life = 1.75f * upSpeed / GRAVITY;
  float turns = g_seconds / (life + 0.1f) + Chance(_drop, 2);
  int turn = int(floor(turns));
  float age = frac(turns) * (life + 0.1f);
  float along = (Chance(_drop, turn + 100) * 2.0f - 1.0f) * g_halfWidth * 1.03f;
  float surge = Surge(along, g_seconds - age - FallSeconds());
  if (age > life || surge < 0.30f + 0.25f * high)
  {
    return Nothing();
  }
  float slowed = (1.0f - exp(-1.1f * age)) / 1.1f;
  float outSpeed = (-0.8f + 5.2f * Chance(_drop, turn + 3)) * hard;
  float sideSpeed = (Chance(_drop, turn + 4) - 0.5f) * 4.6f * hard;
  float landing = LandingHeight();
  float height = landing + upSpeed * (0.7f + 0.75f * surge) * slowed - 0.5f * GRAVITY * age * age * 0.78f;
  if (height < landing - 0.1f)
  {
    return Nothing();
  }
  float3 middle = InFall(along + sideSpeed * slowed, g_run + 0.5f * g_scale + outSpeed * slowed, height);
  float size = lerp(0.045f, 0.21f, pow(Chance(_drop, 5), 3.0f)) * sqrt(g_scale) * (1.0f - 0.5f * age / life);
  float sine;
  float cosine;
  sincos(g_seconds * (Chance(_drop, 6) - 0.5f) * 14.0f + Chance(_drop, 7) * 6.2831853f, sine, cosine);
  float3 across = float3(cosine, 0.3f, sine) * size;
  float3 ahead = float3(-sine, 0.2f, cosine) * size;

  float3 points[4] = {across - ahead * 0.6f, -across - ahead * 0.6f, ahead, float3(sine * 0.3f, 1.5f, cosine * 0.2f) * size};
  static const uint CORNERS[12] = {0, 1, 3, 1, 2, 3, 2, 0, 3, 0, 2, 1};
  uint first = _vertex / 3u * 3u;
  float3 a = points[CORNERS[first]];
  float3 b = points[CORNERS[first + 1u]];
  float3 c = points[CORNERS[first + 2u]];
  float3 normal = normalize(cross(b - a, c - a));
  if (dot(normal, a + b + c - (points[0] + points[1] + points[2] + points[3]) * 0.75f) < 0.0f)
  {
    normal = -normal;
  }
  return Shown(middle + points[CORNERS[_vertex]], LitWater(Linear(WHITE), normal, 1.05f), 1.0f);
}

// Foam: flat flakes that are born where the water lands and drift out on the pool, slower and smaller as they go.
VertexOutput FlakeVertex(uint _vertex, int _flake)
{
  float life = 3.0f + 5.0f * Chance(_flake, 1);
  float turns = g_seconds / life + Chance(_flake, 2);
  int turn = int(floor(turns));
  float share = frac(turns);
  float reach = FOAM_REACH_METERS * g_scale * (0.25f + 0.75f * Chance(_flake, turn + 3)) * (1.0f - exp(-2.2f * share));
  float along = (Chance(_flake, turn + 4) * 2.0f - 1.0f) * g_halfWidth * 1.05f;
  float outward = g_run + (Chance(_flake, turn + 5) * 1.8f - 0.8f) * g_scale + reach;
  // It drifts apart to the sides as well.
  along += (Chance(_flake, turn + 6) - 0.5f + along / g_halfWidth * 0.35f) * reach;
  float size = g_scale * (0.16f + 0.34f * Chance(_flake, 7)) * smoothstep(0.0f, 0.06f, share) * (1.0f - share * share);
  // No two of them lie at one height, or they would flicker where they cross.
  float height = LandingHeight() + FOAM_LIFT_METERS * (1.0f + Chance(_flake, 8));

  static const float2 CORNERS[6] = {float2(-1, 0), float2(0, 1), float2(1, 0), float2(-1, 0), float2(1, 0), float2(0, -1)};
  float sine;
  float cosine;
  sincos(Chance(_flake, 9) * 6.2831853f + share * (Chance(_flake, 10) - 0.5f) * 2.0f, sine, cosine);
  float2 corner = CORNERS[_vertex] * float2(1.35f, 0.55f + 0.5f * Chance(_flake, 11)) * size;
  float3 normal = normalize(float3(Chance(_flake, 12) - 0.5f, 2.2f, Chance(_flake, 13 + int(_vertex / 3u)) - 0.5f));
  float3 albedo = lerp(Linear(WHITE), Linear(SHADE), Chance(_flake, 14) * 0.6f + 0.4f * share);
  return Shown(InFall(along + corner.x * cosine - corner.y * sine, outward + corner.x * sine + corner.y * cosine, height),
               LitWater(albedo, normal, 1.0f), 0.9f);
}

VertexOutput main(uint _vertex : SV_VertexID, uint _instance : SV_InstanceID)
{
  switch (g_part)
  {
  case PART_SHEETS:
    return SheetVertex(_vertex, _instance);
  case PART_LUMPS:
    return LumpVertex(_vertex, int(_instance));
  case PART_DROPS:
    return DropVertex(_vertex, int(_instance));
  default: // PART_FLAKES
    return FlakeVertex(_vertex, int(_instance));
  }
}

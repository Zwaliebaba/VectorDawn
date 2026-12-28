// The falling water's pixel stage (ADR-100): flat shards of white water on each sheet, and foam on the pool.
// A shard is a piece of the fall's time and not of its height, so it speeds up and stretches as it falls.
// Lit as everything is, and thrown away between the shards, so that the sheets behind show.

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

static const uint SHEETS = 4u; // also in CascadeVS

// Each sheet from the rock outward: how wide its shards are, how many seconds long, and how many of them there are.
// The one at the rock is closed.
static const float SHARD_WIDE_METERS[SHEETS] = {1.1f, 0.8f, 0.6f, 0.45f};
static const float SHARD_LONG_SECONDS[SHEETS] = {0.42f, 0.36f, 0.30f, 0.24f};
static const float SHARD_COVER[SHEETS] = {1.10f, 0.72f, 0.50f, 0.30f};

static const float2 FOAM_METERS = float2(0.52f, 0.62f);
static const float FOAM_DRIFT_METERS_PER_SECOND = 1.1f;
static const float FOAM_FADES_OVER_METERS = 2.6f;

// White water, its shade, and the pale water of the river, as sRGB (the materials WhiteWater, WhiteWaterShade and RiverLight).
static const float3 WHITE = float3(221.0f, 231.0f, 234.0f) / 255.0f;
static const float3 SHADE = float3(169.0f, 192.0f, 203.0f) / 255.0f;
static const float3 PALE = float3(143.0f, 176.0f, 188.0f) / 255.0f;

struct PixelInput
{
  float4 clipPosition : SV_Position;
  float3 worldPosition : WORLDPOSITION;
  float2 place : PLACE;
  nointerpolation uint sheet : SHEET;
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

// Where the four samples of a pixel lie, from its middle and in pixels, as Direct3D has it.
static const float2 SAMPLE_PLACES[4] = {float2(-0.125f, -0.375f), float2(0.375f, -0.125f), float2(-0.375f, 0.125f), float2(0.125f, 0.375f)};

// The cell of a sheet's pattern that a place is in, and where in it, from its middle.
struct Cell
{
  int column;
  int row;
  float2 from;
  float pick; // by chance, from 0 to 1: which cells have a shard
};

Cell ShardCellAt(int _sheet, float2 _place)
{
  Cell cell;
  float across = _place.x / (SHARD_WIDE_METERS[_sheet] * g_scale) + float(_sheet) * 13.37f;
  cell.column = int(floor(across));
  // A shard keeps the moment it came over, and columns do not run quite alike.
  float down = (_place.y - g_seconds * (0.93f + 0.14f * Chance(cell.column, _sheet + 40))) / SHARD_LONG_SECONDS[_sheet] +
               Chance(cell.column, _sheet) * 7.0f;
  cell.row = int(floor(down));
  cell.from = float2(across - float(cell.column), down - float(cell.row)) - 0.5f;
  cell.pick = Chance(cell.column + _sheet * 31, cell.row);
  return cell;
}

// How far down the fall a place is, from 0 to 1.
float ShareOfFall(float _fallenSeconds)
{
  return saturate(0.5f * GRAVITY * _fallenSeconds * _fallenSeconds / (g_lip.y - g_foot));
}

bool HasShard(int _sheet, float2 _place, Cell _cell, float _clear)
{
  float ragged = abs(_place.x) + (Chance(_cell.column, _sheet + 90) - 0.5f) * 0.7f * g_scale;
  float edge = 1.0f - smoothstep(g_halfWidth - 1.1f * g_scale, g_halfWidth + 0.45f * g_scale, ragged);
  float keep = _sheet == 0 ? (edge > 0.5f ? 1.1f : edge * SHARD_COVER[0])
                           : SHARD_COVER[_sheet] * edge * (1.0f - 0.1f * ShareOfFall(_place.y));
  // A shard is a lens, a little askew.
  float lens =
    abs(_cell.from.x) * (1.0f + 0.5f * _cell.pick) + abs(_cell.from.y + (Chance(_cell.row, _cell.column) - 0.5f) * 0.25f) * 1.02f;
  bool closed = _sheet == 0 && edge >= 0.95f;
  return _cell.pick < keep && (closed || lens <= 0.62f || _clear <= 0.0f);
}

Cell FlakeCellAt(float2 _place)
{
  Cell cell;
  float across = _place.x / g_scale / FOAM_METERS.x;
  cell.column = int(floor(across));
  float outflow = (_place.y / g_scale - g_seconds * FOAM_DRIFT_METERS_PER_SECOND) / FOAM_METERS.y + Chance(cell.column, 77) * 3.0f;
  cell.row = int(floor(outflow));
  cell.from = float2(across - float(cell.column), outflow - float(cell.row)) - 0.5f;
  cell.pick = Chance(cell.column, cell.row);
  return cell;
}

bool HasFlake(float2 _place, Cell _cell)
{
  float reach = _place.y / g_scale;
  float beside = max(0.0f, (abs(_place.x) - g_halfWidth) / g_scale);
  float away = sqrt(reach * reach + beside * beside * 2.0f);
  // The further out, the fewer of them and the smaller. Where the water lands they close up.
  float keep = 1.5f * exp(-away / FOAM_FADES_OVER_METERS);
  float size = 0.9f * saturate((keep - _cell.pick) * 1.6f + 0.15f);
  // Each is a flake with four edges, turned its own way.
  float turn = (Chance(_cell.column + 7, _cell.row) - 0.5f) * 1.4f;
  float2 from = float2(_cell.from.x + _cell.from.y * turn, _cell.from.y - _cell.from.x * turn) +
                (Chance(_cell.row, _cell.column + 3) - 0.5f) * 0.3f;
  return g_hasPool != 0.0f && _cell.pick < keep &&
         abs(from.x) * (0.9f + 0.9f * _cell.pick) + abs(from.y) * (1.5f - 0.6f * _cell.pick) < size;
}

struct PixelOutput
{
  float4 color : SV_Target;
  uint samples : SV_Coverage;
};

PixelOutput main(PixelInput _input)
{
  float2 perPixelRight = ddx(_input.place);
  float2 perPixelDown = ddy(_input.place);
  bool isPool = _input.sheet >= SHEETS;
  int sheet = int(min(_input.sheet, SHEETS - 1u));
  // Far off, where a shard is smaller than a pixel, a sheet turns even instead of glittering.
  float2 span = abs(perPixelRight) + abs(perPixelDown);
  float clear = saturate(1.6f - 2.0f * max(span.x / (SHARD_WIDE_METERS[sheet] * g_scale), span.y / SHARD_LONG_SECONDS[sheet]));

  // The edges of the shards are not those of triangles, so which samples lie on one is worked out here (ADR-101).
  PixelOutput output;
  output.samples = 0u;
  float2 place = _input.place;
  Cell cell = (Cell)0;
  for (uint index = 0; index < 4u; ++index)
  {
    float2 there = _input.place + perPixelRight * SAMPLE_PLACES[index].x + perPixelDown * SAMPLE_PLACES[index].y;
    Cell thereCell;
    bool covered;
    if (isPool)
    {
      thereCell = FlakeCellAt(there);
      covered = HasFlake(there, thereCell);
    }
    else
    {
      thereCell = ShardCellAt(sheet, there);
      covered = HasShard(sheet, there, thereCell, clear);
    }
    if (covered)
    {
      output.samples |= 1u << index;
      place = there;
      cell = thereCell;
    }
  }
  if (output.samples == 0u)
  {
    discard;
  }

  float3 albedo;
  float3 normal;
  if (isPool)
  {
    albedo = lerp(Linear(WHITE), Linear(SHADE), Chance(cell.row, cell.column) * 0.7f);
    normal =
      normalize(float3((Chance(cell.column, cell.row + 5) - 0.5f) * 0.5f, 1.0f, (Chance(cell.column, cell.row + 9) - 0.5f) * 0.5f));
  }
  else
  {
    float share = ShareOfFall(place.y);
    float tone = lerp(0.5f, Chance(cell.column * 2 + sheet, cell.row * 3 + 5), clear);
    float strand = Noise(float2(place.x * 0.55f / g_scale + 3.0f, (place.y - g_seconds) * 2.2f));
    float3 white = Linear(WHITE);
    float3 shade = Linear(SHADE);
    albedo = sheet == 0 ? lerp(Linear(PALE), shade, 0.35f + 0.65f * tone) * 0.95f
                        : (tone * 0.45f + strand * 0.75f < 0.72f + 0.2f * share ? white : shade) * 1.12f;
    // Folded down its middle, so that its two halves catch the light as two facets.
    bool left = cell.from.x + (Chance(cell.row + 3, cell.column) - 0.5f) * 0.5f < 0.0f;
    float lean = lerp(0.0f, (left ? -0.30f : 0.16f) + (tone - 0.5f) * 0.2f, clear);
    normal = normalize(float3(g_outward.x + g_along.x * lean, 0.25f, g_outward.y + g_along.y * lean));
  }

  float3 ambient = lerp(g_groundColor, g_skyColor, normal.y * 0.5f + 0.5f);
  float3 lit = albedo * (ambient + g_sunColor * saturate(dot(normal, g_towardSun)));

  float distanceMeters = length(_input.worldPosition - g_cameraPosition);
  float fog = 1.0f - exp(-distanceMeters * g_fogPerMeter);
  float closing = g_fogEndMeters > 0.0f ? smoothstep(g_fogEndMeters * 0.5f, g_fogEndMeters, distanceMeters) : 0.0f;
  output.color = float4(lerp(lit, g_fogColor, lerp(fog, 1.0f, closing)), 0.0f); // none of it is a light of its own (ADR-049)
  return output;
}

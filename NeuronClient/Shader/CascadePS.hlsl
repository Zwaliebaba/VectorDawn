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

float4 main(PixelInput _input) : SV_Target
{
  // How much of the fall one pixel spans. Far off, where a shard is smaller than a pixel, a sheet turns even instead of glittering.
  float2 span = fwidth(_input.place);
  float3 albedo;
  float3 normal;
  if (_input.sheet < SHEETS)
  {
    int sheet = int(_input.sheet);
    float along = _input.place.x;
    float fallen = _input.place.y;
    float share = saturate(0.5f * GRAVITY * fallen * fallen / (g_lip.y - g_foot));
    float wide = SHARD_WIDE_METERS[sheet] * g_scale;
    float lasts = SHARD_LONG_SECONDS[sheet];

    float across = along / wide + float(sheet) * 13.37f;
    int column = int(floor(across));
    float fromMiddle = across - float(column) - 0.5f;
    // A shard keeps the moment it came over, and columns do not run quite alike.
    float down = (fallen - g_seconds * (0.93f + 0.14f * Chance(column, sheet + 40))) / lasts + Chance(column, sheet) * 7.0f;
    int row = int(floor(down));
    float fromCenter = down - float(row) - 0.5f;
    float pick = Chance(column + sheet * 31, row);
    float clear = saturate(1.6f - 2.0f * max(span.x / wide, span.y / lasts));

    float ragged = abs(along) + (Chance(column, sheet + 90) - 0.5f) * 0.7f * g_scale;
    float edge = 1.0f - smoothstep(g_halfWidth - 1.1f * g_scale, g_halfWidth + 0.45f * g_scale, ragged);
    float keep = sheet == 0 ? (edge > 0.5f ? 1.1f : edge * SHARD_COVER[0]) : SHARD_COVER[sheet] * edge * (1.0f - 0.1f * share);
    // A shard is a lens, a little askew.
    float lens = abs(fromMiddle) * (1.0f + 0.5f * pick) + abs(fromCenter + (Chance(row, column) - 0.5f) * 0.25f) * 1.02f;
    if (pick >= keep || ((sheet > 0 || edge < 0.95f) && lens > 0.62f && clear > 0.0f))
    {
      discard;
    }

    float tone = lerp(0.5f, Chance(column * 2 + sheet, row * 3 + 5), clear);
    float strand = Noise(float2(along * 0.55f / g_scale + 3.0f, (fallen - g_seconds) * 2.2f));
    float3 white = Linear(WHITE);
    float3 shade = Linear(SHADE);
    albedo = sheet == 0 ? lerp(Linear(PALE), shade, 0.35f + 0.65f * tone) * 0.95f
                        : (tone * 0.45f + strand * 0.75f < 0.72f + 0.2f * share ? white : shade) * 1.12f;
    // Folded down its middle, so that its two halves catch the light as two facets.
    bool left = fromMiddle + (Chance(row + 3, column) - 0.5f) * 0.5f < 0.0f;
    float lean = lerp(0.0f, (left ? -0.30f : 0.16f) + (tone - 0.5f) * 0.2f, clear);
    normal = normalize(float3(g_outward.x + g_along.x * lean, 0.25f, g_outward.y + g_along.y * lean));
  }
  else
  {
    float along = _input.place.x / g_scale;
    float reach = _input.place.y / g_scale;
    float beside = max(0.0f, (abs(_input.place.x) - g_halfWidth) / g_scale);
    float away = sqrt(reach * reach + beside * beside * 2.0f);
    float across = along / FOAM_METERS.x;
    int column = int(floor(across));
    float outflow = (reach - g_seconds * FOAM_DRIFT_METERS_PER_SECOND) / FOAM_METERS.y + Chance(column, 77) * 3.0f;
    int row = int(floor(outflow));
    float2 from = float2(across - float(column), outflow - float(row)) - 0.5f;
    float pick = Chance(column, row);
    // The further out, the fewer of them and the smaller. Where the water lands they close up.
    float keep = 1.5f * exp(-away / FOAM_FADES_OVER_METERS);
    float size = 0.9f * saturate((keep - pick) * 1.6f + 0.15f);
    // Each is a flake with four edges, turned its own way.
    float turn = (Chance(column + 7, row) - 0.5f) * 1.4f;
    from = float2(from.x + from.y * turn, from.y - from.x * turn) + (Chance(row, column + 3) - 0.5f) * 0.3f;
    if (g_hasPool == 0.0f || pick >= keep || abs(from.x) * (0.9f + 0.9f * pick) + abs(from.y) * (1.5f - 0.6f * pick) >= size)
    {
      discard;
    }
    albedo = lerp(Linear(WHITE), Linear(SHADE), Chance(row, column) * 0.7f);
    normal = normalize(float3((Chance(column, row + 5) - 0.5f) * 0.5f, 1.0f, (Chance(column, row + 9) - 0.5f) * 0.5f));
  }

  float3 ambient = lerp(g_groundColor, g_skyColor, normal.y * 0.5f + 0.5f);
  float3 lit = albedo * (ambient + g_sunColor * saturate(dot(normal, g_towardSun)));

  float distanceMeters = length(_input.worldPosition - g_cameraPosition);
  float fog = 1.0f - exp(-distanceMeters * g_fogPerMeter);
  float closing = g_fogEndMeters > 0.0f ? smoothstep(g_fogEndMeters * 0.5f, g_fogEndMeters, distanceMeters) : 0.0f;
  return float4(lerp(lit, g_fogColor, lerp(fog, 1.0f, closing)), 0.0f); // none of it is a light of its own (ADR-049)
}

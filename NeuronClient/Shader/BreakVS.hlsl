// The skinned pipeline's vertex stage for a body that comes apart (ADR-099): every triangle is posed as
// SkinnedVS poses it and then goes its own way. A corner has to know the triangle it is of, so nothing
// comes from the input assembler: the draw counts corners, and the mesh's own buffers are read here.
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

cbuffer Bones : register(b1)
{
  row_major float4x4 g_bones[32];
};

cbuffer Break : register(b3)
{
  float3 g_breakLight; // linear
  float g_breakAmount; // 0 is whole and 1 is gone
  float3 g_along;      // level, length one: what slices are cut across
  float g_sliceMeters; // how thick they are; zero comes apart in facets
  float3 g_origin;
  uint g_firstIndex;
};

ByteAddressBuffer g_vertices : register(t2); // Neuron::SkinnedVertex
ByteAddressBuffer g_indices : register(t3);  // 16 bits each

static const uint VERTEX_BYTES = 44;

// When the first piece lets go and how much later the last one does, and how long each then has, in parts of the whole.
static const float FIRST_LEAVES = 0.15f;
static const float LEAVE_OVER = 0.40f;
static const float PIECE_LASTS = 0.45f;
// A piece glows up over this long before it lets go, and once it has it cools to this part of that, so
// that the sun shows it as a facet and not as a spot of light.
static const float GLOW_UP = 0.12f;
static const float BREAK_BRIGHTNESS = 0.9f;
static const float COOLED = 0.45f;

// Of the facets this many fly, grown to be seen as facets, and the others go out where they are.
static const float FLYING_PART = 0.14f;
static const float FACET_GROWTH = 1.8f;
static const float FACET_RISE_METERS = 0.75f;
static const float FACET_SPREAD_METERS = 0.35f;
static const float FACET_TURN_RADIANS = 4.0f;

static const float SLICE_SLIDE_METERS = 0.30f;
// Slices jump from place to place, as a print head that has lost its count does.
static const float SLICE_JUMPS = 5.0f;

struct VertexOutput
{
  float4 clipPosition : SV_Position;
  float3 worldPosition : WORLDPOSITION;
  float3 worldNormal : NORMAL;
  float3 light : LIGHT;
};

struct Corner
{
  float3 position;
  float3 normal;
};

// Four numbers from 0 to 1 that look drawn by chance, the same whenever they are asked for.
float4 Chance(uint _number)
{
  uint4 hash = _number * uint4(0x9E3779B9u, 0x85EBCA6Bu, 0xC2B2AE35u, 0x27D4EB2Fu) + uint4(1u, 2u, 3u, 4u);
  hash ^= hash >> 16;
  hash *= 0x7FEB352Du;
  hash ^= hash >> 15;
  hash *= 0x846CA68Bu;
  hash ^= hash >> 16;
  return float4(hash & 0xFFFFu) / 65535.0f;
}

Corner CornerAt(uint _index)
{
  uint pair = g_indices.Load((_index * 2u) & ~3u);
  uint vertex = (_index & 1u) != 0u ? pair >> 16 : pair & 0xFFFFu;
  uint start = vertex * VERTEX_BYTES;
  float3 position = asfloat(g_vertices.Load3(start));
  float3 normal = asfloat(g_vertices.Load3(start + 12u));
  uint bones = g_vertices.Load(start + 24u);
  float4 weights = asfloat(g_vertices.Load4(start + 28u));
  float4x4 toWorld = g_bones[bones & 0xFFu] * weights.x + g_bones[(bones >> 8) & 0xFFu] * weights.y +
                     g_bones[(bones >> 16) & 0xFFu] * weights.z + g_bones[bones >> 24] * weights.w;
  Corner corner;
  corner.position = mul(float4(position, 1.0f), toWorld).xyz;
  corner.normal = mul(normal, (float3x3)toWorld);
  return corner;
}

float3 Turned(float3 _vector, float3 _axis, float _radians)
{
  float sine;
  float cosine;
  sincos(_radians, sine, cosine);
  return _vector * cosine + cross(_axis, _vector) * sine + _axis * dot(_axis, _vector) * (1.0f - cosine);
}

VertexOutput main(uint _vertex : SV_VertexID)
{
  uint corner = _vertex % 3u;
  uint first = g_firstIndex + _vertex - corner;
  Corner corners[3] = {CornerAt(first), CornerAt(first + 1u), CornerAt(first + 2u)};
  float3 middle = (corners[0].position + corners[1].position + corners[2].position) / 3.0f;

  float3 moved;
  float3 turnAxis = float3(0.0f, 1.0f, 0.0f);
  float turnRadians = 0.0f;
  float size;
  float leaves;
  float gone;
  float tone; // no two pieces glow quite alike
  if (g_sliceMeters > 0.0f)
  {
    int slice = (int)floor(dot(middle - g_origin, g_along) / g_sliceMeters);
    float4 chance = Chance((uint)(slice + 4096));
    leaves = FIRST_LEAVES + LEAVE_OVER * chance.x;
    gone = saturate((g_breakAmount - leaves) / PIECE_LASTS);
    tone = 0.6f + 0.4f * chance.z;
    // Each corner slides with the slice it is in itself, so a triangle that spans a cut is pulled along it:
    // the body shears in layers.
    int own = (int)floor(dot(corners[corner].position - g_origin, g_along) / g_sliceMeters);
    float4 ownChance = Chance((uint)(own + 4096));
    float slid = saturate((g_breakAmount - FIRST_LEAVES * 0.5f - LEAVE_OVER * 0.5f * ownChance.x) / PIECE_LASTS);
    float jumped = ceil(slid * SLICE_JUMPS) / SLICE_JUMPS;
    float3 across = float3(g_along.z, 0.0f, -g_along.x) * ((own & 1) != 0 ? 1.0f : -1.0f);
    moved = across * (SLICE_SLIDE_METERS * jumped * (0.3f + 0.7f * ownChance.y));
    size = 1.0f - smoothstep(0.5f, 1.0f, gone);
  }
  else
  {
    float4 chance = Chance(first);
    float4 other = Chance(first + 1u);
    leaves = FIRST_LEAVES + LEAVE_OVER * chance.x;
    gone = saturate((g_breakAmount - leaves) / PIECE_LASTS);
    tone = 0.4f + 0.6f * other.w;
    bool flies = chance.y < FLYING_PART;
    float3 outward = float3(chance.z - 0.5f, 0.0f, chance.w - 0.5f) * 2.0f;
    moved = flies ? outward * (FACET_SPREAD_METERS * gone) + float3(0.0f, FACET_RISE_METERS * gone * (0.4f + 0.6f * gone), 0.0f)
                  : float3(0.0f, 0.0f, 0.0f);
    turnAxis = normalize(other.xyz - 0.5f + float3(0.0f, 0.01f, 0.0f));
    turnRadians = flies ? FACET_TURN_RADIANS * gone : 0.0f;
    size = flies ? (1.0f + FACET_GROWTH * saturate(gone * 5.0f)) * (1.0f - gone * gone) : 1.0f - saturate(gone * 4.0f);
  }

  float3 place = middle + Turned(corners[corner].position - middle, turnAxis, turnRadians) * size + moved;

  VertexOutput result;
  result.clipPosition = mul(float4(place, 1.0f), g_viewProjection);
  result.worldPosition = place;
  result.worldNormal = Turned(corners[corner].normal, turnAxis, turnRadians);
  result.light = g_breakLight * (BREAK_BRIGHTNESS * tone * smoothstep(leaves - GLOW_UP, leaves, g_breakAmount) * lerp(1.0f, COOLED, saturate(gone * 3.0f)));
  return result;
}

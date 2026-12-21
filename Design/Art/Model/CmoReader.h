// CmoReader.h - header-only reader for Visual Studio .CMO meshes (C++17, no dependencies).
//
// Layout follows VSD3DStarter (CMO.h in DirectXTK). All matrices are stored exactly as in the
// file: row-major, row-vector convention (v' = v * M), so cmo::Float4x4 can be reinterpreted
// as DirectX::XMFLOAT4X4 and loaded with XMLoadFloat4x4.
//
//   cmo::Model model = cmo::Load(L"soldier.cmo");            // throws std::runtime_error
//   cmo::Mesh& mesh  = model.meshes[0];
//   // optional: cmo::ConvertHandedness(mesh, cmo::MirrorAxis::X);
//   const cmo::Clip* walk = cmo::FindClip(mesh, L"Walk");
//   std::vector<cmo::Float4x4> local, global, palette;
//   cmo::SamplePose(mesh, walk, timeSeconds, /*loop*/ true, local);
//   cmo::ComputeGlobals(mesh, local, global);                // bone -> model space
//   cmo::ComputeSkinPalette(mesh, global, palette);          // upload: skinned = mul(v, palette[i])
//
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace cmo
{
    struct Float4x4 { float m[4][4]; };

#pragma pack(push, 1)
    struct MaterialData
    {
        float    ambient[4];
        float    diffuse[4];
        float    specular[4];
        float    specularPower;
        float    emissive[4];
        Float4x4 uvTransform;
    };
    struct SubMesh
    {
        uint32_t materialIndex;
        uint32_t indexBufferIndex;
        uint32_t vertexBufferIndex;
        uint32_t startIndex;     // first index in the index buffer
        uint32_t primCount;      // triangle count
    };
    struct Vertex                // POSITION, NORMAL, TANGENT, COLOR (R8G8B8A8_UNORM), TEXCOORD
    {
        float    position[3];
        float    normal[3];
        float    tangent[4];
        uint32_t color;
        float    uv[2];
    };
    struct SkinningVertex        // BLENDINDICES (R32G32B32A32_UINT), BLENDWEIGHT
    {
        uint32_t boneIndex[4];
        float    boneWeight[4];
    };
    struct Extents
    {
        float center[3];
        float radius;
        float min[3];
        float max[3];
    };
    struct BoneData
    {
        int32_t  parent;         // -1 for a root
        Float4x4 invBind;        // model -> bone (bind pose)
        Float4x4 bind;           // bone -> model (bind pose)
        Float4x4 local;          // bone -> parent (bind pose)
    };
    struct KeyframeData
    {
        uint32_t bone;
        float    time;           // seconds
        Float4x4 transform;      // bone -> parent at this time
    };
#pragma pack(pop)

    static_assert(sizeof(MaterialData) == 132, "CMO struct size");
    static_assert(sizeof(SubMesh) == 20, "CMO struct size");
    static_assert(sizeof(Vertex) == 52, "CMO struct size");
    static_assert(sizeof(SkinningVertex) == 32, "CMO struct size");
    static_assert(sizeof(Extents) == 40, "CMO struct size");
    static_assert(sizeof(BoneData) == 196, "CMO struct size");
    static_assert(sizeof(KeyframeData) == 72, "CMO struct size");

    constexpr uint32_t kMaxTextures = 8;

    struct Material
    {
        std::wstring name;
        MaterialData data;
        std::wstring pixelShader;
        std::wstring textures[kMaxTextures];
    };
    struct Bone
    {
        std::wstring name;
        BoneData     data;
    };
    struct Key                   // decomposed keyframe; q is (x, y, z, w), usable as an XMVECTOR quaternion
    {
        float time;
        float t[3];
        float q[4];
        float s[3];
    };
    struct Clip
    {
        std::wstring                  name;
        float                         start = 0, end = 0;
        std::vector<KeyframeData>     keys;      // as stored in the file
        std::vector<std::vector<Key>> tracks;    // per bone, sorted by time
    };
    struct Mesh
    {
        std::wstring                             name;
        std::vector<Material>                    materials;
        std::vector<SubMesh>                     subMeshes;
        std::vector<std::vector<uint16_t>>       indexBuffers;
        std::vector<std::vector<Vertex>>         vertexBuffers;
        std::vector<std::vector<SkinningVertex>> skinningBuffers;  // empty, or parallel to vertexBuffers
        Extents                                  extents{};
        bool                                     hasSkeleton = false;
        std::vector<Bone>                        bones;
        std::vector<uint32_t>                    boneOrder;        // parents before children
        std::vector<Clip>                        clips;
    };
    struct Model
    {
        std::vector<Mesh> meshes;
    };

    // ------------------------------------------------------------------ small math (row-vector)
    inline Float4x4 Identity()
    {
        Float4x4 r{};
        r.m[0][0] = r.m[1][1] = r.m[2][2] = r.m[3][3] = 1.f;
        return r;
    }
    inline Float4x4 Mul(const Float4x4& a, const Float4x4& b)   // apply a, then b
    {
        Float4x4 r;
        for (int i = 0; i < 4; ++i)
            for (int j = 0; j < 4; ++j)
                r.m[i][j] = a.m[i][0] * b.m[0][j] + a.m[i][1] * b.m[1][j] + a.m[i][2] * b.m[2][j] + a.m[i][3] * b.m[3][j];
        return r;
    }
    inline void TransformPoint(const float p[3], const Float4x4& m, float out[3])
    {
        const float x = p[0], y = p[1], z = p[2];
        for (int j = 0; j < 3; ++j)
            out[j] = x * m.m[0][j] + y * m.m[1][j] + z * m.m[2][j] + m.m[3][j];
    }
    inline void TransformDirection(const float d[3], const Float4x4& m, float out[3])
    {
        const float x = d[0], y = d[1], z = d[2];
        for (int j = 0; j < 3; ++j)
            out[j] = x * m.m[0][j] + y * m.m[1][j] + z * m.m[2][j];
    }

    namespace detail
    {
        inline void Decompose(const Float4x4& M, Key& k)
        {
            float r[3][3];
            for (int i = 0; i < 3; ++i)
            {
                const float len = std::sqrt(M.m[i][0] * M.m[i][0] + M.m[i][1] * M.m[i][1] + M.m[i][2] * M.m[i][2]);
                k.s[i] = len;
                const float inv = len > 1e-12f ? 1.f / len : 0.f;
                for (int j = 0; j < 3; ++j) r[i][j] = M.m[i][j] * inv;
                k.t[i] = M.m[3][i];
            }
            const float det = r[0][0] * (r[1][1] * r[2][2] - r[1][2] * r[2][1])
                            - r[0][1] * (r[1][0] * r[2][2] - r[1][2] * r[2][0])
                            + r[0][2] * (r[1][0] * r[2][1] - r[1][1] * r[2][0]);
            if (det < 0.f)   // mirrored basis: fold the reflection into the X scale
            {
                k.s[0] = -k.s[0];
                for (int j = 0; j < 3; ++j) r[0][j] = -r[0][j];
            }
            // c(i,j) = column-vector rotation = transpose of the row-vector block
            auto c = [&r](int i, int j) { return r[j][i]; };
            float x, y, z, w;
            const float tr = c(0, 0) + c(1, 1) + c(2, 2);
            if (tr > 0.f)
            {
                const float s = 0.5f / std::sqrt(tr + 1.f);
                w = 0.25f / s; x = (c(2, 1) - c(1, 2)) * s; y = (c(0, 2) - c(2, 0)) * s; z = (c(1, 0) - c(0, 1)) * s;
            }
            else if (c(0, 0) > c(1, 1) && c(0, 0) > c(2, 2))
            {
                const float s = 2.f * std::sqrt(1.f + c(0, 0) - c(1, 1) - c(2, 2));
                w = (c(2, 1) - c(1, 2)) / s; x = 0.25f * s; y = (c(0, 1) + c(1, 0)) / s; z = (c(0, 2) + c(2, 0)) / s;
            }
            else if (c(1, 1) > c(2, 2))
            {
                const float s = 2.f * std::sqrt(1.f + c(1, 1) - c(0, 0) - c(2, 2));
                w = (c(0, 2) - c(2, 0)) / s; x = (c(0, 1) + c(1, 0)) / s; y = 0.25f * s; z = (c(1, 2) + c(2, 1)) / s;
            }
            else
            {
                const float s = 2.f * std::sqrt(1.f + c(2, 2) - c(0, 0) - c(1, 1));
                w = (c(1, 0) - c(0, 1)) / s; x = (c(0, 2) + c(2, 0)) / s; y = (c(1, 2) + c(2, 1)) / s; z = 0.25f * s;
            }
            const float n = std::sqrt(x * x + y * y + z * z + w * w);
            k.q[0] = x / n; k.q[1] = y / n; k.q[2] = z / n; k.q[3] = w / n;
        }

        inline Float4x4 Compose(const float t[3], const float q[4], const float s[3])
        {
            const float x = q[0], y = q[1], z = q[2], w = q[3];
            float c[3][3] = {
                { 1 - 2 * (y * y + z * z), 2 * (x * y - z * w),     2 * (x * z + y * w) },
                { 2 * (x * y + z * w),     1 - 2 * (x * x + z * z), 2 * (y * z - x * w) },
                { 2 * (x * z - y * w),     2 * (y * z + x * w),     1 - 2 * (x * x + y * y) } };
            Float4x4 M = Identity();
            for (int i = 0; i < 3; ++i)
            {
                for (int j = 0; j < 3; ++j) M.m[i][j] = c[j][i] * s[i];
                M.m[3][i] = t[i];
            }
            return M;
        }

        inline void Slerp(const float a[4], const float b[4], float u, float out[4])
        {
            float d = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
            const float sign = d < 0.f ? -1.f : 1.f;
            d *= sign;
            float wa = 1.f - u, wb = u;
            if (d < 0.9995f)
            {
                const float th = std::acos(d), sn = std::sin(th);
                wa = std::sin((1.f - u) * th) / sn;
                wb = std::sin(u * th) / sn;
            }
            float n = 0.f;
            for (int i = 0; i < 4; ++i) { out[i] = wa * a[i] + wb * sign * b[i]; n += out[i] * out[i]; }
            n = 1.f / std::sqrt(n);
            for (int i = 0; i < 4; ++i) out[i] *= n;
        }

        class Cursor
        {
        public:
            Cursor(const uint8_t* d, size_t n) : d_(d), n_(n) {}
            template <class T> T Pod()
            {
                T v; std::memcpy(&v, Take(sizeof(T)), sizeof(T)); return v;
            }
            template <class T> std::vector<T> Array(uint64_t count)
            {
                if (count > (n_ - o_) / sizeof(T)) throw std::runtime_error("CMO: unexpected end of file");
                std::vector<T> v(static_cast<size_t>(count));
                if (count) std::memcpy(v.data(), Take(sizeof(T) * static_cast<size_t>(count)), sizeof(T) * static_cast<size_t>(count));
                return v;
            }
            std::wstring String()   // UINT count of UTF-16 code units (terminator included), then the units
            {
                const auto units = Array<uint16_t>(Pod<uint32_t>());
                std::wstring s;
                for (uint16_t u : units) { if (!u) break; s.push_back(static_cast<wchar_t>(u)); }
                return s;
            }
            bool AtEnd() const { return o_ == n_; }
        private:
            const uint8_t* Take(size_t bytes)
            {
                if (bytes > n_ - o_) throw std::runtime_error("CMO: unexpected end of file");
                const uint8_t* p = d_ + o_; o_ += bytes; return p;
            }
            const uint8_t* d_; size_t n_; size_t o_ = 0;
        };
    }

    // ------------------------------------------------------------------ parsing
    inline Model Parse(const uint8_t* data, size_t size)
    {
        detail::Cursor c(data, size);
        Model model;
        const uint32_t meshCount = c.Pod<uint32_t>();
        for (uint32_t mi = 0; mi < meshCount; ++mi)
        {
            Mesh mesh;
            mesh.name = c.String();

            const uint32_t matCount = c.Pod<uint32_t>();
            for (uint32_t i = 0; i < matCount; ++i)
            {
                Material mat;
                mat.name = c.String();
                mat.data = c.Pod<MaterialData>();
                mat.pixelShader = c.String();
                for (auto& t : mat.textures) t = c.String();
                mesh.materials.push_back(std::move(mat));
            }

            mesh.hasSkeleton = c.Pod<uint8_t>() != 0;
            mesh.subMeshes = c.Array<SubMesh>(c.Pod<uint32_t>());

            const uint32_t ibCount = c.Pod<uint32_t>();
            for (uint32_t i = 0; i < ibCount; ++i) mesh.indexBuffers.push_back(c.Array<uint16_t>(c.Pod<uint32_t>()));
            const uint32_t vbCount = c.Pod<uint32_t>();
            for (uint32_t i = 0; i < vbCount; ++i) mesh.vertexBuffers.push_back(c.Array<Vertex>(c.Pod<uint32_t>()));
            const uint32_t skinCount = c.Pod<uint32_t>();
            for (uint32_t i = 0; i < skinCount; ++i) mesh.skinningBuffers.push_back(c.Array<SkinningVertex>(c.Pod<uint32_t>()));
            if (skinCount && skinCount != vbCount) throw std::runtime_error("CMO: skinning buffer count mismatch");
            for (uint32_t i = 0; i < skinCount; ++i)
                if (mesh.skinningBuffers[i].size() != mesh.vertexBuffers[i].size())
                    throw std::runtime_error("CMO: skinning buffer size mismatch");

            mesh.extents = c.Pod<Extents>();

            for (const SubMesh& s : mesh.subMeshes)
            {
                if (s.indexBufferIndex >= ibCount || s.vertexBufferIndex >= vbCount || s.materialIndex >= matCount
                    || uint64_t(s.startIndex) + uint64_t(s.primCount) * 3 > mesh.indexBuffers[s.indexBufferIndex].size())
                    throw std::runtime_error("CMO: submesh out of range");
            }

            if (mesh.hasSkeleton)
            {
                const uint32_t boneCount = c.Pod<uint32_t>();
                for (uint32_t i = 0; i < boneCount; ++i)
                {
                    Bone b;
                    b.name = c.String();
                    b.data = c.Pod<BoneData>();
                    if (b.data.parent >= static_cast<int32_t>(boneCount)) throw std::runtime_error("CMO: bone parent out of range");
                    mesh.bones.push_back(std::move(b));
                }
                // evaluation order with parents first (files are not required to be sorted)
                std::vector<uint8_t> done(boneCount, 0);
                while (mesh.boneOrder.size() < boneCount)
                {
                    const size_t before = mesh.boneOrder.size();
                    for (uint32_t i = 0; i < boneCount; ++i)
                    {
                        const int32_t p = mesh.bones[i].data.parent;
                        if (!done[i] && (p < 0 || done[static_cast<size_t>(p)])) { done[i] = 1; mesh.boneOrder.push_back(i); }
                    }
                    if (mesh.boneOrder.size() == before) throw std::runtime_error("CMO: bone hierarchy has a cycle");
                }

                const uint32_t clipCount = c.Pod<uint32_t>();
                for (uint32_t i = 0; i < clipCount; ++i)
                {
                    Clip clip;
                    clip.name = c.String();
                    clip.start = c.Pod<float>();
                    clip.end = c.Pod<float>();
                    clip.keys = c.Array<KeyframeData>(c.Pod<uint32_t>());
                    clip.tracks.resize(boneCount);
                    for (const KeyframeData& k : clip.keys)
                    {
                        if (k.bone >= boneCount) throw std::runtime_error("CMO: keyframe bone out of range");
                        Key key; key.time = k.time;
                        detail::Decompose(k.transform, key);
                        clip.tracks[k.bone].push_back(key);
                    }
                    for (auto& track : clip.tracks)
                        std::stable_sort(track.begin(), track.end(), [](const Key& a, const Key& b) { return a.time < b.time; });
                    mesh.clips.push_back(std::move(clip));
                }
            }
            model.meshes.push_back(std::move(mesh));
        }
        return model;
    }

    inline Model Load(const std::filesystem::path& path)
    {
        std::ifstream f(path, std::ios::binary | std::ios::ate);
        if (!f) throw std::runtime_error("CMO: cannot open file");
        const std::streamsize size = f.tellg();
        f.seekg(0);
        std::vector<uint8_t> bytes(static_cast<size_t>(size));
        if (size && !f.read(reinterpret_cast<char*>(bytes.data()), size)) throw std::runtime_error("CMO: read failed");
        return Parse(bytes.data(), bytes.size());
    }

    // ------------------------------------------------------------------ lookup
    inline int FindBone(const Mesh& mesh, const std::wstring& name)
    {
        for (size_t i = 0; i < mesh.bones.size(); ++i)
            if (mesh.bones[i].name == name) return static_cast<int>(i);
        return -1;
    }
    inline const Clip* FindClip(const Mesh& mesh, const std::wstring& name)
    {
        for (const Clip& c : mesh.clips)
            if (c.name == name) return &c;
        return nullptr;
    }

    // ------------------------------------------------------------------ animation
    // Local (bone -> parent) transforms at 'time'. clip == nullptr gives the bind pose.
    // Bones without keys in the clip keep their bind-pose local transform.
    inline void SamplePose(const Mesh& mesh, const Clip* clip, float time, bool loop, std::vector<Float4x4>& local)
    {
        const size_t n = mesh.bones.size();
        local.resize(n);
        if (clip)
        {
            const float len = clip->end - clip->start;
            if (loop && len > 0.f)
            {
                time = std::fmod(time - clip->start, len);
                if (time < 0.f) time += len;
                time += clip->start;
            }
            else
                time = std::min(std::max(time, clip->start), clip->end);
        }
        for (size_t i = 0; i < n; ++i)
        {
            if (!clip || clip->tracks[i].empty()) { local[i] = mesh.bones[i].data.local; continue; }
            const std::vector<Key>& tr = clip->tracks[i];
            auto hi = std::upper_bound(tr.begin(), tr.end(), time, [](float t, const Key& k) { return t < k.time; });
            if (hi == tr.begin()) { local[i] = detail::Compose(hi->t, hi->q, hi->s); continue; }
            const Key& a = *(hi - 1);
            if (hi == tr.end()) { local[i] = detail::Compose(a.t, a.q, a.s); continue; }
            const Key& b = *hi;
            const float u = b.time > a.time ? (time - a.time) / (b.time - a.time) : 0.f;
            float t[3], s[3], q[4];
            for (int j = 0; j < 3; ++j) { t[j] = a.t[j] + (b.t[j] - a.t[j]) * u; s[j] = a.s[j] + (b.s[j] - a.s[j]) * u; }
            detail::Slerp(a.q, b.q, u, q);
            local[i] = detail::Compose(t, q, s);
        }
    }

    // Bone -> model space.
    inline void ComputeGlobals(const Mesh& mesh, const std::vector<Float4x4>& local, std::vector<Float4x4>& global)
    {
        global.resize(mesh.bones.size());
        for (uint32_t i : mesh.boneOrder)
        {
            const int32_t p = mesh.bones[i].data.parent;
            global[i] = p < 0 ? local[i] : Mul(local[i], global[static_cast<size_t>(p)]);
        }
    }

    // palette[i] = invBind[i] * global[i]; skinned position = sum(weight * mul(float4(pos, 1), palette[index])).
    inline void ComputeSkinPalette(const Mesh& mesh, const std::vector<Float4x4>& global, std::vector<Float4x4>& palette)
    {
        palette.resize(mesh.bones.size());
        for (size_t i = 0; i < mesh.bones.size(); ++i) palette[i] = Mul(mesh.bones[i].data.invBind, global[i]);
    }

    // ------------------------------------------------------------------ handedness
    // The files are right-handed with counter-clockwise front faces. This mirrors one axis and
    // reverses the winding, giving left-handed data with clockwise front faces (the D3D default).
    //   MirrorAxis::Z - the usual RH<->LH flip; a model that faced +Z now faces -Z.
    //   MirrorAxis::X - a model that faced +Z still faces +Z.
    enum class MirrorAxis { X = 0, Y = 1, Z = 2 };

    inline void ConvertHandedness(Mesh& mesh, MirrorAxis axis)
    {
        const int k = static_cast<int>(axis);
        auto mirror = [k](Float4x4& M)
        {
            for (int i = 0; i < 4; ++i)
                for (int j = 0; j < 4; ++j)
                    if ((i == k) != (j == k)) M.m[i][j] = -M.m[i][j];
        };
        for (auto& vb : mesh.vertexBuffers)
            for (Vertex& v : vb)
            {
                v.position[k] = -v.position[k];
                v.normal[k] = -v.normal[k];
                v.tangent[k] = -v.tangent[k];
                v.tangent[3] = -v.tangent[3];
            }
        for (auto& ib : mesh.indexBuffers)
            for (size_t i = 0; i + 2 < ib.size(); i += 3) std::swap(ib[i + 1], ib[i + 2]);
        mesh.extents.center[k] = -mesh.extents.center[k];
        const float lo = -mesh.extents.max[k], hi = -mesh.extents.min[k];
        mesh.extents.min[k] = lo; mesh.extents.max[k] = hi;
        for (Bone& b : mesh.bones) { mirror(b.data.invBind); mirror(b.data.bind); mirror(b.data.local); }
        for (Clip& clip : mesh.clips)
        {
            for (KeyframeData& key : clip.keys) mirror(key.transform);
            for (auto& track : clip.tracks) track.clear();
            for (const KeyframeData& key : clip.keys)
            {
                Key d; d.time = key.time;
                detail::Decompose(key.transform, d);
                clip.tracks[key.bone].push_back(d);
            }
            for (auto& track : clip.tracks)
                std::stable_sort(track.begin(), track.end(), [](const Key& a, const Key& b) { return a.time < b.time; });
        }
    }
    inline void ConvertHandedness(Model& model, MirrorAxis axis)
    {
        for (Mesh& m : model.meshes) ConvertHandedness(m, axis);
    }
}

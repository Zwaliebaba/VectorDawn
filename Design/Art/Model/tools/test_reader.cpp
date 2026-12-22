// Loads soldier.cmo + rifle_animated.cmo with CmoReader.h, samples clips, CPU-skins and writes
// (a) numeric checks for comparison with the authoring rig and (b) triangle dumps for rendering.
#include "../CmoReader.h"
#include <cstdio>
using namespace cmo;

static bool IsLoop(const std::wstring& name)
{
    for (const wchar_t* once : {L"Death", L"DeathLeft", L"DeathRight", L"DeathForward", L"Shoot", L"HitReaction", L"Reload", L"Jump"})
        if (name == once) return false;
    return true;
}

static std::string narrow(const std::wstring& w)
{
    std::string name;
    for (wchar_t letter : w) name.push_back(letter < 128 ? static_cast<char>(letter) : '?');
    return name;
}

static std::vector<float> Skin(const Mesh& m, const std::vector<Float4x4>& pal, std::vector<float>* nrm = nullptr)
{
    const auto& vb = m.vertexBuffers[0]; const auto& sk = m.skinningBuffers[0];
    std::vector<float> out(vb.size() * 3, 0.f);
    if (nrm) nrm->assign(vb.size() * 3, 0.f);
    for (size_t v = 0; v < vb.size(); ++v)
    {
        for (int j = 0; j < 4; ++j)
        {
            const float w = sk[v].boneWeight[j]; if (w == 0.f) continue;
            float p[3]; TransformPoint(vb[v].position, pal[sk[v].boneIndex[j]], p);
            for (int a = 0; a < 3; ++a) out[v * 3 + a] += w * p[a];
            if (nrm) { TransformDirection(vb[v].normal, pal[sk[v].boneIndex[j]], p); for (int a = 0; a < 3; ++a) (*nrm)[v * 3 + a] += w * p[a]; }
        }
        if (nrm) { float* n = &(*nrm)[v * 3]; const float l = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]); for (int a = 0; a < 3; ++a) n[a] /= l; }
    }
    return out;
}
static void DumpTris(FILE* f, const Mesh& m, const std::vector<float>& pos, const std::vector<float>& nrm)
{
    for (const SubMesh& s : m.subMeshes)
    {
        const MaterialData& md = m.materials[s.materialIndex].data;
        const auto& ib = m.indexBuffers[s.indexBufferIndex];
        for (uint32_t t = 0; t < s.primCount; ++t)
        {
            float rec[24];
            for (int c = 0; c < 3; ++c)
            {
                const uint16_t i = ib[s.startIndex + t * 3 + c];
                std::memcpy(rec + c * 3, &pos[i * 3], 12); std::memcpy(rec + 9 + c * 3, &nrm[i * 3], 12);
            }
            std::memcpy(rec + 18, md.diffuse, 12); std::memcpy(rec + 21, md.emissive, 12);
            fwrite(rec, sizeof(rec), 1, f);
        }
    }
}

int main(int argc, char** argv)
{
    const std::string dir = argc > 1 ? argv[1] : "out";
    Model sm = Load(dir + "/soldier.cmo"), rm = Load(dir + "/rifle_animated.cmo");
    Mesh& S = sm.meshes[0]; Mesh& R = rm.meshes[0];
    printf("soldier mesh=%s mats=%zu subs=%zu verts=%zu idx=%zu bones=%zu clips=%zu skeleton=%d\n", narrow(S.name).c_str(),
        S.materials.size(), S.subMeshes.size(), S.vertexBuffers[0].size(), S.indexBuffers[0].size(), S.bones.size(), S.clips.size(), int(S.hasSkeleton));
    printf("rifle   mesh=%s mats=%zu subs=%zu verts=%zu idx=%zu bones=%zu skeleton=%d\n", narrow(R.name).c_str(),
        R.materials.size(), R.subMeshes.size(), R.vertexBuffers[0].size(), R.indexBuffers[0].size(), R.bones.size(), int(R.hasSkeleton));
    const int sock = FindBone(S, L"R_HandSocket");
    { float werr = 0, nerr = 0; size_t blended = 0; uint32_t maxBone = 0;
      for (size_t v = 0; v < S.vertexBuffers[0].size(); ++v) {
          const auto& k = S.skinningBuffers[0][v]; const auto& vx = S.vertexBuffers[0][v];
          werr = std::max(werr, std::fabs(k.boneWeight[0] + k.boneWeight[1] + k.boneWeight[2] + k.boneWeight[3] - 1.f));
          nerr = std::max(nerr, std::fabs(std::sqrt(vx.normal[0] * vx.normal[0] + vx.normal[1] * vx.normal[1] + vx.normal[2] * vx.normal[2]) - 1.f));
          if (k.boneWeight[1] > 0.f) ++blended;
          for (int j = 0; j < 4; ++j) if (k.boneWeight[j] > 0.f) maxBone = std::max(maxBone, k.boneIndex[j]); }
      printf("SKIN weight-sum-err=%.2e normal-len-err=%.2e blended-verts=%zu max-bone=%u\n", werr, nerr, blended, maxBone); }

    std::vector<Float4x4> loc, glob, pal;
    // numeric samples: clip, time -> sum of skinned positions, bbox, socket origin
    for (const Clip& c : S.clips)
    {
        const bool loop = IsLoop(c.name);
        const int N = 8;
        for (int i = 0; i <= N; ++i)
        {
            const float t = c.start + (c.end - c.start) * (i / float(N)) * 0.999f + (i % 2 ? 0.0131f : 0.f);
            SamplePose(S, &c, t, loop, loc); ComputeGlobals(S, loc, glob); ComputeSkinPalette(S, glob, pal);
            const auto p = Skin(S, pal);
            double sum[3] = {0, 0, 0}; float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
            for (size_t v = 0; v < p.size() / 3; ++v) for (int a = 0; a < 3; ++a) { sum[a] += p[v * 3 + a]; lo[a] = std::min(lo[a], p[v * 3 + a]); hi[a] = std::max(hi[a], p[v * 3 + a]); }
            printf("SAMPLE %s %.6f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f\n", narrow(c.name).c_str(), t, sum[0], sum[1], sum[2],
                lo[0], lo[1], lo[2], hi[0], hi[1], hi[2], glob[sock].m[3][0], glob[sock].m[3][1], glob[sock].m[3][2]);
        }
        // Loops close at the first key. One-shots must clamp after the final key.
        std::vector<Float4x4> a, b; SamplePose(S, &c, loop ? c.start : c.end + 1.f, false, a); SamplePose(S, &c, c.end, false, b);
        float d = 0; for (size_t i = 0; i < a.size(); ++i) for (int r = 0; r < 4; ++r) for (int k = 0; k < 4; ++k) d = std::max(d, std::fabs(a[i].m[r][k] - b[i].m[r][k]));
        if (d > 1e-5f) return 1;
        if (c.name == L"Death")
        {
            ComputeGlobals(S, b, glob);
            const int head = FindBone(S, L"Head");
            if (head < 0 || glob[head].m[3][1] > 0.4f) return 1;
        }
        // largest per-key rotation step (degrees) as a continuity check
        float step = 0; for (const auto& tr : c.tracks) for (size_t i = 1; i < tr.size(); ++i) {
            float dot = std::fabs(tr[i].q[0] * tr[i-1].q[0] + tr[i].q[1] * tr[i-1].q[1] + tr[i].q[2] * tr[i-1].q[2] + tr[i].q[3] * tr[i-1].q[3]);
            step = std::max(step, 2.f * std::acos(std::min(dot, 1.f)) * 57.29578f); }
        printf("CLIP %s start=%.4f end=%.4f keys=%zu endpoint-error=%.2e maxstep=%.2fdeg\n", narrow(c.name).c_str(), c.start, c.end, c.keys.size(), d, step);
    }
    // Both actions blend back to Aim. During the exchange the magazine
    // follows the left hand in the coordinate frame of the right socket.
    const auto* aim = FindClip(S, L"Aim");
    const auto* shoot = FindClip(S, L"Shoot");
    const auto* reload = FindClip(S, L"Reload");
    if (!aim || !shoot || !reload) return 1;
    std::vector<Float4x4> ready;
    SamplePose(S, aim, aim->start, false, ready);
    for (const auto* action : {shoot, reload})
    {
        for (float time : {action->start, action->end})
        {
            SamplePose(S, action, time, false, loc);
            for (size_t i = 0; i < ready.size(); ++i)
                for (int r = 0; r < 4; ++r)
                    for (int k = 0; k < 4; ++k)
                        if (std::fabs(loc[i].m[r][k] - ready[i].m[r][k]) > 1e-5f) return 1;
        }
    }
    const auto& weapon = R;
    const auto* exchange = FindClip(weapon, L"Reload");
    const int magazine = FindBone(weapon, L"Magazine");
    const int left = FindBone(S, L"L_HandSocket");
    if (!exchange || magazine < 0 || left < 0 || sock < 0 || exchange->end != reload->end) return 1;
    std::vector<Float4x4> weaponLocal, weaponGlobal;
    float maxError = 0.f;
    for (int tick = 108; tick <= 324; ++tick)
    {
        const float time = tick / 240.f;
        SamplePose(S, reload, time, false, loc);
        ComputeGlobals(S, loc, glob);
        SamplePose(weapon, exchange, time, false, weaponLocal);
        ComputeGlobals(weapon, weaponLocal, weaponGlobal);
        const float grip[3] = {0.f, -.061f, .152f};
        float weaponPoint[3], soldierPoint[3];
        TransformPoint(grip, weaponGlobal[magazine], weaponPoint);
        TransformPoint(weaponPoint, glob[sock], soldierPoint);
        float squared = 0.f;
        for (int axis = 0; axis < 3; ++axis)
        {
            const float delta = soldierPoint[axis] - glob[left].m[3][axis];
            squared += delta * delta;
        }
        maxError = std::max(maxError, std::sqrt(squared));
    }
    printf("RELOAD max magazine contact error %.4f mm\n", maxError * 1000.f);
    if (maxError > .002f) return 1;

    // bind pose must reproduce the stored vertices
    SamplePose(S, nullptr, 0, false, loc); ComputeGlobals(S, loc, glob); ComputeSkinPalette(S, glob, pal);
    { const auto p = Skin(S, pal); float e = 0; for (size_t v = 0; v < p.size() / 3; ++v) for (int a = 0; a < 3; ++a) e = std::max(e, std::fabs(p[v * 3 + a] - S.vertexBuffers[0][v].position[a]));
      float g = 0; for (size_t i = 0; i < glob.size(); ++i) for (int r = 0; r < 4; ++r) for (int k = 0; k < 4; ++k) g = std::max(g, std::fabs(glob[i].m[r][k] - S.bones[i].data.bind.m[r][k]));
      printf("BIND skin-err=%.2e globals-vs-BindPos=%.2e\n", e, g); }

    // triangle dumps through the C++ path: soldier + rifle attached at the socket
    struct Shot { const wchar_t* clip; float frac; };
    const Shot shots[] = { {L"Idle", 0.f}, {L"Walk", 0.27f}, {L"Run", 0.25f}, {L"Aim", 0.f} };
    FILE* f = fopen((dir + "/shots.bin").c_str(), "wb");
    for (const Shot& sh : shots)
    {
        const Clip* c = FindClip(S, sh.clip);
        SamplePose(S, c, c->start + (c->end - c->start) * sh.frac, true, loc); ComputeGlobals(S, loc, glob); ComputeSkinPalette(S, glob, pal);
        std::vector<float> n;
        const auto p = Skin(S, pal, &n);
        const size_t rv = R.vertexBuffers[0].size();
        std::vector<float> rp(rv * 3), rn(rv * 3);
        for (size_t v = 0; v < rv; ++v)
        {
            TransformPoint(R.vertexBuffers[0][v].position, glob[sock], &rp[v * 3]);
            TransformDirection(R.vertexBuffers[0][v].normal, glob[sock], &rn[v * 3]);
        }
        const uint32_t cnt = uint32_t(S.indexBuffers[0].size() / 3 + R.indexBuffers[0].size() / 3);
        fwrite(&cnt, 4, 1, f); DumpTris(f, S, p, n); DumpTris(f, R, rp, rn);
    }
    fclose(f);

    // handedness: mirrored data must skin to the mirror image, with reversed winding
    for (MirrorAxis ax : { MirrorAxis::X, MirrorAxis::Z })
    {
        Model m2 = Load(dir + "/soldier.cmo"); Mesh& M = m2.meshes[0];
        ConvertHandedness(M, ax);
        const Clip* c1 = FindClip(S, L"Run"); const Clip* c2 = FindClip(M, L"Run");
        float e = 0;
        for (float t : { 0.05f, 0.21f, 0.4f, 0.61f })
        {
            SamplePose(S, c1, t, true, loc); ComputeGlobals(S, loc, glob); ComputeSkinPalette(S, glob, pal); const auto a = Skin(S, pal);
            SamplePose(M, c2, t, true, loc); ComputeGlobals(M, loc, glob); ComputeSkinPalette(M, glob, pal); const auto b = Skin(M, pal);
            for (size_t v = 0; v < a.size() / 3; ++v) for (int k = 0; k < 3; ++k) e = std::max(e, std::fabs(a[v * 3 + k] * (k == int(ax) ? -1.f : 1.f) - b[v * 3 + k]));
        }
        bool wind = true; for (size_t i = 0; i + 2 < S.indexBuffers[0].size(); i += 3) wind = wind && S.indexBuffers[0][i + 1] == M.indexBuffers[0][i + 2];
        printf("MIRROR axis=%d max-err=%.2e winding-reversed=%d\n", int(ax), e, int(wind));
    }
    // truncated file must throw, not crash
    { std::ifstream in(dir + "/soldier.cmo", std::ios::binary); std::vector<char> b((std::istreambuf_iterator<char>(in)), {});
      int thrown = 0; for (size_t cut : { size_t(3), size_t(200), b.size() / 2, b.size() - 1 }) { try { Parse(reinterpret_cast<const uint8_t*>(b.data()), cut); } catch (const std::runtime_error&) { ++thrown; } }
      printf("TRUNCATED threw=%d/4\n", thrown); }
    return 0;
}

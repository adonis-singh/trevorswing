#version 460
// MSM2's G-buffer vertex shader for hero_spiderman_suit_aniso.materialgraph (the input of
// msm2_suit_aniso_gbuffer.frag), ported from the graph's SM5 program 8 / DXIL program 9
// (engine/tools/shaders/msm2_decompile.py). Expressions keep MSM2's operand order. Draw `instance` reads
// g_MaterialDraw_Insts[instance] = {render flags, scene object, subset | material << 18, alpha overrides} and that
// subset's vertex `vertex`; positions are relative to the camera (m_ViewToWorldMat[3]).
#include "msm2_globals.glsl"

layout(location = 1) out vec4 TEXCOORD;    // uv0, alpha, fade
layout(location = 2) out vec4 TEXCOORD_1;  // uv1, uv2
layout(location = 3) out vec3 TEXCOORD_2;  // world normal
layout(location = 4) out vec4 TEXCOORD_3;  // world tangent, bitangent sign
layout(location = 5) out vec3 TEXCOORD_5;  // previous clip x, y, w
layout(location = 6) flat out vec3 TEXCOORD_7;
layout(location = 7) out vec3 TEXCOORD_9;  // draw entry + 0.125, -, view depth offset

uint RawAt(uint word) { return texelFetch(g_GlobalSrv_GlobalManagedBufferRaw, int(word)).x; }
uint Raw(uint word) { return RawAt(word & 1073741823u); }  // HLSL ByteAddressBuffer index masking
uint Subset(uint s, uint w) { return texelFetch(g_GlobalSrv_ModelSubsetView, int((s * 16u) + w)).x; }
uint Object(uint o, uint w) { return texelFetch(g_GlobalSrv_SceneObjectView, int((o * 32u) + w)).x; }
vec4 ObjectRow(uint o, uint w) { return uintBitsToFloat(uvec4(Object(o, w), Object(o, w + 1u), Object(o, w + 2u), Object(o, w + 3u))); }
vec4 DynamicRow(uint o, uint w) {
  const uint b = (o * 12u) + w;
  return uintBitsToFloat(uvec4(texelFetch(g_GlobalSrv_DynamicObjectView, int(b)).x, texelFetch(g_GlobalSrv_DynamicObjectView, int(b + 1u)).x,
                               texelFetch(g_GlobalSrv_DynamicObjectView, int(b + 2u)).x, texelFetch(g_GlobalSrv_DynamicObjectView, int(b + 3u)).x));
}
uint Lo16(uint x) { return uint(int(x << 16u) >> int(16u)); }  // sign-extended low half
uint Hi16(uint x) { return uint(int(x) >> int(16u)); }          // sign-extended high half
float Half(uint x) { return unpackHalf2x16(x).x; }

void main() {
  const uint vertex = uint(gl_VertexIndex) - uint(gl_BaseVertex), instance = uint(gl_InstanceIndex) - uint(gl_BaseInstance);
  const uvec4 draw = g_MaterialDraw_Insts[instance];
  const uint flags = draw.x, object = draw.y, subset = draw.z & 262143u, material = draw.z >> 18u, alpha = draw.w;
  const uint material0 = texelFetch(g_GlobalSrv_MaterialView, int(material * 24u)).x;
  const uint uv1Base = Subset(subset, 2u), previousBase = Subset(subset, 4u), streams = Subset(subset, 7u);
  const uvec3 offsets = uvec3(Subset(subset, 8u), Subset(subset, 9u), Subset(subset, 10u));
  const uint uvShifts = Subset(subset, 12u);
  const float positionScale = uintBitsToFloat(Subset(subset, 15u));
  const vec4 row0 = ObjectRow(object, 0u), row1 = ObjectRow(object, 4u), row2 = ObjectRow(object, 8u);
  const vec3 normalScale = uintBitsToFloat(uvec3(Object(object, 12u), Object(object, 13u), Object(object, 14u)));
  const uint object16 = Object(object, 16u), morph = Object(object, 18u);
  const float lodTimer = uintBitsToFloat(Object(object, 19u));
  const uint object22 = Object(object, 22u), object23 = Object(object, 23u);
  const float depthOffset =
      (float(int(Hi16(object16))) + float(int(texelFetch(g_GlobalSrv_MaterialView, int((material * 24u) + 3u)).x))) * 0.000244140625;
  const uint morphBase = (morph != 0u) ? (morph + Subset(subset, 3u)) : 0u;
  const vec4 prevRow0 = DynamicRow(object, 0u), prevRow1 = DynamicRow(object, 4u), prevRow2 = DynamicRow(object, 8u);
  const bool pushed = (flags & 2048u) != 0u;
  const uint overrides = pushed ? 0u : alpha;
  const float fadeOverride = float(int(overrides << 16u)) * 3.7252902984619140625e-09;
  const float fadeAbs = abs(fadeOverride);
  const float fade = (fadeOverride != 0.0) ? (fadeAbs - ((fadeOverride < 0.0) ? saturate(fadeAbs + (-1.0)) : 0.0)) : (Half(object16) * Half(material0));
  const float alphaOverride = float(int(Hi16(overrides))) * 0.000244140625;
  const float alphaOut = (alphaOverride != 0.0) ? alphaOverride : Half(material0 >> 16u);
  const float lodBlend = saturate((g_World.m_ShaderTimer - abs(lodTimer)) * g_World.m_LoDTransitionRate);

  vec3 prev = vec3(0.0), pos = vec3(0.0), push = vec3(0.0), n = vec3(0.0), t = vec3(0.0);
  vec4 uv12 = vec4(0.0);
  float bsign = 0.0, wet = 0.0, flat0 = 0.0, flat1 = 0.0, depthBias9 = 0.0, u0 = 0.0, v0 = 0.0;
  const bool drawn = (flags & 6u) == 0u;
  if (drawn) {
    const uint v = texelFetch(g_GlobalSrv_ModelSubsetView, int(subset * 16u)).x + vertex;
    const bool mainVB = (streams & 1u) == 0u;
    float cn0, cn1, ct0, cs;
    uint px, py, pz, pw, pu, pv;
    if (mainVB) {
      const uint w = (v * 4u) & 1073741823u;
      const uvec4 q = uvec4(RawAt(w), RawAt(w + 1u), RawAt(w + 2u), RawAt(w + 3u));
      cn0 = float(q.z & 1023u) * 0.000977517105638980865478515625;
      cn1 = float((q.z >> 10u) & 1023u) * 0.000977517105638980865478515625;
      ct0 = float((q.z >> 20u) & 1023u) * 0.000977517105638980865478515625;
      cs = float(q.z >> 30u) * 0.3333333432674407958984375;
      px = Lo16(q.x), py = Hi16(q.x), pz = Lo16(q.y), pw = Hi16(q.y), pu = Lo16(q.w), pv = Hi16(q.w);
    } else {
      const uvec4 p = uvec4(texelFetch(g_GlobalSrv_SkinVBPosView, int(v << 1u)));
      const vec4 c = texelFetch(g_GlobalSrv_SkinVBNrmTanView, int((v << 2u) | 2u));
      const uvec4 uv = uvec4(texelFetch(g_GlobalSrv_SkinVBPosView, int((v << 1u) | 1u)));
      cn0 = c.x, cn1 = c.y, ct0 = c.z, cs = c.w;
      px = p.x, py = p.y, pz = p.z, pw = p.w, pu = uv.z, pv = uv.w;
    }
    const bool noOffsets = (streams & 16u) == 0u;
    const uint ox = noOffsets ? px : (px + uint(int(offsets.x << 16u) >> int(8u)));
    const uint oy = noOffsets ? py : (py + uint(int(offsets.y << 16u) >> int(8u)));
    const uint oz = noOffsets ? pz : (pz + uint(int(offsets.z << 16u) >> int(8u)));
    const vec3 p0 = vec3(float(int(ox)) * positionScale, float(int(oy)) * positionScale, float(int(oz)) * positionScale);
    const float uvScale = float(1u << (uvShifts & 15u)) * 6.103515625e-05;
    u0 = float(int(pu)) * uvScale;
    v0 = float(int(pv)) * uvScale;
    const float signs = cs * 3.0, normalSign = saturate(signs + (-1.0));
    const uint tw = uint(abs(int(pw)));

    // Equal-area normal and tangent codes (z signs in the 2-bit field).
    const float nx = (cn0 * 2.8284270763397216796875) + (-1.41421353816986083984375), ny = (cn1 * 2.8284270763397216796875) + (-1.41421353816986083984375);
    const float nq = dot(vec2(nx, ny), vec2(nx, ny));
    const float ns = sqrt(1.0 - (nq * 0.25));
    const float nxs = ns * nx, nys = ns * ny;
    const float nzAbs = abs(1.0 - (nq * 0.5));
    const float nz = (normalSign < 0.5) ? ((-0.0) - nzAbs) : nzAbs;
    const float tx = (ct0 * 2.8284270763397216796875) + (-1.41421353816986083984375);
    const float ty = (float(int(tw & 1023u)) * 0.00276483595371246337890625) + (-1.41421353816986083984375);
    const float tq = dot(vec2(tx, ty), vec2(tx, ty));
    const float ts = sqrt(1.0 - (tq * 0.25));
    const float tzAbs = abs(1.0 - (tq * 0.5));

    // Per-vertex displacement along the normal (w bits 10-14), faded in over the LoD transition.
    vec3 p1 = p0;
    if ((streams & 8u) != 0u) {
      const float d = (float(int(tw & 31744u)) * 0.000126008060760796070098876953125) + (-3.0);
      const float amount = (((lodTimer < 0.0) || (lodBlend >= 1.0)) ? (1.0 - lodBlend) : lodBlend) * Half(streams >> 16u);
      p1 = vec3(((amount * nxs) * d) + p0.x, ((amount * nys) * d) + p0.y, ((amount * nz) * d) + p0.z);
    }
    float y1 = p1.y;
    if (((flags & 1024u) != 0u) && (morphBase != 0u)) {
      const uint m = morphBase + vertex;
      const uint word = Raw(m >> 1u);
      const uint h = ((m & 1u) == 0u) ? (word & 65535u) : (word >> 16u);
      y1 = ((h == 0u) || (h == 65535u)) ? uintBitsToFloat(0x7f800000u) : (p1.y - (((float(h) * 3.05180437862873077392578125e-05) + (-1.0)) * Half(object23)));
    }
    const vec3 local = vec3(p1.x, y1, p1.z);

    // World (camera-relative) position now and last frame.
    float w0, w1, w2;
    if ((g_VP.m_MiscFlags & 8192u) == 0u) {
      vec3 lp = local;
      if (int(previousBase) > int(4294967295u)) {
        const uint pi = previousBase + vertex;
        if (mainVB) {
          if ((flags & 268435456u) == 0u) {
            const uvec4 q = uvec4(texelFetch(g_GlobalSrv_MainVBPosView, int(pi << 1u)));
            const uint qx = noOffsets ? q.x : (q.x + (uint(int(offsets.x) >> int(16u)) << 8u));
            const uint qy = noOffsets ? q.y : (q.y + (uint(int(offsets.y) >> int(16u)) << 8u));
            const uint qz = noOffsets ? q.z : (q.z + (uint(int(offsets.z) >> int(16u)) << 8u));
            lp = vec3(float(int(qx)) * positionScale, float(int(qy)) * positionScale, float(int(qz)) * positionScale);
          }
        } else {
          const uvec4 q = uvec4(texelFetch(g_GlobalSrv_SkinVBPosView, int(pi << 1u)));
          const uint qx = noOffsets ? q.x : (q.x + (uint(int(offsets.x) >> int(16u)) << 8u));
          const uint qy = noOffsets ? q.y : (q.y + (uint(int(offsets.y) >> int(16u)) << 8u));
          const uint qz = noOffsets ? q.z : (q.z + (uint(int(offsets.z) >> int(16u)) << 8u));
          lp = vec3(float(int(qx)) * positionScale, float(int(qy)) * positionScale, float(int(qz)) * positionScale);
        }
      }
      w2 = dot(local, row2.xyz);
      w1 = dot(local, row1.xyz);
      w0 = dot(local, row0.xyz);
      prev = vec3((prevRow0.w - g_VP.m_PrevViewToWorldMat[3].x) + dot(lp, prevRow0.xyz), (prevRow1.w - g_VP.m_PrevViewToWorldMat[3].y) + dot(lp, prevRow1.xyz),
                  (prevRow2.w - g_VP.m_PrevViewToWorldMat[3].z) + dot(lp, prevRow2.xyz));
    } else {
      w0 = dot(local, row0.xyz);
      w1 = dot(local, row1.xyz);
      w2 = dot(local, row2.xyz);
      prev = vec3((row0.w - g_VP.m_PrevViewToWorldMat[3].x) + w0, (row1.w - g_VP.m_PrevViewToWorldMat[3].y) + w1, (row2.w - g_VP.m_PrevViewToWorldMat[3].z) + w2);
    }
    pos = vec3((row0.w - g_VP.m_ViewToWorldMat[3].x) + w0, w1 + (row1.w - g_VP.m_ViewToWorldMat[3].y), w2 + (row2.w - g_VP.m_ViewToWorldMat[3].z));

    // Second and third uv (uv1Base < 0: none).
    if (int(uv1Base) > int(4294967295u)) {
      const uint two = streams & 2u;
      const uint at = (vertex << (two >> 1u)) + uv1Base;
      const uint word = Raw(at);
      const float s1 = float(1u << ((uvShifts >> 4u) & 15u)) * 6.103515625e-05;
      uv12.x = float(int(Lo16(word))) * s1;
      uv12.y = float(int(Hi16(word))) * s1;
      if (two != 0u) {
        const uint word2 = Raw(at + 1u);
        const float s2 = float(1u << ((uvShifts >> 8u) & 15u)) * 6.103515625e-05;
        uv12.z = float(int(Lo16(word2))) * s2;
        uv12.w = float(int(Hi16(word2))) * s2;
      }
    }
    flat0 = Half(object22);
    flat1 = Half(object22 >> 16u);
    depthBias9 = ((flags & 262144u) != 0u) ? (float(int(pw)) * 3.0518509447574615478515625e-05) : Half(object23 >> 16u);
    const vec3 nl = vec3(nxs * normalScale.x, nys * normalScale.y, nz * normalScale.z);
    n = vec3(dot(nl, row0.xyz), dot(nl, row1.xyz), dot(nl, row2.xyz));
    // Pushed draws (flag 11) move along the normal by alpha * (distance-scaled 0.5-65 mm).
    const float out_ = ((nmin(nmax(sqrt(((pos.x * pos.x) + (pos.y * pos.y)) + (pos.z * pos.z)), 0.100000001490116119384765625), 50.0) *
                         0.001292585046030580997467041015625) + 0.0005000000237487256526947021484375) * (pushed ? uintBitsToFloat(alpha) : 0.0);
    push = vec3(out_ * n.x, out_ * n.y, out_ * n.z);
    bsign = ((int(pw) > int(4294967295u)) ? 1.0 : (-1.0)) * (((flags & 4096u) != 0u) ? (-1.0) : 1.0);
    const vec3 tl = vec3((tx * normalScale.x) * ts, (ty * normalScale.y) * ts, ((((signs - (normalSign * 2.0)) < 0.5) ? ((-0.0) - tzAbs) : tzAbs) * normalScale.z));
    t = vec3(dot(tl, row0.xyz), dot(tl, row1.xyz), dot(tl, row2.xyz));
    if (morphBase == 0u) {
      wet = Half(object23);
    } else {
      const uint m = morphBase + vertex;
      const uint word = Raw(m >> 1u);
      wet = float(int(((m & 1u) == 0u) ? (word & 65535u) : (word >> 16u))) * 1.525902189314365386962890625e-05;
    }
  }

  // Depth bias towards the camera (scene object word 17 + subset word 13), or the material's offset along the
  // normal.
  const uint misc = g_VP.m_MiscFlags;
  vec3 at, prevAt;
  float viewOffset;
  if ((misc & 1048576u) == 0u) {
    const vec3 dir = inversesqrt(dot(pos, pos)) * pos;
    const float bias = (-0.0) - (g_World.m_ZBiasScale * (g_VP.m_LayerZBias + (Half(Object(object, 17u) & 65535u) + (Half(Subset(subset, 13u) & 65535u) * 0.000244140625))));
    const bool fromZ = (misc & 4096u) != 0u;
    const bool away = (dot(dir, g_VP.m_ViewToWorldMat[2].xyz) < 0.0) || fromZ;
    const vec3 b = vec3((away ? g_VP.m_ViewToWorldMat[2].x : dir.x) * bias, (away ? g_VP.m_ViewToWorldMat[2].y : dir.y) * bias,
                        (away ? g_VP.m_ViewToWorldMat[2].z : dir.z) * bias);
    const vec3 pdir = inversesqrt(dot(prev, prev)) * prev;
    const bool pAway = (dot(pdir, g_VP.m_ViewToWorldMat[2].xyz) < 0.0) || fromZ;
    prevAt = vec3(((pAway ? g_VP.m_ViewToWorldMat[2].x : pdir.x) * bias) + prev.x, ((pAway ? g_VP.m_ViewToWorldMat[2].y : pdir.y) * bias) + prev.y,
                  ((pAway ? g_VP.m_ViewToWorldMat[2].z : pdir.z) * bias) + prev.z);
    at = vec3(b.x + pos.x, b.y + pos.y, b.z + pos.z);
    viewOffset = dot(b, g_VP.m_ViewToWorldMat[2].xyz);
  } else {
    if ((streams & 32u) == 0u) {
      const bool fromZ = (misc & 4096u) != 0u;
      const float r = inversesqrt(dot(pos, pos));
      at = vec3(((fromZ ? g_VP.m_ViewToWorldMat[2].x : (r * pos.x)) * depthOffset) + pos.x, ((fromZ ? g_VP.m_ViewToWorldMat[2].y : (r * pos.y)) * depthOffset) + pos.y,
                ((fromZ ? g_VP.m_ViewToWorldMat[2].z : (r * pos.z)) * depthOffset) + pos.z);
    } else {
      at = pos;
    }
    prevAt = prev;
    viewOffset = 0.0;
  }
  const vec3 p = vec3(at.x + push.x, at.y + push.y, at.z + push.z);
  gl_Position.x = (((g_VP.m_CamWorldToClipMat[1].x * p.y) + (g_VP.m_CamWorldToClipMat[0].x * p.x)) + (g_VP.m_CamWorldToClipMat[2].x * p.z)) + g_VP.m_CamWorldToClipMat[3].x;
  gl_Position.y = (((g_VP.m_CamWorldToClipMat[1].y * p.y) + (g_VP.m_CamWorldToClipMat[0].y * p.x)) + (g_VP.m_CamWorldToClipMat[2].y * p.z)) + g_VP.m_CamWorldToClipMat[3].y;
  gl_Position.z = (((g_VP.m_CamWorldToClipMat[1].z * p.y) + (g_VP.m_CamWorldToClipMat[0].z * p.x)) + (g_VP.m_CamWorldToClipMat[2].z * p.z)) + g_VP.m_CamWorldToClipMat[3].z;
  gl_Position.w = (((g_VP.m_CamWorldToClipMat[1].w * p.y) + (g_VP.m_CamWorldToClipMat[0].w * p.x)) + (g_VP.m_CamWorldToClipMat[2].w * p.z)) + g_VP.m_CamWorldToClipMat[3].w;
  TEXCOORD = vec4(u0, v0, drawn ? alphaOut : 0.0, drawn ? fade : 1.0);
  TEXCOORD_1 = uv12;
  TEXCOORD_2 = n;
  TEXCOORD_3 = vec4(t, bsign);
  TEXCOORD_5.x = (((g_VP.m_PrevCamWorldToClipMat[1].x * prevAt.y) + (g_VP.m_PrevCamWorldToClipMat[0].x * prevAt.x)) + (g_VP.m_PrevCamWorldToClipMat[2].x * prevAt.z)) +
                 g_VP.m_PrevCamWorldToClipMat[3].x;
  TEXCOORD_5.y = (((g_VP.m_PrevCamWorldToClipMat[1].y * prevAt.y) + (g_VP.m_PrevCamWorldToClipMat[0].y * prevAt.x)) + (g_VP.m_PrevCamWorldToClipMat[2].y * prevAt.z)) +
                 g_VP.m_PrevCamWorldToClipMat[3].y;
  TEXCOORD_5.z = (((g_VP.m_PrevCamWorldToClipMat[1].w * prevAt.y) + (g_VP.m_PrevCamWorldToClipMat[0].w * prevAt.x)) + (g_VP.m_PrevCamWorldToClipMat[2].w * prevAt.z)) +
                 g_VP.m_PrevCamWorldToClipMat[3].w;
  TEXCOORD_7 = vec3(flat0, flat1, wet);
  TEXCOORD_9 = vec3(float(instance) + 0.125, depthBias9, viewOffset);
}

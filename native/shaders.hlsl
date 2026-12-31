// Vitrine shaders. Compiled offline by build.ps1 (fxc) and embedded in the exe.
cbuffer Frame : register(b0) { row_major float4x4 vp; float4 eye; float4 view; float4 ground; };
cbuffer Fx : register(b1) {
  float4 w0, w1, w2;      // world rows (3x4)
  float4 tint;
  float4 uvA, uvB, uvC;   // scale.xy offset.xy for base / mult / erosion
  float4 misc;            // lookup.xy, erosion drive, base uv rotation
  float4 on;              // mult, erosion, lookup, palette
  float4 cut;             // alphaRef, featherIn, featherOut, slice width
  float4 mixer;           // erosion channel mixer
  float4 pal;             // palette v, unused, blend kind, unused
  float4 rim;             // fresnel rgb, power (0 = off)
  float4 turnB;           // mult uv rotation, distortion amount, soft fade distance, soft fade start
  float4 mixP;            // palette source mix
  float4 shine;           // reflection tint rgb, reflection exists
  float4 shine2;          // opacity facing, opacity at the edge, tint strength, palette u offset
};
cbuffer Mat : register(b2) {
  float4 mTint, mUnder, mScroll;     // uv transforms: tile.xy offset.xy
  float4 mGlow;                      // scroll tint rgb, on
  float4 mFres, mBloom, mEdge;       // rgb + size / strength / width
  float4 mCap;                       // matcap tint rgb, on
  float4 mOpt;                       // toon, iridescence, rma, alpha mode
  float4 mOpt2;                      // under layer on, scroll in screen space, alpha, matcap mask on
};
Buffer<float4> bones : register(t8);
Texture2D t0 : register(t0); Texture2D t1 : register(t1); Texture2D t2 : register(t2);
Texture2D t3 : register(t3); Texture2D t4 : register(t4);
Texture2D t5 : register(t5); Texture2D t6 : register(t6); Texture2D t7 : register(t7);
Texture2D t9 : register(t9); Texture2D t10 : register(t10);
Texture2D scene : register(t11); Texture2DMS<float> deep : register(t12); TextureCube cube : register(t13);
SamplerState s0 : register(s0); SamplerState s1 : register(s1); SamplerState s2 : register(s2);
SamplerState sc : register(s3);

struct SkinV { float3 p : P; uint4 b : B; float4 w : W; float3 n : N; float2 uv : T; };
void skin(SkinV v, out float3 p, out float3 n) {
  p = 0; n = 0;
  float s = max(dot(v.w, 1), 1e-4);
  [unroll] for (int i = 0; i < 4; i++) {
    int k = v.b[i] * 3; float w = v.w[i] / s;
    float4 a = bones[k], b = bones[k + 1], c = bones[k + 2];
    p += w * float3(dot(a, float4(v.p, 1)), dot(b, float4(v.p, 1)), dot(c, float4(v.p, 1)));
    n += w * float3(dot(a.xyz, v.n), dot(b.xyz, v.n), dot(c.xyz, v.n));
  }
}
struct ModelO { float4 p : SV_Position; float3 n : N; float2 uv : T; float3 w : W; };
ModelO VSModel(SkinV v) {
  ModelO o; float3 p, n; skin(v, p, n);
  o.p = mul(float4(p, 1), vp); o.n = n; o.uv = v.uv; o.w = p; return o;
}
// Light from six sides, the way the game lights characters. Matches AMBIENT in real.blood.
float3 ambient(float3 n) {
  float3 q = n * n; return q.x * (n.x < 0 ? 0.74 : 0.78) + q.y * (n.y < 0 ? 0.5 : 0.95) + q.z * (n.z < 0 ? 0.85 : 0.7);
}
struct Two { float4 c : SV_Target0; float4 glow : SV_Target1; };
// A skin's own shine: reflection power, face-on and grazing strength, its grazing tint, rim colour and power, which maps exist.
cbuffer Shine : register(b3) { float4 gleam, gleamTint, edgeLight, maps; };
Two PSModel(ModelO i) {
  float4 c = t0.Sample(s0, i.uv);
  clip(c.a - 0.004);
  if (maps.x + maps.y > 0) {
    float3 n = normalize(i.n + 1e-6), e = normalize(i.w - eye.xyz); float nv = saturate(-dot(e, n));
    float lit = maps.x > 0 ? t1.Sample(s0, i.uv).g : 0;
    c.rgb = saturate(c.rgb * saturate(saturate(1 - lit) * ambient(n) + lit + eye.w));
    if (maps.y > 0) {
      float3 gloss = maps.z > 0 ? t2.Sample(s0, i.uv).rgb : 1; float k = lerp(gleam.y, gleam.z, 1 - pow(nv, gleam.x));
      c.rgb += gloss * cube.Sample(s0, reflect(e, n)).rgb * k * (1 + k * (gleamTint.rgb - 1)) + (1 - pow(nv, edgeLight.w)) * edgeLight.rgb * dot(gloss, float3(0.299, 0.587, 0.114));
    }
    Two q; q.c = c; q.glow = float4(0, 0, 0, 1); return q;
  }
  Two o; o.c = float4(c.rgb * saturate(ambient(normalize(i.n + 1e-6)) + eye.w), c.a); o.glow = float4(0, 0, 0, 1); return o;
}

// The newer all-in-one skin shader. Rows reuse the Mat block: pattern, pattern b, pan, warp, warp pan, parts, glow, fresnel, fbm, extra.
float4 PSAspect(ModelO i) : SV_Target {
  float4 pat = mTint, patB = mUnder, pan = mScroll, warp = mGlow, wpan = mFres, parts = mBloom, glow = mEdge, fres = mCap, fb = mOpt, ex = mOpt2;
  float3 n = normalize(i.n + 1e-6), e = normalize(eye.xyz - i.w); float nv = saturate(abs(dot(n, e)));
  float2 bend = (t5.Sample(s0, i.uv * warp.xy + wpan.xy).rg - 0.5) * warp.z * 2;
  float2 uv = i.uv + bend;
  float4 mask = glow.x > 0 ? t3.Sample(s0, uv) : 1;
  float4 c = 0; float a = 1;
  if (parts.x > 0) { c = t0.Sample(s0, i.uv); a = c.a; }
  else if (parts.y > 0) c.rgb = t6.Sample(s0, uv).rgb;
  float light = 0.84 + 0.28 * saturate(dot(n, normalize(float3(0.35, 0.8, -0.5)))); c.rgb *= light;
  if (parts.z > 0) { float4 p = t1.Sample(s0, uv * pat.xy + pan.xy); if (warp.w > 0) { c.rgb = p.rgb; a = p.a; } else c.rgb += p.rgb * p.a * (parts.x > 0 ? lerp(mask.r, mask.r * pow(1 - nv, ex.y), 0.5) * 0.35 : 1); }
  if (parts.w > 0) { float4 p = t2.Sample(s0, uv * patB.xy + pan.zw); if (warp.w > 0) { c.rgb = lerp(c.rgb, p.rgb, p.a * 0.5); a = max(a, p.a); } else c.rgb += p.rgb * p.a * 0.5; }
  if (glow.y > 0) { float f = smoothstep(fb.z, max(fb.w, fb.z + 0.01), t4.Sample(s0, uv * fb.xy + wpan.zw).r); if (parts.x > 0) c.rgb *= 0.9 + 0.35 * f; else a *= saturate(f * 1.6 + 0.35); }
  if (fres.w > 0) c.rgb += t7.Sample(s0, uv).rgb * pow(1 - nv, ex.y * 2) * (ex.x > 0 ? t9.Sample(s0, uv).g * 0.5 + 0.5 : 1) * 0.45;
  if (glow.z > 0) a *= t10.Sample(s0, uv).r;
  a = saturate(a * glow.w); c.rgb *= ex.z;
  clip(a - 0.03); return float4(c.rgb, a);
}

struct FxV { float3 p : P; float4 c : C; float2 a : TA; float2 b : TB; float2 e : TC; float3 m : M; };
struct FxO { float4 p : SV_Position; float4 c : C; float2 a : TA; float2 b : TB; float2 e : TC; float3 m : M; float3 n : N; float3 w : W; };
float4 place(float3 p) {
  float4 c = mul(float4(p, 1), vp); float3 d = eye.xyz - p; float n = length(d);
  if (pal.y != 0 && c.w > 0) { float4 q = mul(float4(p + d / n * min(-pal.y, n * 0.8), 1), vp); c.z = q.z / q.w * c.w; }
  return c;
}
FxO VSQuad(FxV v) {
  FxO o; o.p = place(v.p); o.c = v.c; o.a = v.a; o.b = v.b; o.e = v.e; o.m = v.m; o.n = 0; o.w = v.p; return o;
}
float2 xf(float2 uv, float4 k) { return uv * k.xy + k.zw; }
// The shared skin material: every layer is off unless the skin's own data turns it on.
float4 PSMat(ModelO i) : SV_Target {
  float4 c = t0.Sample(s0, i.uv);
  float3 n = normalize(i.n + 1e-6), e = normalize(eye.xyz - i.w);
  float nv = saturate(abs(dot(n, e)));
  if (mOpt2.x > 0) { float4 u = t1.Sample(s0, xf(i.uv, mUnder)); c.rgb = lerp(u.rgb, c.rgb, c.a); c.a = max(c.a, u.a); }
  c.rgb *= mTint.rgb;
  float4 rma = mOpt.z > 0 ? t10.Sample(s0, i.uv) : float4(1, 0, 1, 1);
  float3 key = normalize(float3(0.35, 0.8, -0.5)); float kl = saturate(dot(n, key));
  float3 r = cross(e, abs(e.y) > 0.99 ? float3(1, 0, 0) : float3(0, 1, 0)); r = normalize(r); float3 u2 = cross(r, e);
  if (mCap.w > 0) {
    float2 q = float2(-dot(n, r), -dot(n, u2)) * 0.48 + 0.5;
    float4 q3 = t3.Sample(s0, i.uv); float k = mOpt2.w > 0 ? max(q3.r, max(q3.g, q3.b)) : 1;
    float3 m = t2.SampleLevel(sc, q, 0).rgb * mCap.rgb;
    c.rgb = lerp(c.rgb, c.rgb * m * 1.6 + m * m * 0.35, saturate(k) * mCap.w);
  }
  float lit = 0.84 + 0.28 * kl;
  if (mOpt.x > 0) { float3 ramp = t7.SampleLevel(sc, float2(saturate(dot(n, key) * 0.5 + 0.5), 0.5), 0).rgb; c.rgb *= lerp(1, 0.55 + 0.55 * ramp, 0.8); lit = 1; }
  if (mOpt.z > 0) { float3 h = normalize(key + e); float g = 1 - saturate(rma.r); c.rgb = c.rgb * lerp(1, rma.b, 0.5) + c.rgb * rma.g * pow(saturate(dot(n, h)), 4 + 60 * g) * (0.5 + 2 * g); }
  c.rgb *= lit;
  if (mOpt.y > 0) { float3 f = t9.SampleLevel(sc, float2(1 - nv, 0.5), 0).rgb; c.rgb += f * mOpt.y * t5.Sample(s0, i.uv).r * 0.6; }
  if (mGlow.w > 0) {
    float2 q = mOpt2.y > 0 ? i.p.xy / 512 : i.uv;
    c.rgb += t4.Sample(s0, xf(q, mScroll)).rgb * mGlow.rgb * t5.Sample(s0, i.uv).r;
  }
  if (mBloom.w > 0) c.rgb += mBloom.rgb * mBloom.w * t6.Sample(s0, i.uv).r;
  if (mFres.w > 0) c.rgb += mFres.rgb * pow(1 - nv, 1 + 3 * mFres.w) * 0.6;
  if (mEdge.w > 0) c.rgb = lerp(mEdge.rgb, c.rgb, smoothstep(mEdge.w * 0.6, mEdge.w, nv));
  c.rgb += pow(1 - nv, 3) * 0.10 * c.rgb;
  float a = mOpt.w > 0 ? 1 : saturate(c.a * mOpt2.z);
  if (mOpt.w == 2) { float3 g = c.rgb * mOpt2.z; a = saturate(max(g.r, max(g.g, g.b)) * 1.4); c.rgb = g / max(a, 0.05); }
  if (mOpt.w == 3) a = saturate(pow(1 - nv, 1.5) * 1.2);
  if (mOpt.w == 5) a = saturate(t5.Sample(s0, i.uv).r * (0.5 + t5.Sample(s0, xf(i.uv, mScroll)).b));
  if (mOpt.w == 4) a = saturate(pow(nv, 1.5) * 0.9);
  clip(a - 0.04); return float4(c.rgb, a);
}
void fxuv(inout FxO o, float2 uv) {
  float s, c; sincos(misc.w, s, c); float2 q = uv - 0.5;
  o.a = xf(float2(q.x * c - q.y * s, q.x * s + q.y * c) + 0.5, uvA);
  float s2, c2; sincos(turnB.x, s2, c2);
  o.b = xf(float2(q.x * c2 - q.y * s2, q.x * s2 + q.y * c2) + 0.5, uvB); o.e = xf(uv, uvC); o.c = tint; o.m = misc.xyz;
}
struct MeshV { float3 p : P; float2 uv : T; float3 n : N; float4 c : C; };
FxO VSMesh(MeshV v) {
  FxO o; float4 q = float4(v.p, 1); float3 p = float3(dot(w0, q), dot(w1, q), dot(w2, q));
  o.p = place(p); o.w = p; o.n = float3(dot(w0.xyz, v.n), dot(w1.xyz, v.n), dot(w2.xyz, v.n));
  fxuv(o, v.uv); o.c *= v.c; return o; // the mesh's own corner colours fade its edges
}
FxO VSSkinFx(SkinV v) {
  FxO o; float3 p, n; skin(v, p, n);
  o.p = place(p); o.w = p; o.n = n; fxuv(o, v.uv); return o;
}
float4 PSFx(FxO i) : SV_Target {
  clip(i.w.y - ground.x); // the map's ground hides whatever reaches below it
  float4 t;
  if (pal.w == 1) t = t0.Sample(s0, float2(i.p.x * view.x - 1, 1 - i.p.y * view.y) * uvA.xy + uvA.zw); // pinned to the screen
  else { t = t0.Sample(s0, i.a); if (pal.w == 2) t.a = t0.Sample(s0, i.e).a; }                        // the picture moves, its shape doesn't
  if (on.w > 0) { float g = dot(t, mixP); t.rgb = t4.Sample(sc, float2(g + shine2.w, pal.x)).rgb; }
  if (on.x > 0) t *= t1.Sample(s1, i.b);
  float4 c = t * i.c;
  if (on.z > 0) c *= t3.Sample(sc, i.m.xy);
  if (on.y > 0) {
    // The mask follows the main texture; a slice of it shows while the drive value passes through.
    float e = saturate(dot(t2.Sample(s2, i.a), mixer)), d = i.m.z;
    float k = saturate((d - e + cut.w) / max(cut.y, 0.001)) - saturate((d - e) / max(cut.z, 0.001));
    c.a *= k; if (pal.z < 0.5) c.rgb *= k;
  }
  if (rim.w > 0) { float v = saturate(dot(normalize(i.n + 1e-6), normalize(eye.xyz - i.w))); c.rgb += rim.rgb * (1 - pow(v, rim.w)) * c.a; }
  if (shine.w > 0) {
    float3 n = normalize(i.n + 1e-6), e = normalize(eye.xyz - i.w); float f = lerp(shine2.x, shine2.y, 1 - pow(saturate(dot(n, e)), shine2.z));
    c.rgb = saturate(c.rgb + cube.Sample(sc, reflect(-e, n)).rgb * f * lerp(1, shine.rgb, f));
  }
  clip(c.a - cut.x);
  if (turnB.z > 0) {
    float z = deep.Load(int2(i.p.xy), 0); float far = view.w / (z - view.z), here = view.w / (i.p.z - view.z);
    float q = smoothstep(0, 1, saturate((far - here - turnB.w) / turnB.z)); c.a *= q; if (pal.z < 0.5) c.rgb *= q;
  }
  if (turnB.y != 0) {
    float2 d = t4.Sample(s0, i.a).rg * 2 - 1; float w, h; scene.GetDimensions(w, h);
    d *= step(0.02, abs(d));
    if (dot(i.n, i.n) < 0.5) { float2 b = min(i.e, 1 - i.e); d *= saturate(min(b.x, b.y) * 6); } // flat pieces fade at their border
    return float4(scene.SampleLevel(sc, i.p.xy / float2(w, h) + d * turnB.y * saturate(c.a), 0).rgb, 1);
  }
  c = saturate(c); // the game caps a layer before its transparency thins it
  if (pal.z < 0.5) return float4(c.rgb * saturate(i.c.a), 1);   // additive, texture alpha ignored
  if (pal.z < 1.5) return c;                                     // alpha blend
  return float4(c.rgb * saturate(c.a), 1);                       // weighted additive / subtractive
}

struct GridO { float4 p : SV_Position; float2 g : G; };
GridO VSGrid(uint id : SV_VertexID) {
  float2 c = float2((id & 1) ? 1 : -1, (id & 2) ? 1 : -1) * 600;
  GridO o; o.p = mul(float4(c.x, 0, c.y, 1), vp); o.g = c; return o;
}
float4 PSGrid(GridO i) : SV_Target {
  float2 g = i.g / 50, d = abs(frac(g - 0.5) - 0.5) / fwidth(g);
  float l = 1 - saturate(min(d.x, d.y)); float r = length(i.g);
  float ring = 1 - saturate(abs(r - 100) / fwidth(r));
  float a = max(l * 0.16, ring * 0.4) * saturate(1 - r / 580);
  return float4(0.72, 0.70, 0.82, a);
}

struct UiV { float2 p : P; float2 uv : T; float4 c : C; float3 r : R; };
struct UiO { float4 p : SV_Position; float2 uv : T; float4 c : C; nointerpolation float3 r : R; };
UiO VSUi(UiV v) { UiO o; o.p = float4(v.p.x * view.x - 1, 1 - v.p.y * view.y, 0, 1); o.uv = v.uv; o.c = v.c; o.r = v.r; return o; }
float4 PSUi(UiO i) : SV_Target {
  if (i.r.z < 0) return float4(i.c.rgb, i.c.a * t0.Load(int3(i.uv, 0)).r);
  float2 q = abs(i.uv) - i.r.xy + i.r.z;
  float d = length(max(q, 0)) + min(max(q.x, q.y), 0) - i.r.z;
  return float4(i.c.rgb, i.c.a * saturate(0.5 - d));
}

// Glow: the bright layer is shrunk step by step, then blurred back up and added.
struct FullO { float4 p : SV_Position; float2 uv : T; };
FullO VSFull(uint id : SV_VertexID) { FullO o; o.uv = float2((id << 1) & 2, id & 2); o.p = float4(o.uv * float2(2, -2) + float2(-1, 1), 0, 1); return o; }
float4 PSDown(FullO i) : SV_Target {
  float2 s; t0.GetDimensions(s.x, s.y); float2 d = 1 / s; float4 c = t0.SampleLevel(sc, i.uv, 0) * 4;
  c += t0.SampleLevel(sc, i.uv - d, 0) + t0.SampleLevel(sc, i.uv + d, 0) + t0.SampleLevel(sc, i.uv + float2(d.x, -d.y), 0) + t0.SampleLevel(sc, i.uv + float2(-d.x, d.y), 0); return c / 8;
}
float4 PSUp(FullO i) : SV_Target {
  float2 s; t0.GetDimensions(s.x, s.y); float2 d = 0.5 / s; float4 c = 0;
  c += t0.SampleLevel(sc, i.uv + float2(-d.x * 2, 0), 0) + t0.SampleLevel(sc, i.uv + float2(d.x * 2, 0), 0) + t0.SampleLevel(sc, i.uv + float2(0, d.y * 2), 0) + t0.SampleLevel(sc, i.uv + float2(0, -d.y * 2), 0);
  c += 2 * (t0.SampleLevel(sc, i.uv + d, 0) + t0.SampleLevel(sc, i.uv - d, 0) + t0.SampleLevel(sc, i.uv + float2(d.x, -d.y), 0) + t0.SampleLevel(sc, i.uv + float2(-d.x, d.y), 0)); // Only the last step lands on the picture. Its strength is a judgement: enough to spread, not so much that lit gold turns white.
  return c / 12 * (s.x * view.x > 0.9 ? 0.2 : 0.5);
}

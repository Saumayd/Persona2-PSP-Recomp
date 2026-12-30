#version 450

layout(location = 0) in vec2 in_uv;

layout(set = 2, binding = 0) uniform sampler2D tex_curr;
layout(set = 2, binding = 1) uniform sampler2D tex_prev;
layout(set = 3, binding = 0) uniform PostConstants {
    vec4 src_info; // xy: 1/src_w, 1/src_h, zw: src_w, src_h
    vec4 out_info; // xy: dst_w, dst_h, z: shader_preset, w: interp_t
    vec4 fsr_info; // x: filter_mode (0:Near,1:Lin,2:FSR1 Bal,3:FSR1 Ultra,4:FSR1+AA), y: frame_gen_mode / aa_mode, z: pass_mode, w: rcas_sharp
};

layout(location = 0) out vec4 out_target;

float luma(vec3 c) {
    return dot(c, vec3(0.299, 0.587, 0.114));
}

vec3 sample_src(vec2 uv) {
    return textureLod(tex_curr, uv, 0.0).rgb;
}

vec3 sample_prev(vec2 uv) {
    return textureLod(tex_prev, uv, 0.0).rgb;
}

vec2 estimate_mv(vec2 uv, vec2 rcp) {
    vec3 cC = sample_src(uv);
    vec3 p0 = sample_prev(uv);
    if (dot(abs(cC - p0), vec3(1.0)) < 0.018) {
        return vec2(0.0);
    }
    vec3 cE = sample_src(uv + vec2(rcp.x, 0.0));
    vec3 cS = sample_src(uv + vec2(0.0, rcp.y));
    float best_sad = dot(abs(cC - p0), vec3(1.0)) * 0.85;
    vec2 best_mv = vec2(0.0);
    const vec2 dirs[8] = vec2[8](
        vec2( 1.0,  0.0), vec2(-1.0,  0.0), vec2( 0.0,  1.0), vec2( 0.0, -1.0),
        vec2( 2.0,  0.0), vec2(-2.0,  0.0), vec2( 0.0,  2.0), vec2( 0.0, -2.0));
    for (int i = 0; i < 8; ++i) {
        vec2 mv = dirs[i] * rcp;
        vec3 pC = sample_prev(uv + mv);
        vec3 pE = sample_prev(uv + mv + vec2(rcp.x, 0.0));
        vec3 pS = sample_prev(uv + mv + vec2(0.0, rcp.y));
        float sad = (dot(abs(cC - pC), vec3(1.0)) +
                     dot(abs(cE - pE) + abs(cS - pS), vec3(0.5))) * 0.55;
        if (sad < best_sad) {
            best_sad = sad;
            best_mv = mv;
        }
    }
    return best_mv;
}

vec3 read_frame(vec2 uv, vec2 rcp) {
    if (out_info.w < 0.999) {
        float t = out_info.w;
        if (int(round(fsr_info.y)) == 1) {
            vec2 mv = estimate_mv(uv, rcp);
            return mix(sample_prev(uv + mv * t), sample_src(uv - mv * (1.0 - t)), t);
        }
        return mix(sample_prev(uv), sample_src(uv), t);
    }
    return sample_src(uv);
}

// Quality edge-search FXAA (cardinal + diagonal 3x3, second-derivative orientation, endpoint search).
vec3 apply_fxaa_quality(vec2 uv, vec2 rcp, float rel_thresh, float sub_amt) {
    vec3 cM = sample_src(uv);
    float lM = luma(cM);
    float lN = luma(sample_src(uv + vec2(0.0, -rcp.y)));
    float lS = luma(sample_src(uv + vec2(0.0,  rcp.y)));
    float lW = luma(sample_src(uv + vec2(-rcp.x, 0.0)));
    float lE = luma(sample_src(uv + vec2( rcp.x, 0.0)));

    float lMin = min(lM, min(min(lN, lS), min(lW, lE)));
    float lMax = max(lM, max(max(lN, lS), max(lW, lE)));
    float lRange = lMax - lMin;
    if (lRange < max(0.0312, lMax * rel_thresh)) return cM;

    float lNW = luma(sample_src(uv + vec2(-rcp.x, -rcp.y)));
    float lNE = luma(sample_src(uv + vec2( rcp.x, -rcp.y)));
    float lSW = luma(sample_src(uv + vec2(-rcp.x,  rcp.y)));
    float lSE = luma(sample_src(uv + vec2( rcp.x,  rcp.y)));

    float edgeHorz = abs(lNW + lSW - 2.0 * lW) +
                     2.0 * abs(lN + lS - 2.0 * lM) +
                     abs(lNE + lSE - 2.0 * lE);
    float edgeVert = abs(lNW + lNE - 2.0 * lN) +
                     2.0 * abs(lW + lE - 2.0 * lM) +
                     abs(lSW + lSE - 2.0 * lS);
    bool isHorz = edgeHorz >= edgeVert;

    float luma1 = isHorz ? lN : lW;
    float luma2 = isHorz ? lS : lE;
    float g1 = abs(luma1 - lM);
    float g2 = abs(luma2 - lM);
    bool steep1 = g1 >= g2;
    float gradScaled = 0.25 * max(g1, g2);
    float lumaLocalAvg = 0.5 * ((steep1 ? luma1 : luma2) + lM);

    vec2 normal = isHorz ? vec2(0.0, steep1 ? -rcp.y : rcp.y)
                         : vec2(steep1 ? -rcp.x : rcp.x, 0.0);
    vec2 tangent = isHorz ? vec2(rcp.x, 0.0) : vec2(0.0, rcp.y);
    vec2 baseUv = uv + 0.5 * normal;

    float d1 = 1.0, d2 = 1.0;
    float end1 = 0.0, end2 = 0.0;
    bool reached1 = false, reached2 = false;
    const float steps[5] = float[5](1.0, 1.5, 2.0, 2.0, 4.0);
    for (int i = 0; i < 5; ++i) {
        if (!reached1) {
            end1 = luma(sample_src(baseUv - tangent * d1)) - lumaLocalAvg;
            reached1 = abs(end1) >= gradScaled;
            if (!reached1) d1 += steps[i];
        }
        if (!reached2) {
            end2 = luma(sample_src(baseUv + tangent * d2)) - lumaLocalAvg;
            reached2 = abs(end2) >= gradScaled;
            if (!reached2) d2 += steps[i];
        }
    }

    bool closer1 = d1 < d2;
    float distFinal = min(d1, d2);
    float span = max(d1 + d2, 1.0);
    bool goodSpan = ((closer1 ? end1 : end2) < 0.0) != ((lM - lumaLocalAvg) < 0.0);
    float edgeOffset = goodSpan ? max(0.0, 0.5 - distFinal / span) : 0.0;

    float avgLuma = (2.0 * (lN + lS + lW + lE) + (lNW + lNE + lSW + lSE)) * (1.0 / 12.0);
    float subRaw = clamp(abs(avgLuma - lM) / lRange, 0.0, 1.0);
    float subSmooth = (-2.0 * subRaw + 3.0) * subRaw * subRaw;
    float finalOffset = max(edgeOffset, subSmooth * subSmooth * sub_amt);
    if (finalOffset <= 1e-4) return cM;

    return sample_src(uv + normal * finalOffset);
}

float color_delta_max(vec3 a, vec3 b) {
    vec3 d = abs(a - b);
    return max(d.r, max(d.g, d.b));
}

// Directionally Localized Anti-Aliasing (DLAA): smooths stair-steps along long edges while keeping text stems crisp.
vec3 apply_dlaa(vec2 uv, vec2 rcp) {
    vec3 cM = sample_src(uv);
    float lM = luma(cM);
    vec3 cN = sample_src(uv + vec2(0.0, -rcp.y));
    vec3 cS = sample_src(uv + vec2(0.0,  rcp.y));
    vec3 cW = sample_src(uv + vec2(-rcp.x, 0.0));
    vec3 cE = sample_src(uv + vec2( rcp.x, 0.0));
    float lN = luma(cN), lS = luma(cS), lW = luma(cW), lE = luma(cE);
    float longH = (luma(sample_src(uv + vec2(-2.0 * rcp.x, 0.0))) + lW + lM + lE +
                   luma(sample_src(uv + vec2( 2.0 * rcp.x, 0.0)))) * 0.2;
    float longV = (luma(sample_src(uv + vec2(0.0, -2.0 * rcp.y))) + lN + lM + lS +
                   luma(sample_src(uv + vec2(0.0,  2.0 * rcp.y)))) * 0.2;

    float spanV = abs(lN - lS), spanH = abs(lW - lE);
    float hpV = abs(lN + lS - 2.0 * lM), hpH = abs(lW + lE - 2.0 * lM);
    bool symHSpike = (lW < lM - 0.04 && lE < lM - 0.04) || (lW > lM + 0.04 && lE > lM + 0.04);
    bool symVSpike = (lN < lM - 0.04 && lS < lM - 0.04) || (lN > lM + 0.04 && lS > lM + 0.04);
    float wV = 0.0, wH = 0.0;
    if (!symHSpike && (spanV > 0.05 || hpV > 0.08)) {
        float ratioH = abs(longH - lM) / max(max(spanV, hpV * 0.5), 1e-4);
        wV = clamp(ratioH * 0.65, 0.0, 0.5);
    }
    if (!symVSpike && (spanH > 0.05 || hpH > 0.08)) {
        float ratioV = abs(longV - lM) / max(max(spanH, hpH * 0.5), 1e-4);
        wH = clamp(ratioV * 0.65, 0.0, 0.5);
    }
    if (!symHSpike && !symVSpike) {
        wV = max(wV, clamp((hpV - 0.14) * 2.0, 0.0, 0.25) * clamp(1.0 - hpH * 3.0, 0.0, 1.0));
        wH = max(wH, clamp((hpH - 0.14) * 2.0, 0.0, 0.25) * clamp(1.0 - hpV * 3.0, 0.0, 1.0));
    }
    float wSum = wV + wH;
    if (wSum <= 1e-4) return cM;
    bool vBright = longH > lM;
    bool hBright = longV > lM;
    vec3 nbrV = ((lN > lS) == vBright) ? cN : cS;
    vec3 nbrH = ((lW > lE) == hBright) ? cW : cE;
    float blend = min(0.5, max(wV, wH));
    vec3 nbr = (nbrV * wV + nbrH * wH) / wSum;
    return mix(cM, nbr, blend);
}

float morph_diff(vec3 a, vec3 b, bool smaa) {
    return smaa ? color_delta_max(a, b) : abs(luma(a) - luma(b));
}

bool morph_has_edge(vec2 uvA, vec2 uvB, bool smaa, float thr) {
    vec3 a = sample_src(uvA);
    vec3 b = sample_src(uvB);
    float d = morph_diff(a, b, smaa);
    if (d < thr) return false;
    if (!smaa) return true;
    vec2 step = uvB - uvA;
    float dPrev = color_delta_max(sample_src(uvA - step), a);
    float dNext = color_delta_max(b, sample_src(uvB + step));
    return d >= 0.45 * max(dPrev, dNext);
}

float morph_trap_area(int dIn, int span) {
    if (span <= 0) return 0.0;
    float invSpan = 1.0 / float(span);
    float t0 = float(dIn) * invSpan;
    float t1 = float(dIn + 1) * invSpan;
    if (t0 >= 0.5) return 0.0;
    float u0 = 0.5 - t0;
    float u1 = max(0.0, 0.5 - t1);
    float frac = (min(t1, 0.5) - t0) * float(span);
    return 0.5 * (u0 + u1) * frac;
}

float morph_edge_weight(vec2 uv, vec2 normal, vec2 tangent, bool smaa) {
    float thr = smaa ? 0.055 : 0.065;
    int maxSteps = smaa ? 12 : 10;
    if (!morph_has_edge(uv, uv + normal, smaa, thr)) return 0.0;

    int dl = 0;
    bool lIn = false, lOut = false;
    for (int il = 1; il <= 12; ++il) {
        if (il > maxSteps) break;
        vec2 prev = uv - tangent * float(il - 1);
        vec2 p = uv - tangent * float(il);
        bool cIn = morph_has_edge(prev, p, smaa, thr);
        bool cOut = morph_has_edge(prev + normal, p + normal, smaa, thr);
        bool keep = morph_has_edge(p, p + normal, smaa, thr);
        if (!keep || cIn || cOut) { lIn = cIn; lOut = cOut; break; }
        dl = il;
    }
    int dr = 0;
    bool rIn = false, rOut = false;
    for (int ir = 1; ir <= 12; ++ir) {
        if (ir > maxSteps) break;
        vec2 prev = uv + tangent * float(ir - 1);
        vec2 p = uv + tangent * float(ir);
        bool cIn = morph_has_edge(prev, p, smaa, thr);
        bool cOut = morph_has_edge(prev + normal, p + normal, smaa, thr);
        bool keep = morph_has_edge(p, p + normal, smaa, thr);
        if (!keep || cIn || cOut) { rIn = cIn; rOut = cOut; break; }
        dr = ir;
    }
    int span = dl + dr + 1;
    bool lOnlyIn = lIn && !lOut;
    bool lOnlyOut = !lIn && lOut;
    bool rOnlyIn = rIn && !rOut;
    bool rOnlyOut = !rIn && rOut;
    float area = 0.0;
    if (lOnlyIn && rOnlyOut) {
        area = morph_trap_area(dl, span);
    } else if (rOnlyIn && lOnlyOut) {
        area = morph_trap_area(dr, span);
    } else if (!smaa && span >= 3 && lOnlyIn && rOnlyIn) {
        area = morph_trap_area(min(dl, dr), span) * 0.25;
    }
    return clamp(area, 0.0, 0.5);
}

// Morphological AA (MLAA) or single-pass SMAA 1x (color-edge + local contrast + corner preservation).
vec3 apply_morph_aa(vec2 uv, vec2 rcp, bool smaa) {
    vec3 cM = sample_src(uv);
    vec3 cN = sample_src(uv + vec2(0.0, -rcp.y));
    vec3 cS = sample_src(uv + vec2(0.0,  rcp.y));
    vec3 cW = sample_src(uv + vec2(-rcp.x, 0.0));
    vec3 cE = sample_src(uv + vec2( rcp.x, 0.0));
    float wn = morph_edge_weight(uv, vec2(0.0, -rcp.y), vec2(rcp.x, 0.0), smaa);
    float ws = morph_edge_weight(uv, vec2(0.0,  rcp.y), vec2(rcp.x, 0.0), smaa);
    float ww = morph_edge_weight(uv, vec2(-rcp.x, 0.0), vec2(0.0, rcp.y), smaa);
    float we = morph_edge_weight(uv, vec2( rcp.x, 0.0), vec2(0.0, rcp.y), smaa);
    float sum = wn + ws + ww + we;
    if (sum <= 1e-4) return cM;
    float scale = (sum > 0.5) ? (0.5 / sum) : 1.0;
    float wm = 1.0 - sum * scale;
    return cM * wm + cN * (wn * scale) + cS * (ws * scale) + cW * (ww * scale) + cE * (we * scale);
}

// Normal Filter AA (NFAA): Sobel edge-normal filter gated by diagonalness to preserve 1px H/V text stems.
vec3 apply_nfaa(vec2 uv, vec2 rcp) {
    vec3 cM = sample_src(uv);
    float lNW = luma(sample_src(uv + vec2(-rcp.x, -rcp.y)));
    float lN  = luma(sample_src(uv + vec2(0.0,    -rcp.y)));
    float lNE = luma(sample_src(uv + vec2( rcp.x, -rcp.y)));
    float lW  = luma(sample_src(uv + vec2(-rcp.x,  0.0)));
    float lE  = luma(sample_src(uv + vec2( rcp.x,  0.0)));
    float lSW = luma(sample_src(uv + vec2(-rcp.x,  rcp.y)));
    float lS  = luma(sample_src(uv + vec2(0.0,     rcp.y)));
    float lSE = luma(sample_src(uv + vec2( rcp.x,  rcp.y)));
    float gx = (lNE + 2.0 * lE + lSE) - (lNW + 2.0 * lW + lSW);
    float gy = (lSW + 2.0 * lS + lSE) - (lNW + 2.0 * lN + lNE);
    float gradLen = sqrt(gx * gx + gy * gy);
    if (gradLen < 0.24) return cM;
    vec2 n = vec2(gx, gy) / gradLen;
    float diag = abs(n.x) * abs(n.y);
    if (diag < 0.05) return cM;
    float strength = clamp((gradLen - 0.24) * 1.4, 0.0, 1.0) * clamp(diag * 2.5, 0.0, 1.0);
    if (strength <= 1e-4) return cM;
    vec2 t = vec2(-n.y, n.x);
    vec2 stepUv = rcp * 0.65;
    vec3 avg = (sample_src(uv + t * stepUv) +
                sample_src(uv - t * stepUv) +
                sample_src(uv + (n * 0.5 + t * 0.5) * stepUv) +
                sample_src(uv + (n * 0.5 - t * 0.5) * stepUv)) * 0.25;
    return mix(cM, avg, 0.72 * strength);
}

void easu_set(inout vec2 dir, inout float len, float w, float la, float lb, float lc, float ld, float le) {
    float dc = ld - lc;
    float cb = lc - lb;
    float maxX = max(abs(dc), abs(cb));
    float dx = ld - lb;
    float lx = maxX > 1e-5 ? clamp(abs(dx) / maxX, 0.0, 1.0) : 0.0;
    dir.x += dx * w;

    float ec = le - lc;
    float ca = lc - la;
    float maxY = max(abs(ec), abs(ca));
    float dy = le - la;
    float ly = maxY > 1e-5 ? clamp(abs(dy) / maxY, 0.0, 1.0) : 0.0;
    dir.y += dy * w;

    len += (lx * lx + ly * ly) * 0.5 * w;
}

void easu_tap(inout vec3 accum, inout float aw, vec2 off, vec2 dir, vec2 len2, float lob, float clp, vec3 px) {
    float rx = off.x * dir.x + off.y * dir.y;
    float ry = off.x * (-dir.y) + off.y * dir.x;
    vec2 s = vec2(rx * len2.x, ry * len2.y);
    float d2 = min(dot(s, s), clp);
    float wB = 0.4 * d2 - 1.0;
    float wA = lob * d2 - 1.0;
    float w = (1.5625 * wB * wB - 0.5625) * (wA * wA);
    accum += px * w;
    aw += w;
}

vec3 fetch_texel(vec2 coord, vec2 src_size, vec2 src_rcp) {
    vec2 c = clamp(coord, vec2(0.0), src_size - 1.0);
    return sample_src((c + 0.5) * src_rcp);
}

// True 12-tap AMD FidelityFX FSR 1.0 EASU (anisotropic edge-aligned Lanczos2).
vec3 apply_easu(vec2 uv, vec2 src_size, vec2 src_rcp) {
    vec2 pp = uv * src_size - 0.5;
    vec2 fp = floor(pp);
    vec2 f = pp - fp;

    vec3 pb = fetch_texel(fp + vec2( 0.0, -1.0), src_size, src_rcp);
    vec3 pc = fetch_texel(fp + vec2( 1.0, -1.0), src_size, src_rcp);
    vec3 pe = fetch_texel(fp + vec2(-1.0,  0.0), src_size, src_rcp);
    vec3 pf = fetch_texel(fp + vec2( 0.0,  0.0), src_size, src_rcp);
    vec3 pg = fetch_texel(fp + vec2( 1.0,  0.0), src_size, src_rcp);
    vec3 ph = fetch_texel(fp + vec2( 2.0,  0.0), src_size, src_rcp);
    vec3 pi = fetch_texel(fp + vec2(-1.0,  1.0), src_size, src_rcp);
    vec3 pj = fetch_texel(fp + vec2( 0.0,  1.0), src_size, src_rcp);
    vec3 pk = fetch_texel(fp + vec2( 1.0,  1.0), src_size, src_rcp);
    vec3 pl = fetch_texel(fp + vec2( 2.0,  1.0), src_size, src_rcp);
    vec3 pn = fetch_texel(fp + vec2( 0.0,  2.0), src_size, src_rcp);
    vec3 po = fetch_texel(fp + vec2( 1.0,  2.0), src_size, src_rcp);

    vec2 dir = vec2(0.0);
    float len = 0.0;
    easu_set(dir, len, (1.0 - f.x) * (1.0 - f.y), luma(pb), luma(pe), luma(pf), luma(pg), luma(pj));
    easu_set(dir, len, f.x * (1.0 - f.y), luma(pc), luma(pf), luma(pg), luma(ph), luma(pk));
    easu_set(dir, len, (1.0 - f.x) * f.y, luma(pf), luma(pi), luma(pj), luma(pk), luma(pn));
    easu_set(dir, len, f.x * f.y, luma(pg), luma(pj), luma(pk), luma(pl), luma(po));

    float dirSq = dot(dir, dir);
    if (dirSq < (1.0 / 32768.0)) {
        dir = vec2(1.0, 0.0);
        len = 0.0;
    } else {
        dir *= inversesqrt(dirSq);
    }
    len = clamp(len, 0.0, 1.0);
    float stretch = dot(dir, dir) / max(abs(dir.x), abs(dir.y));
    vec2 len2 = vec2(1.0 + (stretch - 1.0) * len, 1.0 - 0.5 * len);
    float lob = 0.5 - 0.25 * len;
    float clp = 1.0 / lob;

    vec3 accum = vec3(0.0);
    float aw = 0.0;
    easu_tap(accum, aw, vec2( 0.0, -1.0) - f, dir, len2, lob, clp, pb);
    easu_tap(accum, aw, vec2( 1.0, -1.0) - f, dir, len2, lob, clp, pc);
    easu_tap(accum, aw, vec2(-1.0,  0.0) - f, dir, len2, lob, clp, pe);
    easu_tap(accum, aw, vec2( 0.0,  0.0) - f, dir, len2, lob, clp, pf);
    easu_tap(accum, aw, vec2( 1.0,  0.0) - f, dir, len2, lob, clp, pg);
    easu_tap(accum, aw, vec2( 2.0,  0.0) - f, dir, len2, lob, clp, ph);
    easu_tap(accum, aw, vec2(-1.0,  1.0) - f, dir, len2, lob, clp, pi);
    easu_tap(accum, aw, vec2( 0.0,  1.0) - f, dir, len2, lob, clp, pj);
    easu_tap(accum, aw, vec2( 1.0,  1.0) - f, dir, len2, lob, clp, pk);
    easu_tap(accum, aw, vec2( 2.0,  1.0) - f, dir, len2, lob, clp, pl);
    easu_tap(accum, aw, vec2( 0.0,  2.0) - f, dir, len2, lob, clp, pn);
    easu_tap(accum, aw, vec2( 1.0,  2.0) - f, dir, len2, lob, clp, po);

    vec3 mn4 = min(min(pf, pg), min(pj, pk));
    vec3 mx4 = max(max(pf, pg), max(pj, pk));
    return clamp(accum / max(aw, 1e-4), mn4, mx4);
}

// 4-tap rotated-grid supersampled downsample for crisp high-internal-res antialiasing.
vec3 apply_downsample_rgss(vec2 uv, vec2 src_size, vec2 dst_size, vec2 src_rcp) {
    vec2 step_uv = (src_size / max(dst_size, vec2(1.0))) * src_rcp;
    vec3 c0 = sample_src(uv + vec2( 0.125,  0.375) * step_uv);
    vec3 c1 = sample_src(uv + vec2(-0.125, -0.375) * step_uv);
    vec3 c2 = sample_src(uv + vec2( 0.375, -0.125) * step_uv);
    vec3 c3 = sample_src(uv + vec2(-0.375,  0.125) * step_uv);
    return (c0 + c1 + c2 + c3) * 0.25;
}

// True AMD FidelityFX FSR 1.0 RCAS in output pixel space (per-channel safe negative lobe).
vec3 apply_rcas(vec2 uv, vec2 rcp, float sharp) {
    vec3 e = sample_src(uv);
    vec3 n = sample_src(uv + vec2(0.0, -rcp.y));
    vec3 s = sample_src(uv + vec2(0.0,  rcp.y));
    vec3 w = sample_src(uv + vec2(-rcp.x, 0.0));
    vec3 ea = sample_src(uv + vec2( rcp.x, 0.0));

    vec3 mn = min(e, min(min(n, s), min(w, ea)));
    vec3 mx = max(e, max(max(n, s), max(w, ea)));
    vec3 hitMin = mn / max(4.0 * mx, vec3(1e-5));
    vec3 hitMax = (1.0 - mx) / max(4.0 * (1.0 - mn), vec3(1e-5));
    vec3 limitRGB = min(hitMin, hitMax);
    float safeLobe = min(limitRGB.r, min(limitRGB.g, limitRGB.b));
    float peak = mix(0.06, 0.1875, clamp(sharp, 0.0, 1.0));
    float lobe = -min(max(safeLobe, 0.0), peak);
    float rcpL = 1.0 / (1.0 + 4.0 * lobe);
    return clamp((e + lobe * (n + s + w + ea)) * rcpL, 0.0, 1.0);
}

void main() {
    int preset = int(round(out_info.z));
    int filt = int(round(fsr_info.x));
    int pass_mode = int(round(fsr_info.z));
    vec2 rcp = src_info.xy;

    if (pass_mode == 3) {
        out_target = vec4(read_frame(in_uv, rcp), 1.0);
        return;
    }

    if (pass_mode == 0) {
        int aa_mode = int(round(fsr_info.y));
        if (aa_mode <= 0) {
            out_target = vec4(sample_src(in_uv), 1.0);
        } else if (aa_mode == 2) {
            out_target = vec4(apply_dlaa(in_uv, rcp), 1.0);
        } else if (aa_mode == 3) {
            out_target = vec4(apply_morph_aa(in_uv, rcp, false), 1.0);
        } else if (aa_mode == 4) {
            out_target = vec4(apply_morph_aa(in_uv, rcp, true), 1.0);
        } else if (aa_mode == 5) {
            out_target = vec4(apply_nfaa(in_uv, rcp), 1.0);
        } else {
            float rel_thresh = (filt == 4) ? 0.083 : 0.125;
            float sub_amt = (filt == 4) ? 0.50 : (preset == 1 && filt < 2 ? 0.55 : 0.30);
            out_target = vec4(apply_fxaa_quality(in_uv, rcp, rel_thresh, sub_amt), 1.0);
        }
        return;
    }

    if (pass_mode == 1) {
        bool down = (out_info.x < src_info.z - 0.5) || (out_info.y < src_info.w - 0.5);
        bool same = (abs(out_info.x - src_info.z) <= 0.5) && (abs(out_info.y - src_info.w) <= 0.5);
        vec3 up_col;
        if (same) {
            up_col = sample_src(in_uv);
        } else if (down) {
            up_col = apply_downsample_rgss(in_uv, src_info.zw, out_info.xy, rcp);
        } else if (filt >= 2) {
            up_col = apply_easu(in_uv, src_info.zw, rcp);
        } else {
            up_col = sample_src(in_uv);
        }
        out_target = vec4(up_col, 1.0);
        return;
    }

    // pass_mode == 2: final RCAS (in output pixel space) + color post-processing presets.
    vec3 col;
    if (filt == 0) {
        vec2 snap = (floor(in_uv * src_info.zw) + 0.5) * rcp;
        col = sample_src(snap);
    } else if (filt >= 2) {
        col = apply_rcas(in_uv, rcp, fsr_info.w);
    } else if (out_info.x < src_info.z - 0.5 || out_info.y < src_info.w - 0.5) {
        col = apply_downsample_rgss(in_uv, src_info.zw, out_info.xy, rcp);
    } else {
        col = sample_src(in_uv);
    }

    if (preset == 0 || preset == 1) {
        out_target = vec4(col, 1.0);
        return;
    }

    if (preset == 2) { // Persona Vibrance (micro-contrast only when RCAS is off to avoid double-sharpening)
        if (filt < 2) {
            col = apply_rcas(in_uv, rcp, 0.25);
        }
        float maxC = max(col.r, max(col.g, col.b));
        float minC = min(col.r, min(col.g, col.b));
        float sat = maxC - minC;
        float lm = luma(col);
        col = clamp(mix(vec3(lm), col, 1.0 + (1.0 - sat) * 0.26), 0.0, 1.0);
        col = clamp(col * (col * (col * 0.14 + 0.88) - 0.02) * 1.03, 0.0, 1.0);
    } else if (preset == 3) { // CRT Scanlines
        float scan = sin(in_uv.y * 272.0 * 3.14159265 * 2.0);
        float grille = sin(in_uv.x * out_info.x * 1.15);
        float mask = 0.90 + 0.10 * scan;
        float sub = 0.96 + 0.04 * grille;
        vec3 bloom = 0.25 * (sample_src(in_uv + vec2(rcp.x * 1.5, 0.0)) +
                             sample_src(in_uv - vec2(rcp.x * 1.5, 0.0)) +
                             sample_src(in_uv + vec2(0.0, rcp.y * 1.5)) +
                             sample_src(in_uv - vec2(0.0, rcp.y * 1.5)));
        col = clamp((col * 1.06 + max(bloom - 0.55, 0.0) * 0.25) * mask * sub, 0.0, 1.0);
    } else if (preset == 4) { // Crisp Bloom + Sharpen
        vec3 b0 = sample_src(in_uv + vec2( rcp.x * 2.5,  rcp.y * 2.5));
        vec3 b1 = sample_src(in_uv + vec2(-rcp.x * 2.5,  rcp.y * 2.5));
        vec3 b2 = sample_src(in_uv + vec2( rcp.x * 2.5, -rcp.y * 2.5));
        vec3 b3 = sample_src(in_uv + vec2(-rcp.x * 2.5, -rcp.y * 2.5));
        vec3 glow = max((b0 + b1 + b2 + b3) * 0.25 - 0.62, 0.0);
        vec3 base = filt < 2 ? apply_rcas(in_uv, rcp, 0.35) : col;
        col = clamp(base + glow * 0.45, 0.0, 1.0);
    } else if (preset == 5) { // Cel Ink Outline
        float n = luma(sample_src(in_uv + vec2(0.0, -rcp.y)));
        float s = luma(sample_src(in_uv + vec2(0.0,  rcp.y)));
        float e = luma(sample_src(in_uv + vec2( rcp.x, 0.0)));
        float w = luma(sample_src(in_uv + vec2(-rcp.x, 0.0)));
        float edge = clamp((abs(n - s) + abs(e - w)) * 2.2 - 0.16, 0.0, 0.72);
        float lm = luma(col);
        col = clamp(mix(vec3(lm), col, 1.18) * (1.0 - edge * 0.75), 0.0, 1.0);
    } else if (preset == 6) { // PSP Handheld LCD
        float gy = 0.93 + 0.07 * sin(in_uv.y * 272.0 * 6.283185);
        float gx = 0.94 + 0.06 * sin(in_uv.x * 480.0 * 6.283185);
        col = clamp(pow(max(col, vec3(0.0)), vec3(0.95)) * 1.08 * gx * gy, 0.0, 1.0);
    } else if (preset == 7) { // Warm Retro Film
        vec2 d = in_uv - 0.5;
        float vig = clamp(1.0 - dot(d, d) * 0.45, 0.65, 1.0);
        vec3 warm = vec3(col.r * 1.06 + 0.015, col.g * 1.01, col.b * 0.93);
        col = clamp(warm * vig, 0.0, 1.0);
    } else if (preset == 8) { // CAS Adaptive Sharpen
        col = apply_rcas(in_uv, rcp, 0.65);
    }

    out_target = vec4(col, 1.0);
}

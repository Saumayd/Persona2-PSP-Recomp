#version 450

layout(location = 0) in vec2 in_uv;

layout(set = 2, binding = 0) uniform sampler2D tex_curr;
layout(set = 2, binding = 1) uniform sampler2D tex_prev;
layout(set = 2, binding = 2) uniform sampler2D tex_aux;
layout(set = 2, binding = 3) uniform sampler2D tex_mask;
layout(set = 2, binding = 4) uniform sampler2D tex_smaa_area;
layout(set = 3, binding = 0) uniform PostConstants {
    vec4 src_info;   // xy: 1/src_w, 1/src_h, zw: src_w, src_h
    vec4 out_info;   // xy: dst_w, dst_h, z: shader_preset, w: interp_t
    vec4 fsr_info;   // x: filter_mode (0:Near,1:Lin,2:FSR1 Bal,3:FSR1 Ultra,4:FSR1+AA), y: frame_gen_mode / aa_mode, z: pass_mode, w: rcas_sharp
    vec4 aa_info;    // x: internal_scale (1..6), y: aa_active (0/1), z: max_mv_uv, w: aux_w_rcp_scale
    vec4 extra_info; // x: rcas_override (0..1, <0 = preset), y: aa_strength (0.5..1.5), z: ui_mask_protect (0/1), w: fg_debug (0:Off,1:MV,2:Mask)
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

vec4 sample_aux(vec2 uv) {
    return textureLod(tex_aux, uv, 0.0);
}

float sample_ui_mask(vec2 uv) {
    return textureLod(tex_mask, uv, 0.0).r;
}

vec3 mv_debug_color(vec2 mv, float max_mv, float conf) {
    vec2 n = clamp(mv / max(max_mv * 0.5, 1e-5), vec2(-1.0), vec2(1.0));
    float mag = clamp(length(n), 0.0, 1.0);
    float ang = atan(n.y, n.x) / 6.2831853 + 0.5;
    vec3 k = clamp(abs(mod(ang * 6.0 + vec3(0.0, 4.0, 2.0), 6.0) - 3.0) - 1.0, 0.0, 1.0);
    return mix(vec3(0.08, 0.08, 0.12), k, mag) * (0.35 + 0.65 * conf);
}

// Signed square-root encoding gives crisp <0.1px precision near zero while reaching +-64-80px fast pans in RGBA8.
vec2 encode_mv(vec2 mv_uv, float max_mv) {
    vec2 n = clamp(mv_uv / max(max_mv, 1e-5), vec2(-1.0), vec2(1.0));
    return sign(n) * sqrt(abs(n)) * 0.5 + 0.5;
}

vec2 decode_mv(vec2 enc, float max_mv) {
    vec2 s = enc * 2.0 - 1.0;
    return sign(s) * (s * s) * max_mv;
}

float patch_sad_3x3(vec2 uv_c, vec2 uv_p, vec2 step_uv) {
    float sad = 0.0;
    for (int oy = -1; oy <= 1; ++oy) {
        for (int ox = -1; ox <= 1; ++ox) {
            vec2 o = vec2(float(ox), float(oy)) * step_uv;
            vec3 dc = abs(sample_src(uv_c + o) - sample_prev(uv_p + o));
            sad += dot(dc, vec3(0.30, 0.59, 0.11)) + 0.15 * max(dc.r, max(dc.g, dc.b));
        }
    }
    return sad * (1.0 / 9.0);
}

// pass_mode == 4: Coarse bidirectional optical flow (1/16 res, wide multi-ring search up to +-80px at 1080p).
vec4 compute_coarse_flow(vec2 uv, vec2 rcp) {
    float max_mv = max(aa_info.z, 0.045);
    vec2 patch_step = rcp * 1.5;
    vec2 step_c = vec2(1.0 / max(out_info.x, 1.0), 1.0 / max(out_info.y, 1.0));

    float best_sad = patch_sad_3x3(uv, uv, patch_step);
    vec2 best_mv = vec2(0.0);
    // Slight zero-motion prior prevents static HUD, text boxes, and flat skies from drifting.
    float zero_sad = best_sad;
    if (zero_sad < 0.015) {
        return vec4(0.5, 0.5, 1.0, zero_sad);
    }

    const vec2 ring1[8] = vec2[8](
        vec2( 1.0,  0.0), vec2(-1.0,  0.0), vec2( 0.0,  1.0), vec2( 0.0, -1.0),
        vec2( 1.0,  1.0), vec2(-1.0,  1.0), vec2( 1.0, -1.0), vec2(-1.0, -1.0));
    const float radii[3] = float[3](1.0, 2.0, 4.0);
    for (int ri = 0; ri < 3; ++ri) {
        float rad = radii[ri];
        float bias = 0.004 * rad;
        for (int i = 0; i < 8; ++i) {
            vec2 mv = ring1[i] * step_c * rad;
            if (max(abs(mv.x), abs(mv.y)) > max_mv) continue;
            float sad = patch_sad_3x3(uv, uv + mv, patch_step) + bias;
            if (sad < best_sad) {
                best_sad = sad;
                best_mv = mv;
            }
        }
    }
    // One local refinement ring around the best coarse hit.
    vec2 base_mv = best_mv;
    for (int i = 0; i < 8; ++i) {
        vec2 mv = base_mv + ring1[i] * step_c * 0.5;
        if (max(abs(mv.x), abs(mv.y)) > max_mv) continue;
        float sad = patch_sad_3x3(uv, uv + mv, patch_step) + 0.002;
        if (sad < best_sad) {
            best_sad = sad;
            best_mv = mv;
        }
    }

    float conf = clamp(1.0 - best_sad * 2.2, 0.0, 1.0);
    return vec4(encode_mv(best_mv, max_mv), conf, clamp(zero_sad, 0.0, 1.0));
}

// pass_mode == 5: Fine optical flow refinement from coarse predictors + spatial candidates (1/8 res).
vec4 compute_fine_flow(vec2 uv, vec2 rcp) {
    float max_mv = max(aa_info.z, 0.045);
    vec2 step_f = vec2(1.0 / max(out_info.x, 1.0), 1.0 / max(out_info.y, 1.0));
    vec2 patch_step = rcp * 1.25;

    float zero_sad = patch_sad_3x3(uv, uv, patch_step);
    if (zero_sad < 0.013) {
        return vec4(0.5, 0.5, 1.0, zero_sad);
    }

    float best_sad = zero_sad;
    vec2 best_mv = vec2(0.0);

    // Evaluate coarse predictor and 4 cardinal coarse neighbors (propagates fast moving objects cleanly).
    const vec2 cand_offs[5] = vec2[5](
        vec2(0.0, 0.0), vec2(2.0, 0.0), vec2(-2.0, 0.0), vec2(0.0, 2.0), vec2(0.0, -2.0));
    for (int ci = 0; ci < 5; ++ci) {
        vec4 c_raw = sample_aux(uv + cand_offs[ci] * step_f);
        vec2 cmv = decode_mv(c_raw.xy, max_mv);
        float penalty = (ci == 0) ? 0.001 : 0.006;
        float sad = patch_sad_3x3(uv, uv + cmv, patch_step) + penalty;
        if (sad < best_sad) {
            best_sad = sad;
            best_mv = cmv;
        }
    }

    // Fine 2-scale refinement down to quarter-flow-texel (sub-pixel precision on slow pans).
    const vec2 dirs[8] = vec2[8](
        vec2( 1.0,  0.0), vec2(-1.0,  0.0), vec2( 0.0,  1.0), vec2( 0.0, -1.0),
        vec2( 1.0,  1.0), vec2(-1.0,  1.0), vec2( 1.0, -1.0), vec2(-1.0, -1.0));
    for (int rp = 0; rp < 2; ++rp) {
        float sc = (rp == 0) ? 0.75 : 0.25;
        vec2 base_mv = best_mv;
        for (int i = 0; i < 8; ++i) {
            vec2 mv = base_mv + dirs[i] * step_f * sc;
            if (max(abs(mv.x), abs(mv.y)) > max_mv) continue;
            float sad = patch_sad_3x3(uv, uv + mv, patch_step) + 0.001;
            if (sad < best_sad) {
                best_sad = sad;
                best_mv = mv;
            }
        }
    }

    // Bidirectional consistency confidence: high when warped prev matches curr and improvement beats zero-motion.
    float gain = clamp((zero_sad - best_sad) * 8.0, 0.0, 1.0);
    float photo = clamp(1.0 - best_sad * 2.5, 0.0, 1.0);
    float conf = clamp(mix(photo * 0.5, photo, gain), 0.0, 1.0);
    return vec4(encode_mv(best_mv, max_mv), conf, clamp(best_sad, 0.0, 1.0));
}

// pass_mode == 6: Edge-aware 3x3 bilateral spatial smoothing of fine motion field (suppresses shimmer/tearing).
vec4 smooth_flow(vec2 uv) {
    float max_mv = max(aa_info.z, 0.045);
    vec2 step_s = vec2(1.0 / max(out_info.x, 1.0), 1.0 / max(out_info.y, 1.0));
    vec4 center_raw = sample_aux(uv);
    vec2 c_mv = decode_mv(center_raw.xy, max_mv);
    float c_luma = luma(sample_src(uv));

    vec2 acc = c_mv * (1.2 + center_raw.z);
    float wsum = 1.2 + center_raw.z;
    float conf_acc = center_raw.z;
    float conf_w = 1.0;

    for (int oy = -1; oy <= 1; ++oy) {
        for (int ox = -1; ox <= 1; ++ox) {
            if (ox == 0 && oy == 0) continue;
            vec2 nuv = uv + vec2(float(ox), float(oy)) * step_s;
            vec4 nr = sample_aux(nuv);
            vec2 nmv = decode_mv(nr.xy, max_mv);
            float nl = luma(sample_src(nuv));
            float wl = exp(-abs(nl - c_luma) * 14.0);
            float wv = exp(-length(nmv - c_mv) * 40.0);
            float w = wl * (0.35 + 0.65 * wv) * (0.2 + nr.z);
            acc += nmv * w;
            wsum += w;
            conf_acc += nr.z * wl;
            conf_w += wl;
        }
    }
    vec2 smooth_mv = acc / max(wsum, 1e-4);
    float smooth_conf = conf_acc / max(conf_w, 1e-4);
    return vec4(encode_mv(smooth_mv, max_mv), clamp(smooth_conf, 0.0, 1.0), center_raw.w);
}

// Sparse 4x3 global frame difference detects camera cuts, battle flashes, and menu transitions cheaply.
bool is_scene_cut() {
    float diff_sum = 0.0;
    for (int gy = 0; gy < 3; ++gy) {
        for (int gx = 0; gx < 4; ++gx) {
            vec2 guv = vec2((float(gx) + 0.5) / 4.0, (float(gy) + 0.5) / 3.0);
            diff_sum += abs(luma(sample_src(guv)) - luma(sample_prev(guv)));
        }
    }
    return (diff_sum * (1.0 / 12.0)) > 0.24;
}

// pass_mode == 3: FSR 3.1-style disocclusion-aware bidirectional synthesis + UI mask protection + scene-cut gating.
vec3 read_frame(vec2 uv, vec2 rcp) {
    vec3 curr_raw = sample_src(uv);
    float ui_m = (extra_info.z > 0.5) ? sample_ui_mask(uv) : 0.0;
    float dbg = extra_info.w;
    if (dbg > 1.5) {
        return mix(curr_raw * 0.55, vec3(1.0, 0.25, 0.85), clamp(sample_ui_mask(uv), 0.0, 1.0));
    }
    if (dbg > 0.5 && dbg < 1.5) {
        float max_mv = max(aa_info.z, 0.045);
        vec4 flow = sample_aux(uv);
        vec2 mv = decode_mv(flow.xy, max_mv);
        return mix(curr_raw * 0.35, mv_debug_color(mv, max_mv, flow.z), 0.72);
    }
    if (out_info.w >= 0.999) {
        return curr_raw;
    }
    float t = clamp(out_info.w, 0.0, 1.0);
    vec3 prev_raw = sample_prev(uv);
    int mode = int(round(fsr_info.y));
    if (mode != 1) {
        if (ui_m > 0.5) return curr_raw;
        return mix(prev_raw, curr_raw, t);
    }

    float max_mv = max(aa_info.z, 0.045);
    vec4 flow = sample_aux(uv);
    vec2 mv = decode_mv(flow.xy, max_mv);
    float conf = flow.z;

    // Gate the 4x3 scene-cut check on high residual error / low confidence so smooth motion skips 24 taps/px.
    if ((flow.w > 0.10 || conf < 0.70) && is_scene_cut()) {
        return (t < 0.5) ? prev_raw : curr_raw;
    }

    // Keep 2D UI/HUD/dialogue pixels crisp and rock-steady (never warp across scrolling backgrounds).
    if (ui_m > 0.5) {
        return curr_raw;
    }

    // Static HUD / dialogue / UI protection: untouched crisp pixels never shimmer or warp.
    float static_diff = dot(abs(curr_raw - prev_raw), vec3(0.30, 0.59, 0.11));
    if (static_diff < 0.015 && max(abs(mv.x), abs(mv.y)) < (rcp.x * 1.5)) {
        return curr_raw;
    }

    // Bidirectional warp using motion vector pointing curr(uv) -> prev(uv + mv).
    vec2 uv_p = clamp(uv + mv * t, vec2(0.0), vec2(1.0));
    vec2 uv_c = clamp(uv - mv * (1.0 - t), vec2(0.0), vec2(1.0));
    vec3 p_w = sample_prev(uv_p);
    vec3 c_w = sample_src(uv_c);

    vec3 warped = mix(p_w, c_w, t);
    float warp_err = dot(abs(p_w - c_w), vec3(0.30, 0.59, 0.11));

    // Disocclusion / low-confidence rejection: fall back cleanly toward the temporally closer real frame.
    float disocc = smoothstep(0.07, 0.24, warp_err);
    float trust = conf * (1.0 - disocc);
    vec3 closer = (t < 0.5) ? prev_raw : curr_raw;
    vec3 out_col = mix(closer, warped, clamp(trust, 0.0, 1.0));

    // Soft neighborhood anti-ghosting clamp against real frames.
    vec3 n_min = min(min(p_w, c_w), min(prev_raw, curr_raw));
    vec3 n_max = max(max(p_w, c_w), max(prev_raw, curr_raw));
    return clamp(out_col, n_min, n_max);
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
    vec3 res = mix(cM, nbr, blend);
    // Diagonal high-frequency refinement smooths 45-degree 3D contours and hair/jacket outlines.
    vec3 cNW = sample_src(uv + vec2(-rcp.x, -rcp.y));
    vec3 cNE = sample_src(uv + vec2( rcp.x, -rcp.y));
    vec3 cSW = sample_src(uv + vec2(-rcp.x,  rcp.y));
    vec3 cSE = sample_src(uv + vec2( rcp.x,  rcp.y));
    float d1 = abs(luma(cNW) - luma(cSE));
    float d2 = abs(luma(cNE) - luma(cSW));
    if (!symHSpike && !symVSpike && max(d1, d2) > 0.14) {
        vec3 dAvg = (d1 < d2) ? 0.5 * (cNW + cSE) : 0.5 * (cNE + cSW);
        float dAmt = clamp(abs(d1 - d2) * 1.15, 0.0, 0.22);
        res = mix(res, dAvg, dAmt);
    }
    return res;
}

float morph_diff(vec3 a, vec3 b, bool smaa) {
    return smaa ? color_delta_max(a, b) : abs(luma(a) - luma(b));
}

bool morph_has_edge_fast(vec2 uvA, vec2 uvB, bool smaa, float thr) {
    return morph_diff(sample_src(uvA), sample_src(uvB), smaa) >= thr;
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

// Samples the analytic Jimenez-style SMAA Area LUT (160x80 = 10x5 grid of 16x16 tiles).
float smaa_lut_area(int row, int dl, int dr, int span) {
    float col = clamp(float(span - 1) * 0.5, 0.0, 9.0);
    float tile_x = (floor(col) * 16.0 + clamp(float(dl), 0.0, 15.0) + 0.5) / 160.0;
    float tile_y = (float(row) * 16.0 + clamp(float(dr), 0.0, 15.0) + 0.5) / 80.0;
    return textureLod(tex_smaa_area, vec2(tile_x, tile_y), 0.0).r * 0.5;
}

float morph_edge_weight(vec2 uv, vec2 normal, vec2 tangent, bool smaa) {
    float thr = smaa ? 0.045 : 0.055;
    int maxSteps = smaa ? 8 : 6;
    if (!morph_has_edge(uv, uv + normal, smaa, thr)) return 0.0;

    int dl = 0;
    bool lIn = false, lOut = false;
    for (int il = 1; il <= 8; ++il) {
        if (il > maxSteps) break;
        vec2 prev = uv - tangent * float(il - 1);
        vec2 p = uv - tangent * float(il);
        bool cIn = morph_has_edge_fast(prev, p, smaa, thr);
        bool cOut = morph_has_edge_fast(prev + normal, p + normal, smaa, thr);
        bool keep = morph_has_edge_fast(p, p + normal, smaa, thr);
        if (!keep || cIn || cOut) { lIn = cIn; lOut = cOut; break; }
        dl = il;
    }
    int dr = 0;
    bool rIn = false, rOut = false;
    for (int ir = 1; ir <= 8; ++ir) {
        if (ir > maxSteps) break;
        vec2 prev = uv + tangent * float(ir - 1);
        vec2 p = uv + tangent * float(ir);
        bool cIn = morph_has_edge_fast(prev, p, smaa, thr);
        bool cOut = morph_has_edge_fast(prev + normal, p + normal, smaa, thr);
        bool keep = morph_has_edge_fast(p, p + normal, smaa, thr);
        if (!keep || cIn || cOut) { rIn = cIn; rOut = cOut; break; }
        dr = ir;
    }
    int span = dl + dr + 1;
    bool lOnlyIn = lIn && !lOut;
    bool lOnlyOut = !lIn && lOut;
    bool rOnlyIn = rIn && !rOut;
    bool rOnlyOut = !rIn && rOut;
    float area = 0.0;
    if (smaa) {
        if (lOnlyIn && rOnlyOut) {
            area = smaa_lut_area(0, dl, dr, span);
        } else if (rOnlyIn && lOnlyOut) {
            area = smaa_lut_area(1, dl, dr, span);
        } else if (span >= 3 && lOnlyIn && rOnlyIn) {
            area = smaa_lut_area(2, dl, dr, span);
        }
    } else {
        if (lOnlyIn && rOnlyOut) {
            area = morph_trap_area(dl, span);
        } else if (rOnlyIn && lOnlyOut) {
            area = morph_trap_area(dr, span);
        } else if (span >= 3 && lOnlyIn && rOnlyIn) {
            area = morph_trap_area(min(dl, dr), span) * 0.25;
        }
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
    float thr = smaa ? 0.045 : 0.055;
    float wn = (morph_diff(cM, cN, smaa) >= thr) ? morph_edge_weight(uv, vec2(0.0, -rcp.y), vec2(rcp.x, 0.0), smaa) : 0.0;
    float ws = (morph_diff(cM, cS, smaa) >= thr) ? morph_edge_weight(uv, vec2(0.0,  rcp.y), vec2(rcp.x, 0.0), smaa) : 0.0;
    float ww = (morph_diff(cM, cW, smaa) >= thr) ? morph_edge_weight(uv, vec2(-rcp.x, 0.0), vec2(0.0, rcp.y), smaa) : 0.0;
    float we = (morph_diff(cM, cE, smaa) >= thr) ? morph_edge_weight(uv, vec2( rcp.x, 0.0), vec2(0.0, rcp.y), smaa) : 0.0;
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
    vec2 stepInner = rcp * 0.45;
    vec2 stepOuter = rcp * 0.85;
    vec3 avg = (sample_src(uv + t * stepInner) +
                sample_src(uv - t * stepInner) +
                sample_src(uv + t * stepOuter) +
                sample_src(uv - t * stepOuter) +
                sample_src(uv + (n * 0.4 + t * 0.5) * stepOuter) +
                sample_src(uv + (n * 0.4 - t * 0.5) * stepOuter)) * (1.0 / 6.0);
    return mix(cM, avg, 0.78 * strength);
}

// Conservative Morphological AA (CMAA 2.0): L/Z-shape corner smoothing preserving thin UI/text stems.
vec3 apply_cmaa2(vec2 uv, vec2 rcp) {
    vec3 cM = sample_src(uv);
    vec3 cN = sample_src(uv + vec2(0.0, -rcp.y));
    vec3 cS = sample_src(uv + vec2(0.0,  rcp.y));
    vec3 cW = sample_src(uv + vec2(-rcp.x, 0.0));
    vec3 cE = sample_src(uv + vec2( rcp.x, 0.0));
    float dN = color_delta_max(cM, cN);
    float dS = color_delta_max(cM, cS);
    float dW = color_delta_max(cM, cW);
    float dE = color_delta_max(cM, cE);
    const float thr = 0.05;
    bool eN = dN > thr, eS = dS > thr, eW = dW > thr, eE = dE > thr;
    int cnt = int(eN) + int(eS) + int(eW) + int(eE);
    if (cnt == 0 || cnt == 4) return cM;

    // Symmetric L-corner and Z-shape blending with local contrast gating.
    float wN = 0.0, wS = 0.0, wW = 0.0, wE = 0.0;
    bool hPair = (eN != eS);
    bool vPair = (eW != eE);
    if (hPair && vPair) {
        // True L-corner (staircase step): blend strongly into the orthogonal edge neighbors.
        vec3 cN2 = sample_src(uv + vec2(0.0, -2.0 * rcp.y));
        vec3 cS2 = sample_src(uv + vec2(0.0,  2.0 * rcp.y));
        vec3 cW2 = sample_src(uv + vec2(-2.0 * rcp.x, 0.0));
        vec3 cE2 = sample_src(uv + vec2( 2.0 * rcp.x, 0.0));
        bool longN = color_delta_max(cM, cN2) > thr;
        bool longS = color_delta_max(cM, cS2) > thr;
        bool longW = color_delta_max(cM, cW2) > thr;
        bool longE = color_delta_max(cM, cE2) > thr;
        if (eN && (longW || longE)) wN = max(wN, 0.30);
        if (eS && (longW || longE)) wS = max(wS, 0.30);
        if (eW && (longN || longS)) wW = max(wW, 0.30);
        if (eE && (longN || longS)) wE = max(wE, 0.30);
        if (wN + wS + wW + wE <= 1e-4) {
            if (eN) wN = 0.22;
            if (eS) wS = 0.22;
            if (eW) wW = 0.22;
            if (eE) wE = 0.22;
        }
    } else if (cnt == 1) {
        // Single-side edge (potential Z-run midpoint): check diagonal continuation.
        vec3 cNW = sample_src(uv + vec2(-rcp.x, -rcp.y));
        vec3 cNE = sample_src(uv + vec2( rcp.x, -rcp.y));
        vec3 cSW = sample_src(uv + vec2(-rcp.x,  rcp.y));
        vec3 cSE = sample_src(uv + vec2( rcp.x,  rcp.y));
        if (eN && (color_delta_max(cW, cNW) < thr || color_delta_max(cE, cNE) < thr)) wN = 0.16;
        if (eS && (color_delta_max(cW, cSW) < thr || color_delta_max(cE, cSE) < thr)) wS = 0.16;
        if (eW && (color_delta_max(cN, cNW) < thr || color_delta_max(cS, cSW) < thr)) wW = 0.16;
        if (eE && (color_delta_max(cN, cNE) < thr || color_delta_max(cS, cSE) < thr)) wE = 0.16;
    }
    float wSum = wN + wS + wW + wE;
    if (wSum <= 1e-4) return cM;
    float sc = (wSum > 0.50) ? (0.50 / wSum) : 1.0;
    return cM * (1.0 - wSum * sc) + cN * (wN * sc) + cS * (wS * sc) + cW * (wW * sc) + cE * (wE * sc);
}

// pass_mode == 7: Second refinement pass for SMAA 2x Ultra (smooths residual staircase steps along tangent).
vec3 apply_smaa_refine(vec2 uv, vec2 rcp) {
    vec3 cM = sample_src(uv);
    float lNW = luma(sample_src(uv + vec2(-rcp.x, -rcp.y)));
    float lN  = luma(sample_src(uv + vec2(0.0,    -rcp.y)));
    float lNE = luma(sample_src(uv + vec2( rcp.x, -rcp.y)));
    float lW  = luma(sample_src(uv + vec2(-rcp.x,  0.0)));
    float lM  = luma(cM);
    float lE  = luma(sample_src(uv + vec2( rcp.x,  0.0)));
    float lSW = luma(sample_src(uv + vec2(-rcp.x,  rcp.y)));
    float lS  = luma(sample_src(uv + vec2(0.0,     rcp.y)));
    float lSE = luma(sample_src(uv + vec2( rcp.x,  rcp.y)));
    float gx = (lNE + 2.0 * lE + lSE) - (lNW + 2.0 * lW + lSW);
    float gy = (lSW + 2.0 * lS + lSE) - (lNW + 2.0 * lN + lNE);
    float gLen = sqrt(gx * gx + gy * gy);
    if (gLen < 0.16) return cM;
    vec2 n = vec2(gx, gy) / gLen;
    float diag = abs(n.x) * abs(n.y);
    // Leave clean axis-aligned H/V text stems untouched; polish only diagonal staircases.
    if (diag < 0.08) return cM;
    vec2 t = vec2(-n.y, n.x);
    vec3 p1 = sample_src(uv + t * rcp * 0.75);
    vec3 p2 = sample_src(uv - t * rcp * 0.75);
    vec3 p3 = sample_src(uv + t * rcp * 1.45);
    vec3 p4 = sample_src(uv - t * rcp * 1.45);
    vec3 smooth_t = (p1 + p2) * 0.35 + (p3 + p4) * 0.15;
    float amt = clamp((gLen - 0.16) * 1.2, 0.0, 1.0) * clamp(diag * 3.0, 0.0, 1.0) * 0.62;
    float mnL = min(lM, min(min(lN, lS), min(lW, lE)));
    float mxL = max(lM, max(max(lN, lS), max(lW, lE)));
    vec3 mixed = mix(cM, smooth_t, amt);
    return clamp(mixed, vec3(min(cM.r, mnL), min(cM.g, mnL), min(cM.b, mnL)),
                 vec3(max(cM.r, mxL), max(cM.g, mxL), max(cM.b, mxL)));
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
    float peak = mix(0.015, 0.1875, clamp(sharp, 0.0, 1.0));
    float lobe = -min(max(safeLobe, 0.0), peak);
    float rcpL = 1.0 / (1.0 + 4.0 * lobe);
    return clamp((e + lobe * (n + s + w + ea)) * rcpL, 0.0, 1.0);
}

void main() {
    int preset = int(round(out_info.z));
    int filt = int(round(fsr_info.x));
    int pass_mode = int(round(fsr_info.z));
    vec2 rcp = src_info.xy;

    if (pass_mode == 4) {
        out_target = compute_coarse_flow(in_uv, rcp);
        return;
    }
    if (pass_mode == 5) {
        out_target = compute_fine_flow(in_uv, rcp);
        return;
    }
    if (pass_mode == 6) {
        out_target = smooth_flow(in_uv);
        return;
    }
    if (pass_mode == 3) {
        out_target = vec4(read_frame(in_uv, rcp), 1.0);
        return;
    }

    if (pass_mode == 7) {
        vec3 base_c = sample_src(in_uv);
        if (extra_info.z > 0.5 && sample_ui_mask(in_uv) > 0.5) {
            out_target = vec4(base_c, 1.0);
            return;
        }
        float ref_stride = clamp(aa_info.x * 0.45, 1.0, 1.8);
        float str = clamp(extra_info.y > 0.01 ? extra_info.y : 1.0, 0.5, 1.5);
        vec3 refined = apply_smaa_refine(in_uv, rcp * ref_stride);
        out_target = vec4(clamp(mix(base_c, refined, str), 0.0, 1.0), 1.0);
        return;
    }

    if (pass_mode == 0) {
        int aa_mode = int(round(fsr_info.y));
        vec3 base_c = sample_src(in_uv);
        if (aa_mode <= 0 || (extra_info.z > 0.5 && sample_ui_mask(in_uv) > 0.5)) {
            out_target = vec4(base_c, 1.0);
            return;
        }
        // Scale AA sampling stride at 3x..6x internal resolution so blocky PSP staircases smooth properly.
        float aa_stride = clamp(aa_info.x * 0.5, 1.0, 2.0);
        vec2 aa_rcp = rcp * aa_stride;
        float str = clamp(extra_info.y > 0.01 ? extra_info.y : 1.0, 0.5, 1.5);
        vec3 aa_c;
        if (aa_mode == 2) {
            aa_c = apply_dlaa(in_uv, aa_rcp);
        } else if (aa_mode == 3) {
            aa_c = apply_morph_aa(in_uv, aa_rcp, false);
        } else if (aa_mode == 4 || aa_mode == 7) {
            aa_c = apply_morph_aa(in_uv, aa_rcp, true);
        } else if (aa_mode == 5) {
            aa_c = apply_nfaa(in_uv, aa_rcp);
        } else if (aa_mode == 6) {
            aa_c = apply_cmaa2(in_uv, aa_rcp);
        } else {
            float fxaa_stride = clamp(aa_info.x * 0.375, 1.0, 1.5);
            float rel_thresh = (filt == 4) ? 0.0625 : 0.095;
            float sub_amt = (filt == 4) ? 0.58 : (preset == 1 && filt < 2 ? 0.58 : 0.42);
            aa_c = apply_fxaa_quality(in_uv, rcp * fxaa_stride, rel_thresh, sub_amt);
        }
        out_target = vec4(clamp(mix(base_c, aa_c, str), 0.0, 1.0), 1.0);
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

    // pass_mode == 2: final RCAS (slider + UI mask protection + gentler when AA is active) + color presets.
    vec3 col;
    float base_sharp = (extra_info.x >= 0.0) ? clamp(extra_info.x, 0.0, 1.0) : fsr_info.w;
    float ui_m = (extra_info.z > 0.5) ? sample_ui_mask(in_uv) : 0.0;
    float rcas_sharp = (aa_info.y > 0.5) ? (base_sharp * 0.25) : base_sharp;
    if (filt == 0) {
        vec2 snap = (floor(in_uv * src_info.zw) + 0.5) * rcp;
        col = sample_src(snap);
    } else if (filt >= 2 && ui_m <= 0.5 && extra_info.w < 0.5) {
        col = apply_rcas(in_uv, rcp, rcas_sharp);
    } else if (out_info.x < src_info.z - 0.5 || out_info.y < src_info.w - 0.5) {
        col = apply_downsample_rgss(in_uv, src_info.zw, out_info.xy, rcp);
    } else {
        col = sample_src(in_uv);
    }

    if (preset == 0 || preset == 1 || extra_info.w > 0.5) {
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

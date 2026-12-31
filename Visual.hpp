#pragma once
#include "Media.hpp"
// Independent procedural 3D-shaded audio-reactive visualizers & ambient layers.

void halo(C &c, float x, float y, float r, U color, int strength) {
    if (r < 1 || strength <= 0) return;
    GraphicsPath path;
    path.AddEllipse(x - r, y - r, 2 * r, 2 * r);
    PathGradientBrush br(&path);
    Color outside[]{Color(op(color, 0))};
    int n = 1;
    br.SetCenterPoint(PointF(x, y));
    br.SetCenterColor(Color(c.ca(op(color, clamp(strength, 0, 255)))));
    br.SetSurroundColors(outside, &n);
    c.g.FillEllipse(&br, x - r, y - r, 2 * r, 2 * r);
}

void pathLine(C &c, PointF *pts, int n, U col, float weight) {
    Pen pen(Color(c.ca(col)), weight);
    pen.SetLineJoin(LineJoinRound);
    c.g.DrawLines(&pen, pts, n);
}

void flakeArm(C &c, float x, float y, float dx, float dy, U col, float lw) {
    c.line(x, y, x + dx, y + dy, col, lw);
    // Primary chevrons + secondary crystal spurs
    const float pos[3] = {0.36f, 0.62f, 0.82f};
    const float len[3] = {0.36f, 0.28f, 0.16f};
    for (int k = 0; k < 3; k++) {
        float bx = x + dx * pos[k], by = y + dy * pos[k];
        float px = -dy, py = dx;
        for (float s : {-1.f, 1.f}) {
            float sx = (dx * 0.65f + px * s * 0.76f) * len[k];
            float sy = (dy * 0.65f + py * s * 0.76f) * len[k];
            c.line(bx, by, bx + sx, by + sy, col, lw * (0.82f - k * 0.12f));
            if (k < 2) {
                float mx = bx + sx * 0.55f, my = by + sy * 0.55f;
                c.line(mx, my, mx + (dx * 0.35f + px * s * 0.12f) * len[k],
                       my + (dy * 0.35f + py * s * 0.12f) * len[k], op(col, 165), lw * 0.52f);
            }
        }
    }
}

void flake(C &c, float x, float y, float r, float a, U col, float lw) {
    for (int i = 0; i < 6; i++) {
        float u = a + i * TAU / 6.f;
        flakeArm(c, x, y, cosf(u) * r, sinf(u) * r, col, lw);
    }
}

void visual(C &c, int mode, float X, float Y, float w, float h, float t, bool demo = false, bool overlay = false) {
    auto st = c.g.Save();
    c.g.SetClip(RectF(X, Y, w, h), CombineModeIntersect);
    c.g.TranslateTransform(X + w * .5f, Y + h * .5f);
    float s = min(w, h), r = s * .33f, z = max(.65f, s / 340.f), strength = p.intensity * .01f;
    float e = demo ? .36f + .22f * sinf(t * 2.8f) : sound.energy;
    auto freq = [&](int i) {
        i = abs(i) % 48;
        return demo ? .34f + .24f * sinf(t * 2.8f + i * .3f) + .12f * sinf(i * 1.9f - t) : sound.band[i];
    };
    int count = p.detail * 2 + 46;
    U hot = mix(ac, fg, .16f), pale = mix(ac, fg, .76f);
    t *= .28f + p.speed * .016f;

    switch (mode) {
    case 0: {
        // Scene 0: 3D perspective undulating dot-matrix torus with glowing crimson core & latitude bands.
        const int NU = clamp(48 + p.detail / 3, 52, 68);
        const int NV = 24;
        struct Dot3D {
            float sx, sy, depth, rad;
            U col;
            bool isCore;
        };
        Dot3D dots[68 * 24 + 1];
        int nd = 0;

        // Graceful face-on orbital sway so the 3D torus always frames the crimson core like frame_12.png
        float pitch = 0.42f + 0.18f * sinf(t * 0.42f);
        float yaw = 0.28f * cosf(t * 0.34f);
        float roll = 0.14f * sinf(t * 0.25f);
        float cp = cosf(pitch), sp = sinf(pitch);
        float cy = cosf(yaw), sy = sinf(yaw);
        float cr = cosf(roll), sr = sinf(roll);
        float camDist = 3.65f;
        float projScale = s * 0.335f;
        float R = 1.04f;
        float rTube = 0.45f * (0.88f + 0.24f * strength);

        // Insert glowing crimson core at origin (0,0,0) so front torus lip naturally occludes it.
        dots[nd++] = {0.f, 0.f, 0.f, r * (0.20f + 0.09f * e), ac, true};

        for (int iu = 0; iu < NU; ++iu) {
            float u = TAU * iu / float(NU);
            float fBand = freq(iu * 48 / NU);
            float deform = 0.16f * sinf(3.f * u + t * 0.9f) + 0.09f * cosf(2.f * u - t * 1.15f) +
                           0.05f * sinf(5.f * u + t * 0.5f) + fBand * (0.20f + 0.12f * strength);
            float curR = R * (1.f + deform);
            float curTube = rTube * (0.90f + 0.22f * cosf(2.f * u + t) + e * 0.16f);
            float cu = cosf(u), su = sinf(u);
            for (int iv = 0; iv < NV; ++iv) {
                float v = TAU * iv / float(NV) + t * 0.18f;
                float cv = cosf(v), sv = sinf(v);
                float ring = curR + curTube * cv;
                float x0 = ring * cu;
                float y0 = ring * su;
                float z0 = curTube * sv + 0.14f * sinf(3.f * u - t * 0.7f);

                // Rotate yaw -> pitch -> roll
                float x1 = x0 * cy + z0 * sy;
                float z1 = -x0 * sy + z0 * cy;
                float y2 = y0 * cp - z1 * sp;
                float z2 = y0 * sp + z1 * cp;
                float x3 = x1 * cr - y2 * sr;
                float y3 = x1 * sr + y2 * cr;

                float persp = camDist / max(0.8f, camDist - z2);
                float sx = x3 * persp * projScale;
                float sy2 = y3 * persp * projScale * 0.90f;
                float depthN = clamp((z2 + 1.55f) / 3.1f, 0.f, 1.f);
                // Normal facing lighting estimate
                float nx = cu * cv, ny = su * cv, nz = sv;
                float nz1 = -nx * sy + nz * cy;
                float nz2 = ny * sp + nz1 * cp;
                float lit = clamp(0.28f + 0.72f * (0.5f + 0.5f * nz2), 0.16f, 1.f);

                bool redBand = (iv == 4 || iv == 16);
                bool redEdge = (iv == 5 || iv == 15);
                U baseCol = redBand ? ac : redEdge ? mix(ac, fg, 0.42f) : fg;
                int alpha = int(clamp((0.22f + 0.78f * depthN) * lit * 255.f, 42.f, 255.f));
                float dotR = max(0.85f, s * 0.0052f * (0.55f + 1.45f * depthN * persp) * (redBand ? 1.15f : 1.f));
                dots[nd++] = {sx, sy2, z2, dotR, op(baseCol, alpha), false};
            }
        }

        std::sort(dots, dots + nd, [](const Dot3D &a, const Dot3D &b) { return a.depth < b.depth; });
        SolidBrush dotBrush{Color(0)};
        for (int i = 0; i < nd; ++i) {
            const auto &d = dots[i];
            if (d.isCore) {
                halo(c, 0, 0, r * (0.92f + 0.25f * e), ac, int(115 + 95 * e));
                halo(c, 0, 0, r * 0.34f, mix(ac, 0xffff7050, 0.35f), 210);
                c.circle(0, 0, max(4.5f, r * (0.11f + 0.045f * e)), mix(ac, 0xffff9678, 0.45f),
                         op(fg, 130), 1.2f * z);
            } else {
                dotBrush.SetColor(Color(c.ca(d.col)));
                c.g.FillEllipse(&dotBrush, d.sx - d.rad, d.sy - d.rad * 0.86f, d.rad * 2.f, d.rad * 1.72f);
            }
        }
        break;
    }
    case 1: {
        // Scene 1: 3D perspective star-burst warp with warm nebula bloom & cross anamorphic flare.
        float limit = hypotf(w, h) * 0.58f;
        halo(c, -w * 0.14f, -h * 0.12f, s * 0.62f, mix(ac, 0xffd97c4a, 0.55f), int(55 + 35 * strength));
        halo(c, w * 0.16f, h * 0.14f, s * 0.54f, ac, int(50 + 40 * e));
        halo(c, 0, 0, r * (0.85f + 0.35f * e), mix(ac, 0xffffd2b0, 0.45f), int(125 + 95 * e));

        int nStars = min(260, count + 100);
        for (int i = 0; i < nStars; i++) {
            float a = seed(i + 77) * TAU;
            float radial = 0.16f + 0.84f * sqrtf(seed(i + 31));
            float zPos = fract(seed(i + 9) - t * (0.16f + 0.28f * seed(i + 2)));
            float zz = max(0.05f, zPos);
            float zPrev = min(1.0f, zz + 0.055f + 0.08f * (1.f - zz) * (0.6f + strength + e * 0.5f));
            float dx = cosf(a) * radial, dy = sinf(a) * radial;
            float r1 = (0.14f / zz) * limit;
            float r0 = (0.14f / zPrev) * limit;
            if (r0 > limit * 1.25f) continue;
            float prox = clamp(1.f - zz, 0.f, 1.f);
            U col = (i % 5 == 0) ? mix(ac, fg, 0.65f) : fg;
            c.line(dx * r0, dy * r0, dx * r1, dy * r1, op(col, int(30 + 225 * prox * prox)),
                   z * (0.45f + 2.2f * prox * prox));
        }

        // Sharp cross anamorphic lens flare (horizontal + vertical tapered beams)
        float beamW = w * (0.48f + 0.12f * e), beamH = h * (0.46f + 0.12f * e);
        for (int pass = 0; pass < 2; ++pass) {
            float thick = pass == 0 ? 6.f * z : 1.7f * z;
            U col = pass == 0 ? op(0xffffe6d8, 46) : op(0xffffffff, 225);
            c.line(-beamW, 0, beamW, 0, col, thick);
            c.line(0, -beamH, 0, beamH, col, thick);
        }
        halo(c, 0, 0, 26.f * z * (1.f + e * 0.5f), 0xffffffff, 240);
        c.circle(0, 0, 5.f * z * (1.f + e * 0.35f), 0xffffffff);
        break;
    }
    case 2: {
        // Scene 2: 3D lit banded Saturn planet with dramatic shadow terminator & multi-layer rings.
        for (int i = 0; i < count; i++)
            c.circle((seed(i + 481) - .5f) * w, (seed(i + 369) - .5f) * h, z * .65f,
                     op(fg, int(55 + 115 * (0.5f + 0.5f * sinf(t + i)))));

        c.g.RotateTransform(-16.f + sinf(t * .25f) * 3.f);
        float b = r * (0.92f + e * 0.10f);
        // Keep the outside ring, including its stroke, inside narrow scene bounds.
        b = min(b, w * .475f / 2.06f);
        halo(c, -b * 0.25f, -b * 0.22f, b * 1.55f, mix(ac, 0xffd9a078, 0.55f), 78);

        auto drawRings = [&](bool front) {
            Pen pen(Color(0), max(1.f, b * 0.028f));
            for (int i = 0; i < 28; i++) {
                if (i == 16 || i == 17) continue; // Cassini division
                float k = i / 27.f;
                float q = b * (1.30f + k * 0.72f + freq(i) * 0.04f);
                float density = 0.55f + 0.45f * sinf(k * 19.f) * sinf(k * 19.f);
                U ringCol = mix(0xffeadbc4, mix(0xffb58d72, ac, 0.22f), k);
                int a = int((front ? 145.f : 95.f) * density);
                pen.SetColor(Color(c.ca(op(ringCol, a))));
                c.g.DrawArc(&pen, -q, -q * 0.24f, 2 * q, q * 0.48f, front ? 0.f : 180.f, 180.f);
            }
        };

        drawRings(false);

        // Lit 3D banded sphere clipped cleanly
        auto clip = c.g.Save();
        GraphicsPath sp;
        sp.AddEllipse(-b, -b, 2 * b, 2 * b);
        c.g.SetClip(&sp, CombineModeIntersect);

        LinearGradientBrush base(PointF(-b, -b * 0.8f), PointF(b, b * 0.8f), Color(0xfff5e8d2), Color(0xff2a1419));
        Color cc[5] = {Color(0xfff5ead6), Color(0xffd99374), Color(0xffa93c4d), Color(0xff4a1f28),
                       Color(0xff100b0e)};
        REAL at[5] = {0.f, .24f, .48f, .74f, 1.f};
        base.SetInterpolationColors(cc, at, 5);
        c.g.FillEllipse(&base, -b, -b, 2 * b, 2 * b);

        // Sweeping curved atmospheric cloud bands
        const U bandPalette[5] = {0x55f6ebd6, 0x48d98468, 0x52c44456, 0x3ae2c9a6, 0x428a3140};
        for (int j = -8; j <= 8; j++) {
            float by = b * (j * 0.115f + 0.03f * sinf(t * 0.4f + j));
            Pen bp(Color(c.ca(bandPalette[abs(j) % 5])), b * (0.055f + 0.045f * seed(j + 41)));
            c.g.DrawArc(&bp, -b * 1.45f, by - b * 0.28f, b * 2.9f, b * 0.62f, 12.f, 156.f);
        }

        // Dramatic curved 3D shadow terminator on lower-right hemisphere
        GraphicsPath shPath;
        shPath.AddEllipse(-b * 0.15f, -b * 0.55f, b * 2.15f, b * 2.25f);
        PathGradientBrush term(&shPath);
        Color termEdge[]{Color(0x00050507)};
        int n1 = 1;
        term.SetCenterPoint(PointF(b * 0.72f, b * 0.46f));
        term.SetCenterColor(Color(0xf5050507));
        term.SetSurroundColors(termEdge, &n1);
        c.g.FillEllipse(&term, -b, -b, 2 * b, 2 * b);

        // Crisp sunlit upper-left atmospheric limb sheen
        Pen limb(Color(c.ca(0x66fff3e2)), max(1.2f, 2.2f * z));
        c.g.DrawArc(&limb, -b + 1, -b + 1, 2 * b - 2, 2 * b - 2, 165.f, 115.f);
        c.g.Restore(clip);

        drawRings(true);
        break;
    }
    case 3: {
        // Scene 3: Luminous geometric fractal snowflake crystal lattice (sheet_1 frame 2).
        float rot = t * 0.14f;
        float b = r * (1.16f + e * 0.14f);
        halo(c, 0, 0, b * 1.35f, mix(0xffb8e0ff, ac, 0.25f), int(65 + 85 * e));
        halo(c, 0, 0, b * 0.55f, 0xffffffff, int(85 + 65 * e));

        // Soft glowing crystalline underlay + sharp white lattice core
        flake(c, 0, 0, b, rot, op(0xffcde8ff, 72), z * 4.4f);
        flake(c, 0, 0, b, rot, op(0xffffffff, 235), z * 1.6f);

        // Central hexagonal crystalline facet ring
        PointF hex[7];
        for (int j = 0; j <= 6; j++) {
            float a = rot + TAU * j / 6.f;
            float hr = b * (0.28f + 0.05f * freq(j * 6));
            hex[j] = PointF(cosf(a) * hr, sinf(a) * hr);
        }
        pathLine(c, hex, 7, op(0xffffffff, 195), z * 1.5f);

        // Audio-reactive sparkling crystal vertices
        for (int j = 0; j < 6; j++) {
            float a = rot + TAU * j / 6.f;
            float tipR = b * (1.0f + 0.12f * freq(j * 8));
            c.circle(cosf(a) * tipR, sinf(a) * tipR, 2.4f * z, fg);
            float midR = b * 0.62f;
            c.circle(cosf(a) * midR, sinf(a) * midR, 2.0f * z, mix(fg, ac, 0.35f));
        }
        // Subtle floating bokeh snow particles
        for (int i = 0; i < 24; i++) {
            float px = (seed(i + 91) - 0.5f) * w;
            float py = (fract(seed(i + 151) + t * 0.04f) - 0.5f) * h;
            float pr = z * (1.2f + 2.8f * seed(i + 19));
            c.circle(px, py, pr, op(fg, int(35 + 85 * seed(i + 5))));
        }
        break;
    }
    case 4: {
        // Scene 4: Borealis — volumetric northern lights curtains.
        // Standalone visualizer (overlay == false): full arctic night sky + mountains + frozen lake.
        // Wallpaper overlay (overlay == true): transparent luminous aurora ribbons & soft glow scaled by p.intensity.
        float horizY = h * 0.18f; // In centered coordinates: ~68% down the frame
        if (overlay) {
            float sNorm = clamp((float(p.intensity) - 5.f) / 95.f, 0.f, 1.f);
            float visScale = 0.08f + 0.92f * sNorm;
            // Subtle upper-sky atmospheric tint fading completely to transparent before mid-screen.
            int veilA = int(clamp(5.f + 38.f * sNorm + 10.f * e * visScale, 3.f, 56.f));
            U veilCol = mix(0xff205a74, ac, 0.24f);
            c.fade(-w * 0.5f, -h * 0.5f, w, h * 0.34f, 0, op(veilCol, veilA), op(veilCol, 0), true);
            // Soft upper starlight glints scaled strictly by intensity.
            for (int i = 0; i < 42; i++) {
                float sx = (seed(i + 201) - 0.5f) * w;
                float sy = -h * 0.48f + seed(i + 311) * (h * 0.52f);
                float tw = 0.45f + 0.55f * sinf(t * 2.2f + i * 1.7f);
                int starA = int(clamp((8.f + 122.f * sNorm) * tw, 3.f, 145.f));
                c.circle(sx, sy, z * (0.55f + 0.75f * seed(i + 7)), op(0xffeaf4ff, starA));
            }
            // Translucent 3-stop volumetric aurora ribbons + soft downward ambient shimmer (zero opaque backdrop!).
            int nCols = clamp(84 + p.detail, 84, 160);
            float step = w / float(nCols);
            for (int i = 0; i <= nCols; i++) {
                float q = float(i) / float(nCols);
                float x = (q - 0.5f) * w;
                float f = freq(i * 48 / nCols);
                float fold = 0.13f * sinf(q * 5.0f + t * 0.55f) + 0.06f * cosf(q * 9.5f - t * 0.32f) - f * 0.07f;
                float baseY = h * (-0.06f + fold);
                float rayH = h * (0.40f + 0.16f * cosf(q * 3.8f - t * 0.4f) + f * 0.16f + 0.05f * seed(i));
                float topY = baseY - rayH;
                float botY = baseY + h * 0.075f;
                U colMain = mix(0xff3ce6b4, 0xff6e7cf0, 0.32f + 0.36f * sinf(q * 4.5f + t * 0.6f));
                U colTop = mix(colMain, ac, 0.24f * (0.5f + 0.5f * cosf(q * 6.f - t)));
                float energyMul = 0.85f + 0.38f * e + 0.16f * seed(i + 13);
                int peakA = int(clamp((14.f + 148.f * sNorm) * energyMul, 7.f, 198.f));

                LinearGradientBrush gr(PointF(x, topY), PointF(x, botY), Color(op(colTop, 0)), Color(op(colMain, 0)));
                Color stops[4] = {Color(op(colTop, 0)), Color(c.ca(op(colMain, int(peakA * 0.56f)))),
                                  Color(c.ca(op(mix(colMain, 0xffd0fff0, 0.38f), peakA))), Color(op(colMain, 0))};
                REAL pos[4] = {0.f, 0.48f, 0.84f, 1.f};
                gr.SetInterpolationColors(stops, pos, 4);
                c.g.FillRectangle(&gr, x, topY, step + 1.4f, botY - topY);

                // Soft translucent downward shimmer below ribbon crest (fades completely to 0).
                float refTop = botY - h * 0.03f;
                float refH = rayH * 0.34f;
                int refA = max(2, int(peakA * 0.20f));
                LinearGradientBrush refBr(PointF(x, refTop), PointF(x, refTop + refH),
                                          Color(c.ca(op(colMain, refA))), Color(op(colTop, 0)));
                c.g.FillRectangle(&refBr, x + sinf(t * 1.8f + i * 0.4f) * 1.0f, refTop, step + 1.4f, refH);
            }
            break;
        }

        // Standalone Borealis scene (Visualizer tab / F11 / FACE widget / screenshot).
        // Deep arctic night sky backdrop
        c.fade(-w * 0.5f, -h * 0.5f, w, h * 0.68f, 0, 0xff060a14, 0xff101a32, true);
        // Starfield
        for (int i = 0; i < 64; i++) {
            float sx = (seed(i + 201) - 0.5f) * w;
            float sy = -h * 0.48f + seed(i + 311) * (h * 0.62f);
            float tw = 0.45f + 0.55f * sinf(t * 2.2f + i * 1.7f);
            c.circle(sx, sy, z * (0.6f + 0.8f * seed(i + 7)), op(0xffeaf4ff, int(170 * tw)));
        }

        // Smooth 3-stop volumetric vertical aurora curtains (zero beaded hard bottom edge!)
        int nCols = clamp(84 + p.detail, 84, 160);
        float step = w / float(nCols);
        for (int i = 0; i <= nCols; i++) {
            float q = float(i) / float(nCols);
            float x = (q - 0.5f) * w;
            float f = freq(i * 48 / nCols);
            float fold = 0.13f * sinf(q * 5.0f + t * 0.55f) + 0.06f * cosf(q * 9.5f - t * 0.32f) - f * 0.07f;
            float baseY = h * (-0.04f + fold);
            float rayH = h * (0.40f + 0.16f * cosf(q * 3.8f - t * 0.4f) + f * 0.16f + 0.05f * seed(i));
            float topY = baseY - rayH;
            float botY = baseY + h * 0.065f;
            U colMain = mix(0xff3ce6b4, 0xff6e7cf0, 0.32f + 0.36f * sinf(q * 4.5f + t * 0.6f));
            U colTop = mix(colMain, ac, 0.24f * (0.5f + 0.5f * cosf(q * 6.f - t)));
            int peakA = int(clamp(58.f + strength * 80.f + 56.f * e + 28.f * seed(i + 13), 36.f, 215.f));

            LinearGradientBrush gr(PointF(x, topY), PointF(x, botY), Color(op(colTop, 0)), Color(op(colMain, 0)));
            Color stops[4] = {Color(op(colTop, 0)), Color(c.ca(op(colMain, int(peakA * 0.62f)))),
                              Color(c.ca(op(mix(colMain, 0xffb8ffe8, 0.35f), peakA))), Color(op(colMain, 0))};
            REAL pos[4] = {0.f, 0.48f, 0.86f, 1.f};
            gr.SetInterpolationColors(stops, pos, 4);
            c.g.FillRectangle(&gr, x, topY, step + 1.4f, botY - topY);

            // Soft mirrored frozen lake reflection below horizon
            float refH = rayH * 0.45f;
            LinearGradientBrush refBr(PointF(x, horizY), PointF(x, horizY + refH),
                                      Color(c.ca(op(colMain, int(peakA * 0.38f)))), Color(op(colTop, 0)));
            c.g.FillRectangle(&refBr, x + sinf(t * 1.8f + i * 0.4f) * 1.2f, horizY + 1.f, step + 1.4f, refH);
        }

        // Dark rolling mountain silhouette strictly above lake horizon
        PointF ridge[26];
        ridge[0] = PointF(-w * 0.52f, horizY + 2.f);
        for (int i = 0; i < 24; i++) {
            float q = i / 23.f;
            float rx = (q - 0.5f) * w * 1.04f;
            float mh = h * (0.055f + 0.032f * (0.5f + 0.5f * sinf(q * 9.5f + 0.6f)) +
                            0.018f * (0.5f + 0.5f * cosf(q * 21.f)));
            ridge[i + 1] = PointF(rx, horizY - mh);
        }
        ridge[25] = PointF(w * 0.52f, horizY + 2.f);
        SolidBrush hillBr(Color(c.ca(0xf006080f)));
        c.g.FillPolygon(&hillBr, ridge, 26);

        // Frozen lake sheen & crisp horizon line
        c.fade(-w * 0.5f, horizY, w, h * 0.5f - horizY, 0, 0x3408101c, 0xd805070c, true);
        c.line(-w * 0.5f, horizY, w * 0.5f, horizY, 0x44bfe6ff, 1.4f);
        break;
    }
    case 5: {
        // Scene 5: 3D layered metallic flowing silk wave ribbons (sheet_2 row 2).
        int rows = clamp(16 + p.detail / 5, 16, 28);
        constexpr int PTS = 128;
        PointF pts[PTS];
        for (int j = 0; j < rows; j++) {
            float b = j / float(rows - 1);
            float depth = 1.f - fabsf(b - 0.5f) * 1.35f;
            for (int i = 0; i < PTS; i++) {
                float k = i / float(PTS - 1);
                float diag = (k - 0.5f) * 0.38f + (b - 0.5f) * 0.62f;
                float wave = 0.16f * sinf(k * 4.8f + t * 0.9f + b * 2.4f) +
                             0.075f * cosf(k * 9.2f - t * 0.7f + b * 1.6f) +
                             0.055f * freq(i * 48 / PTS) * sinf(k * TAU * 2.f);
                pts[i] = PointF(w * (k - 0.5f), h * (diag + wave * (0.85f + e * 0.45f)));
            }
            bool accentLine = (j == rows / 2);
            U col = accentLine ? op(ac, 185) : op(mix(0xff42454e, 0xfff0f2f6, clamp(depth, 0.f, 1.f)),
                                                  int(65 + 175 * clamp(depth, 0.f, 1.f)));
            pathLine(c, pts, PTS, col, z * (accentLine ? 1.8f : 1.0f + 0.6f * depth));
        }
        break;
    }
    case 8: {
        // Scene 8: Pulse heart wave
        int rows = 7;
        PointF pts[161];
        for (int j = 0; j < rows; j++) {
            float b = float(j) / rows;
            for (int i = 0; i <= 160; i++) {
                float k = i / 160.f, u = k * TAU;
                float d = (.67f + b * .35f + e * .21f + freq(i * 48 / 161) * .06f) * r;
                pts[i] = PointF(d * powf(sinf(u), 3),
                                -d * (13 * cosf(u) - 5 * cosf(2 * u) - 2 * cosf(3 * u) - cosf(4 * u)) / 16.f -
                                    .07f * r);
            }
            pathLine(c, pts, 161, op(mix(ac, pale, b), int(65 + 150 * b)), z * 1.55f);
        }
        break;
    }
    case 6: {
        // Studio spectrum analyzer with quiet baseline & clean mirrored neutral/accent bars.
        c.line(-w * .44f, 0, w * .44f, 0, 0x16ffffff, 1.f);
        for (int i = 0; i < 48; i++) {
            float step = w * .84f / 48.f;
            float f = freq(i);
            float v = h * (.018f + f * .40f);
            float x = (i - 24) * step;
            U barCol = f > 0.45f ? mix(muted, ac, clamp((f - 0.45f) * 2.2f, 0.f, 1.f)) : 0xff52525b;
            c.box(x, -v, step * .62f, v, min(2.f, step * .3f), mix(barCol, ac, 0.35f + f * 0.65f));
            c.box(x, 1.f, step * .62f, v * .55f, min(2.f, step * .3f), op(barCol, 90));
        }
        break;
    }
    case 7: {
        for (int i = 0; i < count; i++) {
            float v = fract(t * (.05f + .17f * seed(i + 14)) + seed(i)),
                  x = w * (seed(i + 30) - .5f) + s * .06f * sinf(v * 6 + i), y = (.6f - 1.22f * v) * h;
            float q = z * (.45f + 2.4f * seed(19 + i) + 3.5f * freq(i)), fadev = sinf(v * PI);
            if (i % 5 == 1) halo(c, x, y, 5 * q, ac, int(95 * fadev));
            c.circle(x, y, q, op(i % 2 ? peach : ac, int(230 * fadev)));
        }
        break;
    }
    case 9: {
        // Precision studio oscilloscope with quiet grid hairlines.
        for (float gy : {-0.24f, 0.f, 0.24f})
            c.line(-w * .48f, h * gy, w * .48f, h * gy, gy == 0.f ? 0x18ffffff : 0x0cffffff, 1.f);
        PointF pts[128];
        for (int i = 0; i < 128; i++) {
            float x = i / 127.f;
            float v = demo ? .12f * sinf(i * .54f + t * 4) : sound.wave[i];
            pts[i] = PointF(w * (x - .5f), clamp(v * p.gain / 55, -.4f, .4f) * h);
        }
        pathLine(c, pts, 128, op(ac, 48), 5 * z);
        pathLine(c, pts, 128, fg, 1.5f * z);
        for (int i = 0; i < 48; i++) {
            float x = w * (i - 23.5f) / 48;
            float v = (.014f + freq(i) * .11f) * h;
            c.line(x, -h * .38f, x, -h * .38f + v, op(ac, 200), 1.8f * z);
            c.line(x, h * .38f, x, h * .38f - v, op(ac, 140), 1.8f * z);
        }
        break;
    }
    case 10: {
        for (int j = 0; j < 2; j++)
            for (int i = 0; i < count; i++) {
                float x = i / (float)count, a = x * TAU * 1.85f + t + j * PI, xx = w * (x - .5f), q = cosf(a),
                      y = h * sinf(a) * (.22f + .12f * freq(i / 4));
                if (!j && i % 3 == 0) c.line(xx, y, xx, -y, op(ac, 80), .9f * z);
                c.circle(xx, y, z * (1.8f + 1.25f * q + e * 1.8f), op(j ? pale : ac, int(160 + 80 * q)));
            }
        break;
    }
    }
    c.g.Restore(st);
}

// Sparse particle dirty-rect backing store for zero-drift wallpaper effects.
struct Patch {
    int x, y, w, h;
    size_t offset;
};
struct Backing {
    Surface *surface;
    vector<BYTE> bytes;
    vector<Patch> rects;
    explicit Backing(Surface *s) : surface(s) {
        bytes.reserve(340000);
        rects.reserve(230);
    }
    void store(float x, float y, float r) {
        int l = max(0, int(x - r - 3)), u = max(0, int(y - r - 3)), w = min(surface->w, int(x + r + 4)) - l,
            h = min(surface->h, int(y + r + 4)) - u;
        if (w <= 0 || h <= 0) return;
        size_t start = bytes.size();
        rects.push_back({l, u, w, h, start});
        bytes.resize(start + size_t(w) * h * 4);
        for (int j = 0; j < h; j++)
            memcpy(bytes.data() + start + j * w * 4, surface->data + ((u + j) * surface->w + l) * 4, w * 4);
    }
    void restore() {
        for (auto it = rects.rbegin(); it != rects.rend(); it++)
            for (int j = 0; j < it->h; j++)
                memcpy(surface->data + ((it->y + j) * surface->w + it->x) * 4,
                       bytes.data() + it->offset + j * it->w * 4, it->w * 4);
    }
};

// Screen-space alpha layer. Avoid a GDI+ state stack and two transforms per particle.
// The output buffer is a top-down premultiplied BGRA DIB, never the wallpaper itself.
bool particlesEnabled(){return p.overlays && !paused && p.effect!=0;}
bool musicOverlayVisible(int modeIdx = -1) {
    int m = modeIdx >= 0 ? modeIdx : p.mode;
    return activeMusicPlacement(m).opacityPct > 0;
}
bool desktopEffectActive() {
    if (!particlesEnabled()) return false;
    if (p.effect == 5 && !musicOverlayVisible()) return false;
    return true;
}
void particleOverlay(Surface &dst, int fx, float time){
    if(!dst.data)return;
    const int w=dst.w,h=dst.h;
    if(!dst.sparseValid)memset(dst.data,0,size_t(w)*h*4);
    else for(const auto &rect:dst.particleRects)
        for(int y=rect.top;y<rect.bottom;y++)
            memset(dst.data+4*(size_t(y)*w+rect.left),0,4*(rect.right-rect.left));
    dst.sparseValid=true;
    dst.particleRects.clear();
    if(!p.overlays || paused || (fx!=1 && fx!=2))return;
    float t=time*(.2f+.018f*p.speed), z=max(.62f,min(w,h)/720.f);
    for(int j=0;j<14+2*p.detail;j++){
        float b=seed(j+7),q=fract(seed(j+103)+t*(.032f+.066f*b));
        float x=w*fract(seed(j+19)+.044f*sinf(q*5+j)+.13f*q),y=h*(1.08f*q-.04f);
        float r=z*(.65f+b*(fx==1?4.4f:2.4f));
        float angle=fx==1?(37*j+48*t)*(PI/180.f):0.f;
        float cs=cosf(angle),sn=sinf(angle),rx=fx==1?r*1.21f:r,ry=fx==1?r*(.29f+.24f*cosf(2*t+j)):r;
        x-=sn*(ry-.5f*r);y+=cs*(ry-.5f*r);
        float opacity=(80+1.6f*p.intensity)*(.33f+.67f*sinf(q*PI))*min(1.f,2*ry);
        ry=max(.5f,ry);
        U col=fx==2?fg:(j%3?0xffe8c2ca:ac);
        int x0=max(0,int(floorf(x-rx-1))),x1=min(w,int(ceilf(x+rx+1)));
        int y0=max(0,int(floorf(y-rx-1))),y1=min(h,int(ceilf(y+rx+1)));
        if(x0>=x1 || y0>=y1)continue;
        dst.particleRects.push_back({x0,y0,x1,y1});
        float ux=cs/rx,uy=sn/rx,vx=-sn/ry,vy=cs/ry;
        for(int iy=y0;iy<y1;iy++){
            float u=(x0+.5f-x)*ux+(iy+.5f-y)*uy,v=(x0+.5f-x)*vx+(iy+.5f-y)*vy;
            BYTE *px=dst.data+4*(size_t(iy)*w+x0);
            for(int ix=x0;ix<x1;ix++,px+=4,u+=ux,v+=vx){
                float alpha=clamp(.5f+(1-u*u-v*v)*(.5f*ry),0.f,1.f);
                if(alpha<=0)continue;
                int a=int(alpha*opacity);
                for(int ch=0;ch<4;ch++)
                    px[ch]=BYTE((a*int((col>>(ch*8))&255)+(255-a)*px[ch]+127)/255);
            }
        }
    }
}

// Renders a single musical overlay scene within its placement rect and applies opacity ONCE to the assembled layer.
void drawMusicOverlay(C &c, int modeIdx, float x, float y, float w, float h, float t, bool demo,
                      const MusicPlacement &mpRaw, Surface *scratch = nullptr, bool applyOpacityHere = true) {
    MusicPlacement mp = mpRaw;
    mp.clampValues();
    if (mp.opacityPct <= 0 || w < 1.f || h < 1.f) return;
    int m = clamp(modeIdx, 0, MUSIC_SCENES - 1);
    auto r = musicLayout::computeRect(x, y, w, h, mp);
    if (!applyOpacityHere || mp.opacityPct >= 100) {
        visual(c, m, r.x, r.y, r.w, r.h, t, demo, true);
        return;
    }
    // Translucent composite over an already-painted background (Studio / Stage):
    // render full-strength music scene into a reusable transparent surface sized to device pixels,
    // then blend onto c once via ColorMatrix so internal elements (e.g. Saturn sphere + rings + shadow) fade together.
    PointF pts[2] = {{r.x, r.y}, {r.x + r.w, r.y + r.h}};
    int bw = max(1, int(ceilf(r.w * c.scale))), bh = max(1, int(ceilf(r.h * c.scale)));
    if (c.g.TransformPoints(CoordinateSpaceDevice, CoordinateSpaceWorld, pts, 2) == Ok) {
        bw = max(1, int(lroundf(fabsf(pts[1].X - pts[0].X))));
        bh = max(1, int(lroundf(fabsf(pts[1].Y - pts[0].Y))));
    }
    bw = clamp(bw, 1, 4096);
    bh = clamp(bh, 1, 4096);
    Surface &buf = scratch ? *scratch : musicEditor.scratch;
    buf.reset(bw, bh);
    if (!buf.bitmap) return;
    {
        C mc(buf.bitmap.get(), c.scale, nullptr, 0, FX);
        mc.g.ResetTransform();
        mc.g.ScaleTransform(bw / r.w, bh / r.h);
        visual(mc, m, 0.f, 0.f, r.w, r.h, t, demo, true);
    }
    float finalA = clamp(mp.opacityPct * 0.01f * c.alpha, 0.f, 1.f);
    if (finalA <= 0.002f) return;
    ImageAttributes attr;
    ColorMatrix cm = {{{1, 0, 0, 0, 0},
                       {0, 1, 0, 0, 0},
                       {0, 0, 1, 0, 0},
                       {0, 0, 0, finalA, 0},
                       {0, 0, 0, 0, 1}}};
    attr.SetColorMatrix(&cm, ColorMatrixFlagsDefault, ColorAdjustTypeBitmap);
    auto st = c.g.Save();
    c.g.SetInterpolationMode(InterpolationModeBilinear);
    c.g.DrawImage(buf.bitmap.get(), RectF(r.x, r.y, r.w, r.h), 0.f, 0.f, float(bw), float(bh), UnitPixel, &attr);
    c.g.Restore(st);
}

void ambient(C &c, int fx, float x, float y, float w, float h, float t, bool demo = false,
             Backing *cache = nullptr, bool applyMusicOpacity = true,
             const MusicPlacement *musicOverride = nullptr) {
    if (!fx || !p.overlays || paused) return;
    auto st = c.g.Save();
    c.g.SetClip(RectF(x, y, w, h), CombineModeIntersect);
    if (fx == 5 || fx == 3 || fx == 4 || fx == 6) {
        if (fx == 5) {
            MusicPlacement mp = musicOverride ? *musicOverride : activeMusicPlacement(p.mode);
            drawMusicOverlay(c, p.mode, x, y, w, h, t, demo, mp, nullptr, applyMusicOpacity);
        }
        if (fx == 3) visual(c, 5, x, y + h * .46f, w, h * .54f, t, demo, true);
        if (fx == 4) visual(c, 4, x, y, w, h, t, demo, true);
        if (fx == 6) {
            float z = min(w, h) * .04f;
            for (int i = 0; i < 16; i++)
                for (int j = 0; j < 8; j++) {
                    float u = i / 16.f, v = j / 8.f, a = t * p.speed / 55.f + u * 5 + v * 3,
                          yy = y + v * h + h * .1f * sinf(a);
                    c.fade(x + u * w, yy, 1.6f * z, z * (.26f + .21f * cosf(a)), z * .3f,
                           op(ac, int(p.intensity * 1.6f)), op(fg, 10), true);
                }
        }
    } else {
        int n = 14 + p.detail * 2;
        float speed = .2f + p.speed * .018f, z = max(.62f, min(w, h) / 720);
        for (int j = 0; j < n; j++) {
            float b = seed(j + 7), q = fract(seed(j + 103) + t * speed * (.032f + .066f * b)),
                  g = seed(j + 19);
            float xx = x + w * fract(g + .044f * sinf(q * 5 + j) + .13f * q), yy = y + h * (q * 1.08f - .04f);
            float r = z * (.65f + b * (fx == 1 ? 4.4f : 2.4f)), v = sinf(q * PI);
            U col = op(fx == 2 ? fg : (j % 3 ? 0xffe8c2ca : ac),
                       int((80 + 1.6f * p.intensity) * (.33f + .67f * v)));
            if (cache) cache->store(xx, yy, r * 1.6f);
            if (fx == 2)
                c.circle(xx, yy, r, col);
            else {
                auto m = c.g.Save();
                c.g.TranslateTransform(xx, yy);
                c.g.RotateTransform(j * 37 + t * speed * 48);
                SolidBrush brush{Color(c.ca(col))};
                c.g.FillEllipse(&brush, -1.23f * r, -.5f * r, r * 2.42f,
                                r * (.58f + .48f * cosf(t * speed * 2 + j)));
                c.g.Restore(m);
            }
        }
    }
    c.g.Restore(st);
}

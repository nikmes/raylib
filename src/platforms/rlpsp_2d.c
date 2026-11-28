/*
 * rlpsp_2d.c - the batched 2D entry (P10-S30, sprint 100 §8.1)
 *
 * Written as a library function rather than a header inline: the first version lived in the
 * demo's TU and crashed on device, and a compiled symbol is both easier to disassemble and
 * free of per-TU state questions. It rides the same seam and the same batcher.
 */

#include "rlpsp_2d.h"

#if defined(PLATFORM_PSP) && defined(GRAPHICS_API_OPENGL_11) && defined(PSP_BATCH) && (PSP_BATCH == 1)

#include <string.h>
#include "../rlgl.h"

void rlpspDrawTextureQuads(Texture2D tex, const Rectangle *src, const Rectangle *dst,
                           int count, Color tint)
{
    float invW, invH;
    int done = 0;

    if ((tex.id == 0) || (src == NULL) || (dst == NULL) || (count <= 0)) return;

    invW = 1.0f/(float)tex.width;
    invH = 1.0f/(float)tex.height;

    rlpsp.pendTex = tex.id;

    if (rlpsp.alternations >= RLPSP_ALTERNATION_BUDGET)
    {
        for (int i = 0; i < count; i++)
            rlpspDrawQuad(tex.id, src[i].x, src[i].y, src[i].width, src[i].height,
                          (float)tex.width, (float)tex.height,
                          dst[i].x, dst[i].y, dst[i].x + dst[i].width, dst[i].y + dst[i].height,
                          tint.r, tint.g, tint.b, tint.a);
        return;
    }

    while (done < count)
    {
        int n = count - done;
        int room = (RLPSP_BATCH_CAP - rlpsp.count)/2;
        RLPspVertex *v;
        const Rectangle *s, *d;

        if (room <= 0) { rlPspBatchFlush(); continue; }
        if (n > room) n = room;

        rlPspSetMode(RLPSP_GL_SPRITES);
        v = rlPspReserve(2*n);
        s = src + done;
        d = dst + done;

        for (int i = 0; i < n; i++)
        {
            v[0].u = s[i].x*invW;                 v[0].v = s[i].y*invH;
            v[1].u = (s[i].x + s[i].width)*invW;  v[1].v = (s[i].y + s[i].height)*invH;
            v[0].r = tint.r; v[0].g = tint.g; v[0].b = tint.b; v[0].a = tint.a;
            v[1].r = tint.r; v[1].g = tint.g; v[1].b = tint.b; v[1].a = tint.a;
            v[0].x = d[i].x;                v[0].y = d[i].y;                v[0].z = 0.0f;
            v[1].x = d[i].x + d[i].width;   v[1].y = d[i].y + d[i].height; v[1].z = 0.0f;
            v += 2;
        }

        done += n;
    }
}

#endif

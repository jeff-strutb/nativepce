/* list_fs.glsl: the fragment stage of a draw list's triangles (list.frag), lines (lines.frag) and meshes. Its colour is
   the vertices' or the material's image's, sharp; its alpha how much of the pixel it covers, kept as a whole number of
   the pixel's samples (no blended drawing). Adapted from nativeshvc's, with the SNES's colour maths left out */
layout(location = 0) in vec2 v_uv;
layout(location = 1) in vec4 v_colour;
layout(location = 2) noperspective in vec2 v_p;
layout(location = 0) out vec4 o;
void main()
{
    vec4 c = v_colour;
    ivec2 k, last = u.i[0].yz - 1;
    vec2 w;
    sharp(v_uv, k, w);
    if (u.i[0].w != 0) {
        /* the image's texels, sharp, mixed by their alpha: full colour (tc0), or indexed (ti0) through the palette (tc1),
           0 see-through */
        vec4 acc = vec4(0.0);
        int prow = u.i[1].x != 0 ? row_palette(v_p) : 0;    /* once a pixel, not once a texel */
        for (int j = 0; j < 2; j++)
            for (int i = 0; i < 2; i++) {
                float wt = share(w, i, j);
                ivec2 q = clamp(k - 1 + ivec2(i, j), ivec2(0), last);
                vec4 t;
                if (wt <= 0.0)
                    continue;
                if (u.i[1].x != 0) {
                    uint x = texelFetch(ti0, q, 0).r;
                    t = x != 0u ? vec4(texelFetch(tc1, ivec2(int(x), prow), 0).rgb, 1.0) : vec4(0.0);
                } else {
                    t = texelFetch(tc0, q, 0);
                }
                acc += vec4(t.rgb * t.a, t.a) * wt;
            }
        c = acc.a > 0.0 ? vec4(acc.rgb / acc.a, acc.a) : vec4(0.0);
    }
    int m = cover_mask(c.a);
    if (m == 0)
        discard;
    gl_SampleMask[0] = m;
    o = vec4(grey_if(c.rgb, row_grey(v_p)), u.f[3].x);
}

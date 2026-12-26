#include "fixed.h"

/* State that Metal has no counterpart for: draws that need it get changed shader functions. */

void mgl_variants_changed(struct mgl_ctx *ctx)
{
    int lines = 0, fragment = ctx->logic_on, outlines = 0;
    if (ctx->ffp) {
        const struct mgl_fixed_state *s = &ctx->ffp->s;
        ctx->logic_on = fragment = s->color_logic_op;
        ctx->logic_op = s->logic_op;
        fragment |= s->polygon_stipple || s->point_smooth || s->point_sprite || ctx->vertex_two_side || (s->two_side && s->lighting) || mgl_flat_shading(ctx);
        outlines = ctx->polygon_mode != GL_FILL || ctx->polygon_mode_back != GL_FILL;
        lines = s->line_stipple || ctx->line_smooth || ctx->line_width >= 1.5f || outlines;
        if (!ctx->render_mode) ctx->begin_layout = 1 | (outlines ? 1u << MGL_ATTRIB_EDGE_FLAG : 0);
    }
    ctx->detour = (ctx->detour & ~(unsigned)(MGL_DETOUR_FRAGMENT | MGL_DETOUR_LINES)) | (fragment ? MGL_DETOUR_FRAGMENT : 0) | (lines ? MGL_DETOUR_LINES : 0);
    if (fragment) ctx->dirty |= MGL_DIRTY_PIPELINE;
    else mgl_fragment_draw(ctx, MGL_KIND_LINE);
}

void mgl_fragment_draw(struct mgl_ctx *ctx, int kind)
{
    unsigned v = ctx->logic_on ? MGL_FRAGMENT_LOGIC | (ctx->logic_op & 15u) << MGL_FRAGMENT_OP : 0;
    if (ctx->ffp) {
        const struct mgl_fixed_state *s = &ctx->ffp->s;
        GLenum mode = ctx->cull && ctx->cull_face == GL_FRONT ? ctx->polygon_mode_back : ctx->polygon_mode;
        if (kind == MGL_KIND_POLYGON && s->polygon_stipple && mode == GL_FILL && !ctx->lines_variant) v |= MGL_FRAGMENT_STIPPLE;
        if (kind == MGL_KIND_POLYGON && (ctx->program || ctx->arb_enabled[MGL_VERTEX] || ctx->arb_enabled[MGL_FRAGMENT])) {
            int own = ctx->arb_enabled[MGL_VERTEX] || (ctx->program && !ctx->program->made[MGL_VERTEX]);
            if (own ? ctx->vertex_two_side : s->two_side && s->lighting) v |= MGL_FRAGMENT_TWO_SIDE;
        }
        if (kind == MGL_KIND_POINT && s->point_smooth && !s->point_sprite) v |= MGL_FRAGMENT_ROUND;
        if (kind == MGL_KIND_POINT && s->point_sprite) {
            if (s->point_origin == GL_LOWER_LEFT) v |= MGL_FRAGMENT_FLIP;
            if (ctx->program ? !ctx->program->made[MGL_FRAGMENT] : ctx->arb_enabled[MGL_FRAGMENT])
                for (int u = 0; u < MGL_FFP_UNITS; ++u)
                    if (s->env[u].coord_replace) v |= 1u << (MGL_FRAGMENT_COORDS + u);
        }
    }
    if (ctx->lines_variant > 1) v |= MGL_FRAGMENT_LINE;
    if (mgl_flat_shading(ctx) && kind != MGL_KIND_POINT &&
        (ctx->program ? !ctx->program->made[MGL_FRAGMENT] : ctx->arb_enabled[MGL_FRAGMENT]))
        v |= MGL_FRAGMENT_FLAT;
    if (v == ctx->fragment_variant) return;
    ctx->fragment_variant = v;
    ctx->dirty |= MGL_DIRTY_PIPELINE;
}

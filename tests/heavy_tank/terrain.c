/* Exercise the engine's real swept hull, including its contact epsilon,
 * without depending on the geometry or assets of a particular map. */
#include "../../src/common/collision.c"

void Com_Error(int code, const char *fmt, ...)
{
    (void)code;
    (void)fmt;
    abort();
}

trace_t trace_box(vec3_t start, vec3_t mins, vec3_t maxs, vec3_t end,
                  vec3_t lower, vec3_t upper, int mask)
{
    if (!numnodes)
    {
        numnodes = 1;
        CM_InitBoxHull();
        box_leaf->contents = box_brush->contents = CONTENTS_SOLID;
    }
    return CM_BoxTrace(start, end, mins, maxs, CM_HeadnodeForBox(lower, upper), mask);
}

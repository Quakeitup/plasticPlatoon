/* The client-side zoom: fov per step, timing, and sensitivity through it. */
#include "../../src/common/header/shared.h"
#include "../../src/client/input/header/ads.h"
#include "../../src/client/input/header/scope.h"
#include <assert.h>

static float magnification(float base, float fov)
{
    return tanf(base * (float)M_PI / 360) / tanf(fov * (float)M_PI / 360);
}

static float near(float a, float b)
{
    return fabsf(a - b) < 0.001f;
}

static float run(pp_scope_t *state, qboolean scope, qboolean held, int level, float base, float seconds)
{
    float fov = base;
    int frames = (int)(seconds * 1000 + 0.5f);

    for (int i = 0; i < frames; ++i)
        fov = PP_ScopeUpdate(state, 7, scope, held, level, base, 0.001f);
    return fov;
}

int main(void)
{
    pp_scope_t s = {0};
    float fov;

    /* Idle: the player's fov, however it is written. */
    assert(near(PP_ScopeUpdate(&s, 7, true, false, 1, 90, 0.016f), 90));
    assert(near(PP_ScopeUpdate(&s, 7, true, false, 1, 0, 0.016f), 90));
    assert(near(PP_ScopeUpdate(&s, 7, true, false, 1, 400, 0.016f), 160));
    assert(near(PP_ScopeUpdate(&s, 7, true, false, 1, NAN, 0.016f), 90));

    /* Every scope step reaches its magnification at any base fov. */
    for (int level = 0; level < PP_SCOPE_LEVELS; ++level)
    {
        float bases[] = {70, 90, 110};
        for (int b = 0; b < 3; ++b)
        {
            memset(&s, 0, sizeof(s));
            fov = run(&s, true, true, level, bases[b], 0.2f);
            assert(fabsf(magnification(bases[b], fov) - pp_scope_levels[level]) < 0.01f);
        }
    }

    /* Two steps, 2x and 5x. */
    assert(PP_SCOPE_LEVELS == 2 && pp_scope_levels[0] == 2.0f && pp_scope_levels[1] == 5.0f);

    /* Other sights halve the fov, as the server did. */
    memset(&s, 0, sizeof(s));
    assert(near(run(&s, false, true, 1, 90, 0.2f), 45));
    memset(&s, 0, sizeof(s));
    assert(near(run(&s, false, true, 0, 100, 0.2f), 50));

    /* Zooming takes PP_SCOPE_SECONDS, not a frame and not much longer. */
    memset(&s, 0, sizeof(s));
    fov = run(&s, true, true, 1, 90, PP_SCOPE_SECONDS * 0.5f);
    assert(fov < 90 && fov > 25);
    fov = run(&s, true, true, 1, 90, PP_SCOPE_SECONDS * 0.5f + 0.005f);
    assert(fabsf(magnification(90, fov) - 5) < 0.01f);

    /* Same motion at any frame rate. */
    memset(&s, 0, sizeof(s));
    float at_60 = 90, at_1000;
    for (int i = 0; i < 6; ++i)
        at_60 = PP_ScopeUpdate(&s, 7, true, true, 1, 90, 1.0f / 60);
    memset(&s, 0, sizeof(s));
    at_1000 = run(&s, true, true, 1, 90, 0.1f);
    assert(fabsf(at_60 - at_1000) < 0.5f);

    /* A long hitch cannot overshoot, and a bad time step is no time. */
    memset(&s, 0, sizeof(s));
    assert(near(PP_ScopeUpdate(&s, 7, true, true, 1, 90, 5.0f), 2 * atanf(1.0f / 5) * 180 / (float)M_PI));
    assert(near(PP_ScopeUpdate(&s, 7, true, false, 1, 90, NAN), PP_ScopeUpdate(&s, 7, true, false, 1, 90, 0)));

    /* Letting go zooms out; stepping while scoped moves between steps. */
    memset(&s, 0, sizeof(s));
    run(&s, true, true, 1, 90, 0.2f);
    assert(fabsf(magnification(90, run(&s, true, true, 0, 90, 0.2f)) - 2) < 0.01f);
    assert(fabsf(magnification(90, run(&s, true, true, 1, 90, 0.2f)) - 5) < 0.01f);
    assert(near(run(&s, true, false, 0, 90, 0.2f), 90));

    /* A different weapon starts unzoomed. */
    memset(&s, 0, sizeof(s));
    run(&s, true, true, 1, 90, 0.2f);
    assert(near(PP_ScopeUpdate(&s, 8, true, false, 1, 90, 0.001f), 90));

    /* Levels outside the table clamp. */
    assert(PP_ScopeClampLevel(-5) == 0 && PP_ScopeClampLevel(99) == PP_SCOPE_LEVELS - 1);

    /* Look speed through the zoom stays tied to what is on screen. */
    for (int level = 0; level < PP_SCOPE_LEVELS; ++level)
    {
        memset(&s, 0, sizeof(s));
        fov = run(&s, true, true, level, 90, 0.2f);
        assert(fabsf(PP_ZoomLookScale(fov, 90, 1, 1) * pp_scope_levels[level] - 1) < 0.001f);
    }

    /* The scope picture: closed iris at no zoom, a big circle once up. */
    memset(&s, 0, sizeof(s));
    assert(PP_ScopeProgress(&s) == 0.0f);
    assert(PP_ScopeIrisRadius(0.0f, 1280, 720, 92) == 0.0f);
    assert(PP_ScopeIrisRadius(1.0f, 0, 720, 92) == 0.0f);
    run(&s, true, true, 0, 90, 0.2f); /* 2x */
    assert(near(PP_ScopeProgress(&s), 1.0f));
    memset(&s, 0, sizeof(s));
    run(&s, true, true, 1, 90, 0.2f); /* 5x is as far in */
    assert(near(PP_ScopeProgress(&s), 1.0f));
    {
        float done = PP_ScopeIrisRadius(1.0f, 1280, 720, PP_SCOPE_CIRCLE_PERCENT);
        float half = PP_ScopeIrisRadius(0.5f, 1280, 720, PP_SCOPE_CIRCLE_PERCENT);
        float start = PP_ScopeIrisRadius(0.001f, 1280, 720, PP_SCOPE_CIRCLE_PERCENT);
        /* 65% of the shorter side at the end: big, and clear of the HUD. */
        assert(near(done, 0.325f * 720));
        assert(done > 0.6f * 360);
        /* Closing in: bigger earlier, and past the corners at the start. */
        assert(half > done && start > half);
        assert(start > 0.5f * sqrtf(1280.0f * 1280 + 720.0f * 720) - 1);
        /* Narrow views use their width. */
        assert(near(PP_ScopeIrisRadius(1.0f, 400, 800, 92), 0.46f * 400));
        assert(near(PP_ScopeIrisRadius(1.0f, 400, 800, PP_SCOPE_CIRCLE_PERCENT), 0.325f * 400));
    }
    /* The size setting: percent of the shorter side, limited to 30..100, a bad value is the default. */
    assert(near(PP_ScopeIrisRadius(1.0f, 1280, 720, 60), 0.30f * 720));
    assert(near(PP_ScopeIrisRadius(1.0f, 1280, 720, 100), 0.50f * 720));
    assert(PP_ScopeIrisRadius(1.0f, 1280, 720, 5) == PP_ScopeIrisRadius(1.0f, 1280, 720, 30));
    assert(PP_ScopeIrisRadius(1.0f, 1280, 720, 500) == PP_ScopeIrisRadius(1.0f, 1280, 720, 100));
    assert(PP_ScopeIrisRadius(1.0f, 1280, 720, NAN) == PP_ScopeIrisRadius(1.0f, 1280, 720, PP_SCOPE_CIRCLE_PERCENT));
    assert(near(PP_ScopeRowHalfWidth(100, 0), 100));
    assert(near(PP_ScopeRowHalfWidth(100, 60), 80));
    assert(PP_ScopeRowHalfWidth(100, 100) == 0 && PP_ScopeRowHalfWidth(100, 150) == 0);
    /* Zooming out runs the iris back open. */
    memset(&s, 0, sizeof(s));
    run(&s, true, true, 1, 90, 0.2f);
    run(&s, true, false, 1, 90, 0.2f);
    assert(PP_ScopeProgress(&s) == 0.0f);
    /* A server from before the client-side zoom narrows the fov it sends while
     * aiming (sniper 90/8). The zoom still works from the plain fov: 5x, not 40x,
     * and the look speed is scaled for 5x. */
    {
        pp_scope_t old = {0};
        float plain = 0;

        assert(PP_ScopePlainFov(&plain, 90, false) == 90);
        assert(PP_ScopePlainFov(&plain, 90, true) == 90);
        assert(PP_ScopePlainFov(&plain, 11.25f, true) == 90);   /* the server's zoom */
        fov = run(&old, true, true, 1, PP_ScopePlainFov(&plain, 11.25f, true), 0.2f);
        assert(near(magnification(90, fov), 5));
        assert(near(PP_ZoomLookScale(fov, plain, 1, 1), PP_ZoomLookScale(fov, 90, 1, 1)));
        assert(PP_ScopePlainFov(&plain, 110, true) == 110);     /* the setting went up */
        assert(PP_ScopePlainFov(&plain, 100, false) == 100);    /* let go: what is sent */
        plain = 0;
        assert(PP_ScopePlainFov(&plain, 30, true) == 30);       /* nothing known yet */
    }

    return 0;
}

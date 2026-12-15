#ifndef PP_SCOPE_H
#define PP_SCOPE_H

/* Client-side zoom for aiming down the sights and through the sniper scope.
 *
 * The server sends the player's plain fov; the client zooms on its own the
 * moment the aim key goes down, as Urban Terror does, instead of waiting for
 * the server's fov to come back (a round trip plus the 100 ms the snapshots
 * interpolate over). Zoom only changes the picture and the look speed. Shots
 * leave the eye along the view angles, so nothing here needs the server.
 *
 * Magnification is the ratio of the tangents of the half angles, so a zoom
 * of 6 shows a sixth of the width at the same screen distance. The state
 * works on its natural logarithm, which makes a zoom in and a zoom out cover
 * the same ground per second at any depth. */

#define PP_SCOPE_SECONDS 0.10f     /* a full zoom in or out */
#ifdef PP_VR
/* Separate preference so a saved desktop level or older Quest install
 * doesn't select a higher magnification on first use. */
#define PP_SCOPE_LEVEL_CVAR "vr_scope_level"
#define PP_SCOPE_LEVELS 3
#define PP_SCOPE_DEFAULT_LEVEL 0
static const float pp_scope_levels[PP_SCOPE_LEVELS] = {2.0f, 3.0f, 5.0f};
#else
#define PP_SCOPE_LEVEL_CVAR "cl_scope_level"
#define PP_SCOPE_LEVELS 2
#define PP_SCOPE_DEFAULT_LEVEL 1

/* Magnification of the sniper's two steps. The maps are small, so the scope
 * stops at 5x; the weaker step is about the sights' 2.4x. */
static const float pp_scope_levels[PP_SCOPE_LEVELS] = {2.0f, 5.0f};
#endif
#define PP_SCOPE_SIGHTS_ANGLE_DIVISOR 2.0f

typedef struct
{
	float log_mag; /* ln of the magnification on screen, 0 = none */
	int gunindex;  /* a new weapon starts unzoomed */
	qboolean valid;
} pp_scope_t;

static inline float
PP_ScopeBaseFov(float fov)
{
	return (isfinite(fov) && fov >= 1.0f) ? Q_min(fov, 160.0f) : 90.0f;
}

static inline int
PP_ScopeClampLevel(int level)
{
	return Q_clamp(level, 0, PP_SCOPE_LEVELS - 1);
}

/* Magnification the aim key zooms to. A scope uses the chosen step; other
 * sights halve the fov as before. */
static inline float
PP_ScopeTargetMagnification(qboolean scope, int level, float base_fov)
{
	if (scope)
	{
		return pp_scope_levels[PP_ScopeClampLevel(level)];
	}

	base_fov = PP_ScopeBaseFov(base_fov);
	return tanf(base_fov * (float)M_PI / 360.0f) /
		tanf(base_fov / PP_SCOPE_SIGHTS_ANGLE_DIVISOR * (float)M_PI / 360.0f);
}

/* The fov that shows a magnification. */
static inline float
PP_ScopeFovForMagnification(float base_fov, float magnification)
{
	float fov;

	base_fov = PP_ScopeBaseFov(base_fov);
	if (!isfinite(magnification) || magnification <= 1.0f)
	{
		return base_fov;
	}

	fov = 2.0f * atanf(tanf(base_fov * (float)M_PI / 360.0f) / magnification) *
		180.0f / (float)M_PI;
	return Q_max(fov, 1.0f);
}

/* Moves the zoom toward (or back from) the target and returns the fov to
 * draw. The speed is fixed per weapon, so it takes PP_SCOPE_SECONDS from none
 * to the deepest step and every frame rate sees the same motion. */
static inline float
PP_ScopeUpdate(pp_scope_t *state, int gunindex, qboolean scope, qboolean held,
	int level, float base_fov, float seconds)
{
	float target = 0.0f;
	float deepest;
	float step;

	if (!state->valid || state->gunindex != gunindex)
	{
		state->log_mag = 0.0f;
	}
	state->valid = true;
	state->gunindex = gunindex;
	base_fov = PP_ScopeBaseFov(base_fov);

	if (held)
	{
		target = logf(PP_ScopeTargetMagnification(scope, level, base_fov));
	}
	deepest = logf(PP_ScopeTargetMagnification(scope, PP_SCOPE_LEVELS - 1, base_fov));
	step = deepest / PP_SCOPE_SECONDS * Q_clamp(isfinite(seconds) ? seconds : 0.0f, 0.0f, 0.1f);

	if (state->log_mag < target)
	{
		state->log_mag = Q_min(state->log_mag + step, target);
	}
	else if (state->log_mag > target)
	{
		state->log_mag = Q_max(state->log_mag - step, target);
	}

	return PP_ScopeFovForMagnification(base_fov, expf(state->log_mag));
}

/* The player's fov without any zoom: what the zoom works from. A server from
 * before the client-side zoom still narrows the fov it sends while the aim key
 * is down; zooming from that would zoom twice (the scope at about 40x) and
 * scale the look speed against the wrong fov. So while aiming, the fov from
 * before the key went down is kept, and only a wider one replaces it (the
 * player's fov setting went up). The first frames after letting go can still
 * catch an old server's fov on its way back up; a press then zooms from it. */
static inline float
PP_ScopePlainFov(float *plain, float fov, qboolean aiming)
{
	if (!aiming || !(*plain > 0.0f) || fov > *plain)
	{
		*plain = fov;
	}

	return *plain;
}

/* How far into the sights the view is, 0..1: the weaker scope step is the
 * whole way, so 2x and 5x both end with the scope fully up. */
static inline float
PP_ScopeProgress(const pp_scope_t *state)
{
	if (!state->valid || !isfinite(state->log_mag))
	{
		return 0.0f;
	}

	return Q_clamp(state->log_mag / logf(pp_scope_levels[0]), 0.0f, 1.0f);
}

/* The scope picture: black outside a circle that takes cl_scope_size percent
 * of the view's shorter side once the scope is up, and closes in like an iris as the
 * zoom comes on. */
#define PP_SCOPE_CIRCLE_PERCENT 65.0f /* default of cl_scope_size: as big as fits without covering the HUD */
#define PP_SCOPE_MODEL_HIDDEN_PROGRESS 0.35f /* the 3D scope tube is gone by then */

/* Radius in pixels of the circle left open, or 0 when the picture is not
 * drawn. At no progress it is past the corners, so nothing is covered. */
static inline float
PP_ScopeIrisRadius(float progress, int width, int height, float percent)
{
	float final_radius, corner_radius, closing;

	if (!(progress > 0.0f) || width <= 0 || height <= 0)
	{
		return 0.0f;
	}

	percent = isfinite(percent) ? Q_clamp(percent, 30.0f, 100.0f) : PP_SCOPE_CIRCLE_PERCENT;
	final_radius = 0.005f * percent * (float)Q_min(width, height);
	corner_radius = 0.5f * sqrtf((float)width * width + (float)height * height) + 1.0f;
	closing = 1.0f - Q_min(progress, 1.0f);
	return final_radius + (corner_radius - final_radius) * closing * closing;
}

/* Half the width of the open circle on a row dy pixels from its centre. */
static inline float
PP_ScopeRowHalfWidth(float radius, float dy)
{
	float d = radius * radius - dy * dy;

	return d > 0.0f ? sqrtf(d) : 0.0f;
}

#endif

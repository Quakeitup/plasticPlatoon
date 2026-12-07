#ifndef PP_JUMP_SOUND_H
#define PP_JUMP_SOUND_H

/* The jump grunt is a personal sound to oneself, not a beacon. The sample is
 * about 15 dB louder than a footstep (rms 0.24 against 0.04, peak 1.0 against
 * 0.41), so it plays at about footstep level, falls off faster than a footstep
 * (ATTN_IDLE) and at most once every few seconds. Where a player is should come
 * from footsteps and gunfire. */
#define PP_JUMP_VOLUME_DEFAULT 0.15f
#define PP_JUMP_INTERVAL_DEFAULT 1.5f

static inline float
PP_JumpSoundVolume(float configured)
{
	if (configured != configured) /* NaN */
	{
		return PP_JUMP_VOLUME_DEFAULT;
	}

	return configured < 0.0f ? 0.0f : (configured > 1.0f ? 1.0f : configured);
}

/* True when a jump may be heard now; moves the next time it may be. A zero or
 * negative interval means every jump. */
static inline int
PP_JumpSoundDue(float now, float *next_time, float interval)
{
	if (now < *next_time)
	{
		return 0;
	}

	*next_time = now + (interval > 0.0f ? interval : 0.0f);
	return 1;
}

#endif

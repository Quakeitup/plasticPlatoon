/* The jump grunt's policy: footstep-level volume and a minimum gap. */
#include <assert.h>
#include <math.h>
#include "../../src/game/header/pp_jump_sound.h"

int main(void)
{
    float next = 0.0f;

    /* Quiet by default: well under half of a full sound, and 0..1 limited. */
    assert(PP_JUMP_VOLUME_DEFAULT <= 0.2f);
    assert(PP_JumpSoundVolume(0.15f) == 0.15f);
    assert(PP_JumpSoundVolume(-1.0f) == 0.0f);
    assert(PP_JumpSoundVolume(7.0f) == 1.0f);
    assert(PP_JumpSoundVolume(NAN) == PP_JUMP_VOLUME_DEFAULT);

    /* The default level is at or below a footstep: the sample's rms is 0.24, a
     * footstep's 0.04, so 0.15 puts the grunt at 0.036. */
    assert(0.24f * PP_JUMP_VOLUME_DEFAULT <= 0.041f);

    /* One grunt per interval, however many jumps. */
    assert(PP_JumpSoundDue(10.0f, &next, 1.5f) && next == 11.5f);
    assert(!PP_JumpSoundDue(10.4f, &next, 1.5f));
    assert(!PP_JumpSoundDue(11.49f, &next, 1.5f) && next == 11.5f);
    assert(PP_JumpSoundDue(11.5f, &next, 1.5f) && next == 13.0f);
    /* A new map starts the clock at zero again: the first jump is heard. */
    next = 0.0f;
    assert(PP_JumpSoundDue(0.1f, &next, 1.5f));
    /* No interval means every jump; a negative one is no interval. */
    next = 0.0f;
    assert(PP_JumpSoundDue(5.0f, &next, 0.0f) && PP_JumpSoundDue(5.0f, &next, -3.0f));
    return 0;
}

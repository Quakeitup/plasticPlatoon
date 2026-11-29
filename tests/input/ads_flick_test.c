/* Exercise the actual SDL flick clock, without opening a controller/device. */
#include "../../src/client/input/sdl2.c"
#include <assert.h>

client_static_t cls;
client_state_t cl;
static float ads_scale, yaw;
static gamepad_motion_t motion;

static void begin(float angle, float scale)
{
    motion = (gamepad_motion_t){.target_angle = angle};
    ads_scale = scale;
    yaw = 0;
}

static void advance(int milliseconds)
{
    yaw += IN_AdvanceFlickStick(&motion, milliseconds * 0.001f, ads_scale);
}

int main(void)
{
    begin(180, 0.5f);
    advance(100);
    assert(motion.flick_progress < 1 && fabsf(yaw - 135) < 0.001f);
    advance(100);
    assert(motion.flick_progress == 1 && fabsf(yaw - 180) < 0.001f);
    begin(-180, 0.5f);
    for (int i = 0; i < 8; ++i) advance(25);
    assert(motion.flick_progress == 1 && fabsf(yaw + 180) < 0.001f);
    begin(90, 1);
    advance(100);
    assert(motion.flick_progress == 1 && yaw == 90);
    /* Entering ADS partway through a turn slows it without reversing it. */
    begin(180, 1);
    advance(50);
    ads_scale = 0.5f;
    advance(50);
    assert(yaw > 135 && yaw < 180);
    advance(50);
    assert(motion.flick_progress == 1 && yaw == 180);
    gamepad_motion_t guest = {.target_angle = -90};
    assert(IN_AdvanceFlickStick(&guest, 0.1f, 0.5f) < 0);
    assert(guest.flick_progress == 0.75f && motion.flick_progress == 1);
    puts("ADS flick-stick timing preserves 90/180 degree destinations passed");
    return 0;
}

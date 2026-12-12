/* Match the real client's precache list against the shipped feedback assets. */
#include "../../src/client/header/client.h"
#include "../../src/client/cl_feedback.h"
#include <assert.h>

static cvar_t enabled;

cvar_t *Cvar_Get(const char *name, const char *value, int flags)
{
	(void)name; (void)value; (void)flags;
	return &enabled;
}

struct image_s *Draw_FindPic(const char *name)
{
	assert(enabled.value);
	printf("baseq2/pics/%s\n", name);
	return NULL;
}

struct sfx_s *S_RegisterSound(const char *name)
{
	assert(enabled.value);
	printf("baseq2/sound/%s\n", name);
	return NULL;
}

int main(void)
{
	CL_Feedback_Init();
	/* Disabled feedback should add no textures or sounds at load time. */
	CL_Feedback_RegisterPics();
	CL_Feedback_RegisterSounds();
	enabled.value = 1;
	CL_Feedback_RegisterPics();
	CL_Feedback_RegisterSounds();
	return 0;
}

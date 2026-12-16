/* Decode the real fanfare with simulated output devices. The decoder
 * reaches EOF before the Quartermaster stops following the playback clock. */
#include <assert.h>
#include "../../src/client/sound/ogg.c"

client_state_t cl;
client_static_t cls;
sound_t sound;
sndstarted_t sound_started;
int paintedtime, s_rawend, active_buffers;
static int played;
static int result_stops;
void S_StopResultSounds(void) { ++result_stops; }
static cvar_t one = {.value = 1}, zero;

void Com_Printf(const char *fmt, ...) {}
void Cmd_RemoveCommand(const char *name) { abort(); }
const char *FS_NextPath(const char *prev) { return prev ? NULL : "baseq2"; }
int SDL_RawPlaybackFrame(void) { return played; }
qboolean AL_RawSamplesPlaying(void) { return played < s_rawend; }
float AL_RawPlaybackSeconds(void) { return (float)played / sound.speed; }
void AL_UnqueueRawSamples(void) { s_rawend = 0; }
void S_RawSamples(int samples, int rate, int width, int channels, const byte *data, float volume)
{
	sound.speed = rate;
	s_rawend += samples;
}

static void DecodeFanfare(void)
{
	played = s_rawend = 0;
	OGG_PlayTrack(PP_MISSION_COMPLETE_MUSIC, true, true);
	assert(ogg_status == PLAY);
	while (ogg_status == PLAY)
		OGG_Read();

	assert(ogg_status == STOP && s_rawend > sound.speed);
	played = sound.speed / 2;
	OGG_Stream();
	assert(OGG_MissionCompleteTime() == 500);
}

static void TestTeamAwards(const char *track)
{
	result_stops = 0;
	OGG_PlayTrack(track, true, true);
	assert(result_stops == 1);
	assert(ogg_status == PLAY && ogg_deathmatch && ogg_mission_active);
	assert(!strcmp(ogg_current_filename, track + strlen(PP_DM_MUSIC_PREFIX)));
	for (int i = 0; i < 1000 && ogg_mission_active; ++i)
		OGG_Read();
	assert(ogg_status == PLAY && !ogg_mission_active && !strcmp(ogg_current_filename, briefing_music));
	assert(s_rawend >= sound.speed * 11);
	OGG_PlayTrack(track, true, true); /* Refreshing map music must not replay the awards. */
	assert(result_stops == 1);
	assert(!strcmp(ogg_current_filename, briefing_music));
	OGG_Stop();
}

static void TestClock(sndstarted_t backend)
{
	sound_started = backend;
	TestTeamAwards(PP_DM_MUSIC_PREFIX PP_ROUND_LOST_MUSIC);
	TestTeamAwards(PP_DM_MUSIC_PREFIX PP_MISSION_COMPLETE_MUSIC);
	DecodeFanfare();
	played = s_rawend;
	OGG_Stream();
	assert(OGG_MissionCompleteTime() == -1);

	DecodeFanfare();
	OGG_PlayTrack("2", true, true);
	assert(ogg_status == PLAY && ogg_curfile == 2);
	assert(OGG_MissionCompleteTime() == -1);
	OGG_Stop();
}

int main(void)
{
	ogg_started = true;
	ogg_shuffle = ogg_pausewithgame = &zero;
	ogg_enabled = ogg_volume = &one;
	ogg_tracks[2] = "baseq2/music/briefing.ogg";
	ogg_maxfileindex = 2;
	TestClock(SS_SDL);
	TestClock(SS_OAL);
	puts("Mission complete music clock tests passed.");
	return 0;
}

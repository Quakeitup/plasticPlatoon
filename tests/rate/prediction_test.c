/* Exercise command replay and reconciliation independently of collision.
 * A test move advances one eighth-unit per millisecond. */
#include "../../src/client/cl_prediction.c"
#include <assert.h>

client_state_t cl;
client_static_t cls;
entity_state_t cl_parse_entities[MAX_PARSE_ENTITIES];
float pm_airaccelerate;
static cvar_t yes = {.value = 1}, no;
cvar_t *cl_predict = &yes, *cl_paused = &no, *cl_showmiss = &no;
void Com_Printf(const char *fmt, ...) { abort(); }
static qboolean expect_zombie;
static int mutation, ultimate;
void Pmove(pmove_t *pm)
{
	assert(pm->zombie == expect_zombie);
	if (expect_zombie)
		assert(pm->zombie_speed_percent == 140 && pm->zombie_jump_percent == 210);
	assert(pm->leap == !!(mutation & (1 << MUT_LEAP)));
	assert(pm->climbing_claw == (expect_zombie && ultimate != ZULT_MONSTROSITY && !(mutation & (1 << MUT_TENTACLES))));
	assert(pm->wings == (ultimate == ZULT_WINGS));
	assert(pm->monstrosity == (ultimate == ZULT_MONSTROSITY));
	pm->s.origin[0] += pm->cmd.msec;
}
int CM_HeadnodeForBox(vec3_t a, vec3_t b) { abort(); }
int CM_PointContents(vec3_t p, int head) { abort(); }
int CM_TransformedPointContents(vec3_t p, int head, vec3_t org, vec3_t ang) { abort(); }
trace_t CM_BoxTrace(const vec3_t start, const vec3_t end, const vec3_t mins,
	const vec3_t maxs, int head, int mask) { abort(); }
trace_t CM_TransformedBoxTrace(const vec3_t start, const vec3_t end,
	const vec3_t mins, const vec3_t maxs, int head, int mask,
	const vec3_t org, const vec3_t ang) { abort(); }

int main(void)
{
	cls.state = ca_active;
	cl.frame.valid = true;
	cl.serverframetime = 25;
	cl.frame.command_ack = 10;
	cls.netchan.incoming_acknowledged = 11; /* a reliable-only packet */
	cls.netchan.outgoing_sequence = 13;
	cl.cmds[11].msec = 16;
	cl.cmds[12].msec = 16;
	cl.cmds[13].msec = 8; /* still being built */
	CL_PredictMovement();
	assert(cl.predicted_origin[0] == 5);
	assert(cl.predicted_origins[11][0] == 16 && cl.predicted_sequences[11] == 11);
	/* Infection shares a stat slot with objectives from other modes. */
	cl.frame.playerstate.stats[STAT_OBJECTIVE_A + 1] = 1;
	CL_PredictMovement();
	cl.frame.playerstate.stats[STAT_MATCH_MODE] = MATCH_ZOMBIES;
	strcpy(cl.configstrings[CS_ZOMBIE_SPEED], "140");
	strcpy(cl.configstrings[CS_ZOMBIE_JUMP], "210");
	expect_zombie = true;
	CL_PredictMovement();
	cl.frame.playerstate.stats[STAT_DM_PERKS] = mutation = 1 << MUT_TENTACLES;
	CL_PredictMovement();
	cl.frame.playerstate.stats[STAT_DM_PERKS] = mutation = 1 << MUT_LEAP;
	cl.frame.playerstate.stats[STAT_DM_ULTIMATE] = ZULT_WINGS;
	cl.frame.playerstate.stats[STAT_DM_CHARGE] = 100;
	CL_PredictMovement();
	cl.frame.playerstate.stats[STAT_DM_CHARGE] = -30;
	ultimate = ZULT_WINGS;
	CL_PredictMovement();
	cl.frame.playerstate.stats[STAT_DM_ULTIMATE] = ultimate = ZULT_MONSTROSITY;
	CL_PredictMovement();
	mutation = ultimate = 0;
	cl.frame.playerstate.stats[STAT_OBJECTIVE_A + 1] = 0;
	expect_zombie = false;
	CL_PredictMovement();
	/* Snapshot finally arrives with a one-unit correction. */
	cls.realtime = 100;
	cl.frame.command_ack = 11;
	cl.frame.playerstate.pmove.origin[0] = 24;
	CL_CheckPredictionError();
	assert(cl.prediction_error[0] == 1 && cl.prediction_error_time == 100);
	CL_PredictMovement();
	assert(cl.predicted_origin[0] == 6);
	cls.realtime += 10;
	CL_CheckPredictionError();
	assert(cl.prediction_error[0] == 1 && cl.prediction_error_time == 100);
	/* Neither an old ring entry nor a teleport should pull the view. */
	cl.frame.command_ack += CMD_BACKUP;
	cl.frame.playerstate.pmove.origin[0] += 16;
	CL_CheckPredictionError();
	assert(cl.prediction_error[0] == 0);
	cl.frame.command_ack = 12;
	cl.frame.playerstate.pmove.origin[0] = 8000;
	cl.predicted_step = 12;
	CL_CheckPredictionError();
	assert(cl.prediction_error[0] == 0 && cl.predicted_step == 0);
	puts("Movement prediction: reliable-only ACKs, pending input, corrections and stale history passed");
	return 0;
}

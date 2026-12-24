/* Snapshot pacing and delta reconstruction with the production server,
 * message writer and netchan. Two visibility clusters replace the map. */
#include "../../src/server/sv_send.c"
#include <assert.h>

server_static_t svs;
server_t sv;
static client_t peer;
static edict_t edicts[16];
static gclient_t player;
static game_export_t game;
game_export_t *ge = &game;
static entity_state_t history[64];
static cvar_t slots = {.value = 1}, quiet;
extern cvar_t *showpackets;
cvar_t *maxclients = &slots;
int curtime;
static int packets, last_size;
static byte packet[MAX_MSGLEN];

void Com_Error(int code, const char *fmt, ...) { abort(); }
void Com_Printf(const char *fmt, ...) { assert(!"unexpected network warning"); }
void Com_DPrintf(const char *fmt, ...) {}
char *NET_AdrToString(netadr_t addr) { return "test"; }
void NET_SendPacket(netsrc_t sock, int length, void *data, netadr_t to)
{
	assert(sock == NS_SERVER && length <= MAX_MSGLEN);
	assert(length < MAX_MSGLEN || to.type == NA_LOOPBACK);
	packets++;
	last_size = length;
	memcpy(packet, data, length);
}

int CM_NumClusters(void) { return 2; }
int CM_PointLeafnum(vec3_t p) { return 0; }
int CM_LeafArea(int leaf) { return 0; }
int CM_LeafCluster(int leaf) { return leaf; }
int CM_WriteAreaBits(byte *buf, int area) { return 0; }
int CM_BoxLeafnums(vec3_t a, vec3_t b, int *list, int count, int *top)
{
	list[0] = a[0] > 64;
	return 1;
}
byte *CM_ClusterPVS(int cluster)
{
	static YQ2_ALIGNAS_TYPE(int32_t) byte bits[2][4] = {{1}, {2}};
	return bits[cluster];
}
byte *CM_ClusterPHS(int cluster) { return CM_ClusterPVS(cluster); }
qboolean CM_AreasConnected(int a, int b) { return a == b; }
qboolean CM_HeadnodeVisible(int headnode, byte *visbits) { return true; }
trace_t SV_Trace(vec3_t a, vec3_t mins, vec3_t maxs, vec3_t b, edict_t *pass, int mask)
{
	abort();
}

static void
Reset(void)
{
	memset(&sv, 0, sizeof(sv));
	memset(&svs, 0, sizeof(svs));
	memset(&peer, 0, sizeof(peer));
	memset(&player, 0, sizeof(player));
	memset(edicts, 0, sizeof(edicts));
	packets = 0;
	showpackets = &quiet;
	sv.fps = 40;
	sv.framenum = 1;
	svs.clients = &peer;
	svs.client_entities = history;
	svs.num_client_entities = ARRLEN(history);
	ge->edicts = edicts;
	ge->num_edicts = ARRLEN(edicts);
	ge->edict_size = sizeof(edict_t);
	for (int i = 1; i < ge->num_edicts; ++i)
	{
		edicts[i].s.number = i;
		edicts[i].num_clusters = 1;
	}
	edicts[1].client = &player;
	edicts[1].s.modelindex = 255;
	peer.frame_div = 1;
	Netchan_Setup(NS_SERVER, &peer.netchan, (netadr_t){.type = NA_IP}, 0);
	SZ_Init(&peer.datagram, peer.datagram_buf, sizeof(peer.datagram_buf));
}

static void
CheckDelta(entity_state_t *a, entity_state_t *b, qboolean force, int expected)
{
	sizebuf_t msg;
	byte data[64];
	SZ_Init(&msg, data, sizeof(data));
	MSG_WriteDeltaEntity(a, b, &msg, force, false);
	assert(msg.cursize == expected);
	assert(MSG_DeltaEntity_Size(a, b, force, false) == msg.cursize);
}

static void
TestDelta(void)
{
	entity_state_t a = {.number = 300}, b = a;
	CheckDelta(&a, &b, false, 0);
	CheckDelta(&a, &b, true, 4); /* forced wide ID still has a header */
	b.angles[1] = 1;
	b.origin[0] = -0.124f;
	CheckDelta(&a, &b, false, 0);
	b.origin[0] = -0.125f;
	CheckDelta(&a, &b, false, 6);
	b.angles[1] = 1.41f;
	CheckDelta(&a, &b, false, 7);

	Reset();
	SV_SendClientDatagram(&peer);
	peer.lastframe = sv.framenum++;
	SV_SendClientDatagram(&peer);
	int idle = last_size;
	assert(packet[idle - 3] == svc_packetentities);
	edicts[1].s.old_origin[0] = 15;
	peer.lastframe = sv.framenum++;
	SV_SendClientDatagram(&peer);
	assert(last_size > idle); /* actual previous player position retained */
}

static void
TestPacing(int fps)
{
	Reset();
	peer.frame_div = 40 / fps;
	peer.rate = 1000 * fps;
	for (int i = 1; i <= 600; ++i)
	{
		sv.framenum = i * peer.frame_div;
		if (SV_RateDrop(&peer))
		{
			/* A sustained ~1.5x load should skip isolated snapshots. */
			assert(peer.surpressCount == 1);
			continue;
		}
		peer.datagram.cursize = 1450;
		SV_SendClientDatagram(&peer);
		peer.lastframe = i;
	}
	assert(peer.net_bytes >= 599000 && peer.net_bytes < 602000);
	assert(peer.net_rate_dropped > 150);
	peer.netchan.remote_address.type = NA_LOOPBACK;
	peer.rate_debt = 1000000;
	assert(!SV_RateDrop(&peer));
}

static void
TestPacketSpace(void)
{
	Reset();
	peer.datagram.cursize = peer.datagram.maxsize;
	SV_SendClientDatagram(&peer);
	assert(peer.net_datagram_dropped == 1 && !peer.net_overflowed);
	assert(packets == 1 && packet[8] == svc_frame);
	int base_size = last_size;
	peer.netchan.message.cursize = peer.netchan.message.maxsize;
	SV_SendClientDatagram(&peer);
	assert(packets == 3 && packet[8] == svc_frame);
	peer.netchan.incoming_acknowledged = peer.netchan.last_reliable_sequence + 1;
	SV_SendClientDatagram(&peer);
	assert(packets == 5 && packet[8] == svc_frame);

	/* UDP must stop one byte before the receive buffer fills. The
	 * primary and split-screen loopback queues accept the full size. */
	Reset();
	peer.datagram.cursize = MAX_MSGLEN - base_size - 1;
	SV_SendClientDatagram(&peer);
	assert(last_size == MAX_MSGLEN - 1 && !peer.net_datagram_dropped);
	peer.datagram.cursize = MAX_MSGLEN - base_size;
	SV_SendClientDatagram(&peer);
	assert(last_size == base_size && peer.net_datagram_dropped == 1);
	peer.netchan.remote_address.type = NA_LOOPBACK;
	peer.datagram.cursize = MAX_MSGLEN - base_size;
	SV_SendClientDatagram(&peer);
	assert(last_size == MAX_MSGLEN && peer.net_datagram_dropped == 1);
}

static void
TestTruncation(void)
{
	sizebuf_t tiny;
	byte data[64];
	Reset();
	/* Cross the old signed limit and a physical ring boundary in the same
	 * snapshot. Truncated deltas must still copy the correct old suffix. */
	svs.next_client_entities = INT32_MAX;
	edicts[3].s.modelindex = 27;
	edicts[3].s.event = EV_FOOTSTEP;
	SV_SendClientDatagram(&peer);
	assert(svs.next_client_entities == (int64_t)INT32_MAX + 2);
	peer.lastframe = sv.framenum++;
	edicts[3].svflags = SVF_NOCLIENT;
	SV_BuildClientFrame(&peer);
	SZ_Init(&tiny, data, sizeof(data));
	SV_WriteFrameToClient(&peer, &tiny);
	assert(sv_snapshot_truncated && peer.frames[2].num_entities == 2);
	entity_state_t *tail = &history[(svs.next_client_entities - 1) % ARRLEN(history)];
	assert(tail->number == 3 && !tail->event);
	peer.lastframe = sv.framenum++;
	SV_SendClientDatagram(&peer);
	assert(packet[last_size - 4] == U_REMOVE && packet[last_size - 3] == 3);
}

static void
TestSkippedFrame(void)
{
	Reset();
	peer.rate = 40000;
	peer.rate_debt = 50000;
	assert(SV_RateDrop(&peer));
	sv.event_frame[1] = sv.framenum++;
	sv.event_value[1] = EV_FOOTSTEP;
	assert(!SV_RateDrop(&peer));
	SV_SendClientDatagram(&peer);
	assert(peer.net_events == 1 && !peer.surpressCount);
	peer.lastframe = sv.framenum++;
	/* Simulate faster peers consuming the shared history. An expired
	 * baseline requires a full snapshot, even if the frame is recent. */
	svs.next_client_entities += svs.num_client_entities;
	SV_SendClientDatagram(&peer);
	assert(peer.net_events == 1);
	sizebuf_t msg;
	SZ_Init(&msg, packet + 8, last_size - 8);
	msg.cursize = msg.maxsize;
	assert(MSG_ReadByte(&msg) == svc_frame);
	assert(MSG_ReadLong(&msg) == sv.framenum);
	assert(MSG_ReadLong(&msg) == -1);
}

static void
TestPilotVisibility(void)
{
	Reset();
	edicts[1].svflags = SVF_NOCLIENT;
	edicts[1].s.origin[0] = 184;
	player.ps.pmove.pm_type = PM_FREEZE;
	player.ps.stats[STAT_LAYOUTS] = LAYOUT_HELICOPTER_PILOT;
	edicts[2].s.modelindex = edicts[3].s.modelindex = 1;
	edicts[3].clusternums[0] = 1;
	SV_SendClientDatagram(&peer);
	assert(peer.frames[1].num_entities == 2); /* Camera and hull clusters. */

	/* A spectator inherits HUD bits but sees only the camera cluster.
	 * The pilot's extra visibility must not persist between snapshots. */
	peer.lastframe = sv.framenum++;
	player.ps.stats[STAT_SPECTATOR] = SPECTATOR_STANDARD;
	SV_SendClientDatagram(&peer);
	assert(peer.frames[2].num_entities == 1);
	assert(history[peer.frames[2].first_entity].number == 2);
}

static void
CheckSenses(int target, qboolean highlighted)
{
	SV_SendClientDatagram(&peer);
	client_frame_t *frame = &peer.frames[sv.framenum & UPDATE_MASK];
	assert(frame->num_entities == (target ? 2 : 1));
	if (target)
	{
		const entity_state_t *state = &history[(frame->first_entity + 1) % ARRLEN(history)];
		assert(state->number == target);
		assert(!!(state->renderfx & RF_PP_SURVIVOR) == highlighted);
	}
	peer.lastframe = sv.framenum++;
}

static void
TestUnnaturalSenses(void)
{
	Reset();
	slots.value = 2;
	gclient_t survivor = {0};
	edicts[1].s.renderfx = RF_PP_INFECTED;
	edicts[2].client = &survivor;
	edicts[2].s.modelindex = 255;
	edicts[2].s.renderfx = RF_PP_SURVIVOR;
	edicts[3].s.modelindex = 12;
	edicts[2].clusternums[0] = edicts[3].clusternums[0] = 1;
	short *stats = player.ps.stats;
	stats[STAT_MATCH_MODE] = MATCH_ZOMBIES;
	stats[STAT_OBJECTIVE] = ROUND_LIVE;
	stats[STAT_HEALTH] = 125;
	stats[STAT_OBJECTIVE_A+1] = 1;
	CheckSenses(0, false);
	stats[STAT_DM_PERKS] = 1 << MUT_UNNATURAL_SENSES;
	CheckSenses(2, true); /* Only the survivor, never the neighboring prop. */
	edicts[2].areanum = 1;
	CheckSenses(2, true); /* Closed door. */
	stats[STAT_HEALTH] = 0;
	CheckSenses(0, false);
	stats[STAT_HEALTH] = 125;
	stats[STAT_CHASE] = 1;
	CheckSenses(0, false);
	stats[STAT_CHASE] = 0;
	stats[STAT_SPECTATOR] = SPECTATOR_STANDARD;
	CheckSenses(0, false);
	stats[STAT_SPECTATOR] = 0;
	stats[STAT_OBJECTIVE_A+1] = 0;
	CheckSenses(0, false);
	stats[STAT_OBJECTIVE_A+1] = 1;
	stats[STAT_OBJECTIVE] = ROUND_OVER;
	CheckSenses(0, false);
	stats[STAT_OBJECTIVE] = ROUND_LIVE;
	edicts[2].s.renderfx = RF_PP_INFECTED;
	CheckSenses(0, false);
	edicts[2].s.renderfx = RF_PP_SURVIVOR;
	edicts[2].svflags = SVF_NOCLIENT;
	CheckSenses(0, false);
	edicts[3].s.renderfx = RF_PP_PLAYER_COLOR;
	edicts[3].s.skinnum = 1;
	survivor.ps.pmove.pm_type = PM_FREEZE;
	survivor.ps.stats[STAT_LAYOUTS] = LAYOUT_HELICOPTER_PILOT;
	CheckSenses(3, true);
	assert(edicts[3].s.renderfx == RF_PP_PLAYER_COLOR);
	survivor.ps.pmove.pm_type = PM_VEHICLE;
	CheckSenses(3, true);
	edicts[2].svflags = 0;
	edicts[2].areanum = edicts[2].clusternums[0] = 0;
	stats[STAT_DM_PERKS] = 0;
	CheckSenses(2, false); /* Ordinary visibility restored without a private tag. */
	assert(edicts[2].s.renderfx == RF_PP_SURVIVOR);
	slots.value = 1;
}

static void
TestCampaignThermal(void)
{
	Reset();
	short *stats = player.ps.stats;
	stats[STAT_HEALTH] = 80;
	edict_t *npc = &edicts[2];
	npc->s.modelindex = 12;
	npc->s.renderfx = RF_PP_ENEMY_COLOR;
	npc->svflags = SVF_MONSTER | SVF_THERMAL_TARGET;
	npc->s.origin[0] = 257;
	npc->areanum = npc->clusternums[0] = 1;
	stats[STAT_CAMPAIGN_THERMAL] = 1;
	CheckSenses(0, false);
	npc->s.origin[0] = 256;
	CheckSenses(2, true);
	assert(npc->s.renderfx == RF_PP_ENEMY_COLOR); /* Private snapshot only. */
	npc->s.origin[0] = 512;
	stats[STAT_CAMPAIGN_THERMAL] = 2;
	CheckSenses(0, false);
	stats[STAT_CAMPAIGN_THERMAL] = 3;
	CheckSenses(2, true);
	stats[STAT_LAYOUTS] = LAYOUT_DEATHMATCH; /* The same word is a team score. */
	CheckSenses(0, false);
	stats[STAT_LAYOUTS] = 0;
	stats[STAT_CHASE] = 2;
	CheckSenses(0, false);
	stats[STAT_CHASE] = 0;
	npc->svflags |= SVF_NOCLIENT;
	CheckSenses(0, false);
	npc->svflags = SVF_MONSTER | SVF_DEADMONSTER | SVF_THERMAL_TARGET;
	CheckSenses(0, false);
	npc->svflags = SVF_MONSTER;
	CheckSenses(0, false);
	npc->areanum = npc->clusternums[0] = 0;
	CheckSenses(2, false);

	/* A crowded encounter behind a closed door has a fixed snapshot budget.
	 * Releasing aim must drop all the extra entities on the next frame. */
	for (int i = 2; i < ge->num_edicts; ++i)
	{
		edicts[i].s.modelindex = 12;
		edicts[i].s.renderfx = RF_PP_ENEMY_COLOR;
		edicts[i].svflags = SVF_MONSTER | SVF_THERMAL_TARGET;
		edicts[i].areanum = edicts[i].clusternums[0] = 1;
		edicts[i].s.origin[0] = 128 + i;
	}
	SV_SendClientDatagram(&peer);
	assert(peer.frames[sv.framenum & UPDATE_MASK].num_entities == 1 + 12);
	assert(!sv_snapshot_truncated);
	peer.lastframe = sv.framenum++;
	stats[STAT_CAMPAIGN_THERMAL] = 0;
	CheckSenses(0, false);
}

int main(void)
{
	TestDelta();
	TestPacing(10);
	TestPacing(20);
	TestPacing(40);
	TestPacketSpace();
	TestTruncation();
	TestSkippedFrame();
	TestPilotVisibility();
	TestUnnaturalSenses();
	TestCampaignThermal();
	puts("Server snapshots: wire deltas, rate pacing, reliable bursts and truncation passed");
	return 0;
}

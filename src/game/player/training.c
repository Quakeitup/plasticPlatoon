/* Green Army base. Stations own their display and target, players own their
 * menus, loaned equipment and timers. Time is measured in 10 Hz game steps. */
#include "../header/local.h"
#include "../../common/header/pp_localfile.h"
#include <limits.h>

#define RANGE_FANFARE "briefing/range_award.wav"
static const char *const tiers[] = {"EASY", "MEDIUM", "HARD"};
static const char *const medals[] = {"BRONZE", "SILVER", "GOLD"};
enum { GOLD_MEDAL = 2, GOLD_SCORE = 850, GOLD_SPRUES = 25 };

typedef struct
{
	int score, ticks;
	char name[16];
} record_t;

typedef struct
{
	int count, seconds;
	const char *drill;
} drill_t;

static drill_t
Drill(const gitem_t *item, int tier)
{
	static const char *const standard[] = {"Sight picture", "Cross traffic", "Flip & weave"};
	static const char *const burst[] = {"Burst ladder", "Rail sweep", "Ricochet"};
	static const char *const spread[] = {"Scatter line", "Pop ups", "Double take"};
	static const char *const rockets[] = {"Impact zone", "Flyby", "Eclipse"};
	static const char *const flame[] = {"Kindling", "Fuse trail", "Wildfire"};
	static const char *const lob[] = {"Arc shots", "Side pockets", "Over the wall"};
	static const char *const ambush[] = {"Plant a mine", "Patrol route", "Intercept"};
	static const char *const strike[] = {"Mark ground", "Lead the drop", "Convoy"};
	static const char *const scope[] = {"Long watch", "Skyline", "Blink"};
	static const char *const knife[] = {"First cut", "Footwork", "Parry window"};

	switch (item->weapmodel)
	{
		case WEAP_GRENADELAUNCHER:
		case WEAP_GRENADES:
			return (drill_t){3+tier, 52-5*tier, lob[tier]};
		case WEAP_BFG:
			return (drill_t){3+tier, 55-5*tier, strike[tier]};
		case WEAP_RAILGUN:
			return (drill_t){3+tier, 42-4*tier, scope[tier]};
		case WEAP_KNIFE:
			return (drill_t){5+tier, 24-3*tier, knife[tier]};
		case WEAP_MACHINEGUN:
		case WEAP_SMG:
		case WEAP_CHAINGUN:
			return (drill_t){8+3*tier, 32-4*tier, burst[tier]};
		case WEAP_HYPERBLASTER:
			return (drill_t){7+2*tier, 34-4*tier, flame[tier]};
		case WEAP_SUPERSHOTGUN:
		case WEAP_SHOTGUN:
		case WEAP_THUNDERHEAD:
			return (drill_t){4+tier, 32-4*tier, spread[tier]};
		case WEAP_ROCKETLAUNCHER:
			return (drill_t){4+tier, 42-4*tier, rockets[tier]};
		default:
			if (item->tag == AMMO_PROX_MINES)
				return (drill_t){3+tier, 52-5*tier, ambush[tier]};
			break;
	}
	return (drill_t){4+tier, 32-4*tier, standard[tier]};
}

static int
Medal(int score)
{
	return score >= GOLD_SCORE ? GOLD_MEDAL : score >= 670 ? 1 : 0;
}

static int
BestMedal(byte earned)
{
	for (int medal = GOLD_MEDAL; medal >= 0; --medal)
		if (earned & (1 << medal))
			return medal;
	return -1;
}

/* Bay numbers match the signs in tools/maps/green_base.py. Only the loan
 * at a training station is gated. Field pickups and the shop are independent. */
static const char *const range_groups[] = {
	"Pistol, Knife or Shotgun", "Bays 03 / 05 / 06", "Bays 07 to 10", "Bays 11 to 15"
};

static int
RangeGroup(const gitem_t *item)
{
	switch (item->weapmodel)
	{
		case WEAP_BLASTER:
		case WEAP_KNIFE:
		case WEAP_SHOTGUN:
			return 0;
		case WEAP_SMG:
		case WEAP_MACHINEGUN:
		case WEAP_SUPERSHOTGUN:
			return 1;
		case WEAP_CHAINGUN:
		case WEAP_THUNDERHEAD:
		case WEAP_HYPERBLASTER:
			return 2;
		case WEAP_GRENADELAUNCHER:
		case WEAP_GRENADES:
		case WEAP_RAILGUN:
		case WEAP_BFG:
		case WEAP_ROCKETLAUNCHER:
			return 3;
		default:
			return item->tag == AMMO_PROX_MINES ? 2 : -1;
	}
}

/* Read personal campaign medals, never the host's record board. A second
 * gold in the same group does not bypass the next group. */
static int
OpenGroup(const gclient_t *cl)
{
	unsigned int gold = 0;
	for (int i = 1; i < game.num_items; ++i)
	{
		const byte *earned = cl->range_progress.earned[i];
		if ((earned[0] | earned[1] | earned[2]) & (1 << GOLD_MEDAL))
		{
			int group = RangeGroup(&itemlist[i]);
			if (group >= 0)
				gold |= 1u << group;
		}
	}
	int group = 0;
	while (group + 1 < ARRLEN(range_groups) && (gold & (1u << group)))
		++group;
	return group;
}

static void
CleanName(char *name)
{
	for (; *name; ++name)
		if (*name < 32 || *name > 126 || *name == '"' || *name == '\\')
			*name = '_';
}

/* Only item table classnames reach the filesystem. Share records across
 * campaign saves on this host, keeping a separate podium for each tier. */
static qboolean
Records(base_session_t *b, record_t records[3], const record_t *update)
{
	char dir[MAX_OSPATH+16], path[MAX_OSPATH+96], tmp[MAX_OSPATH+104];
	const char *root = gi.cvar("fs_writedir", "", CVAR_NOSET)->string;
	snprintf(dir, sizeof(dir), "%s/progression", root && *root ? root : "baseq2");
	snprintf(path, sizeof(path), "%s/range-%s.txt", dir, b->item->classname);
	FILE *file = fopen(path, "r");
	memset(records, 0, sizeof(record_t)*3);
	if (file)
	{
		char line[96];
		for (int i = 0; i < 3 && fgets(line, sizeof(line), file); ++i)
		{
			record_t r;
			if (sscanf(line, "%5d %5d %15[^\n]", &r.score, &r.ticks, r.name) == 3 &&
				r.score > 0 && r.score <= 1000 && r.ticks > 0 && r.ticks <= 600)
			{
				CleanName(r.name);
				records[i] = r;
			}
		}
		fclose(file);
	}
	if (!update)
		return false;
	record_t *best = &records[b->difficulty];
	if (best->score > update->score || (best->score == update->score && best->ticks <= update->ticks))
		return false;
	*best = *update;
	snprintf(tmp, sizeof(tmp), "%s.tmp", path);
	if (PP_MakeDir(dir) && (file = fopen(tmp, "w")))
	{
		for (int i = 0; i < 3; ++i)
			fprintf(file, "%d %d %s\n", records[i].score, records[i].ticks, records[i].name);
		if (PP_CommitFile(file, tmp, path))
			return true;
	}
	gi.dprintf("Could not save range record to %s\n", path);
	return false;
}

static void
Layout(edict_t *player, char *text, qboolean reliable)
{
	gi.WriteByte(svc_layout);
	gi.WriteString(text);
	gi.unicast(player, reliable);
}

static void
Menu(edict_t *player)
{
	base_session_t *b = &player->client->base;
	record_t records[3];
	char layout[768], top[80] = "No qualifying runs yet", detail[80] = "";
	int winner = 0;
	Records(b, records, NULL);
	for (int i = 1; i < 3; ++i)
		if (records[i].score > records[winner].score ||
			(records[i].score == records[winner].score && records[i].ticks < records[winner].ticks))
			winner = i;
	record_t *r = &records[winner];
	if (r->score)
	{
		Com_sprintf(top, sizeof(top), "%s   /   %s", r->name, tiers[winner]);
		Com_sprintf(detail, sizeof(detail), "%s    %d PTS    %.1fs", medals[Medal(r->score)], r->score, r->ticks*.1);
	}
	Com_sprintf(layout, sizeof(layout), "range %d \"%s\" \"%s\" \"%s\" ", b->difficulty,
		b->item->pickup_name, top, detail);
	for (int i = 0; i < 3; ++i)
	{
		drill_t d = Drill(b->item, i);
		Q_strlcat(layout, va("\"%-6s %-14s %2d HIT %2ds\" ", tiers[i], d.drill, d.count, d.seconds), sizeof(layout));
	}
	r = &records[b->difficulty];
	Q_strlcat(layout, r->score ? va("\"%s  %s  %d  %.1fs\" ", r->name, medals[Medal(r->score)], r->score, r->ticks*.1) :
		"\"Set the first score\" ", sizeof(layout));
	Q_strlcat(layout, va("\"%s\"", b->result[0] ? b->result : "Silver 670   /   Gold 850"), sizeof(layout));
	const byte *earned = player->client->range_progress.earned[ITEM_INDEX(b->item)];
	int best = BestMedal(earned[b->difficulty]);
	Q_strlcat(layout, va(" \"YOUR BEST  %-6s    ", best < 0 ? "NONE" : medals[best]), sizeof(layout));
	Q_strlcat(layout, best == GOLD_MEDAL ? "GOLD CLAIMED\"" : va("GOLD +%d SPRUES\"", GOLD_SPRUES), sizeof(layout));
	for (int i = 0; i < 3; ++i)
		Q_strlcat(layout, va(" %d", BestMedal(earned[i])), sizeof(layout));
	Layout(player, layout, true);
}

static int
Direction(const edict_t *station)
{
	return station->s.angles[YAW] == 0 ? 1 : -1;
}

static void
Mark(const edict_t *station, vec3_t pos)
{
	VectorCopy(station->s.origin, pos);
	pos[0] -= Direction(station)*80;
	pos[2] = 25; /* Clear the floor for the stationary occupancy trace. */
}

static void
Position(edict_t *station, const base_session_t *b)
{
	edict_t *plate = station->target_ent;
	int side = Direction(station);
	int tier = b ? b->difficulty : 0;
	int n = b ? b->hits : 0;
	int age = b ? Q_max(0, level.framenum - b->wave_start) : 0;
	float t = age*.1f;
	float phase = n*2.4f;
	float x = n ? 74*sinf(phase) : 0;
	float z = 48 + (n%3)*16;
	float depth = station->count*(.46f + .17f*tier + .075f*(n%3));
	float yaw = side > 0 ? 0 : 180;
	qboolean exposed = true;

	if (b)
	{
		int model = b->item->weapmodel;
		qboolean mine = b->item->tag == AMMO_PROX_MINES;
		qboolean knife = model == WEAP_KNIFE;
		qboolean lob = model == WEAP_GRENADELAUNCHER || model == WEAP_GRENADES;
		qboolean mortar = model == WEAP_BFG;
		if (tier)
		{
			x = 94*sinf(phase + t*(tier == 1 ? 1.35f : 2.1f));
			z = 64 + 28*sinf(phase + t*(tier == 1 ? .8f : 2.9f));
		}
		/* Distinct tracks for the rapid-fire, spread and projectile bays. */
		if (tier && (model == WEAP_MACHINEGUN || model == WEAP_SMG || model == WEAP_CHAINGUN))
		{
			float pace = model == WEAP_SMG ? 1.6f : model == WEAP_MACHINEGUN ? 1.25f : 1.f;
			x = 62*asinf(sinf(phase + pace*t*(tier == 2 ? 2 : 1)));
			z = tier == 1 ? 42 + (n%3)*20 : 60 + 30*cosf(phase + 3*t);
		}
		if (tier && (model == WEAP_SHOTGUN || model == WEAP_SUPERSHOTGUN || model == WEAP_THUNDERHEAD))
		{
			x = (n%2 ? -1 : 1)*(tier == 1 ? 54 : 62 + 20*sinf(t*3));
			z = 30 + 68*fabsf(sinf(t*(tier == 1 ? 1.65f : 2.55f)));
		}
		if (tier && model == WEAP_ROCKETLAUNCHER)
		{
			x = 90*sinf(phase + t*.86f);
			z = 58 + 24*cosf(phase + t*.86f);
			depth = station->count*(.68f + .25f*cosf(t*.9f));
		}
		if (knife)
		{
			depth = 52 + 6*tier;
			x *= .29f;
			z = 47 + (z-55)*.46f;
		}
		if (model == WEAP_RAILGUN)
			depth = station->count*(.65f + .11f*tier + .06f*(n%3));
		if (model == WEAP_HYPERBLASTER)
		{
			z = 36 + (z-36)*.45f;
			if (tier)
				depth = 134 + 55*sinf(t*1.7f + phase);
		}
		if (mine || mortar)
		{
			z = 27;
			if (mine)
				depth = station->count * (tier ? .78f : .95f - .05f*(n%3));
			if (tier)
				x = 88*sinf(t*(tier == 1 ? .42f : .76f) + phase);
			if (tier == 2)
				depth = station->count*(.77f + .18f*sinf(t*.7f + phase));
		}
		else if (lob)
		{
			depth = station->count*(tier == 2 ? .95f : .49f);
			z = tier == 2 ? 35 : 52;
			if (tier == 1)
				x = (n%2 ? -1 : 1)*(82 + 22*sinf(t*2));
			if (tier == 2)
				x = 30*sinf(t + phase);
		}
		else if (tier == 2)
		{
			/* Quarter turns over two frames. The blank reverse cannot score. */
			int open = model == WEAP_RAILGUN ? 20 : model == WEAP_ROCKETLAUNCHER ? 24 : 15;
			int cycle = age % (open+11);
			exposed = cycle >= 2 && cycle < open;
			if (!exposed)
				yaw += (cycle == 1 || cycle == open) ? 90 : 180;
		}
	}
	Mark(station, plate->s.origin);
	plate->s.origin[0] += side*x;
	plate->s.origin[1] += side*depth;
	plate->s.origin[2] = z;
	plate->s.angles[YAW] = yaw;
	plate->solid = b && exposed ? SOLID_BBOX : SOLID_NOT;
	plate->takedamage = b && exposed ? DAMAGE_YES : DAMAGE_NO;
	gi.linkentity(plate);
}

void
SP_misc_base_station(edict_t *station)
{
	if (!station->message)
		return; /* The chest itself is solid map geometry. */
	gitem_t *item = FindItemByClassname(station->message);
	if (!item || !item->world_model || station->count <= 0 ||
		(!(item->flags & IT_WEAPON) && item->tag != AMMO_PROX_MINES && item->tag != AMMO_GRENADES))
	{
		G_FreeEdict(station);
		return;
	}
	PrecacheItem(item);
	gi.soundindex(RANGE_FANFARE);
	station->s.modelindex = gi.modelindex(item->world_model);
	station->s.renderfx = RF_FULLBRIGHT;
	/* Some pickup origins sit under the tabletop. Include the visible
	 * mesh when the server determines which leaves see this display. */
	VectorSet(station->mins, -46, -20, -15);
	VectorSet(station->maxs, 46, 20, 38);
	gi.linkentity(station);
	edict_t *plate = station->target_ent = G_Spawn();
	int radius = item->weapmodel == WEAP_KNIFE ? 13 : 24;
	plate->classname = "base_target";
	plate->health = 1;
	plate->s.modelindex = gi.modelindex(radius == 13 ?
		"models/briefing/range/pad.md2" : "models/briefing/range/plate.md2");
	plate->s.renderfx = RF_FULLBRIGHT;
	VectorSet(plate->mins, -radius, -2, -radius);
	VectorSet(plate->maxs, radius, 2, radius);
	Position(station, NULL);
	VectorCopy(plate->s.origin, plate->s.old_origin);
}

static void
ReturnLoan(edict_t *player)
{
	gclient_t *cl = player->client;
	base_session_t *b = &cl->base;
	for (int i = game.maxclients+1; i < globals.num_edicts; ++i)
	{
		edict_t *e = &g_edicts[i];
		if (!e->inuse || e->owner != player || !e->classname)
			continue;
		if (!strcmp(e->classname, "grenade") || !strcmp(e->classname, "hgrenade") ||
			!strcmp(e->classname, "rocket") || !strcmp(e->classname, "flame") ||
			!strcmp(e->classname, "proximity_mine") || !strcmp(e->classname, "mortar") ||
			!strcmp(e->classname, "mortar_launch"))
			G_FreeEdict(e);
	}
	Position(b->station, NULL);
	cl->ps.pmove.pm_flags &= ~PMF_NO_PREDICTION;
	cl->weapon_sound = 0;
	cl->buttons &= ~BUTTON_ATTACK;
	cl->latched_buttons = 0;
	memcpy(cl->pers.inventory, b->inventory, sizeof(b->inventory));
	cl->newweapon = b->weapon;
	ChangeWeapon(player);
	cl->pers.lastweapon = b->lastweapon;
	cl->weapon_state = b->weapon_state;
	ClientUpdateWeaponFov(cl);
}

void
Base_Close(edict_t *player)
{
	gclient_t *cl = player->client;
	if (cl->base.mode == BASE_RUN)
		ReturnLoan(player);
	if (cl->base.mode != BASE_IDLE)
	{
		cl->ps.pmove.pm_type = PM_NORMAL;
		cl->latched_buttons = 0;
	}
	memset(&cl->base, 0, sizeof(cl->base));
}

void
Base_CloseAll(void)
{
	for (int i = 1; i <= game.maxclients; ++i)
		if (g_edicts[i].inuse && g_edicts[i].client)
			Base_Close(&g_edicts[i]);
}

static void
Start(edict_t *player)
{
	gclient_t *cl = player->client;
	base_session_t *b = &cl->base;
	if (b->mode != BASE_MENU || !b->item || RangeGroup(b->item) > OpenGroup(cl))
		return;
	vec3_t mark, angles = {0,0,0};
	for (int i = 1; i <= game.maxclients; ++i)
	{
		edict_t *other = &g_edicts[i];
		if (other->inuse && other->client && other->client->base.mode == BASE_RUN &&
			other->client->base.station == b->station)
		{
			Q_strlcpy(b->result, "Bay in use", sizeof(b->result));
			Menu(player);
			return;
		}
	}
	Mark(b->station, mark);
	trace_t tr = gi.trace(mark, player->mins, player->maxs, mark, player, MASK_PLAYERSOLID);
	if (tr.startsolid || tr.allsolid)
	{
		Q_strlcpy(b->result, "Firing mark occupied", sizeof(b->result));
		Menu(player);
		return;
	}
	drill_t d = Drill(b->item, b->difficulty);
	b->mode = BASE_RUN;
	b->goal = d.count;
	b->limit = d.seconds*10;
	b->wave_start = b->start = level.framenum + 20;
	b->hits = b->shots = b->points = b->last_points = b->feedback_until = 0;
	b->weapon = cl->pers.weapon;
	b->lastweapon = cl->pers.lastweapon;
	b->weapon_state = cl->weapon_state;
	memcpy(b->inventory, cl->pers.inventory, sizeof(b->inventory));
	memset(&cl->weapon_state, 0, sizeof(cl->weapon_state));
	cl->pers.inventory[ITEM_INDEX(b->item)] = 1;
	if (b->item->flags & IT_AMMO)
	{
		cl->weapon_state.selected_throwable = b->item->tag == AMMO_PROX_MINES ?
			AMMO_THROWABLE_MINE : AMMO_THROWABLE_GRENADE;
		cl->pers.inventory[ITEM_INDEX(b->item)] = 99;
		cl->newweapon = NULL;
	}
	else
	{
		cl->newweapon = b->item;
		if (b->item->ammo)
			cl->pers.inventory[ITEM_INDEX(FindItem(b->item->ammo))] = 999;
	}
	ChangeWeapon(player);
	angles[YAW] = Direction(b->station)*90;
	VectorClear(player->velocity);
	VectorCopy(mark, player->s.origin);
	VectorCopy(mark, player->s.old_origin);
	VectorCopy(angles, cl->v_angle);
	VectorCopy(angles, cl->ps.viewangles);
	for (int i = 0; i < 3; ++i)
	{
		cl->ps.pmove.origin[i] = mark[i]*8;
		cl->ps.pmove.velocity[i] = 0;
		cl->ps.pmove.delta_angles[i] = ANGLE2SHORT(angles[i] - cl->resp.cmd_angles[i]);
	}
	cl->ps.pmove.pm_flags |= PMF_NO_PREDICTION;
	cl->ps.pmove.pm_type = PM_NORMAL;
	gi.linkentity(player);
	Position(b->station, b);
}

void
Base_Navigate(edict_t *player, const char *action)
{
	base_session_t *b = &player->client->base;
	if (!strcmp(action, "close") || !strcmp(action, "spawn") || !strcmp(action, "ready"))
	{
		Base_Close(player);
		return;
	}
	if (b->showing_award)
	{
		if (!strcmp(action, "select"))
		{
			b->showing_award = false;
			b->input = ~0;
			Menu(player);
		}
		return;
	}
	if (!strcmp(action, "select"))
	{
		Start(player);
		return;
	}
	int previous = b->difficulty;
	if (!strcmp(action, "prev") || !strcmp(action, "up"))
		b->difficulty = (b->difficulty+2)%3;
	else if (!strcmp(action, "next") || !strcmp(action, "down"))
		b->difficulty = (b->difficulty+1)%3;
	else if (action[0] >= '1' && action[0] <= '3' && !action[1])
		b->difficulty = action[0]-'1';
	else
		return;
	if (previous != b->difficulty)
		b->result[0] = '\0';
	Menu(player);
}

static edict_t *
Nearby(edict_t *player)
{
	edict_t *station = NULL, *best = NULL;
	float nearest = 96;
	while ((station = G_Find(station, FOFS(classname), "misc_base_station")))
	{
		vec3_t delta;
		VectorSubtract(station->s.origin, player->s.origin, delta);
		float distance = VectorLength(delta);
		if (distance < nearest)
		{
			nearest = distance;
			best = station;
		}
	}
	return best;
}

static qboolean
AtBase(void)
{
	return !deathmatch->value && !Q_stricmp(level.mapname, BASE_MAP);
}

/* The $debrief entry in the map command survives autosaves and co-op
 * restarts. Reuse the four bunks and open Deploy on the arrival relay. */
void
Base_Init(void)
{
	if (!AtBase() || Q_stricmp(game.spawnpoint, "debrief"))
		return;
	for (int i = game.maxclients + 1; i < globals.num_edicts; ++i)
	{
		edict_t *e = &g_edicts[i];
		if (!e->inuse || !e->classname)
			continue;
		if (!strcmp(e->classname, "info_player_start") || !strcmp(e->classname, "info_player_coop"))
			e->targetname = game.spawnpoint;
		else if (e->target && !strcmp(e->target, "briefing_start"))
			G_FreeEdict(e);
		else if (e->targetname && !strcmp(e->targetname, "briefing_arrival"))
			e->message = "Operation complete. Shop at a footlocker or train on the left. Take the Deploy door on the right to finish the demo.";
		else if (e->targetname && !strcmp(e->targetname, "briefing_complete") &&
			!strcmp(e->classname, "trigger_relay"))
			e->targetname = "briefing_arrival";
		else if (e->targetname && !strcmp(e->targetname, "start_garden_infiltration"))
			e->map = "*" PP_DEMO_END_CARD;
	}
}

qboolean
Base_Input(edict_t *player, usercmd_t *cmd)
{
	gclient_t *cl = player->client;
	base_session_t *b = &cl->base;
	if (!AtBase() || player->health <= 0 || cl->resp.spectator)
		return false;
	qboolean use = (cmd->buttons & BUTTON_USE) && !(cl->buttons & BUTTON_USE);
	if (b->mode == BASE_IDLE && use)
	{
		edict_t *station = Nearby(player);
		if (!station)
			return false;
		gitem_t *item = station->message ? FindItemByClassname(station->message) : NULL;
		if (station->message && (!item || RangeGroup(item) > OpenGroup(cl)))
		{
			/* Stay mobile. The nearby prompt already explains the lock. */
			cl->buttons = cmd->buttons;
			return true;
		}
		b->hint[0] = '\0';
		b->station = station;
		cl->showscores = cl->showinventory = cl->showhelp = false;
		cl->latched_buttons = 0;
		VectorClear(player->velocity);
		if (station->message)
		{
			b->item = item;
			b->mode = BASE_MENU;
			b->input = ~0;
			Menu(player);
		}
		else
			QM_OpenLocker(player);
		cl->buttons = BUTTON_USE;
		cl->ps.pmove.pm_type = PM_FREEZE;
		return true;
	}
	if (b->mode == BASE_IDLE)
		return false;
	if (use)
	{
		Base_Close(player);
		cl->buttons = BUTTON_USE;
		return true;
	}
	if (b->mode == BASE_RUN)
	{
		cmd->forwardmove = cmd->sidemove = cmd->upmove = 0;
		if (level.framenum < b->start)
			cmd->buttons &= ~BUTTON_ATTACK;
		return false;
	}
	cl->buttons = cmd->buttons & BUTTON_USE;
	if (b->mode == BASE_LOCKER)
		QM_Input(player, cmd);
	else
	{
		int input = (cmd->buttons & BUTTON_ATTACK ? 1 : 0) |
			(cmd->forwardmove > 80 ? 2 : cmd->forwardmove < -80 ? 4 : 0);
		int press = input & ~b->input;
		b->input = input;
		if (press)
			Base_Navigate(player, press & 1 ? "select" : press & 2 ? "up" : "down");
	}
	return true;
}

void
Range_Shot(edict_t *player)
{
	base_session_t *b = &player->client->base;
	if (b->mode == BASE_RUN && level.framenum >= b->start && b->hits < b->goal)
	{
		b->shots++;
		b->last_points = 0;
	}
}

void
Range_Hit(edict_t *target, edict_t *player, vec3_t point, int mod)
{
	if (!player || !player->client)
		return;
	base_session_t *b = &player->client->base;
	if (b->mode != BASE_RUN || b->station->target_ent != target ||
		level.framenum < b->start || level.framenum >= b->start+b->limit || !b->shots)
		return;
	vec3_t offset;
	VectorSubtract(point, target->s.origin, offset);
	float error = VectorLength(offset) / target->maxs[0];
	if (mod == MOD_MORTAR || mod == MOD_PROX_MINE || mod == MOD_G_SPLASH ||
		mod == MOD_HG_SPLASH || mod == MOD_R_SPLASH)
		error = VectorLength(offset) / 110;
	int points = error <= .26f ? 100 : error <= .62f ? 75 : 50;
	/* A shell earns its best pellet, never multiple hits per discharge. */
	if (b->last_points && (b->item->weapmodel == WEAP_SHOTGUN ||
		b->item->weapmodel == WEAP_SUPERSHOTGUN || b->item->weapmodel == WEAP_THUNDERHEAD))
	{
		if (points > b->last_points)
		{
			b->points += points - b->last_points;
			b->last_points = points;
		}
		return;
	}
	if (b->hits >= b->goal || b->hits >= b->shots)
		return;
	b->hits++;
	b->points += points;
	b->last_points = points;
	b->feedback_until = level.framenum+5;
	b->wave_start = level.framenum;
	if (b->hits < b->goal)
		G_PlayerSound(player, "misc/w_pkup.wav");
}

static void
Finish(edict_t *player, int elapsed)
{
	base_session_t *b = &player->client->base;
	ReturnLoan(player);
	b->mode = BASE_MENU;
	b->input = ~0;
	player->client->ps.pmove.pm_type = PM_FREEZE;
	if (b->hits == b->goal)
	{
		int accuracy = 100*b->hits/b->shots;
		int score = Q_max(1, b->points*5/b->goal + 3*accuracy +
			200*(b->limit-elapsed)/b->limit - 5*(b->shots-b->hits));
		record_t records[3], r = {.score = score, .ticks = elapsed};
		Q_strlcpy(r.name, player->client->pers.netname, sizeof(r.name));
		CleanName(r.name);
		qboolean record = Records(b, records, &r);
		int medal = Medal(score);
		gclient_t *cl = player->client;
		byte *earned = &cl->range_progress.earned[ITEM_INDEX(b->item)][b->difficulty];
		int *balance = &cl->quartermaster.progress.sprues;
		int before = OpenGroup(cl);
		int paid = 0;
		if (medal == GOLD_MEDAL && !(*earned & (1 << GOLD_MEDAL)))
		{
			paid = Q_min(GOLD_SPRUES, INT_MAX - *balance);
			*balance += paid;
		}
		*earned |= 1 << medal;
		int after = OpenGroup(cl);
		Com_sprintf(b->result, sizeof(b->result), "%s  %d PTS  %.1fs  %d%%  %d MISS",
			medals[medal], score, elapsed*.1, accuracy, b->shots-b->hits);
		b->showing_award = true;
		char layout[256];
		Com_sprintf(layout, sizeof(layout), "rangeaward %d %d %d %d %d \"%s / %s\" \"%.1fs\" \"%d%%\" \"%d HITS   %d %s\" \"%s\"",
			medal, score, record, paid, *balance, b->item->pickup_name, tiers[b->difficulty],
			elapsed*.1, accuracy, b->hits, b->shots-b->hits, b->shots-b->hits == 1 ? "MISS" : "MISSES",
			*earned & (1 << GOLD_MEDAL) ? "GOLD CLAIMED" : va("%d PTS TO GOLD", GOLD_SCORE-score));
		if (after > before)
			Q_strlcat(layout, va(" \"Unlocked %s\"", after == 1 ?
				"SMG, Rifle & Double Barrel" : range_groups[after]), sizeof(layout));
		Layout(player, layout, true);
		G_PlayerSound(player, RANGE_FANFARE);
		return;
	}
	Com_sprintf(b->result, sizeof(b->result), "TIME UP   %d/%d HITS   %d MISSES",
		b->hits, b->goal, b->shots-b->hits);
	Menu(player);
}

/* Follow the route through the barracks, T junction and briefing room.
 * Proximity actions stay secondary to the objective, even at a bunk spawn. */
static void
Base_Directions(edict_t *player)
{
	gclient_t *cl = player->client;
	base_session_t *b = &cl->base;
	if (cl->showscores || cl->showhelp || cl->showinventory)
	{
		b->hint[0] = '\0';
		return;
	}
	const float x = player->s.origin[0], y = player->s.origin[1];
	edict_t *station = Nearby(player);
	char locked[48];
	const char *title, *detail, *action = "";
	if (station && station->message)
	{
		gitem_t *item = FindItemByClassname(station->message);
		if (!item)
			return;
		int group = RangeGroup(item), open = OpenGroup(cl);
		if (group > open)
		{
			Com_sprintf(locked, sizeof(locked), "%s  /  LOCKED", item->pickup_name);
			title = locked;
			if (group > open + 1)
				detail = open == 0 ? "Next goal   Gold in 01, 02 or 04" : "Next goal   Gold in 03, 05 or 06";
			else
				detail = open == 0 ? va("Gold with %s", range_groups[0]) :
					va("Earn one gold in %s", range_groups[open]);
		}
		else
		{
			title = item->pickup_name;
			detail = group == open && open + 1 < ARRLEN(range_groups) ?
				va("Gold opens %s", range_groups[open+1]) : "First gold per drill earns 25 Sprues";
			action = "Choose a drill";
		}
	}
	else if (x < -900 || (x < -750 && y >= -408))
	{
		int open = OpenGroup(cl);
		title = "Optional training";
		detail = open == 0 ? va("Start with %s", range_groups[0]) :
			open + 1 < ARRLEN(range_groups) ? va("Next gold goal   %s", range_groups[open]) :
			"All 15 weapon bays unlocked";
	}
	else
	{
		edict_t *general = G_Find(NULL, FOFS(classname), "misc_platoon_briefing");
		qboolean debrief = !Q_stricmp(game.spawnpoint, "debrief");
		qboolean deploy = debrief || (general && !general->use && !general->think);
		if (general && general->think)
		{
			b->hint[0] = '\0'; /* Leave the briefing and subtitles unobstructed. */
			return;
		}
		title = debrief ? "Operation complete" : deploy ? "Deploy to the garden" : "Meet the General";
		if (y < -408)
			detail = debrief ? "Left to train, right to end demo" :
				"Leave the barracks and turn right";
		else if (x < -470)
			detail = debrief ? "Right to finish demo, left to train" :
				deploy ? "Right to deploy, left to train" : "Right for briefing, left to train";
		else if (x < -120)
			detail = deploy ? "Follow the gold line to Deploy" : "Follow the gold line to Briefing";
		else if (y < -200)
			detail = "Enter the briefing room";
		else if (!deploy)
			detail = "Walk up to the map table";
		else
			detail = debrief ? "Exit through Deploy to end the demo" : "Take the door marked Deploy";
		if (station)
			action = "Shop with Sprues";
	}

	char layout[sizeof(b->hint)];
	Com_sprintf(layout, sizeof(layout), "basehint \"%s\" \"%s\" \"%s\"", title, detail, action);
	if (strcmp(layout, b->hint))
	{
		Q_strlcpy(b->hint, layout, sizeof(b->hint));
		Layout(player, layout, true);
	}
}

void
Base_Frame(edict_t *player)
{
	gclient_t *cl = player->client;
	base_session_t *b = &cl->base;
	if (!AtBase() || cl->resp.spectator)
		return;
	if (player->health <= 0)
	{
		Base_Close(player);
		return;
	}
	if (b->mode == BASE_LOCKER)
		QM_LockerFrame(player);
	else if (b->mode == BASE_RUN)
	{
		int elapsed = level.framenum-b->start;
		if (elapsed >= b->limit || b->hits >= b->goal)
		{
			Finish(player, elapsed);
			return;
		}
		Position(b->station, b);
		const char *hint = "Aim for gold  /  USE exits";
		if (b->item->flags & IT_AMMO)
			hint = b->item->tag == AMMO_PROX_MINES ? "Fire at the floor  /  USE exits" :
				"Fire to throw  /  USE exits";
		if (b->item->weapmodel == WEAP_BFG)
			hint = "Mark the floor  /  USE exits";
		if (b->difficulty == 2 && (b->item->weapmodel == WEAP_GRENADELAUNCHER ||
			b->item->weapmodel == WEAP_GRENADES))
			hint = "Bank around cover  /  USE exits";
		char line[256];
		if (elapsed < 0)
			hint = va("READY   %d", (9-elapsed)/10);
		else if (level.framenum < b->feedback_until && b->last_points)
			hint = b->last_points == 100 ? "BULLSEYE  +100" : b->last_points == 75 ? "INNER  +75" : "HIT  +50";
		/* A round still in flight is not yet a miss. Show launches instead. */
		int model = b->item->weapmodel;
		qboolean delayed = (b->item->flags & IT_AMMO) || model == WEAP_GRENADELAUNCHER ||
			model == WEAP_ROCKETLAUNCHER || model == WEAP_BFG || model == WEAP_HYPERBLASTER;
		Com_sprintf(line, sizeof(line),
			"rangehud \"%4.1fs  %2d/%2d HIT  %2d %s\" \"%s\"",
			(b->limit-Q_max(0,elapsed))*.1, b->hits, b->goal,
			delayed ? b->shots : b->shots-b->hits, delayed ? "FIRED" : "MISS", hint);
		Layout(player, line, elapsed == -19);
	}
	else if (b->mode == BASE_IDLE)
		Base_Directions(player);
}

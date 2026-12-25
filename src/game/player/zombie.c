/* Zombies run at the same 10 Hz as weapon, burn and loadout ticks. */
#include "../header/local.h"
#include "../monster/misc/player.h"

qboolean
Z_HasMutation(const edict_t *p, int mutation)
{
	return DM_IsZombie(p) && DM_ZombieGear(p, true) && !p->client->resp.spectator &&
		!p->client->deathmatch_round.verifying_navigation &&
		(unsigned)mutation < MUT_COUNT && (Z_LifeMutations(p->client) & (1u << mutation));
}

qboolean
Z_Active(const edict_t *p, int ultimate)
{
	if (!DM_IsZombie(p) || ultimate <= ZULT_NONE || ultimate >= ZULT_COUNT)
		return false;
	const deathmatch_round_t *r = &p->client->deathmatch_round;
	return r->zombie_active == ultimate && r->ultimate_end > level.framenum;
}

/* The Climbing Claw and Tentacles share the same restriction. */
qboolean
Z_CanGrapple(const edict_t *p)
{
	return DM_IsZombie(p) && !Z_Active(p, ZULT_MONSTROSITY);
}

static void
ReleaseGrapple(gclient_t *cl)
{
	cl->claw_windup = 0;
	cl->ps.stats[STAT_GRAPPLE_FLIGHT] = 0;
	cl->ps.pmove.pm_flags &= ~PMF_GRAPPLING;
}

static void
Burst(vec3_t origin, int event)
{
	gi.WriteByte(svc_temp_entity);
	gi.WriteByte(event);
	gi.WritePosition(origin);
	gi.multicast(origin, MULTICAST_PVS);
}

/* Never hit the owner, allied zombies, or a player hidden behind cover.
 * Measure from the victim's box so wide vehicles take splash at their hull. */
static void
Blast(edict_t *source, edict_t *owner, edict_t *direct, int damage, float radius, int mod)
{
	int end = globals.num_edicts;
	for (int i = 1; i < end; ++i)
	{
		edict_t *e = g_edicts + i;
		if (!e->inuse || e == owner || e == source || !e->takedamage ||
			e->health <= 0 || DM_IsZombie(e)) continue;
		vec3_t delta;
		for (int j = 0; j < 3; ++j)
		{
			float d = e->s.origin[j] - source->s.origin[j];
			delta[j] = d + Q_clamp(-d, e->mins[j], e->maxs[j]);
		}
		float dist = VectorLength(delta);
		if (e != direct && (dist >= radius || !CanDamage(e, source))) continue;
		int points = e == direct ? damage : (int)(damage * (1 - dist / radius));
		if (points < 1) continue;
		VectorSubtract(e->s.origin, source->s.origin, delta);
		T_Damage(e, source, owner, delta, source->s.origin, vec3_origin,
			points, points, DAMAGE_RADIUS, mod);
	}
}

void
Z_Bloat(edict_t *player)
{
	/* A nested obituary must not overwrite the cause of the original death. */
	int mod = meansOfDeath;
	Burst(player->s.origin, TE_Z_BLOAT);
	Blast(player, player, NULL, 160, 208, MOD_BLOAT);
	meansOfDeath = mod;
}

/* Try the hull just clear of the struck face, then back along the spore
 * path. Never telefrag, clip through thin walls or move a later incarnation. */
static qboolean
Tunnel(edict_t *shot, cplane_t *plane)
{
	edict_t *p = shot->owner;
	if (!p || !p->inuse || !DM_IsZombie(p) || p->health <= 0 ||
		p->client->life_id != shot->count || p->client->resp.spectator) return false;
	vec3_t back, spot;
	VectorScale(shot->velocity, -1, back);
	VectorNormalize(back);
	for (int i = 0; i <= 12; ++i)
	{
		if (i == 0 && plane)
		{
			float extent = 1;
			for (int k = 0; k < 3; ++k)
				extent -= plane->normal[k] * (plane->normal[k] > 0 ? p->mins[k] : p->maxs[k]);
			VectorMA(shot->s.origin, extent, plane->normal, spot);
		}
		else VectorMA(shot->s.origin, i * 8, back, spot);
		trace_t path = gi.trace(shot->s.origin, NULL, NULL, spot, p, MASK_SOLID);
		if (path.startsolid || path.fraction < 1) continue;
		trace_t fit = gi.trace(spot, p->mins, p->maxs, spot, p, MASK_PLAYERSOLID);
		if (fit.startsolid || fit.allsolid || fit.fraction < 1) continue;
		gi.unlinkentity(p);
		VectorCopy(spot, p->s.origin);
		VectorCopy(spot, p->s.old_origin);
		VectorClear(p->velocity);
		p->groundentity = NULL;
		ReleaseGrapple(p->client);
		p->client->ps.pmove.pm_flags &= ~PMF_ON_LADDER;
		p->client->ps.pmove.pm_flags |= PMF_TIME_TELEPORT;
		p->client->ps.pmove.pm_time = 14;
		p->s.event = EV_PLAYER_TELEPORT;
		gi.linkentity(p);
		return true;
	}
	return false;
}

static void
Detonate(edict_t *shot, edict_t *direct, cplane_t *plane)
{
	edict_t *owner = shot->owner;
	if (owner && owner->inuse && DM_IsZombie(owner))
	{
		if (shot->style == MOD_BOULDER)
		{
			/* Send the surface normal so chips spray out of the hit surface. */
			vec3_t up = {0, 0, 1};
			gi.WriteByte(svc_temp_entity);
			gi.WriteByte(TE_SPLASH);
			gi.WriteByte(56);
			gi.WritePosition(shot->s.origin);
			gi.WriteDir(plane ? plane->normal : up);
			gi.WriteByte(SPLASH_BOULDER);
			gi.multicast(shot->s.origin, MULTICAST_PVS);
			Blast(shot, owner, direct, 240, 150, MOD_BOULDER);
		}
		else
		{
			Burst(shot->s.origin, TE_Z_SPORES);
			Blast(shot, owner, direct, 115, 152, MOD_SPORE);
		}
	}
	G_FreeEdict(shot);
}

void
Z_ProjectileThink(edict_t *shot)
{
	if (shot->style == MOD_SPORE) Detonate(shot, NULL, NULL);
	else G_FreeEdict(shot);
}

void
Z_ProjectileTouch(edict_t *shot, edict_t *other, cplane_t *plane, csurface_t *surface)
{
	if (other == shot->owner) return;
	if (surface && (surface->flags & SURF_SKY))
	{
		G_FreeEdict(shot);
		return;
	}
	if (!shot->style)
	{
		Burst(shot->s.origin, TE_Z_SPORES);
		Tunnel(shot, plane);
		G_FreeEdict(shot);
		return;
	}
	if (shot->style == MOD_SPORE && (!other || !other->takedamage || DM_IsZombie(other)))
		return;
	Detonate(shot, other, plane);
}

void
Z_ClearProjectiles(edict_t *owner)
{
	if (dm_match_mode != MATCH_ZOMBIES) return;
	for (int i = game.maxclients + 1; i < globals.num_edicts; ++i)
	{
		edict_t *e = &g_edicts[i];
		if (e->inuse && e->owner == owner && (e->touch == Z_ProjectileTouch ||
			(e->classname && (!strcmp(e->classname, "fire_puddle") || !strcmp(e->classname, "flame")))))
			G_FreeEdict(e);
	}
}

static qboolean
Launch(edict_t *p, int mod)
{
	qboolean rock = mod == MOD_BOULDER;
	vec3_t start, dir, mins, maxs;
	VectorCopy(p->s.origin, start);
	start[2] += p->viewheight - (rock ? 6 : 3);
	AngleVectors(p->client->v_angle, dir, NULL, NULL);
	float size = rock ? 9 : 3;
	VectorSet(mins, -size, -size, -size);
	VectorSet(maxs, size, size, size);
	trace_t tr = gi.trace(start, mins, maxs, start, p, MASK_SHOT);
	if (tr.startsolid || tr.allsolid) return false;
	edict_t *shot = G_SpawnOptional();
	if (!shot) return false;
	shot->classname = rock ? "zombie_boulder" : mod ? "volatile_spore" : "quantum_spore";
	shot->style = mod;
	shot->owner = p;
	shot->count = p->client->life_id;
	shot->movetype = rock ? MOVETYPE_TOSS : mod ? MOVETYPE_BOUNCE : MOVETYPE_FLYMISSILE;
	shot->gravity = rock ? .5f : 1;
	shot->clipmask = MASK_SHOT;
	shot->solid = SOLID_BBOX;
	VectorCopy(mins, shot->mins);
	VectorCopy(maxs, shot->maxs);
	VectorCopy(start, shot->s.origin);
	VectorCopy(start, shot->s.old_origin);
	VectorScale(dir, rock ? 850 : mod ? 600 : 950, shot->velocity);
	if (mod == MOD_SPORE) shot->velocity[2] += 175;
	VectorSet(shot->avelocity, 270, 210, 160);
	shot->s.modelindex = gi.modelindex(rock ? "models/zombie/boulder.md2" : "models/zombie/spore.md2");
	int paint = Progress_ZombiePaint(p);
	if (paint) shot->s.skinnum = PP_PROJECTILE_PAINT | (paint << 1);
	if (!rock) shot->s.renderfx = RF_FULLBRIGHT;
	shot->think = Z_ProjectileThink;
	shot->touch = Z_ProjectileTouch;
	shot->nextthink = level.time + (mod == MOD_SPORE ? 2.5f : 6);
	gi.linkentity(shot);
	gi.sound(p, CHAN_WEAPON, gi.soundindex(rock ? "weapons/grenlf1a.wav" : "weapons/hgrent1a.wav"),
		1, ATTN_NORM, 0);
	return true;
}

/* The basic claw occupies both hands through the cast and the pull.
 * Tentacles remain independent of the zombie's normal attacks. */
static qboolean
Climbing(const edict_t *p)
{
	const gclient_t *cl = p->client;
	return (cl->claw_windup || cl->ps.stats[STAT_GRAPPLE_FLIGHT] ||
		(cl->ps.pmove.pm_flags & PMF_GRAPPLING)) && !Z_HasMutation(p, MUT_TENTACLES);
}

enum { Z_SWINGS = 3, Z_POSES = 6, Z_THROW = Z_SWINGS };

/* Both views use the same six ticks, including the skipped ticks in Rage.
 * The body clips bookend those poses with two extra idle keys. */
static void
AttackPose(edict_t *p, int clip, int pose, qboolean monster)
{
	static const int claws[] = {FRAME_zpaired1, FRAME_attack1, FRAME_zleft1};
	static const int fists[] = {FRAME_attack1, FRAME_zleft1, FRAME_zpaired1, FRAME_zthrow1};
	int base = monster ? fists[clip] : claws[clip];
	gclient_t *cl = p->client;
	cl->ps.gunframe = clip * Z_POSES + pose;
	cl->anim_priority = ANIM_ATTACK;
	p->s.frame = base + pose;
	cl->anim_end = base + Z_POSES + 1;
}

static void
ResetHands(edict_t *p)
{
	gclient_t *cl = p->client;
	cl->ps.gunframe = 0;
	if (cl->anim_priority == ANIM_ATTACK)
	{
		cl->anim_priority = ANIM_BASIC;
		p->s.frame = cl->anim_end = FRAME_stand01;
	}
}

qboolean
Z_Throw(edict_t *p)
{
	if (!DM_IsZombie(p) || p->health <= 0 || p->deadflag || level.intermissiontime ||
		p->client->resp.spectator || DM_OpeningCountdown() || Climbing(p)) return false;
	deathmatch_round_t *r = &p->client->deathmatch_round;
	qboolean rock = Z_Active(p, ZULT_MONSTROSITY);
	if (level.framenum < r->throw_frame || (!rock && (r->spores <= 0 ||
		!Z_HasMutation(p, MUT_VOLATILE_SPORES)))) return false;
	if (!Launch(p, rock ? MOD_BOULDER : MOD_SPORE)) return false;
	p->client->spawn_protect_framenum = 0;
	if (rock)
	{
		AttackPose(p, Z_THROW, 1, true);
		/* Quick Grenade can run before ClientBeginServerFrame. Keep the
		 * overhead key in that snapshot just like a latched attack. */
		p->client->weapon_thunk = true;
		r->claw_frame = level.framenum + 5;
	}
	else --r->spores;
	r->throw_frame = level.framenum + (rock ? 24 : 8);
	return true;
}

qboolean
Z_Activate(edict_t *p, int ultimate)
{
	if (Climbing(p)) return false;
	deathmatch_round_t *r = &p->client->deathmatch_round;
	if (ultimate == ZULT_QUANTUM_TUNNELING) return Launch(p, 0);
	if (!Z_UltimateDuration(ultimate)) return false;
	r->zombie_active = ultimate;
	if (ultimate == ZULT_MONSTROSITY)
	{
		/* Unlike the basic claw, Tentacles can be attached during activation. */
		ReleaseGrapple(p->client);
		ResetHands(p);
		r->pre_monster_health = p->health;
		p->max_health = p->health = 600;
		p->client->ps.gunindex = gi.modelindex("models/zombie/fists.md2");
		r->throw_frame = 0;
		G_MonstrosityRoar(p);
	}
	return true;
}

void
Z_EndUltimate(edict_t *p)
{
	gclient_t *cl = p->client;
	deathmatch_round_t *r = &cl->deathmatch_round;
	if (r->zombie_active == ZULT_MONSTROSITY)
	{
		p->max_health = DM_ModeValue(MR_ZOMBIE_HEALTH) + QM_ZombieBonus(cl, QM_THICK_SKIN);
		cl->ps.gunindex = gi.modelindex("models/zombie/claws.md2");
		p->health = Q_min(p->health, r->pre_monster_health);
		ResetHands(p);
	}
	if (r->zombie_active == ZULT_VOMIT) cl->weapon_sound = 0;
	r->zombie_active = ZULT_NONE;
}

void
Z_Frame(edict_t *p)
{
	gclient_t *cl = p->client;
	deathmatch_round_t *r = &cl->deathmatch_round;
	if (r->zombie_active && level.framenum >= r->ultimate_end)
		Z_EndUltimate(p);
	if (Z_Active(p, ZULT_VOMIT))
	{
		cl->weapon_sound = 0;
		if (p->waterlevel < 2 && !Climbing(p))
		{
			vec3_t start, forward;
			AngleVectors(cl->v_angle, forward, NULL, NULL);
			VectorCopy(p->s.origin, start);
			start[2] += p->viewheight - 4;
			fire_flame(p, start, forward, 25, 600);
			cl->weapon_sound = gi.soundindex("weapons/bfg__l1a.wav");
		}
	}
	if (Z_HasMutation(p, MUT_TOXIC_FUMES) && !(level.framenum % 5) && !DM_SpawnProtected(p))
	{
		for (int i = 1; i <= game.maxclients; ++i)
		{
			edict_t *e = g_edicts + i;
			if (!e->inuse || !e->client || !e->client->deathmatch_round.in_round ||
				DM_IsZombie(e) || e->health <= 0 || e->client->resp.spectator) continue;
			vec3_t dir;
			VectorSubtract(e->s.origin, p->s.origin, dir);
			if (DotProduct(dir, dir) > 112 * 112 || !CanDamage(e, p)) continue;
			T_Damage(e, p, p, dir, e->s.origin, vec3_origin, 6, 0, DAMAGE_NO_KNOCKBACK, MOD_FUMES);
		}
	}
}

void
Z_MovementStats(edict_t *p)
{
	gclient_t *cl = p->client;
	const deathmatch_round_t *r = &cl->deathmatch_round;
	short *stats = cl->ps.stats;
	int flags = cl->ps.pmove.pm_flags;
	if (Z_CanGrapple(p) && !Z_HasMutation(p, MUT_TENTACLES))
	{
		if (cl->claw_windup)
			stats[STAT_CLIMBING_CLAW] = -((cl->claw_windup + 99) / 100);
		else if (cl->grapple_ready > level.time)
			stats[STAT_CLIMBING_CLAW] = Q_max(1, (int)lroundf(10 * (cl->grapple_ready - level.time)));
	}
	if (Z_HasMutation(p, MUT_LEAP))
	{
		if (cl->leaping)
			stats[STAT_LEAP] = LEAP_ACTIVE;
		else if ((flags & PMF_ON_GROUND) && !(flags & (PMF_TIMED | PMF_GRAPPLING | PMF_ON_LADDER)) &&
			p->waterlevel < 2 && !Z_Active(p, ZULT_WINGS))
			stats[STAT_LEAP] = flags & PMF_JUMP_HELD ? LEAP_RELEASE : LEAP_READY;
	}
	if (Z_HasMutation(p, MUT_LUNGE))
	{
		int hold = r->lunge_hold - level.framenum;
		int cooldown = r->lunge_recovery - level.framenum;
		if (Climbing(p) || Z_Active(p, ZULT_VOMIT))
			stats[STAT_LUNGE] = Z_LUNGE_BLOCKED;
		else if (hold > 0 && hold > cooldown && hold <= Z_LUNGE_WINDUP)
			stats[STAT_LUNGE] = -hold;
		else
			stats[STAT_LUNGE] = Q_max(0, cooldown);
	}
}

static void
ClawHit(edict_t *p, edict_t *target, vec3_t dir, vec3_t point, vec3_t normal,
		int mod, qboolean lunge)
{
	qboolean monster = mod == MOD_PUNCH;
	/* Count each survivor once per jump, including a midair dash that
	 * connects by swipe before the hull reaches the same survivor. */
	if (p->client->leaping && target->client && (lunge || mod == MOD_LEAP))
	{
		int slot = target - g_edicts - 1;
		if ((unsigned)slot >= MAX_CLIENTS) return;
		byte bit = 1u << (slot % 8);
		if (!lunge && (p->client->leap_hits[slot / 8] & bit)) return;
		p->client->leap_hits[slot / 8] |= bit;
	}
	int damage = monster ? 130 : DM_ModeValue(MR_ZOMBIE_CLAWS) + QM_ZombieBonus(p->client, QM_SHARP_CLAWS);
	if (lunge) damage += 45;
	p->client->spawn_protect_framenum = 0;
	gi.sound(p, CHAN_AUTO, gi.soundindex("weapons/knife_hit.wav"), 1, ATTN_NORM, 0);
	T_Damage(target, p, p, dir, point, normal, damage, monster ? 180 : 20, 0, mod);
}

static void
ContactHit(edict_t *p, edict_t *target)
{
	gclient_t *cl = p->client;
	deathmatch_round_t *r = &cl->deathmatch_round;
	qboolean lunge = r->lunge_frame > level.framenum;
	if ((!lunge && !cl->leaping) || !DM_InfectedInPlay(p) || p->health <= 0 || Climbing(p) ||
		!target->inuse || !target->takedamage || target->health <= 0 || DM_IsZombie(target) ||
		target->client->resp.spectator || !target->client->deathmatch_round.in_round ||
		DM_SpawnProtected(target))
		return;

	r->lunge_frame = 0;
	vec3_t dir;
	VectorSubtract(target->s.origin, p->s.origin, dir);
	int mod = !lunge ? MOD_LEAP : Z_Active(p, ZULT_MONSTROSITY) ? MOD_PUNCH : MOD_LUNGE;
	ClawHit(p, target, dir, target->s.origin, vec3_origin, mod, lunge);
}

/* Either player's movement can report the collision. Include the landing
 * command, then disarm before another player can walk into a grounded zombie. */
void
Z_MoveContacts(edict_t *player, const pmove_t *pm)
{
	gclient_t *cl = player->client;
	qboolean zombie = DM_IsZombie(player);
	if (zombie)
	{
		if (pm->wings || pm->waterlevel >= 2 ||
			(pm->s.pm_flags & (PMF_GRAPPLING | PMF_TIME_TELEPORT | PMF_ON_LADDER)))
			cl->leaping = false;
		else if (pm->leap_started)
		{
			cl->leaping = true;
			memset(cl->leap_hits, 0, sizeof(cl->leap_hits));
		}
	}
	for (int i = 0; i < pm->numtouch; ++i)
	{
		edict_t *other = pm->touchents[i];
		if (!other->client) continue;
		if (zombie) ContactHit(player, other);
		else if (DM_IsZombie(other)) ContactHit(other, player);
	}
	if (pm->groundentity) cl->leaping = false;
}

/* Trace a short swept claw volume. Cover and other players block the swipe. */
static qboolean
Swipe(edict_t *p, qboolean lunge, qboolean monster)
{
	vec3_t start, dir, end, mins = {-7,-7,-9}, maxs = {7,7,9};
	VectorCopy(p->s.origin, start);
	start[2] += p->viewheight - 7;
	AngleVectors(p->client->v_angle, dir, NULL, NULL);
	VectorMA(start, monster ? 110 : KNIFE_REACH, dir, end);
	trace_t tr = gi.trace(start, mins, maxs, end, p, MASK_SHOT);
	if (tr.startsolid || tr.fraction == 1 || !tr.ent || !tr.ent->takedamage || DM_IsZombie(tr.ent))
		return false;
	int mod = monster ? MOD_PUNCH : lunge ? MOD_LUNGE : MOD_CLAWS;
	ClawHit(p, tr.ent, dir, tr.endpos, tr.plane.normal, mod, lunge);
	return true;
}

void
Weapon_Claws(edict_t *p)
{
	if (!DM_IsZombie(p) || p->health <= 0) return;
	gclient_t *cl = p->client;
	deathmatch_round_t *r = &cl->deathmatch_round;
	int now = level.framenum;
	qboolean held = (cl->buttons & BUTTON_ATTACK) != 0;
	qboolean attack = held || (cl->latched_buttons & BUTTON_ATTACK);
	cl->latched_buttons &= ~BUTTON_ATTACK;
	qboolean monster = Z_Active(p, ZULT_MONSTROSITY);
	qboolean rage = Z_Active(p, ZULT_RAGE);
	qboolean can_lunge = Z_HasMutation(p, MUT_LUNGE);
	cl->weaponstate = WEAPON_READY;
	if (cl->ps.gunframe)
	{
		int clip = (cl->ps.gunframe - 1) / Z_POSES;
		int pose = (cl->ps.gunframe - 1) % Z_POSES + 1 + (rage ? 2 : 1);
		if (pose > Z_POSES || clip >= (monster ? Z_SWINGS + 1 : Z_SWINGS))
			cl->ps.gunframe = 0;
		else
			AttackPose(p, clip, pose, monster);
	}
	if (Climbing(p))
	{
		r->lunge_hold = r->lunge_frame = 0;
		return;
	}
	if (!held || !can_lunge) r->lunge_hold = 0;
	if (r->lunge_frame > now)
	{
		if (Swipe(p, true, monster)) r->lunge_frame = 0;
		return;
	}
	if (!attack || Z_Active(p, ZULT_VOMIT)) return;
	if (held && can_lunge && !r->lunge_hold)
		r->lunge_hold = Q_max(now + Z_LUNGE_WINDUP, r->lunge_recovery);
	qboolean lunge = r->lunge_hold && now >= r->lunge_hold;
	if (now < r->claw_frame && !lunge) return;
	if (lunge)
	{
		vec3_t dir;
		AngleVectors(cl->v_angle, dir, NULL, NULL);
		VectorScale(dir, 740, p->velocity);
		p->velocity[2] = Q_max(135, p->velocity[2]);
		p->groundentity = NULL;
		r->lunge_hold = r->lunge_recovery = now + Z_LUNGE_RECOVERY;
		r->lunge_frame = now + 5;
	}
	cl->spawn_protect_framenum = 0;
	/* At 10 Hz, seven Rage attacks in 20 frames is exactly 175%
	 * of the ordinary four. Spread the shorter interval across swings. */
	int interval = 5;
	if (rage)
	{
		r->rage_swing = (r->rage_swing + 1) % 7;
		interval = r->rage_swing ? 3 : 2;
	}
	r->claw_frame = now + (lunge ? 10 : interval);
	AttackPose(p, r->next_zombie_swing, 1, monster);
	r->next_zombie_swing = (r->next_zombie_swing + 1) % Z_SWINGS;
	gi.sound(p, CHAN_WEAPON, gi.soundindex("weapons/knife_swing.wav"), 1, ATTN_NORM, 0);
	if (Swipe(p, lunge, monster)) r->lunge_frame = 0;
}

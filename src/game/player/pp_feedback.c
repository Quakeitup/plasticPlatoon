/*
 * Copyright (C) 2026 Plastic Platoon contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * Combat feedback for each player's own view. Hits, kills, damage taken and
 * Sprues earned are collected during a server frame and published once per
 * frame in the STAT_FB_* stats (see shared.h). Stats travel in every client's
 * own player state, so each split-screen view gets its own feedback.
 */

#include <limits.h>
#include "../header/local.h"
#include "../../common/header/blind_bags.h"

static pp_feedback_t *
Feedback(const edict_t *ent)
{
	return ent && ent->client ? &ent->client->feedback : NULL;
}

/* An attacking player damaged a live target: a player or a monster. */
void
PP_Feedback_Hit(edict_t *attacker, const edict_t *target, qboolean armor)
{
	pp_feedback_t *fb = Feedback(attacker);

	if (!fb || !target || target == attacker || target->deadflag || target->health <= 0 ||
		!(target->client || (target->svflags & SVF_MONSTER)))
	{
		return;
	}

	fb->hit = true;
	if (armor)
	{
		fb->hit_flags |= PP_FB_HIT_ARMOR;
	}
}

/* An attacking player killed a player or a monster. Call before Killed(). */
void
PP_Feedback_Kill(edict_t *attacker, const edict_t *victim)
{
	pp_feedback_t *fb = Feedback(attacker);

	/* Damage to a corpse (gibbing) calls Killed again; only the first counts. */
	if (!fb || !victim || victim == attacker || victim->deadflag ||
		!(victim->client || (victim->svflags & SVF_MONSTER)))
	{
		return;
	}

	fb->hit = fb->kill = true;
	fb->hit_flags |= PP_FB_HIT_KILL;
	/* A zero-count spark event is inert on older clients. The color byte
	 * names the killer's style, and the PVS and position are the victim's.
	 * No shooter position or shot direction travels in this event. */
	if (!(victim->monsterinfo.aiflags & AI_GOOD_GUY) &&
		!((victim->s.renderfx | attacker->s.renderfx) & RF_PP_INVISIBLE) &&
		(Progress_BagStyle(attacker) & BAG_KILLFX))
	{
		vec3_t center, up = {0, 0, 1};
		VectorAdd(victim->mins, victim->maxs, center);
		VectorMA(victim->s.origin, .5f, center, center);
		gi.WriteByte(svc_temp_entity);
		gi.WriteByte(TE_LASER_SPARKS);
		gi.WriteByte(0);
		gi.WritePosition(center);
		gi.WriteDir(up);
		gi.WriteByte((int)(attacker - g_edicts) - 1);
		gi.multicast(center, MULTICAST_PVS);
	}
	fb->kill_victim = victim->client ? (int)(victim - g_edicts) : 0;
	fb->kill_kind = PP_FB_KILL_GENERIC;
	if (victim->client || !victim->classname)
	{
		return;
	}

	if (!strcmp(victim->classname, "monster_ant"))
	{
		fb->kill_kind = PP_FB_KILL_ANT;
	}
	else if (!strcmp(victim->classname, "monster_spider"))
	{
		fb->kill_kind = PP_FB_KILL_SPIDER;
	}
	else if (!strcmp(victim->classname, "monster_soldier") ||
		!strncmp(victim->classname, "monster_soldier_", sizeof("monster_soldier_") - 1) ||
		!strcmp(victim->classname, "monster_infantry"))
	{
		fb->kill_kind = PP_FB_KILL_SOLDIER;
	}
}

/* Remember where this frame's damage came from: the attacker, or the impact
 * point for the player's own splash. World damage (falling, lava) has none. */
void
PP_Feedback_DamageSource(edict_t *target, const edict_t *attacker, const vec3_t point)
{
	pp_feedback_t *fb = Feedback(target);

	if (!fb)
	{
		return;
	}

	fb->damage_attacker = 0;
	if (attacker && attacker != target && attacker != g_edicts)
	{
		VectorCopy(attacker->s.origin, fb->damage_source);
		fb->damage_source_valid = true;
		if (attacker->client || (attacker->svflags & SVF_MONSTER))
		{
			fb->damage_attacker = attacker - g_edicts;
		}
	}
	else if (attacker == target && point)
	{
		VectorCopy(point, fb->damage_source);
		fb->damage_source_valid = true;
	}
	else
	{
		/* The frame's last damage decides, as with client->damage_from. */
		fb->damage_source_valid = false;
	}
}

void
PP_Feedback_Sprues(edict_t *player, int amount)
{
	pp_feedback_t *fb = Feedback(player);

	if (fb && amount > 0)
	{
		fb->sprues += Q_min(amount, INT_MAX - fb->sprues);
	}
}

/* Called from P_DamageFeedback with the damage taken this frame. */
void
PP_Feedback_Damage(edict_t *ent, int amount)
{
	pp_feedback_t *fb = Feedback(ent);
	short *stats;
	vec3_t v;

	if (!fb || amount <= 0)
	{
		return;
	}

	stats = ent->client->ps.stats;
	stats[STAT_FB_DAMAGE_YAW] = PP_FB_NO_DIRECTION;
	stats[STAT_FB_DAMAGE_ATTACKER] = fb->damage_attacker;
	if (fb->damage_source_valid)
	{
		VectorSubtract(fb->damage_source, ent->s.origin, v);
		if (v[0] || v[1])
		{
			short yaw = (short)ANGLE2SHORT(atan2f(v[1], v[0]) * (180.0 / M_PI));

			/* Exactly behind the player shares the wire value for no direction. */
			stats[STAT_FB_DAMAGE_YAW] = yaw == PP_FB_NO_DIRECTION ? yaw + 1 : yaw;
		}
	}

	fb->damage_seq = PP_FeedbackNextSeq(fb->damage_seq);
	stats[STAT_FB_DAMAGE_EVENT] = PP_FeedbackPack(fb->damage_seq, Q_clamp(amount, 1, 255));
	fb->damage_source_valid = false;
	fb->damage_attacker = 0;
}

/* Publish this frame's events. Stats keep their last values between events,
 * so a client that misses a packet still sees the newest sequence. */
void
PP_Feedback_SetStats(edict_t *ent)
{
	pp_feedback_t *fb = Feedback(ent);
	short *stats;

	if (!fb)
	{
		return;
	}

	stats = ent->client->ps.stats;
	if (fb->hit)
	{
		fb->hit_seq = PP_FeedbackNextSeq(fb->hit_seq);
		stats[STAT_FB_HIT_EVENT] = PP_FeedbackPack(fb->hit_seq, fb->hit_flags);
	}

	if (fb->kill)
	{
		fb->kill_seq = PP_FeedbackNextSeq(fb->kill_seq);
		stats[STAT_FB_KILL_EVENT] = PP_FeedbackPack(fb->kill_seq, fb->kill_kind);
		stats[STAT_FB_KILL_VICTIM] = fb->kill_victim;
		stats[STAT_FB_KILL_STREAK] = deathmatch->value ?
			Q_min(ent->client->deathmatch_round.streak, SHRT_MAX) : 0;
	}

	if (fb->sprues)
	{
		fb->sprues_seq = PP_FeedbackNextSeq(fb->sprues_seq);
		stats[STAT_FB_SPRUES_EVENT] = PP_FeedbackPack(fb->sprues_seq, 0);
		stats[STAT_FB_SPRUES_AMOUNT] = Q_min(fb->sprues, SHRT_MAX);
	}

	fb->hit = fb->kill = false;
	fb->hit_flags = fb->kill_victim = fb->sprues = 0;
	fb->kill_kind = PP_FB_KILL_GENERIC;
}

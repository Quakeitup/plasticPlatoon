/*
 * Copyright (C) 1997-2001 Id Software, Inc.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 *
 * See the GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA
 * 02111-1307, USA.
 *
 * =======================================================================
 *
 * Item handling and item definitions.
 *
 * =======================================================================
 */

#include "header/local.h"


#define HEALTH_TIMED 2
#define HEALTH_HIDDEN 4

qboolean Pickup_Weapon(edict_t *ent, edict_t *other);
qboolean Pickup_Health(edict_t *ent, edict_t *other);
void Use_Weapon(edict_t *ent, gitem_t *inv);
void Drop_Weapon(edict_t *ent, gitem_t *inv);

void Weapon_Blaster(edict_t *ent);
void Weapon_Shotgun(edict_t *ent);
void Weapon_SuperShotgun(edict_t *ent);
void Weapon_Machinegun(edict_t *ent);
void Weapon_Chaingun(edict_t *ent);
void Weapon_HyperBlaster(edict_t *ent);
void Weapon_RocketLauncher(edict_t *ent);
void Weapon_Grenade(edict_t *ent);
void Weapon_GrenadeLauncher(edict_t *ent);
void Weapon_Railgun(edict_t *ent);
void Weapon_BFG(edict_t *ent);
void Weapon_Knife(edict_t *ent);
void Weapon_SMG(edict_t *ent);
void Weapon_Thunderhead(edict_t *ent);

static gitem_armor_t jacketarmor_info = {25, 50, .30, .00, ARMOR_JACKET};
static gitem_armor_t combatarmor_info = {50, 100, .60, .30, ARMOR_COMBAT};
static gitem_armor_t bodyarmor_info = {100, 200, .80, .60, ARMOR_BODY};

static int jacket_armor_index;
static int combat_armor_index;
static int body_armor_index;
static int power_screen_index;
static int power_shield_index;

void Use_Quad(edict_t *ent, gitem_t *item);
static int quad_drop_timeout_hack;

/* ====================================================================== */

gitem_t *
GetItemByIndex(int index)
{
	if ((index == 0) || (index >= game.num_items))
	{
		return NULL;
	}

	return &itemlist[index];
}

gitem_t *
FindItemByClassname(const char *classname)
{
	int i;
	gitem_t *it;

	if (!classname)
	{
		return NULL;
	}

	/* Existing campaign maps use this classname for packs. */
	if (!Q_stricmp(classname, "item_sprues"))
	{
		classname = "item_sprue_pack";
	}

	it = itemlist;

	for (i = 0; i < game.num_items; i++, it++)
	{
		if (!it->classname)
		{
			continue;
		}

		if (!Q_stricmp(it->classname, classname))
		{
			return it;
		}
	}

	return NULL;
}

gitem_t *
FindItem(const char *pickup_name)
{
	int i;
	gitem_t *it;
	const char *name;

	if (!pickup_name)
	{
		return NULL;
	}

	/* Compatibility aliases: allow old pickup names/shortnames to keep working */
	name = pickup_name;

	if (!Q_stricmp(name, "Blaster"))
	{
		name = "Pistol";
	}
	else if (!Q_stricmp(name, "Super Shotgun"))
	{
		name = "Double Barrel Shotgun";
	}
	else if (!Q_stricmp(name, "Machinegun"))
	{
		name = "Rifle";
	}
	else if (!Q_stricmp(name, "Chaingun"))
	{
		name = "Heavy Machinegun";
	}
	else if (!Q_stricmp(name, "Bullets"))
	{
		name = "Heavy Bullets";
	}
	else if (!Q_stricmp(name, "Railgun"))
	{
		name = "Sniper Rifle";
	}
	else if (!Q_stricmp(name, "Cells"))
	{
		name = "Napalm";
	}
	else if (!Q_stricmp(name, "Slugs"))
	{
		name = "Sniper Rounds";
	}
	else if (!Q_stricmp(name, "HyperBlaster"))
	{
		name = "M1 Flamethrower";
	}

	it = itemlist;

	for (i = 0; i < game.num_items; i++, it++)
	{
		if (!it->pickup_name)
		{
			continue;
		}

		if (!Q_stricmp(it->pickup_name, name))
		{
			return it;
		}
	}

	return NULL;
}

/* Rule IDs are stable across itemlist changes. Resolve them once, keeping
 * savegame inventory offsets separate from the editable catalog. */
static gitem_t *dm_items[RI_COUNT];
static const pp_item_rule_t *dm_item_rules[MAX_ITEMS];

static void
DM_BindItems(void)
{
	memset(dm_item_rules, 0, sizeof(dm_item_rules));
	for (int id = 0; id < RI_COUNT; ++id)
	{
		gitem_t *item = id == RI_HEALTH ? FindItem("Health") :
			FindItemByClassname(pp_items[id].classname);
		if (!item)
		{
			gi.error("Unknown item in rules catalog: %s", pp_items[id].key);
			return;
		}
		dm_items[id] = item;
		dm_item_rules[ITEM_INDEX(item)] = &pp_rules.items[id];
	}
}

qboolean
DM_ItemAllowed(const gitem_t *item)
{
	if (!item)
		return false;
	const pp_item_rule_t *rule = dm_item_rules[ITEM_INDEX(item)];
	return !deathmatch->value || !rule || rule->allowed;
}

qboolean
DM_DeathDropAllowed(const gitem_t *item)
{
	/* Innate abilities such as Claws have no pickup to leave on a corpse. */
	if (!DM_ItemAllowed(item) || !item->world_model)
		return false;
	const pp_item_rule_t *rule = dm_item_rules[ITEM_INDEX(item)];
	return !rule || rule->drop;
}

void
DM_StartingItems(edict_t *player)
{
	gclient_t *client = player->client;
	if (!deathmatch->value)
		return;

	/* Replace the campaign defaults before perk grants. Starting amounts
	 * may exceed the normal refill limit, just like overhealth. */
	for (int id = 0; id < RI_COUNT; ++id)
	{
		if (pp_items[id].category == RI_PICKUP)
			continue;
		const pp_item_rule_t *rule = &pp_rules.items[id];
		client->pers.inventory[ITEM_INDEX(dm_items[id])] = rule->allowed ? rule->start : 0;
	}
	if (client->pers.inventory[ITEM_INDEX(dm_items[RI_MINES])])
		PP_SelectPickedUpThrowable(client, dm_items[RI_MINES]);
	client->pers.weapon = dm_items[pp_rules.starting_weapon];
	client->pers.selected_item = ITEM_INDEX(client->pers.weapon);
}

/* Substitution is one hop. An explicit destination can be used even
 * when native map spawns of that item are hidden. */
static gitem_t *
DM_MapItem(edict_t *ent, gitem_t *item)
{
	const pp_item_rule_t *rule = dm_item_rules[ITEM_INDEX(item)];
	if (!rule)
		return item;
	if (rule->replace >= 0)
	{
		item = dm_items[rule->replace];
		if (!DM_ItemAllowed(item))
			return NULL;
		ent->classname = item->classname;
		ent->model = NULL;
		ent->style = ent->count = 0;
		if (rule->replace == RI_HEALTH)
		{
			ent->classname = "item_health";
			ent->model = "models/items/healing/medium/tris.md2";
			ent->count = 10;
		}
	}
	else if (!rule->map || !rule->allowed)
		return NULL;

	return item;
}

/* ====================================================================== */

void
DoRespawn(edict_t *ent)
{
	if (!ent)
	{
		return;
	}

	if (ent->team)
	{
		edict_t *master;
		int count;
		int choice;

		master = ent->teammaster;

		for (count = 0, ent = master; ent; ent = ent->chain, count++)
		{
		}

		choice = count ? randk() % count : 0;

		for (count = 0, ent = master; count < choice; ent = ent->chain, count++)
		{
		}
	}

	if (!ent)
	{
		return;
	}

	ent->solid = SOLID_TRIGGER;
	if (!ent->item || ent->item->pickup != Pickup_Health || !(ent->style & HEALTH_HIDDEN))
	{
		ent->svflags &= ~SVF_NOCLIENT;
		ent->s.event = EV_ITEM_RESPAWN;
	}
	gi.linkentity(ent);
}

void
SetRespawn(edict_t *ent, float delay)
{
	if (!ent)
	{
		return;
	}

	ent->flags |= FL_RESPAWN;
	ent->svflags |= SVF_NOCLIENT;
	ent->solid = SOLID_NOT;
	ent->nextthink = level.time + delay;
	ent->think = DoRespawn;
	gi.linkentity(ent);
}

/* ====================================================================== */

qboolean
Pickup_Powerup(edict_t *ent, edict_t *other)
{
	int quantity;

	if (!ent || !other)
	{
		return false;
	}

	quantity = other->client->pers.inventory[ITEM_INDEX(ent->item)];

	if (((skill->value == SKILL_MEDIUM) &&
		 (quantity >= 2)) || ((skill->value >= SKILL_HARD) && (quantity >= 1)))
	{
		return false;
	}

	if ((coop->value) && (ent->item->flags & IT_STAY_COOP) && (quantity > 0))
	{
		return false;
	}

	other->client->pers.inventory[ITEM_INDEX(ent->item)]++;

	if (deathmatch->value)
	{
		if (!(ent->spawnflags & DROPPED_ITEM))
		{
			SetRespawn(ent, ent->item->quantity);
		}
	}

	return true;
}

void
Drop_General(edict_t *ent, gitem_t *item)
{
	if (!ent || !item)
	{
		return;
	}

	Drop_Item(ent, item);
	ent->client->pers.inventory[ITEM_INDEX(item)]--;
	ValidateSelectedItem(ent);
}

/* ====================================================================== */

qboolean
Pickup_Adrenaline(edict_t *ent, edict_t *other)
{
	if (!ent || !other)
	{
		return false;
	}

	if (!deathmatch->value)
	{
		other->max_health += 1;
	}

	if (other->health < other->max_health)
	{
		DM_RecordPickup(other, DM_HEALTH, other->max_health - other->health);
		other->health = other->max_health;
	}

	if (!(ent->spawnflags & DROPPED_ITEM) && (deathmatch->value))
	{
		SetRespawn(ent, ent->item->quantity);
	}

	return true;
}

qboolean
Pickup_AncientHead(edict_t *ent, edict_t *other)
{
	if (!ent || !other)
	{
		return false;
	}

	other->max_health += 2;

	if (!(ent->spawnflags & DROPPED_ITEM) && (deathmatch->value))
	{
		SetRespawn(ent, ent->item->quantity);
	}

	return true;
}

static const char *const pack_supplies[] = {
	"Heavy Bullets", "Shells", "Napalm", "Grenades", "Rockets", "Sniper Rounds"
};

qboolean
AmmoPackHasRoom(const edict_t *player, qboolean backpack)
{
	int count = backpack ? ARRLEN(pack_supplies) : 2;
	for (int i = 0; i < count; i++)
	{
		const gitem_t *ammo = FindItem(pack_supplies[i]);
		if (ammo && player->client->pers.inventory[ITEM_INDEX(ammo)] < Ammo_Cap(player->client, ammo))
			return true;
	}
	return false;
}

static qboolean
Pickup_StockAmmoPack(edict_t *ent, edict_t *player, qboolean backpack)
{
	int i, count = backpack ? ARRLEN(pack_supplies) : 2;
	qboolean added = false;

	for (i = 0; i < count; ++i)
	{
		gitem_t *item = FindItem(pack_supplies[i]);
		if (item && Pickup_AddAmmo(ent, player, item, item->quantity))
		{
			added = true;
		}
	}
	return added;
}

static qboolean
Pickup_DeathmatchSprues(edict_t *ent, edict_t *player, int amount, int delay)
{
	if (level.intermissiontime || !Coop_IsStanding(player))
	{
		return false;
	}

	QM_CreditSprues(player, amount, true);
	DM_RecordPickup(player, DM_SPRUES_FOUND, amount);
	if (!(ent->spawnflags & (DROPPED_ITEM | DROPPED_PLAYER_ITEM)))
	{
		SetRespawn(ent, delay);
	}
	return true;
}

static qboolean
Pickup_Sprue(edict_t *ent, edict_t *other)
{
	if (deathmatch->value)
	{
		return Pickup_DeathmatchSprues(ent, other, 1, 30);
	}
	return QM_CollectSprue(other, !(ent->spawnflags & DROPPED_ITEM));
}

static qboolean
Pickup_SpruePack(edict_t *ent, edict_t *other)
{
	int amount = ent->count > 0 ? ent->count : 20;

	if (deathmatch->value)
	{
		return Pickup_DeathmatchSprues(ent, other, amount, 60);
	}
	if (!QM_Campaign() || level.intermissiontime)
	{
		return false;
	}

	QM_AwardSprues(amount, true);
	return true;
}

void
Sprue_Attract(edict_t *ent)
{
	edict_t *nearest = NULL;
	vec3_t direction;
	float distance = 80;
	int i;

	if (ent->timestamp && level.time >= ent->timestamp)
	{
		G_FreeEdict(ent);
		return;
	}

	ent->nextthink = level.time + FRAMETIME;
	if (ent->solid != SOLID_TRIGGER || ent->touch != Touch_Item || level.intermissiontime)
	{
		return;
	}

	for (i = 1; i <= game.maxclients; ++i)
	{
		edict_t *player = &g_edicts[i];
		vec3_t center, delta;
		float range;

		if (!Coop_IsStanding(player))
		{
			continue;
		}

		VectorAdd(player->mins, player->maxs, center);
		VectorMA(player->s.origin, 0.5f, center, center);
		VectorSubtract(center, ent->s.origin, delta);
		range = VectorLength(delta);
		if (range >= distance || gi.trace(ent->s.origin, ent->mins, ent->maxs,
				center, ent, MASK_SOLID).fraction < 1)
		{
			continue;
		}

		nearest = player;
		distance = range;
		VectorCopy(delta, direction);
	}

	if (!nearest)
	{
		if (ent->movetype == MOVETYPE_FLY)
		{
			ent->movetype = MOVETYPE_TOSS;
			VectorClear(ent->velocity);
		}
		return;
	}

	if (distance <= 12)
	{
		Touch_Item(ent, nearest, NULL, NULL);
		return;
	}

	ent->movetype = MOVETYPE_FLY;
	ent->groundentity = NULL;
	VectorScale(direction, Q_min(260 / distance, 1 / FRAMETIME), ent->velocity);
}

static void
DropLooseSprues(edict_t *monster, int count)
{
	gitem_t *item;
	vec3_t origin, mins = {-6, -6, -6}, maxs = {6, 6, 6};
	trace_t trace;
	int i;

	item = FindItemByClassname("item_sprue");
	VectorCopy(monster->s.origin, origin);
	origin[2] += Q_min(monster->mins[2] + 12, 0);
	trace = gi.trace(monster->s.origin, mins, maxs, origin, monster, MASK_SOLID);

	for (i = 0; i < count; ++i)
	{
		edict_t *drop = G_SpawnOptional();
		float angle, speed;

		if (!drop)
		{
			return;
		}

		drop->classname = item->classname;
		drop->item = item;
		drop->spawnflags = DROPPED_ITEM;
		drop->s.effects = item->world_model_flags;
		drop->s.renderfx = RF_GLOW;
		drop->s.modelindex = gi.modelindex(item->world_model);
		VectorCopy(mins, drop->mins);
		VectorCopy(maxs, drop->maxs);
		VectorCopy(trace.endpos, drop->s.origin);

		angle = (i + frandk()) * (2 * M_PI / count);
		speed = 60 + frandk() * 55;
		VectorSet(drop->velocity, cosf(angle) * speed, sinf(angle) * speed,
				175 + frandk() * 55);
		drop->solid = SOLID_TRIGGER;
		drop->movetype = MOVETYPE_TOSS;
		drop->touch = Touch_Item;
		drop->timestamp = level.time + 45;
		drop->think = deathmatch->value ? G_FreeEdict : Sprue_Attract;
		drop->nextthink = deathmatch->value ? drop->timestamp : level.time + 0.4f;
		gi.linkentity(drop);
	}
}

void
DM_DropSprues(edict_t *victim)
{
	if (DM_DeathDropAllowed(dm_items[RI_SPRUE]))
		DropLooseSprues(victim, 3);
}

void
DropMonsterSprues(edict_t *monster)
{
	if (QM_Campaign() && !level.intermissiontime)
	{
		DropLooseSprues(monster, monster->max_health >= 400 ? 15 : monster->max_health >= 100 ? 5 : 2);
	}
}

qboolean
Pickup_Bandolier(edict_t *ent, edict_t *other)
{
	gitem_t *item;
	int index;

	if (!ent || !other)
	{
		return false;
	}

	if (QM_Campaign() || deathmatch->value)
	{
		qboolean added = Pickup_StockAmmoPack(ent, other, false);
		if (added && deathmatch->value && !(ent->spawnflags & DROPPED_ITEM))
		{
			SetRespawn(ent, ent->item->quantity);
		}
		return added;
	}

	if (other->client->pers.max_bullets < 999)
	{
		other->client->pers.max_bullets = 999;
	}

	if (other->client->pers.max_shells < 999)
	{
		other->client->pers.max_shells = 999;
	}

	if (other->client->pers.max_cells < 999)
	{
		other->client->pers.max_cells = 999;
	}

	if (other->client->pers.max_slugs < 999)
	{
		other->client->pers.max_slugs = 999;
	}

	item = FindItem("Heavy Bullets");

	if (item)
	{
		index = ITEM_INDEX(item);
		other->client->pers.inventory[index] += item->quantity;

		if (other->client->pers.inventory[index] >
			other->client->pers.max_bullets)
		{
			other->client->pers.inventory[index] =
				other->client->pers.max_bullets;
		}
	}

	item = FindItem("Shells");

	if (item)
	{
		index = ITEM_INDEX(item);
		other->client->pers.inventory[index] += item->quantity;

		if (other->client->pers.inventory[index] >
			other->client->pers.max_shells)
		{
			other->client->pers.inventory[index] =
				other->client->pers.max_shells;
		}
	}

	if (!(ent->spawnflags & DROPPED_ITEM) && (deathmatch->value))
	{
		SetRespawn(ent, ent->item->quantity);
	}

	return true;
}

qboolean
Pickup_Pack(edict_t *ent, edict_t *other)
{
	gitem_t *item;
	int index;

	if (!ent || !other)
	{
		return false;
	}

	if (QM_Campaign() || deathmatch->value)
	{
		qboolean added = Pickup_StockAmmoPack(ent, other, true);
		if (added && deathmatch->value && !(ent->spawnflags & DROPPED_ITEM))
		{
			SetRespawn(ent, ent->item->quantity);
		}
		return added;
	}

	if (other->client->pers.max_bullets < 999)
	{
		other->client->pers.max_bullets = 999;
	}

	if (other->client->pers.max_shells < 999)
	{
		other->client->pers.max_shells = 999;
	}

	if (other->client->pers.max_rockets < 999)
	{
		other->client->pers.max_rockets = 999;
	}

	if (other->client->pers.max_grenades < 999)
	{
		other->client->pers.max_grenades = 999;
	}

	if (other->client->pers.max_cells < 999)
	{
		other->client->pers.max_cells = 999;
	}

	if (other->client->pers.max_slugs < 999)
	{
		other->client->pers.max_slugs = 999;
	}

	item = FindItem("Heavy Bullets");

	if (item)
	{
		index = ITEM_INDEX(item);
		other->client->pers.inventory[index] += item->quantity;

		if (other->client->pers.inventory[index] >
			other->client->pers.max_bullets)
		{
			other->client->pers.inventory[index] =
				other->client->pers.max_bullets;
		}
	}

	item = FindItem("Shells");

	if (item)
	{
		index = ITEM_INDEX(item);
		other->client->pers.inventory[index] += item->quantity;

		if (other->client->pers.inventory[index] >
			other->client->pers.max_shells)
		{
			other->client->pers.inventory[index] =
				other->client->pers.max_shells;
		}
	}

	item = FindItem("Cells");

	if (item)
	{
		index = ITEM_INDEX(item);
		other->client->pers.inventory[index] += item->quantity;

		if (other->client->pers.inventory[index] >
			other->client->pers.max_cells)
		{
			other->client->pers.inventory[index] =
				other->client->pers.max_cells;
		}
	}

	item = FindItem("Grenades");

	if (item)
	{
		index = ITEM_INDEX(item);
		other->client->pers.inventory[index] += item->quantity;

		if (other->client->pers.inventory[index] >
			other->client->pers.max_grenades)
		{
			other->client->pers.inventory[index] =
				other->client->pers.max_grenades;
		}
	}

	item = FindItem("Rockets");

	if (item)
	{
		index = ITEM_INDEX(item);
		other->client->pers.inventory[index] += item->quantity;

		if (other->client->pers.inventory[index] >
			other->client->pers.max_rockets)
		{
			other->client->pers.inventory[index] =
				other->client->pers.max_rockets;
		}
	}

	item = FindItem("Slugs");

	if (item)
	{
		index = ITEM_INDEX(item);
		other->client->pers.inventory[index] += item->quantity;

		if (other->client->pers.inventory[index] >
			other->client->pers.max_slugs)
		{
			other->client->pers.inventory[index] =
				other->client->pers.max_slugs;
		}
	}

	if (!(ent->spawnflags & DROPPED_ITEM) && (deathmatch->value))
	{
		SetRespawn(ent, ent->item->quantity);
	}

	return true;
}

/* ====================================================================== */

void
Use_Quad(edict_t *ent, gitem_t *item)
{
	int timeout;

	if (!ent || !item || !ent->client)
	{
		return;
	}

	ent->client->pers.inventory[ITEM_INDEX(item)]--;
	ValidateSelectedItem(ent);

	if (quad_drop_timeout_hack)
	{
		timeout = quad_drop_timeout_hack;
		quad_drop_timeout_hack = 0;
	}
	else
	{
		timeout = 300;
	}

	if (ent->client->quad_framenum > level.framenum)
	{
		ent->client->quad_framenum += timeout;
	}
	else
	{
		ent->client->quad_framenum = level.framenum + timeout;
	}

	gi.sound(ent, CHAN_ITEM, gi.soundindex("items/damage.wav"), 1, ATTN_NORM, 0);
}

/* ====================================================================== */

void
Use_Breather(edict_t *ent, gitem_t *item)
{
	if (!ent || !item || !ent->client)
	{
		return;
	}

	ent->client->pers.inventory[ITEM_INDEX(item)]--;
	ValidateSelectedItem(ent);

	if (ent->client->breather_framenum > level.framenum)
	{
		ent->client->breather_framenum += 300;
	}
	else
	{
		ent->client->breather_framenum = level.framenum + 300;
	}
}

/* ====================================================================== */

void
Use_Envirosuit(edict_t *ent, gitem_t *item)
{
	if (!ent || !item || !ent->client)
	{
		return;
	}

	ent->client->pers.inventory[ITEM_INDEX(item)]--;
	ValidateSelectedItem(ent);

	if (ent->client->enviro_framenum > level.framenum)
	{
		ent->client->enviro_framenum += 300;
	}
	else
	{
		ent->client->enviro_framenum = level.framenum + 300;
	}
}

/* ====================================================================== */

void
Use_Invulnerability(edict_t *ent, gitem_t *item)
{
	if (!ent || !item)
	{
		return;
	}

	ent->client->pers.inventory[ITEM_INDEX(item)]--;
	ValidateSelectedItem(ent);

	if (ent->client->invincible_framenum > level.framenum)
	{
		ent->client->invincible_framenum += 300;
	}
	else
	{
		ent->client->invincible_framenum = level.framenum + 300;
	}

	gi.sound(ent, CHAN_ITEM, gi.soundindex( "items/protect.wav"), 1, ATTN_NORM, 0);
}

/* ====================================================================== */

void
Use_Silencer(edict_t *ent, gitem_t *item)
{
	if (!ent || !item)
	{
		return;
	}

	ent->client->pers.inventory[ITEM_INDEX(item)]--;
	ValidateSelectedItem(ent);
	ent->client->silencer_shots += 30;
}

/* ====================================================================== */

qboolean
Pickup_Key(edict_t *ent, edict_t *other)
{
	if (!ent || !other)
	{
		return false;
	}

	if (coop->value)
	{
		if (strcmp(ent->classname, "key_power_cube") == 0)
		{
			if (other->client->pers.power_cubes &
				((ent->spawnflags & 0x0000ff00) >> 8))
			{
				return false;
			}

			other->client->pers.inventory[ITEM_INDEX(ent->item)]++;
			other->client->pers.power_cubes |=
				((ent->spawnflags & 0x0000ff00) >> 8);
		}
		else
		{
			if (other->client->pers.inventory[ITEM_INDEX(ent->item)])
			{
				return false;
			}

			other->client->pers.inventory[ITEM_INDEX(ent->item)] = 1;
		}

		return true;
	}

	other->client->pers.inventory[ITEM_INDEX(ent->item)]++;
	return true;
}

/* ====================================================================== */

int
Ammo_Cap(const gclient_t *client, const gitem_t *item)
{
	if (!client || !DM_ItemAllowed(item))
	{
		return 0;
	}

	return QM_AmmoCap(client, item->tag);
}

qboolean
Add_Ammo(edict_t *ent, gitem_t *item, int count)
{
	int index;
	int max;

	if (!ent || !item || !ent->client || DM_IsZombie(ent))
	{
		return false;
	}

	/* Quartermaster upgrade tiers set the limit for every ammo type. */
	max = Ammo_Cap(ent->client, item);
	index = ITEM_INDEX(item);

	if (ent->client->pers.inventory[index] >= max)
	{
		return false;
	}

	ent->client->pers.inventory[index] = Q_min(max,
		ent->client->pers.inventory[index] + count);
	return true;
}

qboolean
Pickup_AddAmmo(edict_t *pickup, edict_t *player, gitem_t *ammo, int amount)
{
	int *stock = &player->client->pers.inventory[ITEM_INDEX(ammo)];
	int before = *stock;

	qboolean arena = deathmatch->value && !((int)dmflags->value & DF_INFINITE_AMMO) &&
		!(pickup->spawnflags & (DROPPED_ITEM | DROPPED_PLAYER_ITEM));

	/* Only map pickups earn a bonus. Dropping and reclaiming ammo must not multiply it. */
	if (arena && (unsigned)ammo->tag < AMMO_TYPE_COUNT)
	{
		int space = Ammo_Cap(player->client, ammo) - before;
		if (space <= 0)
		{
			return false;
		}
		amount = QM_ApplyBonus(player->client, QM_BANDOLIER, amount,
			&player->client->deathmatch_round.ammo_remainder[ammo->tag]);
		amount = Q_min(amount, space);
	}
	if (!Add_Ammo(player, ammo, amount))
	{
		return false;
	}
	if (*stock > before)
	{
		PP_SelectPickedUpThrowable(player->client, ammo);
	}
	if (arena)
	{
		DM_RecordPickup(player, DM_AMMO, *stock - before);
	}
	return true;
}

qboolean
Pickup_Ammo(edict_t *ent, edict_t *other)
{
	if (!ent || !other)
	{
		return false;
	}

	int count = ent->count ? ent->count : ent->item->quantity;
	if (!(ent->spawnflags & (DROPPED_ITEM | DROPPED_PLAYER_ITEM)) &&
		(ent->item->tag == AMMO_LIGHT_BULLETS || ent->item->tag == AMMO_BULLETS ||
		 ent->item->tag == AMMO_SHELLS))
		count += count * Campaign_Rank(other, CP_SCAVENGER) / 5;
	if (!Pickup_AddAmmo(ent, other, ent->item, count))
	{
		return false;
	}

	if (ent->item->tag == AMMO_GRENADES)
	{
		PP_ShowTip(other, PP_TIP_QUICK_GRENADE, false);
	}
	else if (ent->item->tag == AMMO_PROX_MINES)
	{
		PP_ShowTip(other, PP_TIP_CYCLE_GRENADE, true);
	}

	if (!(ent->spawnflags & (DROPPED_ITEM | DROPPED_PLAYER_ITEM)) &&
		(deathmatch->value))
	{
		SetRespawn(ent, 30);
	}

	return true;
}

void
Drop_Ammo(edict_t *ent, gitem_t *item)
{
	edict_t *dropped;
	int index;

	if (!ent || !item)
	{
		return;
	}

	index = ITEM_INDEX(item);
	dropped = Drop_Item(ent, item);

	if (ent->client->pers.inventory[index] >= item->quantity)
	{
		dropped->count = item->quantity;
	}
	else
	{
		dropped->count = ent->client->pers.inventory[index];
	}

	if (ent->client->pers.weapon &&
		(ent->client->pers.weapon->tag == AMMO_GRENADES) &&
		(item->tag == AMMO_GRENADES) &&
		(ent->client->pers.inventory[index] - dropped->count <= 0))
	{
		gi.cprintf(ent, PRINT_HIGH, "Can't drop current weapon\n");
		G_FreeEdict(dropped);
		return;
	}

	ent->client->pers.inventory[index] -= dropped->count;
	ValidateSelectedItem(ent);
}

/* ====================================================================== */

void
MegaHealth_think(edict_t *self)
{
	if (!self)
	{
		return;
	}

	if (self->owner->health > self->owner->max_health)
	{
		self->nextthink = level.time + 1;
		self->owner->health -= 1;
		return;
	}

	if (!(self->spawnflags & DROPPED_ITEM) && (deathmatch->value))
	{
		SetRespawn(self, 20);
	}
	else
	{
		G_FreeEdict(self);
	}
}

qboolean
Pickup_Health(edict_t *ent, edict_t *other)
{
	int cap, before;

	if (!ent || !other)
	{
		return false;
	}

	cap = other->max_health;
	if (ent->style & HEALTH_IGNORE_MAX)
	{
		cap = QM_Campaign() ? cap + 100 : 0;
	}

	if (cap && other->health >= cap)
	{
		return false;
	}

	before = other->health;
	other->health += ent->count;
	if (!(ent->style & (HEALTH_IGNORE_MAX | HEALTH_TIMED)))
		other->health += ent->count * Campaign_Rank(other, CP_MEDIC) / 5;
	if (cap)
	{
		other->health = Q_min(other->health, cap);
	}
	DM_RecordPickup(other, DM_HEALTH, other->health - before);

	if (ent->style & HEALTH_TIMED)
	{
		ent->think = MegaHealth_think;
		ent->nextthink = level.time + 5;
		ent->owner = other;
		ent->flags |= FL_RESPAWN;
		ent->svflags |= SVF_NOCLIENT;
		ent->solid = SOLID_NOT;
	}
	else
	{
		if (!(ent->spawnflags & DROPPED_ITEM) && (deathmatch->value))
		{
			SetRespawn(ent, 30);
		}
	}

	return true;
}

/* ====================================================================== */

int
ArmorIndex(edict_t *ent)
{
	if (!ent || !ent->client)
	{
		return 0;
	}

	if (ent->client->pers.inventory[jacket_armor_index] > 0)
	{
		return jacket_armor_index;
	}

	if (ent->client->pers.inventory[combat_armor_index] > 0)
	{
		return combat_armor_index;
	}

	if (ent->client->pers.inventory[body_armor_index] > 0)
	{
		return body_armor_index;
	}

	return 0;
}

int
QM_ArmorPoints(edict_t *ent)
{
	int index = ArmorIndex(ent);

	return index ? ent->client->pers.inventory[index] : 0;
}

void
QM_AddArmor(edict_t *ent, int amount)
{
	int index = ArmorIndex(ent);
	int cap = QM_ArmorCap(ent->client);
	int *inventory = ent->client->pers.inventory;

	if (!index)
	{
		index = jacket_armor_index;
	}
	inventory[index] = Q_min(cap, inventory[index] + amount);
}

qboolean
Pickup_Armor(edict_t *ent, edict_t *other)
{
	int old_armor_index;
	gitem_armor_t *oldinfo;
	gitem_armor_t *newinfo;
	int newcount;
	float salvage;
	int salvagecount;
	int campaign_cap;
	int dm_armor_bonus;

	if (!ent || !other)
	{
		return false;
	}

	/* get info on new armor */
	newinfo = (gitem_armor_t *)ent->item->info;

	old_armor_index = ArmorIndex(other);
	campaign_cap = QM_ArmorCap(other->client);
	dm_armor_bonus = QM_DeathmatchArmorBonus(other->client);

	/* handle armor shards specially */
	if (ent->item->tag == ARMOR_SHARD)
	{
		if (campaign_cap)
		{
			if (QM_ArmorPoints(other) >= campaign_cap)
			{
				return false;
			}
			QM_AddArmor(other, 2);
		}
		else if (!old_armor_index)
		{
			if (!DM_ItemAllowed(&itemlist[jacket_armor_index]))
				return false;
			other->client->pers.inventory[jacket_armor_index] = 2;
		}
		else
		{
			other->client->pers.inventory[old_armor_index] += 2;
		}
	}
	else if (!old_armor_index) /* if player has no armor, just use it */
	{
		other->client->pers.inventory[ITEM_INDEX(ent->item)] =
			newinfo->base_count;
	}
	else /* use the better armor */
	{
		/* get info on old armor */
		if (old_armor_index == jacket_armor_index)
		{
			oldinfo = &jacketarmor_info;
		}
		else if (old_armor_index == combat_armor_index)
		{
			oldinfo = &combatarmor_info;
		}
		else
		{
			oldinfo = &bodyarmor_info;
		}

		if (newinfo->normal_protection > oldinfo->normal_protection)
		{
			/* calc new armor values */
			salvage = oldinfo->normal_protection / newinfo->normal_protection;
			salvagecount = salvage *
						   other->client->pers.inventory[old_armor_index];
			newcount = newinfo->base_count + salvagecount;

			newcount = Q_min(newcount, campaign_cap ? campaign_cap : newinfo->max_count + dm_armor_bonus);

			/* zero count of old armor so it goes away */
			other->client->pers.inventory[old_armor_index] = 0;

			/* change armor to new item with computed value */
			other->client->pers.inventory[ITEM_INDEX(ent->item)] = newcount;
		}
		else
		{
			/* calc new armor values */
			salvage = newinfo->normal_protection / oldinfo->normal_protection;
			salvagecount = salvage * newinfo->base_count;
			newcount = other->client->pers.inventory[old_armor_index] +
					   salvagecount;

			newcount = Q_min(newcount, campaign_cap ? campaign_cap : oldinfo->max_count + dm_armor_bonus);

			/* if we're already maxed out then we don't need the new armor */
			if (other->client->pers.inventory[old_armor_index] >= newcount)
			{
				return false;
			}

			/* update current armor value */
			other->client->pers.inventory[old_armor_index] = newcount;
		}
	}

	if (!(ent->spawnflags & DROPPED_ITEM) && (deathmatch->value))
	{
		SetRespawn(ent, 20);
	}

	return true;
}

/* ====================================================================== */

int
PowerArmorType(edict_t *ent)
{
	if (!ent)
	{
		return POWER_ARMOR_NONE;
	}

	if (!ent->client)
	{
		return POWER_ARMOR_NONE;
	}

	if (!(ent->flags & FL_POWER_ARMOR))
	{
		return POWER_ARMOR_NONE;
	}

	if (ent->client->pers.inventory[power_shield_index] > 0)
	{
		return POWER_ARMOR_SHIELD;
	}

	if (ent->client->pers.inventory[power_screen_index] > 0)
	{
		return POWER_ARMOR_SCREEN;
	}

	return POWER_ARMOR_NONE;
}

void
Use_PowerArmor(edict_t *ent, gitem_t *item)
{
	int index;

	if (!ent || !item)
	{
		return;
	}

	if (ent->flags & FL_POWER_ARMOR)
	{
		ent->flags &= ~FL_POWER_ARMOR;
		gi.sound(ent, CHAN_AUTO, gi.soundindex(
						"misc/power2.wav"), 1, ATTN_NORM, 0);
	}
	else
	{
		index = ITEM_INDEX(FindItem("cells"));

		if (!ent->client->pers.inventory[index])
		{
			gi.cprintf(ent, PRINT_HIGH, "No napalm for power armor.\n");
			return;
		}

		ent->flags |= FL_POWER_ARMOR;
		gi.sound(ent, CHAN_AUTO, gi.soundindex(
						"misc/power1.wav"), 1, ATTN_NORM, 0);
	}
}

qboolean
Pickup_PowerArmor(edict_t *ent, edict_t *other)
{
	int quantity;

	if (!ent || !other)
	{
		return false;
	}

	quantity = other->client->pers.inventory[ITEM_INDEX(ent->item)];

	other->client->pers.inventory[ITEM_INDEX(ent->item)]++;

	if (deathmatch->value)
	{
		if (!(ent->spawnflags & DROPPED_ITEM))
		{
			SetRespawn(ent, ent->item->quantity);
		}

		/* auto-use for DM only if we didn't already have one */
		if (!quantity)
		{
			ent->item->use(other, ent->item);
		}
	}

	return true;
}

void
Drop_PowerArmor(edict_t *ent, gitem_t *item)
{
	if (!ent || !item)
	{
		return;
	}

	if ((ent->flags & FL_POWER_ARMOR) &&
		(ent->client->pers.inventory[ITEM_INDEX(item)] == 1))
	{
		Use_PowerArmor(ent, item);
	}

	Drop_General(ent, item);
}

/* ====================================================================== */

qboolean
DM_CanPickup(const edict_t *player, const gitem_t *item)
{
	if (!DM_ItemAllowed(item)) return false;
	if (!DM_IsZombie(player)) return true;
	return !(item->flags & (IT_WEAPON | IT_AMMO)) &&
		item->pickup != Pickup_Pack && item->pickup != Pickup_Bandolier;
}

void
Touch_Item(edict_t *ent, edict_t *other, cplane_t *plane /* unused */, csurface_t *surf /* unused */)
{
	qboolean taken;

	if (!ent || !other)
	{
		return;
	}

	if (!other->client)
	{
		return;
	}

	if (other->health < 1)
	{
		return; /* dead people can't pickup */
	}

	if (!DM_CanPickup(other, ent->item) || !ent->item->pickup)
	{
		return; /* not a grabbable item? */
	}

	taken = ent->item->pickup(ent, other);
	if (other->svflags & SVF_BOT)
		Bot_PickupTouch(ent, other, taken);

	if (taken)
	{
		/* flash the screen */
		other->client->bonus_alpha = 0.25;

		/* show icon and name on status bar */
		other->client->ps.stats[STAT_PICKUP_ICON] =
			gi.imageindex(ent->item->icon);
		other->client->ps.stats[STAT_PICKUP_STRING] =
			CS_ITEMS + ITEM_INDEX(ent->item);
		other->client->pickup_msg_time = level.time + 3.0;

		/* change selected item */
		if (ent->item->use)
		{
			other->client->pers.selected_item =
				other->client->ps.stats[STAT_SELECTED_ITEM] =
				ITEM_INDEX(ent->item);
		}

		if (ent->item->pickup == Pickup_Health)
		{
			if (ent->noise_index)
			{
				/* Overlapping bites heal independently. Play just one sound
				 * for a player collecting several in the same step. */
				if (other->last_sound_time <= level.time)
				{
					gi.sound(other, CHAN_ITEM, ent->noise_index, 1, ATTN_NORM, 0);
					other->last_sound_time = level.time + 0.25f;
				}
			}
			else if (ent->count == 2)
			{
				gi.sound(other, CHAN_ITEM, gi.soundindex(
								"items/s_health.wav"), 1, ATTN_NORM, 0);
			}
			else if (ent->count == 10)
			{
				gi.sound(other, CHAN_ITEM, gi.soundindex(
								"items/n_health.wav"), 1, ATTN_NORM, 0);
			}
			else if (ent->count == 25)
			{
				gi.sound(other, CHAN_ITEM, gi.soundindex(
								"items/l_health.wav"), 1, ATTN_NORM, 0);
			}
			else /* (ent->count == 100) */
			{
				gi.sound(other, CHAN_ITEM, gi.soundindex(
								"items/m_health.wav"), 1, ATTN_NORM, 0);
			}
		}
		else if (ent->item->pickup_sound)
		{
			gi.sound(other, CHAN_ITEM, gi.soundindex(
							ent->item->pickup_sound), 1, ATTN_NORM, 0);
		}

		/* activate item instantly if appropriate */
		/* moved down here so activation sounds override the pickup sound */
		if (deathmatch->value)
		{
			if ((((int)dmflags->value & DF_INSTANT_ITEMS) &&
				 (ent->item->flags & IT_INSTANT_USE)) ||
				((ent->item->use == Use_Quad) &&
				 (ent->spawnflags & DROPPED_PLAYER_ITEM)))
			{
				if ((ent->item->use == Use_Quad) &&
					(ent->spawnflags & DROPPED_PLAYER_ITEM))
				{
					quad_drop_timeout_hack =
						(ent->nextthink - level.time) / FRAMETIME;
				}

				if (ent->item->use)
				{
					ent->item->use(other, ent->item);
				}
			}
		}
	}

	if (!(ent->spawnflags & ITEM_TARGETS_USED))
	{
		G_UseTargets(ent, other);
		ent->spawnflags |= ITEM_TARGETS_USED;
	}

	if (!taken)
	{
		return;
	}

	if (!((coop->value) &&
		  (ent->item->flags & IT_STAY_COOP)) ||
		(ent->spawnflags & (DROPPED_ITEM | DROPPED_PLAYER_ITEM)))
	{
		if (ent->flags & FL_RESPAWN)
		{
			ent->flags &= ~FL_RESPAWN;
		}
		else
		{
			G_FreeEdict(ent);
		}
	}
}

/* ====================================================================== */

void
drop_temp_touch(edict_t *ent, edict_t *other, cplane_t *plane, csurface_t *surf)
{
	if (!ent || !other)
	{
		return;
	}

	if (other == ent->owner)
	{
		return;
	}

	/* plane and surf are unused in Touch_Item
	   but since the function is part of the
	   game <-> client interface dropping
	   them is too much pain. */
	Touch_Item(ent, other, plane, surf);
}

void
drop_make_touchable(edict_t *ent)
{
	if (!ent)
	{
		return;
	}

	ent->touch = Touch_Item;

	if (deathmatch->value)
	{
		ent->nextthink = level.time + 29;
		ent->think = G_FreeEdict;
	}
}

edict_t *
Drop_Item(edict_t *ent, gitem_t *item)
{
	edict_t *dropped;
	vec3_t forward, right;
	vec3_t offset;

	if (!ent || !item)
	{
		return NULL;
	}

	dropped = G_Spawn();

	dropped->classname = item->classname;
	dropped->item = item;
	dropped->spawnflags = DROPPED_ITEM;
	dropped->s.effects = item->world_model_flags;
	dropped->s.renderfx = RF_GLOW;

	if (frandk() > 0.5)
	{
		dropped->s.angles[1] += frandk()*45;
	}
	else
	{
		dropped->s.angles[1] -= frandk()*45;
	}

	VectorSet (dropped->mins, -16, -16, -16);
	VectorSet (dropped->maxs, 16, 16, 16);
	gi.setmodel(dropped, dropped->item->world_model);
	dropped->solid = SOLID_TRIGGER;
	dropped->movetype = MOVETYPE_TOSS;
	dropped->touch = drop_temp_touch;
	dropped->owner = ent;

	if (ent->client)
	{
		trace_t trace;

		AngleVectors(ent->client->v_angle, forward, right, NULL);
		VectorSet(offset, 24, 0, -16);
		G_ProjectSource(ent->s.origin, offset, forward, right,
				dropped->s.origin);
		trace = gi.trace(ent->s.origin, dropped->mins, dropped->maxs,
				dropped->s.origin, ent, CONTENTS_SOLID);
		VectorCopy(trace.endpos, dropped->s.origin);
	}
	else
	{
		AngleVectors(ent->s.angles, forward, right, NULL);
		VectorCopy(ent->s.origin, dropped->s.origin);
	}

	VectorScale(forward, 100, dropped->velocity);
	dropped->velocity[2] = 300;

	dropped->think = drop_make_touchable;
	dropped->nextthink = level.time + 1;

	gi.linkentity(dropped);

	return dropped;
}

void
Use_Item(edict_t *ent, edict_t *other /* unused */, edict_t *activator /* unused */)
{
	if (!ent)
	{
		return;
	}

	ent->svflags &= ~SVF_NOCLIENT;
	ent->use = NULL;

	if (ent->spawnflags & ITEM_NO_TOUCH)
	{
		ent->solid = SOLID_BBOX;
		ent->touch = NULL;
	}
	else
	{
		ent->solid = SOLID_TRIGGER;
		ent->touch = Touch_Item;
	}

	gi.linkentity(ent);
}

/* ====================================================================== */

void
droptofloor(edict_t *ent)
{
	trace_t tr;
	vec3_t dest;
	float *v;

	if (!ent)
	{
		return;
	}

	if (ent->item->pickup == Pickup_Sprue)
	{
		VectorSet(ent->mins, -6, -6, -6);
		VectorSet(ent->maxs, 6, 6, 6);
		if (!deathmatch->value)
		{
			ent->think = Sprue_Attract;
			ent->nextthink = level.time + FRAMETIME;
		}
	}
	else
	{
		VectorSet(ent->mins, -15, -15, -15);
		VectorSet(ent->maxs, 15, 15, 15);
	}

	if (ent->model)
	{
		gi.setmodel(ent, ent->model);
	}
	else
	{
		gi.setmodel(ent, ent->item->world_model);
	}

	ent->solid = SOLID_TRIGGER;
	ent->movetype = MOVETYPE_TOSS;
	ent->touch = Touch_Item;

	v = tv(0, 0, -128);
	VectorAdd(ent->s.origin, v, dest);

	tr = gi.trace(ent->s.origin, ent->mins, ent->maxs, dest, ent, MASK_SOLID);

	if (tr.startsolid)
	{
		gi.dprintf("droptofloor: %s startsolid at %s\n", ent->classname,
				vtos(ent->s.origin));
		G_FreeEdict(ent);
		return;
	}

	VectorCopy(tr.endpos, ent->s.origin);

	/* The consist is still parked, facing +X, while map items settle.
	 * Keep normal item touch and respawn logic, but let the car own motion. */
	if (tr.fraction < 1 && G_IsRailcar(tr.ent) && ent->think != Sprue_Attract)
	{
		ent->movetarget = tr.ent;
		ent->s.renderfx |= RF_PP_RAIL;
		VectorSubtract(ent->s.origin, tr.ent->s.origin, ent->move_origin);
		ent->movetype = MOVETYPE_NONE;
	}

	if (ent->team)
	{
		ent->flags &= ~FL_TEAMSLAVE;
		ent->chain = ent->teamchain;
		ent->teamchain = NULL;

		ent->svflags |= SVF_NOCLIENT;
		ent->solid = SOLID_NOT;

		if (ent == ent->teammaster)
		{
			ent->nextthink = level.time + FRAMETIME;
			ent->think = DoRespawn;
		}
	}

	if (ent->spawnflags & ITEM_NO_TOUCH)
	{
		ent->solid = SOLID_BBOX;
		ent->touch = NULL;
		ent->s.effects &= ~EF_ROTATE;
		ent->s.renderfx &= ~RF_GLOW;
	}

	if (ent->spawnflags & ITEM_TRIGGER_SPAWN)
	{
		ent->svflags |= SVF_NOCLIENT;
		ent->solid = SOLID_NOT;
		ent->use = Use_Item;
	}

	gi.linkentity(ent);
}

/*
 * Precaches all data needed for a given item.
 * This will be called for each item spawned in a level,
 * and for each item in each client's inventory.
 */
void
PrecacheItem(gitem_t *it)
{
	char *s, *start;
	char data[MAX_QPATH];
	int len;
	gitem_t *ammo;

	if (!it)
	{
		return;
	}

	if (it->pickup_sound)
	{
		gi.soundindex(it->pickup_sound);
	}

	if (it->world_model)
	{
		gi.modelindex(it->world_model);
	}

	if (it->view_model)
	{
		gi.modelindex(it->view_model);
	}

	if (it->icon)
	{
		gi.imageindex(it->icon);
	}

	/* parse everything for its ammo */
	if (it->ammo && it->ammo[0])
	{
		ammo = FindItem(it->ammo);

		if (ammo != it)
		{
			PrecacheItem(ammo);
		}
	}

	/* parse the space seperated precache string for other items */
	s = it->precaches;

	if (!s || !s[0])
	{
		return;
	}

	while (*s)
	{
		start = s;

		while (*s && *s != ' ')
		{
			s++;
		}

		len = s - start;

		if ((len >= MAX_QPATH) || (len < 5))
		{
			gi.error("PrecacheItem: %s has bad precache string", it->classname);
			return;
		}

		memcpy(data, start, len);
		data[len] = 0;

		if (*s)
		{
			s++;
		}

		/* determine type based on extension */
		if (!strcmp(data + len - 3, "md2"))
		{
			gi.modelindex(data);
		}
		else if (!strcmp(data + len - 3, "sp2"))
		{
			gi.modelindex(data);
		}
		else if (!strcmp(data + len - 3, "wav"))
		{
			gi.soundindex(data);
		}

		if (!strcmp(data + len - 3, "pcx"))
		{
			gi.imageindex(data);
		}
	}
}

void
PrecacheAddedWeapons(void)
{
	gitem_t *knife = FindItem("Knife");
	gitem_t *smg = FindItem("SMG");
	gitem_t *thunderhead = FindItem("Thunderhead");
	gitem_t *light_bullets = FindItem("Light Bullets");
	gitem_t *mines = FindItemByClassname("ammo_prox_mines");

	/* The campaign pistol is never a world pickup. In deathmatch it can
	 * now be placed, dropped on death or used as a replacement. */
	dm_items[RI_PISTOL]->pickup = deathmatch->value ? Pickup_Weapon : NULL;
	if (deathmatch->value)
	{
		for (int id = 0; id < RI_COUNT; ++id)
		{
			if (pp_rules.items[id].allowed && pp_rules.items[id].start)
				PrecacheItem(dm_items[id]);
		}
	}

	gi.configstring(CS_ITEMS + ITEM_INDEX(knife), knife->pickup_name);
	PrecacheItem(knife);
	gi.configstring(CS_ITEMS + ITEM_INDEX(smg), smg->pickup_name);
	PrecacheItem(smg);
	gi.configstring(CS_ITEMS + ITEM_INDEX(thunderhead), thunderhead->pickup_name);
	PrecacheItem(thunderhead);
	gi.configstring(CS_ITEMS + ITEM_INDEX(light_bullets), light_bullets->pickup_name);
	gi.configstring(CS_ITEMS + ITEM_INDEX(mines), mines->pickup_name);
	PrecacheItem(mines);

	if (coop->value || deathmatch->value)
	{
		gi.modelindex("#w_knife.md2");
		gi.modelindex("#w_smg.md2");
		gi.modelindex("#w_thunderhead.md2");
	}
}

void
PrecacheSprues(void)
{
	if (QM_Campaign() || deathmatch->value)
	{
		gitem_t *pack = FindItemByClassname("item_sprue_pack");
		gitem_t *sprue = FindItemByClassname("item_sprue");

		gi.configstring(CS_ITEMS + ITEM_INDEX(pack), pack->pickup_name);
		gi.configstring(CS_ITEMS + ITEM_INDEX(sprue), sprue->pickup_name);
		PrecacheItem(pack);
		PrecacheItem(sprue);
	}
}

/*
 * ============
 * Sets the clipping size and
 * plants the object on the floor.
 *
 * Items can't be immediately dropped
 * to floor, because they might be on
 * an entity that hasn't spawned yet.
 * ============
 */
void
SpawnItem(edict_t *ent, gitem_t *item)
{
	if (!ent || !item)
	{
		return;
	}

	if (deathmatch->value)
	{
		item = DM_MapItem(ent, item);
		if (!item)
		{
			G_FreeEdict(ent);
			return;
		}
	}

	if ((item->pickup == Pickup_Sprue || item->pickup == Pickup_SpruePack) &&
		!deathmatch->value && !QM_Campaign())
	{
		G_FreeEdict(ent);
		return;
	}

	PrecacheItem(item);

	if (ent->spawnflags)
	{
		if (strcmp(ent->classname, "key_power_cube") != 0)
		{
			ent->spawnflags = 0;
			gi.dprintf("%s at %s has invalid spawnflags set\n",
					ent->classname, vtos(ent->s.origin));
		}
	}

	/* some items will be prevented in deathmatch */
	if (deathmatch->value)
	{
		if ((int)dmflags->value & DF_NO_ARMOR)
		{
			if ((item->pickup == Pickup_Armor) ||
				(item->pickup == Pickup_PowerArmor))
			{
				G_FreeEdict(ent);
				return;
			}
		}

		if ((int)dmflags->value & DF_NO_ITEMS)
		{
			if (item->pickup == Pickup_Powerup)
			{
				G_FreeEdict(ent);
				return;
			}
		}

		if ((int)dmflags->value & DF_NO_HEALTH)
		{
			if ((item->pickup == Pickup_Health) ||
				(item->pickup == Pickup_Adrenaline) ||
				(item->pickup == Pickup_AncientHead))
			{
				G_FreeEdict(ent);
				return;
			}
		}

		if ((int)dmflags->value & DF_INFINITE_AMMO)
		{
			if ((item->flags == IT_AMMO) ||
				(strcmp(ent->classname, "weapon_bfg") == 0))
			{
				G_FreeEdict(ent);
				return;
			}
		}
	}

	if (coop->value && !(ent->spawnflags & ITEM_NO_TOUCH) && (strcmp(ent->classname, "key_power_cube") == 0))
	{
		ent->spawnflags |= (1 << (8 + level.power_cubes));
		level.power_cubes++;
	}

	/* don't let them drop items that stay in a coop game */
	if ((coop->value) && (item->flags & IT_STAY_COOP))
	{
		item->drop = NULL;
	}

	ent->item = item;
	ent->nextthink = level.time + 2 * FRAMETIME; /* items start after other solids */
	ent->think = droptofloor;
	ent->s.effects = item->world_model_flags;
	ent->s.renderfx = RF_GLOW;

	if (ent->model)
	{
		gi.modelindex(ent->model);
	}
}

/* ====================================================================== */

static const gitem_t gameitemlist[] = {
	{
		NULL
	}, /* leave index 0 alone */

	/* QUAKED item_armor_body (.3 .3 1) (-16 -16 -16) (16 16 16) */
	{
		"item_armor_body",
		Pickup_Armor,
		NULL,
		NULL,
		NULL,
		"misc/ar1_pkup.wav",
		"models/items/armor/body/tris.md2", EF_ROTATE,
		NULL,
		"i_bodyarmor",
		"Body Armor",
		3,
		0,
		NULL,
		IT_ARMOR,
		0,
		&bodyarmor_info,
		ARMOR_BODY,
		""
	},

	/* QUAKED item_armor_combat (.3 .3 1) (-16 -16 -16) (16 16 16) */
	{
		"item_armor_combat",
		Pickup_Armor,
		NULL,
		NULL,
		NULL,
		"misc/ar1_pkup.wav",
		"models/items/armor/combat/tris.md2", EF_ROTATE,
		NULL,
		"i_combatarmor",
		"Combat Armor",
		3,
		0,
		NULL,
		IT_ARMOR,
		0,
		&combatarmor_info,
		ARMOR_COMBAT,
		""
	},

	/* QUAKED item_armor_jacket (.3 .3 1) (-16 -16 -16) (16 16 16) */
	{
		"item_armor_jacket",
		Pickup_Armor,
		NULL,
		NULL,
		NULL,
		"misc/ar1_pkup.wav",
		"models/items/armor/jacket/tris.md2", EF_ROTATE,
		NULL,
		"i_jacketarmor",
		"Jacket Armor",
		3,
		0,
		NULL,
		IT_ARMOR,
		0,
		&jacketarmor_info,
		ARMOR_JACKET,
		""
	},

	/* QUAKED item_armor_shard (.3 .3 1) (-16 -16 -16) (16 16 16) */
	{
		"item_armor_shard",
		Pickup_Armor,
		NULL,
		NULL,
		NULL,
		"misc/ar2_pkup.wav",
		"models/items/armor/shard/tris.md2", EF_ROTATE,
		NULL,
		"i_jacketarmor",
		"Armor Shard",
		3,
		0,
		NULL,
		IT_ARMOR,
		0,
		NULL,
		ARMOR_SHARD,
		""
	},

	/* QUAKED item_power_screen (.3 .3 1) (-16 -16 -16) (16 16 16) */
	{
		"item_power_screen",
		Pickup_PowerArmor,
		Use_PowerArmor,
		Drop_PowerArmor,
		NULL,
		"misc/ar3_pkup.wav",
		"models/items/armor/screen/tris.md2", EF_ROTATE,
		NULL,
		"i_powerscreen",
		"Power Screen",
		0,
		60,
		NULL,
		IT_ARMOR,
		0,
		NULL,
		0,
		""
	},

	/* QUAKED item_power_shield (.3 .3 1) (-16 -16 -16) (16 16 16) */
	{
		"item_power_shield",
		Pickup_PowerArmor,
		Use_PowerArmor,
		Drop_PowerArmor,
		NULL,
		"misc/ar3_pkup.wav",
		"models/items/armor/shield/tris.md2", EF_ROTATE,
		NULL,
		"i_powershield",
		"Power Shield",
		0,
		60,
		NULL,
		IT_ARMOR,
		0,
		NULL,
		0,
		"misc/power2.wav misc/power1.wav"
	},

	/* weapon_blaster (.3 .3 1) (-16 -16 -16) (16 16 16)
	   always owned, never in the world */
	{
		"weapon_blaster",
		NULL,
		Use_Weapon,
		NULL,
		Weapon_Blaster,
		"misc/w_pkup.wav",
		"models/weapons/g_blast/tris.md2", EF_ROTATE,
		"models/weapons/v_blast/tris.md2",
		"w_blaster",
		"Pistol",
		0,
		1,
		"Light Bullets",
		IT_WEAPON | IT_STAY_COOP,
		WEAP_BLASTER,
		NULL,
		0,
		"weapons/pistol1.wav weapons/pistol2.wav weapons/pistol3.wav weapons/pistol4.wav"
	},

	/* QUAKED weapon_shotgun (.3 .3 1) (-16 -16 -16) (16 16 16) */
	{
		"weapon_shotgun",
		Pickup_Weapon,
		Use_Weapon,
		Drop_Weapon,
		Weapon_Shotgun,
		"misc/w_pkup.wav",
		"models/weapons/g_shotg/tris.md2", EF_ROTATE,
		"models/weapons/v_shotg/tris.md2",
		"w_shotgun",
		"Shotgun",
		0,
		1,
		"Shells",
		IT_WEAPON | IT_STAY_COOP,
		WEAP_SHOTGUN,
		NULL,
		0,
		"weapons/shotgf1b.wav weapons/pp_shotgun_pump.wav"
	},

	/* QUAKED weapon_supershotgun (.3 .3 1) (-16 -16 -16) (16 16 16) */
	{
		"weapon_supershotgun",
		Pickup_Weapon,
		Use_Weapon,
		Drop_Weapon,
		Weapon_SuperShotgun,
		"misc/w_pkup.wav",
		"models/weapons/g_shotg2/tris.md2", EF_ROTATE,
		"models/weapons/v_shotg2/tris.md2",
		"w_sshotgun",
		"Double Barrel Shotgun",
		0,
		2,
		"Shells",
		IT_WEAPON | IT_STAY_COOP,
		WEAP_SUPERSHOTGUN,
		NULL,
		0,
		"weapons/sshotf1b.wav"
	},

	/* QUAKED weapon_machinegun (.3 .3 1) (-16 -16 -16) (16 16 16) */
	{
		"weapon_machinegun",
		Pickup_Weapon,
		Use_Weapon,
		Drop_Weapon,
		Weapon_Machinegun,
		"misc/w_pkup.wav",
		"models/weapons/g_machn/tris.md2", EF_ROTATE,
		"models/weapons/v_machn/tris.md2",
		"w_machinegun",
		"Rifle",
		0,
		1,
		"Heavy Bullets",
		IT_WEAPON | IT_STAY_COOP,
		WEAP_MACHINEGUN,
		NULL,
		0,
		"weapons/machgf1b.wav weapons/machgf2b.wav weapons/machgf3b.wav weapons/machgf4b.wav weapons/machgf5b.wav"
	},

	/* QUAKED weapon_chaingun (.3 .3 1) (-16 -16 -16) (16 16 16) */
	{
		"weapon_chaingun",
		Pickup_Weapon,
		Use_Weapon,
		Drop_Weapon,
		Weapon_Chaingun,
		"misc/w_pkup.wav",
		"models/weapons/g_chain/tris.md2", EF_ROTATE,
		"models/weapons/v_chain/tris.md2",
		"w_chaingun",
		"Heavy Machinegun",
		0,
		1,
		"Heavy Bullets",
		IT_WEAPON | IT_STAY_COOP,
		WEAP_CHAINGUN,
		NULL,
		0,
		"weapons/m601.wav weapons/m602.wav weapons/m603.wav weapons/m604.wav weapons/m605.wav"
	},

	/* QUAKED ammo_grenades (.3 .3 1) (-16 -16 -16) (16 16 16) */
	{
		"ammo_grenades",
		Pickup_Ammo,
		NULL,
		Drop_Ammo,
		Weapon_Grenade,
		"misc/am_pkup.wav",
		"models/items/ammo/grenades/medium/tris.md2", 0,
		"models/weapons/v_handgr/tris.md2",
		"a_grenades",
		"Grenades",
		3,
		2,
		"grenades",
		IT_AMMO,
		WEAP_GRENADES,
		NULL,
		AMMO_GRENADES,
		"weapons/hgrent1a.wav weapons/hgrena1b.wav weapons/hgrenc1b.wav weapons/hgrenb1a.wav weapons/hgrenb2a.wav "
	},

	/* QUAKED ammo_gl_rounds (.3 .3 1) (-16 -16 -16) (16 16 16) */
	{
		"ammo_gl_rounds",
		Pickup_Ammo,
		NULL,
		Drop_Ammo,
		NULL,
		"misc/am_pkup.wav",
		"models/items/ammo/gl_ammo/medium/tris.md2", 0,
		NULL,
		"a_gl_rounds.png",
		"GL Ammo",
		3,
		5,
		NULL,
		IT_AMMO,
		0,
		NULL,
		AMMO_GL_ROUNDS,
		""
	},

	/* QUAKED weapon_grenadelauncher (.3 .3 1) (-16 -16 -16) (16 16 16) */
	{
		"weapon_grenadelauncher",
		Pickup_Weapon,
		Use_Weapon,
		Drop_Weapon,
		Weapon_GrenadeLauncher,
		"misc/w_pkup.wav",
		"models/weapons/g_launch/tris.md2", EF_ROTATE,
		"models/weapons/v_launch/tris.md2",
		"w_glauncher",
		"Grenade Launcher",
		0,
		1,
		"GL Ammo",
		IT_WEAPON | IT_STAY_COOP,
		WEAP_GRENADELAUNCHER,
		NULL,
		0,
		"models/objects/grenade/tris.md2 weapons/grenlf1a.wav weapons/grenlr1b.wav weapons/grenlb1b.wav"
	},

	/* QUAKED weapon_rocketlauncher (.3 .3 1) (-16 -16 -16) (16 16 16) */
	{
		"weapon_rocketlauncher",
		Pickup_Weapon,
		Use_Weapon,
		Drop_Weapon,
		Weapon_RocketLauncher,
		"misc/w_pkup.wav",
		"models/weapons/g_rocket/tris.md2", EF_ROTATE,
		"models/weapons/v_rocket/tris.md2",
		"w_rlauncher",
		"Rocket Launcher",
		0,
		1,
		"Rockets",
		IT_WEAPON | IT_STAY_COOP,
		WEAP_ROCKETLAUNCHER,
		NULL,
		0,
		"models/objects/rocket/tris.md2 weapons/rockfly.wav weapons/rocklf1a.wav weapons/rocklr1b.wav models/objects/debris2/tris.md2"
	},

	/* QUAKED weapon_hyperblaster (.3 .3 1) (-16 -16 -16) (16 16 16) */
	/* M1 Flamethrower - uses cells */
	{
		"weapon_hyperblaster",
		Pickup_Weapon,
		Use_Weapon,
		Drop_Weapon,
		Weapon_HyperBlaster,
		"misc/w_pkup.wav",
		"models/weapons/g_hyperb/tris.md2", EF_ROTATE,
		"models/weapons/v_hyperb/tris.md2",
		"w_hyperblaster",
		"M1 Flamethrower",
		0,
		1,
		"Napalm",
		IT_WEAPON | IT_STAY_COOP,
		WEAP_HYPERBLASTER,
		NULL,
		0,
		"weapons/hyprbu1a.wav weapons/hyprbl1a.wav weapons/hyprbf1a.wav weapons/hyprbd1a.wav misc/lasfly.wav"
	},

	/* QUAKED weapon_railgun (.3 .3 1) (-16 -16 -16) (16 16 16) */
	{
		"weapon_railgun",
		Pickup_Weapon,
		Use_Weapon,
		Drop_Weapon,
		Weapon_Railgun,
		"misc/w_pkup.wav",
		"models/weapons/g_rail/tris.md2", EF_ROTATE,
		"models/weapons/v_rail/tris.md2",
		"w_railgun",
		"Sniper Rifle",
		0,
		1,
		"Sniper Rounds",
		IT_WEAPON | IT_STAY_COOP,
		WEAP_RAILGUN,
		NULL,
		0,
		"weapons/rg_hum.wav"
	},

	/* QUAKED weapon_bfg (.3 .3 1) (-16 -16 -16) (16 16 16) */
	/* Mortar Cannon - normally comes with its own rounds */
	{
		"weapon_bfg",
		Pickup_Weapon,
		Use_Weapon,
		Drop_Weapon,
		Weapon_BFG,
		"misc/w_pkup.wav",
		"models/weapons/g_bfg/tris.md2", EF_ROTATE,
		"models/weapons/v_bfg/tris.md2",
		"w_bfg",
		"Mortar Cannon",
		0,
		1,
		"Mortar Rounds",
		IT_WEAPON | IT_STAY_COOP,
		WEAP_BFG,
		NULL,
		0,
		"models/objects/mortar/tris.md2 sprites/s_bfg1.sp2 sprites/s_bfg2.sp2 sprites/s_bfg3.sp2 weapons/bfg__f1y.wav weapons/bfg__l1a.wav weapons/bfg__x1b.wav weapons/bfg_hum.wav weapons/mortar_whistle.wav"
	},

	/* QUAKED ammo_shells (.3 .3 1) (-16 -16 -16) (16 16 16) */
	{
		"ammo_shells",
		Pickup_Ammo,
		NULL,
		Drop_Ammo,
		NULL,
		"misc/am_pkup.wav",
		"models/items/ammo/shells/medium/tris.md2", 0,
		NULL,
		"a_shells",
		"Shells",
		3,
		10,
		NULL,
		IT_AMMO,
		0,
		NULL,
		AMMO_SHELLS,
		""
	},

	/* QUAKED ammo_bullets (.3 .3 1) (-16 -16 -16) (16 16 16) */
	{
		"ammo_bullets",
		Pickup_Ammo,
		NULL,
		Drop_Ammo,
		NULL,
		"misc/am_pkup.wav",
		"models/items/ammo/bullets/medium/tris.md2", 0,
		NULL,
		"a_bullets",
		"Heavy Bullets",
		3,
		50,
		NULL,
		IT_AMMO,
		0,
		NULL,
		AMMO_BULLETS,
		""
	},

	/* QUAKED ammo_cells (.3 .3 1) (-16 -16 -16) (16 16 16) */
	{
		"ammo_cells",
		Pickup_Ammo,
		NULL,
		Drop_Ammo,
		NULL,
		"misc/am_pkup.wav",
		"models/items/ammo/cells/medium/tris.md2", 0,
		NULL,
		"a_cells",
		"Napalm",
		3,
		50,
		NULL,
		IT_AMMO,
		0,
		NULL,
		AMMO_CELLS,
		""
	},

	/* QUAKED ammo_rockets (.3 .3 1) (-16 -16 -16) (16 16 16) */
	{
		"ammo_rockets",
		Pickup_Ammo,
		NULL,
		Drop_Ammo,
		NULL,
		"misc/am_pkup.wav",
		"models/items/ammo/rockets/medium/tris.md2", 0,
		NULL,
		"a_rockets",
		"Rockets",
		3,
		5,
		NULL,
		IT_AMMO,
		0,
		NULL,
		AMMO_ROCKETS,
		""
	},

	/* QUAKED ammo_slugs (.3 .3 1) (-16 -16 -16) (16 16 16) */
	{
		"ammo_slugs",
		Pickup_Ammo,
		NULL,
		Drop_Ammo,
		NULL,
		"misc/am_pkup.wav",
		"models/items/ammo/slugs/medium/tris.md2", 0,
		NULL,
		"a_slugs",
		"Sniper Rounds",
		3,
		10,
		NULL,
		IT_AMMO,
		0,
		NULL,
		AMMO_SLUGS,
		""
	},

	/* QUAKED ammo_mortar_rounds (.3 .3 1) (-16 -16 -16) (16 16 16) */
	{
		"ammo_mortar_rounds",
		Pickup_Ammo,
		NULL,
		NULL,
		NULL,
		"misc/am_pkup.wav",
		"models/items/ammo/mortar/tris.md2", 0,
		NULL,
		"a_mortar",
		"Mortar Rounds",
		3,
		3,
		NULL,
		IT_AMMO,
		0,
		NULL,
		AMMO_MORTAR,
		""
	},

	/* QUAKED item_quad (.3 .3 1) (-16 -16 -16) (16 16 16) */
	{
		"item_quad",
		Pickup_Powerup,
		Use_Quad,
		Drop_General,
		NULL,
		"items/pkup.wav",
		"models/items/quaddama/tris.md2", EF_ROTATE,
		NULL,
		"p_quad",
		"Quad Damage",
		2,
		60,
		NULL,
		IT_POWERUP | IT_INSTANT_USE,
		0,
		NULL,
		0,
		"items/damage.wav items/damage2.wav items/damage3.wav"
	},

	/* QUAKED item_invulnerability (.3 .3 1) (-16 -16 -16) (16 16 16) */
	{
		"item_invulnerability",
		Pickup_Powerup,
		Use_Invulnerability,
		Drop_General,
		NULL,
		"items/pkup.wav",
		"models/items/invulner/tris.md2", EF_ROTATE,
		NULL,
		"p_invulnerability",
		"Invulnerability",
		2,
		300,
		NULL,
		IT_POWERUP | IT_INSTANT_USE,
		0,
		NULL,
		0,
		"items/protect.wav items/protect2.wav items/protect4.wav"
	},

	/* QUAKED item_silencer (.3 .3 1) (-16 -16 -16) (16 16 16) */
	{
		"item_silencer",
		Pickup_Powerup,
		Use_Silencer,
		Drop_General,
		NULL,
		"items/pkup.wav",
		"models/items/silencer/tris.md2", EF_ROTATE,
		NULL,
		"p_silencer",
		"Silencer",
		2,
		60,
		NULL,
		IT_POWERUP | IT_INSTANT_USE,
		0,
		NULL,
		0,
		""
	},

	/* QUAKED item_breather (.3 .3 1) (-16 -16 -16) (16 16 16) */
	{
		"item_breather",
		Pickup_Powerup,
		Use_Breather,
		Drop_General,
		NULL,
		"items/pkup.wav",
		"models/items/breather/tris.md2", EF_ROTATE,
		NULL,
		"p_rebreather",
		"Rebreather",
		2,
		60,
		NULL,
		IT_STAY_COOP | IT_POWERUP | IT_INSTANT_USE,
		0,
		NULL,
		0,
		"items/airout.wav"
	},

	/* QUAKED item_enviro (.3 .3 1) (-16 -16 -16) (16 16 16) */
	{
		"item_enviro",
		Pickup_Powerup,
		Use_Envirosuit,
		Drop_General,
		NULL,
		"items/pkup.wav",
		"models/items/enviro/tris.md2", EF_ROTATE,
		NULL,
		"p_envirosuit",
		"Environment Suit",
		2,
		60,
		NULL,
		IT_STAY_COOP | IT_POWERUP | IT_INSTANT_USE,
		0,
		NULL,
		0,
		"items/airout.wav"
	},

	/* QUAKED item_ancient_head (.3 .3 1) (-16 -16 -16) (16 16 16)
	   Special item that gives +2 to maximum health */
	{
		"item_ancient_head",
		Pickup_AncientHead,
		NULL,
		NULL,
		NULL,
		"items/pkup.wav",
		"models/items/c_head/tris.md2", EF_ROTATE,
		NULL,
		"i_fixme",
		"Ancient Head",
		2,
		60,
		NULL,
		0,
		0,
		NULL,
		0,
		""
	},

	/* QUAKED item_adrenaline (.3 .3 1) (-16 -16 -16) (16 16 16)
	   gives +1 to maximum health */
	{
		"item_adrenaline",
		Pickup_Adrenaline,
		NULL,
		NULL,
		NULL,
		"items/pkup.wav",
		"models/items/adrenal/tris.md2", EF_ROTATE,
		NULL,
		"p_adrenaline",
		"Adrenaline",
		2,
		60,
		NULL,
		0,
		0,
		NULL,
		0,
		""
	},

	/* QUAKED item_bandolier (.3 .3 1) (-16 -16 -16) (16 16 16) */
	{
		"item_bandolier",
		Pickup_Bandolier,
		NULL,
		NULL,
		NULL,
		"items/pkup.wav",
		"models/items/band/tris.md2", EF_ROTATE,
		NULL,
		"p_bandolier",
		"Bandolier",
		2,
		60,
		NULL,
		0,
		0,
		NULL,
		0,
		""
	},

	/* QUAKED item_pack (.3 .3 1) (-16 -16 -16) (16 16 16) */
	{
		"item_pack",
		Pickup_Pack,
		NULL,
		NULL,
		NULL,
		"items/pkup.wav",
		"models/items/pack/tris.md2", EF_ROTATE,
		NULL,
		"i_pack",
		"Ammo Pack",
		2,
		180,
		NULL,
		0,
		0,
		NULL,
		0,
		""
	},

	/* QUAKED key_data_cd (0 .5 .8) (-16 -16 -16) (16 16 16)
	   key for computer centers */
	{
		"key_data_cd",
		Pickup_Key,
		NULL,
		Drop_General,
		NULL,
		"items/pkup.wav",
		"models/items/keys/data_cd/tris.md2", EF_ROTATE,
		NULL,
		"k_datacd",
		"Data CD",
		2,
		0,
		NULL,
		IT_STAY_COOP | IT_KEY,
		0,
		NULL,
		0,
		""
	},

	/* QUAKED key_power_cube (0 .5 .8) (-16 -16 -16) (16 16 16) TRIGGER_SPAWN NO_TOUCH
	   warehouse circuits */
	{
		"key_power_cube",
		Pickup_Key,
		NULL,
		Drop_General,
		NULL,
		"items/pkup.wav",
		"models/items/keys/power/tris.md2", EF_ROTATE,
		NULL,
		"k_powercube",
		"Power Cube",
		2,
		0,
		NULL,
		IT_STAY_COOP | IT_KEY,
		0,
		NULL,
		0,
		""
	},

	/* QUAKED key_pyramid (0 .5 .8) (-16 -16 -16) (16 16 16)
	   key for the entrance of jail3 */
	{
		"key_pyramid",
		Pickup_Key,
		NULL,
		Drop_General,
		NULL,
		"items/pkup.wav",
		"models/items/keys/pyramid/tris.md2", EF_ROTATE,
		NULL,
		"k_pyramid",
		"Pyramid Key",
		2,
		0,
		NULL,
		IT_STAY_COOP | IT_KEY,
		0,
		NULL,
		0,
		""
	},

	/* QUAKED key_data_spinner (0 .5 .8) (-16 -16 -16) (16 16 16)
	   key for the city computer */
	{
		"key_data_spinner",
		Pickup_Key,
		NULL,
		Drop_General,
		NULL,
		"items/pkup.wav",
		"models/items/keys/spinner/tris.md2", EF_ROTATE,
		NULL,
		"k_dataspin",
		"Data Spinner",
		2,
		0,
		NULL,
		IT_STAY_COOP | IT_KEY,
		0,
		NULL,
		0,
		""
	},

	/* QUAKED key_pass (0 .5 .8) (-16 -16 -16) (16 16 16)
	   security pass for the security level */
	{
		"key_pass",
		Pickup_Key,
		NULL,
		Drop_General,
		NULL,
		"items/pkup.wav",
		"models/items/keys/pass/tris.md2", EF_ROTATE,
		NULL,
		"k_security",
		"Security Pass",
		2,
		0,
		NULL,
		IT_STAY_COOP | IT_KEY,
		0,
		NULL,
		0,
		""
	},

	/* QUAKED key_blue_key (0 .5 .8) (-16 -16 -16) (16 16 16)
	   normal door key - blue */
	{
		"key_blue_key",
		Pickup_Key,
		NULL,
		Drop_General,
		NULL,
		"items/pkup.wav",
		"models/items/keys/key/tris.md2", EF_ROTATE,
		NULL,
		"k_bluekey",
		"Blue Key",
		2,
		0,
		NULL,
		IT_STAY_COOP | IT_KEY,
		0,
		NULL,
		0,
		""
	},

	/* QUAKED key_red_key (0 .5 .8) (-16 -16 -16) (16 16 16)
	   normal door key - red */
	{
		"key_red_key",
		Pickup_Key,
		NULL,
		Drop_General,
		NULL,
		"items/pkup.wav",
		"models/items/keys/red_key/tris.md2", EF_ROTATE,
		NULL,
		"k_redkey",
		"Red Key",
		2,
		0,
		NULL,
		IT_STAY_COOP | IT_KEY,
		0,
		NULL,
		0,
		""
	},

	/* QUAKED key_commander_head (0 .5 .8) (-16 -16 -16) (16 16 16)
	   tank commander's head */
	{
		"key_commander_head",
		Pickup_Key,
		NULL,
		Drop_General,
		NULL,
		"items/pkup.wav",
		"models/monsters/commandr/head/tris.md2", EF_GIB,
		NULL,
		"k_comhead",
		"Commander's Head",
		2,
		0,
		NULL,
		IT_STAY_COOP | IT_KEY,
		0,
		NULL,
		0,
		""
	},

	/* QUAKED key_airstrike_target (0 .5 .8) (-16 -16 -16) (16 16 16) */
	{
		"key_airstrike_target",
		Pickup_Key,
		NULL,
		Drop_General,
		NULL,
		"items/pkup.wav",
		"models/items/keys/target/tris.md2", EF_ROTATE,
		NULL,
		"i_airstrike",
		"Airstrike Marker",
		2,
		0,
		NULL,
		IT_STAY_COOP | IT_KEY,
		0,
		NULL,
		0,
		""
	},

	{
		NULL,
		Pickup_Health,
		NULL,
		NULL,
		NULL,
		"items/pkup.wav",
		NULL, 0,
		NULL,
		"i_health",
		"Health",
		3,
		0,
		NULL,
		0,
		0,
		NULL,
		0,
		"items/s_health.wav items/n_health.wav items/l_health.wav items/m_health.wav"
	},

	/* Append new items here to preserve the inventory indices in savegames. */
	/* QUAKED weapon_knife (.3 .3 1) (-16 -16 -16) (16 16 16) */
	{
		"weapon_knife",
		Pickup_Weapon,
		Use_Weapon,
		Drop_Weapon,
		Weapon_Knife,
		"misc/w_pkup.wav",
		"models/weapons/g_knife/tris.md2", EF_ROTATE,
		"models/weapons/v_knife/tris.md2",
		"w_knife",
		"Knife",
		0,
		0,
		NULL,
		IT_WEAPON | IT_STAY_COOP,
		WEAP_KNIFE,
		NULL,
		0,
		"weapons/knife_swing.wav weapons/knife_hit.wav"
	},

	/* QUAKED weapon_smg (.3 .3 1) (-16 -16 -16) (16 16 16) */
	{
		"weapon_smg",
		Pickup_Weapon,
		Use_Weapon,
		Drop_Weapon,
		Weapon_SMG,
		"misc/w_pkup.wav",
		"models/weapons/g_smg/tris.md2", EF_ROTATE,
		"models/weapons/v_smg/tris.md2",
		"w_smg",
		"SMG",
		0,
		1,
		"Light Bullets",
		IT_WEAPON | IT_STAY_COOP,
		WEAP_SMG,
		NULL,
		0,
		"weapons/smg_fire.wav weapons/smg_fire_down1.wav weapons/smg_fire_down2.wav "
		"weapons/smg_fire_up1.wav weapons/smg_fire_up2.wav"
	},

	/* QUAKED ammo_light_bullets (.3 .3 1) (-16 -16 -16) (16 16 16) */
	{
		"ammo_light_bullets",
		Pickup_Ammo,
		NULL,
		Drop_Ammo,
		NULL,
		"misc/am_pkup.wav",
		"models/items/ammo/light_bullets/tris.md2", EF_ROTATE,
		NULL,
		"a_light_bullets",
		"Light Bullets",
		3,
		50,
		NULL,
		IT_AMMO,
		0,
		NULL,
		AMMO_LIGHT_BULLETS,
		""
	},

	/* QUAKED weapon_thunderhead (.3 .3 1) (-16 -16 -16) (16 16 16) */
	{
		"weapon_thunderhead",
		Pickup_Weapon,
		Use_Weapon,
		Drop_Weapon,
		Weapon_Thunderhead,
		"misc/w_pkup.wav",
		"models/weapons/g_thunderhead/tris.md2", EF_ROTATE,
		"models/weapons/v_thunderhead/tris.md2",
		"w_thunderhead",
		"Thunderhead",
		0,
		1,
		"Shells",
		IT_WEAPON | IT_STAY_COOP,
		WEAP_THUNDERHEAD,
		NULL,
		0,
		"weapons/shotgf1b.wav"
	},

	/* QUAKED item_sprue_pack (.3 .3 1) (-15 -15 -15) (15 15 15)
	   Awards "count" Sprues (default 20) to the campaign squad or the deathmatch collector.
	   Legacy classname: item_sprues. */
	{
		"item_sprue_pack",
		Pickup_SpruePack,
		NULL,
		NULL,
		NULL,
		"items/sprue_pack.wav",
		"models/items/sprues/tris.md2", EF_ROTATE,
		NULL,
		PP_SPRUES_ICON,
		"Sprue Pack",
		3,
		0,
		NULL,
		0,
		0,
		NULL,
		0,
		""
	},

	/* QUAKED ammo_prox_mines (.3 .3 1) (-16 -16 -16) (16 16 16)
	   Proximity mines for the quick-throw slot. "count" overrides the default of 2. */
	{
		"ammo_prox_mines",
		Pickup_Ammo,
		NULL,
		Drop_Ammo,
		NULL,
		"misc/am_pkup.wav",
		PP_PROX_MINE_PICKUP, EF_ROTATE,
		NULL,
		"a_throwable_mine",
		"Proximity Mines",
		2,
		2,
		NULL,
		IT_AMMO,
		0,
		NULL,
		AMMO_PROX_MINES,
		PP_PROX_MINE_MODEL " weapons/hgrent1a.wav weapons/hgrenb1a.wav"
	},

	/* QUAKED item_sprue (.3 .3 1) (-6 -6 -6) (6 6 6)
	   Awards one Sprue to the player who collects it. */
	{
		"item_sprue",
		Pickup_Sprue,
		NULL,
		NULL,
		NULL,
		"items/sprue_pickup.wav",
		"models/items/sprues/single.md2", EF_ROTATE,
		NULL,
		"i_sprue",
		"Sprues",
		3,
		0,
		NULL,
		0,
		0,
		NULL,
		0,
		""
	},

	/* Perk item. Append to preserve existing inventory and save indices. */
	{
		"item_grappling_hook",
		NULL,
		DM_UseGrapple,
		NULL,
		NULL,
		NULL,
		NULL, 0,
		NULL,
		"pp_perk_hook",
		"Grappling Hook",
		0,
		0,
		NULL,
		IT_POWERUP,
		0,
		NULL,
		0,
		""
	},

	/* Intrinsic zombie melee. Share the melee handling slot with the knife,
	 * but keep claws out of the pickup, drop and weapon cycling lists. */
	{
		.classname = "zombie_claws",
		.weaponthink = Weapon_Claws,
		.view_model = "models/zombie/claws.md2",
		.icon = "pp_mut_lunge",
		.pickup_name = "Claws",
		.weapmodel = WEAP_KNIFE,
	},

	/* end of list marker */
	{NULL}
};

gitem_t itemlist[MAX_ITEMS];

/*
 * QUAKED item_health (.3 .3 1) (-16 -16 -16) (16 16 16)
 * "noise" replaces the pickup sound. Style bit 4 hides the model for
 * health represented by scenery, including after a deathmatch respawn.
 */
void
SP_item_health(edict_t *self)
{
	if (!self)
	{
		return;
	}

	if (deathmatch->value && ((int)dmflags->value & DF_NO_HEALTH))
	{
		G_FreeEdict(self);
		return;
	}

	self->model = "models/items/healing/medium/tris.md2";
	self->count = 10;
	SpawnItem(self, FindItem("Health"));
	if (self->inuse && self->item && self->item->pickup == Pickup_Health)
	{
		if (self->style & HEALTH_HIDDEN)
			self->svflags |= SVF_NOCLIENT;
		if (st.noise && *st.noise)
			self->noise_index = gi.soundindex(st.noise);
		else
			gi.soundindex("items/n_health.wav");
	}
}

/*
 * QUAKED item_health_small (.3 .3 1) (-16 -16 -16) (16 16 16)
 */
void
SP_item_health_small(edict_t *self)
{
	if (!self)
	{
		return;
	}

	if (deathmatch->value && ((int)dmflags->value & DF_NO_HEALTH))
	{
		G_FreeEdict(self);
		return;
	}

	self->model = "models/items/healing/stimpack/tris.md2";
	self->count = 2;
	self->style = HEALTH_IGNORE_MAX;
	SpawnItem(self, FindItem("Health"));
	gi.soundindex("items/s_health.wav");
}

/*
 * QUAKED item_health_large (.3 .3 1) (-16 -16 -16) (16 16 16)
 */
void
SP_item_health_large(edict_t *self)
{
	if (!self)
	{
		return;
	}

	if (deathmatch->value && ((int)dmflags->value & DF_NO_HEALTH))
	{
		G_FreeEdict(self);
		return;
	}

	self->model = "models/items/healing/large/tris.md2";
	self->count = 25;
	SpawnItem(self, FindItem("Health"));
	gi.soundindex("items/l_health.wav");
}

/*
 * QUAKED item_health_mega (.3 .3 1) (-16 -16 -16) (16 16 16)
 */
void
SP_item_health_mega(edict_t *self)
{
	if (!self)
	{
		return;
	}

	if (deathmatch->value && ((int)dmflags->value & DF_NO_HEALTH))
	{
		G_FreeEdict(self);
		return;
	}

	self->model = "models/items/mega_h/tris.md2";
	self->count = 100;
	self->style = HEALTH_IGNORE_MAX | HEALTH_TIMED;
	SpawnItem(self, FindItem("Health"));
	gi.soundindex("items/m_health.wav");
}

void
InitItems(void)
{
	if (sizeof(gameitemlist) > sizeof(itemlist))
	{
		gi.error("Defined items more than %d\n", MAX_ITEMS);
		return;
	}

	memset(itemlist, 0, sizeof(itemlist));
	memcpy(itemlist, gameitemlist, sizeof(gameitemlist));
	game.num_items = ARRLEN(gameitemlist) - 1;
	DM_BindItems();
	for (int i = 1; i < game.num_items; ++i)
	{
		if (itemlist[i].ammo)
			itemlist[i].ammo_item = FindItem(itemlist[i].ammo);
	}
}

/*
 * Called by worldspawn
 */
void
SetItemNames(void)
{
	int i;
	gitem_t *it;

	for (i = 0; i < game.num_items; i++)
	{
		it = &itemlist[i];
		gi.configstring(CS_ITEMS + i, it->pickup_name);
	}

	jacket_armor_index = ITEM_INDEX(FindItem("Jacket Armor"));
	combat_armor_index = ITEM_INDEX(FindItem("Combat Armor"));
	body_armor_index = ITEM_INDEX(FindItem("Body Armor"));
	power_screen_index = ITEM_INDEX(FindItem("Power Screen"));
	power_shield_index = ITEM_INDEX(FindItem("Power Shield"));
}

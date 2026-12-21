/* Stable collection order in saves, layouts and player skin configstrings. */
#ifndef PP_BLIND_BAGS_H
#define PP_BLIND_BAGS_H
#include "shared.h"
enum { BAG_BODY, BAG_WEAPON, BAG_TANK, BAG_ZOMBIE, BAG_HELI, BAG_JEEP, BAG_CHUTE, BAG_MOUNT, BAG_SLOTS };
enum
{
	BAG_GUN_M9, BAG_GUN_M16, BAG_GUN_SMG, BAG_GUN_SHOTGUN, BAG_GUN_SUPER, BAG_GUN_THUNDER,
	BAG_GUN_M60, BAG_GUN_SNIPER, BAG_GUN_GL, BAG_GUN_RL, BAG_GUN_FLAME, BAG_GUN_MORTAR,
	BAG_GUN_KNIFE, BAG_GUN_GRENADE, BAG_GUN_MINE, BAG_GUN_HOOK, BAG_GUNS
};
enum
{
	BAG_PRICE = 25, BAG_CRAFT = 5, BAG_COUNT = 8,
	BAG_MASK = (1 << BAG_COUNT) - 1, BAG_TOTAL = BAG_COUNT * BAG_SLOTS,
	/* Page two has six drops, followed by two earned finishes. */
	BAG_SECOND = 6, BAG_DROPS = BAG_COUNT + BAG_SECOND, BAG_HOLO, BAG_PRESTIGE,
	BAG_ALL_DROPS = (1 << BAG_DROPS) - 1,
	BAG_HOLO_BIT = 1 << (BAG_HOLO-1), BAG_PRESTIGE_BIT = 1 << (BAG_PRESTIGE-1),
	/* Cursor 0 is the pack, followed by the tiles and their reveal cards. */
	BAG_WALL = 2 * BAG_TOTAL + 1,
	BAG_OFFERS = 4, BAG_GEAR = BAG_SLOTS + BAG_OFFERS, BAG_GROUPS = BAG_GEAR + QM_UPGRADE_COUNT,
	BAG_OTHER = PERK_COUNT + ULT_COUNT - 1 + MUT_COUNT + ZULT_COUNT - 1 + QM_UPGRADE_COUNT * QM_DM_TIERS,
	BAG_ARMORY = BAG_WALL + BAG_DROPS * BAG_SLOTS + BAG_OTHER,
	/* Each gun can follow the weapon slot (0), pin a finish, or keep its original. */
	BAG_ORIGINAL = BAG_PRESTIGE + 1, BAG_GUN_COLS = BAG_COUNT + 2,
	BAG_STYLE = BAG_ARMORY + BAG_GUNS * BAG_GUN_COLS,
	BAG_STYLES = 8, BAG_DONE = BAG_STYLE + BAG_STYLES
};

enum
{
	BAG_HELMET = 1, BAG_SHADES = 2, BAG_PACK = 4, BAG_TRACER = 8, BAG_KILLFX = 16,
	BAG_EXHAUST = 32, BAG_COLLECTOR = 64, BAG_MARSHAL = 128,
	BAG_TITLES = BAG_COLLECTOR | BAG_MARSHAL, BAG_STYLE_MASK = (1 << BAG_STYLES) - 1
};

static inline int
Bag_SkinCount(const int *owned, int mask)
{
	int n = 0;
	for (int i = 0; i < BAG_SLOTS; ++i)
		for (int bits = owned[i] & mask; bits; bits &= bits - 1) n++;
	return n;
}

static inline int
Bag_RewardBits(const int *owned, qboolean prestige)
{
	if (Bag_SkinCount(owned, BAG_MASK) != BAG_TOTAL) return 0;
	return BAG_HOLO_BIT | (prestige ? BAG_PRESTIGE_BIT : 0);
}

static inline unsigned
Bag_StyleUnlocks(const int *owned, int rewards)
{
	unsigned unlocked = 0;
	int n = Bag_SkinCount(owned, BAG_ALL_DROPS);
	for (int j = 0; j < 6; ++j)
		if (n >= (j + 1) * 4) unlocked |= 1u << j;
	if (rewards & BAG_HOLO_BIT) unlocked |= BAG_COLLECTOR;
	if (rewards & BAG_PRESTIGE_BIT) unlocked |= BAG_MARSHAL;
	return unlocked;
}

/* '9' already meant the base material in old Armory saves. */
static inline char
Bag_Encode(int finish)
{
	return finish == BAG_ORIGINAL ? '9' : finish <= BAG_COUNT ? '0'+finish : 'a'+finish-9;
}

static inline int
Bag_Decode(char code)
{
	if (code >= '0' && code <= '8') return code - '0';
	if (code == '9') return BAG_ORIGINAL;
	if (code >= 'a' && code <= 'h') return code - 'a' + 9;
	return -1;
}

static inline int
Bag_ColumnPaint(int series, int col)
{
	if (col == BAG_GUN_COLS - 1) return BAG_ORIGINAL;
	return col ? col + series * BAG_COUNT : 0;
}

static inline int
Bag_GunPaint(int shared, int choice)
{
	return choice == BAG_ORIGINAL ? 0 : choice ? choice : shared;
}

static inline qboolean
Bag_CanEquip(int owned, int choice)
{
	return !choice || choice == BAG_ORIGINAL ||
		(choice > 0 && choice <= BAG_PRESTIGE && (owned & (1 << (choice-1))));
}

static inline qboolean
Bag_ReadArmory(const char *s, int owned, byte *guns)
{
	if (strlen(s) != BAG_GUNS) return false;
	for (int i = 0; i < BAG_GUNS; ++i)
	{
		int choice = Bag_Decode(s[i]);
		if (!Bag_CanEquip(owned, choice)) return false;
		guns[i] = choice;
	}
	return true;
}

/* The overview follows the same ordering as the shops, including their
 * non-sequential IDs. Each permanent upgrade tier has its own square. */
static inline int
Bag_GroupPage(int group)
{
	static const int pages[BAG_OFFERS] = {
		QM_PAGE_PERKS, QM_PAGE_ULTIMATES, QM_PAGE_MUTATIONS, QM_PAGE_ZOMBIE_ULTIMATES
	};
	if (group < BAG_SLOTS) return QM_PAGE_BAGS;
	if (group >= BAG_GEAR) return QM_PAGE_UPGRADES;
	return pages[group - BAG_SLOTS];
}

static inline int
Bag_GroupSize(int group)
{
	if (group < BAG_SLOTS) return BAG_DROPS;
	if (group >= BAG_GEAR) return QM_DM_TIERS;
	return QM_UnlockRows(Bag_GroupPage(group));
}

static inline int
Bag_OfferId(int page, int col)
{
	if (page == QM_PAGE_PERKS) return QM_PerkForRow(col);
	if (page == QM_PAGE_ULTIMATES) return QM_UltimateForRow(col);
	if (page == QM_PAGE_ZOMBIE_ULTIMATES) return QM_ZombieUltimateForRow(col);
	return col;
}

static inline int
Bag_Group(int row, int *col)
{
	*col = row - BAG_WALL;
	int group = 0;
	while (*col >= Bag_GroupSize(group)) *col -= Bag_GroupSize(group++);
	return group;
}

static inline int
Bag_Move(int row, int dx, int dy)
{
	if (row == 0) return dy < 0 ? BAG_WALL : 1;
	if (row == BAG_DONE) return dy > 0 ? 0 : BAG_TOTAL;
	if (row >= BAG_STYLE)
		return BAG_STYLE + (row - BAG_STYLE + BAG_STYLES + dy + 4 * dx) % BAG_STYLES;
	if (row >= BAG_ARMORY)
	{
		int gun = (row - BAG_ARMORY) / BAG_GUN_COLS, col = (row - BAG_ARMORY) % BAG_GUN_COLS;
		return BAG_ARMORY + ((gun + BAG_GUNS + dy) % BAG_GUNS) * BAG_GUN_COLS +
			(col + BAG_GUN_COLS + dx) % BAG_GUN_COLS;
	}
	if (row >= BAG_WALL)
	{
		int col, group = Bag_Group(row, &col), n = Bag_GroupSize(group);
		int start = row - col;
		if (dx) return start + (col + n + dx) % n;
		if (group + dy < 0) return 0;
		if (group + dy >= BAG_GROUPS) return BAG_DONE;
		int next = Bag_GroupSize(group + dy);
		return start + (dy < 0 ? -next : n) + (col < next ? col : next - 1);
	}
	if (row > BAG_TOTAL) return dy < 0 ? 0 : row - BAG_TOTAL;
	int slot = (row - 1) / BAG_COUNT + dy;
	if (slot < 0) return 0;
	if (slot >= BAG_SLOTS) return BAG_DONE;
	return slot * BAG_COUNT + (row - 1 + BAG_COUNT + dx) % BAG_COUNT + 1;
}

enum { FIELD_NONE, FIELD_RATIONS, FIELD_VEST, FIELD_CHARGE, FIELD_USED, FIELD_COSMETIC };

static inline int
Bag_Finish(int roll)
{
	/* Common 50%, uncommon 30%, rare 14%, epic 5%, legendary 1%. */
	static const int end[BAG_COUNT] = {25, 50, 65, 80, 87, 94, 99, 100};
	for (int i = 0; i < BAG_COUNT; ++i)
		if (roll < end[i]) return i + 1;
	return BAG_COUNT;
}

static inline int
Bag_SecondFinish(int roll)
{
	/* Two common, two uncommon, Chrome, Cosmic. Rewards are never rolled. */
	static const int end[BAG_SECOND] = {25, 50, 65, 80, 95, 100};
	for (int i = 0; i < BAG_SECOND; ++i)
		if (roll < end[i]) return i + 1;
	return BAG_SECOND;
}

static inline const char *
Bag_FieldName(int field)
{
	static const char *const names[] = {
		"First bag includes a field bonus", "Extra Rations  +10 HP",
		"Fresh Coat  +25 armor", "Jump Start  +20% charge", "Field bonus used",
		"Field bonuses in free-for-all only"
	};
	return names[field];
}
#endif

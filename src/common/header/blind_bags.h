/* Stable Series 01 order in saves, layouts and player skin configstrings. */
#ifndef PP_BLIND_BAGS_H
#define PP_BLIND_BAGS_H
#include "shared.h"
enum { BAG_BODY, BAG_WEAPON, BAG_TANK, BAG_ZOMBIE, BAG_SLOTS };
enum
{
	BAG_PRICE = 25, BAG_CRAFT = 5, BAG_COUNT = 8,
	BAG_MASK = (1 << BAG_COUNT) - 1, BAG_TOTAL = BAG_COUNT * BAG_SLOTS,
	/* Cursor 0 is the pack. 1..32 are tiles, 33..64 their reveal cards. */
	BAG_WALL = 2 * BAG_TOTAL + 1,
	BAG_OFFERS = 4, BAG_GEAR = BAG_SLOTS + BAG_OFFERS, BAG_GROUPS = BAG_GEAR + QM_UPGRADE_COUNT,
	BAG_OTHER = PERK_COUNT + ULT_COUNT - 1 + MUT_COUNT + ZULT_COUNT - 1 + QM_UPGRADE_COUNT * QM_DM_TIERS,
	BAG_DONE = BAG_WALL + BAG_TOTAL + BAG_OTHER
};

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
	if (group < BAG_SLOTS) return BAG_COUNT;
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

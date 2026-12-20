/* SPDX-License-Identifier: GPL-2.0-or-later
 * Host setup for DM and TDM. Edits stay in the draft until Save and use.
 * Included by menu.c so the lobby and regular hosts share the same editor. */

typedef enum {
	RE_HOME, RE_LOAD, RE_SAVE, RE_CONFIRM, RE_EXIT, RE_CHANGE,
	RE_WEAPONS, RE_AMMO, RE_PICKUPS, RE_ITEM, RE_OFFERS, RE_OFFER,
	RE_UPGRADES, RE_TRACK, RE_ECONOMY, RE_ONLY, RE_MODES, RE_MODE,
	/* Leaf actions. */
	RE_VALUE, RE_APPLY, RE_WRITE, RE_FILE, RE_NAME, RE_GROUP, RE_FLAGS,
	RE_BACK, RE_DISCARD, RE_EQUIP, RE_EXCLUSIVE, RE_MODE_DEFAULTS
} rules_action_t;

typedef struct {
	menucommon_s ui;
	rules_action_t action;
	int id;
	int *field, min, max, step;
	bool number;
	char value[48];
} rules_row_t;

typedef struct {
	rules_action_t page;
	int id, cursor, top;
} rules_page_t;

static menuframework_s s_rules_editor;
static struct {
	pp_rules_t draft, original;
	char profile[32], filename[32], error[PP_RULE_ERROR];
	char files[MAXMENUITEMS][32];
	int file_count;
	rules_row_t rows[MAXMENUITEMS];
	int split_x[MAXMENUITEMS];
	rules_page_t pages[6];
	int depth, typed_value;
	qboolean typing;
} redit;

static const char *
RulesEditor_Value(void *row)
{
	return ((rules_row_t *)row)->value;
}

static rules_row_t *
RE_Row(const char *name, const char *value, const char *help, rules_action_t action, int id)
{
	rules_row_t *r = &redit.rows[s_rules_editor.nitems];
	*r = (rules_row_t){
		.ui = {.type = MTYPE_ACTION, .name = name, .statusbar = help,
			.compact_value = RulesEditor_Value},
		.action = action, .id = id
	};
	Q_strlcpy(r->value, value, sizeof(r->value));
	Menu_AddItem(&s_rules_editor, r);
	return r;
}

static void
RE_Number(const char *name, int *field, int low, int high, int step,
	const char *zero, const char *suffix, const char *help)
{
	rules_row_t *r = RE_Row(name, "", help, RE_VALUE, 0);
	r->field = field;
	r->min = low;
	r->max = high;
	r->step = step;
	r->number = true;
	if (*field == low && zero)
		Q_strlcpy(r->value, zero, sizeof(r->value));
	else
		Com_sprintf(r->value, sizeof(r->value), "%d%s", *field, suffix);
}

static void
RE_Toggle(const char *name, int *field, const char *help)
{
	rules_row_t *r = RE_Row(name, *field ? "On" : "Off", help, RE_VALUE, 0);
	r->field = field;
	r->max = r->step = 1;
}

static qboolean
RE_Builtin(const char *name)
{
	for (int i = 0; pp_presets[i]; ++i)
		if (!Q_stricmp(name, pp_presets[i]))
			return true;
	return false;
}

static int
RE_FileOrder(const void *a, const void *b)
{
	return Q_stricmp(a, b);
}

static void
RE_List(void)
{
	char pattern[MAX_OSPATH + 64];
	int count = 0;
	redit.file_count = 0;
	for (int i = 0; pp_presets[i]; ++i)
		Q_strlcpy(redit.files[redit.file_count++], pp_presets[i], sizeof(redit.files[0]));

	int builtin = redit.file_count;
	Com_sprintf(pattern, sizeof(pattern), "%s/rulesets/*.json", FS_Gamedir());
	char **files = FS_ListFiles(pattern, &count, 0, SFF_SUBDIR);
	for (int i = 0; files && files[i] && redit.file_count < MAXMENUITEMS; ++i)
	{
		char *ext = strrchr(files[i], '.');
		if (!ext || strcmp(ext, ".json"))
			continue;
		*ext = '\0';
		const char *name = COM_SkipPath(files[i]);
		if (PP_RulesName(name) && !RE_Builtin(name))
			Q_strlcpy(redit.files[redit.file_count++], name, sizeof(redit.files[0]));
	}
	FS_FreeList(files, count);
	qsort(redit.files + builtin, redit.file_count - builtin, sizeof(redit.files[0]), RE_FileOrder);
}

static qboolean
RE_Exists(const char *name)
{
	char path[MAX_OSPATH + 64];
	Com_sprintf(path, sizeof(path), "%s/rulesets/%s.json", FS_Gamedir(), name);
	FILE *file = fopen(path, "rb");
	if (!file)
		return false;
	fclose(file);
	return true;
}

static void
RE_Load(const char *name)
{
	pp_rules_t rules;
	if (!PP_RulesLoad(&rules, FS_Gamedir(), name, redit.error))
		return;
	redit.draft = redit.original = rules;
	Q_strlcpy(redit.profile, name, sizeof(redit.profile));
	redit.depth = 0;
	s_rules_editor.cursor = s_rules_editor.compact_top = 0;
}

static qboolean
RE_Dirty(void)
{
	return memcmp(&redit.draft, &redit.original, sizeof(redit.draft)) != 0;
}

static void
RE_Page(rules_action_t page, int id)
{
	rules_page_t *previous = &redit.pages[redit.depth];
	previous->cursor = s_rules_editor.cursor;
	previous->top = s_rules_editor.compact_top;
	redit.pages[++redit.depth] = (rules_page_t){page, id};
	s_rules_editor.cursor = s_rules_editor.compact_top = 0;
	if (page == RE_LOAD)
	{
		RE_List();
		for (int i = 0; i < redit.file_count; ++i)
			if (!strcmp(redit.files[i], redit.profile))
				s_rules_editor.cursor = i;
	}
	if (page == RE_SAVE)
	{
		if (RE_Dirty() && !RE_Builtin(redit.profile))
			Q_strlcpy(redit.filename, redit.profile, sizeof(redit.filename));
		else
		{
			for (int i = 1; i <= 999; ++i)
			{
				Com_sprintf(redit.filename, sizeof(redit.filename), "custom%d", i);
				if (!RE_Exists(redit.filename))
					break;
			}
		}
	}
}

static void
RE_Back(void)
{
	if (redit.depth)
	{
		rules_page_t *page = &redit.pages[--redit.depth];
		s_rules_editor.cursor = page->cursor;
		s_rules_editor.compact_top = page->top;
	}
	else if (RE_Dirty() || strcmp(Cvar_VariableString("sv_ruleset"), redit.profile))
		RE_Page(RE_EXIT, 0);
	else
		M_PopMenu();
}

static void
RE_Items(int category)
{
	pp_rules_t *r = &redit.draft;
	for (int i = 0; i < RI_COUNT; ++i)
	{
		if (pp_items[i].category != category || PP_RETIRED_PICKUP(i))
			continue;
		pp_item_rule_t *item = &r->items[i];
		const char *value = !item->allowed ? "Off" :
			i == r->starting_weapon ? "Equipped" : item->start ? "Start" :
			item->map ? "Map" : "Allowed";
		rules_row_t *row = RE_Row(pp_items[i].name, value, "Select to edit item", RE_ITEM, i);
		if (item->allowed && item->start && category == RI_AMMO)
			Com_sprintf(row->value, sizeof(row->value), "Start %d", item->start);
	}
}

static void
RE_Item(int i)
{
	pp_rules_t *r = &redit.draft;
	pp_item_rule_t *item = &r->items[i];
	int category = pp_items[i].category, ammo = pp_items[i].ammo;
	s_rules_editor.title = pp_items[i].name;
	RE_Toggle("Allowed", &item->allowed, "Off blocks all sources");
	if (category == RI_WEAPON)
	{
		RE_Toggle("Give at spawn", &item->start, "Every life, including bots");
		RE_Row("Equip at spawn", i == r->starting_weapon ? "Yes" : "", "Set as starting weapon", RE_EQUIP, i);
		if (ammo >= 0)
			RE_Number(pp_items[ammo].name, &r->items[ammo].start, 0, 999, 5, NULL, "", "Starting ammo, shared pool");
		RE_Row("Only this weapon", "", "Restrict guns and ammo", RE_ONLY, i);
	}
	else if (category == RI_AMMO)
		RE_Number("Give at spawn", &item->start, 0, 999, 5, NULL, "", "Count on every spawn");
	RE_Toggle("Map pickups", &item->map, "Keep placed pickups");
	if (category == RI_WEAPON || i == RI_SPRUE)
		RE_Toggle(i == RI_SPRUE ? "Sprue Spree drops" : "Death drops", &item->drop, "Permit drops on death");
	rules_row_t *row = RE_Row("Replace with", item->replace < 0 ? "None" : pp_items[item->replace].name,
		"Replaces map pickups", RE_VALUE, i);
	row->field = &item->replace;
	row->min = -1;
	row->max = RI_COUNT - 1;
	row->step = 1;
}

static const char *const re_states[] = {"Disabled", "For sale", "Unlocked", "Equipped", "Forced"};
static const char *const re_state_help[] = {
	"Hidden and unavailable", "Buy with Sprues", "Free to choose",
	"Starts on, can be changed", "Always equipped"
};

static void
RE_Offers(qm_page_t page)
{
	pp_rules_t *r = &redit.draft;
	if (page == QM_PAGE_MUTATIONS)
	{
		s_rules_editor.title = "Zombie mutations";
		RE_Toggle("Enable mutations", &r->mutations_enabled, "Allow mutations in Zombies");
		RE_Toggle("Allow bots", &r->bot_mutations, "Bots buy and use mutations");
		RE_Number("Mutation slots", &r->mutation_slots, 0, QM_MUTATION_SLOTS, 1, "Off", "", "Forced mutations use slots");
	}
	else if (page == QM_PAGE_ZOMBIE_ULTIMATES)
	{
		s_rules_editor.title = "Zombie ultimates";
		RE_Toggle("Enable ultimates", &r->zombie_ultimates_enabled, "Allow infected ultimates");
		RE_Toggle("Allow bots", &r->bot_zombie_ultimates, "Bots buy and use ultimates");
		RE_Number("Spawn charge", &r->zombie_spawn_charge, -1, 100, 1, "Shared", "%", "Shared uses Ultimates");
		RE_Number("Recharge", &r->zombie_recharge_seconds, 0, 600, 5, "Shared", "s", "Shared uses Ultimates");
	}
	else if (page == QM_PAGE_PERKS)
	{
		s_rules_editor.title = "Perks";
		RE_Toggle("Enable perks", &r->perks_enabled, "Allow perks in this match");
		RE_Number("Perk slots", &r->perk_slots, 0, PERK_COUNT, 1, NULL, "", "Slots per player");
		RE_Toggle("Forced use slots", &r->forced_consumes_slot, "Count forced perks in limit");
	}
	else
	{
		s_rules_editor.title = "Ultimates";
		RE_Toggle("Enable ultimates", &r->ultimates_enabled, "Allow ultimates in match");
		RE_Number("Spawn charge", &r->spawn_charge, 0, 100, 5, "Normal", "%", "Charge on every spawn");
		RE_Number("Recharge", &r->recharge_seconds, 1, 600, 5, NULL, "s", "Seconds to full charge");
	}
	for (int i = 0; i < QM_UnlockRows(page); ++i)
	{
		int id = page == QM_PAGE_PERKS ? QM_PerkForRow(i) : page == QM_PAGE_ULTIMATES ?
			QM_UltimateForRow(i) : page == QM_PAGE_ZOMBIE_ULTIMATES ? QM_ZombieUltimateForRow(i) : i;
		pp_offer_t *offer = &PP_OfferRules(r, page)[id];
		const char *name = PP_OfferCatalog(page)[id].name;
		RE_Row(name, re_states[offer->state], "Select to set state or cost", RE_OFFER, id);
	}
}

static void
RE_Build(void)
{
	menuframework_s *m = &s_rules_editor;
	pp_rules_t *r = &redit.draft;
	rules_page_t *page = &redit.pages[redit.depth];
	int i = page->id;
	m->nitems = 0;
	switch (page->page)
	{
	case RE_HOME:
		m->title = "Custom rules";
		RE_Row("Load ruleset", redit.profile, "Browse presets and files", RE_LOAD, 0);
		RE_Row(RE_Dirty() ? "Save and use" : "Use ruleset", "", "Return to match settings", RE_APPLY, 0);
		RE_Row("Weapons", pp_items[r->starting_weapon].name, "Starting gear and drops", RE_WEAPONS, 0);
		RE_Row("Ammo and throwables", "", "Spawn amounts and pickups", RE_AMMO, 0);
		RE_Row("Map pickups", "", "Health, armor and supplies", RE_PICKUPS, 0);
		RE_Row("Perks", r->perks_enabled ? "On" : "Off", "Slots, grants and prices", RE_OFFERS, QM_PAGE_PERKS);
		RE_Row("Ultimates", r->ultimates_enabled ? "On" : "Off", "Charge, grants and prices", RE_OFFERS, QM_PAGE_ULTIMATES);
		RE_Row("Zombie mutations", r->mutations_enabled && r->mutation_slots ? "On" : "Off",
			"Slots, bots, grants and prices", RE_OFFERS, QM_PAGE_MUTATIONS);
		RE_Row("Zombie ultimates", r->zombie_ultimates_enabled ? "On" : "Off",
			"Charge, bots, grants and prices", RE_OFFERS, QM_PAGE_ZOMBIE_ULTIMATES);
		RE_Row("Upgrades", r->upgrades_enabled ? "On" : "Off", "Tier limits and prices", RE_UPGRADES, 0);
		RE_Row("Progression", r->persistence ? r->group : "Off", "Sprues and saved progress", RE_ECONOMY, 0);
		RE_Row("Mode settings", "", "Health, movement and scoring", RE_MODES, 0);
		RE_Row("Deathmatch flags", "", "Separate match settings", RE_FLAGS, 0);
		if (!RE_Dirty())
			RE_Row("Save a copy", "", "Write a new JSON file", RE_SAVE, 0);
		break;
	case RE_MODES:
		m->title = "Mode settings";
		for (int mode = 0; mode < MATCH_COUNT; ++mode)
			RE_Row(PP_MatchName(mode), "", "Edit rules for this mode", RE_MODE, mode);
		break;
	case RE_MODE:
		m->title = PP_MatchName(i);
		for (int j = 0; j < MR_COUNT; ++j)
		{
			const pp_mode_rule_t *rule = &pp_mode_rules[j];
			if ((int)rule->mode != i) continue;
			if (rule->max == 1)
				RE_Toggle(rule->label, &r->mode_values[j], rule->help);
			else
				RE_Number(rule->label, &r->mode_values[j], rule->min, rule->max,
					rule->step, NULL, rule->suffix, rule->help);
		}
		RE_Row("Restore defaults", "", "Reset this mode only", RE_MODE_DEFAULTS, i);
		break;
	case RE_LOAD:
		m->title = "Load ruleset";
		for (int f = 0; f < redit.file_count; ++f)
			RE_Row(redit.files[f], RE_Builtin(redit.files[f]) ? "Preset" : "JSON",
				"Load into the editor", RE_FILE, f);
		break;
	case RE_EXIT:
		m->title = "Apply changes?";
		RE_Row("Keep editing", "", "Return to the editor", RE_BACK, 0);
		RE_Row(RE_Dirty() ? "Save and use" : "Use ruleset", redit.profile, "Apply to next match", RE_APPLY, 0);
		RE_Row("Discard and exit", "", "Keep the previous ruleset", RE_DISCARD, 0);
		break;
	case RE_CHANGE:
		m->title = "Discard edits?";
		RE_Row("Cancel", "", "Keep the current draft", RE_BACK, 0);
		RE_Row("Discard and load", redit.files[i], "Lose unsaved changes", RE_FILE, i);
		break;
	case RE_SAVE:
		m->title = "Save ruleset";
		RE_Row("File name", redit.filename, "Select to rename", RE_NAME, 0);
		RE_Row("Save and use", "", "Write rulesets/*.json", RE_WRITE, 0);
		break;
	case RE_CONFIRM:
		m->title = "Replace file?";
		RE_Row("Cancel", "", "Return to save options", RE_BACK, 0);
		RE_Row("Overwrite", redit.filename, "Replace existing JSON", RE_WRITE, 1);
		break;
	case RE_ONLY:
		m->title = "Limit weapons?";
		RE_Row("Cancel", "", "Keep the current loadout", RE_BACK, 0);
		RE_Row("Use only", pp_items[i].name, "Replaces ammo, no vehicles", RE_EXCLUSIVE, i);
		break;
	case RE_WEAPONS: m->title = "Weapons"; RE_Items(RI_WEAPON); break;
	case RE_AMMO: m->title = "Ammo and throwables"; RE_Items(RI_AMMO); break;
	case RE_PICKUPS:
		m->title = "Map pickups";
		RE_Toggle("Map vehicles", &r->map_vehicles, "Vehicles placed by the map");
		RE_Items(RI_PICKUP);
		break;
	case RE_ITEM: RE_Item(i); break;
	case RE_OFFERS: RE_Offers(i); break;
	case RE_OFFER:
	{
		qm_page_t parent = page[-1].id;
		pp_offer_t *offer = &PP_OfferRules(r, parent)[i];
		m->title = PP_OfferCatalog(parent)[i].name;
		rules_row_t *row = RE_Row("State", re_states[offer->state],
			re_state_help[offer->state], RE_VALUE, i);
		row->field = &offer->state;
		row->step = 1;
		row->max = RULE_FORCED;
		RE_Number("Price", &offer->cost, 0, 99999, 25, "Free", "", "Sprues when for sale");
		break;
	}
	case RE_UPGRADES:
		m->title = "Upgrades";
		RE_Toggle("Enable upgrades", &r->upgrades_enabled, "Allow upgrades in match");
		for (int t = 0; t < QM_UPGRADE_COUNT; ++t)
			RE_Row(pp_upgrades[t].name, r->upgrades[t].max_tier ? "On" : "Off",
				"Select to set tier costs", RE_TRACK, t);
		break;
	case RE_TRACK:
	{
		static const char *const tiers[] = {"Tier I", "Tier II", "Tier III", "Tier IV", "Tier V"};
		pp_upgrade_t *upgrade = &r->upgrades[i];
		m->title = pp_upgrades[i].name;
		RE_Number("Maximum tier", &upgrade->max_tier, 0, QM_DM_TIERS, 1, "Disabled", "", "Zero disables this upgrade");
		for (int t = 0; t < QM_DM_TIERS; ++t)
			RE_Number(tiers[t], &upgrade->costs[t], 0, 99999, 25, "Free", "", "Tier price in Sprues");
		break;
	}
	case RE_ECONOMY:
		m->title = "Progression";
		RE_Toggle("Save progress", &r->persistence, "Retain player purchases");
		RE_Row("Group", r->group, "Servers can share a group", RE_GROUP, 0);
		RE_Number("Keep for", &r->retention_days, 0, 36500, 1, "Forever",
			r->retention_days == 1 ? " day" : " days", "Days since last visit");
		RE_Number("Starting Sprues", &r->starting_sprues, 0, 99999, 25, NULL, "", "New players only");
		RE_Number("Earnings", &r->earning_percent, 0, 1000, 10, NULL, "%", "100% is standard");
		break;
	default: break;
	}
	m->cursor = Q_clamp(m->cursor, 0, m->nitems - 1);
}

/* Keep spawn and pickup restrictions consistent while editing. File imports
 * are validated independently by the shared reader. */
static void
RE_Equip(int id)
{
	pp_rules_t *r = &redit.draft;
	int ammo = pp_items[id].ammo;
	r->starting_weapon = id;
	r->items[id].allowed = r->items[id].start = 1;
	if (ammo >= 0)
	{
		r->items[ammo].allowed = 1;
		if (r->items[ammo].start < (id == RI_DOUBLE_BARREL ? 2 : 1))
			r->items[ammo].start = 15;
	}
}

static void
RE_Adjust(rules_row_t *row, int change, qboolean fast)
{
	pp_rules_t *r = &redit.draft;
	int *value = row->field;
	int id = row->id;
	if (row->min == -1 && !row->number)
	{
		do
		{
			*value += change;
			if (*value > row->max) *value = -1;
			else if (*value < -1) *value = row->max;
		} while (*value >= 0 && (*value == id || !r->items[*value].allowed));
		return;
	}
	if (!row->number && row->max <= RULE_FORCED)
		*value = (*value + change + row->max + 1) % (row->max + 1);
	else
	{
		int next = *value + change * row->step * (fast ? 10 : 1);
		*value = Q_clamp(next, row->min, row->max);
	}
}

static void
RE_Sync(int *field)
{
	pp_rules_t *r = &redit.draft;
	for (int i = 0; i < RI_COUNT; ++i)
	{
		pp_item_rule_t *item = &r->items[i];
		if (field == &item->allowed && !item->allowed)
		{
			item->start = 0;
			for (int j = 0; j < RI_COUNT; ++j)
				if (r->items[j].replace == i)
					r->items[j].replace = -1;
		}
		if (field == &item->start && item->start)
			item->allowed = 1;
	}
	int start = r->starting_weapon;
	if (!r->items[start].start)
	{
		for (int i = 0; i < RI_COUNT; ++i)
			if (pp_items[i].category == RI_WEAPON && r->items[i].start && r->items[i].allowed)
			{
				r->starting_weapon = i;
				break;
			}
	}
	for (int zombie = 0; zombie <= 1; ++zombie)
	{
		pp_offer_t *offers = zombie ? r->zombie_ultimates : r->ultimates;
		int count = zombie ? ZULT_COUNT : ULT_COUNT;
		for (int i = 1; i < count; ++i)
		{
			if (field != &offers[i].state || *field < RULE_EQUIPPED) continue;
			for (int j = 1; j < count; ++j)
				if (j != i && offers[j].state >= RULE_EQUIPPED)
					offers[j].state = RULE_UNLOCKED;
		}
	}
}

static void
RE_Select(rules_row_t *row)
{
	int i = row->id;
	pp_rules_t *r = &redit.draft;
	switch (row->action)
	{
	case RE_BACK: RE_Back(); break;
	case RE_DISCARD: M_PopMenu(); break;
	case RE_FLAGS: M_Menu_DMOptions_f(); break;
	case RE_MODE_DEFAULTS:
		for (int j = 0; j < MR_COUNT; ++j)
			if ((int)pp_mode_rules[j].mode == i)
				r->mode_values[j] = pp_mode_rules[j].standard;
		break;
	case RE_NAME: Keyboard_Name("File name", redit.filename); break;
	case RE_GROUP: Keyboard_Name("Group", r->group); break;
	case RE_FILE:
		if (RE_Dirty() && redit.pages[redit.depth].page != RE_CHANGE)
			RE_Page(RE_CHANGE, i);
		else
			RE_Load(redit.files[i]);
		break;
	case RE_WRITE:
		if (RE_Builtin(redit.filename))
		{
			Q_strlcpy(redit.error, "This is a preset name. Choose another file name.", sizeof(redit.error));
			break;
		}
		if (!i && RE_Exists(redit.filename))
		{
			RE_Page(RE_CONFIRM, 0);
			break;
		}
		if (PP_RulesSave(r, FS_Gamedir(), redit.filename, redit.error))
		{
			Cvar_Set("sv_ruleset", redit.filename);
			M_PopMenu();
		}
		break;
	case RE_APPLY:
		if (RE_Dirty())
		{
			if (PP_RulesValidate(r, redit.error))
				RE_Page(RE_SAVE, 0);
			break;
		}
		Cvar_Set("sv_ruleset", redit.profile);
		M_PopMenu();
		break;
	case RE_EXCLUSIVE:
	{
		int ammo = pp_items[i].ammo;
		for (int j = 0; j < RI_COUNT; ++j)
		{
			pp_item_rule_t *item = &r->items[j];
			if (pp_items[j].category != RI_PICKUP)
			{
				int keep = j == i || j == ammo;
				item->allowed = keep;
				if (!keep)
					item->start = 0;
				item->map = j == ammo;
				item->drop = 0;
				item->replace = j == ammo ? -1 : ammo;
			}
			else if (item->replace >= 0 && pp_items[item->replace].category != RI_PICKUP)
				item->replace = -1;
		}
		RE_Equip(i);
		r->map_vehicles = false;
		RE_Back();
		break;
	}
	case RE_EQUIP: RE_Equip(i); break;
	default: RE_Page(row->action, i); break;
	}
}

static void
RE_SaveNumber(const char *value)
{
	rules_row_t *row = &redit.rows[s_rules_editor.cursor];
	int number = atoi(value);
	*row->field = Q_clamp(number, row->min, row->max);
	RE_Sync(row->field);
}

static const char *
RulesEditor_Key(int key)
{
	menuframework_s *m = &s_rules_editor;
	if (*redit.error)
	{
		*redit.error = 0;
		return menu_out_sound;
	}
	RE_Build();
	rules_row_t *row = &redit.rows[m->cursor];
	int k = Key_GetMenuKey(key);
	if (row->number && k == K_ENTER && key != K_MOUSE1 && Keyboard_Wanted(key))
	{
		char value[16], maximum[16];
		Com_sprintf(value, sizeof(value), "%d", Q_max(0, *row->field));
		Com_sprintf(maximum, sizeof(maximum), "%d", row->max);
		redit.typing = false;
		Keyboard_Open(row->ui.name, value, strlen(maximum) + 1, KB_NUMBER, false, RE_SaveNumber);
		return NULL;
	}
	if (row->field && row->step > 1 && ((k == K_ENTER && key != K_MOUSE1) || key == K_BTN_WEST))
	{
		/* Preserve the desktop Enter and gamepad decrement shortcuts. */
		int next = *row->field + (key == K_BTN_WEST ? -1 : 1);
		*row->field = Q_clamp(next, row->min, row->max);
		redit.typing = false;
		RE_Sync(row->field);
		return menu_move_sound;
	}
	if (row->number &&
		((key >= '0' && key <= '9') || key == K_BACKSPACE))
	{
		/* Keep partial input below the minimum so typing 150 into a
		 * 25..500 field doesn't turn the first digit into 25. */
		int digits = redit.typing ? redit.typed_value : *row->field;
		int next = key == K_BACKSPACE ? digits / 10 :
			(redit.typing ? digits * 10 : 0) + key - '0';
		redit.typed_value = Q_min(next, row->max);
		*row->field = Q_clamp(next, row->min, row->max);
		redit.typing = true;
		RE_Sync(row->field);
		return menu_move_sound;
	}
	redit.typing = false;
	switch (k)
	{
	case K_ESCAPE:
	case K_BACKSPACE:
		RE_Back();
		return menu_out_sound;
	case K_UPARROW:
	case K_DOWNARROW:
		m->cursor = (m->cursor + m->nitems + (k == K_UPARROW ? -1 : 1)) % m->nitems;
		return menu_move_sound;
	case K_HOME: m->cursor = 0; return menu_move_sound;
	case K_END: m->cursor = m->nitems - 1; return menu_move_sound;
	case K_PGUP: m->cursor = Q_max(0, m->cursor - 6); return menu_move_sound;
	case K_PGDN: m->cursor = Q_min(m->nitems - 1, m->cursor + 6); return menu_move_sound;
	case K_LEFTARROW:
	case K_RIGHTARROW:
	case K_ENTER:
		if (row->field)
		{
			int direction = key == K_MOUSE1 ?
				(pointer_x < redit.split_x[m->cursor] ? -1 : 1) : (k == K_LEFTARROW ? -1 : 1);
			RE_Adjust(row, direction, key == K_SHOULDER_LEFT || key == K_SHOULDER_RIGHT || keydown[K_SHIFT]);
			RE_Sync(row->field);
		}
		else if (k == K_ENTER)
			RE_Select(row);
		else
			return NULL;
		return menu_move_sound;
	}
	return NULL;
}

static void
RE_Text(int x, int y, int width, const char *text, int scale, qboolean highlight)
{
	int n = (int)strlen(text), limit = width / (8 * scale);
	for (int i = 0; i < n && i < limit; ++i)
	{
		int ch = n > limit && i >= limit - 2 ? '.' : (unsigned char)text[i];
		Draw_CharScaled(x + i * 8 * scale, y, (ch & 127) + (highlight ? 128 : 0), scale);
	}
}

static void
RulesEditor_Draw(void)
{
	menuframework_s *m = &s_rules_editor;
	int scale = Q_max(1, Q_min(viddef.width / 400, viddef.height / 300));
	int w = Q_min(viddef.width, 440 * scale);
	int x = (viddef.width - w) / 2, pad = 8 * scale;
	int row_h = (w < 352 * scale ? 26 : 19) * scale;
	int count = Q_clamp((viddef.height - 80 * scale) / row_h, 1, 15);
	RE_Build();
	count = Q_min(count, m->nitems);
	int h = 76 * scale + count * row_h;
	int y = (viddef.height - h) / 2;
	char label[48];
	Draw_Fill(x, y, w, h, PP_UI_SURFACE);
	if (redit.error[0])
	{
		char lines[10][80];
		int n = M_CompactWrapLines(redit.error, lines, w / pad - 4, ARRLEN(lines));
		y = (viddef.height - (n + 2) * 14 * scale) / 2;
		Draw_Fill(x + pad, y - pad, w - 2 * pad, (n + 2) * 14 * scale + 2 * pad, PP_UI_ROW);
		RE_Text(x + 2 * pad, y, w - 4 * pad, "Check ruleset", scale, true);
		for (int i = 0; i < n; ++i)
			RE_Text(x + 2 * pad, y + (i + 1) * 14 * scale, w - 4 * pad, lines[i], scale, false);
		RE_Text(x + 2 * pad, y + (n + 1) * 14 * scale, w - 4 * pad, "Press a button to close", scale, true);
		M_PointerRow(m, m->cursor, 0, 0, viddef.width, viddef.height);
		return;
	}
	Draw_Fill(x + pad, y + pad, 2 * scale, 20 * scale, PP_UI_BRASS);
	RE_Text(x + 2 * pad, y + pad, w - 10 * pad, m->title, scale, false);
	Com_sprintf(label, sizeof(label), "%s%s", redit.profile, RE_Dirty() ? " *" : "");
	RE_Text(x + 2 * pad, y + 21 * scale, w - 3 * pad, label, scale, true);
	Com_sprintf(label, sizeof(label), "%d/%d", m->cursor + 1, m->nitems);
	RE_Text(x + w - (strlen(label) + 1) * pad, y + pad, 7 * pad, label, scale, false);
	y += 35 * scale;
	m->compact_top = Q_clamp(m->compact_top, m->cursor - count + 1, m->cursor);
	for (int i = m->compact_top; i < m->compact_top + count && i < m->nitems; ++i, y += row_h)
	{
		rules_row_t *row = &redit.rows[i];
		qboolean focus = m->cursor == i;
		int right = x + w - 2 * pad;
		int space = w - 4 * pad;
		qboolean stacked = (int)(strlen(row->value) + strlen(row->ui.name) + 5) * pad > space &&
			row_h >= 24 * scale;
		int text_y = y + (stacked ? 3 * scale : (row_h - pad - 2 * scale) / 2);
		int value_y = stacked ? y + 14 * scale : text_y;
		const char *value = row->value;
		if (row->field)
		{
			Com_sprintf(label, sizeof(label), "< %s >", value);
			value = label;
		}
		if (!*value && row->action != RE_BACK && row->action != RE_DISCARD)
			value = ">";
		int length = Q_min((int)strlen(value) * pad,
			stacked ? space : space - Q_min(space / 2, (int)strlen(row->ui.name) * pad) - pad);
		redit.split_x[i] = right - length + 2 * pad;
		Draw_Fill(x + pad, y, w - 2 * pad, row_h - 2 * scale, focus ? PP_UI_FOCUS : PP_UI_ROW);
		if (focus)
			Draw_Fill(x + pad, y, 3 * scale, row_h - 2 * scale, PP_UI_BRASS);
		RE_Text(x + 2 * pad, text_y, stacked ? space : space - length - pad, row->ui.name, scale, focus);
		RE_Text(right - length, value_y, length, value, scale, !focus);
		M_PointerRow(m, i, x + pad, y, w - 2 * pad, row_h);
	}
	Draw_Fill(x + pad, y + 3 * scale, w - 2 * pad, scale, PP_UI_EDGE);
	rules_row_t *focus = &redit.rows[m->cursor];
	RE_Text(x + pad, y + 9 * scale, w - 2 * pad, focus->ui.statusbar, scale, true);
	const char *help = focus->field ? "< > Change    B Back" : "A Select      B Back";
	if (japanese_confirm)
		help = focus->field ? "< > Change    A Back" : "B Select      A Back";
	if (menu_gamepad && focus->number)
		help = japanese_confirm ? "B Keypad    < > Change" : "A Keypad    < > Change";
	else if (w >= 352 * scale && !menu_gamepad)
		help = focus->field ? "< > Change     Esc / right click to go back" :
			"Enter or click    Esc / right click to go back";
	RE_Text(x + pad, y + 23 * scale, w - 2 * pad, help, scale, false);
}

static void
RulesEditor_Open(void)
{
	memset(&redit, 0, sizeof(redit));
	s_rules_editor = (menuframework_s){.draw = RulesEditor_Draw, .key = RulesEditor_Key};
	RE_Load("standard");
	RE_Load(Cvar_VariableString("sv_ruleset"));
	RE_Build();
	M_PushMenu(&s_rules_editor);
}

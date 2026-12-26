/* Avoid repeated locked, full-table configuration searches per light/draw.
   Cache values only until the settings generation changes; names and defaults
   remain owned by port_config.c. No map, object or host-policy state is cached. */
#include "lighting_config.h"
#include <string.h>

int config_boolean(const char *name);
unsigned long config_changes(void);

static struct
{
	const char *name;
	int value;
} preferences[] = {
	{"display.plasma_lighting", 0},
	{"display.muzzle_lighting", 0},
	{"display.plasma_occlusion", 0},
	{"display.ammo_counter_lighting", 0},
	{"display.needler_lighting", 0},
	{"display.jackal_shield_lighting", 0},
	{"display.covenant_shield_lighting", 0},
	{"display.fuel_rod_lighting", 0},
	{"display.weapon_glow", 0},
	{"display.environment_fixtures", 0},
	{"display.emissive_shader_shadows", 0},
	{"display.flashlight_shadows", 0},
	{"display.vehicle_lighting", 0},
	{"display.world_lighting", 0}
};

int lighting_config_boolean(const char *name)
{
	static unsigned long changes;
	static int ready;
	/* Where the name at each address was last found: callers pass literals,
	   which the linker mostly shares with the table's. Only a hint, for the
	   name there is still compared where the address is another. */
	static volatile unsigned char found[256];
	unsigned int i, slot = (unsigned int)((unsigned long)name ^ (unsigned long)name >> 8) & 255;
	if (!ready || changes != config_changes())
	{
		/* A concurrent settings change must cause another refresh, rather
		   than label partially read preferences with the newer generation. */
		changes = config_changes();
		for (i = 0; i < sizeof(preferences) / sizeof(preferences[0]); i++)
			preferences[i].value = config_boolean(preferences[i].name);
		ready = 1;
	}
	i = found[slot];
	if (name == preferences[i].name || !strcmp(name, preferences[i].name)) return preferences[i].value;
	for (i = 0; i < sizeof(preferences) / sizeof(preferences[0]); i++)
		if (!strcmp(name, preferences[i].name))
		{
			found[slot] = (unsigned char)i;
			return preferences[i].value;
		}
	return config_boolean(name);
}

/* Either preference enables the combined control in profiles saved before
   the fixture and flashlight rows were joined. Saving the row sets both. */
int lighting_fixture_shadows_enabled(void)
{
	return lighting_config_boolean("display.environment_fixtures") ||
		lighting_config_boolean("display.flashlight_shadows");
}

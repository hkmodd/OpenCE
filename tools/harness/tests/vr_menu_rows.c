/* VR SETUP's pages as the generator writes them, each choice of the rows that others follow */
#include "harness.h"
#include <string.h>

#define NUMBEROF(a) ((short)(sizeof(a) / sizeof((a)[0])))
#define MAXIMUM_STRINGS 64
#define MAXIMUM_ROWS 12
#define TOP 73
#define BUTTONS 414

struct widget_instance
{
	long definition_tag_index;
	short type, vertical_offset;
	struct widget_instance *parent, *child, *next, *previous, *focused_child;
	const char *name;
	boolean visible;
	union { struct { short selected_index, number_of_items; } list; } parameters;
};
#include "under_test_types.inc"

static struct pc_menu_setting settings[MAXIMUM_ROWS];
struct pc_menu_setting *pc_menu_setting_get(long index) { return index >= 0 && index < MAXIMUM_ROWS ? &settings[index] : NULL; }

#include "under_test.inc"

struct page
{
	const char *name;
	int count;
	struct { const char *row, *spinner; int value_count; const char *values[MAXIMUM_STRINGS]; } rows[MAXIMUM_ROWS];
};
struct choice { int page, chosen[MAXIMUM_ROWS], visible[MAXIMUM_ROWS]; };
#include "pages.inc"

static void check_choice(const struct choice *choice)
{
	const struct page *page = &pages[choice->page];
	struct widget_instance list, rows[MAXIMUM_ROWS + 1], spinners[MAXIMUM_ROWS];
	int focus, i, pass;

	for (focus = 0; focus <= page->count; focus++)
	{
		memset(&list, 0, sizeof(list)); memset(rows, 0, sizeof(rows)); memset(spinners, 0, sizeof(spinners));
		list.name = "options_menu";
		list.child = rows;
		for (i = 0; i <= page->count; i++)
		{
			rows[i].name = i == page->count ? "button_bar" : page->rows[i].row;
			rows[i].parent = &list;
			/* (some hidden by the choice before) */
			rows[i].visible = i == page->count || (i & 1);
			rows[i].vertical_offset = (short)(i == page->count ? BUTTONS : TOP + i * SPACING);
			rows[i].next = i < page->count ? &rows[i + 1] : NULL;
			rows[i].previous = i ? &rows[i - 1] : NULL;
			if (i == page->count)
				break;
			rows[i].child = &spinners[i];
			spinners[i].parent = &rows[i];
			spinners[i].type = 2;
			spinners[i].name = page->rows[i].spinner;
			spinners[i].definition_tag_index = i;
			spinners[i].parameters.list.selected_index = (short)choice->chosen[i];
			settings[i].value_count = (short)page->rows[i].value_count;
			memcpy((void *)settings[i].values, page->rows[i].values, sizeof(page->rows[i].values));
		}
		list.focused_child = &rows[focus];
		list.parameters.list.selected_index = (short)focus;
		/* (every frame: the second leaves all as the first put it) */
		for (pass = 0; pass < 2; pass++)
		{
			int top = TOP, above = 0;

			vr_rows_show(&list);
			for (i = 0; i < page->count; i++)
			{
				CHECK(rows[i].visible == choice->visible[i], "%s: %s shown %d, wanted %d", page->name, rows[i].name,
					rows[i].visible, choice->visible[i]);
				if (!rows[i].visible)
					continue;
				CHECK(rows[i].vertical_offset == top, "%s: %s at %d, wanted %d", page->name, rows[i].name,
					rows[i].vertical_offset, top);
				top += SPACING;
				if (i <= focus)
					above = i;
			}
			if (focus == page->count)
				above = focus;
			CHECK(list.focused_child == &rows[above] && list.parameters.list.selected_index == above,
				"%s: the focus of %s went to %s", page->name, rows[focus].name, list.focused_child->name);
			CHECK(rows[page->count].visible && rows[page->count].vertical_offset == BUTTONS, "%s: the buttons moved", page->name);
		}
	}
}

int main(int argc, char **argv)
{
	int i;

	(void)argc; (void)argv;
	for (i = 0; i < NUMBEROF(choices); i++)
		check_choice(&choices[i]);
	printf("%d choices\n", (int)NUMBEROF(choices));
	return 0;
}

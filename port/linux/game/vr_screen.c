/*
VR_SCREEN.C

A Ghost's hood as its driver's screen (display.vr, vr.vehicle_screen).

The game never seats a camera in a Ghost: its driver looks at the inside of
the hood, which hides what is ahead. Here the hood is what it looks like
from outside, the shroud of a screen: a glass is laid inside it, the hull is
not drawn where the glass is seen (vr_screen_gl.c, by the stencil), and what
is drawn on the glass is little and still.

The glass is found in the hull, not written down for one model. From the
eyes, level and ahead, the hood is followed outward in each direction to
where it ends; the glass stops VR_SCREEN_INSET short of that, all round, so
that a rim of the hood frames it, and no lower than VR_SCREEN_LOWEST, where
the vehicle's own display begins. At its edge it lies on the hood and between its
edges it is as smooth as a blown pane, never behind the hood: both eyes see
one surface, and no part of the hull before it. Both halves are the same.
*/

#include "vr_screen.h"
#include <math.h>
#include <string.h>

#define VR_SCREEN_DEGREES 0.0174532925f
/* the glass's middle, over the level (radians) */
#define VR_SCREEN_MIDDLE (7.0f * VR_SCREEN_DEGREES)
/* its lowest, and how near the hood's end it comes */
#define VR_SCREEN_LOWEST (-8.5f * VR_SCREEN_DEGREES)
#define VR_SCREEN_INSET (3.0f * VR_SCREEN_DEGREES)
/* the frame, past the edge */
#define VR_SCREEN_FRAME (1.6f * VR_SCREEN_DEGREES)
/* the furthest a hood reaches from its middle, and the narrowest there is a
use for */
#define VR_SCREEN_WIDEST (48.0f * VR_SCREEN_DEGREES)
#define VR_SCREEN_NARROWEST (12.0f * VR_SCREEN_DEGREES)
/* a hood is within these of the eyes (metres) */
#define VR_SCREEN_NEAR 0.12f
#define VR_SCREEN_FAR 1.7f
/* a triangle is this much larger than it is (of its sides): the model's halves
meet in the middle, where the eyes look along the seam */
#define VR_SCREEN_SEAM 0.004f
/* it is followed in steps of this, and its end found by halving one */
#define VR_SCREEN_STEP (3.0f * VR_SCREEN_DEGREES)
#define VR_SCREEN_HALVES 5
/* the glass is this much nearer than the hood */
#define VR_SCREEN_BEFORE 0.95f
/* its outline and its depth smoothed, each this often */
#define VR_SCREEN_SMOOTHED 6
/* it opens in this long (seconds), and closes faster */
#define VR_SCREEN_OPENS 1.1f
#define VR_SCREEN_CLOSES 0.35f

/* the hull's triangles before the eyes, the only ones a hood's glass can meet:
a corner of each and its two sides from there (metres) */
enum
{
	VR_SCREEN_TRIANGLES = 4096
};

struct vr_screen_hull
{
	int count;
	float triangles[VR_SCREEN_TRIANGLES][3][3];
};

static void vr_screen_hull_read(
	vr_screen_triangle triangle,
	const void *hull,
	struct vr_screen_hull *read)
{
	float corners[3][3];
	long index;

	read->count = 0;
	for (index = 0; read->count < VR_SCREEN_TRIANGLES && triangle(hull, index, corners); index++)
	{
		int corner, axis;

		if (corners[0][0] < 0.0f && corners[1][0] < 0.0f && corners[2][0] < 0.0f)
			continue;
		for (corner = 0; corner < 3; corner++)
			for (axis = 0; axis < 3; axis++)
				read->triangles[read->count][corner][axis] =
					corners[corner][axis] - (corner ? corners[0][axis] : 0.0f);
		read->count++;
	}
}

/* the way `out` from the middle, `around` it from the right through the top */
static void vr_screen_way(
	float around,
	float out,
	float angle[2],
	float way[3])
{
	float right = out * cosf(around), up = out * sinf(around), high = VR_SCREEN_MIDDLE + up;

	angle[0] = right;
	angle[1] = up;
	way[0] = cosf(high) * cosf(right);
	way[1] = -cosf(high) * sinf(right);
	way[2] = sinf(high);
}

/* how far the hull is that way, 0 for none within a hood's reach */
static float vr_screen_look(
	const struct vr_screen_hull *hull,
	const float way[3])
{
	float nearest = VR_SCREEN_FAR;
	int index;

	for (index = 0; index < hull->count; index++)
	{
		const float *corner = hull->triangles[index][0], *first = hull->triangles[index][1];
		const float *second = hull->triangles[index][2];
		float across[3], turned[3], over, u, v, away;

		across[0] = way[1] * second[2] - way[2] * second[1];
		across[1] = way[2] * second[0] - way[0] * second[2];
		across[2] = way[0] * second[1] - way[1] * second[0];
		over = first[0] * across[0] + first[1] * across[1] + first[2] * across[2];
		if (fabsf(over) < 1e-9f)
			continue;
		u = -(corner[0] * across[0] + corner[1] * across[1] + corner[2] * across[2]) / over;
		if (u < -VR_SCREEN_SEAM || u > 1.0f + VR_SCREEN_SEAM)
			continue;
		turned[0] = corner[2] * first[1] - corner[1] * first[2];
		turned[1] = corner[0] * first[2] - corner[2] * first[0];
		turned[2] = corner[1] * first[0] - corner[0] * first[1];
		v = (way[0] * turned[0] + way[1] * turned[1] + way[2] * turned[2]) / over;
		if (v < -VR_SCREEN_SEAM || u + v > 1.0f + VR_SCREEN_SEAM)
			continue;
		away = (second[0] * turned[0] + second[1] * turned[1] + second[2] * turned[2]) / over;
		if (away > VR_SCREEN_NEAR && away < nearest)
			nearest = away;
	}
	return nearest < VR_SCREEN_FAR ? nearest : 0.0f;
}

/* ... at `out` from the middle, the nearer of the two halves' (0 with
either open) */
static float vr_screen_hood(
	const struct vr_screen_hull *hull,
	float around,
	float out)
{
	float angle[2], way[3], right, left;

	vr_screen_way(around, out, angle, way);
	right = vr_screen_look(hull, way);
	if (!(right > 0.0f))
		return 0.0f;
	way[1] = -way[1];
	left = vr_screen_look(hull, way);
	return left < right ? left : right;
}

/* the ring's values eased toward their neighbours', never over `most` */
static void vr_screen_smooth(
	float ring[VR_SCREEN_SECTORS],
	const float most[VR_SCREEN_SECTORS])
{
	int pass, sector;

	for (pass = 0; pass < VR_SCREEN_SMOOTHED; pass++)
	{
		float before[VR_SCREEN_SECTORS];

		memcpy(before, ring, sizeof(before));
		for (sector = 0; sector < VR_SCREEN_SECTORS; sector++)
		{
			float eased = 0.5f * before[sector] + 0.25f * (before[(sector + 1) % VR_SCREEN_SECTORS] +
				before[(sector + VR_SCREEN_SECTORS - 1) % VR_SCREEN_SECTORS]);

			ring[sector] = eased < most[sector] ? eased : most[sector];
		}
	}
}

int vr_screen_fit(
	vr_screen_triangle triangle,
	const void *hull,
	struct vr_screen *screen)
{
	static struct vr_screen_hull read;
	float edge[VR_SCREEN_SECTORS], most[VR_SCREEN_SECTORS], depth[VR_SCREEN_SECTORS], hood[VR_SCREEN_SECTORS];
	float middle, mean = 0.0f;
	unsigned short *index = screen->indices;
	int sector, ring;

	vr_screen_hull_read(triangle, hull, &read);
	middle = vr_screen_hood(&read, 0.0f, 0.0f) * VR_SCREEN_BEFORE;
	if (!(middle > 0.0f))
		return 0;
	/* (the right half, from the bottom to the top, and the left as it) */
	for (sector = -VR_SCREEN_SECTORS / 4; sector <= VR_SCREEN_SECTORS / 4; sector++)
	{
		float around = (float)sector * (360.0f / VR_SCREEN_SECTORS) * VR_SCREEN_DEGREES;
		float end = 0.0f, past = VR_SCREEN_WIDEST, lowest = VR_SCREEN_WIDEST;
		int right = (sector + VR_SCREEN_SECTORS) % VR_SCREEN_SECTORS;
		int left = (VR_SCREEN_SECTORS / 2 - sector) % VR_SCREEN_SECTORS;
		int halves;

		if (sector < 0 && (VR_SCREEN_LOWEST - VR_SCREEN_MIDDLE) / sinf(around) < lowest)
			lowest = (VR_SCREEN_LOWEST - VR_SCREEN_MIDDLE) / sinf(around);
		while (end < VR_SCREEN_WIDEST)
		{
			if (!(vr_screen_hood(&read, around, end + VR_SCREEN_STEP) > 0.0f))
			{
				past = end + VR_SCREEN_STEP;
				break;
			}
			end += VR_SCREEN_STEP;
			/* (as far as the glass would go) */
			if (end > lowest + VR_SCREEN_INSET)
				break;
		}
		for (halves = 0; past < VR_SCREEN_WIDEST && halves < VR_SCREEN_HALVES; halves++)
		{
			float half = (end + past) * 0.5f;

			if (vr_screen_hood(&read, around, half) > 0.0f)
				end = half;
			else
				past = half;
		}
		end -= VR_SCREEN_INSET;
		if (end > lowest)
			end = lowest;
		if (end < VR_SCREEN_NARROWEST)
			return 0;
		most[right] = most[left] = end;
	}
	memcpy(edge, most, sizeof(edge));
	vr_screen_smooth(edge, most);
	for (sector = 0; sector < VR_SCREEN_SECTORS; sector++)
	{
		hood[sector] = vr_screen_hood(&read,
			(float)sector * (360.0f / VR_SCREEN_SECTORS) * VR_SCREEN_DEGREES, edge[sector]) * VR_SCREEN_BEFORE;
		if (!(hood[sector] > 0.0f))
			return 0;
	}
	memcpy(depth, hood, sizeof(depth));
	vr_screen_smooth(depth, hood);
	for (sector = 0; sector < VR_SCREEN_SECTORS; sector++)
		mean += depth[sector] / (float)VR_SCREEN_SECTORS;
	if (middle > mean)
		middle = mean;
	memset(&screen->vertices[0], 0, sizeof(screen->vertices[0]));
	{
		float way[3];
		int axis;

		vr_screen_way(0.0f, 0.0f, screen->vertices[0].angle, way);
		for (axis = 0; axis < 3; axis++)
			screen->vertices[0].place[axis] = way[axis] * middle;
		screen->vertices[0].edge = VR_SCREEN_WIDEST / VR_SCREEN_DEGREES;
	}
	for (ring = 1; ring <= VR_SCREEN_RINGS + VR_SCREEN_FRAME_RINGS; ring++)
	{
		for (sector = 0; sector < VR_SCREEN_SECTORS; sector++)
		{
			struct vr_screen_vertex *vertices = &screen->vertices[1 + (ring - 1) * VR_SCREEN_SECTORS];
			struct vr_screen_vertex *vertex = &vertices[sector];
			float around = (float)sector * (360.0f / VR_SCREEN_SECTORS) * VR_SCREEN_DEGREES;
			float from = (float)ring / VR_SCREEN_RINGS, out = edge[sector] * from, off, there, way[3];
			int axis;

			/* (the left half is the right's, done with it) */
			if (sector > VR_SCREEN_SECTORS / 4 && sector < VR_SCREEN_SECTORS * 3 / 4)
				continue;
			if (ring > VR_SCREEN_RINGS)
			{
				from = 1.0f;
				out = edge[sector] + VR_SCREEN_FRAME * (float)(ring - VR_SCREEN_RINGS) / VR_SCREEN_FRAME_RINGS;
			}
			off = middle + (depth[sector] - middle) * from * from;
			there = vr_screen_hood(&read, around, out) * VR_SCREEN_BEFORE;
			if (there > 0.0f && there < off)
				off = there;
			vr_screen_way(around, out, vertex->angle, way);
			for (axis = 0; axis < 3; axis++)
				vertex->place[axis] = way[axis] * off;
			vertex->from = from;
			vertex->edge = (edge[sector] - out) / VR_SCREEN_DEGREES;
			if (sector == VR_SCREEN_SECTORS / 4 || sector == VR_SCREEN_SECTORS * 3 / 4)
				continue;
			vertices[(VR_SCREEN_SECTORS * 3 / 2 - sector) % VR_SCREEN_SECTORS] = *vertex;
			vertices[(VR_SCREEN_SECTORS * 3 / 2 - sector) % VR_SCREEN_SECTORS].place[1] = -vertex->place[1];
			vertices[(VR_SCREEN_SECTORS * 3 / 2 - sector) % VR_SCREEN_SECTORS].angle[0] = -vertex->angle[0];
		}
	}
	for (ring = 0; ring < VR_SCREEN_RINGS + VR_SCREEN_FRAME_RINGS; ring++)
	{
		for (sector = 0; sector < VR_SCREEN_SECTORS; sector++)
		{
			int next = (sector + 1) % VR_SCREEN_SECTORS;
			unsigned short outer = (unsigned short)(1 + ring * VR_SCREEN_SECTORS);
			unsigned short inner = (unsigned short)(ring ? outer - VR_SCREEN_SECTORS : 0);

			*index++ = (unsigned short)(ring ? inner + sector : 0);
			*index++ = (unsigned short)(outer + sector);
			*index++ = (unsigned short)(outer + next);
			if (!ring)
				continue;
			*index++ = (unsigned short)(inner + sector);
			*index++ = (unsigned short)(outer + next);
			*index++ = (unsigned short)(inner + next);
		}
	}
	return 1;
}

float vr_screen_open(
	float open,
	int shown,
	float seconds)
{
	if (!(seconds > 0.0f))
		return open;
	open += shown ? seconds / VR_SCREEN_OPENS : -seconds / VR_SCREEN_CLOSES;
	return open < 0.0f ? 0.0f : open > 1.0f ? 1.0f : open;
}

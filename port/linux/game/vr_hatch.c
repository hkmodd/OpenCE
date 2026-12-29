/*
VR_HATCH.C

A tank's driver shut in under the hatch (vr.vehicle_screen).

Open, the driver's eyes are over the hull (vr_tank_raise). A quick duck
shuts the hatch, as a tank's driver goes down into the hull: the seat goes
down with it, so that the player straightens again and is inside. Rising on
their toes opens it, or a push at the roof with the free hand; that hand can
pull it shut too, from over the head, and a button does either, for a player
who cannot duck.

Inside, the walls are glass: of the tank only the turret is drawn, over the
driver, and round them a shell of this file's own (vr_hatch_gl.c), and not
the model's: its inside is closed all round, a hand's breadth from the eyes,
and was never meant to be seen. The shell is a rounded box, glass from the
chest up to the roof, metal under it, with the instruments' panel ahead,
under the arms.
*/

#include "vr_hatch.h"

#include <math.h>
#include <string.h>

/* a duck: this far down, not so far aside (a lean goes down too), for so
long; a rise */
#define VR_HATCH_DUCK 0.12f
#define VR_HATCH_LEAN 1.0f
#define VR_HATCH_DUCKS 0.2f
#define VR_HATCH_RISE 0.08f
#define VR_HATCH_RISES 0.15f
/* a hand at the roof, for so long; one that takes hold of the hatch, over
the head, and how far it pulls */
#define VR_HATCH_PUSH 0.16f
#define VR_HATCH_PUSHES 0.1f
#define VR_HATCH_TAKES 0.12f
#define VR_HATCH_PULL 0.20f
/* the hatch moves again after so long */
#define VR_HATCH_WAIT 0.8f
/* the player sits otherwise: their rest follows in this long */
#define VR_HATCH_SETTLES 3.0f
/* the glass comes on so long after the hatch is shut, in this long */
#define VR_HATCH_DARK 0.35f
#define VR_HATCH_LIGHTS 0.9f

int vr_hatch_update(
	struct vr_hatch *hatch,
	const struct vr_hatch_now *now)
{
	float up, aside, hand, last = 0.0f;
	int axis, asked, moves;

	if (!hatch->begun)
	{
		hatch->begun = 1;
		memcpy(hatch->rest, now->head, sizeof(hatch->rest));
		hatch->held = 0.0f;
		hatch->pulling = 0;
	}
	up = now->head[2] - hatch->rest[2];
	hand = now->hand - hatch->rest[2];
	aside = hypotf(now->head[0] - hatch->rest[0], now->head[1] - hatch->rest[1]);
	hatch->since += now->seconds;
	/* (who sits lower, or further forward, for good: not as they duck) */
	if (!hatch->shut && up > -VR_HATCH_DUCK * 0.5f)
	{
		for (axis = 0; axis < 3; axis++)
			hatch->rest[axis] += (now->head[axis] - hatch->rest[axis]) * (1.0f - expf(-now->seconds / VR_HATCH_SETTLES));
	}
	if (hatch->shut)
	{
		asked = up > VR_HATCH_RISE ? 1 : now->hand_valid && hand > VR_HATCH_PUSH ? 2 : 0;
		last = asked == 1 ? VR_HATCH_RISES : VR_HATCH_PUSHES;
		hatch->pulling = 0;
	}
	else
	{
		asked = up < -VR_HATCH_DUCK && aside < -up * VR_HATCH_LEAN;
		last = VR_HATCH_DUCKS;
		if (!now->hand_valid || !now->hand_shut)
		{
			hatch->pulling = 0;
		}
		else if (!hatch->pulling)
		{
			/* (a fist made there: one that comes up has something else in
			mind) */
			hatch->pulling = hand > VR_HATCH_TAKES ? 1 : -1;
			hatch->pulled = now->hand;
		}
	}
	hatch->held = asked ? hatch->held + now->seconds : 0.0f;
	moves = hatch->since >= VR_HATCH_WAIT && (now->pressed || (asked && hatch->held >= last) ||
		(hatch->pulling > 0 && now->hand < hatch->pulled - VR_HATCH_PULL));
	if (moves)
	{
		hatch->shut = !hatch->shut;
		hatch->since = hatch->held = 0.0f;
		hatch->pulling = 0;
		/* (opened on their toes, or by a hand: what they do to it is over) */
		hatch->lit = 0.0f;
		/* (and one who sits lower than as it shut is not ducking still: it
		would shut again on them; on the toes, or in a push, their rest is as
		it was) */
		if (!hatch->shut)
		{
			hatch->rest[0] = now->head[0];
			hatch->rest[1] = now->head[1];
			if (now->head[2] < hatch->rest[2])
				hatch->rest[2] = now->head[2];
		}
	}
	if (hatch->shut && hatch->since > VR_HATCH_DARK)
		hatch->lit = hatch->lit + now->seconds / VR_HATCH_LIGHTS < 1.0f ? hatch->lit + now->seconds / VR_HATCH_LIGHTS : 1.0f;
	return moves;
}

/* ---------- the shell */

/* its half lengths ahead, back and aside at the glass's foot, and how square
it is */
#define VR_HATCH_AHEAD 0.80f
#define VR_HATCH_BACK 0.40f
#define VR_HATCH_ASIDE 0.42f
#define VR_HATCH_SQUARE 4.0f
/* the instruments' panel: its face's half width, and its top and foot,
ahead and up; how deep its sides are */
#define VR_HATCH_PANEL_ASIDE 0.27f
static const float vr_hatch_panel[2][2] = { { 0.655f, -0.345f }, { 0.580f, -0.600f } };
#define VR_HATCH_PANEL_DEEP 0.12f

/* from the foot of the glass up over the head, and from it down: how much of
the foot's outline, and how high */
static const float vr_hatch_rows[VR_HATCH_ROWS][2] =
{
	{ 1.00f, -0.340f }, { 1.00f, -0.250f }, { 1.00f, -0.160f }, { 0.995f, -0.080f }, { 0.98f, -0.020f },
	{ 0.95f, 0.030f }, { 0.90f, 0.075f }, { 0.83f, 0.110f }, { 0.74f, 0.138f }, { 0.62f, 0.158f },
	{ 0.48f, 0.170f }, { 0.32f, 0.176f }, { 0.16f, 0.179f }, { 0.0f, 0.180f },
	{ 1.00f, -0.340f }, { 0.90f, -0.345f }, { 0.86f, -0.600f }, { 0.86f, -1.000f }, { 0.0f, -1.000f }
};

static struct vr_hatch_vertex *vr_hatch_corner(
	struct vr_hatch_vertex *vertex,
	float ahead,
	float aside,
	float up,
	int part)
{
	vertex->place[0] = ahead;
	vertex->place[1] = aside;
	vertex->place[2] = up;
	vertex->at[0] = vertex->at[1] = 0.0f;
	vertex->part = (float)part;
	return vertex;
}

void vr_hatch_shell(
	struct vr_hatch_vertex vertices[VR_HATCH_VERTICES],
	unsigned short indices[VR_HATCH_INDICES])
{
	struct vr_hatch_vertex *vertex = vertices;
	unsigned short *index = indices;
	float tall;
	int row, sector, side, face;

	for (row = 0; row < VR_HATCH_ROWS; row++)
	{
		for (sector = 0; sector <= VR_HATCH_SECTORS; sector++)
		{
			float turn = (float)(sector % VR_HATCH_SECTORS) * (6.2831853f / (float)VR_HATCH_SECTORS);
			float ahead = cosf(turn), aside = sinf(turn);
			float away = vr_hatch_rows[row][0] / powf(powf(fabsf(ahead) / (ahead > 0.0f ? VR_HATCH_AHEAD : VR_HATCH_BACK),
				VR_HATCH_SQUARE) + powf(fabsf(aside) / VR_HATCH_ASIDE, VR_HATCH_SQUARE), 1.0f / VR_HATCH_SQUARE);

			vr_hatch_corner(vertex++, ahead * away, aside * away, vr_hatch_rows[row][1],
				row < VR_HATCH_GLASS_ROWS ? _vr_hatch_glass : _vr_hatch_metal);
			if (sector < VR_HATCH_SECTORS && row != VR_HATCH_GLASS_ROWS - 1 && row != VR_HATCH_ROWS - 1)
			{
				unsigned short first = (unsigned short)(row * (VR_HATCH_SECTORS + 1) + sector);
				unsigned short above = (unsigned short)(first + VR_HATCH_SECTORS + 1);

				index[0] = first;
				index[1] = (unsigned short)(first + 1);
				index[2] = above;
				index[3] = above;
				index[4] = (unsigned short)(first + 1);
				index[5] = (unsigned short)(above + 1);
				index += 6;
			}
		}
	}
	/* (the panel: its sides and its top, back into the wall, then its face;
	drawn in this order over the shell) */
	tall = 50.0f * hypotf(vr_hatch_panel[0][0] - vr_hatch_panel[1][0], vr_hatch_panel[0][1] - vr_hatch_panel[1][1]);
	for (face = 0; face < 4; face++)
	{
		unsigned short first = (unsigned short)(vertex - vertices);
		int corner;

		for (corner = 0; corner < 4; corner++)
		{
			int deep = corner & 1, low = corner >> 1;

			if (face < 2)
			{
				side = face ? -1 : 1;
				vr_hatch_corner(vertex, vr_hatch_panel[low][0] + (deep ? VR_HATCH_PANEL_DEEP : 0.0f),
					(float)side * VR_HATCH_PANEL_ASIDE, vr_hatch_panel[low][1], _vr_hatch_side);
			}
			else if (face == 2)
			{
				vr_hatch_corner(vertex, vr_hatch_panel[0][0] + (deep ? VR_HATCH_PANEL_DEEP : 0.0f),
					low ? -VR_HATCH_PANEL_ASIDE : VR_HATCH_PANEL_ASIDE, vr_hatch_panel[0][1], _vr_hatch_side);
			}
			else
			{
				side = deep ? 1 : -1;
				vr_hatch_corner(vertex, vr_hatch_panel[low][0], (float)-side * VR_HATCH_PANEL_ASIDE,
					vr_hatch_panel[low][1], _vr_hatch_panel);
				vertex->at[0] = (float)side * VR_HATCH_PANEL_ASIDE * 100.0f;
				vertex->at[1] = low ? -tall : tall;
			}
			vertex++;
		}
		index[0] = first;
		index[1] = (unsigned short)(first + 1);
		index[2] = (unsigned short)(first + 2);
		index[3] = (unsigned short)(first + 2);
		index[4] = (unsigned short)(first + 1);
		index[5] = (unsigned short)(first + 3);
		index += 6;
	}
}

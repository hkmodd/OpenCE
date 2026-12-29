/*
VR_TRIM.C

How each weapon sits in the player's hand (display.vr, vr.weapon_trim). A
weapon lies along the hand's aim with the handle of its model in the palm; a
controller is not that handle, and no two hands close on it alike. So each
weapon may be turned a little up and to the side, and moved a little along
itself, about the hand that holds it.

vr.weapon_trim has them as text, "pistol:-3,0,1.5,0,0;sniper_rifle:...": a
weapon's name, then degrees up and to the right, and centimetres ahead, up and
to the right. They are easier set by hand (vr.trim): the free hand's grip
takes the weapon and moves it in the one that holds it, as one would shift a
real one's stock.

It is the weapon that is trimmed, not the shot: the muzzle and the barrel's
way come from the weapon as it then lies (vr_view.c), and so does its shot.
Held by its fore-end too it lies from hand to hand, whatever it is turned by.
*/

#ifndef HALO_GLES

#include "vr_trim.h"
#include "vr_math.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define VR_TRIM_RADIANS 0.0174532925f

static float vr_trim_within(float value, float most)
{
	return value > most ? most : value < -most ? -most : value;
}

static char vr_trim_letter(char letter)
{
	return letter >= 'A' && letter <= 'Z' ? (char)(letter - 'A' + 'a') : letter == ' ' ? '_' : letter;
}

/* the next item of the text from `*at` on: its weapon and its trim. 1: one,
0: one not understood, -1: no more */
static int vr_trim_item(char const **at, char name[VR_TRIM_NAME], struct vr_trim *trim)
{
	float values[5];
	char const *from = *at, *end;
	int length = 0, index;

	while (*from == ' ' || *from == ';')
		from++;
	if (!*from)
		return -1;
	end = from + strcspn(from, ";");
	*at = end;
	while (from < end && *from != ':' && length < VR_TRIM_NAME - 1)
		name[length++] = vr_trim_letter(*from++);
	name[length] = 0;
	if (!length || *from != ':')
		return 0;
	for (index = 0; index < 5; index++)
	{
		char *after;

		/* (after the colon, then each comma) */
		from++;
		values[index] = (float)strtod(from, &after);
		if (after == from || after > end || !vr_finite(&values[index], 1))
			return 0;
		from = after;
		while (from < end && *from == ' ')
			from++;
		if (index < 4 ? *from != ',' : from != end)
			return 0;
	}
	trim->pitch = vr_trim_within(values[0], VR_TRIM_DEGREES);
	trim->yaw = vr_trim_within(values[1], VR_TRIM_DEGREES);
	trim->ahead = vr_trim_within(values[2], VR_TRIM_CENTIMETRES);
	trim->up = vr_trim_within(values[3], VR_TRIM_CENTIMETRES);
	trim->right = vr_trim_within(values[4], VR_TRIM_CENTIMETRES);
	return 1;
}

static int vr_trim_named(char const *name, char const *weapon)
{
	while (*name && *name == vr_trim_letter(*weapon))
	{
		name++;
		weapon++;
	}
	return !*name && !*weapon;
}

int vr_trim_read(char const *text, char const *weapon, struct vr_trim *trim)
{
	char name[VR_TRIM_NAME];
	struct vr_trim item;
	int kind, bad = 0;

	memset(trim, 0, sizeof(*trim));
	while ((kind = vr_trim_item(&text, name, &item)) >= 0)
	{
		if (!kind)
			bad++;
		else if (vr_trim_named(name, weapon))
			*trim = item;
	}
	return bad;
}

static int vr_trim_add(char *out, int size, int length, char const *name, struct vr_trim const *trim)
{
	int more = snprintf(out + length, (size_t)(size - length), "%s%s:%.1f,%.1f,%.1f,%.1f,%.1f", length ? ";" : "", name,
		(double)trim->pitch, (double)trim->yaw, (double)trim->ahead, (double)trim->up, (double)trim->right);

	return more < 0 || more >= size - length ? -1 : length + more;
}

int vr_trim_write(char const *text, char const *weapon, struct vr_trim const *trim, char *out, int size)
{
	char name[VR_TRIM_NAME];
	struct vr_trim item;
	int kind, length = 0;

	out[0] = 0;
	while (length >= 0 && (kind = vr_trim_item(&text, name, &item)) >= 0)
	{
		if (kind && !vr_trim_named(name, weapon))
			length = vr_trim_add(out, size, length, name, &item);
	}
	/* (less than it is written with is none) */
	if (length >= 0 && (fabsf(trim->pitch) >= 0.05f || fabsf(trim->yaw) >= 0.05f || fabsf(trim->ahead) >= 0.05f ||
		fabsf(trim->up) >= 0.05f || fabsf(trim->right) >= 0.05f))
	{
		int letter;

		for (letter = 0; weapon[letter] && letter < VR_TRIM_NAME - 1; letter++)
			name[letter] = vr_trim_letter(weapon[letter]);
		name[letter] = 0;
		length = vr_trim_add(out, size, length, name, trim);
	}
	if (length >= 0)
		return 1;
	out[0] = 0;
	return 0;
}

/* from the hand's aim: to the right, then up, `pitch` more of that */
static void vr_trim_lies(struct vr_trim const *trim, int left, float pitch, float out[4])
{
	float yaw = (left ? trim->yaw : -trim->yaw) * VR_TRIM_RADIANS * 0.5f;
	float up = (trim->pitch * VR_TRIM_RADIANS + pitch) * 0.5f;
	float across[4], over[4];

	across[0] = across[2] = over[1] = over[2] = 0.0f;
	across[1] = sinf(yaw);
	across[3] = cosf(yaw);
	over[0] = sinf(up);
	over[3] = cosf(up);
	vr_quaternion_multiply(across, over, out);
}

void vr_trim_turn(struct vr_trim const *trim, int left, float orientation[4])
{
	float lies[4], turned[4];

	/* (none: the hand's own, to the bit) */
	if (trim->pitch == 0.0f && trim->yaw == 0.0f)
		return;
	vr_trim_lies(trim, left, 0.0f, lies);
	vr_quaternion_multiply(orientation, lies, turned);
	memcpy(orientation, turned, sizeof(turned));
}

void vr_trim_offset(struct vr_trim const *trim, int left, float offset[3])
{
	offset[0] = (left ? -trim->right : trim->right) * 0.01f;
	offset[1] = trim->up * 0.01f;
	offset[2] = -trim->ahead * 0.01f;
}

static void vr_trim_opposite(float const turn[4], float out[4])
{
	out[0] = -turn[0];
	out[1] = -turn[1];
	out[2] = -turn[2];
	out[3] = turn[3];
}

void vr_trim_place(struct vr_trim const *trim, int left, float pitch, float place[3])
{
	static struct vr_trim const none;
	float lies[4], hand[4], inverse[4], turned[3];

	if (trim->pitch == 0.0f && trim->yaw == 0.0f)
		return;
	vr_trim_lies(trim, left, pitch, lies);
	vr_trim_lies(&none, left, pitch, hand);
	vr_trim_opposite(hand, inverse);
	vr_rotate(lies, place, turned);
	vr_rotate(inverse, turned, place);
}

/* the weapon it is about from now on */
static void vr_trim_about(struct vr_trim_hand *hand, char const *weapon, struct vr_trim const *trim)
{
	strncpy(hand->name, weapon, VR_TRIM_NAME - 1);
	hand->name[VR_TRIM_NAME - 1] = 0;
	hand->has = *trim;
}

int vr_trim_hands(struct vr_trim_hand *hand, struct vr_trim_frame const *frame, int able, struct vr_trim *trim)
{
	static float const forward[3] = { 0.0f, 0.0f, -1.0f };
	float inverse[4], away[3], place[3], turn[4], was[4], by[4], lies[4], way[3], offset[3];
	int gripped, pulled, axis, did = 0;

	hand->idle = !frame->on || (able && frame->grip) ? 0.0f : hand->idle + frame->seconds;
	if (hand->idle > VR_TRIM_IDLE)
	{
		hand->idle = 0.0f;
		did = VR_TRIM_DONE;
	}
	if (!able || (hand->holds && strncmp(hand->name, frame->weapon, VR_TRIM_NAME - 1)))
	{
		/* (what it held stays as it is: the weapon it took, not the one in
		hand now) */
		if (hand->holds)
			did |= VR_TRIM_KEPT;
		hand->on = able;
		hand->holds = 0;
		hand->gripped = frame->grip;
		hand->pulled = frame->trigger;
		return did;
	}
	/* (what is held as it begins is not pressed for it) */
	gripped = frame->grip && hand->on && !hand->gripped;
	pulled = frame->trigger && hand->on && !hand->pulled;
	hand->on = 1;
	hand->gripped = frame->grip;
	hand->pulled = frame->trigger;
	if (pulled)
	{
		if (!frame->grip)
			return VR_TRIM_DONE;
		memset(trim, 0, sizeof(*trim));
		vr_trim_about(hand, frame->weapon, trim);
		hand->holds = 0;
		return VR_TRIM_RESET;
	}
	if (!frame->grip)
	{
		if (hand->holds)
			did |= VR_TRIM_KEPT;
		hand->holds = 0;
		return did;
	}
	vr_trim_opposite(frame->main_aim, inverse);
	for (axis = 0; axis < 3; axis++)
		away[axis] = frame->free_place[axis] - frame->main_place[axis];
	vr_rotate(inverse, away, place);
	vr_quaternion_multiply(inverse, frame->free_turn, turn);
	if (gripped)
	{
		memcpy(hand->place, place, sizeof(place));
		memcpy(hand->turn, turn, sizeof(turn));
		vr_trim_lies(trim, frame->left, frame->pitch, hand->lies);
		vr_trim_offset(trim, frame->left, offset);
		vr_rotate(hand->lies, offset, hand->weapon);
		vr_trim_about(hand, frame->weapon, trim);
		hand->holds = 1;
		return VR_TRIM_TAKEN;
	}
	if (!hand->holds)
		return did;
	/* (the weapon goes with the free hand, all of it, as the main hand has
	them both; its roll is not kept, which no shot is aimed by) */
	vr_trim_opposite(hand->turn, was);
	vr_quaternion_multiply(turn, was, by);
	vr_quaternion_multiply(by, hand->lies, lies);
	vr_rotate(lies, forward, way);
	trim->pitch = vr_trim_within((asinf(way[1] > 1.0f ? 1.0f : way[1] < -1.0f ? -1.0f : way[1]) - frame->pitch) /
		VR_TRIM_RADIANS, VR_TRIM_DEGREES);
	trim->yaw = vr_trim_within(atan2f(frame->left ? -way[0] : way[0], -way[2]) / VR_TRIM_RADIANS, VR_TRIM_DEGREES);
	for (axis = 0; axis < 3; axis++)
		away[axis] = hand->weapon[axis] - hand->place[axis];
	vr_rotate(by, away, offset);
	for (axis = 0; axis < 3; axis++)
		offset[axis] += place[axis];
	vr_trim_lies(trim, frame->left, frame->pitch, lies);
	vr_trim_opposite(lies, inverse);
	vr_rotate(inverse, offset, away);
	trim->right = vr_trim_within((frame->left ? -away[0] : away[0]) * 100.0f, VR_TRIM_CENTIMETRES);
	trim->up = vr_trim_within(away[1] * 100.0f, VR_TRIM_CENTIMETRES);
	trim->ahead = vr_trim_within(-away[2] * 100.0f, VR_TRIM_CENTIMETRES);
	hand->has = *trim;
	return did;
}

#endif

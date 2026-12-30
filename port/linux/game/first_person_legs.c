/*
FIRST_PERSON_LEGS.C

Your own legs in first person (Video Setup > Extra Effects > Legs): the
player's own body, which the game animates as everyone else sees it but does
not draw for its own player, drawn from the waist down. Look down while
standing, running, strafing or crouching and the legs move as the body's
animation moves them.

Only the drawing is changed: a copy of the body's pose, all but its hips and
legs folded into a lid over the waist, the whole set back a little behind
the eye so the camera never looks out through the hips. The body itself, its hit boxes and markers, are the game's
as ever. The legs are drawn in the world with the world's camera, so they
keep their place and size at any field of view.

In a headset (display.vr) the body is not set back from the eye, which
looks about on its own, and it keeps its chest: looking down, the player
sees the chest and the belly over the legs, as one's own, not the waist's
lid. The head, the neck and the arms (the headset draws its own arms) fold
each into the joint it hangs from, the neck and the shoulders; the base of
the neck goes under the head, behind and below the eyes, the body grown or
shrunk from the feet to put it there (the eyes never inside the chest at
any height of the head, the feet on the ground), and the body faces as the
shoulders' body that follows the head does (vr_view.c).

Seated in a headset's driver's or gunner's seat seen from it the same body
is drawn (vr_render_seat_body) exactly where the game seats it (lower as a
tank's driver shuts the hatch, vr_render_seat_low), its hips on the saddle
and its feet on their rests, however the player leans; from the waist down,
as without a headset: the eyes are over the hollow of a chest that stays
where the vehicle has it.
*/

#include "cseries.h"
#include "real_math.h"
#include "objects/objects.h"
#include "models/model_definitions.h"
#include "units/units.h"
#include "render/render.h"
#include "rasterizer/rasterizer.h"
#include <xtl.h>
#include "rasterizer/xbox/rasterizer_xbox.h"

#include "object_mesh.h"
#include "network_vr_body.h"
#include "vr_body.h"
#include "halo_vr.h"


#include <string.h>

/* port/linux/src/port_config.c */
int config_boolean(const char *name);
unsigned long config_changes(void);

enum
{
	FIRST_PERSON_LEGS_MAXIMUM_NODES = 64,
	FIRST_PERSON_LEGS_MAXIMUM_RIM = 64,
};

/* how far the body is set back behind the eye at least, world units (about
12 cm), and at most (about 1 m) */
#define FIRST_PERSON_LEGS_SET_BACK 0.04f
#define FIRST_PERSON_LEGS_SET_BACK_MAXIMUM 0.33f
/* in a headset, the least and the most the body is grown or shrunk to
put its neck under the head */
#define FIRST_PERSON_LEGS_SIZE_LEAST 0.7f
#define FIRST_PERSON_LEGS_SIZE_MOST 1.3f
/* a pose's stance is squared up to this far (radians: first_person_legs_stance) */
#define FIRST_PERSON_LEGS_SQUARE_MOST 1.0f
/* how far out of the view the waist's rim is kept (world units: 3 cm) */
#define FIRST_PERSON_LEGS_OUT_OF_VIEW 0.01f
/* the point the upper body folds into: the middle of the waist's rim, a
little above it (world units: about 3 cm), so the skin that joined hips to
chest closes the waist as a low lid, flush with the belt (the body's model is
a hollow shell: folded higher, it stood up as a cone before the eye; lower,
it sank into a funnel) */
#define FIRST_PERSON_LEGS_LID_UP 0.01f

static real_matrix4x3 first_person_legs_matrices[FIRST_PERSON_LEGS_MAXIMUM_NODES];
/* a headset's body's chest and hips among them, as posed this frame (NONE:
not yet) */
static short first_person_legs_chest_node = NONE;
static short first_person_legs_hips_node = NONE;
static boolean first_person_legs_enabled(
	void)
{
	static unsigned long changes = (unsigned long)-1;
	static boolean enabled = FALSE;

	if (changes != config_changes())
	{
		changes = config_changes();
		enabled = config_boolean("display.first_person_legs") != 0;
	}
	return enabled;
}

/* the player's own unit, seen from inside it: its legs drawn (on foot,
alive, not hidden), or seated in a headset's driver's or gunner's seat seen
from it (vr_render_seat_body) */
boolean first_person_legs_wanted(
	long object_index)
{
	struct object_datum *object = object_try_and_get(object_index);

	return first_person_legs_enabled() && object && object->object.type == _object_type_biped &&
		(object->object.parent_object_index == NONE || vr_render_seat_body(object_index)) &&
		!TEST_FLAG(object->object.damage_flags, _object_dead_bit) &&
		!TEST_FLAG(object->object.flags, _object_invisible_bit);
}

/* whether a node's name has part in it, whatever its case (the game's
characters name theirs "bip01 l thigh", "Bip01 Pelvis") */
static boolean first_person_legs_name_has(
	char const *name,
	char const *part)
{
	char lower[TAG_STRING_LENGTH + 1];
	short index;

	for (index = 0; index < TAG_STRING_LENGTH && name[index]; index++)
		lower[index] = (char)(name[index] >= 'A' && name[index] <= 'Z' ? name[index] - 'A' + 'a' : name[index]);
	lower[index] = 0;
	return strstr(lower, part) != NULL;
}

/* a node of the legs: the hips, thighs, calves, feet and toes */
static boolean first_person_legs_node(
	char const *name)
{
	static char const *const parts[] = { "pelvis", "thigh", "calf", "foot", "toe", "leg" };
	short index;

	for (index = 0; index < (short)NUMBEROF(parts); index++)
	{
		if (first_person_legs_name_has(name, parts[index]))
			return TRUE;
	}
	return FALSE;
}

/* a node a headset's body keeps: the legs', the spine's and the
collarbones' (the chest and the shoulders) */
static boolean first_person_legs_headset_node(
	char const *name)
{
	return first_person_legs_node(name) || first_person_legs_name_has(name, "spine") ||
		first_person_legs_name_has(name, "clavicle");
}

/* the middle of the waist's rim in the model's space: the hips' vertices
on triangles that run up into the body above them (FALSE: none), kept for
the mesh it was found in (a new map forgets it: first_person_legs_reset) */
static real_point3d first_person_legs_rim[FIRST_PERSON_LEGS_MAXIMUM_RIM];
static short first_person_legs_rim_count = 0;
static long first_person_legs_waist_key = NONE;
static long first_person_legs_waist_model = NONE;
static boolean first_person_legs_waist_found = FALSE;
static real_point3d first_person_legs_waist_middle;

/* a new map: the waist found, and the mesh it was found in, forgotten (the
new map's models have indices of their own) */
void first_person_legs_reset(
	void)
{
	first_person_legs_waist_key = NONE;
	first_person_legs_waist_model = NONE;
	first_person_legs_rim_count = 0;
	object_mesh_reset();
	vr_body_reset();
}

static boolean first_person_legs_waist(
	struct object_mesh const *mesh,
	struct model const *model,
	short pelvis,
	real_point3d *middle)
{
	real_point3d sum = { 0.f, 0.f, 0.f };
	long found = 0;
	long index;

	if (mesh->key == first_person_legs_waist_key && mesh->model_index == first_person_legs_waist_model)
	{
		*middle = first_person_legs_waist_middle;
		return first_person_legs_waist_found;
	}
	first_person_legs_rim_count = 0;
	for (index = 0; index < mesh->triangle_count; index++)
	{
		boolean hips = FALSE;
		boolean above = FALSE;
		short corner;

		for (corner = 0; corner < 3; corner++)
		{
			struct object_mesh_vertex const *vertex = &mesh->vertices[mesh->triangles[index][corner]];
			short n;

			if (vertex->nodes[0] == pelvis && (vertex->nodes[1] == pelvis || vertex->weight >= 32767))
				hips = TRUE;
			for (n = 0; n < 2; n++)
			{
				if (vertex->nodes[n] < model->nodes.count && (n == 0 || vertex->weight < 32767) &&
					!first_person_legs_node(TAG_BLOCK_GET_ELEMENT(&model->nodes, vertex->nodes[n], struct model_node)->name))
				{
					above = TRUE;
				}
			}
		}
		if (!hips || !above)
			continue;
		for (corner = 0; corner < 3; corner++)
		{
			struct object_mesh_vertex const *vertex = &mesh->vertices[mesh->triangles[index][corner]];

			if (vertex->nodes[0] == pelvis && (vertex->nodes[1] == pelvis || vertex->weight >= 32767))
			{
				sum.x += vertex->position.x;
				sum.y += vertex->position.y;
				sum.z += vertex->position.z;
				found++;
				if (first_person_legs_rim_count < FIRST_PERSON_LEGS_MAXIMUM_RIM)
					first_person_legs_rim[first_person_legs_rim_count++] = vertex->position;
			}
		}
	}
	first_person_legs_waist_key = mesh->key;
	first_person_legs_waist_model = mesh->model_index;
	first_person_legs_waist_found = found > 0;
	if (found > 0)
	{
		first_person_legs_waist_middle.x = sum.x / found;
		first_person_legs_waist_middle.y = sum.y / found;
		first_person_legs_waist_middle.z = sum.z / found + FIRST_PERSON_LEGS_LID_UP;
	}
	*middle = first_person_legs_waist_middle;
	return first_person_legs_waist_found;
}

/* how far (radians, to the left) a pose's hips and shoulders are from square
to the way it faces: a stand's stance has a rifle's, its left foot and
shoulder ahead, 30 degrees to the right, which looking down is a body not
facing ahead. None if their nodes are not found, or further than
FIRST_PERSON_LEGS_SQUARE_MOST: a turn's or a stumble's, not a stance */
static real first_person_legs_stance(
	struct model const *model,
	real_matrix4x3 const *nodes,
	long count,
	real_vector3d const *facing)
{
	real across_x = 0.0f, across_y = 0.0f, turn;
	long index;
	short found = 0;

	for (index = 0; index < count; index++)
	{
		char const *name = TAG_BLOCK_GET_ELEMENT(&model->nodes, index, struct model_node)->name;
		real sign = first_person_legs_name_has(name, " l ") ? 1.0f : first_person_legs_name_has(name, " r ") ? -1.0f : 0.0f;

		if (sign != 0.0f && (first_person_legs_name_has(name, "thigh") || first_person_legs_name_has(name, "clavicle")))
		{
			across_x += nodes[index].position.x * sign;
			across_y += nodes[index].position.y * sign;
			found++;
		}
	}
	if (found != 4 || across_x * across_x + across_y * across_y < 1e-6f)
		return 0.0f;
	/* (square, from the right side to the left is the facing turned a quarter
	to the left) */
	turn = (real)atan2(facing->i, -facing->j) - (real)atan2(across_y, across_x);
	turn = (real)atan2(sin(turn), cos(turn));
	return fabs(turn) <= FIRST_PERSON_LEGS_SQUARE_MOST ? turn : 0.0f;
}

/* in a headset: the pose turned about `anchor` (the base of the neck),
level, from the way the body faces (`facing`, less the stance's own turn
`stance`) to `body`, moved level so
that the anchor is over `under`, and grown or shrunk from the feet
(`ground`, their height) so that the anchor is at its height: the eyes
never inside the chest, the feet on the ground, at any height of the
head (FIRST_PERSON_LEGS_SIZE_LEAST to _MOST of the body's own) */
static void first_person_legs_face(
	long count,
	real_point3d const *anchor,
	real ground,
	real_vector3d const *facing,
	real stance,
	float const under[3],
	float const body[3])
{
	real turn = (real)atan2(body[1], body[0]) - (real)atan2(facing->j, facing->i) + stance;
	real c = (real)cos(turn), s = (real)sin(turn);
	real size = anchor->z - ground > 0.01f ? (under[2] - ground) / (anchor->z - ground) : 1.0f;
	long index;

	size = PIN(size, FIRST_PERSON_LEGS_SIZE_LEAST, FIRST_PERSON_LEGS_SIZE_MOST);
	for (index = 0; index < count; index++)
	{
		real_matrix4x3 *matrix = &first_person_legs_matrices[index];
		real x = (matrix->position.x - anchor->x) * size, y = (matrix->position.y - anchor->y) * size;
		short axis;

		matrix->position.x = under[0] + x * c - y * s;
		matrix->position.y = under[1] + x * s + y * c;
		matrix->position.z = ground + (matrix->position.z - ground) * size;
		matrix->scale *= size;
		for (axis = 0; axis < 3; axis++)
		{
			real i = matrix->n[axis][0], j = matrix->n[axis][1];

			matrix->n[axis][0] = i * c - j * s;
			matrix->n[axis][1] = i * s + j * c;
		}
	}
}

/* the pose to draw the legs with: the body's own (as it is drawn now), all
but the legs folded into the hips, the whole set back behind the eye (in a
headset, the chest kept, the head, neck and arms folded into their joints,
the neck under the head, facing as its body does); NULL: none (a body
without named legs) */
real_matrix4x3 const *first_person_legs_node_matrices(
	long object_index,
	real_matrix4x3 const *nodes)
{
	struct object_datum *object = object_try_and_get(object_index);
	struct object_definition *definition;
	struct model const *model;
	long count;
	short pelvis = NONE, neck = NONE, foot = NONE;
	short thighs = 0;
	short index;
	boolean folded[FIRST_PERSON_LEGS_MAXIMUM_NODES];
	real_point3d fold;
	real_vector3d back;
	real_matrix4x3 skin;
	real_matrix4x3 const *own = NULL;
	real set_back;
	float under[3], body[3];
	boolean headset, seated;

	if (!object || !nodes)
		return NULL;
	definition = object_definition_get(object->definition_index);
	if (!definition || definition->object.model.index == NONE)
		return NULL;
	model = model_definition_get(definition->object.model.index);
	count = object->object.node_matrices.size / (long)sizeof(real_matrix4x3);
	if (!model || count <= 0 || count > FIRST_PERSON_LEGS_MAXIMUM_NODES || model->nodes.count < count)
		return NULL;

	for (index = 0; index < count; index++)
	{
		struct model_node const *node = TAG_BLOCK_GET_ELEMENT(&model->nodes, index, struct model_node);

		if (pelvis == NONE && first_person_legs_name_has(node->name, "pelvis"))
			pelvis = index;
		if (first_person_legs_name_has(node->name, "thigh"))
			thighs++;
	}
	if (pelvis == NONE || thighs == 0)
		return NULL;
	/* (in a headset, on foot: the body as its player stands, its neck under
	the head: network_vr_body.c) */
	headset = vr_render_legs(under, body) != 0;
	seated = object->object.parent_object_index != NONE;
	if (headset && !seated)
	{
		real_point3d base;

		set_real_point3d(&base, under[0], under[1], under[2]);
		own = network_vr_body_own_legs(object_index, &base);
		if (own)
			nodes = own;
	}
	/* (the waist's middle as the hips are posed now) */
	{
		struct object_mesh const *mesh = object_mesh_get(object_index);
		real_point3d middle;

		if (!mesh || pelvis >= mesh->node_count || !first_person_legs_waist(mesh, model, pelvis, &middle))
			return NULL;
		matrix4x3_multiply(&nodes[pelvis], &mesh->inverse[pelvis], &skin);
		matrix4x3_transform_point(&skin, &middle, &fold);
	}

	/* (set back away from the way the eye looks, level; in a headset not:
	the neck goes under the head) */
	back.i = -global_window_parameters.camera.forward.i;
	back.j = -global_window_parameters.camera.forward.j;
	back.k = 0.f;
	if (headset || normalize3d(&back) <= 0.f)
		back = *global_zero_vector3d;

	/* (as far back as keeps the waist's rim out of the bottom of the view,
	as Halo 2 keeps its first person body's open top out of it: looking
	ahead, the least; looking down, the legs stand behind the eye, the
	thighs, knees and feet seen as they swing forward) */
	set_back = FIRST_PERSON_LEGS_SET_BACK;
	{
		real_plane3d const *bottom = &global_window_parameters.frustum.world_planes[2];
		real toward = dot_product3d(&bottom->n, &back);
		short corner;

		if (toward > 0.05f && !headset)
		{
			for (corner = 0; corner < first_person_legs_rim_count; corner++)
			{
				real_point3d p;
				real distance;

				matrix4x3_transform_point(&skin, &first_person_legs_rim[corner], &p);
				distance = plane3d_distance_to_point(bottom, &p) + toward * FIRST_PERSON_LEGS_SET_BACK;
				if (distance < FIRST_PERSON_LEGS_OUT_OF_VIEW)
				{
					real needed = FIRST_PERSON_LEGS_SET_BACK + (FIRST_PERSON_LEGS_OUT_OF_VIEW - distance) / toward;

					if (needed > set_back)
						set_back = needed;
				}
			}
		}
		if (set_back > FIRST_PERSON_LEGS_SET_BACK_MAXIMUM)
			set_back = FIRST_PERSON_LEGS_SET_BACK_MAXIMUM;
	}

	/* (the root kept: it is the body's frame, not a part of it) */
	for (index = 0; index < count; index++)
	{
		struct model_node const *node = TAG_BLOCK_GET_ELEMENT(&model->nodes, index, struct model_node);

		folded[index] = node->parent_node_index != NONE &&
			!(headset && !seated ? first_person_legs_headset_node(node->name) : first_person_legs_node(node->name));
		if (neck == NONE && first_person_legs_name_has(node->name, "neck"))
			neck = index;
		if (first_person_legs_name_has(node->name, "foot") &&
			(foot == NONE || nodes[index].position.z < nodes[foot].position.z))
		{
			foot = index;
		}
	}
	for (index = 0; index < count; index++)
	{
		real_matrix4x3 *matrix = &first_person_legs_matrices[index];

		*matrix = nodes[index];
		/* (in a headset, into the joint the folded part hangs from: its
		topmost folded node's) */
		if (folded[index] && headset && !seated)
		{
			short joint = index, parent;

			while ((parent = TAG_BLOCK_GET_ELEMENT(&model->nodes, joint, struct model_node)->parent_node_index) >= 0 &&
				parent < count && folded[parent])
			{
				joint = parent;
			}
			matrix->position = nodes[joint].position;
			matrix->scale = 0.001f;
		}
		else if (folded[index])
		{
			matrix->position = fold;
			matrix->scale = 0.001f;
		}
		matrix->position.x += back.i * set_back;
		matrix->position.y += back.j * set_back;
		matrix->position.z += back.k * set_back - (seated ? vr_render_seat_low() : 0.0f);
	}
	/* (grown or shrunk from the lower foot; none without one. Not a seated
	body: its vehicle has it, and its forward is its seat's, not the
	world's; nor one posed as its player stands) */
	if (headset && !seated && !own)
	{
		short anchor = neck != NONE ? neck : pelvis;

		first_person_legs_face(count, &nodes[anchor].position,
			nodes[foot != NONE ? foot : anchor].position.z, &object->object.forward,
			first_person_legs_stance(model, nodes, count, &object->object.forward), under, body);
	}
	for (index = 0; index < count; index++)
	{
		if (!folded[index] && first_person_legs_name_has(TAG_BLOCK_GET_ELEMENT(&model->nodes, index,
			struct model_node)->name, "spine1"))
		{
			first_person_legs_chest_node = index;
			first_person_legs_hips_node = pelvis;
		}
	}
	return first_person_legs_matrices;
}

/* the chest and the hips of a headset's player's own body as it is drawn this
frame, for what hangs on them (vr_grenades.c, vr_helmet_view.c), which is drawn
before it; FALSE: it is not */
static boolean first_person_legs_posed(
	long object_index)
{
	if (first_person_legs_chest_node == NONE && first_person_legs_wanted(object_index))
		first_person_legs_node_matrices(object_index, object_get_node_matrices(object_index));
	return first_person_legs_chest_node != NONE;
}

void first_person_legs_new_frame(
	void)
{
	first_person_legs_chest_node = NONE;
}

boolean first_person_legs_chest(
	long object_index,
	real_matrix4x3 *chest)
{
	if (!first_person_legs_posed(object_index))
		return FALSE;
	*chest = first_person_legs_matrices[first_person_legs_chest_node];
	return TRUE;
}

boolean first_person_legs_hips(
	long object_index,
	real_matrix4x3 *hips)
{
	if (!first_person_legs_posed(object_index))
		return FALSE;
	*hips = first_person_legs_matrices[first_person_legs_hips_node];
	return TRUE;
}

#ifndef NETWORK_VR_BODY_H
#define NETWORK_VR_BODY_H
#include "cseries.h"
#include "math/real_math.h"
/* the headsets' players' bodies, drawn as their players stand
(network_vr_body.c): this machine's own, and a VR server's game's others'
(from network_vr.c's poses) */

struct network_vr_pose;

/* any player's body is to be posed */
boolean network_vr_bodies(void);
/* a headset's player's hands, on foot, are bare: the weapon the unit has in
them is put away at a shoulder */
boolean network_vr_body_bare(long unit_index);
/* (widgets.c) an object is the weapon such hands do not hold */
boolean network_vr_body_hides(long object_index);
/* a headset's player's unit, on foot: the way its body faces, level, and how
large it is drawn (of the model); FALSE for any other's */
boolean network_vr_body_way(long unit_index, real_vector3d *forward, real *size);
/* its forearm as drawn this frame: at the wrist, its forward to the hand, its
up to the thumb's side, its scale the body's size; FALSE for none posed */
/* the body's own hand is too small to see this frame, in every view of it: its
fingers are drawn in its place (network_vr_hands.c) */
boolean network_vr_body_hand_hidden(long unit_index, short side);
boolean network_vr_body_forearm(long unit_index, short side, real_matrix4x3 *forearm);
/* (vr_view.c, each frame before its windows are drawn) this machine's
player's body: its unit on foot, their pose now (its places from the unit's),
the way their body faces, how high their eyes stand (world units) and the
seconds since the last frame; unit_index NONE: as the game poses it */
void network_vr_body_own_set(long unit_index, struct network_vr_pose const *pose, real_vector3d const *forward,
	real eyes_height, real seconds);
/* (first_person_legs.c, once the body was drawn from) the same body with the
base of its neck there: what its player sees of it looking down; NULL if it is
not posed */
real_matrix4x3 const *network_vr_body_own_legs(long unit_index, real_point3d const *neck);
/* (render_interpolation.c, while a frame is drawn) the node matrices to
draw an object by: a headset's player's body as its player stands, and what
that body holds in the hand that holds it; else nodes (as drawn: blended
between the ticks, or NULL for the object's own). frame: the frame drawn,
which the poses are found once in */
real_matrix4x3 *network_vr_body_node_matrices(long object_index, real_matrix4x3 *nodes, long frame);
#endif

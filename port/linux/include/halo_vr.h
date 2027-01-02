/*
HALO_VR.H

The headset (display.vr): what the game's sources, the port's game units and
the platform layer say to one another. The platform layer
(port/linux/src/vr_openxr.c) runs the OpenXR session and its frames; the
game side (port/linux/game/vr_view.c) turns the player's window into the
eyes' and the HUD's. With display.vr off, none of it runs: each hook tests
one global first. The OpenGL ES builds (Android, the web) compile none of
it; the macros at the end stand in for the hooks there.
*/

#ifndef HALO_VR_H
#define HALO_VR_H

/* (in every build: the host of a VR server is told of its guests' hands) */
enum
{
	VR_HAND_LEFT,
	VR_HAND_RIGHT,
	VR_HAND_COUNT
};

#ifndef HALO_GLES

#include "vr_math.h"

struct render_window;
struct render_camera;
union real_rectangle2d;
union real_point3d;
union real_vector3d;
struct icon_hud_element_definition;
struct real_matrix4x3;
struct animation_graph;

/* a pass of the headset's frame (vr_view.c) */
enum
{
	_vr_render_pass_none,
	_vr_render_pass_left_eye,
	_vr_render_pass_right_eye,
	_vr_render_pass_hud,
	/* the scope's view, while the aiming hand's weapon is zoomed */
	_vr_render_pass_scope,
};

/* the pass being drawn, _vr_render_pass_none outside the headset's windows */
extern int vr_render_pass;

#define VR_RENDER_EYE() (vr_render_pass == _vr_render_pass_left_eye || vr_render_pass == _vr_render_pass_right_eye)
#define VR_RENDER_HUD() (vr_render_pass == _vr_render_pass_hud)
#define VR_RENDER_SCOPE() (vr_render_pass == _vr_render_pass_scope)
/* a pass of the world without the HUD: an eye's or the scope's */
#define VR_RENDER_WORLD() (VR_RENDER_EYE() || VR_RENDER_SCOPE())
/* a pass after the frame's first, which must not move what changes once a
frame on again (the sky's animation, weather, glows) */
#define VR_RENDER_REPEAT() (vr_render_pass != _vr_render_pass_none && vr_render_pass != _vr_render_pass_left_eye)

/* a hand's buttons (vr_hand.buttons), the same on every controller: the
lower and upper face buttons (Touch's A and B, or X and Y; Index's A and
B), the stick's (or a trackpad's) click, the menu button, and the trigger
and grip pressed past their thresholds */
enum
{
	VR_BUTTON_LOWER = 1 << 0,
	VR_BUTTON_UPPER = 1 << 1,
	VR_BUTTON_STICK = 1 << 2,
	VR_BUTTON_MENU = 1 << 3,
	VR_BUTTON_TRIGGER = 1 << 4,
	VR_BUTTON_GRIP = 1 << 5,
};

/* a controller in the frame (vr_frame.hand) */
enum
{
	VR_THUMB_STICK,
	VR_THUMB_LOWER,
	VR_THUMB_UPPER,
	VR_THUMB_REST,
	VR_THUMB_PLACES
};

struct vr_hand
{
	/* the poses are tracked (else they are the last tracked) */
	int tracked;
	/* ... but not seen now: the runtime carries on where it was last seen (a
	hand beside or behind the body), and it jumps as it is seen again */
	int guessed;
	/* ... nor does the runtime carry on: it is where it was beside the head
	(vr_keep.c), which is no motion of the hand's */
	int kept;
	/* where the hand holds it, and its pointing ray (OpenXR's grip and aim
	poses: -z along the ray) */
	struct vr_pose grip, aim;
	float trigger, squeeze;
	/* how far the index finger and the thumb are closed, from straight (0:
	lifted off what they touch) to a fist's (1), as the controller feels them
	(half way at rest, where it does not: vr_fingers.c) */
	float index, thumb;
	/* the index finger off the trigger (1), near it or on it (0), and where
	the thumb lies: the shares of its places, all 0 when it is on none */
	float index_off, thumb_over[VR_THUMB_PLACES];
	/* the stick (or trackpad): +x right, +y forward, -1 to 1 */
	float stick[2];
	unsigned long buttons;
};

/* the headset's poses for the frame being drawn (vr_frame_get), in
OpenXR's LOCAL space (vr_math.h) */
struct vr_frame
{
	/* the eyes are tracked and the runtime wants them drawn */
	int stereo;
	/* the headset is worn and the game has its input */
	int focused;
	/* seconds between the headset's frames */
	float display_period;
	/* counts the frames whose eyes are drawn (one a pass of the main loop) */
	unsigned long index;
	struct vr_pose head;
	struct vr_pose eye[2];
	struct vr_fov fov[2];
	/* counts the recentres, the runtime's and vr_recentre's (LOCAL moved) */
	unsigned long recentres;
	/* how high LOCAL's origin is over the floor, in metres (the runtime's
	STAGE space), once `floor_known` */
	int floor_known;
	float floor_height;
	/* the controllers, for the frame's display time; `controllers` is set
	once the runtime has given any of their input */
	int controllers;
	/* ... whose buttons' names are each one hand's (Touch: A and B the
	right's, X and Y the left's), not both's */
	int lettered;
	struct vr_hand hand[VR_HAND_COUNT];
};

/* ---------- the platform layer (vr_openxr.c) */

/* display.vr: loads the OpenXR runtime and starts its session on the
current OpenGL context; without it, or if that fails, the game is drawn as
always */
void vr_initialize(void);
/* why the headset asked for could not be used, for the player to read; NULL
when it is, or was not asked for. vr_initialize then tries again only after
vr_try_again */
const char *vr_failure(void);
void vr_try_again(void);
void vr_dispose(void);
/* the session is running: the game's frames are the headset's */
int vr_active(void);
/* the player faces ahead anew, from where the head is and faces at the next
frame (the recentre's button) */
void vr_recentre(void);
/* the headset's frame, at the top of each pass of the main loop: waits for
the runtime's frame (which paces the game), begins it and takes the poses
for its display time; whether the eyes are to be drawn */
int vr_frame_begin(void);
/* a level's loading is about to present a picture, so much of it done (0 to 1:
the band's own place, interface/progress_bar.c): its headset frame, which the
main loop is not there to begin */
void vr_loading_at(float done);
/* the frame's poses (stereo 0 outside one) */
struct vr_frame const *vr_frame_get(void);
/* the time from this frame's display to the last's, in seconds; 0 when
the headset is not pacing the frames */
int vr_frame_seconds(double *seconds);
/* the end of the main loop's pass: a frame begun and never presented ends
with nothing shown */
void vr_frame_finish(void);
/* the eyes' resolution while the session is running (the screen's targets
are drawn at it: d3d8_gl.c's screen_mode_choose) */
int vr_screen_size(long *width, long *height);
/* the back buffer's picture (a texture of width by height, its rows from
the top) is an eye's: into that eye's image. `depth` is its depth's texture
(0: none), and one over a pixel's distance along the eye's axis, in metres,
is depth * near_scale[0] + near_scale[1] */
void vr_resolve_eye(int eye, unsigned int texture, int width, int height, unsigned int depth,
	const float near_scale[2]);
/* whether the eyes' depth is wanted this frame (vr_still_edges, and the
window's picture of both eyes: vr.window_view) */
int vr_wants_depth(void);
/* ... for that window: the eye's picture and its depth, before vr_mark_near.
One over the distance of the hands and the weapon is `weapon` times what
near_scale makes of their depth; `nearest` is the nearest depth there is */
void vr_keep_eye(int eye, unsigned int texture, int width, int height, unsigned int depth, const float near_scale[2],
	float weapon, float nearest);
/* the hands and the weapon made the nearest there is, in the depth and stencil
bound, `width` by `height`: the game draws them in a projection of their own
(rasterizer_set_frustum_z), whose depths mean other distances than the
world's, and marks them in the stencil's first bit, which keeps the world off
them. The GL state is then the caller's to forget */
void vr_mark_near(int width, int height, float nearest);
int vr_hidden_draw(int eye, int x, int y, int width, int height, float nearest);
/* D3DDevice_Present: the back buffer's picture is the HUD over the eyes
drawn this frame, or (no eyes drawn) the menus' and loading screens' flat
screen: into the panel's image, and the frame ends. Then the window: 1 if
the eyes' picture was drawn into it, 0 to draw the back buffer as
always */
int vr_present(unsigned int texture, int width, int height);
/* the scope's window has ended: the picture in the back buffer's rectangle
(x0, y0 to x1, y1 in its pixels, rows from the top) into the scope's image */
void vr_resolve_scope(unsigned int texture, int width, int height, int x0, int y0, int x1, int y1);
/* ... and the picture in another rectangle over it, drawn over a clear ground
(the game's zoomed view: its crosshair, ticks and numbers) */
void vr_resolve_scope_view(unsigned int texture, int width, int height, int x0, int y0, int x1, int y1);
/* the HUD's fixed pieces go on the visor this frame (vr.hud "helmet"), and
their picture in the back buffer (the whole of it) onto it; 0 for not */
int vr_wants_visor(void);
int vr_resolve_visor(unsigned int texture);
/* where the scope's image is held this frame (LOCAL space, facing +z) and
its width in metres */
void vr_scope_place(const struct vr_pose *pose, float width);
/* ... and the light of its ring, 0 to 1: shown there without a picture too */
void vr_scope_light(float glow);
/* ... or it goes on the weapon's own screen (vr_scope_gl.c), and the texture
of the picture there (rows from the bottom) */
void vr_scope_on_screen(int on);
unsigned int vr_scope_picture_drawn(void);
/* the reticles: the weapon in hand's (0), the other hand's weapon's (1:
dual_wield.c), and the ring at a weapon a hand would pull (VR_RETICLE_PULL:
vr_view.c) */
#define VR_RETICLE_COUNT 3
#define VR_RETICLE_PULL 2
/* a weapon's crosshair, drawn alone at the HUD's middle: the back buffer's
square (x0, y0 to x1, y1 in its pixels, rows from the top) is that
reticle's picture this frame, in place of the ring */
void vr_resolve_reticle(int reticle, unsigned int texture, int width, int height, int x0, int y0, int x1, int y1);
/* an aiming reticle this frame: where its weapon's shot lands (LOCAL
space), red over a target the game would aim it at */
void vr_reticle_place(int reticle, const float position[3], int target);
/* the eyes black for this long (a cinematic's cut, vr_view.c) */
void vr_blink(float seconds);
/* the comfort vignette this frame: 0 none, 1 the eyes' field closed to
its middle (vr.vignette, vr_view.c) */
void vr_vignette(float amount);
/* the edges of the eyes' field held still this frame (vr.still_edges,
vr_still.c): how much (0 none, 1 all), the view's own turn (-1 a full one to
the right, 1 to the left), the way it faces (radians to the left), whether it
was cut, not moved, and whether the edges change quickly (vr.still_change) */
void vr_still_edges(float amount, float turn, float heading, int cut, int quick);

/* ---------- the game side (vr_view.c) */

/* main_game_render: the player's window and the console's become the eyes',
the HUD's and the console's; the new count */
short vr_render_windows(struct render_window *windows, short window_count);
/* render_frame: around each window */
void vr_render_window_begin(short window_index);
void vr_render_window_end(short window_index);
/* render_frame: the window drawn at this place (0: the first); the dynamic
vertices: the place this window is drawn at. The scope's is drawn before the
eyes, which show its picture on the weapon, and keeps its index */
short vr_render_window_at(short place);
short vr_render_window_place(short window_index);
/* render_player_frame: an eye's own, off-centre field (or the HUD panel's) */
void vr_render_frustum_bounds(union real_rectangle2d *bounds);
/* render_window: the first-person weapon posed once a frame, from a camera
behind the aiming hand (or the head between the eyes) */
void vr_render_weapon_camera(struct render_camera *camera);
/* render_window: the weapon posed, where its model's barrel is; held in
the left hand, the arms mirrored (the weapon never is) */
void vr_render_weapon_posed(void);
/* the first-person weapon's drawing begins (TRUE) or ends: the arms'
backs drawn too (viewmodel_projection_begin, view_fov.c) */
void vr_render_weapon_drawing(int drawing);
/* first_person_weapons.c: the weapon's node matrices with nothing of it but
the magazine the free hand holds (vr_magazine.c), or NULL: the weapon in
hand's model is drawn with them too */
struct real_matrix4x3 const *vr_render_magazine(void);
/* first_person_weapons.c: the first-person arms' drawing begins (TRUE) or
ends, those of a first-person weapon (its index: the weapon in hand's or
the other hand's, first_person_weapons.h): mirrored in the left hand, their
triangles' winding turned over */
void vr_render_hands_drawing(int drawing, short weapon);
/* first_person_weapons.c: the camera the weapon the unit's headset's
other hand holds (dual_wield.c) is posed from this frame, behind that hand
as the weapon in hand's is behind its own (vr_render_weapon_camera); 0 for
none (not the headset's unit, that hand not tracked, the weapon in hand
not held in the hand) */
int vr_render_other_hand_camera(long unit_index, struct render_camera *camera);
/* render_window: the HUD's pass starts on a clear ground */
void vr_render_hud_begin(void);
/* a new map: the heading is taken again from the game's facing
(render_interpolation_reset) */
void vr_view_reset(void);
/* player_control_update: the head aims (the local player's facing), and
its turns count as looking */
void vr_player_control_facing(short local_player_index);
/* player_control.c: the push that goes with that facing: the stick was turned
by the last frame's, and a weapon that swings would sway the walk */
void vr_player_control_throttle(short local_player_index, float *forward, float *left);
/* no aim assist under the head or the hand */
int vr_render_aiming(void);
/* a hand or the stick in a seat aims: the HUD draws no crosshair, a
reticle is held where the shot lands (passenger_camera.c) */
int vr_render_reticle(void);
/* in a seat with vr.vehicle_aim "stick": the main hand's stick is the
pad's right stick, the head looks around freely (vr_input.c) */
int vr_render_seat_stick(void);
/* in a gunner's seat with vr.vehicle_aim "hand": the grips hold the gun's
handles and press nothing (vr_input.c) */
int vr_render_handles(void);
/* the hands that hold them, a bit for each: their triggers fire */
int vr_render_turret_held(void);
/* the hands that hold the wheel the player drives with, a bit for each
(vr_wheel.c): their triggers are its pedals (vr_input.c) */
int vr_render_wheel_held(void);

/* the hands that hold a Ghost's sticks, a bit for each, and what they push
them to: right and ahead, -1 to 1 */
int vr_render_sticks_held(float push[2]);
/* the hands whose triggers are a scope's lamp (vr_scope.c), a bit for each */
int vr_render_scope_hands(void);
/* render_objects.c: an object's model is about to be drawn with these nodes,
and has been; in an eye's pass, the Ghost the player drives is not drawn
where its hood is a screen (vr.vehicle_screen). render.c, the world drawn:
what that screen shows, and the scope's */
void vr_render_vehicle_begin(long object_index, struct real_matrix4x3 const *nodes);
void vr_render_vehicle_end(void);
void vr_render_screens(void);
/* director_choose_game_perspective: the local player's seat is seen from
it, not from the chase camera (vr.vehicle_view "first_person"); for the
local view only, the shots' deterministic camera unchanged */
int vr_render_seat_view(short local_player_index);
/* following_camera_update: the headset's player's camera behind a vehicle
is level, the eyes pitching with the head (vr_view.c) */
int vr_render_chase_level(short local_player_index);
/* main.c, player_effects.c: the headset shows the world, its eyes the
player's own: no effect shakes them, and no hit turns them */
int vr_render_steady(void);
/* a driver steered by the off stick (vr.vehicle_steering "drive"): its
sideways push turns the facing, not the pad's left stick (vr_input.c) */
int vr_render_drive(void);
/* first_person_weapons.c: a driver's or a gunner's own weapon is not
shown in the seat seen from it (the hands are on the controls), nor any in
a cinematic the head looks around */
int vr_render_weapon_hidden(void);
/* first_person_legs.c: in an eye's pass, the headset's unit seated in a
driver's or a gunner's seat seen from it, not a seat the game hides its
occupant in: its body is drawn as the game seats it, the hands on the
vehicle's controls, the head and the neck folded */
int vr_render_seat_body(long unit_index);
/* first_person_legs.c: that body as far under where the game seats it as the
eyes are (world units): a tank's driver shut in (vr_hatch.c) */
float vr_render_seat_low(void);
/* first_person_weapons.c: round the arms' draws (vr_view.c) */
void vr_render_arms_begin(void);
/* the draws that follow make shadows, or no longer: a tank whose hull is not
drawn to its driver casts the whole of it */
void vr_render_shadows(int casting);
void vr_render_arms_end(void);
/* object_lights.c: in an eye's pass, the light at `marker` of the Ghost the
player drives seen from its seat is the one inside its hood, lit for who
sees it from outside: a violet flare 60 degrees wide from the seat */
int vr_render_own_cockpit_light(long object_index, char const *marker);
/* rasterizer_xbox_models.c: that Ghost's real display, lit: the hood's
lining has the mask of its lamps and its edge, and black to light it with.
`color` (red, green, blue) made at least the display's */
void vr_render_cockpit_material(void const *shader, float color[3]);
/* vr_input.c: the player's seat has a view of the game's own behind it,
which the move stick's click switches to and from (vr.vehicle_view
written: vr_view.c) */
int vr_render_seat_switch(void);
/* vr_input.c: the player drives a tank whose hatch shuts over them
(vr_hatch.c), which the weapons' switch moves */
int vr_render_hatch(void);
/* room scale (vr.roomscale), on foot: how far the head has stepped from
where the body stands (LOCAL x and z), for the body to walk after it
(vr_input.c); 0 elsewhere */
int vr_render_room(float offset[2]);
/* first_person_weapons.c: the unit's weapon is in the aiming hand: it
neither bobs, sways nor is posed */
int vr_render_hand_holds(long unit_index);
/* vr_input.c: the weapon's barrel from the hand's pointing (vr.aim_pitch,
radians up); and the weapon in the hand that both may hold (0: none), and
where the other hand holds it from the main one, along the main hand's
pointing however its trim has it lie (x right, y up, -z ahead, metres) */
float vr_render_aim_pitch(void);
/* vr_input.c: the free hand sets how the weapon sits in the other (vr.trim):
its grip and trigger are for that alone */
int vr_render_trimming(void);
int vr_render_off_place(float place[3]);
/* vr_view.c: where the handle of the weapon in hand is (LOCAL space); 0: no
weapon in a hand */
int vr_render_weapon_handle(float place[3]);
/* first_person_weapons.c, vr_input.c: the weapon is put away at a shoulder,
the hands bare (it is not drawn, fires nor zooms) */
int vr_render_bare_hands(void);
/* vr_input.c: the weapon in the main hand (0) or the other's (1), as
vr_input.h's VR_ROLE_, takes a magazine now (it has one to spare, its own is
not full, it is not reloading): VR_RELOAD_EMPTY with nothing left in it */
int vr_render_can_reload(int role);
/* vr_input.c: the reload by the weapon's own steps (vr.reload_steps), as
vr_input.h's VR_RELOAD_ bits; and how often the hands have begun one, each
the game's button */
int vr_render_reload(unsigned long *presses);
/* first_person_weapons.c: a hand does the weapon's reload step by step, each
step heard as it is done (vr_reload_sound.c), not the animation's sound */
int vr_render_reload_heard(long weapon_index);
/* ... and the needler's needles grow back this many ticks sooner: a whip has
done what the animation does before that */
int vr_render_reload_ahead(long weapon_index);
/* sound_manager.c: the bytes of the permutation that a sound just starting
plays, if it is such a step's */
struct sound_permutation;
int vr_reload_sound_piece(long sound_index); /* ... and whether it is one, not begun yet */
void vr_reload_sound_take(long sound_index, long definition_index, struct sound_permutation const *permutation, long *from,
	long *to);
/* vr_input.c: how many grenades the player has of the kind chosen, that kind,
and how many of the other one */
int vr_render_grenades(int *chosen, int *other);
/* first_person_weapons.c: the grenades to draw, by index: those in the hands,
on their way home and on the player's chest (vr_grenades.c). The model (NONE:
none by that index), its nodes in the world, its shaders' functions, and
whether it is drawn before the world, as what the hands hold is */
#define VR_RENDER_GRENADES 8
long vr_render_grenade(short index, struct real_matrix4x3 *matrices, float functions[4], int *before);
/* the helmet off the head (vr_helmet_view.c). vr_input.c: the player has one
to take off. first_person_weapons.c: its model (NONE: it is on the head) and
nodes, and whether it is before the world as the hands are (as near the eyes);
and its back faces drawn, the dark inside of it, or no more. hud.c,
vr_view.c: it is off, and the HUD with it */
int vr_render_helmet_known(void);
long vr_render_helmet(long unit_index, struct real_matrix4x3 *matrices, int *before);
void vr_render_helmet_inside(int drawing);
int vr_render_helmet_off(void);
/* vr_wrist_view.c: the armour's display may show on the wrist (vr.wrist) */
int vr_render_wrist_wanted(void);
/* network_vr_body.c: the player's own body posed: its head without it */
void vr_helmet_bare(long unit_index, short head, struct real_matrix4x3 *nodes);
/* whether a reload `elapsed` ticks old, of `whole`, ends now: the headset's
player has done it by hand, in a campaign of this machine's alone */
int vr_player_reload_ends(long weapon_index, short elapsed, short whole);
/* weapons.c: the headset's player set a shell in the weapon by hand, which
the game is to load; and it has loaded a round, the last of those set
(vr_shells.c) */
int vr_player_shell_waits(long weapon_index);
int vr_player_shell_loaded(long weapon_index);
/* first_person_weapons.c: the player's hand works the pump of the weapon
after its shot (vr.pump), not its animation; weapons.c: the part of the time
between two shots that it waits, once that hand has; effects.c: the case of
the shot is in the weapon till then */
int vr_render_pump_by_hand(long weapon_index);
float vr_player_fire_wait(long weapon_index);
int vr_render_case_waits(long object_index);
/* a magazine the headset's player let fall, the index-th: its model (NONE:
none there) and that one's nodes in the world (vr_dropped.c) */
#define VR_RENDER_DROPPED 8
long vr_render_dropped(short index, struct real_matrix4x3 *matrices);
/* an energy sword in the player's hands, its handle and its blade each (the
index-th): its model (NONE: none), that one's nodes in the world, and whether
it is drawn before the world, as the hands are (vr_sword.c); and the hand's
(NONE: it holds none) */
#define VR_RENDER_SWORDS 4
long vr_render_sword(short index, struct real_matrix4x3 *matrices, int *before);
long vr_render_sword_weapon(int hand);
/* first_person_weapons.c: the headset's player, on foot with no weapon at
all, holds up empty hands (as on a seat's controls): the hands' model's
nodes as posed this frame, into `matrices`; FALSE: none drawn */
int vr_render_empty_hands(struct real_matrix4x3 *matrices);
/* vr_input.c: a weapon lies on the ground within the hand's (VR_HAND_*)
reach, for its grip to take */
int vr_render_grab_reach(int hand);
/* vr_input.c: the controls or the seat of a vehicle that the player may get
in lie within the hand's (VR_HAND_*) reach, for its grip to take */
int vr_render_board_reach(int hand);
/* vr_input.c: what the hand, or the weapon in it, touches (VR_TOUCH_), where
along its weapon (metres), and the way that weapon strikes (vr_melee.c) */
int vr_render_touching(int hand, float *along, float way[3]);
/* units.c: the distance of a seat from the unit, by which it takes the
nearest: next to none for the headset's player's own where a hand reaches
the seat's wheel, gun or middle, and the machine decides */
float vr_board_distance(long unit_index, long vehicle_index, short seat_index, float distance);
/* players.c: a headset's player's finger is on that switch or panel, which the
game offers then wherever they look (vr_press.c) */
int vr_presses_device(long unit_index, long device_index);
/* player_effects.c: another object has hurt the player: the hand on its side
of the head feels it (vr_view.c) */
void vr_player_struck(short local_player_index, long attacker_index);
/* vr_input.c: the hand (VR_HAND_*), empty, points at a weapon on the ground
further off, for its grip and a flick to pull */
int vr_render_pull_target(int hand);
/* vr_catch_live.c: a live grenade is where the hand could catch it; the one
it caught is no more */
int vr_render_catch_reach(int hand);
int vr_render_catch_gone(int hand);
/* vr_input.c: the hand (VR_HAND_*), holding a weapon, is over another on the
ground, for its grip to open and close on */
int vr_render_swap_target(int hand);
/* render_interpolation.c: a weapon pulled to the headset's hand, drawn
flying to it (the game's object where it lies until it is added), and the
vehicle the headset's player drives, its wheel as the hands turn it: the
nodes as drawn this frame, else `nodes` */
struct real_matrix4x3 *vr_render_node_matrices(long object_index, struct real_matrix4x3 *nodes, long frame);
/* the weapon a hand's pull draws flying (NONE: none): drawn wherever it lies */
long vr_pull_flying_weapon(void);
/* vr_input.c: the shoulder (VR_HAND_*) keeps a weapon not in the hand */
int vr_render_shoulder_full(int side);
/* vr_input.c: the player is on foot, the weapon in the hand */
int vr_render_on_foot(void);
/* the arms' run may go faster than the game's here (vr.run_gesture): by a VR
server's rules, or in a game with no network */
int vr_render_can_run(void);
/* vr_input.c: there are others to talk to, a network game: else the trigger at
the helmet is the grenade's */
int vr_render_talks(void);
/* vr_input.c: the hand holds the energy sword, whose trigger fires nothing
(vr_sword.c) */
int vr_render_blade(int hand);
/* vr_input.c: a closed fist's punch is its own blow (vr.fists, vr_punch.c):
the game is this machine's to decide, the player's own or a co-op's by the VR
rules */
int vr_render_fists(void);
/* vr_punch.c: the unit is the headset's player's */
int vr_render_punching_unit(long unit_index);
/* bipeds.c: once a tick, the punches that land in it, each through
unit_cause_player_melee_damage; units.c: where the one that lands now goes
(FALSE: the blow is no punch), the times the game's that it hurts and that it
shoves a vehicle, and it has hit the object, with that damage effect */
void vr_player_punches(long unit_index);
int vr_player_punch_point(long unit_index, union real_point3d *point, long *object_index);
int vr_player_punch_lands(long unit_index);
float vr_player_punch_damage(long unit_index, long object_index);
float vr_player_punch_shove(long unit_index);
void vr_player_punched(long unit_index, long object_index, long damage_index);
/* (units.c) the fist's blow is another machine's to deal, which is told of it:
what it strikes (NONE: no object); FALSE, it is dealt here */
int vr_player_punch_told(long unit_index, long object_index);
/* (a guest's) the cuts that wait to be whole ones are told to the host now, as
the sword leaves the hand (vr_sword.c) */
void vr_sword_lets_go(long unit_index);
/* a game of this machine alone */
int vr_render_alone(void);
/* the grappling hook may be fired here now (vr_hook.c; vr_render_alone, or a
VR server that has it, network_vr_hook.c; the player's own hands about) */
int vr_hook_allowed(void);
/* bipeds.c: the speed of that run for a body, 1 the game's own; in the air it
keeps the one it left the ground with */
float vr_player_run(long unit_index, int airborne);
/* the player's biped's tick on the grappling hook's rope (vr_hook.c): before
its movement, on the velocity that has made, and as it lands */
struct biped_physics;
struct collision_result;
void vr_hook_biped_prepare(struct biped_physics *physics);
void vr_hook_biped_pull(struct biped_physics *physics);
void vr_hook_biped_land(struct biped_physics *physics);
/* (bipeds.c, before that) the energy sword's lunge carries its player
(port/linux/game/vr_sword.c) */
void vr_sword_biped_prepare(struct biped_physics *physics);
/* (network_vr.c) the sword in the player's hand whose blade they put out */
int vr_sword_dark(long weapon_index);
/* (network_distributed.c) back at a checkpoint: no lunge goes on */
void vr_sword_checkpoint(void);
/* (units.c) the unit's blow with an energy sword is turned by the player's own
held across it, and hurts nobody: one at `target_object_index`, or (NONE) at
all about `blow` that its damage effect reaches */
int vr_sword_turns(long unit_index, long target_object_index, long damage_effect_index, union real_point3d const *blow);
/* network_vr_hook.c: the host did not take what the hand's hook bit, in the
shot of that count (a byte's worth): it lets go */
void vr_hook_refused(int hand, int shots);
/* the headset's player on a vehicle that a foe drives (vr.board_foes;
vr_board.c): whether they may be here now; once a tick, the players' actions
taken; that unit rides such a vehicle, or this one; a foe in a seat, whom that
unit's blow hits rather than his vehicle; a blow of it landed, of a strength (1:
the game's own); the vehicle ridden is steered; and the ride in the biped's
movement, as the hook's: what of the collision's flags holds for it */
int vr_board_allowed(void);
void vr_board_tick(void);
int vr_board_rides(long unit_index, long vehicle_index);
/* (vehicle_riding_bipeds.c: that vehicle neither pushes nor hurts them: on it,
just off it, or on a rope from it) */
int vr_board_apart(long biped_index, long vehicle_index);
int vr_board_riding(void);
/* (objects.c's passes) any player on any machine does; (network_distributed.c)
that unit does, or has just come off: no word of where it is holds for it */
int vr_board_anyone(void);
int vr_board_settles(long unit_index);
int vr_board_target(long unit_index, long object_index);
int vr_board_meets(long unit_index, union real_point3d const *point, union real_vector3d const *vector,
	struct collision_result *collision);
void vr_board_struck(long unit_index, long object_index, float strength);
void vr_board_steers(long vehicle_index);
void vr_board_biped_prepare(struct biped_physics *physics);
unsigned long vr_board_biped_pull(struct biped_physics *physics, unsigned long flags);
void vr_board_biped_land(struct biped_physics *physics);
/* network_vr_body.c: where the rider's hips and feet are and which way the
knees and the vehicle go, in the world, as drawn; FALSE: they ride none */
int vr_board_legs(long unit_index, float hips[3], float feet[2][3], float knees[2][3], float forward[3]);
/* vr_input.c: an empty hand is on such a vehicle: its grip is that's */
int vr_render_board_hold(int hand);
/* ... and has hold of its driver: no fist, till it goes at him */
int vr_render_board_pull(int hand);
/* back at a checkpoint, whatever the game's clock says: the hooks let go */
void vr_hook_checkpoint(void);
void vr_board_checkpoint(void);
/* the player's body is in the world and in no seat, whatever aims */
int vr_render_walking(void);
/* vr_input.c: the player sits in a vehicle's seat (seen from it or not) */
int vr_render_seated(void);
/* the headset's player plays by a VR server's rules: in a game with no
network (the campaign, a local game), or in the host's that is one
(network.vr_rules, sent with the game's settings) */
int vr_rules_active(void);
/* first_person_legs.c: in an eye's pass on foot, where the body's neck
goes (the world's, under the head, behind and below the eyes) and the way
it faces (the body's, level, as the arms' shoulders: vr_arms_body); 0
elsewhere */
int vr_render_legs(float under[3], float forward[3]);
/* unit_adjust_projectile_ray: the shot of the unit the hand aims for starts
at the weapon in the hand (its muzzle, or short of what is between the eyes
and it) and goes along its barrel, the ray the reticle is held on (a network
game's other machines see it from the unit's own: it hits by this machine's
report, the host told where from: network_damage.c); 0 to fire as always */
int vr_render_shot_ray(long unit_index, float origin[3], float forward[3]);
/* weapons.c: that unit's shots start at the hand: the first-person
weapon's offset from the eye is not added to them */
int vr_render_shot_from_hand(long unit_index);
/* ... and goes where the barrel points, the game's aim aid not turning it toward
a target near its line (vr.aim_aid) */
int vr_render_shot_unaided(long unit_index);
/* aim_assist.c: that unit drives a tank seen from its seat, whose gun the
headset's hand points: its shots go along the gun, not to where the camera
behind the tank looks */
int vr_render_shot_from_gun(long unit_index);
/* dual_wield.c: the unit's headset's other hand's grip as the weapon it
holds there is held: its place, forward where it points (the world's,
this frame); 0 for none (not the headset's unit, the hand not tracked) */
int vr_render_off_hand_grip(long unit_index, struct real_matrix4x3 *grip);
/* dual_wield.c: where the first-person weapon in the unit's headset's
other hand has its muzzle this frame, and the way its barrel points (the
world's); 0 for none (that weapon not drawn in first person) */
int vr_render_other_hand_muzzle(long unit_index, union real_point3d *origin, union real_vector3d *forward);
/* debug.vr_survey: once a frame of a test's local game (network_test.c), its
map's weapons taken through the hands one after another (vr_survey.c) */
void vr_survey_update(void);
/* vr_input.c: the other hand may hold a weapon of its own (by a VR
server's rules: dual_wield.c) */
int vr_render_dual_wield(void);
/* network_vr.c: the unit is the headset's player's, who carries four
weapons, each in its place (two hands, two shoulders: by a VR server's
rules, the hands as they hold; vr_places.c) */
int vr_render_carries_four(long unit_index);
/* network_vr.c: the unit is the headset's player's, whose empty weapon
waits for the hand's magazine (vr.empty_reload) */
int vr_render_reload_waits(long unit_index);
/* ui_widget.c: the headset was taken off, or its runtime's own menu opened
(vr_input.c), since this last said so or was asked with it worn: once */
int vr_input_left_off(void);
/* keyboard_prompts.c: the game is played with the headset's controllers,
which its prompts name (vr_input.c) */
int vr_prompts(void);
/* keyboard_glyphs.c: what a prompt's icon (hud_messaging.c's and
ui_widget.c's: a pad's button or an action) is on the headset's controllers,
as they are set: a button, or the gesture; 0 for the icon as it is */
int vr_prompt_label(int icon, char *label, unsigned int size);
/* hud.c, hud_weapon.c: which of the HUD is drawn now: its fixed pieces
(the shield, the ammunition, the motion sensor, the clock), which a helmet's
visor shows apart (vr.hud), and what has its place by the world (the
crosshair, the marks, the names) with the messages; both without a visor */
int vr_render_hud_fixed(void);
int vr_render_hud_marks(void);
/* hud_weapon.c: the weapon in the player's other hand (NONE: none, or no
headset's), and whether that hand is the left */
long vr_render_hud_other_weapon(long unit_index, unsigned char *left);
/* hud_weapon.c: the zoomed view is the scope's: the HUD's zoom-only
elements are not drawn */
int vr_render_zoom_hidden(void);
/* player_control.c: the zoom's level, the button's press in it (`clicked`):
the weapon held to the eye zooms by itself (vr.scope_auto, vr_scope.c) */
short vr_player_control_zoom(short local_player_index, long weapon_index, short level, int clicked, float seconds);
/* units.c: where a melee strike by hand of the headset's unit lands: the
place touched (the world's), and the object there (NONE: a surface that
breaks); 0 for none (the melee's button, not the headset's unit): the
unit's aim */
int vr_render_melee_point(long unit_index, union real_point3d *point, long *object_index);
/* first_person_weapons.c: the headset's unit's melee is a strike by hand,
made already by the player's own arm: no animation adds its own to it;
`other`: the hand that does not hold the weapon in hand */
int vr_render_hand_strike(long unit_index, int *other);
/* bipeds.c: ... and it lands as it touches, not at its animation's blow (a
VR server's rules; on any other in every player's time) */
int vr_render_strike_at_once(long unit_index);
/* player_rumble.c: the gamepad's motors are the headset's controllers'
(the first gamepad's: xinput_sdl.c) */
int vr_render_rumble(short gamepad_index);
/* player_rumble.c: the left and the right controllers' vibration (0 to 1)
for the motors' speeds (0 to 1, the left and the right) of the body's
impulses (hits, blasts), of the weapon in hand's shots and of the other
hand's weapon's (vr_input.c's vr_rumble_hands) */
void vr_render_rumble_hands(float const body[2], float const weapon[2], float const other[2], float hands[2]);
/* player_rumble.c: a shot of the weapon in hand (0) or the other hand's (1)
that shakes the camera so far (world units, radians) for so long (seconds)
kicks the hand: the view is spared the shake (vr_input.c's vr_kick_start) */
void vr_render_kick(int other, float translation, float rotation, float seconds);

/* what the headset's player hears (vr_sound.c) */
struct sound_location;
/* sound_manager.c: the listener's matrix (the game's camera's) made the
player's own ears', the mixer told where they are in the room; and a place
from the listener that belongs to none of the world's things (a detail of the
air round him) kept still in the world as he looks about */
void vr_sound_listener(short local_player_index, struct real_matrix4x3 *matrix);
void vr_sound_around(struct sound_location const *source, struct sound_location *location);
/* sound_dsound_xbox.c: the ears are his (or were, the last frame): every
place is the mixer's, however little it moved */
int vr_sound_worn(void);
/* game_sound.c: a sound of an object's node (NONE: of the whole object) at a
place of what the player has in his hands or of his own body, and its velocity
(a tick); `early` before this frame's poses. 0: where the object has it. And
the node as the object has it */
int vr_sound_place(long object_index, short node_index, union real_point3d const *position, int early,
	union real_point3d *place, union real_vector3d *velocity);
short vr_sound_node(short node_index);
/* ... how far the sound is, in reach of the player's own arms: nothing is
between; and where a wall is looked for from */
int vr_sound_at_hand(float distance);
union real_point3d const *vr_sound_from(union real_point3d const *camera);
/* weapons.c: what a sound of a unit's weapon is on: the unit, or the weapon
in the player's hand */
long vr_sound_weapon(long unit_index, long weapon_index);
/* a sound the game gives no place, played where the headset's player's hands
do it: at the weapon that zooms, or (NONE) at his belt, for what he picks up.
0: not played, the game's own way is right */
int vr_sound_unplaced(long weapon_index, long definition_index, float scale);
/* bipeds.c: the player's own steps: the place of a foot (0 the left, 1 the
right), under his head; and his body landed at `velocity` (world units a
second), felt in both hands from `soft` on, a hard fall from `hard`, the
hardest at `most` */
void vr_sound_foot(long unit_index, short foot, union real_point3d *place);
void vr_sound_landed(long unit_index, float velocity, float soft, float hard, float most);

#else

#define vr_sound_listener(local_player_index, matrix) ((void)0)
#define vr_sound_around(source, location) ((void)(*(location) = *(source)))
#define vr_sound_worn() 0
#define vr_sound_place(object_index, node_index, position, early, place, velocity) 0
#define vr_sound_node(node_index) (node_index)
#define vr_sound_at_hand(distance) 0
#define vr_sound_from(camera) (camera)
#define vr_sound_weapon(unit_index, weapon_index) (unit_index)
#define vr_sound_unplaced(weapon_index, definition_index, scale) 0
#define vr_sound_foot(unit_index, foot, place) ((void)0)
#define vr_sound_landed(unit_index, velocity, soft, hard, most) ((void)0)
#define vr_active() 0

#define VR_RENDER_EYE() 0
#define VR_RENDER_HUD() 0
#define VR_RENDER_REPEAT() 0
#define VR_RENDER_SCOPE() 0
#define VR_RENDER_WORLD() 0
#define vr_render_windows(windows, window_count) (window_count)
#define vr_render_window_begin(window_index) ((void)0)
#define vr_render_window_end(window_index) ((void)0)
#define vr_render_window_at(place) (place)
#define vr_render_window_place(window_index) (window_index)
#define vr_render_frustum_bounds(bounds) ((void)0)
#define vr_render_weapon_camera(camera) ((void)0)
#define vr_render_weapon_posed() ((void)0)
#define vr_render_weapon_drawing(drawing) ((void)0)
#define vr_render_magazine() NULL
#define vr_render_hands_drawing(drawing, weapon) ((void)0)
#define vr_render_other_hand_camera(unit_index, camera) 0
#define vr_render_hud_begin() ((void)0)
#define vr_render_hud_fixed() 1
#define vr_render_hud_marks() 1
#define vr_render_hud_other_weapon(unit_index, left) ((void)(unit_index), (void)(left), NONE)
#define vr_view_reset() ((void)0)
#define vr_player_control_facing(local_player_index) ((void)0)
#define vr_player_control_throttle(local_player_index, forward, left) ((void)0)
#define vr_render_aiming() 0
#define vr_render_reticle() 0
#define vr_render_seat_stick() 0
#define vr_render_handles() 0
#define vr_render_turret_held() 0
#define vr_render_vehicle_begin(object_index, nodes) ((void)(object_index), (void)(nodes))
#define vr_render_vehicle_end() ((void)0)
#define vr_render_screens() ((void)0)
#define vr_render_seat_view(local_player_index) 0
#define vr_render_chase_level(local_player_index) 0
#define vr_render_steady() 0
#define vr_render_drive() 0
#define vr_render_weapon_hidden() 0
#define vr_render_seat_body(unit_index) 0
#define vr_render_seat_low() 0.0f
#define vr_render_arms_begin() ((void)0)
#define vr_render_shadows(casting) ((void)0)
#define vr_render_arms_end() ((void)0)
#define vr_render_own_cockpit_light(object_index, marker) 0
#define vr_render_cockpit_material(shader, color) ((void)0)
#define vr_render_seat_switch() 0
#define vr_render_hatch() 0
#define vr_render_room(offset) 0
#define vr_render_hand_holds(unit_index) 0
#define vr_render_aim_pitch() 0.0f
#define vr_render_trimming() 0
#define vr_render_off_place(place) 0
#define vr_render_weapon_handle(place) 0
#define vr_render_bare_hands() 0
#define vr_render_can_reload(role) 0
#define vr_render_reload_ahead(weapon_index) 0
#define vr_render_reload(presses) (*(presses) = 0, 0)
#define vr_render_reload_heard(weapon_index) 0
#define vr_reload_sound_piece(sound_index) 0
#define vr_reload_sound_take(sound_index, definition_index, permutation, from, to) ((void)0)
#define VR_RENDER_GRENADES 0
#define vr_render_helmet(unit_index, matrices, before) ((void)(unit_index), (void)(matrices), *(before) = 0, NONE)
#define vr_render_helmet_inside(drawing) ((void)0)
#define vr_render_helmet_off() 0
#define vr_helmet_bare(unit_index, head, nodes) ((void)(unit_index), (void)(head), (void)(nodes))
#define vr_render_grenade(index, matrices, functions, before) \
	((void)(index), (void)(matrices), (void)(functions), (void)(before), NONE)
#define VR_RENDER_DROPPED 0
#define VR_RENDER_SWORDS 0
#define vr_render_sword(index, matrices, before) ((void)(index), (void)(matrices), *(before) = 0, NONE)
#define vr_render_sword_weapon(hand) NONE
#define vr_player_reload_ends(weapon_index, elapsed, whole) ((void)(weapon_index), (void)(elapsed), (void)(whole), 0)
#define vr_player_shell_waits(weapon_index) ((void)(weapon_index), 0)
#define vr_render_pump_by_hand(weapon_index) ((void)(weapon_index), 0)
#define vr_player_fire_wait(weapon_index) ((void)(weapon_index), 1.0f)
#define vr_render_case_waits(object_index) ((void)(object_index), 0)
#define vr_player_shell_loaded(weapon_index) ((void)(weapon_index), 0)
#define vr_render_dropped(index, matrices) ((void)(index), (void)(matrices), NONE)
#define vr_render_empty_hands(matrices) ((void)(matrices), 0)
#define vr_render_grab_reach(hand) 0
#define vr_render_board_reach(hand) 0
#define vr_render_touching(hand, along, way) 0
#define vr_board_distance(unit_index, vehicle_index, seat_index, distance) (distance)
#define vr_presses_device(unit_index, device_index) 0
#define vr_player_struck(local_player_index, attacker_index) ((void)0)
#define vr_render_pull_target(hand) 0
#define vr_render_catch_reach(hand) 0
#define vr_render_catch_gone(hand) 1
#define vr_render_swap_target(hand) 0
#define vr_render_node_matrices(object_index, nodes, frame) ((void)(object_index), (void)(frame), (nodes))
#define vr_pull_flying_weapon() NONE
#define vr_render_shoulder_full(side) 0
#define vr_render_on_foot() 0
#define vr_player_run(unit_index, airborne) ((void)(unit_index), 1.0f)
/* (no headset, but maybe a VR server's host: its clients' players') */
struct biped_physics;
void network_vr_hook_biped_prepare(struct biped_physics *physics);
void network_vr_hook_biped_land(struct biped_physics *physics);
#define vr_hook_biped_prepare(physics) network_vr_hook_biped_prepare(physics)
#define vr_hook_biped_pull(physics) ((void)0)
#define vr_sword_biped_prepare(physics) ((void)0)
#define vr_sword_dark(weapon_index) ((void)(weapon_index), 0)
#define vr_sword_turns(unit_index, target_object_index, damage_effect_index, blow) 0
#define vr_sword_checkpoint() ((void)0)
#define vr_hook_biped_land(physics) network_vr_hook_biped_land(physics)
#define vr_hook_refused(hand, shots) ((void)(hand), (void)(shots))
#define vr_board_tick() ((void)0)
#define vr_board_rides(unit_index, vehicle_index) ((void)(unit_index), (void)(vehicle_index), 0)
#define vr_board_apart(biped_index, vehicle_index) ((void)(biped_index), (void)(vehicle_index), 0)
#define vr_board_riding() 0
#define vr_board_anyone() 0
#define vr_board_settles(unit_index) ((void)(unit_index), 0)
#define vr_board_guest(player_index, unit_index, word) ((void)(player_index), (void)(unit_index), (void)(word), 0)
#define vr_board_told(player_index, unit_index, own, word) \
	((void)(player_index), (void)(unit_index), (void)(own), (void)(word))
#define vr_board_target(unit_index, object_index) ((void)(unit_index), (void)(object_index), 0)
#define vr_board_meets(unit_index, point, vector, collision) 0
#define vr_board_struck(unit_index, object_index, strength) ((void)0)
#define vr_board_steers(vehicle_index) ((void)(vehicle_index))
#define vr_board_biped_prepare(physics) ((void)0)
#define vr_board_biped_pull(physics, flags) (flags)
#define vr_board_biped_land(physics) ((void)0)
#define vr_board_legs(unit_index, hips, feet, knees, forward) \
	((void)(unit_index), (void)(hips), (void)(feet), (void)(knees), (void)(forward), 0)
#define vr_hook_checkpoint() ((void)0)
#define vr_board_checkpoint() ((void)0)
#define vr_render_walking() 0
#define vr_render_seated() 0
#define vr_rules_active() 0
#define vr_render_legs(under, forward) 0
#define vr_render_shot_ray(unit_index, origin, forward) 0
#define vr_render_shot_from_hand(unit_index) 0
#define vr_render_shot_unaided(unit_index) 0
#define vr_player_punches(unit_index) ((void)(unit_index))
#define vr_player_punch_point(unit_index, point, object_index) ((void)(unit_index), 0)
#define vr_player_punch_lands(unit_index) ((void)(unit_index), 0)
#define vr_player_punch_damage(unit_index, object_index) ((void)(unit_index), (void)(object_index), 1.0f)
#define vr_player_punch_shove(unit_index) ((void)(unit_index), 1.0f)
#define vr_player_punched(unit_index, object_index, damage_index) ((void)0)
#define vr_player_punch_told(unit_index, object_index) ((void)(unit_index), (void)(object_index), 0)
#define vr_sword_lets_go(unit_index) ((void)(unit_index))
#define vr_render_shot_from_gun(unit_index) 0
#define vr_render_off_hand_grip(unit_index, grip) 0
#define vr_render_other_hand_muzzle(unit_index, origin, forward) 0
#define vr_survey_update() ((void)0)
#define vr_render_dual_wield() 0
#define vr_render_carries_four(unit_index) 0
#define vr_render_reload_waits(unit_index) 0
#define vr_input_left_off() 0
#define vr_prompts() 0
#define vr_prompt_label(icon, label, size) 0
#define vr_render_zoom_hidden() 0
#define vr_player_control_zoom(local_player_index, weapon_index, level, clicked, seconds) (level)
#define vr_render_rumble(gamepad_index) 0
#define vr_render_melee_point(unit_index, point, object_index) 0
#define vr_render_hand_strike(unit_index, other) 0
#define vr_render_strike_at_once(unit_index) 0
#define vr_render_rumble_hands(body, weapon, other, hands) ((void)0)
#define vr_render_kick(other, translation, rotation, seconds) ((void)0)
#define vr_frame_begin() 0
#define vr_frame_finish() ((void)0)
#define vr_loading_at(done) ((void)0)
#define vr_frame_seconds(seconds) 0

#endif

#endif

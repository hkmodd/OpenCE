/*
VR_VIEW.C

The headset's view (display.vr, port/linux/include/halo_vr.h): the local
player's window drawn as two eyes and a HUD.

The eyes. main_game_render's player window becomes the left eye's, the
right eye's and the HUD's, and the console window follows them. Each eye is
the game's own camera, as the game made it (in a vehicle, dead, carried by
a script), with the headset put on it last: the head's offset from the
recentred origin (limited to a lean, and stopped short of walls), the eye's
own offset (the IPD), and the eye's orientation, its roll included, turned
by the heading. Its frustum is the eye's own off-centre field
(vr_fov_bounds), which render_camera_build_frustum takes as it is.

The heading. The player's facing is the aiming hand's direction (vr.aim
"hand": the main controller's, while the player is on foot) or else the
head's, turned by the heading, set each frame as the game's input is taken
(vr_player_control_facing), so that shots, the crosshair and the scripts
that wait for the player to look around follow them. The controller's
stick (vr_input.c), the mouse's and the pad's turns, and the game's own (a
respawn, a script), move the heading. Pitch is the aim's alone.

The weapon in the hand. While the hand aims, the first-person weapon is
posed from a camera behind the hand (the weapon's fit, vr_weapon_learn:
where its grip sits from the game's own camera), along where the hand points (its
aim pose, the runtime's pointing ray for the controller; vr.aim_pitch
turns it),
so that it is held where the controller is; and in place of the HUD's crosshair a reticle is
held in the world where the barrel, as the hand holds it this frame, meets
it: the weapon's own crosshair, drawn alone by the HUD (vr_render_hud_begin),
red over a target as in the game (vr_reticle).

The scope. While the hand's weapon is zoomed, a window more is drawn
before the HUD's: the world from the muzzle along the aim, into a square of
the back buffer, whose picture is the lens of a sight held on the weapon
(vr_openxr.c), its field the lens's as the eyes see it by the zoom's
magnification, so that it shows the world magnified; the eyes are not
zoomed, and the HUD's zoomed view (the sniper's ticks and numbers) is left
out of the HUD (hud_weapon.c).

The HUD is drawn alone, over a clear ground, from the head between the
eyes with the field of the panel it is shown on (vr_openxr.c holds the
panel ahead of the head), so that what it marks (nav points, friends'
names) lands on what it marks. The first-person weapon is posed once a
frame from the head between the eyes, and what changes once a frame (the
sky's animation, weather, glows) moves on in the left eye only.

The menus are a panel held in the room (vr_openxr.c): over the main
menu's scene, seen in the headset as the game's is, or over the game (the
pause menu), and a hand points at them (vr_input.c). Loading screens and
cutscenes are drawn as always, onto the flat screen held in the room.
*/

#ifndef HALO_GLES

#include "cseries.h"
#include "vr_arms.h"
#include "vr_magazine.h"
#include "vr_dropped.h"
#include "vr_grenades.h"
#include "vr_catch_live.h"
#include "vr_helmet_view.h"
#include "vr_reload.h"
#include "vr_reload_sound.h"
#include "vr_shells.h"
#include "vr_scope.h"
#include "vr_scope_gl.h"
#include "vr_scope_kick.h"
#include "vr_shot.h"
#include "vr_melee.h"
#include "vr_punch.h"
#include "vr_wind.h"
#include "vr_shield_felt.h"
#include "vr_input.h"
#include "camera/director.h"
#include "cutscene/cinematics.h"
#include "game/players.h"
#include "game/game.h"
#include "game/aim_assist.h"
#include "interface/first_person_weapons.h"
#include "interface/hud.h"
#include "items/items.h"
#include "items/weapon_definitions.h"
#include "items/weapons.h"
#include "models/model_animation_definitions.h"
#include "objects/objects.h"
#include "interface/hud_definitions.h"
#include "interface/hud_messaging.h"
#include "interface/hud_weapon.h"
#include "physics/collisions.h"
#include "rasterizer/rasterizer.h"
#include "render/render.h"
#include "tag_files/tag_files.h"
#include "render/render_cameras.h"
#include "units/biped_definitions.h"
#include "units/bipeds.h"
#include "units/unit_definitions.h"
#include "units/units.h"
#include "units/vehicle_datum.h"
#include "units/vehicle_definitions.h"
#include "units/vehicles.h"
#include "networking/network_game_globals.h"
#include "networking/network_game_manager.h"
#include "network_vr.h"
#include "network_vr_body.h"
#include "dual_wield.h"
#include "energy_sword.h"
#include "vr_sword.h"
#include "passenger_camera.h"
#include "vr_places.h"
#include "vr_wheel.h"
#include "vr_turret.h"
#include "vr_hints.h"
#include "vr_screen.h"
#include "vr_screen_gl.h"
#include "vr_survey.h"
#include "vr_tank.h"
#include "vr_tank_gl.h"
#include "vr_hatch.h"
#include "vr_jump.h"
#include "vr_hatch_gl.h"
#include "vr_reach.h"
#include "vr_crouch.h"
#include "vr_pass.h"
#include "vr_stock.h"
#include "vr_trim.h"
#include "vr_twirl.h"
#include "vr_weapon_drawn.h"
#include "vr_weapon_places.h"
#include "vr_death.h"
#include "vr_rest.h"
#include "vr_solid_world.h"
#include "vr_hum.h"
#include "vr_sound.h"
#include "vr_board.h"
#include "vr_hook.h"
#include "vr_hook_draw.h"
#include "vr_wrist_view.h"
#include "vr_press.h"
#include "sound/game_sound.h"
#include "items/projectile_definitions.h"
#include "physics/physics.h"
#include "object_mesh.h"

#include "models/model_definitions.h"
#include "game/game_globals.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "shaders/shader_definitions.h"
#include <math.h>

double config_real(const char *name);
int config_boolean(const char *name);
int config_write(const char *name, const char *value);
const char *config_string(const char *name);
unsigned long config_changes(void);
void platform_log(char const *format, ...);
/* player_control.c: a local player's control (the weapon it asks for) */
struct player_control *player_control_get(short local_player_index);
/* d3d8_gl.c: the back buffer cleared to nothing (the HUD's ground), and
the back buffer's picture into an eye's image */
void halo_vr_clear_transparent(void);
void halo_vr_mirror_winding(int mirrored);
void halo_vr_two_sided(int two_sided);
void halo_vr_resolve_eye(int eye, const float clip[3]);
void halo_vr_hidden_area(int eye);
/* ... and a rectangle of it (the screen's coordinates) into the scope's,
or the reticle's picture */
void halo_vr_resolve_scope(short x0, short y0, short x1, short y1);
/* ... and over the scope's, the HUD's picture of the zoomed view */
void halo_vr_resolve_scope_view(short x0, short y0, short x1, short y1);
void halo_vr_resolve_reticle(short reticle, short x0, short y0, short x1, short y1);
/* ... and all of it, the HUD's fixed pieces, onto the visor; 0 for none */
int halo_vr_resolve_visor(void);

/* the body's neck under the head (first_person_legs.c): this far behind
the eyes, along the body (metres: further than a person's, 10 cm, as the
armour's chest stands out further than a chest; looking down, the eyes
look past it at the feet), and this far below them (a person's eyes over
the base of their neck) */
#define VR_LEGS_BACK 0.25f
#define VR_LEGS_NECK_DROP 0.22f
/* a hand this near where the game seats it on a vehicle's controls takes
hold there, and lets go this far from it (metres), its way there taking
this long (seconds) */
#define VR_SEAT_HOLD_REACH 0.25f
#define VR_SEAT_HOLD_KEEP 0.35f
#define VR_SEAT_HOLD_SECONDS 0.15f
/* the palm ahead of a model's hand's node, its wrist (metres) */
#define VR_SEAT_PALM 0.09f
/* a weapon on the ground within this of a hand's grip (along its length,
metres) is in its reach, for the grip to take */
#define VR_GRAB_REACH 0.25f
/* a weapon whose origin is further than this from the eyes (metres) is in no
hand's reach: not looked at */
#define VR_GRAB_FROM 4.0f
/* a vehicle got in by hand (vr_board_miss, metres): the hand this near its
handhold; or stretched out this far from the eyes, no further off the line
from them to it, and no further from it; of two on that line, the nearer (a
part of how far the hand is) */
#define VR_BOARD_REACH 0.45f
#define VR_BOARD_STRETCH 0.35f
#define VR_BOARD_OFF 0.2f
#define VR_BOARD_FAR 2.0f
#define VR_BOARD_NEARER 0.1f
/* a seat that a hand reaches comes before any by its distance (within 1) */
#define VR_BOARD_FIRST 0.001f
/* a blow is felt in the hand on its side of the head (vr_player_struck) from
this far aside of straight ahead or behind (a sine: 20 degrees), for so long */
#define VR_STRUCK_ASIDE 0.342f
#define VR_STRUCK_SECONDS 0.09f
/* the pull: a weapon on the ground no further than this from the eyes
(metres), one the grip has closed on than this, and how much less the one
pointed at costs than it does (vr_reach.c: 3 degrees of the hand's way); the nodes of a weapon drawn
flying, at most */
#define VR_PULL_REACH 3.0f
#define VR_PULL_KEPT_REACH 3.5f
#define VR_PULL_KEEP 0.08f
#define VR_PULL_NODES 32
/* the fingers about a grenade held, of closed */
#define VR_GRENADE_CLOSED 0.6f
/* a weapon in hand exchanged for one on the ground: its trigger let be for
this long (seconds), pointed down by more than this (the sine: 25 degrees) */
#define VR_SWAP_QUIET 0.5f
#define VR_SWAP_DOWN 0.42f
/* a vehicle whose wheel the hands turn: its nodes at most (a model's) */
#define VR_WHEEL_NODES 64

/* how far the head may lean the view from the game's camera, in metres
(in a seat, or anywhere without room scale), and how far short of a wall
it stops (world units) */
#define VR_HEAD_REACH 0.35f
/* the farthest from the eye a machine says its shot leaves (world units:
just within network_damage.c's FIRE_ORIGIN_REACH) */
#define VR_FIRE_ORIGIN_MOST 0.39f

/* room scale (vr_room_follow): how far the head may be from the body on
foot (when the unit is held back, or walked by the stick), and anywhere
else (the menus, a cinematic, dead: the room); a move of the game's camera
larger than this in a frame (world units) is not a walk */
#define VR_ROOM_REACH 0.6f
#define VR_ROOM_ANYWHERE 10.0f
#define VR_ROOM_JUMP 0.5f
/* ... and as near the head as this (metres: vr_input.c's VR_ROOM_START) the
body stands under it, and may pass it */
#define VR_ROOM_NEAR 0.10f
/* the share of a way that is no walk after the head by which the body comes
under it all the same */
#define VR_ROOM_SLIP 0.03f
/* a vehicle the player stands on, faster than this (world units a tick),
carries them */
#define VR_ROOM_CARRIED 0.005f
/* how long after a walk the unit still coasts (seconds), its moves the
body's too */
#define VR_ROOM_COAST 0.3f
/* ... and the stick let go: the unit stops by its own (seconds) before it
walks after the head again */
#define VR_ROOM_SETTLE 0.3f
#define VR_WALL_MARGIN 0.04f

/* a cinematic's cut: its camera moved further than this in a frame (world
units) or turned more (radians); and the eyes' blink at a cut (seconds) */
#define VR_CUT_DISTANCE 1.5f
#define VR_CUT_TURN 0.5236f
#define VR_CUT_BLINK 0.1f
/* a standing height taken this much higher at once (a seated player got
up): the eyes blink (metres) */
#define VR_STANDING_BLINK 0.05f
/* the comfort vignette (vr.vignette): closed fully at this speed of the
view's own (metres a second) or this turn (radians a second), in this long
(seconds) and opened again in this long; a frame's move past this far
(metres) or turn past this (radians: a snap turn) is a jump, not motion */
#define VR_VIGNETTE_SPEED 3.0f
#define VR_VIGNETTE_TURN 1.5f
#define VR_VIGNETTE_CLOSE 0.1f
#define VR_VIGNETTE_OPEN 0.3f
#define VR_VIGNETTE_JUMP 1.0f
#define VR_VIGNETTE_SNAP 0.35f

/* a turn of the head in a frame (radians) that counts as looking around,
more than its tremor: about 15 degrees a second at 60 frames */
#define VR_LOOK_TURN 0.004f

/* where the first-person weapon's grip is from the game's camera, in
metres: right, up and back (the aim's axes), until the weapon's is learnt
(vr_weapon_learn: each model has the hand elsewhere); and its muzzle from
the grip */
static float const vr_weapon_grip[3] = { 0.10f, -0.12f, -0.20f };
static float const vr_weapon_muzzle[3] = { 0.0f, 0.04f, -0.25f };
/* the weapon whose scope has a screen at its back: where the middle of its
picture, the plate's, is from the game's camera, as the weapon idles */
#define VR_SCOPE_SNIPER "sniper rifle"
static float const vr_scope_screen[3] = { 0.1367f, -0.066f, -0.2735f };
/* its picture in the back buffer's pixels; how long it takes to light, and to
go dark; to open before the eye; and its lamp to glow at a hand, seconds */
#define VR_SCOPE_SCREEN_PIXELS 1024
#define VR_SCOPE_LIGHTS 0.12f
#define VR_SCOPE_OPENS 0.20f
#define VR_SCOPE_GLOWS 0.10f
/* no more rounds than these are shown on it */
#define VR_SCOPE_ROUNDS 8
/* a finger, from the palm to its tip (the hands' model) */
#define VR_FINGER 0.14f
/* the scope's lens: its middle over the barrel and from the grip (on the
weapon, above it and a little ahead), or on the sight of a model that has
one, from the game's camera, with its own width; its width in metres, and
its side in the back buffer's pixels */
#define VR_SCOPE_ABOVE 0.055f
#define VR_SCOPE_AHEAD 0.06f
#define VR_SCOPE_WIDTH 0.07f
#define VR_SCOPE_PIXELS 512
/* the part of the HUD, half its side, that the lens shows of the zoomed marks */
#define VR_ZOOMED_MARKS 80
/* metres the picture is taken from past the muzzle, and short of a wall */
#define VR_SCOPE_PAST_FLASH 1.2f
#define VR_SCOPE_SHORT 0.3f
static struct
{
	char const *name;
	float middle[3];
	float width;
} const vr_scope_sights[] =
{
	/* (the plate at its back: its middle, the lens's foot at the plate's) */
	{ VR_SCOPE_SNIPER, { 0.136f, -0.040f, -0.284f }, 0.10f },
	/* (3.5 cm over its rear sight, where he looks along it) */
	{ "pistol", { 0.057f, -0.067f, -0.340f }, VR_SCOPE_WIDTH },
	/* (beside its body, on the eye's side of it) */
	{ "rocket launcher", { 0.065f, 0.030f, -0.350f }, VR_SCOPE_WIDTH },
};
/* the reticle: the game's crosshair drawn alone, its square about the
HUD's middle (half its side, in the HUD's 640 by 480) */
#define VR_CROSSHAIR_HALF 64

/* where a first-person model's barrel is, learnt while the weapon is idle
(vr_render_weapon_posed): its muzzle (the "primary trigger" marker) as the
weapon's camera holds it, LOCAL metres from the camera, and the direction
it points, by weapon type; eased towards each frame's by VR_WEAPON_FIT_EASE,
so that an idle animation's sway is not followed */
#define VR_WEAPON_FITS 8
#define VR_WEAPON_FIT_EASE 0.05f
/* the other hand's place on a weapon (metres: the game's own are 0.06 to 0.46
from the main hand's, vr_weapon_places.c): ahead by this until it is learnt,
or without one */
/* a weapon the other hand holds this far ahead has its magazine away from
that hand (metres) */
#define VR_RELOAD_LONG 0.15f
#define VR_WEAPON_OFF_AHEAD 0.35f

struct vr_weapon_fit
{
	boolean valid;
	long definition_index;
	float muzzle[3];
	float forward[3];
	/* (the controller's grip from the camera, as vr_weapon_grip: in the
	palm of the model's right hand; vr_weapon_held_grip) */
	float grip[3];
	/* (where the other hand holds it: the palm of the model's left hand from
	its right's; vr_render_off_place) */
	boolean off_valid;
	float off[3];
	/* (what the two were learnt from, vr_weapon_places.h, its surface at
	first) */
	short by;
	boolean drawn;
	/* (its model's hand holds it: else the weapon's hand is the player's
	own, closed on its handle) */
	boolean held;
	float palm_away, off_away;
	/* (how its player has it in the hand: vr.weapon_trim, as last read) */
	unsigned long trim_read;
	struct vr_trim trim;
};

/* a head as it sits down (vr_seat_settles): where it was last seen to stay,
since which tick, and since which it has sat */
struct vr_seat_settling
{
	boolean begun;
	real_point3d from;
	long still, sat;
};

int vr_render_pass;

/* what the player is doing, for room scale */
enum
{
	_vr_room_none,
	_vr_room_on_foot,
	_vr_room_seated,
	_vr_room_cinematic
};

/* what aims in a seat (vr.vehicle_aim) */
enum
{
	_vr_seat_aim_hand,
	_vr_seat_aim_stick,
	_vr_seat_aim_head
};

/* getting into a seat seen from it or out of it, the eyes blink (seconds):
the view is turned to the seat's forward */
#define VR_SEAT_BLINK 0.2f
/* a gunner's seat: the fastest the view goes round with the gun (degrees a
second) */
#define VR_TURRET_TURN 150.0f
/* a driver's seat, moved closer to its controls: a person's shoulders under
their eyes and to each side, the reach from them to the controls, and the
most the seat moves ahead and to a side (metres) */
#define VR_SEAT_SHOULDER_DROP 0.22f
#define VR_SEAT_SHOULDER_SIDE 0.18f
#define VR_SEAT_REACH 0.45f
#define VR_SEAT_CLOSER 0.40f
#define VR_SEAT_ASIDE 0.35f
/* ... a Ghost's, a constant: the least that brings its sticks to a hand's
reach (they are taken from VR_STICK_REACH off, vr_wheel.c) and leaves a
head's room to lean 20 cm before the hood, whose end stays in the view */
#define VR_SEAT_HOOD_CLOSER 0.15f
/* the off stick's full turn of a Ghost's facing from its forward (degrees):
a Ghost turns toward its facing however far it is (it has no wheels whose
turn limits it: vehicles.c's update_alien_scout_physics), short of the
hard turn (45 degrees) that slows it on the ground */
#define VR_DRIVE_SCOUT_TURN 40.0f
/* the hands' turn of a wheel (a Warthog's) that steers as far as the stick
pushed all the way, and the turn under which they steer straight (the hands'
tremor), in degrees */
#define VR_STEER_WHEEL_LOCK 90.0f
#define VR_STEER_STILL 2.0f
/* a gun's handle further than any hand reaches; the pieces at the ends of
its bars, its handles, within this of their rearmost point, this much behind
where the game puts the gunner's hands, this tall and no wider; how far from
its mount's axis one may be; and how far ahead of the gunner's eyes they are
held (metres) */
#define VR_TURRET_AWAY 10.0f
#define VR_TURRET_END 0.20f
#define VR_TURRET_BEHIND 0.15f
#define VR_TURRET_LEAST 0.08f
#define VR_TURRET_MOST 0.60f
#define VR_TURRET_WIDE 0.12f
#define VR_TURRET_FAR 1.0f
#define VR_TURRET_ARMS 0.40f
/* a Ghost's sticks in its hull: looked for this far around the palm the
game seats at each, over and under it (metres), once the palms have kept
within this of where they were (metres; a driver breathes) for this long
(seconds), and this many frames */
#define VR_STICK_AROUND 0.2f
#define VR_STICK_HALF 0.05f
#define VR_STICK_MOVED 0.015f
#define VR_STICK_SETTLED 0.3f
#define VR_STICK_ASKED 600

/* a tank's nodes, at most, drawn without its hatch */
#define VR_TANK_NODES 32
/* its breech closing: the rocket launcher's, a slide and a lock 0.63 s on */
#define VR_TANK_BREECH_SOUND "sound\\sfx\\weapons\\weapon_anims\\rocket_ready"
/* its hatch: its driver's getting in */
#define VR_TANK_HATCH_SOUND "sound\\sfx\\impulse\\animations\\cyborg\\scorpion_driver_enter"

/* a vehicle's definition as far as its type and its wheels' turn
(vehicles.c's layout; its header keeps it opaque, as input_abstraction.c's
does): the types the off stick steers, and the wheels' turn's limits in
degrees, left positive and right negative (a Warthog's) */
enum
{
	_vr_vehicle_human_tank = 0,
	_vr_vehicle_human_jeep = 1,
	_vr_vehicle_alien_scout = 4
};

struct vr_vehicle_definition
{
	struct unit_definition unit;
	unsigned long flags;
	short type;
	short pad;
	real speed[4];
	real turn[2];
};

typedef char vr_vehicle_definition_turn_offset[offsetof(struct vr_vehicle_definition, turn) == 0x308 ? 1 : -1];

static struct
{
	/* this frame's windows are the headset's */
	boolean stereo;
	short pass_of_window[MAXIMUM_WINDOWS + 1];
	real_rectangle2d eye_bounds[2];
	real_rectangle2d hud_bounds;
	/* between the eyes, looking as the head does */
	struct render_camera head_camera;

	/* the heading: the yaw the headset's forward has in the world */
	boolean heading_valid;
	real heading;
	/* ... the way the head last looked with it, and the recentres then: LOCAL
	turned under the player, who still looks the same way */
	real looked_yaw;
	/* the player is dead: the eyes are vr_death.c's */
	boolean dead;
	unsigned long looked_recentres;
	/* until a player aims (the main menu's scene, a game's first frame): the
	head's yaw as the view began, and the recentre it was taken at */
	boolean unaimed_valid;
	real unaimed_head_yaw;
	unsigned long unaimed_recentres;
	/* the yaw the game's facing was last set to, and whether the head or a
	hand set it (and which) */
	real set_yaw;
	boolean aiming;
	boolean hand_aiming;
	/* in a seat, the facing turned by the main hand's stick, the head free;
	and the seat aimed by the stick, the hand or the drive (a reticle shown) */
	boolean seat_stick;
	boolean seat_aiming;
	/* the first-person weapon's camera, behind the aiming hand, its muzzle
	in the world, and the unit holding it */
	struct render_camera weapon_camera;
	boolean weapon_in_hand;
	/* seen from a driver's or a gunner's seat: the arms from the shoulders,
	at the controllers, each hand as far on the vehicle's controls as
	seat_hold says, seat_shift from its controller */
	boolean seat_hands;
	boolean seat_held[VR_HAND_COUNT];
	real seat_hold[VR_HAND_COUNT];
	real_vector3d seat_shift[VR_HAND_COUNT];
	real_point3d muzzle;
	/* where the shot starts: the muzzle, or the last of the barrel short of
	what that is in (vr_shot.c) */
	real_point3d shot_origin;
	real_point3d other_shot_origin;
	long unit_index;
	/* the models' barrels, the next replaced */
	struct vr_weapon_fit fits[VR_WEAPON_FITS];
	short next_fit;
	/* the reticles placed this frame (vr_reticle: the weapon in hand's
	and the other hand's weapon's, and whether that one is on a target),
	and the game's crosshair is being drawn for them (vr_render_hud_begin);
	the barrel's direction in the world, as the hand holds it this frame */
	boolean reticle_placed[VR_RETICLE_COUNT];
	boolean other_reticle_aimed;
	boolean drawing_reticle;
	/* the HUD's pass draws the game's zoomed view for the scope's image */
	boolean drawing_scope;
	/* the HUD's fixed pieces alone are being drawn, for the visor, and they
	are on it: the rest of this HUD is without them */
	boolean drawing_visor;
	boolean visor_drawn;
	real_vector3d barrel;
	/* the scope's window this frame, and its field */
	boolean scope;
	rectangle2d scope_window;
	real_rectangle2d scope_bounds;
	/* ... it is for the weapon's own screen: the type of weapon last looked
	at, whether its model has one, and the node that has it, this frame; how
	far the screen is lit */
	boolean scope_on_screen;
	long scope_definition_index;
	boolean scope_has_screen, scope_node_valid;
	real_matrix4x3 scope_node;
	real scope_lit;
	/* ... and open before the eye; its lamp's glow at a hand; the
	magnification, the shot's way in metres (nothing in it: negative) and an
	enemy at its end */
	real scope_open, scope_hand, scope_magnification, scope_range;
	boolean scope_target;
	/* the weapon held to the eye (vr.scope_auto), the barrel as it pointed
	last, the hands at the scope, their fingers' tips as they were last, and
	the night vision they asked for */
	boolean scope_auto, scope_auto_sights;
	struct vr_scope scope_look;
	struct vr_sight_steady scope_steady;
	long scope_weapon_index;
	float scope_along[3];
	struct vr_scope_tap scope_tap[VR_HAND_COUNT];
	float scope_tip[VR_HAND_COUNT][3];
	struct vr_scope_night scope_night;
	int scope_hands;
	long scope_fingers_weapon;

	/* the settings, read again when they change */
	unsigned long settings_read_at;
	boolean settings_valid;
	short main_hand;
	boolean aim_with_hand;
	short seat_aim;
	boolean seat_first_person;
	boolean drive;
	boolean immersive_cinematics;
	boolean room_scale;
	boolean eye_height_player;
	boolean arms_free;
	/* the hands' gestures: a strike, a throw, the holsters (vr.gestures) */
	boolean gestures;
	/* the hands hold as hands do (vr.hands "physical", with vr.gestures) */
	boolean hands_physical;
	real vignette_strength;
	real still_strength;
	boolean still_quick;
	real aim_pitch;

	/* the hands bare: the weapon put away at a shoulder (vr_shoulders); the
	inventory's slot each shoulder keeps (VR_HAND_LEFT, VR_HAND_RIGHT), and
	the unit it is for; the main grip's presses at a shoulder taken; the
	weapon held the last frame; a weapon on the ground within each hand's
	reach (vr_grab_reach) */
	boolean bare;
	/* the rules played by (vr_rules_active), as last logged: -1 none yet */
	int rules;
	short shoulder_slot[VR_HAND_COUNT];
	long shoulder_unit;
	/* by a VR server's rules, with the hands as they hold: the weapons in
	their places (vr_places_update, vr_places.c), the unit they are of,
	whether it rode (the other hand's weapon held again on foot); the
	input's doings as last taken: the hands at a shoulder, the other hand's
	lettings go and exchanges, the switch button, the grabs; the weapon held
	the last frame; the weapon on the ground within each hand's reach, the
	nearest (vr_grab_reach; NONE: none) */
	boolean places;
	struct vr_places weapon_places;
	long places_unit;
	boolean places_rode;
	unsigned long off_releases;
	unsigned long off_exchanges;
	unsigned long weapon_switches;
	/* ... and the weapon passed from hand to hand, by which its place is
	the other hand's */
	unsigned long passes;
	unsigned long grab_requests;
	unsigned long shoulder_grabs;
	long held_weapon;
	boolean grab_reach[VR_HAND_COUNT];
	long grab_target[VR_HAND_COUNT];
	/* the vehicle's controls or seat within each hand's reach, on foot
	(vr_board_reach) */
	boolean board_reach[VR_HAND_COUNT];
	/* what each hand touches, and the way its weapon strikes
	(vr_melee_update); what the last strike touched, by which hand, and the
	strikes seen (vr_melee_latch) */
	struct vr_melee_touch touch[VR_HAND_COUNT];
	float strike_way[VR_HAND_COUNT][3];
	struct vr_melee_touch strike;
	/* the punches with each fist seen (vr_punch.c) */
	unsigned long punches[VR_HAND_COUNT];
	unsigned long strikes;
	/* the weapon on the ground each hand is over, to pull or, holding one, to
	exchange it for (vr_pull_targets; NONE: none), the seconds its trigger has
	been let be (to VR_SWAP_QUIET), and the slot that must stay in hand (NONE:
	none); a weapon pulled to a hand, flying (NONE: none), the hand, the slot
	of the one to lay down for it (NONE: none), where it left from (its world matrix), the
	seconds flown and to fly, whether the hand's grab was asked for at its
	arrival; its nodes as drawn flying, for the frame drawn
	(vr_render_node_matrices); the frame's seconds */
	long pull_target[VR_HAND_COUNT];
	real trigger_quiet[VR_HAND_COUNT];
	/* each grip as it was the frame before */
	boolean pull_closed[VR_HAND_COUNT];
	short places_forced;
	long flight_weapon;
	short flight_hand;
	short flight_lay;
	real_matrix4x3 flight_from;
	real_point3d flight_grip;
	real_vector3d flight_forward, flight_up;
	real flight_seconds;
	real flight_duration;
	boolean flight_asked;
	long flight_drawn_frame;
	short flight_node_count;
	real_matrix4x3 flight_nodes[VR_PULL_NODES];
	real period;
	/* the places' slots as last logged, and the slot readied then */
	short places_logged[VR_PLACE_COUNT];
	short places_logged_current;
	/* the grenades each hand has thrown, as last seen (vr_input.c) */
	unsigned long throws[VR_HAND_COUNT];

	/* the comfort vignette: where LOCAL's origin was in the world and the
	heading, the last frame, the runtime's recentres then, and how far it is
	closed */
	boolean vignette_valid;
	unsigned long vignette_recentres;
	real_point3d vignette_origin;
	real vignette_heading;
	real vignette;
	/* the turn of the view's own, eased as the vignette is (-1 to 1, left) */
	real vignette_turn;

	/* vr.eye_height: the unit's crouch at the last two ticks (blended as
	the drawn camera is) and the tick of the later; the head's highest
	since the runtime last recentred (LOCAL's y) and the recentres then */
	real eye_crouch[2];
	long eye_crouch_tick;
	/* ... and how much of it lowers the eyes */
	struct vr_crouch_eyes crouch_eyes;
	real standing;

	/* the body's forward this frame (the world's, level: vr_arms_body) */
	real_vector3d body_forward;

	/* this frame's heading and the controllers' grips in the world, for
	the arms (vr_arms.c) */
	real frame_heading;
	real_point3d frame_anchor;
	boolean grip_valid[VR_HAND_COUNT];
	struct render_camera grips[VR_HAND_COUNT];
	/* each hand at its grip, along where it points (vr_hand_pointing), as
	the other machines pose it (network_vr.c) */
	struct render_camera pointings[VR_HAND_COUNT];
	/* the arms are mirrored this frame (the weapon in the left hand:
	vr_arms_mirror) */
	boolean arms_mirrored;
	/* with no weapon at all, or on a seat's controls: the hands' model's
	nodes posed this frame (none: 0; vr_render_empty_hands) */
	short empty_count;
	real_matrix4x3 empty_pose[MAXIMUM_NODES_PER_ANIMATION];
	/* the other hand's grip as a weapon it holds is held (dual_wield.c):
	at the grip, along where the hand points */
	boolean off_grip_valid;
	struct render_camera off_grip;
	/* the weapon the other hand holds (dual_wield.c), posed and drawn in
	first person as the weapon in hand is (first_person_weapons.c's other
	hand's): its camera behind that hand, its muzzle and its barrel's way in
	the world, as the hand holds it this frame, and its arms mirrored (in the
	left hand) */
	boolean other_valid;
	struct render_camera other_camera;
	real_point3d other_muzzle;
	real_vector3d other_barrel;
	boolean other_arms_mirrored;
	/* the times the other hand's weapon went to the main hand, as last
	seen (vr_input.c) */
	unsigned long off_transfers;

	/* the fire origin's source is set (vr_fire_origin) */
	boolean fire_origin_set;

	/* in a seat seen from it (vr.vehicle_view "first_person"): the vehicle
	and the seat, the view's yaw from the vehicle's (the seat's own turn, less
	the head's as the player sat, and the stick's turns since), and whether
	the off stick steers it this frame */
	boolean seat_view;
	long seat_vehicle_index;
	short seat_index;
	real seat_yaw;
	/* the way the player faced in the room as they sat (LOCAL's yaw), ahead
	in the seat; the runtime's recentres then */
	real seat_ahead;
	unsigned long seat_recentres;
	boolean driving;
	/* a driver's hands on the wheel or the sticks (vr_seat_wheel_update,
	vr_wheel.c): whether they steer (vr.vehicle_steering "hands"), whether
	they do this frame, and how far */
	boolean steer_by_hands;
	boolean hands_steer;
	real hands_steer_value;
	/* there is a wheel (or sticks) before the player this frame: its frame in
	the world (vr_wheel.h's: x its forward, y its left, z its up), and what
	the hands do to it */
	boolean wheel_valid;
	boolean wheel_sticks;
	struct vr_wheel wheel;
	struct vr_wheel_result wheel_result;
	real_matrix4x3 wheel_matrix;
	/* the vehicle it is in, and what its model says of it: its node (NONE:
	it has no wheel), in that node's frame its axis and its top, how far
	along the axis its rim is and the rim's radius (world units). A Ghost's
	sticks are its hull's own (vr_sticks_place): in the vehicle's root node's
	frame the middle of each one's grip and the way up it, whether its model
	has shown them, how often it was asked, and how long the biped's hands
	have lain still on them (seconds), and where */
	long wheel_vehicle_index;
	short wheel_node;
	real_vector3d wheel_axis, wheel_top;
	real wheel_offset, wheel_radius;
	real_point3d stick_places[VR_HAND_COUNT];
	real_vector3d stick_ups[VR_HAND_COUNT];
	/* what each one is of the hull: its foot, so far down it (metres; 0: no
	piece of its own, it does not move), its corners in the root node's
	frame, and those as they are drawn, tilted with its hand */
	float stick_feet[VR_HAND_COUNT];
	real_point3d stick_corners[VR_HAND_COUNT][VR_STICK_PIECE];
	real_matrix4x3 stick_node;
	struct vr_moved_vertices stick_moved[VR_HAND_COUNT];
	unsigned long stick_serial;
	/* a Ghost driven by its sticks (vr_ghost.c): whether it is, its sight,
	how far the aiming hand has moved it since it was last given to the game,
	and the facing it was given as, from which a pad's look goes on
	(ghost_looks: the thumbstick is the pad's, the hand not on its stick);
	the eyes were not in their seat yet, last frame */
	boolean ghost_driven;
	struct vr_ghost_aim ghost;
	long ghost_vehicle_index;
	float ghost_moved[2];
	boolean ghost_looks;
	real_euler_angles2d ghost_set;
	boolean sticks_unseated;
	/* what the hands on the controls were carried by last frame: the seat's
	view and the player's body in the room */
	real wheel_seat_yaw;
	float wheel_body[3];
	boolean sticks_found;
	short sticks_asked;
	real sticks_still;
	real_point3d sticks_from[VR_HAND_COUNT];
	/* the vehicle's nodes as drawn, the wheel's turned by the hands (from the
	game's turn of it: wheel_turn), made once a frame; and whether they are
	read as the game has them (vr_render_node_matrices) */
	real wheel_turn;
	real_matrix4x3 wheel_nodes[VR_WHEEL_NODES];
	short wheel_node_count;
	long wheel_drawn_frame;
	boolean wheel_reading;
	/* a gunner's seat seen from it, aimed by the hands on the gun's handles
	(vr_turret.c): the hands that hold them (a bit for each, 0 let go), and
	whether the player's place in the room was taken again since. The
	handles are where the game seats the gunner's hands, kept in the frame
	of the gun's node once they have lain still there (seconds, and where);
	where they are seen this frame, how far each hand is from its own
	(metres), and where the gun straight ahead has them from its mount's
	axis (vr_turret.h's) */
	struct vr_turret turret;
	int turret_held;
	boolean turret_jumped;
	/* the arms' run as the body last had it on the ground */
	float run;
	boolean turret_found;
	real turret_still;
	real_point3d turret_from[VR_HAND_COUNT];
	real_point3d turret_places[VR_HAND_COUNT];
	real_point3d turret_seen[VR_HAND_COUNT];
	float turret_distance[VR_HAND_COUNT];
	float turret_handle[VR_HAND_COUNT][2];
	/* ... and the way up them and back along the gun, as it is drawn */
	real_vector3d turret_up, turret_back;
	/* the seat has a view of the game's own behind it, which the move
	stick's click switches to and from (vr_seat_view_switch); the clicks
	taken (vr_input.c's) */
	boolean seat_switch;
	unsigned long view_switches;
	/* where the weapon points in the hand or the hands that hold it */
	struct vr_held_aim held_aim;
	/* (a long weapon's stock at the shoulder: vr.stock, vr_stock.c) */
	boolean stock_on;
	/* (the game's aim aid turns the hand's shot: vr.aim_aid) */
	boolean aim_aid;
	boolean fists;
	boolean wind;
	/* (the shield felt in the hands: vr.shield_felt, vr_shield_felt.c) */
	boolean shield_feel;
	struct vr_shield_felt shield_felt;
	/* (hands and weapons that stop at what is solid: vr.solid_hands,
	vr_solid_world.c: how each is drawn away from where the player has it) */
	boolean solid_on;
	struct vr_solid_drawn solid[VR_HAND_COUNT];
	struct vr_stock stock;
	/* (a weapon's trim set with the hands: vr.trim; the free hand's grip and
	trigger are then for that, and till they are let go of; seconds unused) */
	boolean trim_on, trimming;
	struct vr_trim_hand trim_hand;
	/* ... and as it passes from one hand to the other, or is held by its
	fore-end (vr_pass.c); `weapon_left`, the hand on its handle (or last on
	it, whose arm the model's right one is) the left; `weapon_hand`, the
	hand that would hold it so by its handle; `fore`, it is held by its
	fore-end */
	struct vr_pass pass;
	int fore;
	boolean weapon_left, weapon_was_left;
	struct vr_hand weapon_hand;
	/* the eyes' place in the seat (vr_seat_eye), in its node's frame, and
	whether it is taken */
	real_point3d seat_eye;
	boolean seat_eye_valid;
	struct vr_seat_settling seat_settling;
	/* the seat's own turn from the vehicle's forward, as last seen */
	real seat_turn;
	/* a driver's seat closer to its controls (vr_seat_closer): the eyes as
	the game seats them in the vehicle's root node's frame, how far they are
	moved from there, whether that is known, and moved since the hands on
	the controls were last read */
	real_point3d seat_unmoved;
	real_vector2d seat_closer;
	boolean seat_closer_valid;
	boolean seat_moved;
	/* a tank's driver whose arm is the gun (vr_tank_update, vr_tank.c): the
	seat's yaw is the world's, not the hull's; the tank its eyes were last
	raised in (NONE: none), by how much (metres), the hatch over them (NONE:
	none) and the hull's nodes drawn without it, in the frame they are of */
	boolean seat_world;
	long tank_index;
	real tank_raise;
	short tank_hatch;
	long tank_drawn_frame;
	real_matrix4x3 tank_nodes[VR_TANK_NODES];
	/* ... and rocked back from its shot, for the eyes alone, about their place */
	long tank_rocked_frame;
	real_matrix4x3 tank_rocked[VR_TANK_NODES];
	real_point3d tank_eye;
	/* its gun (vr_tank_gun_update): the node it turns about, where it is asked
	to point and where the arm does (yaw and pitch in the hull's frame), what
	is seen and felt of it, and its two marks in the world, if they are shown */
	boolean tank_shoots; /* ... along the gun: the eyes show the world, from the seat */
	short tank_gun;
	float tank_going[2], tank_wanted[2];
	struct vr_tank_cannon tank_cannon;
	struct vr_tank_mark tank_marks[NUMBER_OF_VR_TANK_MARKS];
	real_point3d tank_marked[NUMBER_OF_VR_TANK_MARKS];
	boolean tank_marks_shown;
	/* its driver shut in (vr_hatch_frame, vr_hatch.c): the hatch, its
	button's presses taken, whether the shell round them can be drawn (it is
	kept once it is), what it shows, the eyes at rest in the root node's frame
	and that node, and the turret's nodes, the only ones drawn then, a bit
	each, in the frame they are of */
	struct vr_hatch hatch;
	unsigned long hatch_presses, hatch_recentres;
	boolean hatch_tried, hatch_fits;
	struct vr_hatch_view hatch_view;
	real_point3d tank_rest;
	real_matrix4x3 tank_root;
	unsigned long tank_turret;
	long tank_alone_frame;
	boolean casting; /* the world's shadows are being made (vr_render_shadows) */
	real_matrix4x3 tank_alone[VR_TANK_NODES];

	/* the screen in a Ghost's hood (vr.vehicle_screen, vr_screen.c): the
	vehicle's kind it was last fitted to and whether it has one, the
	vehicle it is shown in (NONE: none), the eyes' place it was fitted
	from, in its root node's frame, how far it is open, and as the picture
	being drawn sees it */
	boolean screens;
	long screen_definition_index;
	boolean screen_fits;
	long screen_vehicle_index;
	real_point3d screen_eye;
	/* (in the model, metres) */
	float screen_seat[3];
	void const *display_shader;
	real screen_open;
	boolean screen_marked;
	struct vr_screen_view screen;

	/* room scale: where the body stands in LOCAL space (x and z), what the
	player is doing (VR_ROOM_*), whether the unit walks after the head this
	frame, and the game's camera last drawn */
	boolean room_valid;
	short room_state;
	float room_body[2];
	/* ... and in a seat, the head's height as the player sat (LOCAL y), a
	lean's up and down taken from it */
	float room_body_height;
	/* (the runtime's recentres then: another takes it again) */
	unsigned long room_recentres;
	boolean room;
	/* the stick's moves are still ending (VR_ROOM_SETTLE; seconds) */
	float room_settle;
	boolean room_anchor_valid;
	real_point3d room_anchor;
	real room_coast;

	/* in a cinematic: the head's yaw as its shot began, and its camera's
	last place and yaw (to tell a cut) */
	boolean cinematic;
	real cinematic_head_yaw;
	real_point3d cinematic_position;
	real cinematic_yaw;

	/* the gestures told to the player (vr_hints.c) */
	/* the weapon's own steps are the reload by hand's (vr.reload_steps); how
	often the hands have begun one, and the trigger as it was */
	boolean reload_steps, reload_trigger;
	unsigned long reload_presses;
	/* the pump is the hand's to work (vr.pump); the presses of the reload's
	button seen, and how long since the weapon that is pumped so fired */
	boolean pump_by_hand;
	unsigned long pump_presses;
	real pump_seconds;
	short pump_frame;
	/* the whips seen of each hand (vr_input_whipped) */
	unsigned long whips[VR_HAND_COUNT];
	boolean hints_on, reload_by_hand, reload_waits, hip_holsters;
	struct vr_hints hints;
	/* the hands whose trigger was held, a frame ago */
	boolean trigger_held[VR_HAND_COUNT];
} vr_view;

static void vr_settings_read(
	void)
{
	if (vr_view.settings_valid && vr_view.settings_read_at == config_changes())
		return;
	vr_view.settings_read_at = config_changes();
	vr_view.settings_valid = TRUE;
	vr_view.aim_with_hand = strcmp(config_string("vr.aim"), "head") != 0;
	vr_view.seat_aim = !strcmp(config_string("vr.vehicle_aim"), "stick") ? _vr_seat_aim_stick :
		!strcmp(config_string("vr.vehicle_aim"), "head") ? _vr_seat_aim_head : _vr_seat_aim_hand;
	vr_view.seat_first_person = strcmp(config_string("vr.vehicle_view"), "chase") != 0;
	vr_view.drive = strcmp(config_string("vr.vehicle_steering"), "aim") != 0;
	vr_view.steer_by_hands = strcmp(config_string("vr.vehicle_steering"), "hands") == 0;
	vr_view.screens = config_boolean("vr.vehicle_screen");
	vr_view.immersive_cinematics = strcmp(config_string("vr.cinematics"), "screen") != 0;
	vr_view.room_scale = config_boolean("vr.roomscale");
	vr_view.eye_height_player = strcmp(config_string("vr.eye_height"), "player") == 0;
	vr_view.arms_free = strcmp(config_string("vr.arms"), "weapon") != 0;
	vr_view.gestures = config_boolean("vr.gestures");
	vr_view.hands_physical = strcmp(config_string("vr.hands"), "game") != 0 && vr_view.gestures;
	vr_view.hints_on = config_boolean("vr.hints");
	vr_view.reload_by_hand = config_boolean("vr.reload_gesture");
	vr_view.reload_steps = strcmp(config_string("vr.reload_steps"), "simple") != 0;
	vr_view.pump_by_hand = strcmp(config_string("vr.pump"), "auto") != 0;
	vr_view.scope_auto = strcmp(config_string("vr.scope_auto"), "off") != 0;
	vr_view.scope_auto_sights = strcmp(config_string("vr.scope_auto"), "scope") != 0;
	vr_view.reload_waits = strcmp(config_string("vr.empty_reload"), "game") != 0;
	vr_view.hip_holsters = strcmp(config_string("vr.holsters"), "hips") == 0;
	vr_view.aim_pitch = (real)config_real("vr.aim_pitch");
	vr_view.stock_on = config_boolean("vr.stock");
	vr_view.aim_aid = config_boolean("vr.aim_aid");
	vr_view.fists = config_boolean("vr.fists");
	vr_view.wind = config_boolean("vr.wind");
	vr_view.shield_feel = config_boolean("vr.shield_felt");
	vr_view.solid_on = config_boolean("vr.solid_hands");
	vr_view.trim_on = config_boolean("vr.trim");
	vr_view.aim_pitch = PIN(vr_view.aim_pitch, -45.0f, 45.0f) * (_pi / 180.0f);
	if (!(vr_view.aim_pitch == vr_view.aim_pitch))
		vr_view.aim_pitch = 0.0f;
	vr_view.vignette_strength = (real)config_real("vr.vignette");
	vr_view.vignette_strength = PIN(vr_view.vignette_strength, 0.0f, 1.0f);
	vr_view.still_strength = (real)config_real("vr.still_edges");
	vr_view.still_strength = PIN(vr_view.still_strength, 0.0f, 1.0f);
	vr_view.still_quick = !strcmp(config_string("vr.still_change"), "quick");
	if (vr_world_scale_set((float)config_real("vr.world_scale")))
	{
		/* (the seat's controls at the arms' new length, the Ghost's screen
		fitted from there; the view's jump is not the player's move) */
		vr_view.seat_closer_valid = FALSE;
		vr_view.seat_moved = TRUE;
		vr_view.screen_definition_index = NONE;
		vr_view.screen_fits = FALSE;
		vr_view.vignette_valid = FALSE;
		platform_log("vr: the world %.0f%% as large, %.4f world units a metre", vr_world_scale * 100.0f, vr_player_metre);
	}
}

static boolean vr_gunner_seat(long unit_index);
static void vr_vehicle_screen_update(void);
static void vr_hatch_frame(struct vr_frame const *frame);
static void vr_tank_rock_nodes(real_matrix4x3 *nodes, long count, real angle);

/* the hand that aims the weapon it holds: the main controller, tracked,
with vr.aim "hand", the player on foot or, in a seat seen from it with
vr.vehicle_aim "hand", holding a weapon (a passenger: not a gunner, whose
hands hold the gun's handles); else NULL */
static struct vr_hand const *vr_aiming_hand(
	struct vr_frame const *frame,
	short local_player_index)
{
	struct vr_hand const *hand;
	long unit_index;
	struct unit_datum *unit;

	vr_settings_read();
	vr_view.main_hand = vr_input_left_handed() ? VR_HAND_LEFT : VR_HAND_RIGHT;
	vr_view.fore = vr_input_fore();
	vr_view.weapon_left = (vr_view.main_hand == VR_HAND_LEFT) != (vr_view.fore != 0);
	hand = &frame->hand[vr_view.main_hand];
	if (!vr_view.aim_with_hand || !frame->controllers || !hand->tracked)
		return NULL;
	unit_index = player_get(local_player_get_player_index(local_player_index))->unit_index;
	unit = unit_index == NONE ? NULL : unit_try_and_get(unit_index);
	if (!unit)
		return NULL;
	if (unit->object.parent_object_index != NONE &&
		(!vr_view.seat_view || vr_view.seat_aim != _vr_seat_aim_hand || vr_gunner_seat(unit_index) ||
			unit->unit.current_weapon_index < 0 ||
			unit_inventory_get_weapon(unit_index, unit->unit.current_weapon_index) == NONE))
	{
		return NULL;
	}
	vr_view.unit_index = unit_index;
	return hand;
}

/* the player in a seat, its facing the main hand's stick's to turn
(vr.vehicle_aim), with controllers */
static boolean vr_seat_stick(
	struct vr_frame const *frame,
	short local_player_index)
{
	long unit_index = player_get(local_player_get_player_index(local_player_index))->unit_index;
	struct unit_datum *unit = unit_index == NONE ? NULL : unit_try_and_get(unit_index);

	vr_settings_read();
	if (vr_view.seat_aim != _vr_seat_aim_stick || !frame->controllers || !unit || unit->object.parent_object_index == NONE)
		return FALSE;
	vr_view.unit_index = unit_index;
	return TRUE;
}

/* the unit's seat: the vehicle it sits in and the seat's definition; FALSE
on foot (or carried by anything but a vehicle) */
static boolean vr_seat_of(
	long unit_index,
	long *vehicle_index,
	struct unit_seat const **seat)
{
	struct unit_datum *unit = unit_index == NONE ? NULL : unit_try_and_get(unit_index);
	struct unit_datum *vehicle;
	struct unit_definition const *definition;

	if (!unit || unit->object.parent_object_index == NONE || unit->unit.parent_seat_index < 0)
		return FALSE;
	vehicle = vehicle_try_and_get(unit->object.parent_object_index);
	if (!vehicle)
		return FALSE;
	definition = unit_definition_get(vehicle->definition_index);
	if (unit->unit.parent_seat_index >= definition->unit.seats.count)
		return FALSE;
	*vehicle_index = unit->object.parent_object_index;
	*seat = TAG_BLOCK_GET_ELEMENT(&definition->unit.seats, unit->unit.parent_seat_index, struct unit_seat);
	return TRUE;
}

/* the unit is in a gunner's seat (not a driver's: a tank's cannon, a
flier's guns) seen from it, with vr.vehicle_aim "hand": the hands hold the
gun's handles (vr_turret.c), not a weapon of their own */
static boolean vr_gunner_seat(
	long unit_index)
{
	long vehicle_index;
	struct unit_seat const *seat;

	return vr_view.seat_view && vr_view.seat_aim == _vr_seat_aim_hand &&
		vr_seat_of(unit_index, &vehicle_index, &seat) && TEST_FLAG(seat->flags, _unit_seat_gunner_bit) &&
		!TEST_FLAG(seat->flags, _unit_seat_driver_bit);
}

/* the view's heading in a seat seen from it: the vehicle's yaw, as drawn
this frame (blended between the ticks: its own yaw, taken as the game ticks,
would turn the view in 30 Hz steps against the smoothly drawn vehicle) when
`drawn`, and the seat's. Level: the vehicle's pitch and roll would tilt the
horizon (astromaddie's seat view) */
static real vr_seat_heading(
	boolean drawn)
{
	struct object_datum *vehicle = (struct object_datum *)object_try_and_get_and_verify_type(vr_view.seat_vehicle_index,
		_object_mask_vehicle);
	real_vector3d forward;
	real yaw;

	if (!vehicle)
		return vr_view.heading;
	/* (a tank's: its hull turns under the driver, toward the gun) */
	if (vr_view.seat_world)
		return vr_view.seat_yaw;
	/* (in the world: a vehicle carried, by a Pelican, has its forward its
	carrier's node's) */
	object_get_orientation(vr_view.seat_vehicle_index, &forward, NULL);
	yaw = vr_yaw_of(forward.n, 0.0f);
	if (drawn)
	{
		real_matrix4x3 const *blended = render_interpolation_object_node_matrices(vr_view.seat_vehicle_index);
		real_matrix4x3 const *ticked = (real_matrix4x3 const *)object_header_block_get(vr_view.seat_vehicle_index,
			&vehicle->object.node_matrices);

		/* (the root node's turn from the tick to the frame: whichever way the
		node faces in the vehicle cancels out) */
		if (blended && ticked)
			yaw += vr_wrap_angle(vr_yaw_of(blended[0].forward.n, 0.0f) - vr_yaw_of(ticked[0].forward.n, 0.0f));
	}
	return vr_wrap_angle(yaw + vr_view.seat_yaw);
}

/* a head that sits down is where it will sit once it has kept still for this
long, or in any case after this (ticks; within, metres) */
#define VR_SEAT_EYE_STILL 6
#define VR_SEAT_EYE_MOST 30
#define VR_SEAT_EYE_MOVED 0.01f

/* the head at `place` in its seat at the game's `tick`: whether it sits as it
will. Not as soon as nothing seats it any more: a seat with no animation of
getting in, a map's own often, has the unit as it stood outside, metres away,
till the game next poses it, and one posed on is blended there for a while */
static boolean vr_seat_settles(
	struct vr_seat_settling *settling,
	real_point3d const *place,
	boolean entering,
	long tick)
{
	if (entering || !settling->begun)
	{
		settling->begun = TRUE;
		settling->from = *place;
		settling->still = settling->sat = tick;
		return FALSE;
	}
	if (distance3d(place, &settling->from) > VR_SEAT_EYE_MOVED * VR_UNITS_PER_METRE)
	{
		settling->from = *place;
		settling->still = tick;
	}
	return tick - settling->still >= VR_SEAT_EYE_STILL || tick - settling->sat >= VR_SEAT_EYE_MOST;
}

/* where the eyes are in a seat seen from it: the seated unit's head as it
sat down (its entry animation over), held there in the frame of its seat's
node turned about the vehicle's up alone. Not the head as drawn, whose
animations carry the eyes about while the player's head is still: a
gunner's with the gun's elevation (the eyes sinking as the gun aims up,
its breech rising into them), a Ghost's driver's leaning into a turn and
bowing as the facing pitches with the head. A gunner whose hands hold the
gun stands behind it as the view turns, not as the gun does: its small
turns in their hands move no eyes. A driver sits closer to the controls
than the game's (vr_seat_closer). FALSE: no head to take it from */
static boolean vr_seat_eye(
	real_point3d *eye)
{
	long vehicle_index;
	struct unit_seat const *seat;
	struct unit_datum *unit = unit_try_and_get(vr_view.unit_index);
	struct object_marker head, marker;
	real_matrix4x3 const *root, *node;
	real_point3d origin, place;
	real_vector3d forward;
	real yaw, cosine, sine;
	short node_index = 0;

	if (!unit || !vr_seat_of(vr_view.unit_index, &vehicle_index, &seat) ||
		object_get_marker_by_name(vr_view.unit_index, "head", &head, 1) <= 0)
	{
		return FALSE;
	}
	if (object_get_marker_by_name(vehicle_index, seat->marker_name, &marker, 1) > 0)
		node_index = marker.node_index;
	/* (the seat's node in the vehicle's root node's frame: its origin, and
	its turn about the up) */
	root = object_get_node_matrix(vehicle_index, 0);
	node = object_get_node_matrix(vehicle_index, node_index);
	matrix4x3_inverse_transform_point(root, &node->position, &origin);
	matrix4x3_inverse_transform_normal(root, &node->forward, &forward);
	yaw = forward.i * forward.i + forward.j * forward.j > 1e-6f ? (real)atan2(forward.j, forward.i) : 0.0f;
	cosine = (real)cos(yaw);
	sine = (real)sin(yaw);
	if (!vr_view.seat_eye_valid || unit->unit.animation.state == _unit_state_entering_seat)
	{
		matrix4x3_inverse_transform_point(root, &head.matrix.position, &place);
		place.x -= origin.x;
		place.y -= origin.y;
		vr_view.seat_eye.x = place.x * cosine + place.y * sine;
		vr_view.seat_eye.y = place.y * cosine - place.x * sine;
		vr_view.seat_eye.z = place.z - origin.z;
		vr_view.seat_eye_valid = vr_seat_settles(&vr_view.seat_settling, &vr_view.seat_eye,
			unit->unit.animation.state == _unit_state_entering_seat, game_time_get());
	}
	/* (not one whose seat is the vehicle's own node, a map's dropship's: no gun
	turns it, and the eyes went metres round the vehicle's middle) */
	if (node_index && vr_gunner_seat(vr_view.unit_index))
	{
		real_vector3d ahead;

		yaw = vr_seat_heading(TRUE) + vr_view.seat_ahead;
		ahead.i = (real)cos(yaw);
		ahead.j = (real)sin(yaw);
		ahead.k = 0.0f;
		matrix4x3_inverse_transform_normal(root, &ahead, &forward);
		yaw = (real)atan2(forward.j, forward.i);
		cosine = (real)cos(yaw);
		sine = (real)sin(yaw);
	}
	place.x = origin.x + vr_view.seat_eye.x * cosine - vr_view.seat_eye.y * sine;
	place.y = origin.y + vr_view.seat_eye.x * sine + vr_view.seat_eye.y * cosine;
	place.z = origin.z + vr_view.seat_eye.z;
	vr_view.seat_unmoved = place;
	place.x += vr_view.seat_closer.i;
	place.y += vr_view.seat_closer.j;
	if (vr_view.tank_index == vehicle_index)
	{
		place.x -= vr_tank_back(vr_view.tank_raise) * VR_UNITS_PER_METRE;
		place.z += (vr_view.tank_raise - (vr_view.hatch.shut ? VR_HATCH_DOWN : 0.0f)) * VR_UNITS_PER_METRE;
		vr_view.tank_rest = place;
		vr_view.tank_root = *root;
	}
	matrix4x3_transform_point(root, &place, eye);
	return TRUE;
}

int vr_render_seat_view(
	short local_player_index)
{
	long vehicle_index;
	struct unit_seat const *seat;

	if (!vr_active() || local_player_index != local_player_get_next(NONE) || cinematic_in_progress())
		return FALSE;
	vr_settings_read();
	return vr_view.seat_first_person &&
		vr_seat_of(player_control_get_unit_index(local_player_index), &vehicle_index, &seat);
}

/* following_camera_update: the headset's player's camera behind a vehicle
is level. The eyes pitch with the head; a camera pitched with the facing
(the head's pitch, driving: vr_drive_facing) went up and down round the
vehicle as the head nodded, a tick or two after it. For the local view
only: the shots' deterministic camera is the unit's aim
(following_camera_deterministic) */
int vr_render_steady(
	void)
{
	return vr_frame_get()->stereo && (!cinematic_in_progress() || vr_view.immersive_cinematics);
}

int vr_render_chase_level(
	short local_player_index)
{
	return vr_active() && local_player_index == local_player_get_next(NONE) && !cinematic_in_progress();
}

/* as the game takes the player's input: in a seat with a view of the
game's own behind it (the seat's third-person camera, or the passenger
camera: passenger_camera.c), a click of the move stick (vr_input.c)
switches between the seat's view and that one. vr.vehicle_view is written,
as the settings' screen writes it, so that it holds for the next seat and
the next start; the eyes blink, and the director cuts between the cameras
(director_choose_game_perspective) */
static void vr_seat_view_switch(
	short local_player_index)
{
	long unit_index = player_control_get_unit_index(local_player_index);
	long vehicle_index;
	struct unit_seat const *seat;
	unsigned long switches = vr_input_view_switches();
	boolean seated = vr_seat_of(unit_index, &vehicle_index, &seat);

	/* (the seated unit, for the drive's facing seen from either view) */
	if (seated)
		vr_view.unit_index = unit_index;
	vr_view.seat_switch = seated &&
		(TEST_FLAG(seat->flags, _unit_seat_third_person_camera_bit) || passenger_camera_enabled(local_player_index));
	/* (a click taken as the seat was left is dropped) */
	if (switches == vr_view.view_switches)
		return;
	vr_view.view_switches = switches;
	if (!vr_view.seat_switch)
		return;
	vr_settings_read();
	if (!config_write("vr.vehicle_view", vr_view.seat_first_person ? "chase" : "first_person"))
		platform_log("vr: vr.vehicle_view set for now, not written to config.toml");
	vr_blink(VR_SEAT_BLINK);
	platform_log("vr: vehicle %lx's seat %d seen %s (the move stick's click)", vehicle_index,
		(int)unit_get(unit_index)->unit.parent_seat_index, vr_view.seat_first_person ? "from behind" : "from it");
}

/* as the game takes the player's input: whether the seat is seen from it
(the director's camera the first person's there), and if so its heading.
Getting in, the seat's forward is put ahead of the head, with a blink;
getting out, the heading on foot goes on from the seat's, so that the view
does not jump */
static boolean vr_seat_view_update(
	short local_player_index,
	float const head_forward[3],
	real facing_yaw,
	real stick_turn)
{
	long unit_index = player_control_get_unit_index(local_player_index);
	long vehicle_index;
	struct unit_seat const *seat;
	struct unit_datum *unit;
	real_vector3d seat_forward, vehicle_forward;
	real seat_turn;
	boolean sat;

	if (!vr_render_seat_view(local_player_index) ||
		director_get_perspective(local_player_index) != _director_perspective_first_person ||
		!vr_seat_of(unit_index, &vehicle_index, &seat))
	{
		if (vr_view.seat_view)
		{
			vr_view.heading = vr_seat_heading(FALSE);
			vr_view.heading_valid = TRUE;
			vr_view.set_yaw = facing_yaw;
			vr_blink(VR_SEAT_BLINK);
		}
		vr_view.seat_view = FALSE;
		return FALSE;
	}
	unit = unit_get(unit_index);
	/* (the seated unit's forward is its seat's node's: the world's taken) */
	object_get_orientation(unit_index, &seat_forward, NULL);
	object_get_orientation(vehicle_index, &vehicle_forward, NULL);
	seat_turn = vr_wrap_angle(vr_yaw_of(seat_forward.n, 0.0f) - vr_yaw_of(vehicle_forward.n, 0.0f));
	sat = !vr_view.seat_view || vehicle_index != vr_view.seat_vehicle_index ||
		unit->unit.parent_seat_index != vr_view.seat_index;
	/* (recentred in the seat, the player faces ahead in it again) */
	if (sat || vr_view.seat_recentres != vr_frame_get()->recentres)
	{
		vr_view.seat_vehicle_index = vehicle_index;
		vr_view.seat_index = unit->unit.parent_seat_index;
		vr_view.seat_recentres = vr_frame_get()->recentres;
		vr_view.turret.yaw = vr_view.turret.middle = vr_view.turret.rate = 0.0f;
		vr_view.turret_jumped = TRUE;
		if (sat)
		{
			memset(&vr_view.turret, 0, sizeof(vr_view.turret));
			vr_view.turret_held = 0;
			vr_view.turret_found = FALSE;
			vr_view.turret_still = 0.0f;
			vr_view.turret_distance[VR_HAND_LEFT] = vr_view.turret_distance[VR_HAND_RIGHT] = VR_TURRET_AWAY;
			vr_view.seat_eye_valid = FALSE;
			memset(&vr_view.seat_settling, 0, sizeof(vr_view.seat_settling));
			vr_view.seat_closer.i = vr_view.seat_closer.j = 0.0f;
			vr_view.seat_closer_valid = FALSE;
			vr_view.tank_index = NONE;
			vr_view.ghost_vehicle_index = NONE;
			memset(&vr_view.hatch, 0, sizeof(vr_view.hatch));
		}
		vr_view.seat_world = FALSE;
		vr_view.seat_ahead = vr_yaw_of(head_forward, 0.0f);
		vr_view.seat_yaw = vr_wrap_angle(seat_turn - vr_view.seat_ahead);
		vr_blink(VR_SEAT_BLINK);
		platform_log("vr: seated in vehicle %lx's seat %d, seen from it: the seat %.0f degrees from the vehicle's "
			"forward", vehicle_index, (int)vr_view.seat_index, (double)(seat_turn * 57.2958f));
	}
	else if (!vr_view.seat_eye_valid)
	{
		/* (till it sits as it will, vr_seat_settles, it may face as it stood
		outside: the view goes round with it as it is seated) */
		vr_view.seat_yaw = vr_wrap_angle(vr_view.seat_yaw + seat_turn - vr_view.seat_turn);
	}
	vr_view.seat_turn = seat_turn;
	/* (a tank whose gun the arm is: carried round by the hull, which turns
	toward the gun, the arm would never point where it did, and the tank
	turn for ever) */
	{
		boolean held = vr_view.seat_aim == _vr_seat_aim_hand && vr_frame_get()->controllers &&
			TEST_FLAG(seat->flags, _unit_seat_driver_bit) &&
			((struct vr_vehicle_definition const *)tag_get(VEHICLE_DEFINITION_TAG,
				vehicle_datum_get(vehicle_index)->definition_index))->type == _vr_vehicle_human_tank;

		if (held != vr_view.seat_world)
		{
			real heading = vr_seat_heading(FALSE);

			vr_view.seat_world = held;
			if (!held)
				heading -= vr_seat_heading(FALSE) - vr_view.seat_yaw;
			vr_view.seat_yaw = vr_wrap_angle(heading);
		}
	}
	vr_view.seat_yaw = vr_wrap_angle(vr_view.seat_yaw + stick_turn);
	vr_view.seat_view = TRUE;
	vr_view.unit_index = unit_index;
	return TRUE;
}

static boolean vr_seat_hand_place(long unit_index, short hand, real_point3d *place);

/* the vehicle's wheel, as its model has it (vr_view.wheel_node, NONE without
one), found as the player sits down: a Warthog's "frame steering wheel". Its
axis is the node's that faces the driver; its rim is where its vertices
furthest from that axis are, in the middle of their tube */
static void vr_wheel_learn(
	long vehicle_index)
{
	struct object_datum *object = object_get(vehicle_index);
	struct object_mesh const *mesh;
	struct model const *model;
	real_matrix4x3 const *inverse;
	real_vector3d const back = { -1.0f, 0.0f, 0.0f }, up = { 0.0f, 0.0f, 1.0f };
	real_vector3d toward;
	real outer = 0.0f, least = 0.0f, most = 0.0f, front = 0.0f, rear = 0.0f, along;
	long index, model_index = object_definition_get(object->definition_index)->object.model.index;
	short node, axis, pass;
	boolean found = FALSE;

	vr_view.wheel_vehicle_index = vehicle_index;
	vr_view.wheel_node = NONE;
	model = model_index == NONE ? NULL : model_definition_get(model_index);
	mesh = model ? object_mesh_get(vehicle_index) : NULL;
	if (!mesh)
		return;
	for (node = 0; node < model->nodes.count && node < mesh->node_count; node++)
	{
		if (strstr(TAG_BLOCK_GET_ELEMENT(&model->nodes, node, struct model_node)->name, "steering"))
			break;
	}
	if (node >= model->nodes.count || node >= mesh->node_count)
		return;
	inverse = &mesh->inverse[node];
	matrix4x3_transform_normal(inverse, &back, &toward);
	/* (exactly the node's own axis, if one is near enough: the one it turns
	about) */
	for (axis = 0; axis < 3; axis++)
	{
		if (fabs(toward.n[axis]) > 0.8f)
		{
			real sign = toward.n[axis] < 0.0f ? -1.0f : 1.0f;

			toward = *global_zero_vector3d;
			toward.n[axis] = sign;
			break;
		}
	}
	if (!normalize3d(&toward))
		return;
	vr_view.wheel_axis = toward;
	matrix4x3_transform_normal(inverse, &up, &vr_view.wheel_top);
	along = dot_product3d(&vr_view.wheel_top, &toward);
	point_from_line3d((real_point3d *)&vr_view.wheel_top, &toward, -along, (real_point3d *)&vr_view.wheel_top);
	if (!normalize3d(&vr_view.wheel_top))
		return;
	for (pass = 0; pass < 2; pass++)
	{
		for (index = 0; index < mesh->vertex_count; index++)
		{
			struct object_mesh_vertex const *vertex = &mesh->vertices[index];
			real_point3d place;
			real out;

			if (vertex->nodes[0] != node || vertex->weight < 16384)
				continue;
			matrix4x3_transform_point(inverse, &vertex->position, &place);
			along = place.x * toward.i + place.y * toward.j + place.z * toward.k;
			out = place.x * place.x + place.y * place.y + place.z * place.z - along * along;
			out = out > 0.0f ? (real)sqrt(out) : 0.0f;
			if (!pass)
			{
				outer = MAX(outer, out);
				continue;
			}
			if (out < outer * 0.85f)
				continue;
			least = found ? MIN(least, out) : out;
			most = found ? MAX(most, out) : out;
			rear = found ? MIN(rear, along) : along;
			front = found ? MAX(front, along) : along;
			found = TRUE;
		}
	}
	vr_view.wheel_radius = (least + most) * 0.5f;
	vr_view.wheel_offset = (rear + front) * 0.5f;
	/* (a wheel a person can hold: 16 cm to 1 m across) */
	if (!found || !(vr_view.wheel_radius > 0.08f * VR_UNITS_PER_METRE) ||
		!(vr_view.wheel_radius < 0.5f * VR_UNITS_PER_METRE))
	{
		return;
	}
	vr_view.wheel_node = node;
	platform_log("vr: the vehicle's wheel is %.0f cm across", vr_view.wheel_radius * 200.0f / VR_UNITS_PER_METRE);
}

/* the wheel's frame this frame, as the vehicle is drawn, and how far the
game has turned it (radians, to the left) */
static real vr_wheel_place(
	long vehicle_index)
{
	real_matrix4x3 const *nodes, *node;
	real_matrix4x3 *matrix = &vr_view.wheel_matrix;
	real_vector3d top;
	real along;

	vr_view.wheel_reading = TRUE;
	nodes = object_get_node_matrices(vehicle_index);
	vr_view.wheel_reading = FALSE;
	node = &nodes[vr_view.wheel_node];
	matrix->scale = 1.0f;
	matrix4x3_transform_normal(node, &vr_view.wheel_axis, &matrix->up);
	normalize3d(&matrix->up);
	along = dot_product3d(&nodes[0].up, &matrix->up);
	matrix->left.i = nodes[0].up.i - matrix->up.i * along;
	matrix->left.j = nodes[0].up.j - matrix->up.j * along;
	matrix->left.k = nodes[0].up.k - matrix->up.k * along;
	normalize3d(&matrix->left);
	cross_product3d(&matrix->left, &matrix->up, &matrix->forward);
	point_from_line3d(&node->position, &matrix->up, vr_view.wheel_offset * node->scale, &matrix->position);
	matrix4x3_transform_normal(node, &vr_view.wheel_top, &top);
	return (real)atan2(-dot_product3d(&top, &matrix->forward), dot_product3d(&top, &matrix->left));
}

/* the middle of a stick's grip at a height, all in the vehicle's root
node's frame, near `palm`, the game's hand on it (vr_stick_grip, of the
lines its hull has there); FALSE: nothing that a hand could close about */
static boolean vr_stick_section(
	struct object_mesh const *mesh,
	real_point3d const *palm,
	real height,
	real_point3d *middle)
{
	float lines[VR_STICK_LINES][2][2], grip[2];
	long triangle;
	short count = 0, corner, ends;

	for (triangle = 0; triangle < mesh->triangle_count && count < VR_STICK_LINES; triangle++)
	{
		real_point3d corners[3];

		for (corner = 0; corner < 3; corner++)
		{
			struct object_mesh_vertex const *vertex = &mesh->vertices[mesh->triangles[triangle][corner]];

			if (vertex->nodes[0] != 0)
				break;
			matrix4x3_transform_point(&mesh->inverse[0], &vertex->position, &corners[corner]);
		}
		if (corner < 3)
			continue;
		for (corner = 0, ends = 0; corner < 3; corner++)
		{
			real_point3d const *from = &corners[corner], *to = &corners[(corner + 1) % 3];
			real part;

			if ((from->z > height) == (to->z > height))
				continue;
			part = (height - from->z) / (to->z - from->z);
			lines[count][ends][0] = (from->x + (to->x - from->x) * part - palm->x) / VR_UNITS_PER_METRE;
			lines[count][ends][1] = (from->y + (to->y - from->y) * part - palm->y) / VR_UNITS_PER_METRE;
			ends++;
		}
		/* (none that passes by) */
		if (ends == 2 && MIN(fabs(lines[count][0][0]), fabs(lines[count][1][0])) < VR_STICK_AROUND &&
			MIN(fabs(lines[count][0][1]), fabs(lines[count][1][1])) < VR_STICK_AROUND)
		{
			count++;
		}
	}
	if (!vr_stick_grip(lines, count, grip))
		return FALSE;
	middle->x = palm->x + grip[0] * VR_UNITS_PER_METRE;
	middle->y = palm->y + grip[1] * VR_UNITS_PER_METRE;
	middle->z = height;
	return TRUE;
}

/* a stick's own corners of the hull (vr_stick_piece), to be tilted with the
hand that holds it: those of one vertex buffer, as the game has it */
static void vr_stick_corners(
	struct object_mesh const *mesh,
	short hand)
{
	static unsigned char piece[OBJECT_MESH_MAXIMUM_VERTICES];
	struct vr_moved_vertices *moved = &vr_view.stick_moved[hand];
	real_point3d grip;
	real_vector3d up;
	short part;
	long index;
	int count;

	moved->moved = 0;
	vr_view.stick_feet[hand] = 0.0f;
	/* (the mesh is in the model's space, the stick in its root node's) */
	matrix4x3_inverse_transform_point(&mesh->inverse[0], &vr_view.stick_places[hand], &grip);
	matrix4x3_inverse_transform_normal(&mesh->inverse[0], &vr_view.stick_ups[hand], &up);
	count = vr_stick_piece(&mesh->vertices[0].position, sizeof(mesh->vertices[0]), mesh->vertex_count, mesh->triangles,
		mesh->triangle_count, VR_UNITS_PER_METRE, grip.n, up.n, piece, &vr_view.stick_feet[hand]);
	for (part = 0; count && part < mesh->part_count; part++)
	{
		struct object_mesh_part const *vertices = &mesh->parts[part];

		moved->moved = 0;
		for (index = 0; index < vertices->vertex_count; index++)
		{
			struct object_mesh_vertex const *vertex = &mesh->vertices[vertices->first_vertex + index];

			if (!piece[vertices->first_vertex + index] || vertex->nodes[0] != 0)
				continue;
			matrix4x3_transform_point(&mesh->inverse[0], &vertex->position,
				&vr_view.stick_corners[hand][moved->moved]);
			moved->which[moved->moved++] = (unsigned short)index;
		}
		if (moved->moved == count)
		{
			moved->data = vertices->data;
			moved->stride = vertices->stride;
			moved->count = vertices->vertex_count;
			vr_view.stick_node = mesh->inverse[0];
			return;
		}
	}
	moved->moved = 0;
	vr_view.stick_feet[hand] = 0.0f;
}

/* the sticks' corners where the hands have tilted them (vr_wheel.c), for the
hull as this player's eyes see it */
static void vr_sticks_tilted(
	struct vr_wheel_controls const *controls)
{
	short hand;
	int index;

	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		struct vr_moved_vertices *moved = &vr_view.stick_moved[hand];
		real_point3d foot;

		point_from_line3d(&vr_view.stick_places[hand], &vr_view.stick_ups[hand],
			-vr_view.stick_feet[hand] * VR_UNITS_PER_METRE, &foot);
		for (index = 0; index < moved->moved; index++)
		{
			real_vector3d from;
			real_point3d place;
			float arm[3], turned[3];

			/* (the sticks' frame: x to the right, y ahead, z up) */
			vector_from_points3d(&foot, &vr_view.stick_corners[hand][index], &from);
			arm[0] = -from.j;
			arm[1] = from.i;
			arm[2] = from.k;
			vr_stick_turn(vr_view.wheel_result.hand[hand].tilt, controls->stick[hand].thumb, arm, turned);
			place.x = foot.x + turned[1];
			place.y = foot.y - turned[0];
			place.z = foot.z + turned[2];
			matrix4x3_inverse_transform_point(&vr_view.stick_node, &place, (real_point3d *)moved->places[index]);
		}
	}
	vr_view.stick_serial++;
}

/* a Ghost's two sticks this frame: found once in its hull where the game
seats its driver's hands (once they lie still: climbing in, they pass over
the sticks' heads), and with none
there, those hands themselves, thumbs up, as they were before one took hold
(the game leans the driver as it turns); FALSE without either */
static boolean vr_sticks_place(
	long vehicle_index,
	struct vr_wheel_controls *controls)
{
	real_matrix4x3 const *root = object_get_node_matrix(vehicle_index, 0);
	real_matrix4x3 *matrix = &vr_view.wheel_matrix;
	real_point3d middle;
	short hand;

	if (!vr_view.sticks_found && !vr_view.wheel_result.held)
	{
		struct object_mesh const *mesh;
		real_point3d places[VR_HAND_COUNT];
		real_vector3d ups[VR_HAND_COUNT];
		real moved = 0.0f;
		short found = 0;

		for (hand = 0; hand < VR_HAND_COUNT; hand++)
		{
			if (!vr_seat_hand_place(vr_view.unit_index, hand, &places[hand]))
				return FALSE;
			matrix4x3_inverse_transform_point(root, &places[hand], &places[hand]);
			moved = MAX(moved, (real)distance3d(&places[hand], &vr_view.sticks_from[hand]));
			vr_view.stick_places[hand] = places[hand];
			vr_view.stick_ups[hand] = *global_up3d;
		}
		if (moved < VR_STICK_MOVED * VR_UNITS_PER_METRE)
		{
			vr_view.sticks_still += vr_frame_get()->display_period;
		}
		else
		{
			vr_view.sticks_still = 0.0f;
			memcpy(vr_view.sticks_from, vr_view.stick_places, sizeof(vr_view.sticks_from));
		}
		mesh = vr_view.sticks_still >= VR_STICK_SETTLED && vr_view.sticks_asked < VR_STICK_ASKED ?
			object_mesh_get(vehicle_index) : NULL;
		vr_view.sticks_asked += mesh != NULL;
		for (hand = 0; hand < VR_HAND_COUNT; hand++)
		{
			real_point3d palm = vr_view.stick_places[hand], over, under;

			if (!mesh || !vr_stick_section(mesh, &palm, palm.z + VR_STICK_HALF * VR_UNITS_PER_METRE, &over) ||
				!vr_stick_section(mesh, &palm, palm.z - VR_STICK_HALF * VR_UNITS_PER_METRE, &under))
			{
				continue;
			}
			vector_from_points3d(&under, &over, &ups[hand]);
			point_from_line3d(&under, &ups[hand], 0.5f, &places[hand]);
			found += normalize3d(&ups[hand]) != 0.0f;
		}
		if (found == VR_HAND_COUNT)
		{
			memcpy(vr_view.stick_places, places, sizeof(places));
			memcpy(vr_view.stick_ups, ups, sizeof(ups));
			vr_view.sticks_found = TRUE;
			for (hand = 0; hand < VR_HAND_COUNT; hand++)
				vr_stick_corners(mesh, hand);
			platform_log("vr: the vehicle's sticks are %.0f cm apart, leaning %.0f degrees back, %s",
				(real)distance3d(&places[VR_HAND_LEFT], &places[VR_HAND_RIGHT]) * 100.0f / VR_UNITS_PER_METRE,
				(real)atan2(-ups[VR_HAND_RIGHT].i, ups[VR_HAND_RIGHT].k) * 180.0f / _pi,
				vr_view.stick_moved[VR_HAND_LEFT].moved && vr_view.stick_moved[VR_HAND_RIGHT].moved ?
				"and tilt with the hands" : "and stand still");
		}
	}
	middle.x = (vr_view.stick_places[VR_HAND_LEFT].x + vr_view.stick_places[VR_HAND_RIGHT].x) * 0.5f;
	middle.y = (vr_view.stick_places[VR_HAND_LEFT].y + vr_view.stick_places[VR_HAND_RIGHT].y) * 0.5f;
	middle.z = (vr_view.stick_places[VR_HAND_LEFT].z + vr_view.stick_places[VR_HAND_RIGHT].z) * 0.5f;
	matrix->scale = 1.0f;
	matrix->forward.i = -root->left.i;
	matrix->forward.j = -root->left.j;
	matrix->forward.k = -root->left.k;
	matrix->left = root->forward;
	matrix->up = root->up;
	matrix4x3_transform_point(root, &middle, &matrix->position);
	controls->sticks = TRUE;
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		real_point3d const *place = &vr_view.stick_places[hand];
		real_vector3d const *up = &vr_view.stick_ups[hand];

		controls->stick[hand].place[0] = (middle.y - place->y) / vr_player_metre;
		controls->stick[hand].place[1] = (place->x - middle.x) / vr_player_metre;
		controls->stick[hand].place[2] = (place->z - middle.z) / vr_player_metre;
		controls->stick[hand].thumb[0] = -up->j;
		controls->stick[hand].thumb[1] = up->i;
		controls->stick[hand].thumb[2] = up->k;
		controls->stick[hand].foot = vr_view.sticks_found ? vr_view.stick_feet[hand] * vr_world_scale : 0.0f;
	}
	return TRUE;
}

/* `vector`, level and turned with the vehicle's yaw, as the vehicle's root
node pitches and rolls it too */
static void vr_carried_by(
	real_matrix4x3 const *root,
	real yaw,
	real_vector3d const *vector,
	real_vector3d *result)
{
	real cosine = (real)cos(yaw), sine = (real)sin(yaw);
	real_vector3d level;

	level.i = vector->i * cosine + vector->j * sine;
	level.j = vector->j * cosine - vector->i * sine;
	level.k = vector->k;
	matrix4x3_transform_normal(root, &level, result);
}

/* a driver's seat moved so that its controls are at arm's length, straight
before the player: the game seats its driver by an animation whose arms are
longer than a person's reach, its head leaning to a side. Once, the eyes
blinking, as the controls' place is known: `side` metres to each side of
their middle, the wheel's frame's origin, the hands take them */
static void vr_seat_closer(
	real_matrix4x3 const *root,
	real side)
{
	real_point3d controls;
	real drop, ahead;

	if (vr_view.seat_closer_valid || !vr_view.seat_eye_valid)
		return;
	matrix4x3_inverse_transform_point(root, &vr_view.wheel_matrix.position, &controls);
	drop = (vr_view.seat_unmoved.z - controls.z) / vr_player_metre - VR_SEAT_SHOULDER_DROP;
	side -= VR_SEAT_SHOULDER_SIDE;
	ahead = VR_SEAT_REACH * VR_SEAT_REACH - drop * drop - side * side;
	ahead = (real)sqrt(MAX(ahead, 0.0f));
	/* (no further than the vehicle has room for: its own lengths) */
	vr_view.seat_closer.i = PIN((controls.x - vr_view.seat_unmoved.x) / vr_player_metre - ahead, 0.0f,
		VR_SEAT_CLOSER * vr_world_scale) * vr_player_metre;
	vr_view.seat_closer.j = PIN((controls.y - vr_view.seat_unmoved.y) / vr_player_metre,
		-VR_SEAT_ASIDE * vr_world_scale, VR_SEAT_ASIDE * vr_world_scale) * vr_player_metre;
	vr_view.seat_closer_valid = TRUE;
	vr_view.seat_moved = TRUE;
	vr_blink(VR_SEAT_BLINK);
	platform_log("vr: the seat %.0f cm closer to its controls and %.0f cm to the left: they are %.0f cm ahead of the eyes, "
		"%.0f cm below", vr_view.seat_closer.i * 100.0f / vr_player_metre,
		vr_view.seat_closer.j * 100.0f / vr_player_metre,
		(controls.x - vr_view.seat_unmoved.x - vr_view.seat_closer.i) * 100.0f / vr_player_metre,
		(vr_view.seat_unmoved.z - controls.z) * 100.0f / vr_player_metre);
}

/* ... a Ghost's, under its hood: once, as the player sits, whether its
sticks are known yet or held already; on the model's middle */
static void vr_seat_closer_hood(
	void)
{
	if (vr_view.seat_closer_valid || !vr_view.seat_eye_valid)
		return;
	vr_view.seat_closer.i = VR_SEAT_HOOD_CLOSER * VR_UNITS_PER_METRE;
	vr_view.seat_closer.j = PIN(-vr_view.seat_unmoved.y / VR_UNITS_PER_METRE, -VR_SEAT_ASIDE, VR_SEAT_ASIDE) *
		VR_UNITS_PER_METRE;
	vr_view.seat_closer_valid = TRUE;
	vr_view.seat_moved = TRUE;
	vr_blink(VR_SEAT_BLINK);
	platform_log("vr: the seat %.0f cm closer to its hood and %.0f cm to the left", VR_SEAT_HOOD_CLOSER * 100.0f,
		vr_view.seat_closer.j * 100.0f / VR_UNITS_PER_METRE);
}

/* a driver's hands on the wheel (a Warthog's) or the sticks (a Ghost's)
before them, once a frame: vr_wheel.c's in the wheel's frame. Steering by
vr.vehicle_steering "hands"; by the others the hands hold it as it turns.
FALSE: neither before the player */
static boolean vr_seat_wheel_update(
	long vehicle_index,
	struct unit_seat const *seat)
{
	struct vr_frame const *frame = vr_frame_get();
	struct vr_vehicle_definition const *definition;
	struct vr_wheel_controls controls;
	real_matrix4x3 const *root;
	real yaw;
	short hand;
	int held;

	vr_view.wheel_valid = FALSE;
	vr_view.hands_steer = FALSE;
	vr_grips_kept(0);
	if (!vr_view.seat_hands || !TEST_FLAG(seat->flags, _unit_seat_driver_bit) ||
		TEST_FLAG(seat->flags, _unit_seat_invisible_bit))
	{
		vr_view.wheel_vehicle_index = NONE;
		return FALSE;
	}
	if (vr_view.wheel_vehicle_index != vehicle_index)
	{
		memset(&vr_view.wheel, 0, sizeof(vr_view.wheel));
		memset(&vr_view.wheel_result, 0, sizeof(vr_view.wheel_result));
		vr_view.sticks_found = FALSE;
		vr_view.stick_moved[VR_HAND_LEFT].moved = vr_view.stick_moved[VR_HAND_RIGHT].moved = 0;
		vr_view.sticks_asked = 0;
		vr_view.sticks_still = 0.0f;
		vr_wheel_learn(vehicle_index);
	}
	definition = (struct vr_vehicle_definition const *)tag_get(VEHICLE_DEFINITION_TAG,
		vehicle_datum_get(vehicle_index)->definition_index);
	memset(&controls, 0, sizeof(controls));
	/* (a map's own may have one on what glides as a Ghost: its wheel, not
	sticks sought where the driver's hands lie) */
	if ((definition->type == _vr_vehicle_human_jeep || definition->type == _vr_vehicle_alien_scout) &&
		vr_view.wheel_node != NONE)
	{
		controls.turned = vr_wheel_place(vehicle_index);
	}
	else if (definition->type != _vr_vehicle_alien_scout)
		return FALSE;
	else if (!vr_sticks_place(vehicle_index, &controls))
	{
		vr_seat_closer_hood();
		return FALSE;
	}
	controls.radius = vr_view.wheel_radius / vr_player_metre;
	controls.lock = !vr_view.steer_by_hands ? 0.0f :
		VR_STEER_WHEEL_LOCK * (_pi / 180.0f);
	controls.still = VR_STEER_STILL * (_pi / 180.0f);
	controls.toggle = config_boolean("vr.grip_toggle");
	controls.seconds = frame->display_period;
	controls.mover = vr_input_move_hand();
	/* (a turn of the view by the thumbstick, or a recentring, takes the hands
	round with it: they have pushed nothing) */
	controls.jumped = vr_view.wheel_seat_yaw != vr_view.seat_yaw || vr_view.wheel_body[0] != vr_view.room_body[0] ||
		vr_view.wheel_body[1] != vr_view.room_body[1] || vr_view.wheel_body[2] != vr_view.room_body_height ||
		vr_view.seat_moved;
	vr_view.seat_moved = FALSE;
	vr_view.wheel_seat_yaw = vr_view.seat_yaw;
	vr_view.wheel_body[0] = vr_view.room_body[0];
	vr_view.wheel_body[1] = vr_view.room_body[1];
	vr_view.wheel_body[2] = vr_view.room_body_height;
	if (controls.sticks)
	{
		double elapsed;

		/* (so does climbing in, which carries the eyes to their seat: a stick
		taken on the way would be pushed by it, and stay so) */
		controls.jumped |= !vr_view.seat_eye_valid || vr_view.sticks_unseated;
		vr_view.sticks_unseated = !vr_view.seat_eye_valid;
		if (vr_frame_seconds(&elapsed))
			controls.seconds = (float)elapsed;
	}
	root = object_get_node_matrix(vehicle_index, 0);
	if (controls.sticks)
		vr_seat_closer_hood();
	else
		vr_seat_closer(root, controls.radius);
	yaw = vr_yaw_of(root->forward.n, 0.0f);
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		struct render_camera const *grip = &vr_view.grips[hand];
		real_point3d place, carried;
		real_vector3d from, thumb, wrist;
		float room[3], world[3];

		/* (one kept where it was goes with the head: that steers nothing) */
		controls.hand[hand].tracked = vr_view.grip_valid[hand] && !frame->hand[hand].kept;
		controls.hand[hand].pressed = (frame->hand[hand].buttons & VR_BUTTON_GRIP) != 0;
		controls.hand[hand].boarded = vr_input_boarding(hand);
		if (!vr_view.grip_valid[hand])
			continue;
		matrix4x3_inverse_transform_point(&vr_view.wheel_matrix, &grip->position, &place);
		scale_vector3d((real_vector3d const *)&place, 1.0f / vr_player_metre,
			(real_vector3d *)controls.hand[hand].place);
		matrix4x3_inverse_transform_normal(&vr_view.wheel_matrix, &grip->forward,
			(real_vector3d *)controls.hand[hand].thumb);
		matrix4x3_inverse_transform_normal(&vr_view.wheel_matrix, &grip->up,
			(real_vector3d *)controls.hand[hand].wrist);
		/* (the eyes are fixed in the vehicle, the view turning with its yaw
		alone: what is seen from them, pitched and rolled with it. The hand
		from the player's body, not from the head: the eyes go no further from
		the seat than VR_HEAD_REACH, nor into a wall, and the hands seen from
		them would be carried back with them: a player who leans over would
		steer, or let go) */
		room[0] = frame->hand[hand].grip.position[0] - vr_view.room_body[0];
		room[1] = frame->hand[hand].grip.position[1] - vr_view.room_body_height;
		room[2] = frame->hand[hand].grip.position[2] - vr_view.room_body[1];
		vr_local_to_world(room, vr_view.frame_heading, world);
		from.i = world[0] * vr_player_metre;
		from.j = world[1] * vr_player_metre;
		from.k = world[2] * vr_player_metre;
		vr_carried_by(root, yaw, &from, &from);
		point_from_line3d(&vr_view.frame_anchor, &from, 1.0f, &carried);
		matrix4x3_inverse_transform_point(&vr_view.wheel_matrix, &carried, &place);
		scale_vector3d((real_vector3d const *)&place, 1.0f / vr_player_metre,
			(real_vector3d *)controls.hand[hand].carried);
		vr_carried_by(root, yaw, &grip->forward, &thumb);
		matrix4x3_inverse_transform_normal(&vr_view.wheel_matrix, &thumb,
			(real_vector3d *)controls.hand[hand].carried_thumb);
		vr_carried_by(root, yaw, &grip->up, &wrist);
		matrix4x3_inverse_transform_normal(&vr_view.wheel_matrix, &wrist,
			(real_vector3d *)controls.hand[hand].carried_wrist);
	}
	held = vr_view.wheel_result.held;
	vr_wheel_update(&vr_view.wheel, &controls, &vr_view.wheel_result);
	if (controls.sticks)
	{
		vr_sticks_tilted(&controls);
		vr_view.ghost_moved[0] += vr_view.wheel_result.moved[0];
		vr_view.ghost_moved[1] += vr_view.wheel_result.moved[1];
	}
	vr_grips_kept(vr_view.wheel_result.held);
	vr_view.wheel_valid = TRUE;
	vr_view.wheel_sticks = (boolean)controls.sticks;
	vr_view.wheel_turn = controls.sticks ? 0.0f : vr_view.wheel_result.turned - controls.turned;
	vr_view.wheel_drawn_frame = NONE;
	vr_view.hands_steer = vr_view.wheel_result.steering;
	vr_view.hands_steer_value = vr_view.wheel_result.steer;
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		if (vr_view.wheel_result.hand[hand].haptic > 0.0f)
			vr_haptic(hand, vr_view.wheel_result.hand[hand].haptic, vr_view.wheel_result.hand[hand].haptic_seconds);
		if (vr_view.wheel_result.took & (1 << hand))
			platform_log("vr: the %s hand takes hold of the vehicle's controls", hand == VR_HAND_LEFT ? "left" : "right");
		if (held & ~vr_view.wheel_result.held & (1 << hand))
		{
			platform_log("vr: the %s hand lets go of the vehicle's controls (its grip %.2f%s)",
				hand == VR_HAND_LEFT ? "left" : "right", (double)frame->hand[hand].squeeze,
				controls.hand[hand].tracked ? "" : ", not tracked");
		}
	}
	return TRUE;
}

int vr_render_wheel_held(
	void)
{
	return vr_view.wheel_valid && vr_view.steer_by_hands && !vr_view.wheel_sticks ? vr_view.wheel_result.held : 0;
}

int vr_render_sticks_held(
	float push[2])
{
	push[0] = push[1] = 0.0f;
	if (!vr_view.wheel_valid || !vr_view.hands_steer || !vr_view.wheel_sticks)
		return 0;
	push[0] = vr_view.wheel_result.push[0];
	push[1] = vr_view.wheel_result.push[1];
	return vr_view.wheel_result.held;
}

/* a Ghost's driver whose hands drive it (vr.vehicle_steering "hands"): the
facing is its sight (vr_ghost.c), where the aiming hand on its stick, or with
that hand off it the pad's right stick, last left it; the Ghost turns toward
it as toward any player's. The head looks around and moves nothing, but for
vr.vehicle_aim "head": its pitch is then the sight's. `before`, the facing the
game has */
static void vr_ghost_facing(
	struct vehicle_datum const *vehicle,
	long vehicle_index,
	real_euler_angles2d const *before,
	real head_pitch,
	real_vector3d *facing)
{
	struct vr_ghost_aim *aim = &vr_view.ghost;
	double elapsed;
	real yaw;

	if (vr_view.ghost_vehicle_index != vehicle_index)
	{
		vr_view.ghost_vehicle_index = vehicle_index;
		vr_view.ghost_looks = FALSE;
		aim->valid = 0;
		aim->pitch = 0.0f;
		vr_view.ghost_moved[0] = vr_view.ghost_moved[1] = 0.0f;
	}
	if (vr_view.ghost_looks)
	{
		vr_view.ghost_moved[0] += vr_wrap_angle(before->yaw - vr_view.ghost_set.yaw);
		vr_view.ghost_moved[1] += before->pitch - vr_view.ghost_set.pitch;
	}
	/* (where it would rest: on a slope its forward is in the plane of its up
	and its facing) */
	yaw = vr_drive_heading(vehicle->object.forward.n, vehicle->object.up.n, 0.0f, aim->pitch);
	vr_ghost_aim_update(aim, yaw, (real)asin(PIN(vehicle->object.forward.k, -1.0f, 1.0f)), vr_view.ghost_moved,
		vr_frame_seconds(&elapsed) ? (float)elapsed : 1.0f / 90.0f);
	vr_view.ghost_moved[0] = vr_view.ghost_moved[1] = 0.0f;
	if (vr_view.seat_aim == _vr_seat_aim_head)
		aim->pitch = head_pitch;
	facing->i = (real)(cos(aim->yaw) * cos(aim->pitch));
	facing->j = (real)(sin(aim->yaw) * cos(aim->pitch));
	facing->k = (real)sin(aim->pitch);
	vr_view.ghost_driven = TRUE;
	vr_view.ghost_looks = !vr_view.wheel_valid || !(vr_view.wheel_result.held & ~(1 << vr_input_move_hand()));
	vr_view.seat_stick = vr_view.ghost_looks;
}

/* the off stick is pushed to a side to steer */
#define VR_DRIVE_STICK 0.25f

/* the driver of a vehicle that steers as a Warthog, `armed` with a gun that is
the driver's (a map's own: a tank or a walker built on one), aims it as a
flier does, where the hand or the head points, and the vehicle turns after it
as the game has it; not while the off stick steers to a side, nor with the
hands on its wheel. Steered as a Warthog it shot only ahead of itself */
static boolean vr_driver_aims(
	unsigned long seat_flags,
	boolean armed,
	real stick,
	boolean hands_steer)
{
	return armed && TEST_FLAG(seat_flags, _unit_seat_gunner_bit) && !hands_steer && fabs(stick) < VR_DRIVE_STICK;
}

/* a driver steered by the off stick (vr.vehicle_steering "drive"), in a
Warthog or a Ghost: the facing the vehicle's forward turned by the stick
(vr_drive_steer), level with it, pitched as the head looks (the Ghost's guns
follow it), or a Ghost's sight, by its sticks (vr_ghost_facing); FALSE for any
other seat or vehicle (a tank's facing is its cannon's, a flier's where it
flies). `before`, the facing the game has */
static boolean vr_drive_facing(
	struct vr_frame const *frame,
	float const head_forward[3],
	real_euler_angles2d const *before,
	real_vector3d *facing)
{
	long vehicle_index;
	struct unit_seat const *seat;
	struct vehicle_datum *vehicle;
	struct vr_vehicle_definition const *definition;
	float const *stick = frame->hand[vr_input_move_hand()].stick;
	real yaw, pitch, level, steer = stick[0];

	if (!vr_view.drive || !frame->controllers || !vr_seat_of(vr_view.unit_index, &vehicle_index, &seat) ||
		!TEST_FLAG(seat->flags, _unit_seat_driver_bit))
	{
		return FALSE;
	}
	vehicle = vehicle_datum_get(vehicle_index);
	definition = (struct vr_vehicle_definition const *)tag_get(VEHICLE_DEFINITION_TAG, vehicle->definition_index);
	if (definition->type != _vr_vehicle_human_jeep && definition->type != _vr_vehicle_alien_scout)
		return FALSE;
	if (definition->type == _vr_vehicle_human_jeep && vr_driver_aims(seat->flags,
		unit_inventory_get_weapon(vehicle_index, vehicle->unit.current_weapon_index) != NONE, stick[0],
		vr_view.hands_steer))
	{
		return FALSE;
	}
	level = (real)sqrt(head_forward[0] * head_forward[0] + head_forward[1] * head_forward[1]);
	pitch = (real)atan2(head_forward[2], level);
	/* (not one that a map gave a wheel: its hands turn that) */
	if (definition->type == _vr_vehicle_alien_scout && vr_view.steer_by_hands && vr_view.seat_hands &&
		vr_view.wheel_node == NONE)
	{
		vr_ghost_facing(vehicle, vehicle_index, before, pitch, facing);
		return TRUE;
	}
	/* (the hands on the wheel in place of the stick) */
	if (vr_view.hands_steer)
		steer = vr_view.hands_steer_value;
	/* (a Warthog's wheels turn as far as the facing, reversed backing up, as
	vehicles.c turns them; a Ghost turns toward it, either way) */
	steer = definition->type == _vr_vehicle_alien_scout ?
		vr_drive_steer(steer, VR_DRIVE_SCOUT_TURN, VR_DRIVE_SCOUT_TURN, FALSE) :
		vr_drive_steer(steer, definition->turn[0], definition->turn[1], vehicle->vehicle.speed < 0.0f);
	yaw = vr_drive_heading(vehicle->object.forward.n, vehicle->object.up.n, steer, pitch);
	facing->i = (real)(cos(yaw) * cos(pitch));
	facing->j = (real)(sin(yaw) * cos(pitch));
	facing->k = (real)sin(pitch);
	return TRUE;
}

/* how the hands hold the weapon in hand (vr_input.c); one hand with a
weapon of the off hand's own in it (dual_wield.c) */
static int vr_weapon_hands(
	void)
{
	return vr_view.weapon_in_hand && !vr_view.bare && dual_wield_weapon(vr_view.unit_index) == NONE ?
		vr_input_weapon_held() : VR_HELD_ONE;
}

static long vr_held_weapon(void);
static void vr_weapon_in_hand(long weapon_index, boolean left, float const aim[4], float model[4], float muzzle[3]);
static void vr_weapon_grip_turned(long weapon_index, boolean left, float const model[4], float grip[3]);
static void vr_trim_aim(long weapon_index, boolean left, float aim[4]);
static long vr_off_place(float place[3]);

/* a hand as it is drawn, from where the player has it (vr_solid_world.c): what
it is turned (LOCAL space), in place; and its place. What it touches has it off
there; else nothing is changed, bit for bit. Everything drawn, shot, seen and
sent from a hand goes through these; what a hand does (its gestures, its blow)
is where the player has it */
static void vr_solid_turned_to(
	int hand,
	float orientation[4])
{
	float was[4];

	if (!vr_view.solid[hand].moved)
		return;
	memcpy(was, orientation, sizeof(was));
	vr_quaternion_multiply(vr_view.solid[hand].turn, was, orientation);
}

static void vr_solid_moved_to(
	int hand,
	float place[3])
{
	int axis;

	for (axis = 0; vr_view.solid[hand].moved && axis < 3; axis++)
		place[axis] += vr_view.solid[hand].shift[axis];
}

/* ... and the hand's grip in the world, or its pointing */
static struct render_camera const *vr_solid_camera(
	int hand,
	struct render_camera const *real_one,
	struct render_camera *drawn)
{
	float shift[3], local[3], turned[3];
	int which, axis;

	*drawn = *real_one;
	if (!vr_view.solid[hand].moved)
		return drawn;
	vr_local_to_world(vr_view.solid[hand].shift, vr_view.frame_heading, shift);
	for (axis = 0; axis < 3; axis++)
		drawn->position.n[axis] += shift[axis] * vr_player_metre;
	for (which = 0; which < 2; which++)
	{
		real_vector3d *way = which ? &drawn->up : &drawn->forward;

		vr_world_to_local(way->n, vr_view.frame_heading, local);
		vr_rotate(vr_view.solid[hand].turn, local, turned);
		vr_local_to_world(turned, vr_view.frame_heading, way->n);
	}
	return drawn;
}

/* the aim's orientation: the hand's, or both hands' on the weapon
(vr_held_aim), or the weapon's own way while the other hand keeps it by its
fore-end or has just taken it (vr_pass.c), once a frame */
static void vr_hand_aim(
	struct vr_frame const *frame,
	float orientation[4])
{
	struct vr_pass_frame now;
	struct vr_frame hands;
	int held = vr_weapon_hands(), hand;

	if (!vr_view.pass.valid || vr_view.pass.frame != frame->index)
	{
		now.weapon = vr_off_place(now.fore_end);
		if (!now.weapon)
			held = VR_HELD_ONE;
		/* (the other hand as the stock at the shoulder steadies it) */
		hands = *frame;
		if (vr_stock_update(&vr_view.stock, frame, vr_view.main_hand == VR_HAND_LEFT,
			vr_view.stock_on && held == VR_HELD_BOTH, hands.hand[!vr_view.main_hand].grip.position))
		{
			platform_log("vr: the weapon's stock %s the shoulder", vr_view.stock.settled ? "settles at" : "leaves");
		}
		vr_trim_aim(vr_held_weapon(), vr_view.main_hand == VR_HAND_LEFT, hands.hand[vr_view.main_hand].aim.orientation);
		vr_held_aim(&vr_view.held_aim, &hands, vr_view.main_hand == VR_HAND_LEFT, held, now.fore_end, vr_view.aim_pitch,
			now.aim);
		now.frame = frame->index;
		now.seconds = frame->display_period > 0.0f ? frame->display_period : 1.0f / 90.0f;
		/* (a hand trembles as many times more in a scope: vr_sight.c) */
		vr_sight_steady(&vr_view.scope_steady, vr_view.scope && vr_view.scope_look.in, now.aim, now.seconds);
		now.hand = vr_view.main_hand;
		now.fore = vr_view.fore;
		for (hand = 0; hand < VR_HAND_COUNT; hand++)
		{
			memcpy(now.places[hand], frame->hand[hand].grip.position, sizeof(now.places[hand]));
			vr_hand_pointing(&hands.hand[hand], vr_view.aim_pitch, now.pointings[hand]);
		}
		now.moved[0] = now.moved[1] = now.moved[2] = 0.0f;
		/* (its handle is another place of its model in a left hand's palm,
		the arms mirrored: the model stays where it is) */
		if (vr_pass_changes(&vr_view.pass, &now) && vr_view.weapon_left != vr_view.weapon_was_left)
		{
			float model[4], muzzle[3], from[3], to[3];

			vr_weapon_in_hand(vr_held_weapon(), vr_view.weapon_left, vr_view.pass.aim, model, muzzle);
			vr_weapon_grip_turned(vr_held_weapon(), vr_view.weapon_was_left, model, from);
			vr_weapon_grip_turned(vr_held_weapon(), vr_view.weapon_left, model, to);
			for (hand = 0; hand < 3; hand++)
				now.moved[hand] = to[hand] - from[hand];
		}
		vr_pass_update(&vr_view.pass, &now);
		vr_view.weapon_was_left = vr_view.weapon_left;
	}
	memcpy(orientation, vr_view.pass.aim, sizeof(vr_view.pass.aim));
	vr_solid_turned_to(vr_view.main_hand, orientation);
}

/* the hand that holds the weapon by its handle: the main hand, its grip where
the weapon has it (vr_hand_aim) */
static struct vr_hand const *vr_weapon_hand(
	struct vr_frame const *frame)
{
	float orientation[4];

	vr_hand_aim(frame, orientation);
	vr_view.weapon_hand = frame->hand[vr_view.main_hand];
	memcpy(vr_view.weapon_hand.grip.position, vr_view.pass.grip, sizeof(vr_view.weapon_hand.grip.position));
	vr_solid_moved_to(vr_view.main_hand, vr_view.weapon_hand.grip.position);
	return &vr_view.weapon_hand;
}

/* the gun's aim (LOCAL) as the gunner's hands turn it by its handles
(vr_turret.c), the seat's view going round with it; let go, it stays before
the player */
static void vr_turret_facing(
	struct vr_frame const *frame,
	float aim[3])
{
	static float const local_ahead[3] = { 0.0f, -1.0f, 0.0f };
	struct vr_turret_controls controls;
	struct vr_turret_result result;
	real_vector3d ahead;
	real yaw, pitch;
	short hand;

	memset(&controls, 0, sizeof(controls));
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		struct vr_hand const *state = &frame->hand[hand];
		float place[3], turned[3];

		controls.hand[hand].tracked = state->tracked && !state->kept;
		controls.hand[hand].pressed = (state->buttons & VR_BUTTON_GRIP) != 0;
		controls.hand[hand].distance = vr_view.turret_distance[hand];
		memcpy(controls.hand[hand].handle, vr_view.turret_handle[hand], sizeof(controls.hand[hand].handle));
		/* (the grip's up is back along the wrist) */
		vr_rotate(state->grip.orientation, local_ahead, turned);
		vr_local_to_world(turned, -vr_view.seat_ahead, controls.hand[hand].ahead);
		place[0] = state->grip.position[0] - vr_view.room_body[0];
		place[1] = state->grip.position[1] - vr_view.room_body_height;
		place[2] = state->grip.position[2] - vr_view.room_body[1];
		vr_local_to_world(place, -vr_view.seat_ahead, controls.hand[hand].place);
	}
	controls.toggle = config_boolean("vr.grip_toggle");
	controls.jumped = vr_view.turret_jumped;
	controls.most = VR_TURRET_TURN * (_pi / 180.0f);
	controls.seconds = frame->display_period;
	vr_view.turret_jumped = FALSE;
	vr_turret_update(&vr_view.turret, &controls, &result);
	vr_view.turret_held = result.held;
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		if (result.haptic[hand] > 0.0f)
			vr_haptic(hand, result.haptic[hand], result.haptic_seconds[hand]);
		if ((result.took | result.let_go) & (1 << hand))
		{
			platform_log("vr: the %s hand %s the gun's handle (its grip %.2f%s)", hand == VR_HAND_LEFT ? "left" : "right",
				result.took & (1 << hand) ? "takes hold of" : "lets go of", (double)frame->hand[hand].squeeze,
				controls.hand[hand].tracked ? "" : ", not tracked");
		}
	}
	vr_view.seat_yaw = vr_wrap_angle(vr_view.seat_yaw + result.turn);
	vr_view.heading = vr_seat_heading(FALSE);
	yaw = vr_view.seat_ahead + vr_view.turret.yaw;
	pitch = vr_view.turret.pitch;
	ahead.i = (real)(cos(yaw) * cos(pitch));
	ahead.j = (real)(sin(yaw) * cos(pitch));
	ahead.k = (real)sin(pitch);
	vr_world_to_local(ahead.n, 0.0f, aim);
}

/* ---------- the weapon in the hand */

/* the weapon the hand's unit holds, or NONE */
static long vr_held_weapon(
	void)
{
	struct unit_datum *unit = unit_try_and_get(vr_view.unit_index);

	if (!unit || unit->unit.current_weapon_index < 0)
		return NONE;
	return unit_inventory_get_weapon(vr_view.unit_index, unit->unit.current_weapon_index);
}

/* the main grip pressed at a shoulder (vr_input.c), on foot, but for the
weapons in their places (vr_places_update): each shoulder keeps a slot of
the inventory (at first the main hand's the first, the other's the
second). There, the weapon held, if it is the one kept there, is put away
(the hands bare: first_person_weapons.c draws the arms alone, vr_input.c
neither fires nor zooms); else the one kept there is drawn, the one held
going to the other shoulder. A shoulder keeping nothing takes the weapon
held, put away. A weapon that comes otherwise (taken, switched, a new
life's) is in the hand. With the hands as they hold (vr.hands "physical"),
the hands are bare while no hand holds the weapon; a grip at a shoulder
draws the weapon kept there (the one held going to the other shoulder),
and the weapon let go at a shoulder is kept there (the one kept there
going to the other). Only the player's view and buttons change: the
game's player holds the weapon still, as the other machines see it */
/* the weapon let fall from the hand, thrown with the hand's velocity
(the room's turned into the world's, metres a second into world units a
tick) by the game itself or its host (network_vr.c) */
static void vr_let_fall(
	struct unit_datum const *unit,
	short slot,
	float const local[3],
	int hand)
{
	real_vector3d velocity;
	float place[3] = { 0.0f, 0.0f, 0.0f };

	vr_local_to_world(local, vr_view.frame_heading, velocity.n);
	scale_vector3d(&velocity, vr_player_metre / 30.0f, &velocity);
	network_vr_drop(unit->unit.player_index, &velocity, slot);
	vr_haptic(hand, 0.3f, 0.04f);
	if (hand >= 0 && hand < VR_HAND_COUNT)
		vr_input_from_head(vr_frame_get(), vr_frame_get()->hand[hand].grip.position, place);
	platform_log("vr: %s let fall (%.2f, %.2f, %.2f m/s), the hand %.2f right, %.2f up, %.2f back of the head",
		slot == NONE ? "the weapon" : "the other hand's weapon", local[0], local[1], local[2], place[0], place[1],
		place[2]);
}

/* a grenade thrown with the arm (vr.throw_gesture): the way and the speed
the hand threw it with and where the hand let go of it from the eyes (the
room's turned into the world's: world units a tick, world units), for the
throw: by a VR server's rules it leaves the hand at once (network_vr.c), on
another server the game's button is pressed for it (vr_input.c). Each hand's,
as both may let go together */
static void vr_throw(
	int hand)
{
	struct unit_datum *unit = unit_try_and_get(vr_view.unit_index);
	struct vr_frame const *frame = vr_frame_get();
	float velocity[3], place[3], local[3], from_head[3] = { 0.0f, 0.0f, 0.0f };
	real_vector3d world_velocity, offset;
	unsigned long throws;
	int type, axis;

	throws = vr_input_throw(hand, velocity, place, &type);
	if (throws == vr_view.throws[hand])
		return;
	vr_view.throws[hand] = throws;
	if (!unit || unit->object.parent_object_index != NONE || !vr_view.hand_aiming || unit->unit.player_index == NONE)
		return;
	for (axis = 0; axis < 3; axis++)
		local[axis] = place[axis] - frame->head.position[axis];
	vr_local_to_world(local, vr_view.frame_heading, offset.n);
	scale_vector3d(&offset, vr_player_metre, &offset);
	/* (as far in the game, however large the world looks) */
	vr_throw_lift(velocity);
	vr_local_to_world(velocity, vr_view.frame_heading, world_velocity.n);
	scale_vector3d(&world_velocity, VR_UNITS_PER_METRE / (real)TICKS_PER_SECOND, &world_velocity);
	network_vr_throw(unit->unit.player_index, &world_velocity, &offset, (short)type);
	vr_input_from_head(frame, place, from_head);
	platform_log("vr: a grenade (%d) thrown by the %s hand at %.1f m/s, let go %.2f right, %.2f up, %.2f back of the head", type,
		hand == VR_HAND_LEFT ? "left" : "right",
		(double)sqrtf(velocity[0] * velocity[0] + velocity[1] * velocity[1] + velocity[2] * velocity[2]),
		(double)from_head[0], (double)from_head[1], (double)from_head[2]);
}

/* the grenades on the chest and in the hands (vr_grenades.c) */
static void vr_grenades_update(
	void)
{
	struct unit_datum const *unit = unit_try_and_get(vr_view.unit_index);
	struct vr_grenades_view view;
	struct vr_catch_view live;
	int hand;

	view.unit_index = vr_view.unit_index;
	view.seconds = vr_view.period;
	view.forward = vr_view.body_forward;
	point_from_line3d(&vr_view.head_camera.position, &vr_view.body_forward, -VR_LEGS_BACK * VR_UNITS_PER_METRE, &view.neck);
	view.neck.z -= VR_LEGS_NECK_DROP * VR_UNITS_PER_METRE;
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		struct render_camera drawn;
		struct render_camera const *grip = vr_solid_camera(hand, &vr_view.grips[hand], &drawn);

		view.grip_valid[hand] = vr_view.grip_valid[hand];
		matrix4x3_from_point_and_vectors(&view.grips[hand], &grip->position, &grip->forward, &grip->up);
	}
	vr_grenades_frame(&view);
	/* (the weapon's hand need not be seen: a grenade already in a hand does not
	fall for that) */
	live.unit_index = unit && unit->object.parent_object_index == NONE &&
		!TEST_FLAG(unit->object.damage_flags, _object_dead_bit) && !vr_view.cinematic && vr_view.gestures ?
			vr_view.unit_index : NONE;
	live.seconds = vr_view.period;
	live.metre = vr_player_metre;
	live.eyes = vr_view.head_camera.position;
	live.heading = vr_view.frame_heading;
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		live.hand[hand] = view.grips[hand].position;
		live.valid[hand] = view.grip_valid[hand];
	}
	vr_catch_frame(&live);
}

/* the energy sword in each hand (vr_sword.c) */
static void vr_swords_update(
	struct vr_frame const *frame)
{
	/* (15 degrees under where the hand points: between that and straight out
	of a fist about its bar) */
	static float const ahead[3] = { 0.0f, -0.257f, -0.966f };
	struct unit_datum const *unit = unit_try_and_get(vr_view.unit_index);
	struct vr_sword_view view;
	int hand, axis;

	csmemset(&view, 0, sizeof(view));
	/* (on foot; vr_render_on_foot is not known yet in a frame) */
	view.unit_index = vr_view.hand_aiming && !vr_view.cinematic && unit && unit->object.type == _object_type_biped &&
		unit->object.parent_object_index == NONE && !TEST_FLAG(unit->object.damage_flags, _object_dead_bit) ?
		vr_view.unit_index : NONE;
	view.seconds = vr_view.period;
	view.heading = vr_view.frame_heading;
	view.eyes = vr_view.head_camera.position;
	view.look = vr_view.head_camera.forward;
	view.running = vr_view.run > 1.05f;
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		struct vr_sword_hand *held = &view.hands[hand];
		struct render_camera drawn;
		float pointing[4];

		held->weapon_index = view.unit_index == NONE ? NONE : hand != vr_view.main_hand ? dual_wield_weapon(vr_view.unit_index) :
			vr_view.bare ? NONE : vr_held_weapon();
		if (held->weapon_index != NONE && !energy_sword_stays(held->weapon_index))
			held->weapon_index = NONE;
		held->valid = vr_view.grip_valid[hand];
		held->kept = frame->hand[hand].kept != 0;
		held->trigger = frame->hand[hand].trigger;
		held->grip = vr_solid_camera(hand, &vr_view.grips[hand], &drawn)->position;
		vr_solid_camera(hand, &vr_view.pointings[hand], &drawn);
		for (axis = 0; axis < 3; axis++)
		{
			held->along.n[axis] = drawn.forward.n[axis] * -ahead[2] + drawn.up.n[axis] * ahead[1];
			held->up.n[axis] = drawn.up.n[axis] * -ahead[2] - drawn.forward.n[axis] * ahead[1];
			held->place[axis] = frame->hand[hand].grip.position[axis];
		}
		vr_hand_pointing(&frame->hand[hand], vr_view.aim_pitch, pointing);
		vr_rotate(pointing, ahead, held->way);
	}
	vr_sword_frame(&view);
}

static void vr_drop(
	struct unit_datum const *unit)
{
	float local[3];

	vr_input_drop_velocity(local);
	vr_let_fall(unit, NONE, local, vr_view.main_hand);
}

static void vr_shoulders(
	void)
{
	struct unit_datum *unit = unit_try_and_get(vr_view.unit_index);
	long held = vr_held_weapon();
	unsigned long grabs;
	short current, kept;
	int side, kind, physical = vr_input_physical();

	/* (the weapons in their places: vr_places_update) */
	if (vr_view.places)
	{
		vr_view.held_weapon = held;
		vr_view.shoulder_unit = NONE;
		return;
	}
	grabs = vr_input_shoulder_grabs(&side, &kind);
	if (held != vr_view.held_weapon)
	{
		if (held != NONE)
			vr_input_weapon_came();
		vr_view.held_weapon = held;
		vr_view.bare = FALSE;
	}
	if (!unit || unit->object.parent_object_index != NONE || !vr_view.hand_aiming)
	{
		vr_view.shoulder_grabs = grabs;
		vr_view.bare = FALSE;
		return;
	}
	if (vr_view.shoulder_unit != vr_view.unit_index)
	{
		vr_view.shoulder_unit = vr_view.unit_index;
		vr_view.shoulder_slot[vr_view.main_hand] = 0;
		vr_view.shoulder_slot[vr_view.main_hand == VR_HAND_LEFT ? VR_HAND_RIGHT : VR_HAND_LEFT] = 1;
		vr_view.bare = FALSE;
	}
	if (physical)
		vr_view.bare = !vr_input_holding();
	if (grabs == vr_view.shoulder_grabs)
		return;
	vr_view.shoulder_grabs = grabs;
	current = unit->unit.current_weapon_index;
	if (held == NONE || side < 0 || side >= VR_HAND_COUNT || current < 0 || current >= MAXIMUM_WEAPONS_PER_UNIT)
		return;
	kept = vr_view.shoulder_slot[side];
	if (physical)
	{
		/* (the one kept there drawn, or the one held kept there) */
		if (kind == VR_SHOULDER_DRAW && kept != current && unit_inventory_get_weapon(vr_view.unit_index, kept) != NONE)
		{
			player_control_set_desired_weapon(vr_view.unit_index, kept);
			vr_view.shoulder_slot[!side] = current;
		}
		else if (kind == VR_SHOULDER_PUT && kept != current)
		{
			vr_view.shoulder_slot[side] = current;
			vr_view.shoulder_slot[!side] = kept;
		}
		else if (kind != VR_SHOULDER_DRAW && kind != VR_SHOULDER_PUT)
		{
			return;
		}
	}
	else if (kept == current)
	{
		vr_view.bare = !vr_view.bare;
	}
	else if (unit_inventory_get_weapon(vr_view.unit_index, kept) != NONE)
	{
		player_control_set_desired_weapon(vr_view.unit_index, kept);
		vr_view.shoulder_slot[!side] = current;
		vr_view.bare = FALSE;
	}
	else if (!vr_view.bare)
	{
		vr_view.shoulder_slot[side] = current;
		vr_view.shoulder_slot[!side] = kept;
		vr_view.bare = TRUE;
	}
	else
	{
		return;
	}
	vr_haptic(vr_view.main_hand, 0.4f, 0.05f);
	platform_log("vr: the %s shoulder: %s", side == VR_HAND_LEFT ? "left" : "right",
		vr_view.bare ? "the weapon put away, the hands bare" : "a weapon drawn");
}

/* the game as the weapons' places see it (vr_places.c): the inventory, the
weapon readied and the one the player's control asks for (the place's
order, before the game readies it), the other hand's, one that must be
readied, the hands as the input holds them */
static void vr_places_game_read(
	struct vr_places_game *game,
	struct unit_datum const *unit,
	short local_player_index)
{
	short desired = player_control_get(local_player_index)->desired_weapon_index, slot;
	unsigned long transfers;
	float trigger;
	int side;

	for (slot = 0; slot < MAXIMUM_WEAPONS_PER_UNIT; slot++)
		game->inventory[slot] = unit_inventory_get_weapon(vr_view.unit_index, slot);
	game->current = unit->unit.current_weapon_index;
	game->desired = desired >= 0 && desired < MAXIMUM_WEAPONS_PER_UNIT ? desired : unit->unit.desired_weapon_index;
	game->dual = dual_wield_slot(vr_view.unit_index);
	game->forced = unit_inventory_get_must_be_readied_weapon(vr_view.unit_index);
	game->main_hand = (short)vr_view.main_hand;
	game->off_holding = vr_input_off_holding(&side, &trigger, &transfers);
	game->now = game_time_get();
	game->ticks_per_second = TICKS_PER_SECOND;
}

/* a place's weapon let fall: no place takes it while the host drops it */
static void vr_places_let_fall(
	short place,
	long now)
{
	vr_view.weapon_places.falling_weapon = vr_view.weapon_places.weapon[place];
	vr_view.weapon_places.falling_time = now;
	vr_view.weapon_places.slot[place] = NONE;
	vr_view.weapon_places.weapon[place] = NONE;
}

/* the weapon on the ground, as it lies (its object's own world matrix) */
static boolean vr_on_ground(
	long weapon_index)
{
	struct item_datum *item = weapon_index == NONE ? NULL :
		(struct item_datum *)object_try_and_get_and_verify_type(weapon_index, _object_mask_weapon);

	return item && item->object.parent_object_index == NONE &&
		TEST_FLAG(item->object.flags, _object_connected_to_map_bit) &&
		!TEST_FLAG(item->item.flags, _item_attached_to_unit_bit);
}

/* where the flying weapon goes: the hand's grip, pointing as it points; the
last place it was known in a frame the tracking loses it */
static void vr_flight_follow(
	void)
{
	short hand = vr_view.flight_hand;

	if (!vr_view.grip_valid[hand])
		return;
	vr_view.flight_grip = vr_view.grips[hand].position;
	vr_view.flight_forward = vr_view.pointings[hand].forward;
	vr_view.flight_up = vr_view.pointings[hand].up;
}

/* a weapon pulled by the hand begins to fly to it (drawn only: the game's
object stays where it lies until the host adds it, at its arrival): the
farther, the longer, from 0.18 to 0.32 seconds */
static void vr_flight_begin(
	long weapon_index,
	short hand)
{
	real metres;

	if (!vr_on_ground(weapon_index) || !vr_view.grip_valid[hand])
		return;
	object_get_world_matrix(weapon_index, &vr_view.flight_from);
	metres = distance3d(&vr_view.flight_from.position, &vr_view.grips[hand].position) / vr_player_metre;
	vr_view.flight_weapon = weapon_index;
	vr_view.flight_hand = hand;
	vr_view.flight_lay = vr_view.weapon_places.slot[hand];
	vr_view.flight_seconds = 0.0f;
	vr_view.flight_duration = PIN(0.15f + 0.035f * metres, 0.18f, 0.32f);
	vr_view.flight_asked = FALSE;
	vr_view.flight_drawn_frame = NONE;
	vr_flight_follow();
	vr_haptic(hand, 0.25f, 0.03f);
	platform_log("vr: the %s hand pulls weapon %08lx from %.1f m", hand == VR_HAND_LEFT ? "left" : "right",
		weapon_index, metres);
}

/* the grappling hook's weapon, from where that lets it go (vr_hook.c) */
boolean vr_hook_brings(
	long weapon_index,
	int hand)
{
	if (!vr_view.places || vr_view.flight_weapon != NONE || vr_view.weapon_places.pending_hand != NONE ||
		vr_view.weapon_places.slot[hand] != NONE || vr_view.cinematic ||
		!network_vr_pull_sight(&vr_view.head_camera.position, weapon_index, vr_view.unit_index))
	{
		return FALSE;
	}
	vr_flight_begin(weapon_index, (short)hand);
	return vr_view.flight_weapon == weapon_index;
}

/* the flying weapon's world matrix this frame: from where it lay to the
hand's grip, pointing as the hand points, eased in and out, on an arc
lifted a quarter of the way's length at its middle */
static void vr_flight_matrix(
	real_matrix4x3 *at)
{
	real_matrix4x3 const *from = &vr_view.flight_from;
	real t = vr_view.flight_duration > 0.0f ? PIN(vr_view.flight_seconds / vr_view.flight_duration, 0.0f, 1.0f) : 1.0f;
	real s = t * t * (3.0f - 2.0f * t);
	real lift = 0.25f * distance3d(&from->position, &vr_view.flight_grip);
	real_point3d middle;
	real_vector3d forward, up, along_forward;
	int axis;

	for (axis = 0; axis < 3; axis++)
	{
		middle.n[axis] = 0.5f * (from->position.n[axis] + vr_view.flight_grip.n[axis]);
		forward.n[axis] = from->forward.n[axis] + (vr_view.flight_forward.n[axis] - from->forward.n[axis]) * s;
		up.n[axis] = from->up.n[axis] + (vr_view.flight_up.n[axis] - from->up.n[axis]) * s;
	}
	middle.z += lift;
	for (axis = 0; axis < 3; axis++)
	{
		at->position.n[axis] = (1.0f - s) * (1.0f - s) * from->position.n[axis] +
			2.0f * (1.0f - s) * s * middle.n[axis] + s * s * vr_view.flight_grip.n[axis];
	}
	/* (the forward and up between the two, square again; turned half round
	the blend has none: the hand's) */
	if (normalize3d(&forward) < 0.001f)
		forward = vr_view.flight_forward;
	scale_vector3d(&forward, dot_product3d(&up, &forward), &along_forward);
	up.i -= along_forward.i;
	up.j -= along_forward.j;
	up.k -= along_forward.k;
	if (normalize3d(&up) < 0.001f)
		up = vr_view.flight_up;
	at->scale = from->scale;
	at->forward = forward;
	at->up = up;
	cross_product3d(&at->up, &at->forward, &at->left);
}

/* the pulled weapon in flight: at its arrival the hand's grab asked for
(network_vr_grab, pulled: the host checks it) and the weapon held drawn at
the hand until the places put it there or the asking ends unanswered (1.5
seconds: vr_places_reconcile); taken by another, gone, the hand full, a
cinematic meanwhile, or at its arrival out of the eyes' sight and the host's
reach (the player has run off): the flight ends, the weapon drawn where it
lies */
static void vr_flight(
	struct vr_places *places,
	struct unit_datum *unit,
	long now)
{
	short hand = vr_view.flight_hand;

	if (vr_view.flight_weapon == NONE)
		return;
	vr_flight_follow();
	if (!vr_view.flight_asked)
	{
		boolean arrived;

		vr_view.flight_seconds += vr_view.period;
		arrived = vr_view.flight_seconds >= vr_view.flight_duration;
		if (!vr_on_ground(vr_view.flight_weapon) || places->slot[hand] != vr_view.flight_lay || places->pending_hand != NONE ||
			vr_view.cinematic ||
			(arrived && !network_vr_pull_sight(&vr_view.head_camera.position, vr_view.flight_weapon, vr_view.unit_index)))
		{
			platform_log("vr: weapon %08lx's flight to the %s hand ended before it came", vr_view.flight_weapon,
				hand == VR_HAND_LEFT ? "left" : "right");
			vr_view.flight_weapon = NONE;
			vr_haptic(hand, 0.3f, 0.02f);
			return;
		}
		vr_haptic(hand, 0.08f + 0.12f * PIN(vr_view.flight_seconds / vr_view.flight_duration, 0.0f, 1.0f), 0.02f);
		if (arrived)
		{
			vr_view.flight_asked = TRUE;
			places->pending_hand = hand;
			places->pending_weapon = vr_view.flight_weapon;
			places->pending_time = now;
			network_vr_grab(unit->unit.player_index, vr_view.flight_weapon, (short)(hand == VR_HAND_LEFT ? 0 : 1), TRUE,
				vr_view.flight_lay);
		}
	}
	else if (places->pending_hand == NONE)
	{
		boolean came = places->slot[hand] != NONE && places->weapon[hand] == vr_view.flight_weapon;

		platform_log("vr: weapon %08lx pulled to the %s hand %s", vr_view.flight_weapon,
			hand == VR_HAND_LEFT ? "left" : "right", came ? "came" : "was refused");
		vr_haptic(hand, came ? 0.5f : 0.3f, came ? 0.05f : 0.02f);
		vr_view.flight_weapon = NONE;
	}
}

/* a hand that holds a weapon may exchange it for one on the ground: not the
main hand's while the other holds it too, nor one that must be kept, nor in a
fight: its trigger still for VR_SWAP_QUIET, no reload, and the weapon pointed
to the ground (or the other within its reach); once open over it, till it
closes or lets go */
static boolean vr_swap_offered(
	short hand)
{
	short local = unit_get_local_player_index(vr_view.unit_index);
	boolean other = hand != vr_view.main_hand;

	if (vr_input_swap_open(hand))
		return TRUE;
	return local != NONE && vr_view.weapon_places.slot[hand] != vr_view.places_forced &&
		(other || !vr_weapon_hands()) && vr_view.trigger_quiet[hand] >= VR_SWAP_QUIET &&
		!first_person_weapon_off_hand_busy((short)(local + (other ? FIRST_PERSON_WEAPON_OTHER_HAND : 0))) &&
		(vr_view.grab_reach[hand] || vr_view.pointings[hand].forward.k < -VR_SWAP_DOWN);
}

/* an empty hand's grip closed on nothing: the log says which weapon on the
ground was the nearest to its pointing, and by how much it was missed */
static void vr_pull_missed(
	int hand)
{
	struct object_iterator iterator;
	real best = -2.0f, away = 0.0f, looked = 0.0f;
	long missed = NONE;

	object_iterator_new(&iterator, _object_mask_weapon, 0);
	while (object_iterator_next(&iterator))
	{
		real_point3d butt, muzzle, middle;
		real_vector3d to, seen;
		real distance, along;

		if (!vr_on_ground(iterator.index))
			continue;
		vr_reach_weapon_ends(iterator.index, &butt, &muzzle);
		midpoint3d(&butt, &muzzle, &middle);
		vector_from_points3d(&vr_view.pointings[hand].position, &middle, &to);
		vector_from_points3d(&vr_view.head_camera.position, &middle, &seen);
		distance = normalize3d(&to);
		normalize3d(&seen);
		along = dot_product3d(&to, &vr_view.pointings[hand].forward);
		if (distance > VR_PULL_REACH * vr_player_metre || along <= best)
			continue;
		best = along;
		away = distance;
		looked = dot_product3d(&seen, &vr_view.head_camera.forward);
		missed = iterator.index;
	}
	if (missed != NONE)
	{
		platform_log("vr: the %s hand's grip closed on nothing: weapon %08lx %.2f m from it, %.0f degrees off its pointing, "
			"%.0f off the look", hand == VR_HAND_LEFT ? "left" : "right", missed, away / vr_player_metre,
			arccosine(PIN(best, -1.0f, 1.0f)) * 57.29578f, arccosine(PIN(looked, -1.0f, 1.0f)) * 57.29578f);
	}
}

/* the weapon on the ground each hand is over, of those no further than
VR_PULL_REACH from the eyes and in their sight as the host checks it
(network_vr_pull_sight): the best pointed at (vr_reach.c), the one already so
costing VR_PULL_KEEP less, so that two side by side do not flicker;
for a hand that holds one, to exchange it for (vr_swap_offered), the one in
its reach first. None while one flies, nor for a hand on the weapon in the
other. The one a hand's grip is armed to pull, or has asked to pull, or has
opened over, is kept wherever the hand then points (the flick turns it away)
while it stays in sight and within VR_PULL_KEPT_REACH. A hand that comes to
point at one feels it; a ring is shown on it, and on one in an empty hand's
reach, where the hand points at it: red once a grip closing or a flick takes
it */
static void vr_pull_targets(
	struct vr_frame const *frame,
	real_point3d const *anchor,
	real heading,
	float const head[3])
{
	struct unit_datum *unit = unit_try_and_get(vr_view.unit_index);
	struct object_iterator iterator;
	long chosen[VR_HAND_COUNT], kept[VR_HAND_COUNT];
	real best[VR_HAND_COUNT];
	boolean offered[VR_HAND_COUNT], holds[VR_HAND_COUNT];
	real reach = VR_PULL_REACH * vr_player_metre;
	int hand, ring = -1, axis, asked_hand, asked_pulled;
	boolean asked = vr_input_grab_request(&asked_hand, &asked_pulled) != vr_view.grab_requests && asked_pulled;
	boolean armed[VR_HAND_COUNT];

	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		holds[hand] = vr_view.weapon_places.slot[hand] != NONE;
		offered[hand] = FALSE;
		vr_view.trigger_quiet[hand] = frame->hand[hand].buttons & VR_BUTTON_TRIGGER ? 0.0f :
			MIN(vr_view.trigger_quiet[hand] + vr_view.period, VR_SWAP_QUIET);
		chosen[hand] = NONE;
		best[hand] = VR_REACH_NONE;
		armed[hand] = vr_input_pull_armed(hand) || vr_input_swap_open(hand);
		kept[hand] = armed[hand] || (asked && asked_hand == hand) ? vr_view.pull_target[hand] : NONE;
	}
	if (unit && unit->unit.player_index != NONE && vr_view.places && unit->object.parent_object_index == NONE &&
		vr_view.hand_aiming && !vr_view.cinematic && vr_view.flight_weapon == NONE)
	{
		for (hand = 0; hand < VR_HAND_COUNT; hand++)
		{
			offered[hand] = vr_view.grip_valid[hand] && kept[hand] == NONE &&
				(holds[hand] ? vr_swap_offered((short)hand) : !vr_input_at_weapon(hand));
			/* (in its reach, the nearest: vr_grab_reach) */
			if (offered[hand] && vr_view.grab_reach[hand])
			{
				chosen[hand] = vr_view.grab_target[hand];
				offered[hand] = FALSE;
			}
		}
		object_iterator_new(&iterator, _object_mask_weapon, 0);
		while ((offered[VR_HAND_LEFT] || offered[VR_HAND_RIGHT]) && object_iterator_next(&iterator))
		{
			real_point3d butt, muzzle, nearest;

			if (!vr_on_ground(iterator.index) || !unit_can_use_weapon(vr_view.unit_index, iterator.index) ||
				distance_squared3d(&vr_view.head_camera.position,
				&object_get(iterator.index)->object.bounding_sphere_center) > reach * reach)
			{
				continue;
			}
			vr_reach_weapon_ends(iterator.index, &butt, &muzzle);
			for (hand = 0; hand < VR_HAND_COUNT; hand++)
			{
				real cost;

				if (!offered[hand])
					continue;
				cost = vr_reach_cost(&vr_view.head_camera.position, &vr_view.head_camera.forward,
					&vr_view.pointings[hand].position, &vr_view.pointings[hand].forward, &butt, &muzzle, vr_player_metre,
					&nearest);
				if (cost >= VR_REACH_NONE)
					continue;
				if (iterator.index == vr_view.pull_target[hand])
					cost -= VR_PULL_KEEP;
				if (cost < best[hand])
				{
					best[hand] = cost;
					chosen[hand] = iterator.index;
				}
			}
		}
		for (hand = 0; hand < VR_HAND_COUNT; hand++)
		{
			if (kept[hand] != NONE && vr_on_ground(kept[hand]) &&
				distance3d(&vr_view.head_camera.position, &object_get(kept[hand])->object.bounding_sphere_center) <=
				VR_PULL_KEPT_REACH * vr_player_metre)
			{
				chosen[hand] = kept[hand];
			}
			if (chosen[hand] != NONE && !vr_view.grab_reach[hand] &&
				!network_vr_pull_sight(&vr_view.head_camera.position, chosen[hand], vr_view.unit_index))
			{
				chosen[hand] = NONE;
			}
		}
	}
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		boolean closed = (frame->hand[hand].buttons & VR_BUTTON_GRIP) != 0;

		if (closed && !vr_view.pull_closed[hand] && offered[hand] && !holds[hand] && chosen[hand] == NONE)
			vr_pull_missed(hand);
		vr_view.pull_closed[hand] = closed;
		if (chosen[hand] != NONE && chosen[hand] != vr_view.pull_target[hand] && !vr_view.grab_reach[hand])
			vr_haptic(hand, 0.12f, 0.015f);
		vr_view.pull_target[hand] = chosen[hand];
		armed[hand] = armed[hand] || (!holds[hand] && vr_view.grab_reach[hand]);
		if (chosen[hand] != NONE && (ring < 0 || (armed[hand] && !armed[ring])))
			ring = hand;
	}
	/* (the ring in LOCAL space as the aiming reticles are: vr_reticle_along) */
	if (ring >= 0)
	{
		real_point3d butt, muzzle, nearest;
		float world[3], local[3], position[3];

		vr_reach_weapon_ends(vr_view.pull_target[ring], &butt, &muzzle);
		vr_reach_cost(&vr_view.head_camera.position, &vr_view.head_camera.forward, &vr_view.pointings[ring].position,
			&vr_view.pointings[ring].forward, &butt, &muzzle, vr_player_metre, &nearest);
		for (axis = 0; axis < 3; axis++)
			world[axis] = (nearest.n[axis] - anchor->n[axis]) / vr_player_metre;
		vr_world_to_local(world, heading, local);
		for (axis = 0; axis < 3; axis++)
			position[axis] = frame->head.position[axis] - head[axis] + local[axis];
		vr_reticle_place(VR_RETICLE_PULL, position, armed[ring]);
		vr_view.reticle_placed[VR_RETICLE_PULL] = TRUE;
	}
}

/* what the hands did with their weapons till now is none of the player's
doing: a hand opened by a player who has died lets nothing fall in the life
after (a campaign's, taken from its saved game with the unit it had) */
static void vr_places_forget(
	void)
{
	float velocity[3];
	int side, kind, hand, pulled;

	vr_view.shoulder_grabs = vr_input_shoulder_grabs(&side, &kind);
	vr_view.off_releases = vr_input_off_released(&side, velocity);
	vr_view.off_exchanges = vr_input_off_exchanges(&side);
	vr_view.weapon_switches = vr_input_weapon_switches();
	vr_view.grab_requests = vr_input_grab_request(&hand, &pulled);
}

/* by a VR server's rules, with the hands as they hold: the weapons in
their places (vr_places.c), "what you see is what you have". The input's
doings change the places: a hand's grip at a shoulder draws its weapon, or,
let go there, keeps the hand's or exchanges it for the shoulder's (which
the hand then holds, not by its grip); let go elsewhere the weapon falls;
the switch button exchanges the main hand's with a shoulder, its own
side's first; an empty hand's grip by a weapon on the ground asks for it
(network_vr_grab), which comes to that hand. The game is then reconciled
with the places and their orders carried out: the main hand's weapon
readied, the other hand's held (dual_wield.c). The game readies nothing
the places do not ask for: one it readies by itself stays at its place,
the hands bare. In a seat the places stay as they were, the other hand
holding its weapon again on foot (dual_wield.c puts it back there) */
static void vr_places_update(
	short local_player_index)
{
	struct unit_datum *unit = unit_try_and_get(vr_view.unit_index);
	struct vr_places *places = &vr_view.weapon_places;
	struct vr_places_game game;
	struct vr_places_orders orders;
	unsigned long grabs, releases, exchanges, switches, requests, transfers;
	float trigger, velocity[3];
	int side, kind, by, hand, off_side, main_hand, off, pulled;
	short slot, came;

	if (!unit || !vr_view.hand_aiming || unit->unit.player_index == NONE ||
		TEST_FLAG(unit->object.damage_flags, _object_dead_bit))
	{
		/* (the weapon's hand not seen for a moment: bare hands stay so) */
		vr_view.bare = vr_view.bare && unit && unit->unit.player_index != NONE &&
			unit->object.parent_object_index == NONE && !TEST_FLAG(unit->object.damage_flags, _object_dead_bit) &&
			vr_frame_get()->controllers && !vr_frame_get()->hand[vr_view.main_hand].tracked;
		vr_view.flight_weapon = NONE;
		if (!unit || unit->unit.player_index == NONE || TEST_FLAG(unit->object.damage_flags, _object_dead_bit))
			vr_places_forget();
		return;
	}
	main_hand = vr_view.main_hand;
	off = main_hand == VR_HAND_LEFT ? VR_HAND_RIGHT : VR_HAND_LEFT;
	vr_places_game_read(&game, unit, local_player_index);
	vr_view.places_forced = game.forced;
	if (vr_view.places_unit != vr_view.unit_index)
	{
		vr_view.places_unit = vr_view.unit_index;
		vr_view.places_rode = FALSE;
		vr_places_spawn(places, &game);
		vr_view.places_logged_current = -2;
		vr_places_forget();
		vr_view.passes = vr_input_passes();
		vr_view.flight_weapon = NONE;
	}
	if (unit->object.parent_object_index != NONE)
	{
		vr_view.places_rode = TRUE;
		vr_view.bare = FALSE;
		vr_view.flight_weapon = NONE;
		return;
	}
	if (vr_view.places_rode)
	{
		vr_view.places_rode = FALSE;
		vr_view.grab_requests = vr_input_grab_request(&hand, &pulled);
		slot = places->slot[off];
		if (slot != NONE && game.inventory[slot] == places->weapon[off] &&
			dual_wield_begin(vr_view.unit_index, slot))
		{
			vr_input_off_take();
		}
	}
	/* (the weapon left in the other hand, or taken back from it: in that
	hand's place, once the hands are read so (vr_aiming_hand)) */
	if (vr_input_passes() != vr_view.passes && main_hand == (vr_input_left_handed() ? VR_HAND_LEFT : VR_HAND_RIGHT))
	{
		vr_view.passes = vr_input_passes();
		vr_places_pass(places, (short)main_hand);
	}
	/* (a hand at a shoulder: drawn, kept there or exchanged; elsewhere let
	fall) */
	grabs = vr_input_shoulder_grabs(&side, &kind);
	if (grabs != vr_view.shoulder_grabs)
	{
		vr_view.shoulder_grabs = grabs;
		by = vr_input_shoulder_hand();
		if (by < 0 || by >= VR_HAND_COUNT)
		{
		}
		else if (kind == VR_SHOULDER_DROP)
		{
			if (places->slot[by] != NONE)
			{
				vr_places_let_fall((short)by, game.now);
				vr_drop(unit);
			}
		}
		else if ((kind == VR_SHOULDER_DRAW || kind == VR_SHOULDER_PUT || kind == VR_SHOULDER_EXCHANGE) &&
			side >= 0 && side < VR_HAND_COUNT && (places->slot[by] == NONE || places->slot[by] != game.forced))
		{
			came = vr_places_exchange(places, (short)by, (short)side);
			if (came != NONE && by == main_hand)
			{
				player_control_set_desired_weapon(vr_view.unit_index, came);
				vr_input_hand_takes(main_hand);
			}
			else if (came != NONE)
			{
				/* (the hand that let go has handed the other its weapon: it
				takes none) */
				vr_places_exchange(places, (short)by, (short)side);
			}
			vr_haptic(by, 0.4f, 0.05f);
			platform_log("vr: the %s hand at the %s shoulder: %s", by == VR_HAND_LEFT ? "left" : "right",
				side == VR_HAND_LEFT ? "left" : "right", kind == VR_SHOULDER_DRAW ? "drawn" :
				kind == VR_SHOULDER_PUT ? "kept there" : "exchanged");
		}
	}
	/* (the other hand at a shoulder that keeps one: exchanged; let go at a
	free one, kept there, else falling; drawing at one while the main hand
	holds: that weapon in it) */
	exchanges = vr_input_off_exchanges(&side);
	if (exchanges != vr_view.off_exchanges)
	{
		vr_view.off_exchanges = exchanges;
		if (side >= 0 && side < VR_HAND_COUNT && places->slot[off] != NONE)
		{
			dual_wield_end(vr_view.unit_index);
			came = vr_places_exchange(places, (short)off, (short)side);
			if (came != NONE)
				dual_wield_begin(vr_view.unit_index, came);
			vr_haptic(off, 0.4f, 0.05f);
			platform_log("vr: the %s hand at the %s shoulder: exchanged", off == VR_HAND_LEFT ? "left" : "right",
				side == VR_HAND_LEFT ? "left" : "right");
		}
	}
	releases = vr_input_off_released(&side, velocity);
	if (releases != vr_view.off_releases)
	{
		vr_view.off_releases = releases;
		slot = places->slot[off];
		if (slot != NONE)
		{
			dual_wield_end(vr_view.unit_index);
			if (side >= 0 && side < VR_HAND_COUNT)
			{
				vr_places_exchange(places, (short)off, (short)side);
			}
			else
			{
				vr_places_let_fall((short)off, game.now);
				vr_let_fall(unit, slot, velocity, off);
			}
		}
	}
	if (vr_input_off_holding(&off_side, &trigger, &transfers) && off_side >= 0 && off_side < VR_HAND_COUNT &&
		places->slot[off] == NONE && places->slot[VR_PLACE_SHOULDER(off_side)] != NONE)
	{
		came = vr_places_exchange(places, (short)off, (short)off_side);
		if (dual_wield_begin(vr_view.unit_index, came))
			vr_haptic(off, 0.4f, 0.05f);
		else
			vr_places_exchange(places, (short)off, (short)off_side);
	}
	/* (the switch button: the main hand's exchange with its side's
	shoulder, else the other's; nothing with neither keeping one) */
	switches = vr_input_weapon_switches();
	if (switches != vr_view.weapon_switches)
	{
		short with = vr_places_switch_side(places, (short)main_hand);

		vr_view.weapon_switches = switches;
		if (with != NONE && (places->slot[main_hand] == NONE || places->slot[main_hand] != game.forced))
		{
			came = vr_places_exchange(places, (short)main_hand, with);
			player_control_set_desired_weapon(vr_view.unit_index, came);
			vr_input_hand_takes(main_hand);
			vr_haptic(main_hand, 0.4f, 0.05f);
			platform_log("vr: the switch: the %s hand and the %s shoulder exchanged",
				main_hand == VR_HAND_LEFT ? "left" : "right", with == VR_HAND_LEFT ? "left" : "right");
		}
		else
		{
			vr_haptic(main_hand, 0.2f, 0.02f);
		}
	}
	/* (a hand's grip by a weapon on the ground: asked for, in the stead of the
	one the hand holds, if any; one pulled from afar flies to the hand first) */
	requests = vr_input_grab_request(&hand, &pulled);
	if (requests != vr_view.grab_requests)
	{
		vr_view.grab_requests = requests;
		if (hand >= 0 && hand < VR_HAND_COUNT && places->pending_hand == NONE && vr_view.flight_weapon == NONE &&
			(places->slot[hand] == NONE || places->slot[hand] != game.forced))
		{
			if (!pulled && vr_view.grab_target[hand] != NONE)
			{
				places->pending_hand = (short)hand;
				places->pending_weapon = vr_view.grab_target[hand];
				places->pending_time = game.now;
				platform_log("vr: the %s hand takes weapon %08lx%s", hand == VR_HAND_LEFT ? "left" : "right",
					vr_view.grab_target[hand], places->slot[hand] == NONE ? "" : ", its own laid down");
				network_vr_grab(unit->unit.player_index, vr_view.grab_target[hand],
					(short)(hand == VR_HAND_LEFT ? 0 : 1), FALSE, places->slot[hand]);
			}
			else if (pulled && vr_view.pull_target[hand] != NONE)
			{
				vr_flight_begin(vr_view.pull_target[hand], (short)hand);
			}
		}
	}
	vr_flight(places, unit, game.now);
	/* (the game reconciled with the places, their orders carried out; the
	input's hands as the places hold) */
	vr_places_game_read(&game, unit, local_player_index);
	vr_places_reconcile(places, &game, &orders);
	if (orders.off_end || (orders.ready != NONE && orders.ready == dual_wield_slot(vr_view.unit_index)))
		dual_wield_end(vr_view.unit_index);
	if (orders.ready != NONE)
		player_control_set_desired_weapon(vr_view.unit_index, orders.ready);
	if (orders.ready_hand != NONE)
	{
		vr_input_hand_takes(orders.ready_hand);
		vr_view.main_hand = orders.ready_hand;
	}
	if (orders.off_take != NONE && dual_wield_begin(vr_view.unit_index, orders.off_take))
	{
		vr_input_off_take();
		vr_haptic(vr_view.main_hand == VR_HAND_LEFT ? VR_HAND_RIGHT : VR_HAND_LEFT, 0.4f, 0.05f);
	}
	vr_view.bare = orders.bare;
	if (orders.bare)
		vr_input_hands_bare();
	else if (!vr_input_holding())
		vr_input_hand_takes(vr_view.main_hand);
	dual_wield_set_controls(vr_view.unit_index, vr_input_off_holding(&off_side, &trigger, &transfers) ? trigger : 0.0f,
		(boolean)vr_input_reload(VR_ROLE_OFF));
	if (vr_view.places_logged_current != game.current ||
		csmemcmp(vr_view.places_logged, places->slot, sizeof(vr_view.places_logged)) != 0)
	{
		csmemcpy(vr_view.places_logged, places->slot, sizeof(vr_view.places_logged));
		vr_view.places_logged_current = game.current;
		platform_log("vr: places: left hand %d, right hand %d, left shoulder %d, right shoulder %d (slot %d readied%s)",
			places->slot[VR_HAND_LEFT], places->slot[VR_HAND_RIGHT], places->slot[VR_PLACE_SHOULDER(VR_HAND_LEFT)],
			places->slot[VR_PLACE_SHOULDER(VR_HAND_RIGHT)], game.current, orders.bare ? ", the hands bare" : "");
	}
}

/* a weapon on the ground (none holds it) within each hand's reach, on foot:
the hand's grip within VR_GRAB_REACH of the weapon along its length
(vr_reach_weapon_ends: its bounding sphere is far wider than it), the
nearest, for the hand's grip to take; a hand that holds no weapon feels
one come within its reach, lightly */
static void vr_grab_reach(
	void)
{
	struct unit_datum *unit = unit_try_and_get(vr_view.unit_index);
	struct object_iterator iterator;
	real reach = VR_GRAB_REACH * vr_player_metre;
	real nearest[VR_HAND_COUNT];
	boolean was[VR_HAND_COUNT];
	int hand;

	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		was[hand] = vr_view.grab_reach[hand];
		vr_view.grab_reach[hand] = FALSE;
		vr_view.grab_target[hand] = NONE;
		nearest[hand] = reach * reach;
	}
	if (!unit || unit->object.parent_object_index != NONE || !vr_view.hand_aiming)
		return;
	object_iterator_new(&iterator, _object_mask_weapon, 0);
	while (object_iterator_next(&iterator))
	{
		struct item_datum *item = item_get(iterator.index);
		real_point3d butt, muzzle;

		if (item->object.parent_object_index != NONE ||
			!TEST_FLAG(item->object.flags, _object_connected_to_map_bit) ||
			TEST_FLAG(item->item.flags, _item_attached_to_unit_bit) ||
			distance_squared3d(&vr_view.head_camera.position, &item->object.position) >
			VR_GRAB_FROM * VR_GRAB_FROM * vr_player_metre * vr_player_metre)
		{
			continue;
		}
		vr_reach_weapon_ends(iterator.index, &butt, &muzzle);
		for (hand = 0; hand < VR_HAND_COUNT; hand++)
		{
			real distance;

			if (!vr_view.grip_valid[hand])
				continue;
			distance = network_vr_segment_distance_squared(&vr_view.grips[hand].position, &butt, &muzzle);
			if (distance < nearest[hand])
			{
				nearest[hand] = distance;
				vr_view.grab_reach[hand] = TRUE;
				vr_view.grab_target[hand] = iterator.index;
			}
		}
	}
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		if (vr_view.grab_reach[hand] && !was[hand] &&
			!(hand == vr_view.main_hand && (!vr_input_physical() || vr_input_holding())))
		{
			vr_haptic(hand, 0.15f, 0.02f);
		}
	}
}

/* where a hand takes hold of a vehicle to get in a seat: the driver's wheel or
sticks, the gunner's gun, else the middle of who would sit there. FALSE: the
seat has no place of its own */
static boolean vr_seat_handhold(
	long vehicle_index,
	short seat_index,
	real_point3d *place)
{
	long definition_index = object_get(vehicle_index)->definition_index;
	struct unit_seat *seat = TAG_BLOCK_GET_ELEMENT(&unit_definition_get(definition_index)->unit.seats, seat_index,
		struct unit_seat);
	long model_index = object_definition_get(definition_index)->object.model.index;
	struct model const *model = model_index == NONE ? NULL : model_definition_get(model_index);
	struct object_marker marker;
	short index;

	for (index = 0; model && index < model->nodes.count; index++)
	{
		char const *name = TAG_BLOCK_GET_ELEMENT(&model->nodes, index, struct model_node)->name;
		size_t length = strlen(name);

		if (TEST_FLAG(seat->flags, _unit_seat_driver_bit) ? strstr(name, "steering") != NULL :
			TEST_FLAG(seat->flags, _unit_seat_gunner_bit) && length >= 3 && !strcmp(name + length - 3, "gun"))
		{
			*place = object_get_node_matrix(vehicle_index, index)->position;
			return TRUE;
		}
	}
	if (object_get_marker_by_name(vehicle_index, seat->marker_name, &marker, 1) <= 0)
		return FALSE;
	/* (the game seats a body with its middle there) */
	*place = marker.matrix.position;
	return TRUE;
}

/* how far the hand is from taking hold there (world units, the more the worse
of two), or -1 out of its reach: near it, or stretched out toward it, over it as the player sees them.
A body stops at the vehicle's side, from where a wheel is further than any
arm */
static real vr_board_miss(
	short hand,
	real_point3d const *place)
{
	real_point3d const *grip = &vr_view.grips[hand].position;
	real_point3d const *eyes = &vr_view.head_camera.position;
	real_vector3d to_place, to_hand;
	real apart, along, far, off;

	if (!vr_view.grip_valid[hand])
		return -1.0f;
	apart = distance3d(grip, place);
	if (apart < VR_BOARD_REACH * vr_player_metre)
		return apart * VR_BOARD_NEARER;
	vector_from_points3d(eyes, place, &to_place);
	vector_from_points3d(eyes, grip, &to_hand);
	far = normalize3d(&to_place);
	along = dot_product3d(&to_hand, &to_place);
	if (far <= 0.0f || along < VR_BOARD_STRETCH * vr_player_metre || along > far ||
		apart > VR_BOARD_FAR * vr_player_metre)
	{
		return -1.0f;
	}
	off = (real)sqrt(MAX(dot_product3d(&to_hand, &to_hand) - along * along, 0.0f));
	return off < VR_BOARD_OFF * vr_player_metre ? off + apart * VR_BOARD_NEARER : -1.0f;
}

/* the hand holds nothing: no weapon nor one's fore-end, magazine, grenade or
helmet */
static boolean vr_board_hand_empty(
	short hand)
{
	int side;
	float trigger;
	unsigned long transfers;

	if (vr_input_grenade_held(hand) || vr_input_catch_held(hand) || vr_input_helmet()->held[hand])
		return FALSE;
	return hand == vr_view.main_hand ? vr_input_physical() && !vr_input_holding() :
		!vr_input_off_holding(&side, &trigger, &transfers) && !vr_input_magazine_held(NULL) && !vr_weapon_hands();
}

real vr_board_distance(
	long unit_index,
	long vehicle_index,
	short seat_index,
	real distance)
{
	real_point3d place;
	short hand;

	/* (a client's host chooses the seat itself, from where the player stands) */
	if (!vr_view.stereo || unit_index != vr_view.unit_index || !vr_view.hand_aiming || !config_boolean("vr.gestures") ||
		network_game_distributed_client() || !vr_seat_handhold(vehicle_index, seat_index, &place))
	{
		return distance;
	}
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		real miss = vr_board_hand_empty(hand) ? vr_board_miss(hand, &place) : -1.0f;

		if (miss >= 0.0f)
			distance = MIN(distance, miss * VR_BOARD_FIRST);
	}
	return distance;
}

/* how much of a blow from there each hand feels (0 to 1): the one on its side
of the head, the more the further aside it comes from; neither for one from
ahead or behind, which the game's own rumble tells in both */
static void vr_struck_hands(
	struct render_camera const *head,
	real_point3d const *from,
	real strength[VR_HAND_COUNT])
{
	real_vector3d right, way;
	real aside;

	strength[VR_HAND_LEFT] = strength[VR_HAND_RIGHT] = 0.0f;
	cross_product3d(&head->forward, &head->up, &right);
	vector_from_points3d(&head->position, from, &way);
	if (normalize3d(&right) <= 0.0f || normalize3d(&way) <= 0.0f)
		return;
	aside = dot_product3d(&way, &right);
	if (fabs(aside) < VR_STRUCK_ASIDE)
		return;
	strength[aside < 0.0f ? VR_HAND_LEFT : VR_HAND_RIGHT] = MIN(0.5f + (real)fabs(aside) * 0.6f, 1.0f);
}

/* how fast the player goes on foot, for the wind they hear (metres a second;
0 in a seat, a film or a pause) */
static real vr_wind_speed(
	void)
{
	struct unit_datum *unit = unit_try_and_get(vr_view.unit_index);

	if (!vr_view.wind || vr_view.cinematic || !unit || unit->object.parent_object_index != NONE ||
		TEST_FLAG(unit->object.damage_flags, _object_dead_bit) || !game_in_progress() || game_time_get_paused())
	{
		return 0.0f;
	}
	return magnitude3d(&unit->object.translational_velocity) * TICKS_PER_SECOND * 3.048f;
}

/* the player's shield, in both hands (vr_shield_felt.c); none in a film, a
pause or death */
static void vr_feel_shield(
	void)
{
	struct unit_datum const *unit = unit_try_and_get(vr_view.unit_index);
	boolean felt = vr_view.shield_feel && !vr_view.cinematic && unit && game_in_progress() &&
		!TEST_FLAG(unit->object.damage_flags, _object_dead_bit) && unit->object.maximum_shield_vitality > 0.0f;
	struct vr_shield_pulse pulse;
	short hand;

	if (felt && game_time_get_paused())
		return;
	if (!vr_shield_felt_update(&vr_view.shield_felt, felt ? vr_view.unit_index : NONE,
		felt ? unit->object.shield_vitality : 0.0f, vr_view.period, &pulse))
	{
		return;
	}
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		if (pulse.low)
			vr_haptic_low(hand, pulse.amplitude, pulse.seconds);
		else
			vr_haptic(hand, pulse.amplitude, pulse.seconds);
	}
	if (pulse.low && pulse.amplitude > 0.5f)
		platform_log("vr: the shield breaks, felt in both hands");
}

static boolean vr_faces_player(short local_player_index);

void vr_player_struck(
	short local_player_index,
	long attacker_index)
{
	real strength[VR_HAND_COUNT];
	real_point3d from;
	short hand;

	if (!vr_faces_player(local_player_index) || attacker_index == vr_view.unit_index ||
		!object_try_and_get(attacker_index))
	{
		return;
	}
	object_get_origin(attacker_index, &from);
	vr_struck_hands(&vr_view.head_camera, &from, strength);
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		if (strength[hand] > 0.0f)
			vr_haptic_low(hand, strength[hand], VR_STRUCK_SECONDS);
	}
}

/* the first-person hands' model, or NULL */
static struct model *vr_hands_model(
	void)
{
	struct game_globals *globals = scenario_get_game_globals();
	struct game_globals_first_person_interface const *hands;

	if (!globals || globals->first_person_interface.count <= 0)
		return NULL;
	hands = TAG_BLOCK_GET_ELEMENT(&globals->first_person_interface, 0, struct game_globals_first_person_interface);
	return hands->hands.index == NONE ? NULL : model_definition_get(hands->hands.index);
}

/* the punches with the fists since last seen, each at what that hand touches */
static void vr_punch_latch(
	void)
{
	int fist;

	for (fist = 0; fist < VR_HAND_COUNT; fist++)
	{
		float local[3];
		unsigned long punches = vr_input_punches(fist, local);
		real_vector3d velocity;
		real strength;

		if (punches == vr_view.punches[fist])
			continue;
		vr_view.punches[fist] = punches;
		vr_local_to_world(local, vr_view.frame_heading, velocity.n);
		strength = vr_fist_strength(magnitude3d(&velocity));
		vr_punch_strikes(fist, &vr_view.touch[fist], &velocity);
		vr_haptic(fist, 0.5f + 0.5f * strength, 0.05f + 0.09f * strength);
		platform_log("vr: the %s fist strikes %s %08lx at %.1f m/s", fist == VR_HAND_LEFT ? "left" : "right",
			vr_view.touch[fist].kind == VR_TOUCH_FOE ? "a foe," : "", vr_view.touch[fist].object_index,
			(double)magnitude3d(&velocity));
	}
}

/* a strike by hand since last seen: what that hand touches, kept until the
blow lands (before the next frame's touches, or the game's tick, whichever
comes first) */
static void vr_melee_latch(
	void)
{
	unsigned long strikes = vr_input_strikes();
	int hand = vr_input_melee_hand();

	vr_punch_latch();
	if (strikes == vr_view.strikes)
		return;
	vr_view.strikes = strikes;
	vr_view.strike.kind = VR_TOUCH_NONE;
	if (hand < 0 || hand >= VR_HAND_COUNT)
		return;
	vr_view.strike = vr_view.touch[hand];
	vr_haptic(hand, 0.8f, 0.06f);
	vr_twirl_begin((short)(hand != vr_view.main_hand));
	platform_log("vr: the %s hand strikes %s %08lx, %.0f cm along its weapon", hand == VR_HAND_LEFT ? "left" : "right",
		vr_view.strike.kind == VR_TOUCH_FOE ? "a foe," : "", vr_view.strike.object_index,
		vr_view.strike.along * 100.0f);
}

/* the melee pressed of late is a strike by hand (a button's has no hand) */
static boolean vr_strike_kept(
	void)
{
	vr_melee_latch();
	return vr_input_melee_hand() >= 0 && vr_view.strike.kind != VR_TOUCH_NONE;
}

/* ... and the unit's */
static boolean vr_struck(
	long unit_index)
{
	return vr_strike_kept() && vr_view.stereo && unit_index != NONE && unit_index == vr_view.unit_index;
}

/* a place and a way of a drawn weapon, where the player has them
(vr_solid_camera, back) */
static void vr_solid_undone(
	int hand,
	real_point3d *place,
	real_vector3d *way)
{
	struct render_camera drawn;
	real_vector3d from;
	float back[4], local[3], turned[3];

	if (!vr_view.solid[hand].moved)
		return;
	back[0] = -vr_view.solid[hand].turn[0];
	back[1] = -vr_view.solid[hand].turn[1];
	back[2] = -vr_view.solid[hand].turn[2];
	back[3] = vr_view.solid[hand].turn[3];
	vr_solid_camera(hand, &vr_view.grips[hand], &drawn);
	vector_from_points3d(&drawn.position, place, &from);
	vr_world_to_local(from.n, vr_view.frame_heading, local);
	vr_rotate(back, local, turned);
	vr_local_to_world(turned, vr_view.frame_heading, from.n);
	point_from_line3d(&vr_view.grips[hand].position, &from, 1.0f, place);
	vr_world_to_local(way->n, vr_view.frame_heading, local);
	vr_rotate(back, local, turned);
	vr_local_to_world(turned, vr_view.frame_heading, way->n);
}

/* what each hand that moves touches, on foot, while the player may strike
(the last melee is over, but for a closed fist, which waits for none; no zoom,
no weapon in hand that strikes nothing) */
static void vr_melee_update(
	short local_player_index)
{
	struct unit_datum *unit = unit_try_and_get(vr_view.unit_index);
	long weapon_index = vr_held_weapon();
	struct object_marker head;
	boolean able = unit && unit->object.type == _object_type_biped && unit->object.parent_object_index == NONE &&
		!TEST_FLAG(unit->object.damage_flags, _object_dead_bit) && unit->unit.current_zoom_level == NONE &&
		!vr_view.cinematic && vr_view.gestures && (weapon_index == NONE || !weapon_prevents_melee_attack(weapon_index)) &&
		object_get_marker_by_name(vr_view.unit_index, "head", &head, 1) > 0;
	int hand;

	vr_melee_latch();
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		boolean other = hand != vr_view.main_hand;
		struct vr_melee_hand held;
		float way[3];
		short weapon = (short)(local_player_index + (other ? FIRST_PERSON_WEAPON_OTHER_HAND : 0));

		vr_view.touch[hand].kind = VR_TOUCH_NONE;
		/* (an energy sword cuts by itself: vr_sword.c) */
		if (!able || !vr_view.grip_valid[hand] || !vr_input_stirring(hand) || vr_sword_held(hand) ||
			(((struct biped_datum *)unit)->biped.player_melee_ticks && !vr_input_fist(hand)))
		{
			continue;
		}
		held.grip = vr_view.grips[hand].position;
		held.armed = other ? vr_view.other_valid : vr_view.weapon_in_hand && !vr_view.bare;
		held.muzzle = other ? vr_view.other_muzzle : vr_view.muzzle;
		held.barrel = other ? vr_view.other_barrel : vr_view.barrel;
		vr_input_fist_way(hand, way);
		vr_local_to_world(way, vr_view.frame_heading, held.thrust.n);
		vr_solid_undone(hand, &held.muzzle, &held.barrel);
		vr_melee_way(other, held.armed ? first_person_weapon_get_animation_graph(weapon) : NULL, vr_hands_model(),
			held.armed ? first_person_weapon_get_melee_animation(weapon) : NULL, hand == VR_HAND_LEFT,
			vr_view.strike_way[hand]);
		vr_melee_touch(vr_view.unit_index, &vr_view.head_camera.position, &head.matrix.position, &held, vr_player_metre,
			&vr_view.touch[hand]);
	}
}

/* whether each hand reaches the seat that the action would take, on foot
(player_examine_nearby_vehicle's choice, by vr_board_distance the hand's own
where this machine decides), so that the grip there is a press of the action
to any server. An empty hand feels it come within its reach, lightly */
static void vr_board_reach(
	void)
{
	struct unit_datum *unit = unit_try_and_get(vr_view.unit_index);
	struct unit_datum *vehicle;
	struct player_datum *player;
	real_point3d place;
	boolean was;
	boolean near_seat = FALSE;
	short hand;

	if (unit && unit->object.parent_object_index == NONE && unit->unit.player_index != NONE && vr_view.hand_aiming &&
		!vr_view.cinematic && config_boolean("vr.gestures"))
	{
		player = player_get(unit->unit.player_index);
		if (player->action_result == _player_action_result_enter_vehicle ||
			player->action_result == _player_action_result_evict_from_vehicle)
		{
			vehicle = (struct unit_datum *)object_try_and_get_and_verify_type(player->action_object_index,
				_object_mask_vehicle);
			near_seat = vehicle && player->action_seat_index >= 0 &&
				player->action_seat_index < unit_definition_get(vehicle->definition_index)->unit.seats.count &&
				vr_seat_handhold(player->action_object_index, player->action_seat_index, &place);
		}
	}
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		was = vr_view.board_reach[hand];
		/* (a weapon in the hand's reach comes before a seat that it only
		stretches toward) */
		vr_view.board_reach[hand] = near_seat && vr_board_miss(hand, &place) >= 0.0f &&
			(!vr_view.grab_reach[hand] ||
				distance3d(&vr_view.grips[hand].position, &place) < VR_BOARD_REACH * vr_player_metre);
		if (vr_view.board_reach[hand] && !was && vr_board_hand_empty(hand))
			vr_haptic(hand, 0.15f, 0.02f);
	}
}

/* the weapon the unit aims: its own, or in a gunner's seat the vehicle's
(as the HUD's crosshair takes it, hud_weapon.c) */
static long vr_aimed_weapon(
	void)
{
	long weapon_index = vr_held_weapon();
	struct unit_datum *unit = unit_try_and_get(vr_view.unit_index);
	struct unit_datum *parent;
	struct unit_seat const *seat;

	if (weapon_index != NONE || !unit || unit->object.parent_object_index == NONE ||
		unit->unit.parent_seat_index == NONE)
	{
		return weapon_index;
	}
	parent = unit_get(unit->object.parent_object_index);
	seat = TAG_BLOCK_GET_ELEMENT(&unit_definition_get(parent->definition_index)->unit.seats,
		unit->unit.parent_seat_index, struct unit_seat);
	if (!TEST_FLAG(seat->flags, _unit_seat_gunner_bit) || parent->unit.current_weapon_index == NONE)
		return NONE;
	return unit_inventory_get_weapon(unit->object.parent_object_index, parent->unit.current_weapon_index);
}

/* a weapon's type's name in vr.weapon_trim: its tag's own */
static char const *vr_trim_weapon(
	long definition_index)
{
	char const *name = tag_get_name(definition_index), *last = strrchr(name, '\\');

	return last ? last + 1 : name;
}

/* what is learnt of a weapon's type's model, and how its player has it in the
hand, or NULL */
static struct vr_weapon_fit *vr_weapon_fit(
	long weapon_index)
{
	long definition_index;
	short index;

	if (weapon_index == NONE)
		return NULL;
	definition_index = object_get(weapon_index)->definition_index;
	for (index = 0; index < VR_WEAPON_FITS; index++)
	{
		struct vr_weapon_fit *fit = &vr_view.fits[index];

		if (!fit->valid || fit->definition_index != definition_index)
			continue;
		if (fit->trim_read != config_changes() + 1)
		{
			int bad = vr_trim_read(config_string("vr.weapon_trim"), vr_trim_weapon(definition_index), &fit->trim);

			if (bad)
				platform_log("vr: %d of vr.weapon_trim's weapons not understood, left out", bad);
			fit->trim_read = config_changes() + 1;
		}
		return fit;
	}
	return NULL;
}

/* the weapon's grip from its camera in the hand that holds it: the palm of
the model's right hand, or of that hand mirrored across the barrel's upright
plane (vr_arms_mirror); from where the player has the weapon in it (vr_trim.c) */
static void vr_weapon_held_grip(
	struct vr_weapon_fit const *fit,
	boolean left,
	float grip[3])
{
	float moved[3];
	int axis;

	memcpy(grip, fit->grip, sizeof(fit->grip));
	if (left)
		grip[0] = 2.0f * fit->muzzle[0] - grip[0];
	vr_trim_offset(&fit->trim, left, moved);
	for (axis = 0; axis < 3; axis++)
		grip[axis] -= moved[axis];
}

/* a hand's aim as the weapon in it has it */
static void vr_trim_aim(
	long weapon_index,
	boolean left,
	float aim[4])
{
	struct vr_weapon_fit const *fit = vr_weapon_fit(weapon_index);

	if (fit)
		vr_trim_turn(&fit->trim, left, aim);
}

/* where a hand points (vr_hand_pointing) as the weapon it holds lies in it,
the one in hand or the other hand's own; an empty hand's is its own */
static void vr_weapon_pointing(
	struct vr_frame const *frame,
	int hand,
	float orientation[4])
{
	struct vr_hand holds = frame->hand[hand];

	vr_trim_aim(hand != vr_view.main_hand ? dual_wield_weapon(vr_view.unit_index) : vr_view.bare ? NONE : vr_held_weapon(),
		hand == VR_HAND_LEFT, holds.aim.orientation);
	vr_hand_pointing(&holds, vr_view.aim_pitch, orientation);
	vr_solid_turned_to(hand, orientation);
}

/* a length of the weapon's model in the player's metres: the model is as
large as the world looks (vr.world_scale) */
static void vr_weapon_scaled(
	float offset[3])
{
	int axis;

	for (axis = 0; axis < 3; axis++)
		offset[axis] *= vr_world_scale;
}

/* the weapon as the hand holds it (LOCAL space): `model`, the aim turned so
that the first-person model's barrel lies along the aim, and the muzzle's
offset from the grip (vr_weapon_muzzle, until the model's is learnt); `left`,
in the left hand. In either hand the model is as the right hand holds it, never mirrored (the
arms are: vr_arms_mirror) */
static void vr_weapon_in_hand(
	long weapon_index,
	boolean left,
	float const aim[4],
	float model[4],
	float muzzle[3])
{
	static float const local_forward[3] = { 0.0f, 0.0f, -1.0f };
	struct vr_weapon_fit const *fit = vr_weapon_fit(weapon_index);
	float turn[4], from_grip[3], grip[3];
	int axis;

	if (!fit)
	{
		memcpy(model, aim, sizeof(float) * 4);
		vr_rotate(aim, vr_weapon_muzzle, muzzle);
		vr_weapon_scaled(muzzle);
		return;
	}
	vr_quaternion_between(fit->forward, local_forward, turn);
	vr_quaternion_multiply(aim, turn, model);
	/* (the camera is the fit's grip behind the grip, the muzzle where it
	holds it) */
	vr_weapon_held_grip(fit, left, grip);
	for (axis = 0; axis < 3; axis++)
		from_grip[axis] = fit->muzzle[axis] - grip[axis];
	vr_rotate(model, from_grip, muzzle);
	vr_weapon_scaled(muzzle);
}

/* the camera's offset to the grip of the weapon as `model` turns it */
static void vr_weapon_grip_turned(
	long weapon_index,
	boolean left,
	float const model[4],
	float grip[3])
{
	struct vr_weapon_fit const *fit = vr_weapon_fit(weapon_index);
	float held[3];

	if (fit)
		vr_weapon_held_grip(fit, left, held);
	vr_rotate(model, fit ? held : vr_weapon_grip, grip);
	vr_weapon_scaled(grip);
}

/* the weapon in hand's trim set with the hands (vr.trim, vr_trim.c), written to
vr.weapon_trim as it is let go of. Not with the other hand on the weapon or
with one of its own; it ends by that hand's trigger, or unused */
static void vr_trim_update(
	struct vr_frame const *frame)
{
	struct vr_hand const *main_hand = &frame->hand[vr_view.main_hand], *free_hand = &frame->hand[!vr_view.main_hand];
	long weapon_index = vr_view.weapon_in_hand && !vr_view.bare && dual_wield_weapon(vr_view.unit_index) == NONE ?
		vr_held_weapon() : NONE;
	struct vr_weapon_fit *fit = vr_view.trim_on || vr_view.trim_hand.on ? vr_weapon_fit(weapon_index) : NULL;
	boolean able = fit && vr_view.trim_on && frame->controllers && main_hand->tracked && free_hand->tracked &&
		(vr_view.trim_hand.on || (!vr_weapon_hands() && !vr_view.fore)) && !game_time_get_paused();
	struct vr_trim_frame hands;
	struct vr_trim none;
	int did;

	hands.weapon = fit ? vr_trim_weapon(fit->definition_index) : "";
	hands.on = vr_view.trim_on;
	hands.seconds = game_time_get_paused() ? 0.0f : frame->display_period;
	hands.main_place = main_hand->grip.position;
	hands.main_aim = main_hand->aim.orientation;
	hands.free_place = free_hand->grip.position;
	hands.free_turn = free_hand->grip.orientation;
	hands.left = vr_view.main_hand == VR_HAND_LEFT;
	hands.grip = (free_hand->buttons & VR_BUTTON_GRIP) != 0;
	hands.trigger = (free_hand->buttons & VR_BUTTON_TRIGGER) != 0;
	hands.pitch = vr_view.aim_pitch;
	did = vr_trim_hands(&vr_view.trim_hand, &hands, able, fit ? &fit->trim : &none);
	/* (its grip and trigger are the game's again once it has let go of them) */
	vr_view.trimming = able || (vr_view.trimming && (hands.grip || hands.trigger));
	if (did & VR_TRIM_TAKEN)
		vr_haptic(!vr_view.main_hand, 0.3f, 0.03f);
	/* (the weapon it was about, which may have left the hand) */
	if (did & (VR_TRIM_KEPT | VR_TRIM_RESET))
	{
		char const *weapon = vr_view.trim_hand.name;
		struct vr_trim trim = vr_view.trim_hand.has;
		char text[VR_TRIM_TEXT];

		if (!vr_trim_write(config_string("vr.weapon_trim"), weapon, &trim, text, sizeof(text)) ||
			!config_write("vr.weapon_trim", text))
		{
			platform_log("vr: vr.weapon_trim not written to config.toml");
		}
		vr_haptic(vr_view.main_hand, 0.3f, 0.03f);
		platform_log("vr: the %s in the hand: %.1f degrees up, %.1f to the right, %.1f cm ahead, %.1f up, %.1f to the right",
			weapon, (double)trim.pitch, (double)trim.yaw, (double)trim.ahead, (double)trim.up, (double)trim.right);
	}
	if (did & VR_TRIM_DONE)
	{
		config_write("vr.trim", "false");
		vr_haptic(VR_HAND_LEFT, 0.4f, 0.06f);
		vr_haptic(VR_HAND_RIGHT, 0.4f, 0.06f);
		platform_log("vr: the weapons' trim is set");
	}
}

/* ---------- the eyes */

/* the unit moved by `moved` (LOCAL x and z) while it walked after the head:
that is the walk, and the body's, as far as it brings the body under the head.
Something else moves the unit too (a push, a floor that carries it): of such a
move, only its way toward the head. The body is never further from the head
after it than before, or than a walk begins at: carried off by all that moved
the unit, it had the unit walk for as many metres by itself, and the player see
their body beside them */
static void vr_room_walked(
	float const head[2],
	float const moved[2],
	float body[2])
{
	float to[2], left[2], apart, share;

	to[0] = head[0] - body[0];
	to[1] = head[1] - body[1];
	left[0] = to[0] - moved[0];
	left[1] = to[1] - moved[1];
	apart = to[0] * to[0] + to[1] * to[1];
	if (left[0] * left[0] + left[1] * left[1] <= MAX(apart, VR_ROOM_NEAR * VR_ROOM_NEAR))
	{
		body[0] += moved[0];
		body[1] += moved[1];
		return;
	}
	share = apart > 0.0f ? (moved[0] * to[0] + moved[1] * to[1]) / apart : 0.0f;
	share = share < 0.0f ? 0.0f : share > 1.0f ? 1.0f : share;
	body[0] += to[0] * share;
	body[1] += to[1] * share;
}

/* the unit went `way` (metres) by the stick, the hook or a flight, which are
no walk after the head: the body comes under the head by VR_ROOM_SLIP of it. A
player who plays with the stick drifts across the room, 10 cm and more from
where the stick was first pushed for a fifth of the time, and saw their body
beside them for as long as they pushed; so little of the way turns it by less
than two degrees */
static void vr_room_slip(
	float const head[2],
	float way,
	float body[2])
{
	float to[2], apart, share;

	to[0] = head[0] - body[0];
	to[1] = head[1] - body[1];
	apart = (float)sqrt(to[0] * to[0] + to[1] * to[1]);
	if (!(apart > 0.0f))
		return;
	share = MIN(VR_ROOM_SLIP * way / apart, 1.0f);
	body[0] += to[0] * share;
	body[1] += to[1] * share;
}

/* room scale (vr.roomscale): the body's place under the head, in LOCAL
space. It is set under the head as the player starts a thing (stands up
on foot, sits, a cinematic's shot begins, dies). On foot the unit walks
after the head (vr_input.c), and while it does, its camera's moves carry
the body along, so that the room stays still around the head; anywhere
else the body stays. The stick's moves are not such moves: pushed, or the
unit still coming to rest after it (VR_ROOM_SETTLE), it does not walk after
the head and carries no body, or what the stick walked would be walked back
when it is let go. The head's reach from the body: a lean in a seat, a
step on foot, the room elsewhere (without room scale, a lean from the
room's centre). Nor are the grappling hook's moves, and a flight begun by the
stick or the hook goes on by itself: the body waits for the ground, and on a
vehicle that carries the player for it to stand */
static float vr_room_follow(
	struct vr_frame const *frame,
	short local_player_index,
	real_point3d const *anchor,
	real heading)
{
	long player_index = local_player_get_player_index(local_player_index);
	long unit_index = player_index == NONE ? NONE : player_get(player_index)->unit_index;
	struct unit_datum *unit = unit_index == NONE ? NULL : unit_try_and_get(unit_index);
	short state = vr_view.cinematic ? _vr_room_cinematic : !unit ? _vr_room_none :
		unit->object.parent_object_index != NONE ? _vr_room_seated : _vr_room_on_foot;
	struct biped_datum const *biped = state == _vr_room_on_foot && unit->object.type == _object_type_biped ?
		(struct biped_datum const *)unit : NULL;
	boolean walked, airborne = biped && TEST_FLAG(biped->biped.flags, _biped_airborne_bit);
	boolean carried = biped && biped->biped.riding_ticks > 0 &&
		magnitude_squared3d(&biped->biped.riding_velocity) > VR_ROOM_CARRIED * VR_ROOM_CARRIED;

	/* (the unit walked, or coasts after a walk) */
	if (vr_view.room && vr_input_room_walking())
		vr_view.room_coast = VR_ROOM_COAST;
	else
		vr_view.room_coast -= frame->display_period > 0.0f ? frame->display_period : 1.0f / 90.0f;
	if (vr_input_stick_moving() || vr_hook_flying() || carried)
	{
		vr_view.room_settle = VR_ROOM_SETTLE;
		vr_view.room_coast = 0.0f;
	}
	else if (vr_view.room_settle > 0.0f && !airborne)
	{
		vr_view.room_settle -= frame->display_period > 0.0f ? frame->display_period : 1.0f / 90.0f;
	}
	walked = vr_view.room_coast > 0.0f;

	vr_view.room = FALSE;
	if (!vr_view.room_scale)
	{
		vr_view.room_body[0] = vr_view.room_body[1] = 0.0f;
		vr_view.room_body_height = 0.0f;
		vr_view.room_valid = FALSE;
		vr_view.room_anchor_valid = FALSE;
		return VR_HEAD_REACH;
	}
	/* (a recentre moves LOCAL's origin to the player: the body is there, as
	it was when they sat down) */
	if (!vr_view.room_valid || state != vr_view.room_state || vr_view.room_recentres != frame->recentres)
	{
		vr_view.room_recentres = frame->recentres;
		vr_view.room_body[0] = frame->head.position[0];
		vr_view.room_body[1] = frame->head.position[2];
		vr_view.room_body_height = state == _vr_room_seated ? frame->head.position[1] : 0.0f;
		vr_view.room_valid = TRUE;
		vr_view.room_state = state;
		vr_view.room_coast = 0.0f;
		walked = FALSE;
	}
	if (vr_view.room_anchor_valid && (walked || (state == _vr_room_on_foot && !carried)))
	{
		real_vector3d moved;
		float world[3], local[3], head[2];

		vector_from_points3d(&vr_view.room_anchor, anchor, &moved);
		moved.k = 0.0f;
		if (magnitude_squared3d(&moved) < VR_ROOM_JUMP * VR_ROOM_JUMP)
		{
			world[0] = (float)(moved.i / vr_player_metre);
			world[1] = (float)(moved.j / vr_player_metre);
			world[2] = 0.0f;
			vr_world_to_local(world, heading, local);
			local[1] = local[2];
			head[0] = frame->head.position[0];
			head[1] = frame->head.position[2];
			if (walked)
				vr_room_walked(head, local, vr_view.room_body);
			else
				vr_room_slip(head, (float)sqrt(local[0] * local[0] + local[1] * local[1]), vr_view.room_body);
		}
	}
	vr_view.room_anchor = *anchor;
	vr_view.room_anchor_valid = TRUE;
	vr_view.room = state == _vr_room_on_foot;
	return state == _vr_room_seated ? VR_HEAD_REACH : state == _vr_room_on_foot ? VR_ROOM_REACH : VR_ROOM_ANYWHERE;
}

/* a cinematic's heading: each shot is seen ahead of where the head faced
as it began, and turns as its camera turns; at a cut (the camera moved or
turned further than it does in a frame) the eyes blink (moistman42069's
way) */
static real vr_cinematic_heading(
	struct vr_frame const *frame,
	struct render_camera const *camera)
{
	static float const local_forward[3] = { 0.0f, 0.0f, -1.0f };
	float head[3], forward[3];
	real yaw = vr_yaw_of(camera->forward.n, 0.0f);

	if (!vr_view.cinematic ||
		distance_squared3d(&camera->position, &vr_view.cinematic_position) > VR_CUT_DISTANCE * VR_CUT_DISTANCE ||
		fabs(vr_wrap_angle(yaw - vr_view.cinematic_yaw)) > VR_CUT_TURN)
	{
		vr_rotate(frame->head.orientation, local_forward, head);
		vr_local_to_world(head, 0.0f, forward);
		vr_view.cinematic_head_yaw = vr_yaw_of(forward, 0.0f);
		vr_view.room_valid = FALSE;
		vr_blink(VR_CUT_BLINK);
	}
	vr_view.cinematic = TRUE;
	vr_view.cinematic_position = camera->position;
	vr_view.cinematic_yaw = yaw;
	return vr_wrap_angle(yaw - vr_view.cinematic_head_yaw);
}

/* how much of the way `vector` from a point the head may go: to a margin
short of the first wall, floor or ceiling (the eyes beside the head and the
near plane stay out of it too) */
static real vr_head_way(
	real_point3d const *from,
	real_vector3d const *vector)
{
	real length = magnitude3d(vector), allowed;
	real_vector3d further;
	struct collision_result collision;

	if (length < 1e-4f)
		return 1.0f;
	scale_vector3d(vector, (length + VR_WALL_MARGIN) / length, &further);
	if (!collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit),
		from, &further, NONE, &collision))
	{
		return 1.0f;
	}
	allowed = collision.t * (length + VR_WALL_MARGIN) - VR_WALL_MARGIN;
	return allowed > 0.0f ? allowed / length : 0.0f;
}

/* the head's offset from the origin (LOCAL metres), limited to a lean and
stopped short of the walls around the game's own camera (`camera`, inside the
unit wherever it is): up or down first, then to the side. A head that rises
while its unit may not, under a low ceiling, stops there */
static void vr_head_offset(
	struct vr_frame const *frame,
	real_point3d const *camera,
	real_point3d const *anchor,
	real heading,
	float reach,
	float offset[3])
{
	real_vector3d vector;
	real_point3d from = *camera;
	float world[3], way;

	offset[0] = frame->head.position[0] - vr_view.room_body[0];
	offset[1] = frame->head.position[1] - vr_view.room_body_height;
	offset[2] = frame->head.position[2] - vr_view.room_body[1];
	/* (on foot the body follows the head across the room, not up and down:
	a crouch, however deep, is the head's own, and the walls test below
	keeps it off the floor) */
	if (reach == VR_ROOM_REACH)
	{
		float height = offset[1];

		offset[1] = 0.0f;
		vr_limit_reach(offset, reach);
		offset[1] = height;
	}
	else
	{
		vr_limit_reach(offset, reach);
	}
	vr_local_to_world(offset, heading, world);
	vector.i = vector.j = 0.0f;
	vector.k = anchor->z + world[2] * vr_player_metre - camera->z;
	way = (float)vr_head_way(&from, &vector);
	from.z += vector.k * way;
	if (way < 1.0f)
		offset[1] = (float)((from.z - anchor->z) / vr_player_metre);
	vector.i = world[0] * vr_player_metre;
	vector.j = world[1] * vr_player_metre;
	vector.k = 0.0f;
	way = (float)vr_head_way(&from, &vector);
	offset[0] *= way;
	offset[2] *= way;
}

/* vr.eye_height, on foot: where the eyes are over the unit's feet.
"chief": at the game's camera (the Master Chief's eyes, 0.62 world units,
1.89 m, its crouch included) while the head is at its standing height
(vr_input.c's: standing, or a seated player sitting), as much lower as the
head is below that, and as much higher in a jump or on the toes. The
player's own crouch (vr_input.c makes it the unit's) lowers the eyes by the
head alone, down and up, and the button's by the unit's crouch; both do not
add up, the eyes going to the lower of the two. The eyes and the body the player sees (the legs, the
arms' shoulders) are then the cyborg's, whatever the player's height.
"player": as high over the ground as the player's eyes are over the floor
(the runtime's STAGE): the cyborg is a head taller than most players, whose
eyes then sit at its chest; the unit's crouch lowers them as it lowers the
game's camera, in proportion to the player's height (the crouching camera
is 57% of the standing one), less what the head has already gone down. The
game's own camera, its shots and its collision are unchanged either way */
static void vr_eye_height(
	struct vr_frame const *frame,
	short local_player_index,
	real_point3d *anchor)
{
	long unit_index = player_control_get_unit_index(local_player_index);
	struct biped_datum *biped = unit_index == NONE ? NULL : biped_try_and_get(unit_index);
	struct biped_definition const *definition;
	real crouch, height, camera_lowered, lowered, ducked;
	float standing;
	long tick;
	int crouched, button;

	if (!vr_input_standing(&standing))
		standing = frame->head.position[1];
	/* (a seated player got up) */
	if (!vr_view.eye_height_player && vr_view.eye_crouch_tick != NONE && standing - vr_view.standing > VR_STANDING_BLINK)
		vr_blink(VR_CUT_BLINK);
	vr_view.standing = standing;
	if ((vr_view.eye_height_player && !frame->floor_known) || !biped ||
		biped->object.parent_object_index != NONE || TEST_FLAG(biped->object.damage_flags, _object_dead_bit) ||
		director_get_perspective(local_player_index) != _director_perspective_first_person)
	{
		vr_view.eye_crouch_tick = NONE;
		return;
	}
	definition = biped_definition_get(biped->definition_index);
	tick = game_time_get();
	if (tick != vr_view.eye_crouch_tick)
	{
		vr_view.eye_crouch[0] = vr_view.eye_crouch_tick == NONE ? biped->biped.crouch : vr_view.eye_crouch[1];
		vr_view.eye_crouch[1] = biped->biped.crouch;
		vr_view.eye_crouch_tick = tick;
	}
	crouch = vr_view.eye_crouch[0] + (vr_view.eye_crouch[1] - vr_view.eye_crouch[0]) * render_interpolation_fraction();
	height = (1.0f - crouch) * definition->biped.standing_camera_height +
		crouch * definition->biped.crouching_camera_height;
	if (!(definition->biped.standing_camera_height > 0.0f) || !(height > 0.0f))
		return;
	crouched = vr_input_crouching(&button);
	camera_lowered = definition->biped.standing_camera_height - height;
	lowered = camera_lowered * vr_crouch_share(&vr_view.crouch_eyes, crouch, crouched, button,
		definition->biped.runtime_crouch_transition_velocity * TICKS_PER_SECOND, vr_view.period);
	if (!vr_view.eye_height_player)
	{
		/* (world units: how far the unit's crouch lowers the eyes, and how
		far the head is below its standing height, which the head's own offset
		lowers them by, vr_head_offset: the lesser of the two is given back,
		and all that the camera is lowered by for the head's crouch) */
		ducked = (standing - frame->head.position[1]) * vr_player_metre;
		anchor->z += camera_lowered - lowered + (ducked < 0.0f ? 0.0f : ducked < lowered ? ducked : lowered) -
			standing * vr_player_metre;
		return;
	}
	/* (in metres: how far the unit's crouch lowers the player's eyes, and
	how far the head is below where it stood as the runtime last centred) */
	lowered = frame->floor_height * lowered / definition->biped.standing_camera_height;
	ducked = frame->head.position[1] < 0.0f ? -frame->head.position[1] : 0.0f;
	anchor->z += (frame->floor_height - (lowered > ducked ? lowered - ducked : 0.0f)) * vr_player_metre - height;
}

/* on a vehicle that a foe drives (vr_board.c), once the eyes' height is known:
the eyes' place there, the heading turned as the vehicle has turned, and as the
room's the one that the player got on at, so that the head leans over a place
that stays. TRUE: so */
static boolean vr_board_eyes(
	real_point3d *camera,
	real_point3d *anchor,
	real *heading)
{
	struct biped_datum const *biped = biped_try_and_get(vr_view.unit_index);
	struct biped_definition const *definition;
	real_point3d base = *camera, eyes;
	real turned;

	if (!biped)
		return FALSE;
	/* (where one who stands has them) */
	definition = biped_definition_get(biped->definition_index);
	base.z += (definition->biped.standing_camera_height - definition->biped.crouching_camera_height) *
		(vr_view.eye_crouch[0] + (vr_view.eye_crouch[1] - vr_view.eye_crouch[0]) * render_interpolation_fraction());
	if (!vr_board_view(&base, vr_view.period, &eyes, &turned))
		return FALSE;
	anchor->x += eyes.x - base.x;
	anchor->y += eyes.y - base.y;
	anchor->z += eyes.z - base.z;
	*camera = eyes;
	*heading = vr_wrap_angle(*heading + turned);
	vr_view.heading = vr_wrap_angle(vr_view.heading + turned);
	return TRUE;
}

/* a view from `pose` (its offset taken as `offset` from the anchor) */
static void vr_camera_from_pose(
	struct render_camera *camera,
	struct vr_pose const *pose,
	float const offset[3],
	real_point3d const *anchor,
	real heading)
{
	static float const origin[3] = { 0.0f, 0.0f, 0.0f };
	struct vr_pose moved = *pose;

	moved.position[0] = offset[0];
	moved.position[1] = offset[1];
	moved.position[2] = offset[2];
	vr_pose_view(&moved, origin, anchor->n, heading, camera->position.n, camera->forward.n, camera->up.n);
	/* the bounds are tangents of a 90-degree field (vr_fov_bounds) */
	camera->vertical_field_of_view = _pi * 0.5f;
}

/* the heading the eyes turn from: the one the head aims with; else (no
player aims: the main menu's scene, a game's first frame) the game camera's
less the head's yaw as the view began, so that the head turns about the
scene, which turns as the camera does (taken again at a recentre) */
static real vr_heading(
	struct vr_frame const *frame,
	struct render_camera const *camera)
{
	static float const local_forward[3] = { 0.0f, 0.0f, -1.0f };
	float head[3], forward[3];

	if (vr_view.heading_valid)
		return vr_view.heading;
	if (!vr_view.unaimed_valid || vr_view.unaimed_recentres != frame->recentres)
	{
		vr_rotate(frame->head.orientation, local_forward, head);
		vr_local_to_world(head, 0.0f, forward);
		vr_view.unaimed_head_yaw = vr_yaw_of(forward, 0.0f);
		vr_view.unaimed_recentres = frame->recentres;
		vr_view.unaimed_valid = TRUE;
	}
	return vr_wrap_angle(vr_yaw_of(camera->forward.n, 0.0f) - vr_view.unaimed_head_yaw);
}

/* the heading behind a vehicle (the director's following camera) while
the facing turns it (the drive's steering, the main hand's stick): the
game's camera as drawn this frame (blended between the ticks,
render_interpolation.c), turned from it as the heading is from the facing.
The heading itself follows the facing a frame late, and the drive takes
the facing from the vehicle's yaw as the last tick left it: the view
turned in steps, one a tick, ahead of the camera whose place goes round
the vehicle as the drawn camera faces. Else the heading */
static real vr_chase_heading(
	struct vr_frame const *frame,
	struct render_window const *player)
{
	struct observer_result const *camera;

	if (!vr_view.heading_valid || !(vr_view.driving || vr_view.seat_stick) ||
		director_get_perspective(player->local_player_index) != _director_perspective_third_person)
	{
		return vr_heading(frame, &player->render_camera);
	}
	/* (the frame's blend again: main_game_render has taken this frame's
	snapshot, so it is the same camera) */
	camera = render_interpolation_camera(player->local_player_index,
		observer_get_camera(player->local_player_index));
	if (!camera)
		return vr_view.heading;
	return vr_wrap_angle(vr_yaw_of(camera->forward.n, vr_view.set_yaw) +
		vr_wrap_angle(vr_view.heading - vr_view.set_yaw));
}

/* the HUD panel's field (vr.hud_width, as vr_openxr.c places it): x and y
each half the width at 15 m over 15 m, in the bounds' units for the HUD
window's aspect */
static void vr_hud_bounds(
	struct render_camera const *camera,
	real_rectangle2d *bounds)
{
	real width = (real)config_real("vr.hud_width");
	real aspect = (real)(camera->viewport_bounds.x1 - camera->viewport_bounds.x0) /
		(real)(camera->viewport_bounds.y1 - camera->viewport_bounds.y0);
	real tangent;

	if (!(width >= 0.2f && width <= 100.0f))
		width = 10.0f;
	/* (vr.hud_width is the width at 15 m, whatever the distance) */
	tangent = width * 0.5f / 15.0f;
	bounds->x0 = -tangent / aspect;
	bounds->x1 = tangent / aspect;
	/* (the panel is 4:3: its height is three quarters of its width) */
	bounds->y0 = -tangent * 0.75f;
	bounds->y1 = tangent * 0.75f;
}

static void vr_shot_origin(struct render_camera const *muzzle, real_point3d const *hand, real_point3d *origin);

/* whether a hand `distance` metres from where the game seats it lies there:
taken near, kept a little further */
static boolean vr_seat_near(
	boolean held,
	real distance)
{
	return distance < (held ? VR_SEAT_HOLD_KEEP : VR_SEAT_HOLD_REACH);
}

/* how far a hand is on a vehicle's control, from `hold`, `seconds` on, as
it takes hold and lets go */
static real vr_seat_hold_eased(
	real hold,
	boolean held,
	real seconds)
{
	hold += (held ? seconds : -seconds) / VR_SEAT_HOLD_SECONDS;
	return PIN(hold, 0.0f, 1.0f);
}

/* where the game seats a hand on the vehicle's controls: the palm of its
node ("bip01 l hand"), the model's own left the player's; FALSE: a model
without it */
static boolean vr_seat_hand_place(
	long unit_index,
	short hand,
	real_point3d *place)
{
	struct object_datum *object = object_try_and_get(unit_index);
	struct object_definition *definition = object ? object_definition_get(object->definition_index) : NULL;
	struct model const *model = definition && definition->object.model.index != NONE ?
		model_definition_get(definition->object.model.index) : NULL;
	char const *name = hand == VR_HAND_LEFT ? " l hand" : " r hand";
	long count = model ? object->object.node_matrices.size / (long)sizeof(real_matrix4x3) : 0;
	short index;

	for (index = 0; model && index < count && index < model->nodes.count; index++)
	{
		if (strstr(TAG_BLOCK_GET_ELEMENT(&model->nodes, index, struct model_node)->name, name))
		{
			real_matrix4x3 const *node = &object_get_node_matrices(unit_index)[index];

			point_from_line3d(&node->position, &node->forward, VR_SEAT_PALM * VR_UNITS_PER_METRE, place);
			return TRUE;
		}
	}
	return FALSE;
}

/* a gun's handle on one side (`side` 1 the left, -1 the right), in its
node's frame: the upright piece at the end of the bar that reaches back
toward the gunner, held by its middle. The game's own gunner, seen from afar,
holds his hands beside the gun instead, at `palm`. FALSE: no such piece */
static boolean vr_turret_end(
	struct object_mesh const *mesh,
	short node,
	real side,
	real_point3d const *palm,
	real_point3d *place)
{
	real_point3d least, most, corners[3];
	real rear = palm->x, front, back;
	long index;
	short corner;

	for (index = 0; index < mesh->vertex_count; index++)
	{
		matrix4x3_transform_point(&mesh->inverse[node], &mesh->vertices[index].position, &corners[0]);
		if (mesh->vertices[index].nodes[0] == node && corners[0].y * side > 0.0f)
			rear = MIN(rear, corners[0].x);
	}
	if (rear > palm->x - VR_TURRET_BEHIND * VR_UNITS_PER_METRE)
		return FALSE;
	front = rear + VR_TURRET_END * VR_UNITS_PER_METRE;
	set_real_point3d(&least, REAL_MAX, REAL_MAX, REAL_MAX);
	set_real_point3d(&most, -REAL_MAX, -REAL_MAX, -REAL_MAX);
	for (index = 0; index < mesh->vertex_count; index++)
	{
		matrix4x3_transform_point(&mesh->inverse[node], &mesh->vertices[index].position, &corners[0]);
		if (mesh->vertices[index].nodes[0] != node || corners[0].y * side <= 0.0f || corners[0].x > front)
			continue;
		least.y = MIN(least.y, corners[0].y);
		least.z = MIN(least.z, corners[0].z);
		most.y = MAX(most.y, corners[0].y);
		most.z = MAX(most.z, corners[0].z);
	}
	if (most.z - least.z < VR_TURRET_LEAST * VR_UNITS_PER_METRE || most.z - least.z > VR_TURRET_MOST * VR_UNITS_PER_METRE ||
		most.y - least.y > VR_TURRET_WIDE * VR_UNITS_PER_METRE)
	{
		return FALSE;
	}
	place->y = (least.y + most.y) * 0.5f;
	place->z = (least.z + most.z) * 0.5f;
	/* (bowed as it is, how far back it is there, less the bar) */
	back = front;
	most.x = rear;
	for (index = 0; index < mesh->triangle_count; index++)
	{
		for (corner = 0; corner < 3; corner++)
		{
			struct object_mesh_vertex const *vertex = &mesh->vertices[mesh->triangles[index][corner]];

			matrix4x3_transform_point(&mesh->inverse[node], &vertex->position, &corners[corner]);
			if (vertex->nodes[0] != node || corners[corner].y * side <= 0.0f || corners[corner].x > front)
				break;
		}
		if (corner < 3)
			continue;
		for (corner = 0; corner < 3; corner++)
		{
			real_point3d const *from = &corners[corner], *to = &corners[(corner + 1) % 3];
			real x;

			if ((from->z > place->z) == (to->z > place->z))
				continue;
			x = from->x + (to->x - from->x) * (place->z - from->z) / (to->z - from->z);
			back = MIN(back, x);
			most.x = MAX(most.x, x);
		}
	}
	place->x = (back + most.x) * 0.5f;
	return back < front;
}

/* the gun's handles this frame, as the gun is drawn, and the hands' way to
them (vr_turret_facing, vr_arms_hand_get): the ends of the bars of the
vehicle's node that aims (a Warthog's "frame gun", vr_turret_end), found
once the game's gunner stands still, which carries them from then on; with
none, where the game has his hands. The player then stands behind them, at
arm's length, the eyes blinking */
static void vr_turret_places(
	long vehicle_index,
	struct unit_seat const *seat)
{
	struct object_datum *vehicle = object_get(vehicle_index);
	long model_index = object_definition_get(vehicle->definition_index)->object.model.index;
	struct model const *model = model_index == NONE ? NULL : model_definition_get(model_index);
	real_matrix4x3 const *root = object_get_node_matrix(vehicle_index, 0), *gun = NULL;
	struct object_marker marker;
	real_point3d axis;
	real_vector3d forward;
	real cosine, sine, length, moved = 0.0f;
	short index, hand, node = 0;

	for (index = 0; model && index < model->nodes.count; index++)
	{
		char const *name = TAG_BLOCK_GET_ELEMENT(&model->nodes, index, struct model_node)->name;
		size_t end = strlen(name);

		if (end >= 3 && !strcmp(name + end - 3, "gun"))
			node = index;
	}
	if (node)
		gun = object_get_node_matrix(vehicle_index, node);
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		vr_view.turret_distance[hand] = VR_TURRET_AWAY;
		if (vr_view.turret_found)
			continue;
		if (!vr_seat_hand_place(vr_view.unit_index, hand, &vr_view.turret_seen[hand]))
			return;
		if (gun)
		{
			matrix4x3_inverse_transform_point(gun, &vr_view.turret_seen[hand], &vr_view.turret_places[hand]);
			moved = MAX(moved, (real)distance3d(&vr_view.turret_places[hand], &vr_view.turret_from[hand]));
		}
	}
	if (gun && !vr_view.turret_found)
	{
		if (moved < VR_STICK_MOVED * VR_UNITS_PER_METRE)
		{
			vr_view.turret_still += vr_frame_get()->display_period;
		}
		else
		{
			vr_view.turret_still = 0.0f;
			memcpy(vr_view.turret_from, vr_view.turret_places, sizeof(vr_view.turret_from));
		}
		vr_view.turret_found = vr_view.turret_still >= VR_STICK_SETTLED && vr_view.seat_eye_valid;
		if (vr_view.turret_found)
		{
			struct object_mesh const *mesh = object_mesh_get(vehicle_index);
			real_point3d places[VR_HAND_COUNT];
			boolean ends = mesh && node < mesh->node_count &&
				vr_turret_end(mesh, node, 1.0f, &vr_view.turret_places[VR_HAND_LEFT], &places[VR_HAND_LEFT]) &&
				vr_turret_end(mesh, node, -1.0f, &vr_view.turret_places[VR_HAND_RIGHT], &places[VR_HAND_RIGHT]);

			if (ends)
				memcpy(vr_view.turret_places, places, sizeof(places));
			platform_log("vr: the gun's handles are %.0f cm apart, %s",
				(real)distance3d(&vr_view.turret_places[VR_HAND_LEFT], &vr_view.turret_places[VR_HAND_RIGHT]) * 100.0f /
				VR_UNITS_PER_METRE, ends ? "the ends of its bars" : "where the game's gunner holds it");
		}
	}
	/* (the mount's axis is the seat's node's: the gunner goes round on it) */
	index = object_get_marker_by_name(vehicle_index, seat->marker_name, &marker, 1) > 0 ? marker.node_index : 0;
	matrix4x3_inverse_transform_point(root, &object_get_node_matrix(vehicle_index, index)->position, &axis);
	matrix4x3_inverse_transform_normal(root, &(gun ? gun : &marker.matrix)->forward, &forward);
	length = (real)sqrt(forward.i * forward.i + forward.j * forward.j);
	cosine = length > 1e-3f ? forward.i / length : 1.0f;
	sine = length > 1e-3f ? forward.j / length : 0.0f;
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		real_point3d place;

		if (vr_view.turret_found)
			matrix4x3_transform_point(gun, &vr_view.turret_places[hand], &vr_view.turret_seen[hand]);
		matrix4x3_inverse_transform_point(root, &vr_view.turret_seen[hand], &place);
		place.x = (place.x - axis.x) / vr_player_metre;
		place.y = (place.y - axis.y) / vr_player_metre;
		vr_view.turret_handle[hand][0] = PIN(place.x * cosine + place.y * sine, -VR_TURRET_FAR, VR_TURRET_FAR);
		vr_view.turret_handle[hand][1] = place.y * cosine - place.x * sine;
		if (vr_view.grip_valid[hand] && (vr_view.turret_found || !gun))
		{
			vr_view.turret_distance[hand] =
				(real)distance3d(&vr_view.grips[hand].position, &vr_view.turret_seen[hand]) / vr_player_metre;
		}
	}
	if (vr_view.turret_found && !vr_view.seat_closer_valid)
	{
		vr_view.seat_eye.x = ((vr_view.turret_handle[VR_HAND_LEFT][0] + vr_view.turret_handle[VR_HAND_RIGHT][0]) * 0.5f -
			VR_TURRET_ARMS) * vr_player_metre;
		vr_view.seat_eye.y = (vr_view.turret_handle[VR_HAND_LEFT][1] + vr_view.turret_handle[VR_HAND_RIGHT][1]) * 0.5f *
			vr_player_metre;
		vr_view.seat_closer_valid = TRUE;
		vr_blink(VR_SEAT_BLINK);
	}
	vr_view.turret_up = gun ? gun->up : root->up;
	vr_view.turret_back = gun ? gun->forward : root->forward;
	negate_vector3d(&vr_view.turret_back, &vr_view.turret_back);
}

/* a tank's triangle from its driver's eyes, in the hull's frame (its parts at
rest); the hatch's is no triangle */
static int vr_tank_triangle(
	const void *hull,
	long index,
	float corners[3][3])
{
	struct object_mesh const *mesh = object_mesh_get(vr_view.seat_vehicle_index);
	real_point3d const *eye = (real_point3d const *)hull;
	short corner, axis;

	if (!mesh || index >= mesh->triangle_count)
		return 0;
	for (corner = 0; corner < 3; corner++)
	{
		struct object_mesh_vertex const *vertex = &mesh->vertices[mesh->triangles[index][corner]];
		real_point3d place;

		if (vertex->nodes[0] == vr_view.tank_hatch)
		{
			memset(corners, 0, 3 * sizeof(corners[0]));
			return 1;
		}
		matrix4x3_transform_point(&mesh->inverse[0], &vertex->position, &place);
		for (axis = 0; axis < 3; axis++)
			corners[corner][axis] = (place.n[axis] - eye->n[axis]) / VR_UNITS_PER_METRE;
	}
	return 1;
}

/* once a tank's driver sits: its hatch, and how much higher the eyes see
over the hull without it */
static void vr_tank_update(
	void)
{
	struct object_datum *object;
	struct model *model;
	short index;

	if (!vr_view.seat_view || !vr_view.seat_world || !vr_view.seat_eye_valid ||
		vr_view.tank_index == vr_view.seat_vehicle_index)
	{
		return;
	}
	object = object_try_and_get(vr_view.seat_vehicle_index);
	model = object ? model_definition_get(object_definition_get(object->definition_index)->object.model.index) : NULL;
	if (!model)
		return;
	vr_view.tank_hatch = NONE;
	for (index = 0; index < model->nodes.count; index++)
	{
		if (!strcmp(TAG_BLOCK_GET_ELEMENT(&model->nodes, index, struct model_node)->name, "frame hatch driver"))
			vr_view.tank_hatch = index;
	}
	vr_view.tank_drawn_frame = vr_view.tank_rocked_frame = vr_view.tank_alone_frame = NONE;
	vr_view.tank_raise = vr_view.tank_hatch == NONE ? 0.0f : vr_tank_raise(vr_tank_triangle, &vr_view.seat_unmoved);
	vr_view.tank_index = vr_view.seat_vehicle_index;
	vr_view.tank_gun = NONE;
	csmemset(&vr_view.tank_cannon, 0, sizeof(vr_view.tank_cannon));
	vr_blink(VR_SEAT_BLINK);
	platform_log("vr: the tank's driver %.0f cm higher and %.0f cm back, its hatch %s", vr_view.tank_raise * 100.0f,
		vr_tank_back(vr_view.tank_raise) * 100.0f, vr_view.tank_hatch == NONE ? "not found" : "not drawn");
}

/* seen from a driver's or a gunner's seat the arms are the player's, the
weapon put away: each hand at its controller, and near where the game seats
it (not in a seat the game hides its occupant in) it takes hold there, on
a flier's controls; a wheel, a Ghost's sticks and a gun's handles it takes
with its grip (vr_seat_wheel_update, vr_turret_facing). The shoulders face
as the vehicle does */
static void vr_seat_hands_update(
	void)
{
	struct vr_frame const *frame = vr_frame_get();
	long vehicle_index = NONE;
	struct unit_seat const *seat = NULL;
	short hand;
	boolean wheel, turret = !vr_view.cinematic && !cinematic_in_progress() && vr_gunner_seat(vr_view.unit_index) &&
		vr_seat_of(vr_view.unit_index, &vehicle_index, &seat);

	vr_view.seat_hands = vr_view.seat_view && vr_view.arms_free && !vr_view.cinematic && !cinematic_in_progress() &&
		vr_seat_of(vr_view.unit_index, &vehicle_index, &seat) &&
		(TEST_FLAG(seat->flags, _unit_seat_driver_bit) || TEST_FLAG(seat->flags, _unit_seat_gunner_bit));
	if (vr_view.seat_hands)
	{
		vr_view.body_forward.i = (real)cos(vr_view.frame_heading);
		vr_view.body_forward.j = (real)sin(vr_view.frame_heading);
		vr_view.body_forward.k = 0.0f;
	}
	vr_tank_update();
	wheel = vr_seat_wheel_update(vehicle_index, seat);
	if (turret)
	{
		vr_turret_places(vehicle_index, seat);
		vr_grips_kept(vr_view.turret_held);
	}
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		real_point3d place;
		real_vector3d to = *global_zero_vector3d;
		real distance = VR_SEAT_HOLD_KEEP;
		boolean held = vr_view.seat_held[hand];

		if (turret)
		{
			vr_view.seat_held[hand] = (vr_view.turret_held & (1 << hand)) != 0;
			vr_view.seat_hold[hand] = vr_seat_hold_eased(vr_view.seat_hold[hand], vr_view.seat_held[hand],
				frame->display_period);
			vector_from_points3d(&vr_view.grips[hand].position, &vr_view.turret_seen[hand], &to);
			scale_vector3d(&to, vr_view.seat_hold[hand], &vr_view.seat_shift[hand]);
			continue;
		}
		/* (nor the hand that is a tank's gun) */
		if (vr_view.seat_hands && !wheel && vr_view.grip_valid[hand] &&
			!(vr_view.seat_world && hand == vr_view.main_hand) &&
			!TEST_FLAG(seat->flags, _unit_seat_invisible_bit) && vr_seat_hand_place(vr_view.unit_index, hand, &place))
		{
			vector_from_points3d(&vr_view.grips[hand].position, &place, &to);
			distance = (real)magnitude3d(&to) / vr_player_metre;
		}
		vr_view.seat_held[hand] = vr_seat_near(held, distance);
		vr_view.seat_hold[hand] = vr_seat_hold_eased(vr_view.seat_hold[hand], vr_view.seat_held[hand],
			frame->display_period);
		scale_vector3d(&to, vr_view.seat_hold[hand], &vr_view.seat_shift[hand]);
		/* (felt, and told) */
		if (vr_view.seat_held[hand] && !held)
		{
			vr_haptic(hand, 0.25f, 0.03f);
			platform_log("vr: the %s hand takes hold of the vehicle's controls", hand == VR_HAND_LEFT ? "left" : "right");
		}
	}
}

/* what a shot from `origin` along `forward` meets, as far as the passengers'
reticle looks: 128 units (FALSE: nothing, and the target is there) */
static boolean vr_shot_meets(
	real_point3d const *origin,
	real_vector3d const *forward,
	real_point3d *target)
{
	real_vector3d ray;
	struct collision_result collision;
	struct unit_datum *unit = unit_try_and_get(vr_view.unit_index);
	long ignored = vr_view.unit_index;

	/* (in a seat, the vehicle is not in the way) */
	if (unit && unit->object.parent_object_index != NONE)
		ignored = unit->object.parent_object_index;
	scale_vector3d(forward, 128.0f, &ray);
	if (collision_test_vector(_collision_test_for_projectiles_flags, origin, &ray, ignored, &collision))
	{
		*target = collision.point;
		return TRUE;
	}
	point_from_line3d(origin, forward, 128.0f, target);
	return FALSE;
}

/* vr_tank_way: the world as a tank's shells meet it */
static int vr_tank_way_meets(
	void const *world,
	float const from[3],
	float const step[3],
	float place[3])
{
	struct collision_result collision;

	if (!collision_test_vector(_collision_test_for_projectiles_flags, (real_point3d const *)from,
		(real_vector3d const *)step, *(long const *)world, &collision))
	{
		return FALSE;
	}
	*(real_point3d *)place = collision.point;
	return TRUE;
}

/* where a shot of one of the tank's guns lands, falling and ending as its
tag has it fall and end; FALSE if it meets nothing, and the target is there */
static boolean vr_tank_meets(
	long weapon_index,
	short trigger_index,
	real_point3d const *origin,
	real_vector3d const *forward,
	real_point3d *target)
{
	struct weapon_definition const *definition = weapon_definition_get(object_get(weapon_index)->definition_index);
	struct projectile_definition const *projectile = projectile_definition_get(TAG_BLOCK_GET_ELEMENT(
		&definition->weapon.triggers, trigger_index, struct weapon_trigger_definition)->projectile.index);
	struct vr_tank_shell shell;

	shell.speed = projectile->projectile.initial_velocity;
	shell.fall = global_gravity * projectile->projectile.air_gravity_scale;
	shell.range = projectile->projectile.maximum_range;
	if (!(shell.range > 0.0f && shell.range < 128.0f))
		shell.range = 128.0f;
	return vr_tank_lands(&shell, vr_tank_way_meets, &vr_view.seat_vehicle_index, origin->n, forward->n, target->n);
}

/* a reticle where a shot from `origin` along `forward` meets the world, in
LOCAL space (the eyes' mapping of it reversed) */
static void vr_reticle_along(
	struct vr_frame const *frame,
	real_point3d const *anchor,
	real heading,
	float const head[3],
	int reticle,
	real_point3d const *origin,
	real_vector3d const *forward,
	boolean aimed)
{
	real_point3d target;
	float world[3], local[3], position[3];
	int axis;

	vr_shot_meets(origin, forward, &target);
	for (axis = 0; axis < 3; axis++)
		world[axis] = (target.n[axis] - anchor->n[axis]) / vr_player_metre;
	vr_world_to_local(world, heading, local);
	for (axis = 0; axis < 3; axis++)
		position[axis] = frame->head.position[axis] - head[axis] + local[axis];
	vr_reticle_place(reticle, position, aimed);
	vr_view.reticle_placed[reticle] = TRUE;
}

/* the reticles: where the held weapon's shot meets the world, red when the
game's crosshair would be (the aim assist's target fully in the aim), by the
line of the barrel for a hand's. A
weapon in the hand shoots along the ray vr_render_shot_ray gives the shot;
else, a seat or a head that aims, the shot's ray as the game makes it. The
other hand's weapon's (dual_wield.c) from its own muzzle, red as the aim
assist takes its own shot's target */
static void vr_reticle(
	struct vr_frame const *frame,
	short local_player_index,
	real_point3d const *anchor,
	real heading,
	float const head[3])
{
	real_point3d origin;
	real_vector3d forward;
	long weapon_index = vr_aimed_weapon();
	struct unit_datum *unit = unit_try_and_get(vr_view.unit_index);

	if (weapon_index == NONE || !config_boolean("vr.crosshair"))
		return;
	if (vr_render_shot_from_hand(vr_view.unit_index))
	{
		origin = vr_view.shot_origin;
		forward = vr_view.barrel;
	}
	else if (!weapon_get_projectile_ray(weapon_index, 0, &origin, &forward))
	{
		return;
	}
	/* (a tank's shell that falls: toward where it lands) */
	if (vr_view.seat_view && vr_view.seat_world)
	{
		real_point3d target;

		vr_tank_meets(weapon_index, 0, &origin, &forward, &target);
		vector_from_points3d(&origin, &target, &forward);
		if (normalize3d(&forward) <= 0.0f)
			return;
	}
	/* (a Ghost's as the hand has it now: the shot's ray is the last tick's,
	and would tremble before a view that turns every frame) */
	if (vr_view.ghost_driven && unit)
	{
		real_vector3d *ticked = &unit->unit.aiming_vector;
		real yaw = vr_yaw_of(forward.n, 0.0f) + vr_wrap_angle(vr_view.ghost.yaw - vr_yaw_of(ticked->n, vr_view.ghost.yaw));
		real pitch = (real)(asin(PIN(forward.k, -1.0f, 1.0f)) + vr_view.ghost.pitch - asin(PIN(ticked->k, -1.0f, 1.0f)));

		forward.i = (real)(cos(yaw) * cos(pitch));
		forward.j = (real)(sin(yaw) * cos(pitch));
		forward.k = (real)sin(pitch);
	}
	/* (the scope has its own, and only one is where the shot goes) */
	if (!vr_view.scope)
	{
		/* (the game's own is of the eyes' line, not of the barrel's) */
		boolean aimed = vr_render_shot_from_hand(vr_view.unit_index) && unit && unit->unit.player_index != NONE ?
			player_aim_assist_level(unit->unit.player_index, &origin, &forward) >= 1.0f :
			player_control_get_autoaim_level(local_player_index) >= 1.0f;

		vr_reticle_along(frame, anchor, heading, head, 0, &origin, &forward, aimed);
	}
	if (vr_view.other_valid && unit && unit->unit.player_index != NONE &&
		first_person_weapon_get_local_index(dual_wield_weapon(vr_view.unit_index)) >= FIRST_PERSON_WEAPON_OTHER_HAND)
	{
		vr_view.other_reticle_aimed = player_aim_assist_level(unit->unit.player_index, &vr_view.other_shot_origin,
			&vr_view.other_barrel) >= 1.0f;
		vr_reticle_along(frame, anchor, heading, head, 1, &vr_view.other_shot_origin, &vr_view.other_barrel,
			vr_view.other_reticle_aimed);
	}
}

/* the weapon's model has the sniper rifle's plate where the game's has it: a
map's own rifle of that name may have another scope, which gets the lens */
static boolean vr_scope_screen_of(
	long weapon_index)
{
	static float const corners[4][3] =
	{
		{ VR_SCOPE_PLATE_BACK, 1.05f, VR_SCOPE_PLATE_TOP }, { VR_SCOPE_PLATE_BACK, -8.12f, VR_SCOPE_PLATE_TOP },
		{ VR_SCOPE_PLATE_BACK, 1.05f, VR_SCOPE_PLATE_BOTTOM }, { VR_SCOPE_PLATE_BACK, -8.12f, VR_SCOPE_PLATE_BOTTOM },
	};
	long definition_index = weapon_index == NONE ? NONE : object_get(weapon_index)->definition_index;
	struct object_mesh const *mesh;
	struct model *model;
	long vertex, model_index;
	int corner, axis;
	unsigned long found = 0;

	if (definition_index == vr_view.scope_definition_index)
		return vr_view.scope_has_screen;
	vr_view.scope_definition_index = definition_index;
	vr_view.scope_has_screen = FALSE;
	if (definition_index == NONE || !strstr(tag_get_name(definition_index), VR_SCOPE_SNIPER))
		return FALSE;
	model_index = weapon_definition_get(definition_index)->weapon.interface_definition.first_person_model.index;
	mesh = object_mesh_of_model(model_index);
	model = mesh ? model_definition_get(model_index) : NULL;
	for (vertex = 0; mesh && vertex < mesh->vertex_count; vertex++)
	{
		struct object_mesh_vertex const *at = &mesh->vertices[vertex];
		real_point3d place;

		if (at->nodes[0] >= mesh->node_count ||
			strcmp(TAG_BLOCK_GET_ELEMENT(&model->nodes, at->nodes[0], struct model_node)->name, "frame gun"))
		{
			continue;
		}
		matrix4x3_transform_point(&mesh->inverse[at->nodes[0]], &at->position, &place);
		for (corner = 0; corner < 4; corner++)
		{
			for (axis = 0; axis < 3 &&
				fabs(place.n[axis] * (100.0f / VR_UNITS_PER_METRE) - corners[corner][axis]) < 0.1f; axis++)
			{
			}
			if (axis == 3)
				found |= 1UL << corner;
		}
	}
	vr_view.scope_has_screen = found == 15;
	platform_log("vr: the sniper rifle's scope %s", vr_view.scope_has_screen ? "is its screen" : "has no plate for a screen");
	return vr_view.scope_has_screen;
}

/* where the scope's lens (or its screen's picture) is from the grip, as
`model` turns the weapon, and its width */
static float vr_scope_from_grip(
	long weapon_index,
	boolean left,
	float const model[4],
	float from_grip[3])
{
	float width = VR_SCOPE_WIDTH;
	struct vr_weapon_fit const *fit = vr_weapon_fit(weapon_index);
	float middle[3], grip[3];
	short index;
	int axis;

	if (!fit)
	{
		middle[0] = vr_weapon_muzzle[0];
		middle[1] = vr_weapon_muzzle[1] + VR_SCOPE_ABOVE;
		middle[2] = -VR_SCOPE_AHEAD;
		vr_rotate(model, middle, from_grip);
		vr_weapon_scaled(from_grip);
		return width * vr_world_scale;
	}
	middle[0] = fit->muzzle[0];
	middle[1] = fit->muzzle[1] + VR_SCOPE_ABOVE;
	middle[2] = fit->grip[2] - VR_SCOPE_AHEAD;
	for (index = 0; index < (short)NUMBEROF(vr_scope_sights); index++)
	{
		if (strstr(tag_get_name(fit->definition_index), vr_scope_sights[index].name))
		{
			memcpy(middle, vr_scope_sights[index].middle, sizeof(middle));
			width = vr_scope_sights[index].width;
			break;
		}
	}
	if (vr_scope_screen_of(weapon_index))
	{
		memcpy(middle, vr_scope_screen, sizeof(middle));
	}
	vr_weapon_held_grip(fit, left, grip);
	for (axis = 0; axis < 3; axis++)
		middle[axis] -= grip[axis];
	vr_rotate(model, middle, from_grip);
	vr_weapon_scaled(from_grip);
	return width * vr_world_scale;
}

/* the lens of a weapon with no screen, or its light before the eye is at it
(vr_sight.c): held on the weapon, facing back along the barrel; the tangent of
half of what it covers of the view */
static float vr_scope_lens(
	struct vr_frame const *frame)
{
	static float const ahead[3] = { 0.0f, 0.0f, -1.0f };
	struct vr_hand const *hand = vr_weapon_hand(frame);
	struct vr_pose place = hand->aim;
	long weapon_index = vr_held_weapon();
	float model[4], along[3], way[3], width, slide, half = vr_sight_lens(&vr_view.scope_look.sight, &width, &slide);
	int axis;

	vr_hand_aim(frame, place.orientation);
	vr_weapon_in_hand(weapon_index, vr_view.weapon_left, place.orientation, model, along);
	vr_scope_from_grip(weapon_index, vr_view.weapon_left, model, along);
	vr_rotate(place.orientation, ahead, way);
	for (axis = 0; axis < 3; axis++)
		place.position[axis] = hand->grip.position[axis] + along[axis] + way[axis] * slide;
	vr_scope_place(&place, width);
	return half;
}

/* the scope's window, while the aiming hand's weapon is zoomed: from its
muzzle along the aim, in a square of the back buffer's pixels at its top
left; and its lens, held on the weapon (vr_scope_lens). The field is the
lens's as the eyes see it, by the zoom's magnification
(weapon_get_zoom_magnification): a 2x zoom shows the world twice as large
as around the lens */
static boolean vr_scope_window(
	struct vr_frame const *frame,
	struct render_window const *player,
	real_point3d const *anchor,
	real heading,
	float const head[3],
	struct render_window *window)
{
	struct vr_hand const *hand = vr_weapon_hand(frame);
	struct unit_datum *unit = unit_try_and_get(vr_view.unit_index);
	struct render_camera camera = player->rasterizer_camera;
	struct vr_pose aim = hand->aim;
	struct vr_fov field;
	float offset[3], along[3], model[4];
	long width, height, weapon_index = vr_held_weapon();
	real aspect, half, magnification, distance;
	real_point3d target;
	boolean met;
	int axis;

	if (!unit || unit->unit.current_zoom_level == NONE || weapon_index == NONE || !vr_screen_size(&width, &height) ||
		width <= 0 || height <= 0)
	{
		return FALSE;
	}
	magnification = weapon_get_zoom_magnification(weapon_index, unit->unit.current_zoom_level);
	if (!(magnification >= 1.0f && magnification <= 100.0f))
		magnification = 1.0f;
	vr_hand_aim(frame, aim.orientation);
	vr_weapon_in_hand(weapon_index, vr_view.weapon_left, aim.orientation, model, along);
	for (axis = 0; axis < 3; axis++)
		offset[axis] = head[axis] + hand->grip.position[axis] + along[axis] - frame->head.position[axis];
	vr_camera_from_pose(&camera, &aim, offset, anchor, heading);
	/* (past the muzzle's flash, which filled the picture with white, along the
	barrel, so that the middle is where the shot goes still; short of what is
	there) */
	met = vr_shot_meets(&vr_view.shot_origin, &vr_view.barrel, &target);
	distance = distance3d(&vr_view.shot_origin, &target) / VR_UNITS_PER_METRE;
	vr_view.scope_range = met ? distance : -1.0f;
	point_from_line3d(&camera.position, &camera.forward, PIN(distance - VR_SCOPE_SHORT, 0.0f, VR_SCOPE_PAST_FLASH) *
		VR_UNITS_PER_METRE, &camera.position);
	/* (square in pixels: the screen's 640x480 are drawn at the eyes' size) */
	camera.viewport_bounds.x0 = camera.viewport_bounds.y0 = 0;
	camera.viewport_bounds.x1 = (short)(VR_SCOPE_PIXELS * 640L / width);
	camera.viewport_bounds.y1 = (short)(VR_SCOPE_PIXELS * 480L / height);
	vr_view.scope_on_screen = vr_scope_screen_of(weapon_index);
	if (vr_view.scope_on_screen)
	{
		float size[2], corner;
		short pixels[2];

		vr_scope_picture(vr_view.scope_open, size, &corner);
		vr_scope_screen_view(width, height, VR_SCOPE_SCREEN_PIXELS, size, magnification, pixels,
			vr_view.scope_bounds.n);
		camera.viewport_bounds.x1 = pixels[0];
		camera.viewport_bounds.y1 = pixels[1];
		vr_view.scope_magnification = magnification;
		vr_view.scope_target = player_control_get_autoaim_level(player->local_player_index) >= 1.0f;
	}
	vr_scope_on_screen(vr_view.scope_on_screen);
	camera.window_bounds = camera.viewport_bounds;
	vr_view.scope_window = camera.viewport_bounds;
	*window = *player;
	window->rasterizer_camera = camera;
	window->render_camera = camera;
	if (vr_view.scope_on_screen)
		return TRUE;
	half = (real)atan(vr_scope_lens(frame) / magnification);
	aspect = (real)camera.viewport_bounds.x1 / (real)camera.viewport_bounds.y1;
	field.left = field.down = -half;
	field.right = field.up = half;
	vr_fov_bounds(&field, aspect, vr_view.scope_bounds.n);
	return TRUE;
}

static void vr_tank_gun_update(short local_player_index);
/* items/weapons.c (no header has it) */
boolean weapon_reloading(long weapon_index);

/* the weapon is held to the eye: either eye close behind its screen, or in
line with its sight */
static boolean vr_scope_held(
	struct vr_frame const *frame,
	long weapon_index,
	real seconds)
{
	static float const local_forward[3] = { 0.0f, 0.0f, -1.0f };
	struct vr_hand const *hand = vr_weapon_hand(frame);
	struct unit_datum *unit = unit_try_and_get(vr_view.unit_index);
	struct vr_magazine_reload reload;
	struct vr_scope_look look;
	struct vr_pose aim = hand->aim;
	float model[4], along[3], middle[3], turned = 0.0f;
	boolean barred;
	int axis;

	vr_hand_aim(frame, aim.orientation);
	vr_weapon_in_hand(weapon_index, vr_view.weapon_left, aim.orientation, model, along);
	look.screen = vr_scope_screen_of(weapon_index);
	vr_scope_from_grip(weapon_index, vr_view.weapon_left, model, middle);
	vr_rotate(aim.orientation, local_forward, look.along);
	vr_rotate(frame->head.orientation, local_forward, look.gaze);
	for (axis = 0; axis < 3; axis++)
	{
		look.middle[axis] = hand->grip.position[axis] + middle[axis];
		look.eyes[0][axis] = frame->eye[0].position[axis];
		look.eyes[1][axis] = frame->eye[1].position[axis];
		turned += (look.along[axis] - vr_view.scope_along[axis]) * (look.along[axis] - vr_view.scope_along[axis]);
		vr_view.scope_along[axis] = look.along[axis];
	}
	look.turning = seconds > 0.0f ? (float)sqrt(turned) / seconds : 0.0f;
	vr_magazine_reload(&reload);
	barred = !vr_view.scope_auto || (!look.screen && !vr_view.scope_auto_sights) || !hand->tracked || !unit ||
		unit->object.parent_object_index != NONE || weapon_reloading(weapon_index) || reload.begun ||
		vr_magazine_in_hand() || vr_input_grenade_held(!vr_view.main_hand) || vr_input_melee_hand() >= 0 ||
		vr_input_stirring(vr_view.main_hand);
	return (boolean)vr_scope_look_update(&vr_view.scope_look, &look, barred, seconds);
}

short vr_player_control_zoom(
	short local_player_index,
	long weapon_index,
	short level,
	int clicked,
	float seconds)
{
	short levels = 0;
	boolean was = (boolean)vr_view.scope_look.in;

	if (weapon_index != vr_view.scope_weapon_index)
	{
		vr_view.scope_weapon_index = weapon_index;
		csmemset(&vr_view.scope_look, 0, sizeof(vr_view.scope_look));
	}
	if (weapon_index != NONE)
		levels = weapon_definition_get(object_get(weapon_index)->definition_index)->weapon.zoom_level_count;
	if (levels > 0 && vr_faces_player(local_player_index) && vr_view.stereo && vr_view.weapon_in_hand && !vr_view.bare &&
		weapon_index == vr_held_weapon())
	{
		vr_scope_held(vr_frame_get(), weapon_index, seconds);
	}
	else
	{
		vr_view.scope_look.in = 0;
		vr_sight_rest(&vr_view.scope_look.sight, seconds);
	}
	if (was != (boolean)vr_view.scope_look.in)
		platform_log("vr: the eye %s the weapon's sight", was ? "leaves" : "is at");
	return vr_scope_level(&vr_view.scope_look, level, clicked, levels, seconds);
}

/* the hands at the scope (vr_scope.c): its night vision, on or off, by a free
hand's finger at its lamp, or by the trigger of the hand on the fore-end while
the eye is at it. It is the flashlight's button while the weapon zooms, so it
is pressed then: the lamp shows at once what was asked for */
static void vr_scope_fingers(
	struct vr_frame const *frame,
	long weapon_index)
{
	struct unit_datum *unit = unit_try_and_get(vr_view.unit_index);
	struct render_camera const *camera = &vr_view.weapon_camera;
	real seconds = frame->display_period, glow = -1.0f;
	/* (the model's metre, in the world as the player sees it) */
	real metre = vr_player_metre * vr_world_scale;
	boolean lights = unit && seconds > 0.0f && vr_weapon_fit(weapon_index) && vr_scope_screen_of(weapon_index) &&
		TEST_FLAG(weapon_definition_get(object_get(weapon_index)->definition_index)->weapon.flags,
			_weapon_enables_unit_integrated_night_vision_bit);
	int hand, axis, told, pressed = 0;
	real_vector3d right;

	vr_view.scope_hands = 0;
	if (!lights || weapon_index != vr_view.scope_fingers_weapon)
	{
		vr_view.scope_fingers_weapon = lights ? weapon_index : NONE;
		csmemset(vr_view.scope_tap, 0, sizeof(vr_view.scope_tap));
		csmemset(&vr_view.scope_night, 0, sizeof(vr_view.scope_night));
		vr_view.scope_hand = 0.0f;
		return;
	}
	cross_product3d(&camera->forward, &camera->up, &right);
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		struct vr_hand const *state = &frame->hand[hand];
		struct render_camera const *pointing = &vr_view.pointings[hand];
		struct vr_scope_finger finger;
		float away = 0.0f;
		int end;

		for (end = 0; end < 2; end++)
		{
			real_vector3d to;
			float *place = end ? finger.tip : finger.palm;

			vector_from_points3d(&camera->position, &pointing->position, &to);
			if (end)
			{
				to.i += pointing->forward.i * VR_FINGER * metre;
				to.j += pointing->forward.j * VR_FINGER * metre;
				to.k += pointing->forward.k * VR_FINGER * metre;
			}
			place[0] = dot_product3d(&to, &right) / metre;
			place[1] = dot_product3d(&to, &camera->up) / metre;
			place[2] = -dot_product3d(&to, &camera->forward) / metre;
		}
		for (axis = 0; axis < 3; axis++)
		{
			away += (finger.tip[axis] - vr_view.scope_tip[hand][axis]) * (finger.tip[axis] - vr_view.scope_tip[hand][axis]);
			vr_view.scope_tip[hand][axis] = finger.tip[axis];
		}
		finger.speed = (float)sqrt(away) / seconds;
		finger.points = state->index <= 0.0f;
		finger.trigger = state->tracked && (state->buttons & VR_BUTTON_TRIGGER) != 0;
		/* (the hand on the fore-end, the other on the handle or gone from it) */
		finger.holds = vr_view.scope_look.in && (hand != vr_view.main_hand ? vr_weapon_hands() : vr_view.fore != 0);
		/* (free: neither hand on the weapon, whichever has it, nor another
		thing in it) */
		finger.able = state->tracked && hand != vr_view.main_hand && !vr_weapon_hands() && !vr_magazine_in_hand() &&
			!vr_input_grenade_held(hand) && dual_wield_weapon(vr_view.unit_index) == NONE;
		told = vr_scope_tap_update(&vr_view.scope_tap[hand], &finger, seconds);
		if (vr_view.scope_tap[hand].at_it || finger.holds)
			vr_view.scope_hands |= 1 << hand;
		if (vr_view.scope_tap[hand].at_it)
			glow = 1.0f;
		if (told & VR_SCOPE_CAME)
			vr_haptic(hand, 0.15f, 0.015f);
		if (told & VR_SCOPE_PRESSED)
		{
			pressed = 1;
			vr_haptic(hand, 0.5f, 0.04f);
			vr_haptic(!hand, 0.15f, 0.03f);
			platform_log("vr: the %s hand %s", hand == VR_HAND_LEFT ? "left" : "right", finger.holds ?
				"on the fore-end pulls its trigger: the scope's night vision" : "presses the scope's lamp: its night vision");
		}
	}
	vr_view.scope_hand = PIN(vr_view.scope_hand + glow * seconds / VR_SCOPE_GLOWS, 0.0f, 1.0f);
	if (vr_scope_night_update(&vr_view.scope_night, pressed,
		TEST_FLAG(unit->unit.flags, _unit_integrated_night_vision_on_bit), unit->unit.current_zoom_level != NONE, seconds))
	{
		vr_input_scope_tapped();
	}
}

int vr_render_scope_hands(
	void)
{
	return vr_view.stereo ? vr_view.scope_hands : 0;
}

/* the scope's screen on the weapon, over the world: what it shows while it
is lit, and its lamp while the night vision is on */
static void vr_scope_screen_draw(
	void)
{
	struct unit_datum *unit = unit_try_and_get(vr_view.unit_index);
	struct render_frustum frustum = global_window_parameters.frustum;
	real_matrix4x3 const *node = &vr_view.scope_node;
	real_vector3d const *axes[3];
	struct vr_scope_glass glass;
	long weapon_index = vr_held_weapon();
	boolean lamp = vr_scope_night_lamp(&vr_view.scope_night,
		unit && TEST_FLAG(unit->unit.flags, _unit_integrated_night_vision_on_bit));
	short axis, column;

	if (!vr_view.scope_node_valid || weapon_index == NONE ||
		(!(vr_view.scope_lit > 0.0f) && !lamp && !(vr_view.scope_hand > 0.0f)))
	{
		return;
	}
	axes[0] = &node->forward;
	axes[1] = &node->left;
	axes[2] = &node->up;
	/* (the depth the weapon was drawn with) */
	render_camera_hack_frustum_z(&frustum, rasterizer_globals.first_person_weapon_near_clip_distance,
		rasterizer_globals.first_person_weapon_far_clip_distance);
	for (axis = 0; axis < 4; axis++)
	{
		real_vector3d seen;
		real_point3d place;

		if (axis < 3)
		{
			scale_vector3d(axes[axis], node->scale * VR_UNITS_PER_METRE * 0.01f, &seen);
			matrix4x3_transform_normal(&frustum.world_to_view, &seen, &seen);
		}
		else
		{
			matrix4x3_transform_point(&frustum.world_to_view, &node->position, &place);
			seen = *(real_vector3d *)&place;
		}
		for (column = 0; column < 4; column++)
		{
			glass.clip[axis * 4 + column] = seen.i * frustum.projection_matrix[0][column] +
				seen.j * frustum.projection_matrix[1][column] + seen.k * frustum.projection_matrix[2][column] +
				(axis == 3 ? frustum.projection_matrix[3][column] : 0.0f);
		}
	}
	glass.lit = vr_view.scope_lit;
	glass.night = unit ? PIN(unit->unit.integrated_night_vision_power, 0.0f, 1.0f) : 0.0f;
	glass.lamp = lamp ? 1.0f : 0.0f;
	glass.open = vr_view.scope_open;
	vr_scope_picture(glass.open, glass.size, &glass.corner);
	glass.hand = vr_view.scope_hand;
	glass.magnification = vr_view.scope_magnification;
	glass.range = vr_view.scope_range;
	glass.target = vr_view.scope_target;
	{
		struct weapon_definition const *definition =
			weapon_definition_get(object_get(weapon_index)->definition_index);

		glass.rounds = weapon_get(weapon_index)->weapon.magazines[0].rounds_loaded;
		glass.rounds_most = definition->weapon.magazines.count ? TAG_BLOCK_GET_ELEMENT(&definition->weapon.magazines,
			0, struct weapon_magazine_definition)->rounds_loaded_maximum : 0;
		/* (as many as there is room for) */
		if (glass.rounds_most > VR_SCOPE_ROUNDS)
			glass.rounds_most = 0;
	}
	glass.picture = vr_scope_picture_drawn();
	vr_scope_gl_draw(&glass);
}

/* no comfort this frame: neither the vignette nor the still edges */
static void vr_comfort_none(
	void)
{
	vr_view.vignette_valid = FALSE;
	vr_view.vignette = 0.0f;
	vr_view.vignette_turn = 0.0f;
	vr_vignette(0.0f);
	vr_still_edges(0.0f, 0.0f, 0.0f, TRUE, FALSE);
}

/* the comfort vignette this frame (vr.vignette) and the still edges
(vr.still_edges): closed as the view moves and turns by itself (the stick, a
vehicle, a fall), not as the head does.
`head` is the head's offset in LOCAL space as the eyes are placed */
static void vr_comfort(
	struct vr_frame const *frame,
	real_point3d const *anchor,
	real heading,
	float const head[3])
{
	struct render_camera origin;
	float offset[3];
	real target = 0.0f, turn = 0.0f, period = frame->display_period, rate;
	boolean cut = TRUE;
	int axis;

	if (!(vr_view.vignette_strength > 0.0f || vr_view.still_strength > 0.0f) || !(period > 0.0f))
	{
		vr_comfort_none();
		return;
	}
	/* (LOCAL's origin in the world: it stays put while only the head moves) */
	for (axis = 0; axis < 3; axis++)
		offset[axis] = head[axis] - frame->head.position[axis];
	vr_camera_from_pose(&origin, &frame->head, offset, anchor, heading);
	/* (a recentre moves LOCAL's origin: not the view's own move) */
	if (vr_view.vignette_valid && vr_view.vignette_recentres == frame->recentres)
	{
		real moved = distance3d(&origin.position, &vr_view.vignette_origin) / vr_player_metre;
		real turned = vr_wrap_angle(heading - vr_view.vignette_heading);

		if (moved < VR_VIGNETTE_JUMP && (real)fabs(turned) < VR_VIGNETTE_SNAP)
		{
			cut = FALSE;
			turn = PIN(turned / period / VR_VIGNETTE_TURN, -1.0f, 1.0f);
			target = moved / period / VR_VIGNETTE_SPEED;
			if ((real)fabs(turn) > target)
				target = (real)fabs(turn);
			target = PIN(target, 0.0f, 1.0f);
		}
		else
		{
			target = vr_view.vignette;
		}
	}
	vr_view.vignette_valid = TRUE;
	vr_view.vignette_recentres = frame->recentres;
	vr_view.vignette_origin = origin.position;
	vr_view.vignette_heading = heading;
	rate = period / (target > vr_view.vignette ? VR_VIGNETTE_CLOSE : VR_VIGNETTE_OPEN);
	vr_view.vignette += (target - vr_view.vignette) * (rate < 1.0f ? rate : 1.0f);
	rate = period / VR_VIGNETTE_OPEN;
	vr_view.vignette_turn += (turn - vr_view.vignette_turn) * (rate < 1.0f ? rate : 1.0f);
	vr_vignette(vr_view.vignette * vr_view.vignette_strength);
	vr_still_edges(vr_view.vignette * vr_view.still_strength, vr_view.vignette_turn, heading, cut,
		vr_view.still_quick);
}

/* how high the player's eyes stand (world units): their own, or the game's
*/
static real vr_eyes_stand(
	struct vr_frame const *frame,
	struct unit_datum const *unit)
{
	return vr_view.eye_height_player && frame->floor_known ? frame->floor_height * vr_player_metre :
		biped_definition_get(((struct object_datum const *)unit)->definition_index)->biped.standing_camera_height;
}

/* on foot, the head's and the hands' places from the unit's and their axes,
for the player's own body to be posed by (network_vr_body.c: their shadow's),
and to the host of a VR server's game (network_vr.c: it does nothing in any
other), for the other machines to pose it by; the hands that both hold the
weapon are where it has them, along it */
static void vr_arms_hand_get(short hand, struct vr_arms_hand *out);

/* each hand's fingers, for the others; free: it holds no weapon */
static void vr_pose_fingers(
	short local_player_index,
	int both,
	int fore,
	struct network_vr_fingers fingers[2])
{
	short hand, place;

	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		struct network_vr_fingers *told = &fingers[hand == VR_HAND_LEFT ? 0 : 1];
		struct vr_arms_hand felt;

		vr_arms_hand_get(hand, &felt);
		if (hand == vr_view.main_hand)
			told->free = vr_view.bare || fore || unit_get_weapon_count(vr_view.unit_index) == 0;
		else
		{
			told->free = !both && !vr_view.fore && dual_wield_slot(vr_view.unit_index) == NONE &&
				(!first_person_weapon_off_hand_busy(local_player_index) || vr_magazine_by_hand());
		}
		if (vr_sword_held(hand))
			told->free = TRUE;
		told->squeeze = felt.squeeze;
		told->index = felt.index;
		told->index_off = felt.index_off;
		told->thumb = felt.thumb;
		told->thumb_place = NONE;
		for (place = 0; place < VR_THUMB_PLACES; place++)
		{
			if (felt.thumb_over[place] > 0.5f)
				told->thumb_place = place;
		}
	}
}

static void vr_pose_send(
	struct vr_frame const *frame,
	short local_player_index)
{
	struct unit_datum *unit = unit_try_and_get(vr_view.unit_index);
	int both = vr_weapon_hands() && vr_view.grip_valid[vr_view.main_hand];
	/* (held by its fore-end, it points where it does, not as that hand) */
	int fore = vr_view.fore && vr_view.grip_valid[vr_view.main_hand];
	struct render_camera on_weapon, in_hand, grips[VR_HAND_COUNT];
	struct network_vr_pose pose;
	unsigned long transfers;
	float trigger;
	int side;
	short hand;

	if (!unit || unit->object.type != _object_type_biped || unit->object.parent_object_index != NONE ||
		!vr_view.hand_aiming || vr_view.cinematic)
	{
		network_vr_body_own_set(NONE, NULL, NULL, 0.0f, 0.0f);
		return;
	}
	csmemset(&pose, 0, sizeof(pose));
	vector_from_points3d(&unit->object.position, &vr_view.head_camera.position, &pose.head);
	pose.head_forward = vr_view.head_camera.forward;
	pose.head_up = vr_view.head_camera.up;
	/* (where they are drawn: the others see the player as he does) */
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
		vr_solid_camera(hand, &vr_view.grips[hand], &grips[hand]);
	if (both || fore)
	{
		struct vr_pose aim;
		float place[3], offset[3];

		csmemset(&aim, 0, sizeof(aim));
		vr_hand_aim(frame, aim.orientation);
		vr_off_place(place);
		vr_rotate(aim.orientation, place, offset);
		on_weapon = grips[vr_view.main_hand];
		vr_camera_from_pose(&on_weapon, &aim, offset, &grips[vr_view.main_hand].position, vr_view.frame_heading);
	}
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		struct render_camera const *pointing = both || (fore && hand == vr_view.main_hand) ? &on_weapon : &in_hand;
		real_point3d const *place = both && hand != vr_view.main_hand ? &on_weapon.position : &grips[hand].position;

		if (!both && !vr_view.grip_valid[hand])
			continue;
		if (pointing == &in_hand)
		{
			/* (its weapon as it lies in it: the server shoots along this) */
			static float const nowhere[3];
			struct vr_pose lies;

			csmemset(&lies, 0, sizeof(lies));
			vr_weapon_pointing(frame, hand, lies.orientation);
			in_hand = grips[hand];
			vr_camera_from_pose(&in_hand, &lies, nowhere, &grips[hand].position, vr_view.frame_heading);
		}
		SET_FLAG(pose.flags, hand == VR_HAND_LEFT ? _network_vr_pose_left_hand_bit : _network_vr_pose_right_hand_bit,
			TRUE);
		vector_from_points3d(&unit->object.position, place, &pose.hands[hand == VR_HAND_LEFT ? 0 : 1]);
		pose.hand_forwards[hand == VR_HAND_LEFT ? 0 : 1] = pointing->forward;
		pose.hand_ups[hand == VR_HAND_LEFT ? 0 : 1] = pointing->up;
	}
	vr_pose_fingers(local_player_index, both, fore, pose.fingers);
	SET_FLAG(pose.flags, _network_vr_pose_left_handed_bit, vr_view.main_hand == VR_HAND_LEFT);
	SET_FLAG(pose.flags, _network_vr_pose_bare_bit, vr_view.bare);
	/* (the other hand's is its dual_wield.c slot's) */
	SET_FLAG(pose.flags, _network_vr_pose_left_dark_bit, vr_sword_dark(vr_view.main_hand == VR_HAND_LEFT ?
		vr_held_weapon() : dual_wield_weapon(vr_view.unit_index)));
	SET_FLAG(pose.flags, _network_vr_pose_right_dark_bit, vr_sword_dark(vr_view.main_hand == VR_HAND_RIGHT ?
		vr_held_weapon() : dual_wield_weapon(vr_view.unit_index)));
	SET_FLAG(pose.flags, _network_vr_pose_places_bit, vr_render_carries_four(vr_view.unit_index));
	SET_FLAG(pose.flags, _network_vr_pose_reload_waits_bit, vr_render_reload_waits(vr_view.unit_index));
	pose.run = vr_render_can_run() ? (vr_view.run - 1.0f) / NETWORK_VR_RUN : 0.0f;
	pose.run = PIN(pose.run, 0.0f, 1.0f);
	pose.off_slot = dual_wield_slot(vr_view.unit_index);
	vr_input_off_holding(&side, &trigger, &transfers);
	pose.off_trigger = pose.off_slot != NONE ? PIN(trigger, 0.0f, 1.0f) : 0.0f;
	SET_FLAG(pose.flags, _network_vr_pose_off_reload_bit, pose.off_slot != NONE && vr_input_reload(VR_ROLE_OFF));
	if (vr_strike_kept())
	{
		real_point3d strike;

		vr_melee_place(&vr_view.strike, &strike);
		vector_from_points3d(&unit->object.position, &strike, &pose.strike);
		SET_FLAG(pose.flags, _network_vr_pose_strike_bit, TRUE);
		SET_FLAG(pose.flags, _network_vr_pose_strike_surface_bit, vr_view.strike.object_index == NONE);
	}
	network_vr_body_own_set(vr_view.unit_index, &pose, &vr_view.body_forward, vr_eyes_stand(frame, unit),
		vr_view.period);
	if (game_connection() != _game_connection_local)
		network_vr_send(local_player_get_player_index(local_player_index), &pose);
}

static boolean vr_fire_origin(short local_player_index, real_vector3d *offset);

/* the hands and what they hold, held off what is solid (vr_solid_world.c): on
foot, once the frame's hands are known and before anything is made of them */
static void vr_solid_hands(
	struct vr_frame const *frame,
	short local)
{
	static float const ahead[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
	struct unit_datum const *unit = unit_try_and_get(vr_view.unit_index);
	long main_weapon = vr_view.weapon_in_hand && !vr_view.bare ? vr_held_weapon() : NONE;
	long other_weapon = vr_view.weapon_in_hand ? dual_wield_weapon(vr_view.unit_index) : NONE;
	/* (one hand keeps the weapon by its fore-end, or both have it) */
	boolean both = vr_weapon_hands() != VR_HELD_ONE;
	struct vr_magazine_reload reload;
	struct vr_solid_view view;
	int hand, axis;

	/* (a sword is the hand alone to what is solid: its blade goes through) */
	if (main_weapon != NONE && energy_sword_stays(main_weapon))
		main_weapon = NONE;
	if (other_weapon != NONE && energy_sword_stays(other_weapon))
		other_weapon = NONE;
	/* (what follows asks for the hands as the player has them) */
	vr_view.solid[VR_HAND_LEFT].moved = vr_view.solid[VR_HAND_RIGHT].moved = FALSE;
	if (!vr_view.solid_on || !vr_view.hand_aiming || vr_view.cinematic || vr_view.trimming || !unit ||
		unit->object.type != _object_type_biped || unit->object.parent_object_index != NONE)
	{
		vr_solid_world_update(NULL, vr_view.solid);
		return;
	}
	csmemset(&view, 0, sizeof(view));
	view.unit_index = vr_view.unit_index;
	view.head = vr_view.head_camera.position;
	view.heading = vr_view.frame_heading;
	view.seconds = vr_view.period;
	vr_magazine_reload(&reload);
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		struct vr_solid_held *held = &view.hands[hand];
		boolean main = hand == vr_view.main_hand;
		float const *place = frame->hand[hand].grip.position;

		held->valid = vr_view.grip_valid[hand] && (main || !(both || vr_view.fore));
		held->weapon_index = main ? main_weapon : other_weapon;
		held->weapon = (short)(main ? local : local + FIRST_PERSON_WEAPON_OTHER_HAND);
		held->both = main && both;
		/* (the rope is pulled on, a seat's handle and a ledge are held, by
		the hand itself) */
		held->through = vr_input_hook(hand)->out || vr_input_boarding(hand) || vr_board_riding();
		if (main && main_weapon != NONE)
		{
			vr_hand_aim(frame, held->turn);
			place = vr_view.pass.grip;
		}
		else if (!main && other_weapon != NONE)
			vr_weapon_pointing(frame, hand, held->turn);
		else
			memcpy(held->turn, frame->hand[hand].grip.orientation, sizeof(held->turn));
		for (axis = 0; axis < 3; axis++)
			held->place[axis] = place[axis] - frame->head.position[axis];
		if (held->weapon_index != NONE)
		{
			boolean left = main ? vr_view.weapon_left : hand == VR_HAND_LEFT;
			float along[3];

			vr_weapon_in_hand(held->weapon_index, left, ahead, held->model, along);
			vr_weapon_grip_turned(held->weapon_index, left, held->model, held->grip);
		}
	}
	/* (a hand that does something to the other's weapon reaches into it) */
	hand = !vr_view.main_hand;
	view.each_other = other_weapon != NONE || (main_weapon != NONE && !vr_magazine_in_hand() && !reload.near &&
		!reload.part && !reload.begun && !first_person_weapon_off_hand_busy(local) && !vr_input_grenade_held(hand) &&
		!vr_view.board_reach[hand] && !(vr_view.scope_hand > 0.0f));
	vr_solid_world_update(&view, vr_view.solid);
}

/* the eyes while the player is dead (vr_death.c), in place of the game's
flying camera; TRUE: they are somewhere else than the frame before */
static boolean vr_dead_eyes(
	struct vr_frame const *frame,
	short local_player_index,
	real heading,
	real_point3d *eye)
{
	static float const local_forward[3] = { 0.0f, 0.0f, -1.0f };
	long player_index = local_player_get_player_index(local_player_index);
	struct player_datum const *player = player_index == NONE ? NULL : player_get(player_index);
	long watched = director_get_followed_unit(local_player_index);
	float head[3], forward[3];

	vr_view.dead = FALSE;
	if (!player)
		return FALSE;
	if (player->unit_index != NONE)
		return vr_death_lives(eye);
	/* (none: a script's camera, or a flying one) */
	if (watched == NONE)
		return FALSE;
	vr_view.dead = TRUE;
	vr_rotate(frame->head.orientation, local_forward, head);
	vr_local_to_world(head, heading, forward);
	return vr_death_eyes(watched, watched == player->dead_unit_index, vr_yaw_of(forward, heading), vr_player_metre, eye);
}

short vr_render_windows(
	struct render_window *windows,
	short window_count)
{
	struct vr_frame const *frame;
	struct render_window player, console;
	real_point3d anchor, camera_at;
	float head[3], offset[3];
	real heading, aspect;
	short window_index;
	int eye, hand_index;

	vr_view.stereo = FALSE;
	vr_view.weapon_in_hand = FALSE;
	vr_view.scope = FALSE;
	/* (a headset that came on after the map started) */
	if (!vr_view.fire_origin_set && vr_active())
	{
		network_damage_set_fire_origin_source(vr_fire_origin);
		vr_view.fire_origin_set = TRUE;
	}
	csmemset(vr_view.reticle_placed, 0, sizeof(vr_view.reticle_placed));
	for (window_index = 0; window_index < MAXIMUM_WINDOWS + 1; window_index++)
		vr_view.pass_of_window[window_index] = _vr_render_pass_none;
	frame = vr_frame_get();
	vr_settings_read();
	if (!frame->stereo ||
		window_count != 2 ||
		windows[0].local_player_index == NONE ||
		windows[0].console_window ||
		!windows[1].console_window ||
		(cinematic_in_progress() && !vr_view.immersive_cinematics))
	{
		vr_view.cinematic = FALSE;
		vr_view.tank_shoots = FALSE;
		vr_view.flight_weapon = NONE;
		vr_view.room = FALSE;
		vr_view.wheel_valid = FALSE;
		vr_view.hands_steer = FALSE;
		vr_view.turret_held = 0;
		vr_grips_kept(0);
		vr_comfort_none();
		vr_input_weapon_hands(0);
		network_vr_body_own_set(NONE, NULL, NULL, 0.0f, 0.0f);
		/* (a menu, a film on its screen: no wind, no shield, no sword) */
		vr_wind_reset();
		vr_sword_unseen();
		vr_shield_felt_reset(&vr_view.shield_felt);
		return window_count;
	}
	player = windows[0];
	console = windows[1];
	anchor = player.render_camera.position;
	/* (seen from a seat, the eyes at the unit's head, held in the seat
	(vr_seat_eye): the first person's camera there is the unit's standing
	eye height over its origin, inside the vehicle's body; astromaddie's) */
	if (vr_view.seat_view && !cinematic_in_progress())
		vr_seat_eye(&anchor);
	camera_at = anchor;
	if (!vr_view.seat_view && !cinematic_in_progress())
		vr_eye_height(frame, player.local_player_index, &anchor);
	/* (in a cinematic the head looks around its shot, without a letterbox;
	back in the game, a blink too) */
	if (cinematic_in_progress())
	{
		heading = vr_cinematic_heading(frame, &player.render_camera);
	}
	else
	{
		if (vr_view.cinematic)
			vr_blink(VR_CUT_BLINK);
		vr_view.cinematic = FALSE;
		heading = vr_view.seat_view ? vr_seat_heading(TRUE) : vr_chase_heading(frame, &player);
		if (vr_dead_eyes(frame, player.local_player_index, heading, &anchor))
			vr_blink(VR_SEAT_BLINK);
		if (vr_view.dead)
			camera_at = anchor;
	}
	aspect = (real)(player.render_camera.viewport_bounds.x1 - player.render_camera.viewport_bounds.x0) /
		(real)(player.render_camera.viewport_bounds.y1 - player.render_camera.viewport_bounds.y0);
	{
		real_point3d room = vr_view.room_anchor;

		if (cinematic_in_progress() || vr_view.seat_view || !vr_board_eyes(&camera_at, &anchor, &heading))
			room = anchor;
		vr_head_offset(frame, &camera_at, &anchor, heading,
			vr_room_follow(frame, player.local_player_index, &room, heading), head);
	}
	/* (none in a cinematic: its shots are the head's to look around) */
	if (cinematic_in_progress())
	{
		vr_comfort_none();
	}
	else
	{
		vr_comfort(frame, &anchor, heading, head);
	}
	for (eye = 0; eye < 2; eye++)
	{
		struct render_camera *camera = &windows[eye].rasterizer_camera;

		windows[eye] = player;
		offset[0] = head[0] + frame->eye[eye].position[0] - frame->head.position[0];
		offset[1] = head[1] + frame->eye[eye].position[1] - frame->head.position[1];
		offset[2] = head[2] + frame->eye[eye].position[2] - frame->head.position[2];
		vr_camera_from_pose(camera, &frame->eye[eye], offset, &anchor, heading);
		windows[eye].render_camera = *camera;
		vr_fov_bounds(&frame->fov[eye], aspect, vr_view.eye_bounds[eye].n);
		vr_view.pass_of_window[eye] = eye ? _vr_render_pass_right_eye : _vr_render_pass_left_eye;
	}
	/* the head between the eyes: the HUD's view and the weapon's */
	vr_view.head_camera = player.rasterizer_camera;
	vr_camera_from_pose(&vr_view.head_camera, &frame->head, head, &anchor, heading);
	/* the controllers' grips, for the arms (vr_arms.c) */
	vr_view.frame_heading = heading;
	vr_view.frame_anchor = anchor;
	{
		float body[3];

		vr_arms_body(&vr_view.head_camera.forward, heading, frame->display_period, body);
		vr_view.body_forward.i = body[0];
		vr_view.body_forward.j = body[1];
		vr_view.body_forward.k = body[2];
	}
	/* (the helmet off the head, where the hands have it) */
	{
		struct vr_pose const *off = &vr_input_helmet()->pose;
		struct render_camera seen = player.rasterizer_camera;
		real_matrix4x3 pose;
		int axis;

		for (axis = 0; axis < 3; axis++)
			offset[axis] = head[axis] + off->position[axis] - frame->head.position[axis];
		vr_camera_from_pose(&seen, off, offset, &anchor, heading);
		matrix4x3_from_point_and_vectors(&pose, &seen.position, &seen.forward, &seen.up);
		vr_helmet_view_frame(vr_view.unit_index, &pose);
	}
	for (hand_index = 0; hand_index < VR_HAND_COUNT; hand_index++)
	{
		struct vr_hand const *grip = &frame->hand[hand_index];
		int axis;

		vr_view.grip_valid[hand_index] = frame->controllers && grip->tracked;
		for (axis = 0; axis < 3; axis++)
			offset[axis] = head[axis] + grip->grip.position[axis] - frame->head.position[axis];
		vr_view.grips[hand_index] = player.rasterizer_camera;
		vr_camera_from_pose(&vr_view.grips[hand_index], &grip->grip, offset, &anchor, heading);
		{
			struct vr_pose pointing = grip->grip;

			vr_hand_pointing(grip, vr_view.aim_pitch, pointing.orientation);
			vr_view.pointings[hand_index] = player.rasterizer_camera;
			vr_camera_from_pose(&vr_view.pointings[hand_index], &pointing, offset, &anchor, heading);
		}
	}
	/* the weapon's camera, behind the aiming hand: the grip's place less
	its fit's grip along the axes of the aim, turned so that the model's
	barrel lies along it (vr_weapon_in_hand) */
	vr_seat_hands_update();
	vr_view.weapon_in_hand = vr_view.hand_aiming && !vr_view.cinematic;
	vr_trim_update(frame);
	/* (the rules the headset plays by, logged as they change) */
	{
		int rules = vr_rules_active();

		if (rules != vr_view.rules)
		{
			vr_view.rules = rules;
			platform_log("vr: %s", rules ? "a VR server's rules (or a game with no network)" :
				"an ordinary server's rules: the hands as any player's buttons");
		}
	}
	vr_view.places = vr_view.hands_physical && vr_render_dual_wield();
	{
		double elapsed;

		vr_view.period = vr_frame_seconds(&elapsed) ? (real)elapsed :
			frame->display_period > 0.0f ? frame->display_period : 1.0f / 90.0f;
	}
	vr_wind_update(vr_wind_speed(), vr_view.period);
	vr_feel_shield();
	vr_grab_reach();
	vr_board_reach();
	vr_pull_targets(frame, &anchor, heading, head);
	vr_shoulders();
	if (vr_view.places)
	{
		vr_places_update(player.local_player_index);
	}
	else
	{
		vr_view.places_unit = NONE;
		vr_view.flight_weapon = NONE;
	}
	vr_solid_hands(frame, player.local_player_index);
	{
		struct vr_hook_hands hook;
		struct render_camera drawn;

		hook.unit_index = vr_view.unit_index;
		hook.metre = vr_player_metre;
		hook.seconds = vr_view.period;
		hook.steers = config_boolean("vr.hook_steer");
		hook.heading = vr_view.frame_heading;
		hook.head = vr_view.head_camera.position;
		for (hand_index = 0; hand_index < VR_HAND_COUNT; hand_index++)
		{
			hook.hand[hand_index].valid = vr_view.grip_valid[hand_index];
			hook.hand[hand_index].kept = frame->hand[hand_index].kept != 0;
			hook.hand[hand_index].place = vr_solid_camera(hand_index, &vr_view.grips[hand_index], &drawn)->position;
			hook.hand[hand_index].aim = vr_solid_camera(hand_index, &vr_view.pointings[hand_index], &drawn)->forward;
		}
		vr_hook_frame(&hook);
		vr_hook_draw_frame(vr_view.period);
		vr_wrist_frame(vr_view.cinematic || vr_view.seat_hands ? NONE : vr_view.unit_index, &vr_view.head_camera.position,
			&vr_view.head_camera.forward, &vr_view.head_camera.up, &vr_view.grips[VR_HAND_LEFT],
			vr_view.grip_valid[VR_HAND_LEFT], vr_player_metre, vr_view.period);
	}
	{
		struct vr_press_hands press;

		/* (vr_view.stereo is not this frame's yet: its eyes are placed below) */
		press.unit_index = vr_view.hand_aiming && !vr_view.cinematic && vr_view.gestures ? vr_view.unit_index : NONE;
		press.metre = vr_player_metre;
		press.eyes = vr_view.head_camera.position;
		for (hand_index = 0; hand_index < VR_HAND_COUNT; hand_index++)
		{
			press.hand[hand_index].empty = vr_view.grip_valid[hand_index] && vr_board_hand_empty((short)hand_index);
			press.hand[hand_index].closed = (frame->hand[hand_index].buttons & VR_BUTTON_GRIP) != 0;
			press.hand[hand_index].palm = vr_view.grips[hand_index].position;
			press.hand[hand_index].ahead = vr_view.pointings[hand_index].forward;
			press.hand[hand_index].height = frame->hand[hand_index].grip.position[1];
		}
		vr_press_frame(&press);
	}
	{
		struct vr_board_hands board;

		board.unit_index = vr_view.hand_aiming && !vr_view.cinematic && vr_view.gestures ? vr_view.unit_index : NONE;
		board.metre = vr_player_metre;
		board.seconds = vr_view.period;
		board.eyes = vr_view.head_camera.position;
		for (hand_index = 0; hand_index < VR_HAND_COUNT; hand_index++)
		{
			board.hand[hand_index].empty = vr_view.grip_valid[hand_index] && vr_board_hand_empty((short)hand_index);
			board.hand[hand_index].closed = (frame->hand[hand_index].buttons & VR_BUTTON_GRIP) != 0;
			board.hand[hand_index].palm = vr_view.grips[hand_index].position;
		}
		vr_board_frame(&board);
	}
	vr_throw(VR_HAND_LEFT);
	vr_throw(VR_HAND_RIGHT);
	vr_grenades_update();
	vr_swords_update(frame);
	vr_pose_send(frame, player.local_player_index);
	/* (the other hand's grip, for the weapon it may hold) */
	{
		int off = vr_view.main_hand == VR_HAND_LEFT ? VR_HAND_RIGHT : VR_HAND_LEFT, axis;
		struct vr_hand const *hand = &frame->hand[off];
		struct vr_pose pointing = hand->aim;

		vr_view.off_grip_valid = frame->controllers && hand->tracked && !vr_view.cinematic;
		vr_weapon_pointing(frame, off, pointing.orientation);
		for (axis = 0; axis < 3; axis++)
			offset[axis] = head[axis] + hand->grip.position[axis] - frame->head.position[axis];
		vr_solid_moved_to(off, offset);
		vr_view.off_grip = player.rasterizer_camera;
		vr_camera_from_pose(&vr_view.off_grip, &pointing, offset, &anchor, heading);
	}
	{
		/* (a mounted gun's grips and a vehicle's controls shake in the
		hands on them; on foot, not with a weapon of the off hand's own in
		it, dual_wield.c) */
		if (vr_gunner_seat(vr_view.unit_index))
			vr_input_weapon_hands(vr_view.turret_held);
		else if (vr_view.wheel_valid)
			vr_input_weapon_hands(vr_view.wheel_result.held);
		else
			vr_input_weapon_hands(vr_weapon_hands() ? (1 << VR_HAND_LEFT) | (1 << VR_HAND_RIGHT) : 0);
	}
	if (vr_view.weapon_in_hand)
	{
		struct vr_hand const *hand = vr_weapon_hand(frame);
		struct vr_pose aim = hand->aim, model;
		float grip[3], along[3];
		struct render_camera muzzle = player.rasterizer_camera, held = muzzle;
		int axis;

		vr_hand_aim(frame, aim.orientation);
		model = aim;
		vr_weapon_in_hand(vr_held_weapon(), vr_view.weapon_left, aim.orientation, model.orientation,
			along);
		vr_weapon_grip_turned(vr_held_weapon(), vr_view.weapon_left, model.orientation, grip);
		for (axis = 0; axis < 3; axis++)
			offset[axis] = head[axis] + hand->grip.position[axis] - grip[axis] - frame->head.position[axis];
		vr_view.weapon_camera = player.rasterizer_camera;
		vr_camera_from_pose(&vr_view.weapon_camera, &model, offset, &anchor, heading);
		vr_scope_fingers(frame, vr_held_weapon());
		/* (the muzzle's place: a camera there, its position) */
		for (axis = 0; axis < 3; axis++)
			offset[axis] = head[axis] + hand->grip.position[axis] + along[axis] - frame->head.position[axis];
		vr_camera_from_pose(&muzzle, &aim, offset, &anchor, heading);
		vr_view.muzzle = muzzle.position;
		vr_view.barrel = muzzle.forward;
		for (axis = 0; axis < 3; axis++)
			offset[axis] -= along[axis];
		vr_camera_from_pose(&held, &aim, offset, &anchor, heading);
		vr_shot_origin(&muzzle, &held.position, &vr_view.shot_origin);
	}
	/* (the other hand's weapon, behind that hand as the weapon in hand is
	behind its own, along where that hand points) */
	vr_view.other_valid = FALSE;
	if (vr_view.weapon_in_hand && vr_view.off_grip_valid && dual_wield_weapon(vr_view.unit_index) != NONE)
	{
		int off = vr_view.main_hand == VR_HAND_LEFT ? VR_HAND_RIGHT : VR_HAND_LEFT;
		struct vr_hand const *hand = &frame->hand[off];
		struct vr_pose aim = hand->aim, model;
		float grip[3], along[3];
		struct render_camera muzzle = player.rasterizer_camera;
		int axis;

		vr_weapon_pointing(frame, off, aim.orientation);
		model = aim;
		vr_weapon_in_hand(dual_wield_weapon(vr_view.unit_index), vr_view.main_hand != VR_HAND_LEFT, aim.orientation,
			model.orientation, along);
		vr_weapon_grip_turned(dual_wield_weapon(vr_view.unit_index), vr_view.main_hand != VR_HAND_LEFT, model.orientation,
			grip);
		for (axis = 0; axis < 3; axis++)
			offset[axis] = head[axis] + hand->grip.position[axis] - grip[axis] - frame->head.position[axis];
		vr_solid_moved_to(off, offset);
		vr_view.other_camera = player.rasterizer_camera;
		vr_camera_from_pose(&vr_view.other_camera, &model, offset, &anchor, heading);
		for (axis = 0; axis < 3; axis++)
			offset[axis] = head[axis] + hand->grip.position[axis] + along[axis] - frame->head.position[axis];
		vr_solid_moved_to(off, offset);
		vr_camera_from_pose(&muzzle, &aim, offset, &anchor, heading);
		vr_view.other_muzzle = muzzle.position;
		vr_view.other_barrel = muzzle.forward;
		vr_shot_origin(&muzzle, &vr_view.off_grip.position, &vr_view.other_shot_origin);
		vr_view.other_valid = TRUE;
	}
	vr_melee_update(player.local_player_index);
	window_index = 2;
	vr_view.scope = vr_view.weapon_in_hand && !vr_view.bare && vr_scope_window(frame, &player, &anchor, heading,
		head, &windows[window_index]);
	/* (its light, before the zoom) */
	vr_scope_light(vr_view.scope_look.sight.glow);
	if (!vr_view.scope && vr_view.scope_look.sight.glow > 0.0f && vr_view.weapon_in_hand && !vr_view.bare)
		vr_scope_lens(frame);
	vr_view.tank_shoots = TRUE;
	/* (none for a sword) */
	if ((vr_view.weapon_in_hand && !vr_view.bare && !vr_sword_held(vr_view.main_hand)) ||
		(vr_view.seat_aiming && !vr_view.cinematic))
		vr_reticle(frame, player.local_player_index, &anchor, heading, head);
	vr_tank_gun_update(player.local_player_index);
	vr_hatch_frame(frame);
	if (vr_view.scope)
		vr_view.pass_of_window[window_index++] = _vr_render_pass_scope;
	{
		real step = frame->display_period / VR_SCOPE_LIGHTS;

		vr_view.scope_lit += vr_view.scope && vr_view.scope_on_screen ? step : -step;
		vr_view.scope_lit = PIN(vr_view.scope_lit, 0.0f, 1.0f);
		step = frame->display_period / VR_SCOPE_OPENS;
		vr_view.scope_open += vr_view.scope && vr_view.scope_on_screen && vr_view.scope_look.in ? step : -step;
		vr_view.scope_open = PIN(vr_view.scope_open, 0.0f, 1.0f);
	}
	windows[window_index] = player;
	windows[window_index].rasterizer_camera = vr_view.head_camera;
	windows[window_index].render_camera = vr_view.head_camera;
	vr_hud_bounds(&vr_view.head_camera, &vr_view.hud_bounds);
	vr_view.pass_of_window[window_index++] = _vr_render_pass_hud;
	windows[window_index++] = console;
	vr_vehicle_screen_update();
	vr_view.stereo = TRUE;
	return window_index;
}

/* ---------- the screen in a Ghost's hood */

struct vr_screen_hull_source
{
	struct object_mesh const *mesh;
	real_point3d eye;
};

/* vr_screen_triangle: the hull's, in the root node's frame, from the eyes
(its parts at rest) */
static int vr_screen_source_triangle(
	const void *hull,
	long index,
	float corners[3][3])
{
	struct vr_screen_hull_source const *source = (struct vr_screen_hull_source const *)hull;
	short corner, axis;

	if (index >= source->mesh->triangle_count)
		return 0;
	for (corner = 0; corner < 3; corner++)
	{
		real_point3d place;

		matrix4x3_transform_point(&source->mesh->inverse[0],
			&source->mesh->vertices[source->mesh->triangles[index][corner]].position, &place);
		for (axis = 0; axis < 3; axis++)
			corners[corner][axis] = (place.n[axis] - source->eye.n[axis]) / VR_UNITS_PER_METRE;
	}
	return 1;
}

/* the hood's lining, whose lower wall the vehicle's display is painted on */
#define VR_DISPLAY_SHADER "vehicles\\ghost\\shaders\\ghost self illuminated"
/* the hull's triangles that reach the display (vr_screen_gl.c's outline), in
the model: ahead, aside and up (metres); and laid this much before the hull */
#define VR_DISPLAY_AHEAD_LEAST 0.75f
#define VR_DISPLAY_AHEAD_MOST 1.06f
#define VR_DISPLAY_ASIDE 0.26f
#define VR_DISPLAY_LOWEST 0.60f
#define VR_DISPLAY_HIGHEST 0.90f
#define VR_DISPLAY_BEFORE 0.004f
#define VR_DISPLAY_TRIANGLES 128

static void vr_display_fit(
	struct vr_screen_hull_source const *source)
{
	/* (the hull's frame is its root node's, which the model has ahead of its
	origin and over it) */
	real_point3d seat;
	static float corners[VR_DISPLAY_TRIANGLES * 3][3];
	static float const least[3] = { VR_DISPLAY_AHEAD_LEAST, -VR_DISPLAY_ASIDE, VR_DISPLAY_LOWEST };
	static float const most[3] = { VR_DISPLAY_AHEAD_MOST, VR_DISPLAY_ASIDE, VR_DISPLAY_HIGHEST };
	float triangle[3][3];
	long index, count = 0;
	short corner, axis;

	matrix4x3_inverse_transform_point(&source->mesh->inverse[0], &source->eye, &seat);
	for (axis = 0; axis < 3; axis++)
		vr_view.screen_seat[axis] = seat.n[axis] / VR_UNITS_PER_METRE;
	index = tag_loaded('soso', VR_DISPLAY_SHADER);
	vr_view.display_shader = index == NONE ? NULL : shader_definition_get(index);
	for (index = 0; vr_view.display_shader && count < VR_DISPLAY_TRIANGLES &&
		vr_screen_source_triangle(source, index, triangle); index++)
	{
		boolean out = FALSE;

		for (axis = 0; axis < 3; axis++)
		{
			float from = vr_view.screen_seat[axis];

			out |= (triangle[0][axis] + from < least[axis] && triangle[1][axis] + from < least[axis] &&
				triangle[2][axis] + from < least[axis]) || (triangle[0][axis] + from > most[axis] &&
				triangle[1][axis] + from > most[axis] && triangle[2][axis] + from > most[axis]);
		}
		if (out)
			continue;
		for (corner = 0; corner < 3; corner++)
		{
			real_vector3d way = *(real_vector3d const *)triangle[corner];
			real away = normalize3d(&way);

			scale_vector3d(&way, away - VR_DISPLAY_BEFORE, (real_vector3d *)corners[count * 3 + corner]);
		}
		count++;
	}
	vr_screen_gl_display_store(corners[0], (int)count * 3);
	platform_log("vr: the vehicle's own display %s", count ? "lit" : "not found");
}

/* once a frame: the screen of the Ghost the player drives, seen from its
seat, fitted to its hood once its driver sits still, and opening then */
static void vr_vehicle_screen_update(
	void)
{
	long vehicle_index;
	struct unit_seat const *seat;
	struct vr_vehicle_definition const *definition;
	long definition_index;
	real_point3d eye;

	vr_view.screen_marked = FALSE;
	if (!vr_view.screens || !vr_view.seat_view || vr_view.cinematic || cinematic_in_progress() ||
		!vr_seat_of(vr_view.unit_index, &vehicle_index, &seat) || !TEST_FLAG(seat->flags, _unit_seat_driver_bit))
	{
		vr_view.screen_vehicle_index = NONE;
		return;
	}
	definition_index = vehicle_datum_get(vehicle_index)->definition_index;
	definition = (struct vr_vehicle_definition const *)tag_get(VEHICLE_DEFINITION_TAG, definition_index);
	if (definition->type != _vr_vehicle_alien_scout || !vr_seat_eye(&eye) || !vr_view.seat_eye_valid ||
		(vr_view.seat_hands && !vr_view.seat_closer_valid))
	{
		vr_view.screen_vehicle_index = NONE;
		return;
	}
	if (vr_view.screen_vehicle_index != vehicle_index)
	{
		vr_view.screen_vehicle_index = vehicle_index;
		vr_view.screen_open = 0.0f;
	}
	if (vr_view.screen_definition_index != definition_index)
	{
		static struct vr_screen fitted;
		struct vr_screen_hull_source source;

		vr_view.screen_definition_index = definition_index;
		vr_view.screen_fits = FALSE;
		source.mesh = object_mesh_get(vehicle_index);
		matrix4x3_inverse_transform_point(object_get_node_matrix(vehicle_index, 0), &eye, &source.eye);
		/* (the model's middle, whatever its driver's head leans to) */
		source.eye.y = 0.0f;
		vr_view.screen_eye = source.eye;
		if (source.mesh && vr_screen_fit(vr_screen_source_triangle, &source, &fitted))
		{
			vr_view.screen_fits = (boolean)vr_screen_gl_store(fitted.vertices, sizeof(fitted.vertices),
				sizeof(fitted.vertices[0]), offsetof(struct vr_screen_vertex, edge), fitted.indices,
				VR_SCREEN_GLASS_INDICES, VR_SCREEN_INDICES);
			vr_display_fit(&source);
		}
		platform_log("vr: %s", vr_view.screen_fits ? "the vehicle's hood is its screen" : "no hood for a screen in the vehicle");
	}
	vr_view.screen_open = vr_screen_open(vr_view.screen_open, TRUE, vr_frame_get()->display_period);
}

/* what is laid out in metres from a place in a vehicle's root node's frame,
to the clip space of the picture being drawn (Direct3D's, column by column) */
static void vr_shell_clip(
	real_matrix4x3 const *node,
	real_point3d const *from,
	float clip[16])
{
	real_matrix4x3 const *to_view = &global_window_parameters.frustum.world_to_view;
	real_vector3d const *axes[3];
	real_point3d corner;
	short axis, column;

	axes[0] = &node->forward;
	axes[1] = &node->left;
	axes[2] = &node->up;
	matrix4x3_transform_point(node, from, &corner);
	for (axis = 0; axis < 4; axis++)
	{
		real_vector3d seen;
		real_point3d place;

		if (axis < 3)
		{
			scale_vector3d(axes[axis], node->scale * VR_UNITS_PER_METRE, &seen);
			matrix4x3_transform_normal(to_view, &seen, &seen);
		}
		else
		{
			matrix4x3_transform_point(to_view, &corner, &place);
			seen = *(real_vector3d *)&place;
		}
		for (column = 0; column < 4; column++)
		{
			clip[axis * 4 + column] =
				seen.i * global_window_parameters.frustum.projection_matrix[0][column] +
				seen.j * global_window_parameters.frustum.projection_matrix[1][column] +
				seen.k * global_window_parameters.frustum.projection_matrix[2][column] +
				(axis == 3 ? global_window_parameters.frustum.projection_matrix[3][column] : 0.0f);
		}
	}
}

void vr_render_vehicle_begin(
	long object_index,
	real_matrix4x3 const *nodes)
{
	struct vr_screen_view *view = &vr_view.screen;
	real_vector3d velocity;
	real_point3d eye;
	real most, shut;
	short axis;

	if (VR_RENDER_EYE() && object_index != NONE && object_index == vr_view.wheel_vehicle_index &&
		vr_view.wheel_valid && vr_view.wheel_sticks)
	{
		halo_vr_moved_vertices(vr_view.stick_moved, VR_HAND_COUNT, vr_view.stick_serial);
	}
	/* (their own body, whose head and arms are folded away: looking down the
	collar or into a shoulder, the shell's inside is there, not the ground
	behind their back) */
	if (VR_RENDER_EYE() && object_index != NONE && object_index == vr_view.unit_index)
		halo_vr_two_sided(TRUE);
	if (!VR_RENDER_EYE() || object_index != vr_view.screen_vehicle_index || object_index == NONE ||
		!vr_view.screen_fits || !nodes)
	{
		return;
	}
	vr_shell_clip(&nodes[0], &vr_view.screen_eye, view->clip);
	matrix4x3_inverse_transform_point(&nodes[0], &global_window_parameters.camera.position, &eye);
	for (axis = 0; axis < 3; axis++)
	{
		view->eye[axis] = (eye.n[axis] - vr_view.screen_eye.n[axis]) / VR_UNITS_PER_METRE;
		view->up[axis] = (axis == 0 ? &nodes[0].forward : axis == 1 ? &nodes[0].left : &nodes[0].up)->k;
	}
	shut = 1.0f - vr_view.screen_open;
	view->open = 1.0f - shut * shut * shut;
	view->heading = vr_yaw_of(nodes[0].forward.n, 0.0f);
	most = ((struct vr_vehicle_definition const *)tag_get(VEHICLE_DEFINITION_TAG, vr_view.screen_definition_index))->speed[0];
	object_get_velocities(object_index, &velocity, NULL);
	view->speed = most > 0.0f ? PIN(magnitude3d(&velocity) / most, 0.0f, 1.0f) : 0.0f;
	view->kilometres = magnitude3d(&velocity) * (real)TICKS_PER_SECOND * 3.6f / VR_UNITS_PER_METRE;
	view->seat[0] = vr_view.screen_seat[0];
	view->seat[1] = vr_view.screen_seat[2];
	vr_view.screen_marked = (boolean)vr_screen_gl_mark(view);
	if (vr_view.screen_marked)
		halo_vr_screen_hull(TRUE);
}

void vr_render_vehicle_end(
	void)
{
	halo_vr_moved_vertices(NULL, 0, 0);
	halo_vr_two_sided(FALSE);
	if (vr_view.screen_marked)
		halo_vr_screen_hull(FALSE);
}

/* a tank's marks, in the eye being drawn */
static void vr_tank_marks_draw(
	void)
{
	struct render_frustum const *frustum = &global_window_parameters.frustum;
	struct render_camera const *camera = &global_window_parameters.camera;
	int index, axis, column;

	for (index = 0; vr_view.tank_marks_shown && index < NUMBER_OF_VR_TANK_MARKS; index++)
	{
		struct vr_tank_mark *mark = &vr_view.tank_marks[index];
		float *clip[3];
		real_vector3d ways[3];
		real_point3d place;
		real away;

		if (!(mark->shown > 0.0f))
			continue;
		clip[0] = mark->middle;
		clip[1] = mark->right;
		clip[2] = mark->up;
		/* (facing the eye: a degree across the way to it) */
		vector_from_points3d(&camera->position, &vr_view.tank_marked[index], &ways[0]);
		away = normalize3d(&ways[0]) * 0.0174533f;
		cross_product3d(&ways[0], global_up3d, &ways[1]);
		normalize3d(&ways[1]);
		cross_product3d(&ways[1], &ways[0], &ways[2]);
		matrix4x3_transform_point(&frustum->world_to_view, &vr_view.tank_marked[index], &place);
		for (axis = 0; axis < 3; axis++)
		{
			real_vector3d seen;

			if (axis)
			{
				scale_vector3d(&ways[axis], away, &seen);
				matrix4x3_transform_normal(&frustum->world_to_view, &seen, &seen);
			}
			else
			{
				seen = *(real_vector3d *)&place;
			}
			for (column = 0; column < 4; column++)
			{
				clip[axis][column] = seen.i * frustum->projection_matrix[0][column] +
					seen.j * frustum->projection_matrix[1][column] + seen.k * frustum->projection_matrix[2][column] +
					(axis ? 0.0f : frustum->projection_matrix[3][column]);
			}
		}
		vr_tank_gl_mark(mark);
	}
}

/* the shell round a tank's driver shut in, in the eye being drawn */
static void vr_hatch_draw(
	void)
{
	struct vr_hatch_view *view = &vr_view.hatch_view;
	real_matrix4x3 root = vr_view.tank_root;
	real_vector3d axes[3], ahead;
	real_point3d eye;
	real north = global_scenario_get()->local_north, angle = vr_tank_rock(&vr_view.tank_cannon);
	short axis;

	if (!vr_view.hatch.shut || !vr_view.hatch_fits || !vr_view.seat_view || !vr_view.seat_world ||
		vr_view.tank_index != vr_view.seat_vehicle_index)
	{
		return;
	}
	if (angle != 0.0f)
		vr_tank_rock_nodes(&root, 1, angle);
	vr_shell_clip(&root, &vr_view.tank_rest, view->clip);
	matrix4x3_inverse_transform_point(&root, &global_window_parameters.camera.position, &eye);
	set_real_vector3d(&axes[0], (real)cos(north), (real)sin(north), 0.0f);
	set_real_vector3d(&axes[1], -(real)sin(north), (real)cos(north), 0.0f);
	axes[2] = *global_up3d;
	for (axis = 0; axis < 3; axis++)
	{
		view->eye[axis] = (eye.n[axis] - vr_view.tank_rest.n[axis]) / VR_UNITS_PER_METRE;
		matrix4x3_inverse_transform_normal(&root, &axes[axis], &ahead);
		view->world[axis][0] = ahead.i;
		view->world[axis][1] = ahead.j;
		view->world[axis][2] = ahead.k;
	}
	vr_hatch_gl_draw(view);
}

void vr_render_screens(
	void)
{
	if (VR_RENDER_EYE())
		vr_hatch_draw();
	if (VR_RENDER_EYE() && vr_view.screen_marked)
	{
		vr_screen_gl_draw(&vr_view.screen);
		vr_screen_gl_display_draw(&vr_view.screen);
	}
	vr_view.screen_marked = FALSE;
	if (VR_RENDER_EYE())
	{
		vr_scope_screen_draw();
		vr_hook_draw(vr_view.unit_index);
		vr_wrist_draw();
		vr_tank_marks_draw();
	}
	vr_hook_draw_others();
}

/* (the scope's window has the index 2: the lens flares' hidden parts are
kept by the index) */
short vr_render_window_at(
	short place)
{
	static short const order[3] = { 2, 0, 1 };

	return vr_view.stereo && vr_view.scope && place < 3 ? order[place] : place;
}

short vr_render_window_place(
	short window_index)
{
	return vr_view.stereo && vr_view.scope && window_index < 3 ? (short)((window_index + 1) % 3) : window_index;
}

void vr_render_window_begin(
	short window_index)
{
	vr_render_pass = vr_view.stereo && window_index >= 0 && window_index <= MAXIMUM_WINDOWS ?
		vr_view.pass_of_window[window_index] : _vr_render_pass_none;
	if (VR_RENDER_EYE())
		halo_vr_hidden_area(vr_render_pass == _vr_render_pass_right_eye);
}

void vr_render_window_end(
	short window_index)
{
	if (VR_RENDER_EYE())
	{
		/* (the eye looks along its z, either way: w is the distance, in the
		game's units) */
		float clip[3];
		real weapon_near = rasterizer_globals.first_person_weapon_near_clip_distance;
		real weapon_far = rasterizer_globals.first_person_weapon_far_clip_distance;

		clip[0] = global_window_parameters.frustum.projection_matrix[2][2] /
			global_window_parameters.frustum.projection_matrix[2][3];
		clip[1] = global_window_parameters.frustum.projection_matrix[3][2] / vr_player_metre;
		/* (the hands and the weapon are drawn in a projection of their own:
		render_camera_hack_frustum_z) */
		clip[2] = global_window_parameters.frustum.projection_matrix[3][2] * (weapon_far - weapon_near) /
			(weapon_near * weapon_far * -2.0f);
		halo_vr_hidden_area(-1);
		halo_vr_resolve_eye(vr_render_pass == _vr_render_pass_right_eye, clip);
	}
	else if (VR_RENDER_SCOPE())
		halo_vr_resolve_scope(vr_view.scope_window.x0, vr_view.scope_window.y0, vr_view.scope_window.x1,
			vr_view.scope_window.y1);
	vr_render_pass = _vr_render_pass_none;
}

void vr_render_frustum_bounds(
	union real_rectangle2d *bounds)
{
	if (VR_RENDER_EYE())
		*bounds = vr_view.eye_bounds[vr_render_pass == _vr_render_pass_right_eye];
	else if (VR_RENDER_HUD())
		*bounds = vr_view.hud_bounds;
	else if (VR_RENDER_SCOPE())
		*bounds = vr_view.scope_bounds;
}

void vr_render_weapon_camera(
	struct render_camera *camera)
{
	struct render_camera const *pose = vr_view.weapon_in_hand ? &vr_view.weapon_camera : &vr_view.head_camera;

	if (!vr_view.stereo)
		return;
	camera->position = pose->position;
	camera->forward = pose->forward;
	camera->up = pose->up;
}

/* vr_shot_start: what a shot meets of the world, the player's own body left
out (`world`: the unit) */
static int vr_shot_way_meets(
	void const *world,
	float const from[3],
	float const step[3],
	float *part)
{
	struct collision_result collision;

	if (!collision_test_vector(_collision_test_for_projectiles_flags, (real_point3d const *)from,
		(real_vector3d const *)step, *(long const *)world, &collision))
	{
		return FALSE;
	}
	*part = collision.t;
	return TRUE;
}

/* where a shot starts of the weapon whose muzzle's place and barrel's way
`muzzle` has, held at `hand` (vr_shot.c) */
static void vr_shot_origin(
	struct render_camera const *muzzle,
	real_point3d const *hand,
	real_point3d *origin)
{
	vr_shot_start(vr_shot_way_meets, &vr_view.unit_index, vr_view.head_camera.position.n, hand->n,
		muzzle->position.n, muzzle->forward.n, origin->n);
}

/* a place in the weapon's camera's axes: LOCAL's, in metres */
static void vr_weapon_from_camera(
	struct render_camera const *camera,
	real_vector3d const *left,
	real_point3d const *place,
	float from_camera[3])
{
	real_vector3d relative;

	vector_from_points3d(&camera->position, place, &relative);
	from_camera[0] = (float)(-dot_product3d(&relative, left) / VR_UNITS_PER_METRE);
	from_camera[1] = (float)(dot_product3d(&relative, &camera->up) / VR_UNITS_PER_METRE);
	from_camera[2] = (float)(-dot_product3d(&relative, &camera->forward) / VR_UNITS_PER_METRE);
}

/* where the model's barrel is, from its pose (before the arms are
mirrored: the weapon never is): the first-person weapon `weapon`'s (the
weapon in hand's or the other hand's, first_person_weapons.h), the weapon
`weapon_index`, posed from `camera`; `seen`, it is drawn so */
static void vr_weapon_learn_posed(
	short weapon,
	struct render_camera const *camera,
	long weapon_index,
	real_matrix4x3 const *matrices,
	short count,
	boolean seen)
{
	struct vr_weapon_fit *fit = vr_weapon_fit(weapon_index);
	struct vr_weapon_found found;
	struct vr_weapon_places places;
	struct object_marker marker;
	real_vector3d left;
	real_vector3d ways[2];
	real_point3d palm, off_palm, ends[2];
	float *muzzle = places.muzzle, *forward = places.forward, *grip = places.grip, *off = places.off, length;
	boolean off_valid;
	int axis, by;

	/* (a map's own without a marker of use is learnt once, whole: from its
	surface, which is not read again each frame) */
	if (fit && fit->by != VR_WEAPON_BY_MARKER)
		return;
	/* (the game's forward, left and up are LOCAL's -z, -x and y) */
	cross_product3d(&camera->up, &camera->forward, &left);
	csmemset(&found, 0, sizeof(found));
	found.marked = first_person_weapon_get_marker_by_name(weapon_index, "primary trigger", &marker, 1) >= 1;
	if (found.marked)
	{
		vr_weapon_from_camera(camera, &left, &marker.matrix.position, found.marker);
		found.along[0] = (float)-dot_product3d(&marker.matrix.forward, &left);
		found.along[1] = (float)dot_product3d(&marker.matrix.forward, &camera->up);
		found.along[2] = (float)-dot_product3d(&marker.matrix.forward, &camera->forward);
	}
	found.palmed = vr_arms_model_palms(matrices, count, first_person_weapon_get_animation_graph(weapon),
		vr_hands_model(), &palm, &off_palm);
	if (found.palmed)
	{
		vr_weapon_from_camera(camera, &left, &palm, found.palm);
		vr_weapon_from_camera(camera, &left, &off_palm, found.off);
	}
	if (fit)
	{
		/* (what its surface told of it as it was first seen) */
		found.drawn = fit->drawn;
		found.palm_away = fit->palm_away;
		found.off_away = fit->off_away;
	}
	else
	{
		real_point3d const *of[3];
		real away[3];

		of[0] = found.marked ? &marker.matrix.position : &camera->position;
		of[1] = found.palmed ? &palm : &camera->position;
		of[2] = found.palmed ? &off_palm : &camera->position;
		ways[0] = camera->forward;
		negate_vector3d(&camera->forward, &ways[1]);
		subtract_vectors3d(&ways[1], &camera->up, &ways[1]);
		normalize3d(&ways[1]);
		found.drawn = vr_weapon_drawn(weapon, weapon_index, matrices, count, of, away, 3, ways, ends, 2);
		if (found.drawn)
		{
			vr_weapon_from_camera(camera, &left, &ends[0], found.front);
			vr_weapon_from_camera(camera, &left, &ends[1], found.end);
			found.marker_away = (float)(away[0] / VR_UNITS_PER_METRE);
			found.palm_away = (float)(away[1] / VR_UNITS_PER_METRE);
			found.off_away = (float)(away[2] / VR_UNITS_PER_METRE);
		}
	}
	by = vr_weapon_places_of(&found, vr_weapon_grip, &places);
	/* (its marker astray for a moment: an animation) */
	if (fit && by != VR_WEAPON_BY_MARKER)
		return;
	off_valid = (boolean)places.off_valid;
	if (!fit)
	{
		fit = &vr_view.fits[vr_view.next_fit];
		vr_view.next_fit = (short)((vr_view.next_fit + 1) % VR_WEAPON_FITS);
		fit->valid = TRUE;
		fit->off_valid = FALSE;
		fit->trim_read = 0;
		csmemset(&fit->trim, 0, sizeof(fit->trim));
		fit->definition_index = object_get(weapon_index)->definition_index;
		memcpy(fit->muzzle, muzzle, sizeof(fit->muzzle));
		memcpy(fit->forward, forward, sizeof(fit->forward));
		/* (the hand goes there, as the fit's next ones ease it; a weapon not
		drawn yet has it at once) */
		memcpy(fit->grip, seen && by == VR_WEAPON_BY_MARKER ? vr_weapon_grip : grip, sizeof(fit->grip));
		fit->by = (short)by;
		fit->drawn = (boolean)found.drawn;
		fit->held = (boolean)places.held;
		fit->palm_away = found.palm_away;
		fit->off_away = found.off_away;
		if (off_valid)
		{
			platform_log("vr: weapon %lx's other hand %.3f to the right of its grip, %.3f above it, %.3f ahead",
				fit->definition_index, (double)off[0], (double)off[1], (double)-off[2]);
		}
		platform_log("vr: weapon %lx (%s, %.32s)'s barrel at %.3f %.3f %.3f, along %.3f %.3f %.3f, its grip at %.3f %.3f %.3f",
			fit->definition_index, tag_get_name(fit->definition_index),
			weapon_definition_get(fit->definition_index)->weapon.label,
			(double)muzzle[0], (double)muzzle[1], (double)muzzle[2],
			(double)forward[0], (double)forward[1], (double)forward[2], (double)grip[0], (double)grip[1], (double)grip[2]);
		if (by != VR_WEAPON_BY_MARKER)
		{
			platform_log("vr: weapon %lx has no marker at its muzzle: its barrel is %s", fit->definition_index,
				by == VR_WEAPON_BY_SURFACE ? "the foremost of it" : "ahead of the hand");
		}
	}
	else
	{
		for (axis = 0; axis < 3; axis++)
		{
			fit->muzzle[axis] += (muzzle[axis] - fit->muzzle[axis]) * VR_WEAPON_FIT_EASE;
			fit->forward[axis] += (forward[axis] - fit->forward[axis]) * VR_WEAPON_FIT_EASE;
			fit->grip[axis] += (grip[axis] - fit->grip[axis]) * VR_WEAPON_FIT_EASE;
		}
	}
	/* (whole at once: nothing is drawn by it, only where the hand is let
	take hold, and which way the weapon lies between the two) */
	for (axis = 0; off_valid && axis < 3; axis++)
		fit->off[axis] = fit->off_valid ? fit->off[axis] + (off[axis] - fit->off[axis]) * VR_WEAPON_FIT_EASE : off[axis];
	fit->off_valid = fit->off_valid || off_valid;
	length = (float)sqrt(fit->forward[0] * fit->forward[0] + fit->forward[1] * fit->forward[1] +
		fit->forward[2] * fit->forward[2]);
	for (axis = 0; axis < 3; axis++)
		fit->forward[axis] /= length;
}

/* ... once a frame: as it is idle, and once before that */
static void vr_weapon_learn(
	short weapon,
	struct render_camera const *camera,
	long weapon_index)
{
	real_matrix4x3 *matrices, now[MAXIMUM_NODES_PER_ANIMATION], rest[MAXIMUM_NODES_PER_ANIMATION];
	boolean idle = first_person_weapon_idle(weapon);
	short count;

	if (weapon_index == NONE || !(matrices = first_person_weapon_get_node_matrices(weapon, &count)))
		return;
	vr_rest_learn(weapon, camera, weapon_index, matrices, count);
	/* (one never seen at rest, as it is drawn: as its animations have it
	there, posed so for as long as it is looked at) */
	if (!idle && (vr_weapon_fit(weapon_index) || !vr_rest_pose(weapon, camera, rest, count)))
		return;
	if (!idle)
	{
		memcpy(now, matrices, sizeof(*now) * count);
		memcpy(matrices, rest, sizeof(*rest) * count);
	}
	vr_weapon_learn_posed(weapon, camera, weapon_index, matrices, count, idle);
	if (!idle)
		memcpy(matrices, now, sizeof(*now) * count);
}

/* a matrix across the plane through `middle` */
static void vr_matrix_mirror(
	real_matrix4x3 *matrix,
	real_point3d const *middle,
	real_vector3d const *normal)
{
	real_vector3d *axes[3];
	real_vector3d offset;
	real along;
	int axis;

	axes[0] = &matrix->forward;
	axes[1] = &matrix->left;
	axes[2] = &matrix->up;
	vector_from_points3d(middle, &matrix->position, &offset);
	along = 2.0f * dot_product3d(&offset, normal);
	matrix->position.x -= normal->i * along;
	matrix->position.y -= normal->j * along;
	matrix->position.z -= normal->k * along;
	for (axis = 0; axis < 3; axis++)
	{
		along = 2.0f * dot_product3d(axes[axis], normal);
		axes[axis]->i -= normal->i * along;
		axes[axis]->j -= normal->j * along;
		axes[axis]->k -= normal->k * along;
	}
}

/* in the left hand, the arms (the nodes the hands' model has and the
weapon's has not) mirrored across the
weapon's own upright plane, along its barrel (the weapon camera's left its
normal, the barrel's side of the camera from the model's learnt muzzle):
the right hand that holds the weapon becomes a left hand on its grip, the
other a right hand. The weapon stays as it is, as the right hand holds it,
its markers (its muzzle's, its flashlight's) with it; but how an animation
moves it from there is mirrored, each part of it, or a reload would turn it
out of the hand. FALSE if not mirrored. The first-person weapon `weapon`'s (the weapon in hand's or the
other hand's, first_person_weapons.h), the weapon `weapon_index`, posed from
`camera` */
static boolean vr_arms_mirror(
	real_matrix4x3 *matrices,
	short node_count,
	short weapon,
	struct render_camera const *camera,
	long weapon_index)
{
	struct vr_weapon_fit const *fit = vr_weapon_fit(weapon_index);
	boolean arms[MAXIMUM_NODES_PER_ANIMATION];
	real_matrix4x3 const *rest = vr_rest_nodes(weapon, weapon_index, node_count);
	real_matrix4x3 from_camera;
	real_vector3d normal;
	real_point3d middle;
	short index;

	if (node_count > MAXIMUM_NODES_PER_ANIMATION)
		return FALSE;
	matrix4x3_from_point_and_vectors(&from_camera, &camera->position, &camera->forward, &camera->up);
	if (first_person_weapon_arm_nodes(weapon, arms, node_count) <= 0)
		return FALSE;
	cross_product3d(&camera->up, &camera->forward, &normal);
	if (!(normalize3d(&normal) > 0.0f))
		return FALSE;
	/* (the camera's right of the barrel: against its left) */
	point_from_line3d(&camera->position, &normal,
		-(fit ? fit->muzzle[0] : vr_weapon_grip[0]) * VR_UNITS_PER_METRE, &middle);
	for (index = 0; index < node_count; index++)
	{
		real_matrix4x3 *matrix = &matrices[index];

		if (!arms[index])
		{
			real_matrix4x3 at_rest, mirrored, local;

			if (!rest)
				continue;
			vr_arms_attach(&from_camera, &rest[index], &at_rest);
			mirrored = at_rest;
			vr_matrix_mirror(&mirrored, &middle, &normal);
			vr_matrix_mirror(matrix, &middle, &normal);
			vr_arms_detach(&mirrored, &at_rest, &local);
			mirrored = *matrix;
			vr_arms_attach(&mirrored, &local, matrix);
			continue;
		}
		vr_matrix_mirror(matrix, &middle, &normal);
	}
	return TRUE;
}

/* the player's hand this frame, for the arms */
static void vr_arms_hand_get(
	short hand,
	struct vr_arms_hand *out)
{
	struct vr_hand const *state = &vr_frame_get()->hand[hand];
	struct render_camera drawn;
	real hold = vr_view.seat_hold[hand];
	short place;

	vr_solid_camera(hand, &vr_view.grips[hand], &drawn);
	out->valid = vr_view.grip_valid[hand];
	out->forward = drawn.forward;
	out->up = drawn.up;
	point_from_line3d(&drawn.position, &vr_view.seat_shift[hand], 1.0f, &out->grip);
	/* (about the gun's handle, upright on it as the gun is) */
	if (vr_view.seat_hands && hold > 0.0f && vr_gunner_seat(vr_view.unit_index))
	{
		scale_vector3d(&out->forward, 1.0f - hold, &out->forward);
		scale_vector3d(&out->up, 1.0f - hold, &out->up);
		point_from_line3d((real_point3d const *)&out->forward, &vr_view.turret_up, hold, (real_point3d *)&out->forward);
		point_from_line3d((real_point3d const *)&out->up, &vr_view.turret_back, hold, (real_point3d *)&out->up);
		if (!(normalize3d(&out->forward) > 0.0f) || !(normalize3d(&out->up) > 0.0f))
		{
			out->forward = vr_view.turret_up;
			out->up = vr_view.turret_back;
		}
		out->valid |= (vr_view.turret_held & (1 << hand)) != 0;
	}
	/* (on the wheel, or resting on its face: vr_wheel.c) */
	if (vr_view.seat_hands && vr_view.wheel_valid)
	{
		real_vector3d place;

		scale_vector3d((real_vector3d const *)vr_view.wheel_result.hand[hand].place, vr_player_metre, &place);
		matrix4x3_transform_point(&vr_view.wheel_matrix, (real_point3d const *)&place, &out->grip);
		matrix4x3_transform_normal(&vr_view.wheel_matrix, (real_vector3d const *)vr_view.wheel_result.hand[hand].thumb,
			&out->forward);
		matrix4x3_transform_normal(&vr_view.wheel_matrix, (real_vector3d const *)vr_view.wheel_result.hand[hand].wrist,
			&out->up);
		hold = vr_view.wheel_result.hand[hand].hold;
		out->valid |= (vr_view.wheel_result.held & (1 << hand)) != 0;
	}
	/* (closed about a control of the seat's, or a grenade, or a sword's bar) */
	if (vr_input_grenade_held(hand))
		hold = MAX(hold, VR_GRENADE_CLOSED);
	if (vr_sword_held(hand))
		hold = 1.0f;
	out->squeeze = MAX(state->squeeze, hold);
	out->index = MAX(state->index, hold);
	out->thumb = MAX(state->thumb, hold);
	out->index_off = state->index_off;
	for (place = 0; place < VR_THUMB_PLACES; place++)
		out->thumb_over[place] = state->thumb_over[place] * (1.0f - PIN(hold, 0.0f, 1.0f));
}

/* each arm its own (vr.arms "free"): from its shoulder, the weapon's hand
holding the weapon (or with no `graph`, none: the hands' model's own pose,
its right hand the player's), the other its controller (vr_arms.c). With
`other`, the arms of the weapon the other hand holds (dual_wield.c): its
weapon's hand that other hand, its other arm not drawn; and while that
weapon is drawn, the weapon in hand's other arm is not either (each hand
holds its own) */
static void vr_arms_update(
	struct animation_graph *graph,
	real_matrix4x3 *matrices,
	short count,
	boolean other)
{
	struct vr_frame const *frame = vr_frame_get();
	struct model *hands = vr_hands_model();
	struct vr_arms_pose pose;
	struct vr_weapon_fit const *fit;
	short main_hand = !graph ? VR_HAND_RIGHT : vr_view.weapon_left ? VR_HAND_LEFT : VR_HAND_RIGHT;
	short off_hand = main_hand == VR_HAND_LEFT ? VR_HAND_RIGHT : VR_HAND_LEFT;
	boolean other_drawn = other || (graph &&
		first_person_weapon_get_animation_graph(render.local_player_index + FIRST_PERSON_WEAPON_OTHER_HAND) != NULL);

	/* (the hand that holds this one weapon its weapon's hand) */
	if (other)
	{
		short hand = main_hand;

		main_hand = off_hand;
		off_hand = hand;
	}
	if (graph && !vr_view.arms_free)
	{
		if (other_drawn)
			vr_arms_hide_other(matrices, count, graph, hands);
		return;
	}
	pose.head = vr_view.head_camera.position;
	pose.head_forward = vr_view.head_camera.forward;
	pose.head_up = vr_view.head_camera.up;
	pose.body_forward = vr_view.body_forward;
	pose.main_left = main_hand == VR_HAND_LEFT;
	vr_arms_hand_get(main_hand, &pose.main);
	vr_arms_hand_get(off_hand, &pose.off);
	/* (holding the weapon too, the other hand is where the game's own
	animations have it on that weapon; not with a weapon of its own, its arm
	then not drawn) */
	pose.off_hidden = other_drawn;
	pose.off_on_weapon = graph && !other_drawn && (vr_weapon_hands() || vr_view.fore ||
		(first_person_weapon_off_hand_busy(render.local_player_index) && !vr_magazine_by_hand()));
	pose.hold = graph && !other_drawn ? vr_magazine_hold() : NULL;
	pose.off_holds = vr_magazine_in_hand();
	/* (nor by the hand that let go of its handle, the other keeping it) */
	fit = graph ? vr_weapon_fit(other ? dual_wield_weapon(vr_view.unit_index) : vr_held_weapon()) : NULL;
	/* (nor one that its model holds in no hand: vr_weapon_places.c) */
	pose.main_bare = !graph || (!other && (vr_view.bare || vr_view.fore)) || (fit && !fit->held);
	pose.weapon_stays = graph && (other ? fit && !fit->held : !vr_view.bare);
	if (fit && !fit->held)
		pose.off_on_weapon = FALSE;
	pose.seated = vr_view.seat_hands;
	pose.seconds = frame->display_period;
	vr_arms_pose(matrices, count, graph, hands, &pose);
	if (graph && !other)
		vr_magazine_place(matrices, count);
	{
		real_matrix4x3 forearm;

		if (vr_arms_forearm(matrices, count, graph, hands, FALSE, &forearm))
		{
			vr_hook_draw_forearm(main_hand, &forearm);
			if (main_hand == VR_HAND_LEFT)
				vr_wrist_forearm(&forearm);
		}
		if (!other_drawn && vr_arms_forearm(matrices, count, graph, hands, TRUE, &forearm))
		{
			vr_hook_draw_forearm(off_hand, &forearm);
			if (off_hand == VR_HAND_LEFT)
				vr_wrist_forearm(&forearm);
		}
	}
	if (other_drawn)
		vr_arms_hide_other(matrices, count, graph, hands);
}

/* the weapon in hand is an energy sword, which has no first-person model: the
hands are their own model's (put away too) */
static boolean vr_hands_with_sword(
	void)
{
	long weapon_index = vr_held_weapon();

	return weapon_index != NONE && energy_sword_stays(weapon_index);
}

/* on foot with no weapon at all, or on the controls of a seat seen from it:
the hands alone, as their model has them, each at its controller; FALSE if
they are not to be */
static boolean vr_empty_hands_update(
	void)
{
	struct unit_datum *unit = unit_try_and_get(vr_view.unit_index);

	if (!unit || (!vr_view.seat_hands && (unit->object.parent_object_index != NONE ||
		(unit_get_weapon_count(vr_view.unit_index) != 0 && !vr_hands_with_sword()))))
	{
		return FALSE;
	}
	vr_view.empty_count = vr_arms_neutral(vr_view.empty_pose, vr_hands_model());
	if (vr_view.empty_count > 0)
		vr_arms_update(NULL, vr_view.empty_pose, vr_view.empty_count, FALSE);
	/* (the hand with a weapon of its own is that weapon's) */
	if (vr_view.empty_count > 0 && !vr_view.seat_hands &&
		first_person_weapon_get_animation_graph(render.local_player_index + FIRST_PERSON_WEAPON_OTHER_HAND))
	{
		vr_arms_hide_hand(vr_view.empty_pose, vr_view.empty_count, vr_hands_model(), vr_view.main_hand != VR_HAND_LEFT);
	}
	return vr_view.empty_count > 0;
}

/* how long a frame of a weapon's first-person animation is in the game: a
PAL map's animations have fewer, and the NTSC maps' times (pal_tags.c) */
static real vr_animation_frame_seconds(
	struct weapon_definition const *definition,
	struct animation_graph *graph,
	struct animation const *animation)
{
	extern short pal_tags_first_person_frames(long graph_index, short animation_index, short frames);

	if (!animation || animation->frame_count <= 0 || graph->animations.count <= 0)
		return 1.0f / TICKS_PER_SECOND;
	return (real)pal_tags_first_person_frames(definition->weapon.interface_definition.first_person_animations.index,
		(short)(animation - TAG_BLOCK_GET_ELEMENT(&graph->animations, 0, struct animation)), animation->frame_count) /
		(real)animation->frame_count / TICKS_PER_SECOND;
}

/* a hand's weapon turned in it after a blow, if it twirls (vr_twirl.c), till
that hand fires, reloads, or the other takes the weapon too */
static void vr_weapon_twirl(
	short other,
	struct animation_graph *graph,
	real_matrix4x3 *matrices,
	short count)
{
	short weapon = (short)(render.local_player_index + (other ? FIRST_PERSON_WEAPON_OTHER_HAND : 0));
	struct vr_frame const *frame = vr_frame_get();
	int hand = other ? !vr_view.main_hand : vr_view.main_hand;
	struct animation *melee = first_person_weapon_get_melee_animation(weapon);
	struct weapon_datum *held = weapon_try_and_get(other ? dual_wield_weapon(vr_view.unit_index) : vr_held_weapon());
	real seconds = frame->display_period;

	/* (its frames are ticks to vr_twirl.c) */
	if (held)
	{
		seconds /= vr_animation_frame_seconds(weapon_definition_get(held->definition_index), graph, melee) *
			(real)TICKS_PER_SECOND;
	}
	vr_twirl(other, graph, vr_hands_model(), melee,
		(frame->hand[hand].buttons & VR_BUTTON_TRIGGER) || first_person_weapon_off_hand_busy(weapon) ||
		(!other && (vr_weapon_hands() || vr_view.fore)), seconds, matrices, count);
}

/* the weapon the other hand holds (dual_wield.c), posed from behind that
hand (first_person_weapon_other_hand_render_update): where its model's
barrel is; in the left hand its arms mirrored (the weapon never is); its
weapon's arm from that hand's shoulder, its other arm not drawn */
/* a weapon with another in the other hand: a whip flings its magazine out of
it, and its reload's animation puts the next one in */
static void vr_magazine_whipped(
	short whose,
	int hand,
	short weapon,
	long weapon_index,
	struct animation_graph *graph,
	real_matrix4x3 *matrices,
	short count)
{
	real seconds = vr_frame_get()->display_period;
	unsigned long whips = vr_input_whipped(hand);

	vr_dropped_moves(whose, graph, matrices, count, seconds);
	if (whips != vr_view.whips[hand])
		vr_dropped_fling(whose, weapon_index, graph, matrices, count);
	vr_view.whips[hand] = whips;
	vr_dropped_hide(whose, weapon_index, graph, matrices, count, first_person_weapon_idle(weapon), seconds);
}

static void vr_other_hand_posed(
	void)
{
	short weapon = (short)(render.local_player_index + FIRST_PERSON_WEAPON_OTHER_HAND);
	struct animation_graph *graph = first_person_weapon_get_animation_graph(weapon);
	long weapon_index = dual_wield_weapon(vr_view.unit_index);
	real_matrix4x3 *matrices;
	short count;

	vr_view.other_arms_mirrored = FALSE;
	matrices = first_person_weapon_get_node_matrices(weapon, &count);
	if (!vr_view.other_valid || !graph || count <= 0 || count > MAXIMUM_NODES_PER_ANIMATION)
		return;
	vr_weapon_learn(weapon, &vr_view.other_camera, weapon_index);
	vr_weapon_twirl(1, graph, matrices, count);
	vr_magazine_whipped(_vr_dropped_other, !vr_view.main_hand, weapon, weapon_index, graph, matrices, count);
	if (vr_view.main_hand == VR_HAND_RIGHT)
	{
		vr_view.other_arms_mirrored = vr_arms_mirror(matrices, count, weapon, &vr_view.other_camera,
			weapon_index);
	}
	vr_arms_update(graph, matrices, count, TRUE);
}

static struct weapon_magazine const *vr_weapon_magazine(long weapon_index, short *most);
static boolean vr_weapon_low(int role);

/* the free hand's palm for the reload's steps, as the game's arms are: in the
left hand's weapon they are mirrored (vr_arms_mirror) */
static void vr_reload_palm(
	struct vr_magazine_frame *frame)
{
	struct vr_arms_hand hand;
	real_vector3d normal, offset;
	real_point3d middle;
	struct vr_weapon_fit const *fit = vr_weapon_fit(frame->weapon_index);

	vr_arms_hand_get(!vr_view.main_hand, &hand);
	/* (it reaches into the drawn weapon, whatever stops it as it is drawn) */
	if (vr_view.solid[!vr_view.main_hand].moved)
		hand.grip = vr_view.grips[!vr_view.main_hand].position;
	frame->palm = hand.grip;
	/* (nor is the leap to where a hand is seen again a blow) */
	frame->palm_valid = hand.valid && !vr_frame_get()->hand[VR_HAND_LEFT].kept && !vr_frame_get()->hand[VR_HAND_RIGHT].kept;
	if (vr_view.weapon_left)
	{
		cross_product3d(&vr_view.weapon_camera.up, &vr_view.weapon_camera.forward, &normal);
		point_from_line3d(&vr_view.weapon_camera.position, &normal,
			-(fit ? fit->muzzle[0] : vr_weapon_grip[0]) * VR_UNITS_PER_METRE, &middle);
		vector_from_points3d(&middle, &hand.grip, &offset);
		point_from_line3d(&hand.grip, &normal, -2.0f * dot_product3d(&offset, &normal), &frame->palm);
	}
}

/* (an animation graph's sound, as first_person_weapons.c has it) */
struct vr_reload_sound_reference
{
	struct tag_reference sound;
	long unused;
};

/* the step just done is heard: its piece of the animation's own sound */
static void vr_reload_heard(
	struct animation_graph *graph,
	long weapon_index)
{
	struct animation const *animation;
	struct vr_reload_script const *script;
	short step;

	script = vr_magazine_script(&animation, &step);
	if (script && step != NONE && VALID_INDEX(animation->sound_index, graph->sound_references.count))
	{
		vr_reload_sound_play(weapon_index, TAG_BLOCK_GET_ELEMENT(&graph->sound_references, animation->sound_index,
			struct vr_reload_sound_reference)->sound.index, script, step);
	}
}

/* what the hand did to the weapon's parts, felt in both hands and told */
static void vr_reload_felt(
	struct animation_graph *graph,
	long weapon_index,
	unsigned long bits)
{
	static struct
	{
		char const *what;
		float off, main, seconds;
	} const told[] =
	{
		{ "the game reloads", 0.0f, 0.0f, 0.0f },
		{ "a part taken", 0.2f, 0.0f, 0.02f },
		{ "a step done", 0.6f, 0.3f, 0.03f },
		{ "a part struck home", 1.0f, 0.8f, 0.07f },
		{ "the magazine let fall", 0.15f, 0.0f, 0.02f },
		{ "a new magazine", 0.3f, 0.0f, 0.03f },
		{ "the trigger pulled with no magazine", 0.0f, 0.3f, 0.02f },
		{ "whole", 0.0f, 0.0f, 0.0f },
	};
	struct vr_magazine_reload reload;
	short bit;

	if (!bits)
		return;
	vr_magazine_reload(&reload);
	for (bit = 0; bit < (short)(sizeof(told) / sizeof(told[0])); bit++)
	{
		if (!(bits & (1UL << bit)))
			continue;
		if (told[bit].off > 0.0f)
			vr_haptic(!vr_view.main_hand, told[bit].off, told[bit].seconds);
		if (told[bit].main > 0.0f)
			vr_haptic(vr_view.main_hand, told[bit].main, told[bit].seconds);
		platform_log("vr: the reload: %s (step %d)", told[bit].what, reload.step);
	}
	if (bits & (1UL << _vr_reload_press_bit))
		vr_view.reload_presses++;
	if (bits & (1UL << _vr_reload_done_bit | 1UL << _vr_reload_struck_bit))
		vr_reload_heard(graph, weapon_index);
}

/* ... to the shotgun's shells and its pump (vr_shells.c) */
static void vr_shells_felt(
	struct animation_graph *graph,
	long weapon_index,
	unsigned long bits)
{
	static struct
	{
		char const *what;
		float off, main, seconds;
	} const told[] =
	{
		{ "a shell in", 0.7f, 0.3f, 0.03f },
		{ "another shell in the fingers", 0.25f, 0.0f, 0.02f },
		{ "a shell let go", 0.15f, 0.0f, 0.02f },
		{ NULL, 0.15f, 0.0f, 0.02f },
		{ "the pump back", 0.6f, 0.4f, 0.03f },
		{ "the pump home", 0.6f, 0.4f, 0.03f },
		{ "... the first of a weapon that was empty", 1.0f, 0.8f, 0.07f },
	};
	struct weapon_magazine const *magazine;
	short bit, most;

	if (!bits)
		return;
	magazine = vr_weapon_magazine(weapon_index, &most);
	for (bit = 0; bit < (short)(sizeof(told) / sizeof(told[0])); bit++)
	{
		if (!(bits & (1UL << bit)))
			continue;
		vr_haptic(!vr_view.main_hand, told[bit].off, told[bit].seconds);
		if (told[bit].main > 0.0f)
			vr_haptic(vr_view.main_hand, told[bit].main, told[bit].seconds);
		if (told[bit].what)
		{
			platform_log("vr: the shotgun: %s (%d in it, %d to spare)", told[bit].what,
				magazine ? magazine->rounds_loaded : 0, magazine ? magazine->rounds_total : 0);
		}
	}
	vr_reload_heard(graph, weapon_index);
}

/* the weapon in hand, before its arms are posed: its magazine and the
reload by hand (vr_magazine.c); not with a weapon in the other hand too, nor
with the hands bare or the arms the game's */
static void vr_magazine_update(
	struct animation_graph *graph,
	real_matrix4x3 *matrices,
	short count)
{
	struct weapon_datum *weapon = weapon_try_and_get(vr_held_weapon());
	struct weapon_definition *definition = weapon ? weapon_definition_get(weapon->definition_index) : NULL;
	struct vr_magazine_frame frame;
	struct vr_magazine_reload reload;
	struct weapon_magazine const *magazine;
	struct vr_hand const *off;
	unsigned long bits;
	float place[3];
	boolean trigger;
	short most;

	if (!definition || definition->weapon.magazines.count <= 0 || vr_view.bare || !vr_view.arms_free ||
		first_person_weapon_get_animation_graph(render.local_player_index + FIRST_PERSON_WEAPON_OTHER_HAND))
	{
		vr_magazine_none();
		return;
	}
	frame.weapon_index = vr_held_weapon();
	frame.graph = graph;
	frame.hands = vr_hands_model();
	frame.animations[0] = first_person_weapon_get_reload_animation(render.local_player_index, FALSE);
	frame.animations[1] = first_person_weapon_get_reload_animation(render.local_player_index, TRUE);
	frame.frame_seconds[0] = vr_animation_frame_seconds(definition, graph, frame.animations[0]);
	frame.frame_seconds[1] = vr_animation_frame_seconds(definition, graph, frame.animations[1]);
	matrix4x3_from_point_and_vectors(&frame.camera, &vr_view.weapon_camera.position, &vr_view.weapon_camera.forward,
		&vr_view.weapon_camera.up);
	frame.one_round = TAG_BLOCK_GET_ELEMENT(&definition->weapon.magazines, 0,
		struct weapon_magazine_definition)->rounds_reloaded == 1;
	/* (each by hand where this machine counts them: a server loads all, once
	begun) */
	frame.shells = frame.one_round && game_connection() != _game_connection_network_client;
	frame.pump = first_person_weapon_get_pump_animation(render.local_player_index);
	frame.pump_seconds = vr_animation_frame_seconds(definition, graph, frame.pump);
	frame.fire = first_person_weapon_get_fire_animation(render.local_player_index, &frame.fire_frame);
	frame.pump_by_hand = vr_view.pump_by_hand;
	frame.pump_worked = vr_input_action_presses() != vr_view.pump_presses;
	vr_view.pump_presses = vr_input_action_presses();
	vr_view.pump_seconds = frame.fire_frame != NONE && (vr_view.pump_frame == NONE || frame.fire_frame < vr_view.pump_frame) ?
		0.0f : vr_view.pump_seconds + vr_frame_get()->display_period;
	vr_view.pump_frame = frame.fire_frame;
	frame.idle = first_person_weapon_idle(render.local_player_index);
	frame.reloading = first_person_weapon_off_hand_busy(render.local_player_index);
	frame.held = vr_input_magazine_held(&frame.reloads);
	frame.whipped = vr_input_whipped(vr_view.main_hand) != vr_view.whips[vr_view.main_hand];
	vr_view.whips[vr_view.main_hand] = vr_input_whipped(vr_view.main_hand);
	frame.seconds = vr_frame_get()->display_period;
	frame.steps = vr_view.reload_steps && vr_view.reload_by_hand && vr_view.hands_physical;
	magazine = vr_weapon_magazine(frame.weapon_index, &most);
	frame.wanted = vr_render_can_reload(VR_ROLE_MAIN);
	frame.empty = magazine && magazine->rounds_loaded == 0;
	frame.room = magazine ? (short)MIN(most - magazine->rounds_loaded, magazine->rounds_total) : 0;
	frame.game_reloads = magazine && magazine->state == _magazine_reloading;
	off = &vr_frame_get()->hand[!vr_view.main_hand];
	frame.hand_closed = (off->buttons & VR_BUTTON_GRIP) != 0;
	vr_magazine_reload(&reload);
	/* (the hand that supports a short weapon is by its magazine: that one is
	taken there when little is left in it) */
	frame.hand_free = !vr_weapon_hands() && !vr_input_grenade_held(!vr_view.main_hand) &&
		(reload.begun || frame.game_reloads || (vr_off_place(place) && place[2] < -VR_RELOAD_LONG) ||
			vr_weapon_low(VR_ROLE_MAIN));
	if (frame.shells)
		frame.hand_free = !vr_weapon_hands() && !vr_view.fore && !vr_input_grenade_held(!vr_view.main_hand);
	frame.on_pump = vr_weapon_hands() == VR_HELD_BOTH && off->tracked && !off->kept &&
		vr_frame_get()->hand[vr_view.main_hand].tracked && !vr_frame_get()->hand[vr_view.main_hand].kept;
	frame.squeeze = off->squeeze;
	memcpy(frame.places[0].n, vr_frame_get()->hand[vr_view.main_hand].grip.position, sizeof(frame.places[0].n));
	memcpy(frame.places[1].n, off->grip.position, sizeof(frame.places[1].n));
	trigger = (vr_frame_get()->hand[vr_view.main_hand].buttons & VR_BUTTON_TRIGGER) != 0;
	frame.trigger_held = trigger;
	frame.trigger = trigger && !vr_view.reload_trigger;
	vr_view.reload_trigger = trigger;
	vr_reload_palm(&frame);
	bits = vr_magazine_weapon(matrices, count, &frame);
	if (bits & (1UL << _vr_reload_dropped_bit))
	{
		boolean from_hand;
		real_matrix4x3 const *fallen = vr_magazine_fallen(&from_hand);

		vr_dropped_fall(from_hand ? _vr_dropped_hand : _vr_dropped_main, frame.weapon_index, graph, fallen, count);
	}
	vr_dropped_moves(_vr_dropped_main, graph, matrices, count, frame.seconds);
	vr_reload_felt(graph, frame.weapon_index, bits & ((1UL << VR_MAGAZINE_SHELLS) - 1));
	vr_shells_felt(graph, frame.weapon_index, bits >> VR_MAGAZINE_SHELLS);
	/* (a whip that works the pump was heard with it) */
	if (frame.whipped && !(bits >> VR_MAGAZINE_SHELLS))
		vr_reload_heard(graph, frame.weapon_index);
}

real_matrix4x3 const *vr_render_magazine(
	void)
{
	return vr_view.stereo && vr_view.weapon_in_hand ? vr_magazine_drawn() : NULL;
}

/* the node a graph's weapon is on, its scope with it; `count` with none */
static short vr_graph_gun(
	struct animation_graph *graph,
	short count)
{
	short node;

	for (node = 0; node < count && strcmp(vr_arms_graph_node_name(graph, node), "frame gun"); node++)
	{
	}
	return node;
}

void vr_render_weapon_posed(
	void)
{
	struct animation_graph *graph;
	real_matrix4x3 *matrices;
	short count;

	vr_view.empty_count = 0;
	vr_view.arms_mirrored = FALSE;
	vr_view.scope_node_valid = FALSE;
	if (vr_view.stereo && !game_time_get_paused())
	{
		vr_dropped_update(vr_frame_get()->display_period, &vr_view.head_camera.position,
			&vr_view.head_camera.forward);
	}
	if (!vr_view.stereo || (!vr_view.weapon_in_hand && !vr_view.seat_hands) || render.local_player_index == NONE)
		return;
	if (vr_view.seat_hands)
	{
		vr_magazine_none();
		vr_empty_hands_update();
		return;
	}
	graph = first_person_weapon_get_animation_graph(render.local_player_index);
	matrices = first_person_weapon_get_node_matrices(render.local_player_index, &count);
	if (!graph || count <= 0 || count > MAXIMUM_NODES_PER_ANIMATION)
	{
		vr_magazine_none();
		if (vr_empty_hands_update() && vr_hands_with_sword())
			vr_other_hand_posed();
		return;
	}
	vr_magazine_update(graph, matrices, count);
	vr_weapon_learn(render.local_player_index, &vr_view.weapon_camera, vr_held_weapon());
	vr_weapon_twirl(0, graph, matrices, count);
	/* (the eye at its scope: a shot kicks it and leaves it there) */
	if (vr_scope_screen_of(vr_held_weapon()))
	{
		real_matrix4x3 camera;

		matrix4x3_from_point_and_vectors(&camera, &vr_view.weapon_camera.position, &vr_view.weapon_camera.forward,
			&vr_view.weapon_camera.up);
		vr_scope_kick(vr_held_weapon(), first_person_weapon_idle(render.local_player_index), &camera, vr_scope_screen,
			vr_graph_gun(graph, count), vr_view.scope_open, matrices, count);
	}
	if (first_person_weapon_get_animation_graph(render.local_player_index + FIRST_PERSON_WEAPON_OTHER_HAND))
	{
		vr_magazine_whipped(_vr_dropped_main, vr_view.main_hand, render.local_player_index, vr_held_weapon(), graph,
			matrices, count);
	}
	if (vr_view.weapon_left)
	{
		vr_view.arms_mirrored = vr_arms_mirror(matrices, count, render.local_player_index,
			&vr_view.weapon_camera, vr_held_weapon());
	}
	vr_arms_update(graph, matrices, count, FALSE);
	vr_dropped_moves(_vr_dropped_hand, graph, vr_magazine_drawn(), count, vr_frame_get()->display_period);
	if (vr_scope_screen_of(vr_held_weapon()))
	{
		short node = vr_graph_gun(graph, count);

		vr_view.scope_node_valid = node < count;
		if (vr_view.scope_node_valid)
			vr_view.scope_node = matrices[node];
	}
	vr_other_hand_posed();
}

int vr_render_empty_hands(
	real_matrix4x3 *matrices)
{
	if (!vr_view.stereo || vr_view.empty_count <= 0)
		return FALSE;
	csmemcpy(matrices, vr_view.empty_pose, sizeof(*matrices) * vr_view.empty_count);
	return TRUE;
}

void vr_render_weapon_drawing(
	int drawing)
{
	static boolean both_faces;
	/* (the arms posed from the player's shoulders show sides of them the
	stock view never shows, which the model has no faces for: their backs
	are drawn too) */
	boolean two_sided = drawing && VR_RENDER_WORLD() && vr_view.stereo &&
		(vr_view.weapon_in_hand || vr_view.seat_hands) && vr_view.arms_free;

	if (two_sided != both_faces)
	{
		both_faces = two_sided;
		halo_vr_two_sided(two_sided);
	}
}

void vr_render_hands_drawing(
	int drawing,
	short weapon)
{
	boolean mirrored = weapon >= FIRST_PERSON_WEAPON_OTHER_HAND ? vr_view.other_arms_mirrored : vr_view.arms_mirrored;

	halo_vr_mirror_winding(drawing && VR_RENDER_WORLD() && vr_view.stereo && mirrored);
}

int vr_render_other_hand_camera(
	long unit_index,
	struct render_camera *camera)
{
	if (!vr_view.stereo || !vr_view.other_valid || unit_index == NONE || unit_index != vr_view.unit_index)
		return FALSE;
	camera->position = vr_view.other_camera.position;
	camera->forward = vr_view.other_camera.forward;
	camera->up = vr_view.other_camera.up;
	return TRUE;
}

/* (vr_survey.c: what a hand's weapon is taken for) */
boolean vr_view_survey_hand(
	boolean other,
	struct vr_survey_hand *hand)
{
	long weapon_index = other ? dual_wield_weapon(vr_view.unit_index) : vr_held_weapon();
	struct render_camera const *camera = other ? &vr_view.other_camera : &vr_view.weapon_camera;
	struct vr_weapon_fit const *fit = vr_weapon_fit(weapon_index);

	memset(hand, 0, sizeof(*hand));
	if (weapon_index == NONE || !(other ? vr_view.other_valid : vr_view.weapon_in_hand && !vr_view.bare))
		return FALSE;
	if (fit)
	{
		hand->by = fit->by;
		hand->off_learnt = fit->off_valid;
		memcpy(hand->muzzle, fit->muzzle, sizeof(hand->muzzle));
		memcpy(hand->forward, fit->forward, sizeof(hand->forward));
		memcpy(hand->grip, fit->grip, sizeof(hand->grip));
		memcpy(hand->off, fit->off, sizeof(hand->off));
	}
	hand->camera = camera->position;
	hand->camera_forward = camera->forward;
	hand->camera_up = camera->up;
	hand->barrel = other ? vr_view.other_barrel : vr_view.barrel;
	hand->shot = other ? vr_view.other_shot_origin : vr_view.shot_origin;
	return TRUE;
}

/* (vr_survey.c: what a seat is taken for) */
boolean vr_view_survey_seat(
	struct vr_survey_seat *seat)
{
	long vehicle_index;
	struct unit_seat const *of;

	memset(seat, 0, sizeof(*seat));
	if (!vr_seat_of(vr_view.unit_index, &vehicle_index, &of))
		return FALSE;
	seat->seen = vr_view.seat_view && vr_view.seat_vehicle_index == vehicle_index;
	seat->eye_known = vr_view.seat_eye_valid;
	seat->wheel = vr_view.wheel_valid && !vr_view.wheel_sticks;
	seat->sticks = vr_view.wheel_valid && vr_view.wheel_sticks;
	seat->turret = vr_gunner_seat(vr_view.unit_index) && vr_view.turret_found;
	seat->faced = vr_view.seat_aiming;
	seat->held = seat->turret ? vr_view.turret_held : vr_view.wheel_valid ? vr_view.wheel_result.held : 0;
	seat->type = ((struct vr_vehicle_definition const *)tag_get(VEHICLE_DEFINITION_TAG,
		vehicle_datum_get(vehicle_index)->definition_index))->type;
	seat->eye = vr_view.frame_anchor;
	seat->hand = vr_view.pointings[vr_view.main_hand].forward;
	return TRUE;
}

int vr_render_other_hand_muzzle(
	long unit_index,
	real_point3d *origin,
	real_vector3d *forward)
{
	long weapon_index = unit_index == NONE ? NONE : dual_wield_weapon(unit_index);

	/* (the weapon drawn in first person, in the other hand) */
	if (!vr_view.stereo || !vr_view.other_valid || unit_index == NONE || unit_index != vr_view.unit_index ||
		weapon_index == NONE || first_person_weapon_get_local_index(weapon_index) < FIRST_PERSON_WEAPON_OTHER_HAND)
	{
		return FALSE;
	}
	*origin = vr_view.other_shot_origin;
	*forward = vr_view.other_barrel;
	return TRUE;
}

/* the HUD's ground: nothing, so that the panel shows only the HUD. Before
it, where a reticle is placed, the game's crosshair is drawn alone at the
HUD's middle (hud_weapon_port_draw_crosshairs: the weapon's own, red over a
target, as the game draws it), its square taken for the reticle's picture
(vr_openxr.c), and cleared again; the HUD then draws none (passenger_camera.c) */
void vr_render_hud_begin(
	void)
{
	long player_index = render.local_player_index == NONE ? NONE :
		local_player_get_player_index(render.local_player_index);
	int reticle;

	vr_view.visor_drawn = FALSE;
	halo_vr_clear_transparent();
	/* (off with the helmet, once its power is gone: vr_openxr.c shuts it) */
	if (player_index == NONE || player_get(player_index)->unit_index == NONE || !hud_scripted_globals->show_hud ||
		vr_input_hud_power() <= 0.0f)
	{
		return;
	}
	if (vr_wants_visor())
	{
		vr_view.drawing_visor = TRUE;
		vr_view.visor_drawn = hud_port_draw_fixed() && halo_vr_resolve_visor();
		vr_view.drawing_visor = FALSE;
		halo_vr_clear_transparent();
	}
	for (reticle = 0; reticle < VR_RETICLE_COUNT; reticle++)
	{
		/* (the pull's: the ring) */
		if (!vr_view.reticle_placed[reticle] || reticle == VR_RETICLE_PULL)
			continue;
		vr_view.drawing_reticle = TRUE;
		rasterizer_hud_begin();
		if (reticle)
		{
			hud_weapon_port_draw_crosshairs(player_get(player_index), dual_wield_weapon(vr_view.unit_index),
				(short)vr_view.other_reticle_aimed);
		}
		else
		{
			hud_weapon_port_draw_crosshairs(player_get(player_index), NONE, NONE);
		}
		rasterizer_hud_end();
		vr_view.drawing_reticle = FALSE;
		halo_vr_resolve_reticle((short)reticle, 320 - VR_CROSSHAIR_HALF, 240 - VR_CROSSHAIR_HALF,
			320 + VR_CROSSHAIR_HALF, 240 + VR_CROSSHAIR_HALF);
		halo_vr_clear_transparent();
	}
	/* (the game's zoomed crosshair over the scope's picture, as the game draws
	it: the square of VR_ZOOMED_MARKS at the HUD's middle becomes the lens, for
	the lens is small, and the whole height in it left the pistol's ring a
	quarter of a degree wide; a weapon's own screen has its marks,
	vr_scope_gl.c) */
	if (vr_view.scope && !vr_view.scope_on_screen)
	{
		vr_view.drawing_reticle = TRUE;
		vr_view.drawing_scope = TRUE;
		rasterizer_hud_begin();
		hud_weapon_port_draw_zoomed(player_get(player_index));
		rasterizer_hud_end();
		vr_view.drawing_scope = FALSE;
		vr_view.drawing_reticle = FALSE;
		halo_vr_resolve_scope_view(320 - VR_ZOOMED_MARKS, 240 - VR_ZOOMED_MARKS, 320 + VR_ZOOMED_MARKS,
			240 + VR_ZOOMED_MARKS);
		halo_vr_clear_transparent();
	}
}

int vr_render_hud_fixed(
	void)
{
	return !VR_RENDER_HUD() || !vr_view.visor_drawn;
}

long vr_render_hud_other_weapon(
	long unit_index,
	unsigned char *left)
{
	*left = vr_view.main_hand == VR_HAND_RIGHT;
	return vr_view.stereo && unit_index == vr_view.unit_index ? dual_wield_weapon(unit_index) : NONE;
}

int vr_render_hud_marks(
	void)
{
	return !VR_RENDER_HUD() || !vr_view.drawing_visor;
}

/* ---------- aiming */

/* a weapon's magazine, and the most it holds (NULL: it has none) */
static struct weapon_magazine const *vr_weapon_magazine(
	long weapon_index,
	short *most)
{
	struct weapon_datum *weapon = weapon_try_and_get(weapon_index);
	struct weapon_definition *definition = weapon ? weapon_definition_get(weapon->definition_index) : NULL;

	if (!definition || definition->weapon.magazines.count <= 0)
		return NULL;
	*most = TAG_BLOCK_GET_ELEMENT(&definition->weapon.magazines, 0, struct weapon_magazine_definition)->rounds_loaded_maximum;
	return &weapon->weapon.magazines[0];
}

/* the weapon of a hand (VR_ROLE_) has a quarter of its magazine left or
less, and more to load */
static boolean vr_weapon_low(
	int role)
{
	short most;
	struct weapon_magazine const *magazine = vr_render_can_reload(role) ?
		vr_weapon_magazine(role == VR_ROLE_MAIN ? vr_held_weapon() : dual_wield_weapon(vr_view.unit_index), &most) : NULL;

	return magazine && magazine->rounds_loaded * 4 <= most;
}

/* the click of a trigger that the game is not told of (a shotgun's own) */
#define VR_DRY_SOUND "sound\\sfx\\weapons\\pistol\\dryfire"

/* the weapon in hand waits for its pump, and its trigger was pulled: it
clicks, and the hand feels it */
static boolean vr_trigger_unpumped(
	int hand)
{
	struct vr_magazine_reload reload;
	long sound;

	vr_magazine_reload(&reload);
	if (hand != vr_view.main_hand || !reload.unpumped || !vr_render_pump_by_hand(vr_held_weapon()))
		return FALSE;
	sound = tag_loaded('snd!', VR_DRY_SOUND);
	if (sound != NONE)
		vr_sound_unplaced(vr_held_weapon(), sound, 1.0f);
	vr_haptic(hand, 0.5f, 0.03f);
	platform_log("vr: the trigger pulled on a weapon not pumped");
	return TRUE;
}

/* the trigger of an empty weapon that waits for its magazine was pulled: the
hand feels it click */
static boolean vr_trigger_dry(
	void)
{
	struct vr_frame const *frame = vr_frame_get();
	boolean dry = FALSE;
	short most;
	int hand;

	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		int role = hand == vr_view.main_hand ? VR_ROLE_MAIN : VR_ROLE_OFF;
		boolean held = frame->hand[hand].tracked && (frame->hand[hand].buttons & VR_BUTTON_TRIGGER) != 0;
		boolean pulled = held && !vr_view.trigger_held[hand], unpumped;
		struct weapon_magazine const *magazine;

		vr_view.trigger_held[hand] = held;
		unpumped = pulled && vr_trigger_unpumped(hand);
		magazine = pulled ? vr_weapon_magazine(role == VR_ROLE_MAIN ? vr_held_weapon() :
			dual_wield_weapon(vr_view.unit_index), &most) : NULL;
		/* (with nothing in it, shells come first) */
		if (unpumped && magazine && magazine->rounds_loaded > 0)
			vr_hints_remind(&vr_view.hints, VR_HINT_PUMP);
		if (!pulled || !vr_render_reload_waits(vr_view.unit_index) || !vr_render_can_reload(role))
			continue;
		if (magazine && magazine->rounds_loaded == 0)
		{
			if (!unpumped)
				vr_haptic(hand, 0.3f, 0.02f);
			platform_log("vr: the %s hand's trigger pulled on an empty weapon", hand == VR_HAND_LEFT ? "left" : "right");
			dry = TRUE;
		}
	}
	return dry;
}

/* the gestures that the moment asks for and the player does not make
(vr_hints.c), told as the game's own messages are */
static void vr_hints_tell(
	short local_player_index,
	float seconds)
{
	/* (a message holds 62 letters) */
	static wchar_t const *const texts[VR_HINT_COUNT] =
	{
		L"Take a weapon: grip over your shoulder",
		L"Reload: grip at your hip, then bring it to the weapon",
		L"Reload: the upper button, or whip the weapon sharply down",
		L"Steer by hand: hold the wheel with your grips",
		L"Drive by hand: hold the two sticks with your grips",
		L"Aim by hand: hold the gun's two handles with your grips",
		L"Pump it: pull the fore-end back, then push it home",
	};
	long unit_index = player_control_get_unit_index(local_player_index);
	struct unit_datum *unit = unit_try_and_get(unit_index);
	struct vr_magazine_reload reload;
	unsigned int wanted = 0;
	unsigned long transfers;
	float trigger;
	int side, hint;
	short most;
	struct weapon_magazine const *magazine;
	boolean two, dry = vr_trigger_dry();

	if (!vr_view.hints_on || !unit)
		return;
	if (unit->object.parent_object_index != NONE)
	{
		if (vr_view.wheel_valid && vr_view.steer_by_hands && !vr_view.wheel_result.held)
			wanted |= 1u << (vr_view.wheel_sticks ? VR_HINT_STICKS : VR_HINT_WHEEL);
		if (vr_gunner_seat(unit_index) && vr_view.turret_found && !vr_view.turret_held)
			wanted |= 1u << VR_HINT_GUN;
	}
	else if (vr_view.hands_physical)
	{
		two = (boolean)vr_input_off_holding(&side, &trigger, &transfers);
		if (!vr_input_holding() && !two &&
			(vr_render_shoulder_full(VR_HAND_LEFT) || vr_render_shoulder_full(VR_HAND_RIGHT)))
		{
			wanted |= 1u << VR_HINT_DRAW;
		}
		/* (a quarter of the magazine left; and an empty weapon that waits,
		its trigger pulled: told now, and again) */
		if (vr_view.reload_by_hand && (vr_weapon_low(VR_ROLE_MAIN) || (two && vr_weapon_low(VR_ROLE_OFF))))
		{
			/* (one weapon that has no magazine to bring: whipped too) */
			vr_magazine_reload(&reload);
			hint = two || reload.unheld ? VR_HINT_RELOAD_TWO : VR_HINT_RELOAD;
			wanted |= 1u << hint;
			if (dry)
				vr_hints_remind(&vr_view.hints, hint);
		}
		vr_magazine_reload(&reload);
		magazine = reload.unpumped && !two ? vr_weapon_magazine(vr_held_weapon(), &most) : NULL;
		if (magazine && magazine->rounds_loaded > 0)
			wanted |= 1u << VR_HINT_PUMP;
	}
	hint = vr_hints_update(&vr_view.hints, wanted, seconds);
	if (hint != VR_HINT_NONE)
	{
		platform_log("vr: the player is told a gesture (%d)", hint);
		hud_print_message(local_player_index, !vr_view.hip_holsters ? texts[hint] :
			hint == VR_HINT_DRAW ? L"Take a weapon: grip at your hip" :
			hint == VR_HINT_RELOAD ? L"Reload: grip over your shoulder, then bring it to the weapon" : texts[hint]);
	}
}

/* the player the headset is: the first local player alone (in a cinematic
the scripts' facing is kept, and turns the heading after it) */
static boolean vr_faces_player(
	short local_player_index)
{
	return vr_frame_get()->stereo && local_player_index == local_player_get_next(NONE) &&
		local_player_get_player_index(local_player_index) != NONE && !cinematic_in_progress();
}

/* a way in the hull's frame, as a yaw and a pitch */
static void vr_tank_angles(
	real_vector3d const *way,
	float angles[2])
{
	angles[0] = (real)atan2(way->j, way->i);
	angles[1] = (real)atan2(way->k, sqrt(way->i * way->i + way->j * way->j));
}

/* where the tank's gun points when the game aims it there: its aiming
animation, as unit_get_node_orientations lays it over the hull's (yaw and
pitch in the hull's frame); 0 for a tank that has none */
static int vr_tank_gun_points(
	void const *tank,
	float const asked[2],
	float points[2])
{
	struct unit_datum const *unit = (struct unit_datum const *)tank;
	struct object_definition const *definition = object_definition_get(unit->definition_index);
	struct model *model = model_definition_get(definition->object.model.index);
	struct animation_graph *graph = animation_graph_definition_get(definition->object.animation_graph.index);
	struct animation_graph_unit_seat *seat;
	struct animation *animation;
	struct real_orientation turned[VR_TANK_NODES];
	real_vector3d way = { 1.0f, 0.0f, 0.0f };
	real_matrix4x3 turn;
	short index, gun = NONE, deepest = 0;

	if (!unit->unit.animation.aiming_with_euler_screen || unit->unit.animation.aiming_screen_index == NONE ||
		model->nodes.count > VR_TANK_NODES || !VALID_INDEX(unit->unit.animation.seat_index, graph->unit_seats.count))
	{
		return 0;
	}
	seat = TAG_BLOCK_GET_ELEMENT(&graph->unit_seats, unit->unit.animation.seat_index, struct animation_graph_unit_seat);
	animation = unit_animation_get_fitting(graph, unit->unit.animation.aiming_screen_index, (short)model->nodes.count);
	if (!animation || !VALID_INDEX(unit->unit.animation.weapon_index, seat->weapon_classes.count))
		return 0;
	memset(turned, 0, sizeof(turned));
	for (index = 0; index < model->nodes.count; index++)
	{
		turned[index].rotation.w = 1.0f;
		turned[index].scale = 1.0f;
	}
	aiming_screen_apply(animation, &TAG_BLOCK_GET_ELEMENT(&seat->weapon_classes, unit->unit.animation.weapon_index,
		struct animation_graph_weapon_class)->aiming_screen_bounds, asked[0], asked[1], turned);
	/* (the gun: the last node the aim turns, of those it turns in turn) */
	for (index = 0; index < animation->node_count; index++)
	{
		short node = index, depth = 0;

		if (!TEST_FLAG(animation->nodes_with_rotation_flags[index >> LONG_BITS_BITS], index & (LONG_BITS - 1)))
			continue;
		while (node > 0 && depth < VR_TANK_NODES)
		{
			node = TAG_BLOCK_GET_ELEMENT(&model->nodes, node, struct model_node)->parent_node_index;
			depth++;
		}
		if (depth > deepest)
		{
			deepest = depth;
			gun = index;
		}
	}
	for (index = gun; index > 0 && deepest > 0; deepest--)
	{
		real_vector3d inner = way;

		matrix4x3_from_orientation(&turn, &turned[index]);
		matrix4x3_transform_normal(&turn, &inner, &way);
		index = TAG_BLOCK_GET_ELEMENT(&model->nodes, index, struct model_node)->parent_node_index;
	}
	vr_tank_angles(&way, points);
	vr_view.tank_gun = gun;
	return gun != NONE;
}

/* the axes of the tank the player drives */
static void vr_tank_hull(
	real_matrix4x3 *hull)
{
	hull->scale = 1.0f;
	hull->position = *global_origin3d;
	object_get_orientation(vr_view.seat_vehicle_index, &hull->forward, &hull->up);
	cross_product3d(&hull->up, &hull->forward, &hull->left);
}

/* how much of its next shell the tank's gun has, and the seconds a shell
takes; less than 0 for a gun that does not load shell by shell */
static float vr_tank_loaded(
	long weapon_index,
	float *loading)
{
	struct weapon_definition const *definition = weapon_definition_get(object_get(weapon_index)->definition_index);
	struct weapon_magazine const *magazine = &weapon_get(weapon_index)->weapon.magazines[0];
	struct weapon_magazine_definition const *kind;

	*loading = 0.0f;
	if (!definition->weapon.magazines.count)
		return -1.0f;
	kind = TAG_BLOCK_GET_ELEMENT(&definition->weapon.magazines, 0, struct weapon_magazine_definition);
	if (!(kind->chamber_time > 0.0f))
		return -1.0f;
	*loading = kind->chamber_time;
	return magazine->state == _magazine_idle ? 1.0f : magazine->state != _magazine_chambering ? 0.0f :
		1.0f - PIN((float)magazine->state_timer / (kind->chamber_time * TICKS_PER_SECOND), 0.0f, 1.0f);
}

/* the tank's second gun fires, or did within these ticks (its shots are two
apart, and the vibration of one lasts three) */
#define VR_TANK_BURST 5

static boolean vr_tank_coaxial(
	long weapon_index)
{
	return weapon_definition_get(object_get(weapon_index)->definition_index)->weapon.triggers.count > 1 &&
		weapon_get(weapon_index)->weapon.triggers[1].idle_ticks < VR_TANK_BURST;
}

/* once a frame: what the driver of a tank sees and feels of its gun
(vr_tank.c, vr_tank_gl.c) */
static void vr_tank_gun_update(
	short local_player_index)
{
	struct unit_datum *tank = unit_try_and_get(vr_view.seat_vehicle_index);
	long weapon_index = vr_aimed_weapon();
	struct vr_tank_touch touches[VR_TANK_TOUCHES];
	struct vr_tank_now now;
	struct vr_tank_mark *mark;
	real_matrix4x3 hull;
	real_vector3d forward, way, velocity;
	real_point3d origin, target, place;
	struct object_marker muzzle;
	int count, index;

	vr_view.tank_marks_shown = FALSE;
	if (!vr_view.seat_view || !vr_view.seat_world || !vr_view.seat_aiming || vr_view.cinematic || !tank ||
		vr_view.tank_index != vr_view.seat_vehicle_index || weapon_index == NONE || vr_view.tank_gun == NONE ||
		!vr_seat_eye(&vr_view.tank_eye) ||
		!weapon_get_projectile_ray(weapon_index, 0, &origin, &forward))
	{
		vr_view.tank_cannon.known = FALSE;
		return;
	}
	vr_tank_hull(&hull);
	/* (the barrel's, which an aim assist does not turn) */
	object_get_marker_by_name(TEST_FLAG(object_get(weapon_index)->object.flags, _object_invisible_bit) ?
		vr_view.seat_vehicle_index : weapon_index, "primary trigger", &muzzle, 1);
	matrix4x3_inverse_transform_normal(&hull, &muzzle.matrix.forward, &way);
	vr_tank_angles(&way, now.points);
	memcpy(now.going, vr_view.tank_going, sizeof(now.going));
	memcpy(now.wanted, vr_view.tank_wanted, sizeof(now.wanted));
	now.loaded = vr_tank_loaded(weapon_index, &now.loading);
	object_get_velocities(vr_view.seat_vehicle_index, &velocity, NULL);
	now.rolls = magnitude3d(&velocity) * (real)TICKS_PER_SECOND / VR_UNITS_PER_METRE;
	now.seconds = vr_frame_get()->display_period;
	count = vr_tank_cannon_update(&vr_view.tank_cannon, &now, touches);
	for (index = 0; index < count; index++)
	{
		int hand = touches[index].other ? !vr_view.main_hand : vr_view.main_hand;

		(touches[index].low ? vr_haptic_low : vr_haptic)(hand, touches[index].strength, touches[index].seconds);
	}
	vr_view.hatch_view.range = vr_tank_meets(weapon_index, 0, &origin, &forward, &target) ?
		distance3d(&origin, &target) / VR_UNITS_PER_METRE : -1.0f;
	vr_view.hatch_view.loaded = now.loaded < 0.0f ? 1.0f : now.loaded;
	vr_view.hatch_view.gun = vr_yaw_of(muzzle.matrix.forward.n, 0.0f) - global_scenario_get()->local_north;
	/* (the breech closing, at the turret, behind the driver) */
	if (vr_view.tank_cannon.closes)
	{
		long sound = tag_loaded('snd!', VR_TANK_BREECH_SOUND);

		if (sound != NONE)
		{
			object_impulse_sound_new(vr_view.seat_vehicle_index, sound, vr_view.tank_gun, global_origin3d,
				global_forward3d, 1.0f);
		}
	}
	if (!config_boolean("vr.crosshair"))
		return;
	/* (the shell's: at the reticle. The gun's to come: that place swung with
	the barrel) */
	vr_view.tank_marked[VR_TANK_MARK_SHELL] = target;
	hull.position = object_get_node_matrix(vr_view.seat_vehicle_index, vr_view.tank_gun)->position;
	matrix4x3_inverse_transform_point(&hull, &target, &place);
	vr_tank_swing(now.points, now.going, place.n);
	matrix4x3_transform_point(&hull, &place, &vr_view.tank_marked[VR_TANK_MARK_ARM]);
	/* (the coaxial gun's, as wide as its bullets stray, bright as it fires;
	none where they do not reach) */
	mark = &vr_view.tank_marks[VR_TANK_MARK_COAXIAL];
	mark->shown = 0.0f;
	mark->spread = 0.0f;
	if (weapon_get_projectile_ray(weapon_index, 1, &origin, &forward) &&
		vr_tank_meets(weapon_index, 1, &origin, &forward, &vr_view.tank_marked[VR_TANK_MARK_COAXIAL]))
	{
		struct weapon_definition const *definition = weapon_definition_get(object_get(weapon_index)->definition_index);
		struct weapon_trigger_definition const *trigger = TAG_BLOCK_GET_ELEMENT(&definition->weapon.triggers, 1,
			struct weapon_trigger_definition);
		real error = weapon_get(weapon_index)->weapon.triggers[1].error;

		mark->shown = vr_tank_coaxial(weapon_index) ? 1.0f : 0.65f;
		mark->spread = ((1.0f - error) * trigger->projectile_error_angle_lower_bound +
			error * trigger->projectile_error_angle_upper_bound) / 0.0174533f;
	}
	for (index = 0; index < NUMBER_OF_VR_TANK_MARKS; index++)
	{
		mark = &vr_view.tank_marks[index];
		mark->kind = index;
		if (index != VR_TANK_MARK_COAXIAL)
		{
			mark->shown = index == VR_TANK_MARK_ARM ? vr_view.tank_cannon.apart :
				now.loaded >= 0.0f && (now.loaded < 1.0f || vr_view.tank_cannon.ready > 0.0f) ? 1.0f : 0.0f;
		}
		mark->loaded = now.loaded;
		mark->ready = vr_view.tank_cannon.ready;
		mark->target = index == VR_TANK_MARK_SHELL && player_control_get_autoaim_level(local_player_index) >= 1.0f;
	}
	vr_view.tank_marks_shown = TRUE;
}

/* the arm's direction, made what the game is to be asked for so that the
tank's gun points there */
static void vr_tank_facing(
	real_vector3d *facing)
{
	struct unit_datum *tank = unit_try_and_get(vr_view.seat_vehicle_index);
	real_matrix4x3 hull;
	real_vector3d way;
	float wanted[2], asked[2], limits[2];

	if (!tank)
		return;
	vr_tank_hull(&hull);
	matrix4x3_inverse_transform_normal(&hull, facing, &way);
	vr_tank_angles(&way, wanted);
	limits[0] = tank->unit.animation.aiming_screen_bounds.y0;
	limits[1] = tank->unit.animation.aiming_screen_bounds.y1;
	if (!vr_tank_ask(vr_tank_gun_points, tank, wanted, limits, asked) ||
		!vr_tank_gun_points(tank, asked, vr_view.tank_going))
	{
		vr_view.tank_gun = NONE;
		return;
	}
	memcpy(vr_view.tank_wanted, wanted, sizeof(wanted));
	way.i = (real)(cos(asked[1]) * cos(asked[0]));
	way.j = (real)(cos(asked[1]) * sin(asked[0]));
	way.k = (real)sin(asked[1]);
	matrix4x3_transform_normal(&hull, &way, facing);
}

static void vr_face_player(
	short local_player_index)
{
	static float const local_forward[3] = { 0.0f, 0.0f, -1.0f };
	struct vr_frame const *frame = vr_frame_get();
	static real_vector2d const still = { 0.0f, 0.0f };
	real_euler_angles2d const *angles;
	real_euler_angles2d before, turn;
	real_vector3d facing;
	float head[3], forward[3], aim[3];
	/* (taken every frame, so that no turn waits for the next) */
	real stick_turn = vr_input_turn();
	struct vr_hand const *hand;

	vr_view.aiming = FALSE;
	vr_view.hand_aiming = FALSE;
	vr_view.seat_stick = FALSE;
	vr_view.seat_aiming = FALSE;
	vr_view.seat_switch = FALSE;
	if (!vr_faces_player(local_player_index))
		return;
	angles = player_control_get_facing_angles(local_player_index);
	before = *angles;
	vr_rotate(frame->head.orientation, local_forward, head);
	vr_local_to_world(head, 0.0f, forward);
	vr_view.driving = FALSE;
	vr_view.ghost_driven = FALSE;
	vr_seat_view_switch(local_player_index);
	if (vr_seat_view_update(local_player_index, forward, before.yaw, stick_turn))
	{
		/* in a seat seen from it the vehicle turns the heading, and the
		controller's stick turns the seat's view */
		vr_view.heading = vr_seat_heading(FALSE);
	}
	else
	{
		/* the game's turns since the head last aimed (the input's this frame,
		a respawn's, a script's) turn the heading, and the controller's stick
		turns it too */
		if (!vr_view.heading_valid)
		{
			vr_view.heading = vr_wrap_angle(before.yaw - vr_yaw_of(forward, 0.0f));
			vr_view.heading_valid = TRUE;
		}
		else
		{
			if (vr_view.looked_recentres != frame->recentres)
				vr_view.heading = vr_wrap_angle(vr_view.looked_yaw - vr_yaw_of(forward, 0.0f));
			vr_view.heading = vr_wrap_angle(vr_view.heading + vr_wrap_angle(before.yaw - vr_view.set_yaw));
		}
		vr_view.heading = vr_wrap_angle(vr_view.heading + stick_turn);
	}
	vr_view.looked_yaw = vr_wrap_angle(vr_view.heading + vr_yaw_of(forward, 0.0f));
	vr_view.looked_recentres = frame->recentres;
	hand = vr_aiming_hand(frame, local_player_index);
	if (hand)
	{
		float orientation[4];

		vr_hand_aim(frame, orientation);
		vr_rotate(orientation, local_forward, aim);
	}
	else if (vr_drive_facing(frame, forward, &before, &facing))
	{
		/* a driver steers with the off stick; the head looks around (seen
		from behind, the view turns with the facing, which the game's camera
		follows) */
		vr_facing_limit(facing.n);
		player_control_set_facing(local_player_index, &facing);
		vr_view.ghost_set = *player_control_get_facing_angles(local_player_index);
		vr_view.set_yaw = vr_view.seat_view ? player_control_get_facing_angles(local_player_index)->yaw : before.yaw;
		vr_view.driving = TRUE;
		/* (no aim assist turning the facing, and so the wheels) */
		vr_view.aiming = TRUE;
		vr_view.seat_aiming = TRUE;
		vr_input_aim_turn(0.0f);
		return;
	}
	else if (vr_seat_stick(frame, local_player_index))
	{
		/* in a seat the main stick turns the facing, as a pad's right stick
		does, and the head looks around: the view turns with the facing (or,
		seen from the seat, with the vehicle) */
		vr_view.set_yaw = before.yaw;
		vr_view.seat_stick = TRUE;
		vr_view.seat_aiming = TRUE;
		vr_input_aim_turn(0.0f);
		return;
	}
	else if (frame->controllers && vr_gunner_seat(player_control_get_unit_index(local_player_index)))
	{
		/* a gunner's seat seen from it: the hands on the gun's handles turn
		it, and the view with it (vr_turret.c) */
		vr_view.seat_aiming = TRUE;
		vr_turret_facing(frame, aim);
	}
	else if (vr_view.seat_aim == _vr_seat_aim_hand && frame->controllers &&
		frame->hand[vr_view.main_hand].tracked && player_control_get_unit_index(local_player_index) != NONE &&
		unit_get(player_control_get_unit_index(local_player_index))->object.parent_object_index != NONE)
	{
		/* in a seat (a gunner's, a flier's, a tank's) the hand points where
		the vehicle aims or flies */
		float orientation[4];

		vr_hand_aim(frame, orientation);
		vr_rotate(orientation, local_forward, aim);
		vr_view.seat_aiming = TRUE;
	}
	else
		memcpy(aim, head, sizeof(aim));
	vr_local_to_world(aim, vr_view.heading, facing.n);
	/* (straight up or down the game's angles have no yaw: kept as it was; a
	hand so pointing aims still) */
	if (facing.i * facing.i + facing.j * facing.j < 1e-6f)
	{
		if (hand)
		{
			vr_view.set_yaw = before.yaw;
			vr_view.aiming = TRUE;
			vr_view.hand_aiming = TRUE;
			vr_input_aim_turn(0.0f);
		}
		return;
	}
	if (vr_view.seat_view && vr_view.seat_world)
		vr_tank_facing(&facing);
	vr_facing_limit(facing.n);
	player_control_set_facing(local_player_index, &facing);
	angles = player_control_get_facing_angles(local_player_index);
	vr_view.set_yaw = angles->yaw;
	vr_view.aiming = TRUE;
	vr_view.hand_aiming = hand != NULL;
	/* (the off stick then moves where the head faces, not the hand) */
	if (hand)
	{
		float aim_forward[3];

		vr_local_to_world(aim, 0.0f, aim_forward);
		vr_input_aim_turn(vr_wrap_angle(vr_yaw_of(forward, 0.0f) - vr_yaw_of(aim_forward, 0.0f)));
	}
	else
	{
		vr_input_aim_turn(0.0f);
	}

	/* the head's turns count as looking, for the scripts that wait for the
	player to look around (the first level's look test watches the stick;
	a host counts a client's from its facing, network_distributed.c) */
	turn.yaw = vr_wrap_angle(angles->yaw - before.yaw);
	turn.pitch = angles->pitch - before.pitch;
	if (fabs(turn.yaw) <= VR_LOOK_TURN)
		turn.yaw = 0.0f;
	if (fabs(turn.pitch) <= VR_LOOK_TURN)
		turn.pitch = 0.0f;
	if (turn.yaw != 0.0f || turn.pitch != 0.0f)
		player_control_action_test_note(0, &turn, &still, 0.0f);
}

void vr_player_control_facing(
	short local_player_index)
{
	vr_face_player(local_player_index);
	/* (after it: the hints ask what the hands and the seat are at now) */
	if (vr_faces_player(local_player_index))
		vr_hints_tell(local_player_index, vr_frame_get()->display_period);
}

int vr_render_aiming(
	void)
{
	return vr_view.aiming;
}

int vr_render_zoom_hidden(
	void)
{
	return vr_view.scope && !vr_view.drawing_scope;
}

int vr_render_melee_point(
	long unit_index,
	real_point3d *point,
	long *object_index)
{
	if (!vr_struck(unit_index))
		return FALSE;
	vr_melee_place(&vr_view.strike, point);
	*object_index = vr_view.strike.object_index;
	return TRUE;
}

int vr_render_hand_strike(
	long unit_index,
	int *other)
{
	*other = vr_input_melee_hand() != vr_view.main_hand;
	return vr_struck(unit_index) && vr_view.weapon_in_hand;
}

int vr_render_strike_at_once(
	long unit_index)
{
	return vr_struck(unit_index) && vr_rules_active();
}

int vr_render_rumble(
	short gamepad_index)
{
	return gamepad_index == 0 && vr_active();
}

void vr_render_rumble_hands(
	float const body[2],
	float const weapon[2],
	float const other[2],
	float hands[2])
{
	float felt[2][2];
	real hum[2];
	int motor, held;

	for (held = 0; held < 2; held++)
	{
		vr_weapon_hum(!vr_render_on_foot() ? NONE : held ? dual_wield_weapon(vr_view.unit_index) :
			vr_view.bare ? NONE : vr_held_weapon(), hum);
		/* (and an energy sword's: vr_sword.c) */
		hum[1] = MAX(hum[1], vr_sword_felt(held ? dual_wield_weapon(vr_view.unit_index) : vr_held_weapon()));
		for (motor = 0; motor < 2; motor++)
			felt[held][motor] = MAX((held ? other : weapon)[motor], hum[motor]);
	}
	/* (a tank's guns: which hand has whose) */
	if (vr_view.seat_view && vr_view.seat_world && vr_view.tank_index == vr_view.seat_vehicle_index &&
		vr_aimed_weapon() != NONE)
	{
		float loading, loaded = vr_tank_loaded(vr_aimed_weapon(), &loading);

		vr_tank_motors(loaded, loading, vr_tank_coaxial(vr_aimed_weapon()), felt[0], felt[1]);
	}
	vr_input_rumble_hands(body, felt[0], felt[1], hands);
}

void vr_render_kick(
	int other,
	float translation,
	float rotation,
	float seconds)
{
	vr_input_kick(other, translation, rotation, seconds);
}

int vr_render_reticle(
	void)
{
	return !vr_view.drawing_reticle && ((vr_view.aiming && vr_view.hand_aiming) || vr_view.seat_aiming);
}

int vr_render_handles(
	void)
{
	/* (or at the wheel: a grip there takes hold of it) */
	return vr_view.turret_held != 0 || (vr_view.seat_aiming && vr_gunner_seat(vr_view.unit_index)) ||
		(vr_view.wheel_valid && (vr_view.wheel_result.held || vr_view.wheel.hand[VR_HAND_LEFT].near ||
			vr_view.wheel.hand[VR_HAND_RIGHT].near));
}

int vr_render_turret_held(
	void)
{
	return vr_view.seat_aiming && vr_gunner_seat(vr_view.unit_index) ? vr_view.turret_held : 0;
}

int vr_render_seat_stick(
	void)
{
	return vr_view.seat_stick;
}

int vr_render_drive(
	void)
{
	/* (a Ghost's sticks, or a pad's two for them, move it to the sides too) */
	return vr_view.driving && !vr_view.ghost_driven;
}

int vr_render_seat_switch(
	void)
{
	return vr_view.seat_switch;
}

/* a tank whose driver can be shut in, and they in it */
int vr_render_hatch(
	void)
{
	return vr_view.screens && vr_view.seat_view && vr_view.seat_world && vr_view.tank_hatch != NONE &&
		vr_view.tank_index != NONE && vr_view.tank_index == vr_view.seat_vehicle_index && vr_view.tank_gun != NONE;
}

/* once a frame: the driver of a tank ducks in under the hatch, or comes up
(vr_hatch.c) */
static void vr_hatch_frame(
	struct vr_frame const *frame)
{
	static struct vr_hatch_vertex vertices[VR_HATCH_VERTICES];
	static unsigned short indices[VR_HATCH_INDICES];
	struct vr_hand const *hand = &frame->hand[!vr_view.main_hand];
	struct vr_hatch_view *view = &vr_view.hatch_view;
	struct unit_datum const *unit;
	struct object_datum *tank;
	struct model *model;
	struct vr_hatch_now now;
	real_vector3d velocity;
	real most, north;
	unsigned long presses = vr_input_weapon_switches();
	short index, node;

	now.pressed = presses != vr_view.hatch_presses;
	vr_view.hatch_presses = presses;
	/* (the hatch's presses are not the weapons', once out of the tank) */
	if (vr_render_hatch())
		vr_view.weapon_switches = presses;
	/* (seated still: a driver killed or thrown out, or their tank gone, is
	out of it before the view is) */
	unit = unit_try_and_get(vr_view.unit_index);
	if (!vr_render_hatch() || vr_view.cinematic || cinematic_in_progress() || !unit ||
		unit->object.parent_object_index != vr_view.tank_index)
	{
		memset(&vr_view.hatch, 0, sizeof(vr_view.hatch));
		return;
	}
	if (!vr_view.hatch_tried)
	{
		vr_view.hatch_tried = TRUE;
		vr_hatch_shell(vertices, indices);
		vr_view.hatch_fits = (boolean)vr_hatch_gl_store(vertices, sizeof(vertices), sizeof(vertices[0]), indices,
			VR_HATCH_INDICES);
	}
	if (!vr_view.hatch_fits)
		return;
	/* (a recentre: where they sit is taken again) */
	if (vr_view.hatch_recentres != frame->recentres)
	{
		vr_view.hatch_recentres = frame->recentres;
		vr_view.hatch.begun = 0;
	}
	/* (the neck's height, not the eyes': who looks down at their hands does
	not duck) */
	now.head[0] = frame->head.position[0] - vr_view.room_body[0];
	now.head[1] = frame->head.position[2] - vr_view.room_body[1];
	now.head[2] = vr_jump_height(frame->head.position, frame->head.orientation) - vr_view.room_body_height;
	now.hand = hand->grip.position[1] - vr_view.room_body_height;
	now.hand_valid = frame->controllers && hand->tracked;
	now.hand_shut = (hand->buttons & VR_BUTTON_GRIP) != 0;
	now.seconds = frame->display_period;
	tank = object_get(vr_view.tank_index);
	if (vr_hatch_update(&vr_view.hatch, &now))
	{
		long sound = tag_loaded('snd!', VR_TANK_HATCH_SOUND);

		/* (the turret: what hangs on the gun's nodes, up to the hull's) */
		model = model_definition_get(object_definition_get(tank->definition_index)->object.model.index);
		vr_view.tank_turret = 0;
		for (index = 0; index < model->nodes.count && index < VR_TANK_NODES; index++)
		{
			short top = vr_view.tank_gun;

			while (TAG_BLOCK_GET_ELEMENT(&model->nodes, top, struct model_node)->parent_node_index > 0)
				top = TAG_BLOCK_GET_ELEMENT(&model->nodes, top, struct model_node)->parent_node_index;
			for (node = index; node > 0 && node != top;)
				node = TAG_BLOCK_GET_ELEMENT(&model->nodes, node, struct model_node)->parent_node_index;
			vr_view.tank_turret |= (unsigned long)(node == top) << index;
		}
		vr_view.tank_alone_frame = NONE;
		vr_blink(VR_SEAT_BLINK);
		vr_haptic_low(VR_HAND_LEFT, 0.6f, 0.06f);
		vr_haptic_low(VR_HAND_RIGHT, 0.6f, 0.06f);
		if (sound != NONE)
		{
			object_impulse_sound_new(vr_view.tank_index, sound, 0, &vr_view.tank_rest, global_forward3d, 1.0f);
		}
		platform_log("vr: the tank's hatch %s", vr_view.hatch.shut ? "shut" : "open");
	}
	north = global_scenario_get()->local_north;
	view->lit = vr_view.hatch.lit;
	view->hull = vr_yaw_of(vr_view.tank_root.forward.n, 0.0f) - north;
	view->look = vr_yaw_of(vr_view.head_camera.forward.n, 0.0f) - north;
	view->ready = vr_view.tank_cannon.ready;
	object_get_velocities(vr_view.tank_index, &velocity, NULL);
	most = ((struct vr_vehicle_definition const *)tag_get(VEHICLE_DEFINITION_TAG, tank->definition_index))->speed[0];
	view->speed = most > 0.0f ? PIN(magnitude3d(&velocity) / most, 0.0f, 1.0f) : 0.0f;
	view->kilometres = magnitude3d(&velocity) * (real)TICKS_PER_SECOND * 3.6f / VR_UNITS_PER_METRE;
}

int vr_render_weapon_hidden(
	void)
{
	long vehicle_index;
	struct unit_seat const *seat;

	/* (a cinematic seen through the player's own camera, too: with no hand
	to hold it, the weapon would hang from the head) */
	if (vr_view.stereo && cinematic_in_progress())
		return TRUE;
	return vr_view.stereo && vr_view.seat_view && vr_seat_of(vr_view.unit_index, &vehicle_index, &seat) &&
		(TEST_FLAG(seat->flags, _unit_seat_driver_bit) || TEST_FLAG(seat->flags, _unit_seat_gunner_bit));
}

int vr_render_seat_body(
	long unit_index)
{
	long vehicle_index;
	struct unit_seat const *seat;

	return VR_RENDER_EYE() && vr_view.stereo && vr_view.seat_hands && unit_index != NONE &&
		unit_index == vr_view.unit_index && vr_seat_of(unit_index, &vehicle_index, &seat) &&
		!TEST_FLAG(seat->flags, _unit_seat_invisible_bit);
}

float vr_render_seat_low(
	void)
{
	return vr_view.hatch.shut && vr_render_hatch() ?
		MAX(VR_HATCH_DOWN - vr_view.tank_raise, 0.0f) * VR_UNITS_PER_METRE : 0.0f;
}

void vr_render_shadows(
	int casting)
{
	vr_view.casting = (boolean)casting;
}

void vr_render_arms_begin(
	void)
{
	if (VR_RENDER_EYE() && vr_view.hatch.shut)
		halo_vr_screen_hull(VR_SCREEN_HULL_MARKS);
}

void vr_render_arms_end(
	void)
{
	halo_vr_screen_hull(FALSE);
}

int vr_render_own_cockpit_light(
	long object_index,
	char const *marker)
{
	long vehicle_index;
	struct unit_seat const *seat;

	return VR_RENDER_EYE() && vr_view.stereo && vr_view.seat_view && marker && !strcmp(marker, "cockpit light") &&
		vr_seat_of(vr_view.unit_index, &vehicle_index, &seat) && vehicle_index == object_index &&
		TEST_FLAG(seat->flags, _unit_seat_driver_bit) &&
		((struct vr_vehicle_definition const *)tag_get(VEHICLE_DEFINITION_TAG,
			vehicle_datum_get(vehicle_index)->definition_index))->type == _vr_vehicle_alien_scout;
}

void vr_render_cockpit_material(
	void const *shader,
	float color[3])
{
	static float const lit[3] = { 0.1f, 1.0f, 1.0f };
	short channel;

	/* (between vr_render_vehicle_begin and _end: the player's own) */
	if (!vr_view.screen_marked || !shader || shader != vr_view.display_shader)
		return;
	for (channel = 0; channel < 3; channel++)
		color[channel] = MAX(color[channel], lit[channel] * vr_view.screen_open);
}

int vr_render_room(
	float offset[2])
{
	struct vr_frame const *frame = vr_frame_get();

	if (!vr_view.room || vr_view.room_settle > 0.0f)
		return 0;
	offset[0] = frame->head.position[0] - vr_view.room_body[0];
	offset[1] = frame->head.position[2] - vr_view.room_body[1];
	return 1;
}

int vr_render_legs(
	float under[3],
	float forward[3])
{
	if (!VR_RENDER_WORLD() || !vr_view.stereo || (vr_view.seat_view && !vr_view.seat_hands) || vr_view.cinematic)
		return FALSE;
	forward[0] = (float)vr_view.body_forward.i;
	forward[1] = (float)vr_view.body_forward.j;
	forward[2] = 0.0f;
	under[0] = (float)vr_view.head_camera.position.x - forward[0] * VR_LEGS_BACK * VR_UNITS_PER_METRE;
	under[1] = (float)vr_view.head_camera.position.y - forward[1] * VR_LEGS_BACK * VR_UNITS_PER_METRE;
	under[2] = (float)vr_view.head_camera.position.z - VR_LEGS_NECK_DROP * VR_UNITS_PER_METRE;
	return TRUE;
}

int vr_render_trimming(
	void)
{
	return vr_view.stereo && vr_view.trimming;
}

float vr_render_aim_pitch(
	void)
{
	vr_settings_read();
	return vr_view.aim_pitch;
}

/* the weapon in hand (0: none), and where the other hand holds it from the
main one, along the weapon as it lies there */
static long vr_off_place(
	float place[3])
{
	static float const local_forward[3] = { 0.0f, 0.0f, -1.0f };
	long weapon_index = vr_view.weapon_in_hand && !vr_view.bare && dual_wield_weapon(vr_view.unit_index) == NONE ?
		vr_held_weapon() : NONE;
	struct vr_weapon_fit const *fit = vr_weapon_fit(weapon_index);

	place[0] = place[1] = 0.0f;
	place[2] = -VR_WEAPON_OFF_AHEAD;
	/* (an energy sword is one hand's, and the other never on it: a place out of
	reach was none to vr_weapon_zone, which goes by the blade's length, and a fist
	that shot the hook from beside the blade held it, its trigger a grenade) */
	if (weapon_index != NONE && energy_sword_stays(weapon_index))
		return 0;
	if (fit && fit->off_valid)
	{
		float turn[4];

		/* (as vr_weapon_in_hand turns the model; the arms mirrored in the
		left hand: vr_arms_mirror) */
		vr_quaternion_between(fit->forward, local_forward, turn);
		vr_rotate(turn, fit->off, place);
		if (vr_view.weapon_left)
			place[0] = -place[0];
	}
	if (fit)
	{
		/* (the weapon moved in the main hand: its fore-end with it) */
		float moved[3];
		int axis;

		vr_trim_offset(&fit->trim, vr_view.weapon_left, moved);
		for (axis = 0; axis < 3; axis++)
			place[axis] += moved[axis];
	}
	vr_weapon_scaled(place);
	return weapon_index == NONE ? 0 : weapon_index;
}

int vr_render_off_place(
	float place[3])
{
	long weapon_index = vr_off_place(place);
	struct vr_weapon_fit const *fit = weapon_index ? vr_weapon_fit(weapon_index) : NULL;

	/* (for vr_input.c along the hand, which the trim turns the weapon from) */
	if (fit)
		vr_trim_place(&fit->trim, vr_view.main_hand == VR_HAND_LEFT, vr_view.aim_pitch, place);
	return (int)weapon_index;
}

int vr_render_weapon_handle(
	float place[3])
{
	memcpy(place, vr_view.pass.grip, sizeof(vr_view.pass.grip));
	return vr_view.stereo && vr_view.weapon_in_hand && !vr_view.bare && vr_view.pass.valid;
}

int vr_render_bare_hands(
	void)
{
	return vr_view.stereo && vr_view.weapon_in_hand && vr_view.bare;
}

int vr_render_grenades(
	int *chosen,
	int *other)
{
	struct unit_datum const *unit = unit_try_and_get(vr_view.unit_index);
	short type = unit ? unit->unit.current_grenade_index : NONE;
	boolean known = type >= 0 && type < NUMBER_OF_UNIT_GRENADE_TYPES;

	*chosen = known ? type : 0;
	*other = known ? MAX(unit->unit.grenade_counts[!type], 0) : 0;
	return known ? MAX(unit->unit.grenade_counts[type], 0) : 0;
}

/* a reload done by hand sooner than the game's ends with the hand, and no
sooner than this much of the game's: it is quicker for who does it well,
where no other player is */
#define VR_RELOAD_SOONEST 0.6f

int vr_player_reload_ends(
	long weapon_index,
	short elapsed,
	short whole)
{
	struct vr_magazine_reload reload;

	if (!vr_view.stereo || weapon_index != vr_held_weapon() || game_connection() != _game_connection_local ||
		game_engine_running())
	{
		return FALSE;
	}
	/* (a shell's from when the hand took it) */
	if (vr_magazine_shell_ends(elapsed, whole, 1.0f / TICKS_PER_SECOND, VR_RELOAD_SOONEST))
		return TRUE;
	if (elapsed < VR_RELOAD_SOONEST * whole)
		return FALSE;
	vr_magazine_reload(&reload);
	return reload.done;
}

/* the shells set in the player's weapon by hand (vr_shells.c), where this
machine counts its rounds: one waits to be loaded; the game has loaded a
round, and goes no further by itself */
int vr_player_shell_waits(
	long weapon_index)
{
	return vr_view.stereo && weapon_index == vr_held_weapon() && vr_magazine_shell_waits(weapon_index);
}

int vr_player_shell_loaded(
	long weapon_index)
{
	return vr_view.stereo && weapon_index == vr_held_weapon() && vr_magazine_shell_loaded(weapon_index);
}

int vr_render_can_reload(
	int role)
{
	struct weapon_magazine const *magazine;
	short most;

	if (!vr_view.stereo || (role == VR_ROLE_MAIN && (!vr_view.weapon_in_hand || vr_view.bare)))
		return FALSE;
	magazine = vr_weapon_magazine(role == VR_ROLE_MAIN ? vr_held_weapon() : dual_wield_weapon(vr_view.unit_index), &most);
	if (!magazine || magazine->rounds_total <= 0 || magazine->state == _magazine_reloading || magazine->rounds_loaded >= most)
		return FALSE;
	return magazine->rounds_loaded > 0 ? TRUE : VR_RELOAD_EMPTY;
}

/* the pump worked by hand: the next shot comes after this part of the game's
time between two, in a game of the player's own */
#define VR_PUMP_SOONEST 0.75f

float vr_player_fire_wait(
	long weapon_index)
{
	struct vr_magazine_reload reload;

	if (!vr_view.stereo || weapon_index != vr_held_weapon() || game_connection() != _game_connection_local ||
		game_engine_running())
	{
		return 1.0f;
	}
	vr_magazine_reload(&reload);
	return reload.pump_by_hand && !reload.unpumped ? VR_PUMP_SOONEST : 1.0f;
}

int vr_render_pump_by_hand(
	long weapon_index)
{
	struct vr_magazine_reload reload;

	if (!vr_view.stereo || !vr_view.weapon_in_hand || vr_view.bare || weapon_index != vr_held_weapon())
		return FALSE;
	vr_magazine_reload(&reload);
	return reload.pump_by_hand;
}

int vr_render_case_waits(
	long object_index)
{
	struct vr_magazine_reload reload;

	if (!vr_render_pump_by_hand(object_index))
		return FALSE;
	vr_magazine_reload(&reload);
	return reload.spent;
}

/* the time between two shots of the weapon in hand, and two ticks (seconds) */
static real vr_weapon_shot_seconds(
	void)
{
	struct weapon_datum *weapon = weapon_try_and_get(vr_held_weapon());
	struct weapon_definition *definition = weapon ? weapon_definition_get(weapon->definition_index) : NULL;
	real rate = definition && definition->weapon.triggers.count > 0 ?
		TAG_BLOCK_GET_ELEMENT(&definition->weapon.triggers, 0, struct weapon_trigger_definition)->initial_rate_of_fire : 0.0f;

	return rate > 0.1f ? vr_player_fire_wait(vr_held_weapon()) / rate + 2.0f / TICKS_PER_SECOND : 0.0f;
}

int vr_render_reload(
	unsigned long *presses)
{
	struct vr_magazine_reload reload;
	int whipped;

	*presses = vr_view.reload_presses;
	if (!vr_view.stereo || !vr_view.weapon_in_hand || vr_view.bare || !vr_view.reload_by_hand)
		return 0;
	vr_magazine_reload(&reload);
	whipped = (reload.unheld ? VR_RELOAD_WHIPPED : 0) | (reload.unpumped ? VR_RELOAD_PUMP : 0) |
		(reload.pump_by_hand && !reload.unpumped && vr_view.pump_seconds < vr_weapon_shot_seconds() ? VR_RELOAD_WAITS : 0);
	/* (a shell brought, which the game loads) */
	if (!vr_view.reload_steps)
		return whipped | (reload.near ? VR_RELOAD_NEAR : 0);
	return whipped | (reload.steps ? VR_RELOAD_HAS_STEPS : 0) | (reload.near ? VR_RELOAD_NEAR : 0) |
		(reload.begun ? VR_RELOAD_BEGUN : 0) | (reload.fed ? VR_RELOAD_FED : 0) | (reload.dry ? VR_RELOAD_DRY : 0);
}

int vr_render_reload_heard(
	long weapon_index)
{
	return vr_view.stereo && vr_view.weapon_in_hand && !vr_view.bare && weapon_index == vr_held_weapon() &&
		vr_magazine_heard();
}

int vr_render_reload_ahead(
	long weapon_index)
{
	return vr_render_reload_heard(weapon_index) ? vr_magazine_ahead() : 0;
}

int vr_render_grab_reach(
	int hand)
{
	return vr_view.stereo && hand >= 0 && hand < VR_HAND_COUNT && vr_view.grab_reach[hand];
}

int vr_render_board_reach(
	int hand)
{
	return vr_view.stereo && hand >= 0 && hand < VR_HAND_COUNT && vr_view.board_reach[hand];
}

int vr_render_touching(
	int hand,
	float *along,
	float way[3])
{
	*along = vr_view.touch[hand].along;
	memcpy(way, vr_view.strike_way[hand], sizeof(vr_view.strike_way[hand]));
	return vr_view.stereo ? vr_view.touch[hand].kind : VR_TOUCH_NONE;
}

int vr_render_pull_target(
	int hand)
{
	return vr_view.stereo && hand >= 0 && hand < VR_HAND_COUNT && vr_view.pull_target[hand] != NONE &&
		vr_view.weapon_places.slot[hand] == NONE;
}

int vr_render_swap_target(
	int hand)
{
	return vr_view.stereo && hand >= 0 && hand < VR_HAND_COUNT && vr_view.pull_target[hand] != NONE &&
		vr_view.weapon_places.slot[hand] != NONE;
}

long vr_pull_flying_weapon(
	void)
{
	return vr_view.stereo ? vr_view.flight_weapon : NONE;
}

/* the vehicle's nodes with the wheel as the driver's hands turn it */
static real_matrix4x3 *vr_wheel_node_matrices(
	long vehicle_index,
	real_matrix4x3 *nodes,
	long frame)
{
	struct object_datum *object = object_get(vehicle_index);
	long count = object->object.node_matrices.size / (long)sizeof(real_matrix4x3);
	real_matrix4x3 *node;
	real_vector3d about;
	real sine, cosine;

	if (vr_view.wheel_drawn_frame == frame && vr_view.wheel_node_count)
		return vr_view.wheel_nodes;
	if (count <= vr_view.wheel_node || count > VR_WHEEL_NODES)
		return nodes;
	if (!nodes)
		nodes = (real_matrix4x3 *)object_header_block_get(vehicle_index, &object->object.node_matrices);
	memcpy(vr_view.wheel_nodes, nodes, count * sizeof(real_matrix4x3));
	node = &vr_view.wheel_nodes[vr_view.wheel_node];
	matrix4x3_transform_normal(node, &vr_view.wheel_axis, &about);
	if (!normalize3d(&about))
		return nodes;
	sine = (real)sin(vr_view.wheel_turn);
	cosine = (real)cos(vr_view.wheel_turn);
	rotate_vector_about_axis(&node->forward, &about, sine, cosine);
	rotate_vector_about_axis(&node->left, &about, sine, cosine);
	rotate_vector_about_axis(&node->up, &about, sine, cosine);
	vr_view.wheel_node_count = (short)count;
	vr_view.wheel_drawn_frame = frame;
	return vr_view.wheel_nodes;
}

/* nodes rocked back from the tank's shot, about its driver's eyes */
static void vr_tank_rock_nodes(
	real_matrix4x3 *nodes,
	long count,
	real angle)
{
	real sine = (real)sin(angle), cosine = (real)cos(angle);
	real_matrix4x3 hull;
	real_vector3d barrel, axis;
	long index;

	vr_tank_hull(&hull);
	scale_vector3d(&hull.forward, (real)cos(vr_view.tank_cannon.kick), &barrel);
	point_from_line3d((real_point3d *)&barrel, &hull.left, (real)sin(vr_view.tank_cannon.kick), (real_point3d *)&barrel);
	cross_product3d(&barrel, &hull.up, &axis);
	for (index = 0; index < count; index++)
	{
		real_matrix4x3 *node = &nodes[index];
		real_vector3d from;

		vector_from_points3d(&vr_view.tank_eye, &node->position, &from);
		rotate_vector_about_axis(&from, &axis, sine, cosine);
		point_from_line3d(&vr_view.tank_eye, &from, 1.0f, &node->position);
		rotate_vector_about_axis(&node->forward, &axis, sine, cosine);
		rotate_vector_about_axis(&node->left, &axis, sine, cosine);
		rotate_vector_about_axis(&node->up, &axis, sine, cosine);
	}
}

/* the tank's nodes rocked back from its shot: the steel moves and the world
does not. In the eyes' pictures only: whoever else asks where a node is (the
eyes themselves, the shot) has it where it is */
static real_matrix4x3 *vr_tank_rocked(
	long count,
	long frame)
{
	real angle = vr_tank_rock(&vr_view.tank_cannon);

	if (!VR_RENDER_EYE() || angle == 0.0f)
		return vr_view.tank_nodes;
	if (vr_view.tank_rocked_frame == frame)
		return vr_view.tank_rocked;
	vr_view.tank_rocked_frame = frame;
	memcpy(vr_view.tank_rocked, vr_view.tank_nodes, count * sizeof(real_matrix4x3));
	vr_tank_rock_nodes(vr_view.tank_rocked, count, angle);
	return vr_view.tank_rocked;
}

/* ... and, their driver shut in, of the tank the turret alone in the eyes'
pictures: the shell drawn round them (vr_hatch_gl.c) is its hull. What hangs
on the other nodes is drawn as nothing, far under the ground */
static real_matrix4x3 *vr_tank_turret_alone(
	real_matrix4x3 *nodes,
	long count,
	long frame)
{
	long index;

	if (!VR_RENDER_EYE() || vr_view.casting || !vr_view.hatch.shut || !vr_view.hatch_fits)
		return nodes;
	if (vr_view.tank_alone_frame == frame)
		return vr_view.tank_alone;
	vr_view.tank_alone_frame = frame;
	for (index = 0; index < count; index++)
	{
		vr_view.tank_alone[index] = nodes[index];
		if (!(vr_view.tank_turret >> index & 1))
		{
			vr_view.tank_alone[index].scale = 0.001f;
			vr_view.tank_alone[index].position.z -= 100.0f;
		}
	}
	return vr_view.tank_alone;
}

/* the driver's tank without the hatch over their head */
static real_matrix4x3 *vr_tank_node_matrices(
	real_matrix4x3 *nodes,
	long frame)
{
	struct object_datum *object = object_get(vr_view.tank_index);
	long count = object->object.node_matrices.size / (long)sizeof(real_matrix4x3);

	if (vr_view.tank_drawn_frame == frame)
		return vr_tank_turret_alone(vr_tank_rocked(count, frame), count, frame);
	if (count <= vr_view.tank_hatch || count > VR_TANK_NODES)
		return nodes;
	if (!nodes)
		nodes = (real_matrix4x3 *)object_header_block_get(vr_view.tank_index, &object->object.node_matrices);
	memcpy(vr_view.tank_nodes, nodes, count * sizeof(real_matrix4x3));
	vr_view.tank_nodes[vr_view.tank_hatch].scale = 0.001f;
	vr_view.tank_drawn_frame = frame;
	return vr_tank_turret_alone(vr_tank_rocked(count, frame), count, frame);
}

real_matrix4x3 *vr_render_node_matrices(
	long object_index,
	real_matrix4x3 *nodes,
	long frame)
{
	struct object_datum *object;
	real_matrix4x3 world, inverse, at, moved;
	long count;
	short node_index;

	if (object_index != NONE && object_index == vr_view.tank_index && vr_view.stereo && vr_view.seat_view &&
		vr_view.seat_world && vr_view.tank_hatch != NONE && object_index == vr_view.seat_vehicle_index)
	{
		return vr_tank_node_matrices(nodes, frame);
	}
	if (object_index != NONE && object_index == vr_view.wheel_vehicle_index && vr_view.stereo &&
		vr_view.wheel_valid && !vr_view.wheel_reading && vr_view.wheel_node != NONE && vr_view.wheel_turn != 0.0f)
	{
		return vr_wheel_node_matrices(object_index, nodes, frame);
	}
	/* (an energy sword where the hand has it: vr_sword.c) */
	if (object_index != NONE && vr_view.stereo && object_index != vr_view.flight_weapon)
		nodes = vr_sword_node_matrices(object_index, nodes);
	if (object_index == NONE || object_index != vr_view.flight_weapon || !vr_view.stereo)
		return nodes;
	if (vr_view.flight_drawn_frame == frame)
		return vr_view.flight_node_count ? vr_view.flight_nodes : nodes;
	vr_view.flight_drawn_frame = frame;
	vr_view.flight_node_count = 0;
	if (!vr_on_ground(object_index))
		return nodes;
	object = object_get(object_index);
	count = object->object.node_matrices.size / (long)sizeof(real_matrix4x3);
	if (count <= 0 || count > VR_PULL_NODES)
		return nodes;
	if (!nodes)
		nodes = (real_matrix4x3 *)object_header_block_get(object_index, &object->object.node_matrices);
	/* (every node moved as the object's own frame moves to the flight's) */
	vr_flight_matrix(&at);
	object_get_world_matrix(object_index, &world);
	matrix4x3_inverse(&world, &inverse);
	matrix4x3_multiply(&at, &inverse, &moved);
	for (node_index = 0; node_index < count; node_index++)
		matrix4x3_multiply(&moved, &nodes[node_index], &vr_view.flight_nodes[node_index]);
	vr_view.flight_node_count = (short)count;
	return vr_view.flight_nodes;
}

int vr_rules_active(
	void)
{
	struct network_game *game = network_game_get_game();

	/* (a game with no network, and a local one, whose server takes no one
	else) */
	if (game_connection() == _game_connection_local || game_connection() == _game_connection_film_playback ||
		network_game_is_splitscreen_local())
	{
		return TRUE;
	}
	/* (a network game: by its host's word alone, and none before it comes) */
	return game && TEST_FLAG(game->cooperative_flags, _network_game_port_vr_rules_bit);
}

void vr_player_control_throttle(
	short local_player_index,
	float *forward,
	float *left)
{
	float since, cosine, sine, ahead, length, straight;
	struct unit_datum *unit;
	struct game_globals_player_information const *speeds;

	if (!vr_view.stereo || !vr_view.hand_aiming || !vr_faces_player(local_player_index))
		return;
	unit = unit_try_and_get(player_control_get_unit_index(local_player_index));
	if (!unit || unit->object.type != _object_type_biped || unit->object.parent_object_index != NONE ||
		scenario_get_game_globals()->player_information.count < 1)
	{
		return;
	}
	since = vr_wrap_angle(vr_input_moved_since());
	cosine = cosf(since);
	sine = sinf(since);
	ahead = *forward * cosine - *left * sine;
	*left = *left * cosine + *forward * sine;
	*forward = ahead;
	/* (a body goes ahead faster than to the side: a push between them would
	bend toward where the weapon points. As long a push, the way asked for) */
	speeds = TAG_BLOCK_GET_ELEMENT(&scenario_get_game_globals()->player_information, 0,
		struct game_globals_player_information);
	if (ahead > 0.0f && speeds->run_forward_speed > 0.0f && speeds->sneak_forward_speed > 0.0f)
	{
		float crouch = ((struct biped_datum *)unit)->biped.crouch;
		float across = speeds->run_sideways_speed * (1.0f - crouch) + speeds->sneak_sideways_speed * crouch;
		float onward = speeds->run_forward_speed * (1.0f - crouch) + speeds->sneak_forward_speed * crouch;

		length = sqrtf(ahead * ahead + *left * *left);
		ahead *= across / onward;
		straight = sqrtf(ahead * ahead + *left * *left);
		if (straight > 0.0f)
		{
			*forward = ahead * length / straight;
			*left *= length / straight;
		}
	}
}

int vr_render_alone(
	void)
{
	return game_connection() == _game_connection_local || network_game_is_splitscreen_local();
}

int vr_render_blade(
	int hand)
{
	return vr_sword_held(hand);
}

int vr_render_fists(
	void)
{
	/* (a client's blows are its host's to deal, which by a VR server's rules is
	told of them: network_vr_blow.c. On any other server all have the game's
	melee) */
	return vr_view.fists && vr_active() && (vr_render_alone() || vr_rules_active());
}

int vr_render_punching_unit(
	long unit_index)
{
	return vr_view.stereo && unit_index != NONE && unit_index == vr_view.unit_index;
}

int vr_render_talks(
	void)
{
	return game_connection() != _game_connection_local && game_connection() != _game_connection_film_playback;
}

int vr_render_can_run(
	void)
{
	/* (elsewhere another machine's copy of the player goes at the game's speed;
	a VR server's follows the pose: network_vr_player_run. Nor astride a foe's
	vehicle, where two fists that beat on it are no runner's arms) */
	return vr_rules_active() && !vr_board_rides(vr_view.unit_index, NONE);
}

float vr_player_run(
	long unit_index,
	int airborne)
{
	struct unit_datum *unit;

	if (!vr_view.stereo || unit_index != vr_view.unit_index || !vr_render_can_run())
		return 1.0f;
	unit = unit_try_and_get(unit_index);
	if (!unit)
		return 1.0f;
	/* (the air slows a body to the speed it wants: without the run's, a jump
	out of one would lose it) */
	if (!airborne)
		vr_view.run = unit->unit.current_zoom_level != NONE ? 1.0f : vr_input_run();
	return vr_view.run > 1.0f ? vr_view.run : 1.0f;
}

int vr_render_on_foot(
	void)
{
	struct unit_datum *unit = unit_try_and_get(vr_view.unit_index);

	return vr_view.stereo && vr_view.hand_aiming && unit && unit->object.parent_object_index == NONE;
}

int vr_render_walking(
	void)
{
	struct unit_datum *unit = unit_try_and_get(vr_view.unit_index);

	return vr_view.stereo && unit && unit->object.parent_object_index == NONE;
}

int vr_render_seated(
	void)
{
	short local_player_index = local_player_get_next(NONE);
	long vehicle_index;
	struct unit_seat const *seat;

	/* (the local player's unit: vr_view.unit_index is not kept in a seat
	without a weapon of the hand's) */
	return vr_active() && local_player_index != NONE &&
		vr_seat_of(player_control_get_unit_index(local_player_index), &vehicle_index, &seat);
}

int vr_render_shoulder_full(
	int side)
{
	struct unit_datum *unit = unit_try_and_get(vr_view.unit_index);
	short kept;

	if (!vr_view.stereo || !vr_view.hand_aiming || !unit || unit->object.parent_object_index != NONE ||
		side < 0 || side >= VR_HAND_COUNT)
	{
		return FALSE;
	}
	/* (the weapons in their places: the shoulder's) */
	if (vr_view.places)
	{
		kept = vr_view.weapon_places.slot[VR_PLACE_SHOULDER(side)];
		return vr_view.places_unit == vr_view.unit_index && kept >= 0 && kept < MAXIMUM_WEAPONS_PER_UNIT &&
			unit_inventory_get_weapon(vr_view.unit_index, kept) == vr_view.weapon_places.weapon[VR_PLACE_SHOULDER(side)];
	}
	if (vr_view.shoulder_unit != vr_view.unit_index)
		return FALSE;
	kept = vr_view.shoulder_slot[side];
	if (kept < 0 || kept >= MAXIMUM_WEAPONS_PER_UNIT)
		return FALSE;
	return unit_inventory_get_weapon(vr_view.unit_index, kept) != NONE &&
		(kept != unit->unit.current_weapon_index || !vr_input_holding()) && kept != dual_wield_slot(vr_view.unit_index);
}

int vr_render_hand_holds(
	long unit_index)
{
	return vr_view.aiming && vr_view.hand_aiming && unit_index != NONE && unit_index == vr_view.unit_index;
}

int vr_render_dual_wield(
	void)
{
	return vr_rules_active();
}

/* (the weapons in their places are the unit's: vr_places_update keeps
them for it from the headset's frames, and through a frame's drawing,
when vr_view.stereo is not yet set, and the frames between, a seat's and
a menu's included) */
int vr_render_carries_four(
	long unit_index)
{
	return vr_render_dual_wield() && vr_view.places && unit_index != NONE && unit_index == vr_view.places_unit;
}

/* (the weapons in their places: the hands reload them, on this rules' game.
A weapon let go empty is not reloaded by it either. A session that ended
leaves the player a screen, and the game's own reload) */
int vr_render_reload_waits(
	long unit_index)
{
	return vr_view.reload_waits && vr_view.reload_by_hand && vr_active() && vr_render_carries_four(unit_index);
}

int vr_render_off_hand_grip(
	long unit_index,
	struct real_matrix4x3 *grip)
{
	if (!vr_view.stereo || !vr_view.off_grip_valid || !vr_view.hand_aiming || unit_index == NONE ||
		unit_index != vr_view.unit_index)
	{
		return FALSE;
	}
	grip->scale = 1.0f;
	grip->forward = vr_view.off_grip.forward;
	grip->up = vr_view.off_grip.up;
	cross_product3d(&grip->up, &grip->forward, &grip->left);
	grip->position = vr_view.off_grip.position;
	return TRUE;
}

int vr_render_shot_from_hand(
	long unit_index)
{
	return vr_view.weapon_in_hand && vr_view.hand_aiming && unit_index != NONE && unit_index == vr_view.unit_index;
}

int vr_render_shot_unaided(
	long unit_index)
{
	return !vr_view.aim_aid && vr_render_shot_from_hand(unit_index);
}

int vr_render_shot_from_gun(
	long unit_index)
{
	/* (not vr_view.stereo, which is off while a frame's windows are made: the
	reticle placed then would be where the camera behind the tank looks, and
	the shell, a tick's, along the gun) */
	return vr_view.tank_shoots && vr_view.seat_view && vr_view.seat_world && unit_index != NONE &&
		unit_index == vr_view.unit_index;
}

int vr_render_shot_ray(
	long unit_index,
	float origin[3],
	float forward[3])
{
	if (!vr_render_shot_from_hand(unit_index))
		return FALSE;
	origin[0] = vr_view.shot_origin.x;
	origin[1] = vr_view.shot_origin.y;
	origin[2] = vr_view.shot_origin.z;
	forward[0] = vr_view.barrel.i;
	forward[1] = vr_view.barrel.j;
	forward[2] = vr_view.barrel.k;
	return TRUE;
}

/* network_damage.c: where this machine's player's shots leave, from the
unit's camera, for the host's line of sight (distributed message 93) */
static boolean vr_fire_origin(
	short local_player_index,
	real_vector3d *offset)
{
	long player_index = local_player_get_player_index(local_player_index);
	long unit_index = player_index == NONE ? NONE : player_get(player_index)->unit_index;
	real_point3d camera;
	real length;

	if (!vr_render_shot_from_hand(unit_index))
		return FALSE;
	unit_get_camera_position(unit_index, &camera);
	vector_from_points3d(&camera, &vr_view.shot_origin, offset);
	/* (a long barrel's muzzle is beyond what a message says: nearer, on the
	line from the eye to it that nothing crosses) */
	length = magnitude3d(offset);
	if (length > VR_FIRE_ORIGIN_MOST)
		scale_vector3d(offset, VR_FIRE_ORIGIN_MOST / length, offset);
	return TRUE;
}

/* the game state was loaded or the map changed: the heading is taken
again from the game's facing */
void vr_view_reset(
	void)
{
	vr_view.fire_origin_set = vr_active();
	if (vr_view.fire_origin_set)
		network_damage_set_fire_origin_source(vr_fire_origin);
	vr_view.heading_valid = FALSE;
	vr_view.unaimed_valid = FALSE;
	vr_view.stereo = FALSE;
	vr_view.hand_aiming = FALSE;
	vr_view.weapon_in_hand = FALSE;
	vr_view.seat_stick = FALSE;
	vr_view.seat_aiming = FALSE;
	vr_view.seat_view = FALSE;
	vr_view.screen_vehicle_index = NONE;
	vr_view.screen_definition_index = NONE;
	vr_view.scope_definition_index = vr_view.scope_weapon_index = NONE;
	vr_view.scope_node_valid = FALSE;
	vr_view.scope_lit = vr_view.scope_open = vr_view.scope_hand = 0.0f;
	vr_view.scope_hands = 0;
	vr_view.scope_fingers_weapon = NONE;
	csmemset(&vr_view.scope_look, 0, sizeof(vr_view.scope_look));
	vr_view.driving = vr_view.ghost_driven = FALSE;
	vr_view.ghost_vehicle_index = NONE;
	vr_view.turret_held = 0;
	vr_view.wheel_valid = FALSE;
	vr_view.hands_steer = FALSE;
	vr_grips_kept(0);
	vr_view.held_aim.valid = 0;
	vr_view.seat_switch = FALSE;
	vr_view.view_switches = vr_input_view_switches();
	vr_view.seat_eye_valid = FALSE;
	vr_view.eye_crouch_tick = NONE;
	vr_view.bare = FALSE;
	vr_view.arms_mirrored = FALSE;
	vr_view.empty_count = 0;
	{
		float velocity[3], place[3];
		int hand, type;

		for (hand = 0; hand < VR_HAND_COUNT; hand++)
			vr_view.throws[hand] = vr_input_throw(hand, velocity, place, &type);
	}
	vr_view.rules = -1;
	vr_view.shoulder_unit = NONE;
	vr_view.places_unit = NONE;
	vr_view.held_weapon = NONE;
	vr_view.grab_reach[VR_HAND_LEFT] = vr_view.grab_reach[VR_HAND_RIGHT] = FALSE;
	vr_view.board_reach[VR_HAND_LEFT] = vr_view.board_reach[VR_HAND_RIGHT] = FALSE;
	vr_view.touch[VR_HAND_LEFT].kind = vr_view.touch[VR_HAND_RIGHT].kind = VR_TOUCH_NONE;
	vr_view.strike.kind = VR_TOUCH_NONE;
	vr_view.strikes = vr_input_strikes();
	vr_view.grab_target[VR_HAND_LEFT] = vr_view.grab_target[VR_HAND_RIGHT] = NONE;
	vr_view.pull_target[VR_HAND_LEFT] = vr_view.pull_target[VR_HAND_RIGHT] = NONE;
	vr_view.flight_weapon = NONE;
	vr_view.vignette_valid = FALSE;
	vr_view.cinematic = FALSE;
	vr_arms_reset();
	vr_magazine_reset();
	vr_dropped_reset();
	vr_grenades_reset();
	vr_catch_reset();
	vr_rest_reset();
	vr_death_reset();
	vr_melee_reset();
	vr_punch_reset();
	vr_sword_reset();
	vr_wind_reset();
	if (vr_active() && config_boolean("vr.wind"))
		vr_wind_make();
	vr_shield_felt_reset(&vr_view.shield_felt);
	vr_twirl_reset();
	vr_hook_reset();
	vr_board_reset();
	vr_solid_world_reset(vr_view.solid);
	vr_view.room = FALSE;
	vr_view.room_valid = FALSE;
	vr_view.room_anchor_valid = FALSE;
	/* (a new map's weapon types are others) */
	memset(vr_view.fits, 0, sizeof(vr_view.fits));
	vr_view.next_fit = 0;
	vr_render_pass = _vr_render_pass_none;
}

/* this frame's head and weapons, for the player's ears (vr_sound.c) */
void vr_view_sound(
	struct vr_sound_view *view)
{
	short local = 0, index;

	view->stereo = vr_view.stereo;
	view->unit_index = vr_view.unit_index;
	view->weapons[0].weapon_index = view->weapons[1].weapon_index = NONE;
	if (!vr_view.stereo)
		return;
	view->first_person = !vr_view.cinematic && (vr_render_on_foot() || vr_view.seat_view);
	matrix4x3_from_point_and_vectors(&view->head, &vr_view.head_camera.position, &vr_view.head_camera.forward,
		&vr_view.head_camera.up);
	view->body = vr_view.body_forward;
	for (index = 0; index < 2; index++)
	{
		struct render_camera drawn;

		view->hands[index] = vr_solid_camera(index, &vr_view.grips[index], &drawn)->position;
	}
	for (index = 0; index < 2; index++)
	{
		struct vr_sound_weapon *weapon = &view->weapons[index];
		struct render_camera const *camera = index ? &vr_view.other_camera : &vr_view.weapon_camera;

		if (index ? !vr_view.other_valid : !vr_view.weapon_in_hand || vr_view.bare)
			continue;
		weapon->weapon_index = index ? dual_wield_weapon(vr_view.unit_index) : vr_held_weapon();
		weapon->first_person = (short)(index ? local + FIRST_PERSON_WEAPON_OTHER_HAND : local);
		matrix4x3_from_point_and_vectors(&weapon->camera, &camera->position, &camera->forward, &camera->up);
		weapon->grip = view->hands[index ? !vr_view.main_hand : vr_view.main_hand];
		weapon->muzzle = index ? vr_view.other_muzzle : vr_view.muzzle;
		weapon->barrel = index ? vr_view.other_barrel : vr_view.barrel;
	}
	view->strikes = vr_view.strikes;
	view->strike = vr_view.strike.kind != VR_TOUCH_NONE;
	if (view->strike)
		vr_melee_place(&vr_view.strike, &view->strike_place);
	view->throws = vr_input_thrown(&view->throw_hand);
}

#endif

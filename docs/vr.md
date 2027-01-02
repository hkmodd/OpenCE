# VR

The desktop builds (Windows and Linux, OpenGL) can draw into a VR headset
through any OpenXR runtime that gives OpenGL images: SteamVR, Meta's PC
runtime and Monado. It is off by default (`display.vr`), and nothing changes
for a player who does not turn it on. How to use it is in "VR" in
`port/linux/README.md`; this document is how it is built, and what is still
to come.

Two VR conversions of the decompilation, both released under CC0, showed
that the game's side of it can be done, and much of the design comes from
them: [astromaddie/HaloCE-VR](https://github.com/astromaddie/HaloCE-VR)
(stereo windows in `main_game_render`, the gun at the controller, arm IK,
a picture-in-picture scope, the HUD on quad layers) and
[moistman42069/HaloCE-DecompRemix-VR-PC-Android](https://github.com/moistman42069/HaloCE-DecompRemix-VR-PC-Android)
(the hook points in `source/`, immersive cinematics, holsters, the
left-handed mirror of the buttons, a first network pose). None of their code
is taken as it is: what is used is rewritten to the project's rules and
tested, and each commit that uses it says where it comes from.

## Off costs nothing

- `display.vr` gates all of it. Off, the runtime is not loaded, nothing is
  allocated, and each frame tests one flag.
- The flat picture with it off is compared byte for byte with `main`'s on
  fixed scenes.
- `HALO_GLES` builds (Android, the web) compile none of it.

## The runtime

The builds are 32-bit, so they need the runtime's 32-bit library: Meta's
runtime has one, SteamVR has one, and Windows lists them in the registry's
32-bit view. The Khronos loader is C++, so the game loads the runtime itself,
as the OpenXR loader specification describes
(`port/linux/src/vr_openxr.c`): `XR_RUNTIME_JSON` or the active runtime's
manifest (`port/windows/src/win32_vr.c`, `port/linux/src/posix_vr.c`), its
`library_path`, then `xrNegotiateLoaderRuntimeInterface`. Only the Khronos
headers are vendored (`port/third_party/openxr`). API layers are not loaded.

An OpenGL image's rows are from the bottom, in OpenXR as in OpenGL, and
Meta's runtime shows them so. SteamVR's (2.18, 32-bit, a Rift) showed the
game upside down in the headset: it takes them from the top, as
Direct3D's. `vr.image_rows` (`"auto"`) writes every image the runtime is
given, the eyes', the panel's, the scope's, the reticle's and the beam's,
turned over for a runtime named SteamVR; `"top"` or `"bottom"` choose.

The session draws on the game's own context with `XR_KHR_opengl_enable`
(WGL; GLX, or EGL with `XR_MNDX_egl_enable`). Windows Mixed Reality's
runtime gives Direct3D images only; it could be served later with `XR_KHR_D3D11_enable` and `WGL_NV_DX_interop2`.

Two extensions are used where the runtime lists them, and nothing changes
where it does not:

- `XR_KHR_visibility_mask` (`vr.visibility_mask`): each eye's picture starts
  with the triangles its lens hides, black and at the nearest depth, right
  after the depth is cleared (`D3DDevice_Clear`, `vr_hidden_draw`), so nothing
  behind them is shaded. A clear of the depth later in the picture, the fog's,
  gives that part of the saving back and changes nothing else. A mask with an
  index out of range or a value that is not finite is not drawn.
- `XR_FB_display_refresh_rate` (`vr.refresh_rate`): the rates the headset has
  go in the log, and the nearest to the setting is asked for at the session's
  start and whenever it changes. It is a request; the runtime's event says what
  came of it. A headset with one rate, as the Rift CV1, does not list others.

`vr.resolution_scale` applies at once: between frames, the eyes' new images
are made before the old ones are let go, so a runtime that cannot make them
leaves the game as it was, and the game's targets follow at their next look at
the size (`halo_screen_commit`).

## The world's size

What sets the size the world is seen at, each measured or derived:

- A world unit is 10 feet, 3.048 m (`VR_UNITS_PER_METRE` 0.328): the
  Master Chief, 2.08 m tall in armour, has his eyes at 0.62 units (1.893 m
  over the ground, measured in Blood Gulch). LivingFray's HaloCEVR and
  astromaddie's port take the same unit.
- The eyes are the runtime's, apart by its IPD in those units: the stereo
  gives distances and sizes in metres.
- Each eye's projection is its own off-centre field, the runtime's angles:
  `render_camera_build_frustum` with a 90-degree field and bounds of the
  angles' tangents (`vr_fov_bounds`) scales x by 2 / (tan right - tan
  left) and y by 2 / (tan up - tan down), the OpenXR projection.
  `display.fov` is not applied to the eyes.
- The eyes' height (`vr.eye_height`). "chief", the default: the Chief's
  1.89 m, with the head at its standing height, and lower or higher by as
  much as the head is below or above that; a crouch of
  the button lowers them to the game's crouching camera, and a real crouch
  and the button's do not add up (the lower of the two). A real crouch
  alone lowers them by the head and nothing else, down and up
  (`vr_crouch.c`, below). The player is the
  cyborg: their eyes over its legs and between its shoulders, as tall as
  it (at a player's own height, the legs drawn under them put the eyes at
  the cyborg's chest). "player" puts them at the player's height over the
  floor, the runtime's STAGE space; the game's crouch lowers them in
  proportion (its crouching camera is 57% of its standing one), less what
  the head has gone down already (checked in a simulated game: 1.632,
  0.922, 0.922 and, the head 0.9 m down, 0.732 m). On foot the body
  follows the head across the room, not up and down. The standing height is
  the head's as the runtime last recentred; a higher one is taken once the
  head has kept to it (3 s, eased; 15 cm higher, a seated player got up,
  0.5 s and a blink), so that a jump or a stretch raises the eyes and
  leaves them where they were.
- The world's size (`vr.world_scale`, 0.75 to 1.5). The runtime measures the
  head and the hands in the player's metres, the game its models in world
  units: 0.328 of them a metre. `vr_player_metre` is that over the setting,
  for whatever goes between the room and the world (`vr_pose_view`, so the
  eyes' distance too; the walk, the reaches, the hands on a wheel). What is
  measured on a model (a weapon's grip and muzzle, a wheel's rim, a Ghost's
  sticks, the arms) keeps `VR_UNITS_PER_METRE` and is multiplied by
  `vr_world_scale` where it meets a hand. At 1 both are the same number.
- The legs (`display.first_person_legs`) are drawn under the head, facing
  as the body the arms hang from does (`first_person_legs.c`,
  `vr_render_legs`): not set back from the eye, which looks about on its
  own. In the headset the body keeps its spine and collarbones (the
  torso, seen looking down) and folds its head, neck and arms into the
  joint each hangs from. The base of its neck goes 25 cm behind the eyes
  (the armour's chest stands out past a chest: looking down, the eyes
  look past it at the feet) and 22 cm below them, the back upright under
  it, the knees bent as the head's height asks and the feet on the ground
  where the game's animation has them (`network_vr_body_own_legs`): at any
  height of the head the eyes are never inside the chest, and a lean moves
  the chest and not the feet. No lid over the waist hides the floor. Without
  tracked hands the body is the game's pose, grown or shrunk from the feet
  (0.7 to 1.3 times) to put its neck there. A stand's stance has a rifle's,
  the hips and the shoulders about 30 degrees to the right of where the unit
  faces, its left foot ahead: the legs are turned by as much as the line
  between the thighs is from square, found over 0.4 s so that a stride's
  sway of the hips is none, and the body looked down at faces ahead.
- A headset's players' legs keep the pace of the ground
  (`port/linux/game/vr_gait.c`), looking down at them, in the shadow and on
  the body the others see. The game's animations go on a frame a tick
  whatever the body covers, as a pad's full stick does: at half a stick the
  foot on the ground slid 45 cm a step, 22 to a side, 36 back on a diagonal,
  17 in the run by the arms. The cycle goes on instead by the ground the
  unit really covered in the tick (so a wall, a slope, a deck under it and
  the run's pace all count, for the others' units too). Slower than the
  animation the steps are also shorter, each foot nearer the body along the
  way it goes, never the bones; under 2.0 to 2.4 m/s the legs take the
  graph's walk (the "alert" seat's, 1.4 m/s) in the run's stead, backwards
  too; and they turn under the body to the way it goes, with the nearest of
  the game's four directions. No animation's foot goes back under the body
  quite as fast as the body goes on, though, and as it comes down and rolls
  onto its ball it was still drawn over the ground, 13 to 16 cm a step at a
  walk. So the end of the sole that bears, the heel and then the ball, is held
  where it came down (`port/linux/game/vr_feet.c`), and the foot is given back
  to its animation in the air, over a twelfth of a second. As drawn, its leg's
  reach counted, it slides 2 to 3 cm a step ahead, back and on a diagonal at 0.8 to
  1.7 m/s, 6 (from 16) at 1.5 to a side, and 5 (from 8) in the run. A foot's
  fall is the cycle's: it is heard once, whatever
  frames a tick goes over. Stunned, in the air, seated and turning on the
  spot the legs are the game's, as a pad's player's always are.
- The player's own body (`port/linux/game/vr_body.c`, posed for
  `network_vr_body.c`) is theirs in every place it is drawn that they do not
  see from inside it: their shadow, of every kind, and a mirror. The game's
  pose has one hand aim and the other hold, the head look where the gun
  points and both hands before the chest. In its stead, each frame: the head
  under the eyes, turned as the headset is; the chest facing the way the
  body faces, the back straight between the neck and the hips; the hips
  half as far to a side as the neck and, as the neck comes down, back and
  down, so that a nod bends nothing, a bow the back and a crouch the knees;
  the feet where the game's animation puts them; each arm from its shoulder
  to its controller, with the arm's own bones' lengths, the elbow down, out
  and back, the forearm taking half of the wrist's turn. The hand's marker,
  which a weapon is held at, is at the controller's grip and along where it
  points (0.0 mm and 0 degrees off within the arm's reach; a hand further is
  reached for, the shoulder 9 cm after it), so the weapon is in the hand
  that holds it, along its barrel, and the other hand's weapon in its own
  (from its own root, not from the game's left hand, which goes to the
  weapon in hand once the other has followed it: `dual_wield_origin`).
  Hands bare hold nothing: the weapon the game still has in them is not
  drawn, nor its glow (a plasma pistol's hung in the air), and the unit
  stands, walks and crouches with the game's own unarmed animations (the
  cyborg has them in every map read) until a hand takes a weapon again.
  The body is as tall as its player (`vr.eye_height` "player": their
  standing height over 1.89 m, 0.7 to 1.3 times). Seated, dead or in a
  cinematic it is the game's. The hit boxes are the game's always. The
  weapons at the shoulders are drawn on nobody.

## A frame

- `xrWaitFrame` at the top of the main loop paces the game in place of the
  window's vsync; the eyes and the head are located at the frame's predicted
  display time. The game's ticks stay at 30 a second, and each frame is
  blended between them, as `display.interpolation` does.
- `main_game_render`'s player window becomes the left eye's, the right
  eye's and the HUD's windows (`port/linux/game/vr_view.c`). Each eye's
  camera is the game's camera as the game made it (in a vehicle, in a
  script), with the head put on it last: its offset from where the body
  stands in the room, stopped short of walls, the eye's own offset and the
  head's orientation, roll included. Its frustum is the eye's off-centre
  field, which `render_camera_build_frustum` takes as it is. The heading
  (the yaw LOCAL's forward has in the world) is the aiming player's; with
  no player aiming (the main menu's scene) it is the game camera's less
  the head's yaw as the view began, so that the head turns about the
  scene.
- The button bound to `recentre` (`vr_recentre`) places LOCAL anew between
  two frames, before anything of the next is located: a second LOCAL space
  whose origin is the head's place and yaw in the runtime's, so the floor
  is measured again and everything that follows the runtime's own recentre
  (`recentres`) follows this one. The runtime's own takes its place. On foot
  the heading is then set for the head to look where it looked
  (`looked_yaw`), after either; and the hands' places before are forgotten,
  so that no hand seems to have punched, thrown or flicked.
- Dead, the eyes stay where the player fell (`vr_death.c`): 1.5 m behind the
  place and 30 cm over it, or as near as the walls let them, after a blink,
  so that the body goes down in front of them. The game's own camera flies
  back from the body for three seconds, by up to 18 m, which nobody in a
  headset asked for. A teammate watched afterwards (co-op) is followed from
  3 m behind, from one side of the world: their turns do not swing the eyes
  round them.
- Smoke, explosions, sparks and the other flat pictures of the world stand
  upright and face the eye (`vr_upright_axes`). The game lays them along the
  view's own axes, so they tilted with the player's head and turned as it
  looked around. One whose picture is turned to an axis measured on the
  view, and those of the first-person weapon, are as they were, and so is
  the game on a display.
- The modern shadows (`display.modern_shadows`): a lamp's map is the lamp's
  view, the same from either eye, so the right eye takes the maps the left
  one had drawn (`eye_map_again`, `modern_shadows.c`), unless the lamp, its
  reach or the need of a copy without the weapon differ. The soft filter is
  the fast one in the headset whatever the display's is
  (`vr.soft_shadow_filter`). Measured on a GeForce RTX 4080, each eye
  1660x1980 with MSAA 4x, on the heaviest 18 seconds of a recorded evening
  of The Silent Cartographer: with neither, a third of the frames took over
  the 11.1 ms that 90 Hz gives them; with both, 0.2%. The sun's maps are
  still made for each eye, most of them kept from the one before.
- Room scale (`vr.roomscale`, `vr_room_follow`): the body's place in the
  room is set under the head as the player stands up, sits, dies or a
  cinematic's shot begins. On foot, with the off stick still, the unit
  walks after the head (`vr_input.c` pushes the stick toward it, in the
  head's axes, from 10 cm until 3 cm), and the game's camera's moves while
  it walks and coasts carry the body along, so the room stays still around
  the head: the unit's own physics keeps it out of walls and the network
  sees only its input. The game's stick reads nothing up to 27% along each
  axis, so that push starts past that, as slowly as the distance asks. The
  stick's own moves are no such moves: while it is pushed, and for 0.3 s
  after, as the unit comes to rest (`VR_ROOM_SETTLE`), the unit does not walk
  after the head and the camera carries no body along. (A push just after a
  step used to carry it, a metre's worth, and at the release the unit walked
  that back.) Nor are the grappling hook's, a vehicle's the player stands on,
  or a flight begun by the stick, which waits for the ground. And whatever
  moves the unit while it walks, the body takes only what brings it under the
  head (`vr_room_walked`): it is never further from the head than it was. (It
  took all: a player who leant 15 cm as the hook pulled them ten metres had
  their body ten metres off, saw it beside them, and walked by themselves till
  the headset's view was reset.) Moved by the stick, the hook or a flight the
  body comes under the head too, by 3% of the way (`vr_room_slip`): a player
  shifts in the room as they push the stick, and in three hours of play the
  body was more than 10 cm beside them for 20% of the time it was pushed, now
  0.2%. The head reaches 60 cm from the body on foot (the unit held
  back, or the stick moving it), 35 cm in a seat (a lean), and anywhere in the
  menus, cinematics and while dead.
- The computer's window shows what both eyes see, as one picture
  (`vr.window_view`; `vr_window.c`, `vr_window_gl.c`), cut to its shape. Each
  eye sees further on its own side (a Rift's 43.7 degrees there, 35.4 on the
  other). The picture is one eye's, the one on the weapon's side, and past its
  edge the other's, each pixel put where the first eye would have seen it: the
  eyes are 6 to 7 cm apart, and a hand at half a metre is 7 degrees further
  aside to one than to the other. How far off a pixel is comes from that eye's
  depth, kept with its picture; the hands and the weapon are drawn in a
  projection of their own, and are known by the stencil. What the lens hides of
  the first eye's picture is taken from the other as well.
- Over it is what the runtime lays over the eyes, in the same order and at the
  same places: the visor, a menu's panel and beam, the crosshairs, a scope
  (`vr.window_hud`). The images are the runtime's once released, so each is
  copied first. The comfort vignette and the still edges are the headset's alone.
- With `vr.window_steady`, for a video, the window shows what a camera sees
  that follows the head's turn smoothly, its horizon level: it shows three
  quarters of the view, and the rest is its room. Half a degree of tremor at
  5 Hz moves it less than a twentieth of one; a turn of 180 degrees a second
  leaves it behind until the picture's edge brings it along, so that no edge
  is ever seen. `tools/harness/tests/test_vr_window.py`.
- The comfort vignette (`vr.vignette`, `vr_comfort`): each frame the
  world's place of LOCAL's origin (the head's place less the head's own
  offset in the room) and the heading are compared with the last frame's:
  their speed (against 3 m/s) and turn (against 1.5 radians a second)
  close it, in 0.1 s, and it opens in 0.3 s. A move past 1 m or a turn past
  0.35 radians in a frame (a teleport, a snap turn) is not counted, and
  none is drawn in a cinematic. `vr_resolve_eye` darkens each eye's image
  after the copy, in the eye's own field: the clear part is a cone about
  the eye's axis, from 85 degrees to 35, the dark 20 degrees beyond.
- The still edges (`vr.still_edges`, `vr_still.c`) are the comfort without
  the dark: past the same kind of clear field (70 degrees about the eye's
  axis to 30, moved up to 17 degrees toward a turn), an eye shows the world
  from a rest frame, one that stands still in the player's room. Every 0.3 s
  each eye's picture is kept, at half its size each way, with the eye's turn;
  at the edges a pixel looks up where its ray was in the two last kept, and
  the older fades into the newer over the 0.3 s, by a grain of pixels and
  not by mixing. A turn of the head moves them as the world would move; the
  game's own motion does so only by those steps. With `vr.still_change` "quick" the
  fade takes 0.1 s and the older picture is looked up turned by what the
  game turned between the two: a smooth turn steps, never seen double. The rest frame that moves by steps, the
  steps' fade, the grain and the 17 degrees are Nie and others' ("Peripheral
  Teleportation", IEEE VR 2025: less discomfort than with a black vignette
  or with nothing, 90 people); they draw the world twice more, from where the
  player will be, with a step of 1 s. The pictures kept in place of the
  second drawing (so the edges are 0.3 s late), the shorter step and what
  follows are this port's, not studied: what is nearer than 1.3 m, by the
  eye's own depth, is left out of the pictures and is drawn as always, so
  that hands, weapon and cockpit never lag or double. (The game draws the hands
  and the weapon in a projection of their own, whose depths read as five times
  the distance: they are known by the stencil bit that keeps the world off
  them, `vr_mark_near`.) A cut (a snap turn, a
  teleport, a blink) lets go of what was kept. At rest there is no pass at
  all.
- What moves once a frame (the sky's animation, weather, glows, the
  first-person weapon's pose) moves in the left eye only.
- The HUD is drawn alone over a clear ground and shown on a quad layer held
  before the head. With `vr.hud = "helmet"` it is drawn in two passes: its
  fixed pieces (`vr_render_hud_fixed`, `hud.c`), then what has its place by
  the world and the messages (`vr_render_hud_marks`). The first picture is
  cut into three columns of two rows, and `vr_visor.c` places each by its
  corner: out to `vr.hud_spread` degrees, facing the eyes, its lines tilted
  as a curved glass's. With a weapon in each hand the left hand's ammunition
  is at the top left, where one weapon's is, and the right hand's at the
  bottom right (`hud_corner.c` moves the whole group its tag lays out). A
  shader draws them into one image, a second quad
  layer. While a menu is up its picture is a quad held in the
  room instead, where the head faced as the menu came up; the main menu's
  scene is seen in stereo behind it. Cinematics can be
  shown on a quad held in the room (`vr.cinematics`). While a level
  loads a ring hangs far off in space, and is built as the level is read
  (`vr_loading.c`, `vr.loading`): the band's drawing begins the headset's
  frames then (`vr_loading_at`), as the main loop is not there to. The
  window shows the eyes' picture.

## The controllers

- `vr_openxr.c` makes one action set: each hand's grip and aim poses,
  trigger, grip, stick, stick click, two face buttons, menu and vibration,
  with suggested bindings for the Touch, Index, Vive, Windows Mixed Reality
  and simple controllers. They are read each frame for its display time,
  only while the session is focused, the trigger and grip with hysteresis.
  A trackpad's click is the upper face button at its top, the lower at its
  bottom, and between them the stick's click on a Vive's, the lower button
  on a Windows Mixed Reality's (`vr_trackpad_button`); not tried on either.
- `vr_input.c` turns them into the first Xbox controller's state, so the
  game, the menus and the player's button preset take them as a pad's: a
  layout of the VR conversions' (the table in the README), each button of
  the aiming (main) hand and the other (off) bound to an action
  (`vr.bindings` binds them otherwise, to `talk` too, the microphone), the
  action pressing the standard preset's button for it. The sticks and the
  face buttons are each
  controller's, by `vr.left_handed`'s layout (the sticks and their clicks by
  `vr.move_stick`). On foot the push goes where `vr.move_toward` says
  (`vr_move_turn`): the head's way, the walk's own way (`"path"`,
  `vr_move_path`: the head within 15 degrees steers it, turned further it
  looks aside and the way stays, for 2 seconds; then the way comes along, at
  90 degrees a second; a new push goes where the head faces, and a snap turn
  turns the way with the world), the way the hand on the stick points
  (as it last pointed while it hangs or stands within 17 degrees of the
  upright), or the weapon's, which is the game's own; the walk after the
  head, below, is always the head's. The trigger and the grip are
  the weapon's hand's or the other's, so a weapon passed to the other
  hand fires from it and nothing else moves. With the gestures (a strike,
  below, none while a grenade is held or for half a second after; the off grip
  at the visor's front; the head lowered) as presses of the same
  buttons. The off trigger pressed at the helmet and held is push to talk
  (`audio.voice_chat`), no grenade; pressed away from the helmet and
  carried there, it stays the grenade's. The main grip pressed at a shoulder (along the head's yaw, 8
  to 50 cm to its side, 30 cm under to 30 cm over the eyes, 12 cm before
  to 50 cm behind them: by the ear and back over the shoulder, where a
  player's hand let go putting a weapon over the shoulder in a headset;
  not before the chest, nor before the face) is the shoulder's
  (`vr_view.c`'s `vr_shoulders`): each keeps a slot of the inventory (at
  first the main hand's side the first, the other the second); the weapon
  held is put away if it is the one kept there (the hands bare: the
  first-person weapon is not drawn, the arms are, the weapon's hand's
  fingers its controller's; the trigger and the zoom press nothing), else
  the one kept there is drawn (`player_control_set_desired_weapon`, as a
  switch of the player's own, which the action sends), the one held going
  to the other shoulder. Nothing else changes: the game's player holds its
  weapon, as the other machines see it. Either grip pressed with a weapon
  on the ground (no one holds it) within 25 cm of it, along its length
  (its origin, about its grip, through its middle and as far again: its
  bounding sphere is far wider; a hand that holds no weapon feels a light
  pulse, 0.02 s, as one comes within it), holds the action
  (0.6 s at most, as long as the grip and the weapon stay), which takes a
  weapon as the game takes it; one that comes to the player within a
  second goes to that hand (the hands swap if it was the off hand's). The off grip pressed at the
  main hand takes the weapon there; if within 1.5 s the hands are 25 cm
  apart, the main hand having moved more, the weapon changes hands until
  `vr.left_handed` is changed (a hand-over, after astromaddie's gesture;
  the buttons stay);
  hands that stay together hold it with both (below) until that grip lets
  go. With `vr.hands` `"physical"` (and the
  gestures) the hands hold as hands do (`vr_physical_hands`): the main hand
  holds the weapon while its grip is held (a weapon that comes otherwise, at
  a new life or a switch, until the grip is pressed and let go; with
  `vr.grip_toggle` a press holds, another lets go). Let go with the other
  hand holding it too (`vr_two_hands`), the hands swap; else the weapon is
  let go at the shoulder there (kept there, the one kept there going to the
  other shoulder) or at none (back at its own), and the hands are bare. An
  empty hand's grip pressed at a shoulder keeping a weapon not in the hand
  draws it, into that hand; at the visor it is the flashlight; at a weapon
  on the ground it takes it. The triggers are bound by what the hand holds:
  the main hand's fires while it holds the weapon, an empty hand's is the
  grenade's button; the main
  grip binds nothing, and a swing of the off hand strikes too while it is
  empty. vr_view.c is told what a grip did at a shoulder (pressed, drew, or
  let go) and keeps the slots as above. The grenade's button held takes a
  grenade (`vr.throw_gesture`), if the player has one, and so does an empty
  hand's grip at the chest (below): it is seen in the
  palm, the fingers about it (`vr_grenades.c`). Let go in a throw,
  by a VR server's rules and in a game of one machine it leaves the hand that
  tick (`unit_throw_grenade_by_hand`), with none of the game's animation: that
  takes a third of a second to let go of the grenade and more than a second
  till the weapon in the other hand may fire, which here goes on as it was. On
  another server it presses the button a tenth of a second, the game's throw.
  Let go otherwise it throws nothing, and the grenade is kept. A throw is the
  hand's smoothed speed at 1.8 m/s, its fastest of the last moments,
  falling by 8 m/s a second (a hand slows to let go, and the tracking may
  lose it in the swing), counted only once the hand is 10 cm from where the
  swing began or the grenade was taken: a button clicked in a moving hand
  throws nothing. Steeply downward it takes 3.5 m/s: an arm lowered is not
  a throw. With both hands on the weapon there is no hand to throw with:
  the button throws as it is pressed, the game's throw, where the weapon
  points (in a vehicle's seat the button is held as a pad's: the seat's
  secondary trigger). The throw keeps the hand's smoothed velocity
  at its fastest and where the hand let go; `vr_view.c` gives them, in
  the world's axes, to `network_vr_throw` (a VR server's client sends
  them to the host, distributed message 118, reliably, which tells the
  other machines by message 120; each throws the grenade in its own game at
  the unit's next update), and it leaves from the hand,
  unless a wall is between the hand and the eyes, the way the hand threw
  it: a firm throw (the hand at 4 m/s) as fast as the game's own throw
  (30 m/s by the world's metres, which no hand throws), a softer or a
  harder one in proportion, up to 1.25 times the game's; a grenade the hand
  only lets fall (under 1.6 m/s) falls as the hand moved
  (`network_vr_grenade_throw`). Two may leave in one tick, one from each hand;
  a third waits 8 ticks, and the count each machine keeps never goes below
  none. The hands' speeds start again after the menus,
  so a hand moved there neither strikes nor throws. The game's motors are felt in the hands:
  the weapon's hand feels both, the other the left (the heavy one: hits,
  blasts) and, while it holds the weapon too, the right (the shots). The menu button is Start, or Back held a
  second. It is a function of the frame and its own state, tested in the
  harness (`tools/harness/tests/test_vr_input.py`). Rebinding is the
  setting's, not the runtime's: actions bound by each runtime's own tool
  (SteamVR's has one, Oculus's none) would not follow a swap of hands.
- The main hand's stick turns the heading by snaps or smoothly (`vr.turning`); it never
  reaches the game's right stick.
- A real crouch (`vr.gestures`, `vr_crouch.c`). The unit has two heights,
  the player any: with the head 30 cm under standing (55 on a server with no VR
  rules, or the eyes would see over what hides the unit) the unit crouches, as by
  the button, and until it is told to stand again it stays crouched. The eyes
  are the head's own at every frame (`vr_crouch_share`: the unit's crouch
  lowers them only where the button made it). They were the lower of the
  head's and of the crouching camera's, which is 82 cm down: in a player's
  own crouches, 64 to 91 cm deep and up again in 0.6 to 1 s, played over in the
  simulator, they were up to 65 cm under the head on its way up. The
  unit stands as soon as the game lets it: it takes two ticks to hear of it and
  six to do it, so it is told when the head, rising at 0.6 m/s or more, will be
  over the crouch in 0.25 s (0.2 s sooner than when it was; in 52 minutes
  of play no crouch ended that way that did not end). Where a low ceiling
  keeps the unit crouched the eyes stop under the ceiling (`vr_head_offset`,
  from the game's own camera up, then to the side). `tools/harness/tests/`
  `test_vr_crouch.py`, `test_vr_eyes.py`.
- A real jump is the game's (`vr.jump_gesture`, `vr_jump.c`): the jump
  button pressed a tenth of a second, so on any server, and the game's own
  jump, since the levels are built on its height; the head's real rise adds
  to it one to one. It is told from the push, before the feet leave the
  floor, as the Chief takes up to two ticks to leave it: the head's height
  over standing and its speed (over 40 ms, 0.8 m/s at least) give the top it
  would reach if the legs pushed no more, h + v^2 / 2g. Over 12 cm it is a
  jump, from standing or a crouch. After a quick dip (8 to 30 cm, back within
  0.7 s) reaching standing is enough: the small jump of who has a low
  ceiling. Standing up ends at the standing height, slowed by the legs, and
  is neither. The height is the neck's, so that a nod is no dip. The landing
  gives the knees too: the next dip counts once the head has been calm. The
  numbers come from made-up paths (`tools/harness/tests/vr_jump.c`), not yet
  from a player's.
- The walk goes where the player looks (or as `vr.move_toward` says), as
  far as the stick is pushed, whatever the weapon does. The body faces where
  the weapon points, so the push is turned by the angle between them, and
  three things bent it: the game's dead zone, taken from each part of the
  turned push (now taken from the stick, then turned:
  `vr_push_past_dead_range`); the turn being the frame before's
  (`vr_player_control_throttle` finishes it with the frame's own); and the
  body's 2.7 world units a second ahead against 2.4 to the side (the push's
  parts are weighed so that the way is right, and it is no longer). In the
  simulator, walking with the weapon swinging 25 degrees to each side three
  times in two seconds, the body swayed 46 cm; it now sways under 1.
- The run by the arms (`vr.run_gesture`, `vr_run.c`; off by default). The
  stick gives the way and the game's own run; the swing of the free hand (up
  and down, its way ahead counting half) or, with both hands on the weapon,
  of the weapon to the side, adds up to 32% at once (3.56 world units a
  second, 39 km/h) and, after 0.8 s of it, up to 86% in 2.5 s more (55 km/h),
  evenly; let go, that goes in 1.2 s. Two
  half swings of 14 cm (10 to the side) and 0.14 to 0.6 s in a row begin it;
  no turn for 1.6 half swings ends it; its pace gives the speed, all of it at
  2.8 steps a second. A shot, a grenade in the hand, a reload, a crouch or
  the zoom end it. While it lasts a hand strikes from 3.5 m/s only, the whip
  does not reload and a dip of the knees does not jump. The body keeps the
  speed it left the ground with (`network_vr_player_run`,
  `biped_update_moving`). In a game with no network, and by a VR server's
  rules: the pose says how much of the run there is (VR revision 13), the
  host's and the others' copies of the player go as fast, and none faster
  than the 86% (revision 15; 32% before), whatever the pose says. On another server the player goes at
  the game's speed.
- The wind of the player's own speed (`vr.wind`, `port/linux/src/vr_wind.c`):
  a rumble and, over it, a hiss, made here and played beside the game's
  channels (`vr_wind_sound.c`), from 9 m/s, over the game's own run, to 28:
  the run's sprint, the hook, a long fall. None in a seat, a film or a pause.
  It tells of speed to the ears; more going by at the eyes' edges would too,
  and makes a seated head sick.
- The armour's display (`vr.wrist`, off; `vr_wrist.c`, `vr_wrist_view.c`,
  `vr_wrist_gl.c`). The HUD is the helmet's; with `"helmet"`, that off, the inside of the
  left forearm turned to the eyes (the palm within 44 degrees of them: the
  controller tells the palm, and no one the elbow), nearer than 75 cm and
  looked at for 0.12 s, shows a sheet of light 12 cm wide over the wrist: the
  shield (and the overshield), the health, the grenades, the weapon's rounds
  and the time of day. It hangs over the arm, turned to the eyes, drawn at the hands' depths, and
  has no words.
- A live grenade caught and thrown back (`vr.catch`, `port/linux/src/vr_catch.c`,
  `port/linux/game/vr_catch_live.c`). An empty hand catches what its grip
  closes on, or closed on 0.25 s before it came: a grenade within 24 cm of the
  palm, or 32 of the way it flies, from a tick ago to a tick and a half ahead.
  It is the game's own projectile, at rest in the hand and drawn there at the
  headset's rate; its fuse runs, felt as a beat that hurries, with 1.5 s of it
  left at the least when it is caught and 0.8 when it is thrown. The hand that opens throws it as it
  would the player's own, and it is then the player's for who it hurts. A plasma
  grenade that has stuck stays. In a game with no network: each machine moves
  its own copy of a grenade.
- The shield in the hands (`vr.shield_felt`, `port/linux/src/vr_shield_felt.c`):
  a low blow as it breaks, a beat a second while it is down, ten shivers a
  second that grow as it comes back, a tick when it is whole, and the same on
  to the overshield's. Eyes that aim do not see its bar.
- The grenades on the chest (`vr_pouch.c`, `vr_grenades.c`). They hang on the
  breastplate, two to a side at most, as many as the player has of the kind
  chosen, or of the other when there are none of it: the count is seen
  there. An empty hand that closes its grip at its own side of the chest takes
  one, the left hand at the left, the right one at the right, each its own: two
  at once, one in each hand, with no weapon out; with a weapon, the free hand.
  The place is 5 to 27 cm to the side of the neck, 15 to 42 cm under it and to
  21 cm before it, from the head: in the 187 minutes of a player's evening it
  was found by, five of his 1,658 grips closed there
  (a magazine is taken 47 to 66 cm below the neck, the weapon's fore-end and
  the hook's aim are 20 cm ahead of it at least, the shoulders are over it).
  A light touch is felt as an empty hand comes to it slowly. The grenade is
  then a thing the hand holds by its grip: opened in a swing it is thrown with
  that hand's own velocity, opened at the chest or with no swing it goes back
  there, seen on its way; the other hand's grip on it takes it over. The
  trigger of the hand that holds it makes it live (its light, a pulse), and
  again safe: a live one falls from a hand that only opens. The hand has to be
  turned to the chest, or across or up: one that points ahead (within 53 degrees
  of where the head faces) is a fist, and takes none. In five evenings 33 grips
  closed there, 32 of them to punch or to shoot the hook from a bent elbow, and
  their triggers then made those grenades live. The quick throw: the trigger of an
  empty hand raised beside the face (8 to 50 cm out, from 25 under the eyes to 40
  over them, no more than 25 before them) has one in it, from the chest in a tenth
  of a second; anywhere else that trigger takes none, nor does it throw while that
  hand steadies the weapon. In a network game with push to talk, the trigger within
  25 cm of the eyes is the microphone's. A fist is not a grenade: the trigger of a hand whose grip is closed
  takes none, and one taken goes back if the grip closes within 0.15 s of the
  trigger. A hand at a reload, on the weapon, with a magazine, the hook or
  the helmet takes none. On another's server one at a time is held, and
  the game throws it, as before.
- The helmet (`vr.helmet`; `vr_helmet.c`, `vr_helmet_view.c`). With both hands
  empty, both grips closed at the sides of the head within 0.35 s of each
  other and lifted 9 cm from it: the helmet is off, in the hands. The visor's
  HUD, its crosshairs and marks go dark with it in a quarter of a second (the
  pause menu stays). It is the biped's own model's, the part on its head's
  node, drawn in the armour's colour with its visor; the shell has no inside, so its
  back faces are drawn first, black. It is held where the hands took it:
  by both, or one, and given from one to the other. Over the head
  again, upright and facing ahead, it is on, and the HUD starts a
  quarter of a second later. Let go at a hip it hangs there, on the body, the
  HUD still dark, until a hand takes it while no weapon is out (weapons kept
  at the hips leave no room for it); let go anywhere else it goes back on by
  itself. A seat, a death, a scene, a new level, the setting: on at once. So
  nothing leaves a player without his HUD but his own hands. A lone grip there waits
  0.35 s for the other and is then the press it was. Played over the same
  evening's 973,807 frames as if no weapon were ever in his hands, it never
  came off: he settled the headset with both hands more than 25
  times, but never with the grips closed. The body's shadow has a head of a
  man's size while it is off (the model has none under it). Only the player
  sees it off. A model that is not the cyborg's has no helmet to take.
- The grappling hook (`vr.hook`; off by default). A hand that holds nothing,
  closed for 0.08 s, aims it; its trigger then is the hook's
  (`vr_hook_hand.c`), and the open hand's is the grenade's as before. What
  else a closed hand takes comes first, in `vr_hooking` (`vr_input.c`): the
  weapon in the other hand by any part of it, a weapon in reach or pointed at
  on the ground (the pull; the grip is that one's until it opens), a
  shoulder's, a vehicle, a magazine, the helmet. Only the hand's opening lets
  go. `vr_hook.c` finds what the claw bites (the level but for the sky, an
  object's node, or an item within 2.6 degrees of the line) and follows it;
  three calls in `bipeds.c` put the rope in the player's own movement. The
  rope (`vr_rope.c`, no game in it) is a pendulum whose speed comes from its
  height: at 30 ticks a second a body that is only held back at the rope's
  length loses a fifth of its swing in six seconds, this one 0.5% (14 m of
  rope, in the game). Drawn in, a body gains 47 m/s a second up to 22 m/s,
  its weight borne by the launcher, and stops 1.5 m before the anchor; one that
  already flies along the rope is not held back to that, but drawn 4 m/s faster
  than it came, and on a rope it never goes faster than 30 m/s. Where the
  anchor is under an edge
  (to 4 m over it, 2.2 m in) with room to stand, the player goes over it in
  one curve. In the air after it, the stick adds speed up to the run's,
  takes none away, and turns a free flight toward itself by up to 20 m/s a
  second, its speed kept. A shot fired while the last one's claw comes back
  (0.18 s) goes when it is there. Loose rope is taken in at 4 m/s, so that flying past the
  anchor ends in a swing and not in a fall. A tick that would cross the level
  ends where it began, and going back to a checkpoint lets go.
  A foe it bites comes by its weight, as its tag has it (the acceleration
  scale; `vr_flung_share`, `vr_flung.c`): a grunt, a jackal, a marine or an
  infected flies to the player, who stays where they stand, at 16 m/s to 1.5 m
  from their chest; an Elite comes half of the way and the player the other
  half; a Hunter and a vehicle hold, and the player goes to them. (Ten metres,
  in the game: the grunt is there in 0.7 s; the player and the Elite meet in
  0.5.) Another player, whoever sits, and the dead are as before.
  The green mark of what the claw would bite shows while the closed hand aims:
  ahead of the body, still, for a moment, and with no foe in a fist's reach. A
  fist that runs or fights shows none.
  The claw reaches 50 m (an item 25 m, or what lies about the ground aimed at
  from afar would come instead), and a rope gets no longer than 60 m.
  With the stick pushed on, a claw in the ground ahead slings (`vr_sling.c`, no
  game in it): the player is drawn along that ground, their feet just off it,
  then up and past the claw, which lets go; from standing, a throw of 24 m
  leaves them at 21.6 m/s, and they come down 48 m on. It stops them on the
  ground at the claw, as it always did, with the stick let go of or pulled
  back, from steeper than 33 degrees over it, with a wall within 8 m behind it,
  or on top of a thing that moves.
  A jump, by the legs or the button, keeps the speed: as the rope draws (that
  lets go; under 13 m/s it is a hop, and the rope stays), for 14 ticks after a
  rope is let go of, on the way over a ledge once the feet are over it, from 9
  ticks before the feet touch the ground, and while they slide. The first after
  a hook adds 2 m/s, up to 30, and each one more with no hook between costs a
  tenth. From the ground it is the game's own jump, made without its six
  ticks of rest; in the air it adds the game's jump to the speed up, to a
  quarter over that at most. With no jump, a landing faster than 9 m/s slides:
  the legs hold 5 m/s a second for 7 ticks, then more and more, up to the
  game's own 29 after 7 others; from 22 m/s, 13 m in a second. The stick pulled
  back, they hold at once. A jump with no hook before it is the game's, to the last bit.
  The rope bends round the corners of the level and of what stands in it
  (`vr_rope_bend.c`, no game in it): when a tick's movement puts one between
  the body and what it hangs from, the corner is found between the last clear
  way and this one, and the rope lies 3 cm off it, up to twenty corners (a turn
  round a boulder of many faces). A tick is swept in steps of 15 cm, or a fast swing
  would be past a thin trunk by its end. What stands in the level is scenery,
  the doors and lifts that do not move, and vehicles slower than half a metre a
  second; a tree's leaves, solid in its collision model as its wood is, let the
  rope through. A bend on a vehicle that rolls goes with it, and slips off one
  faster than 1.5 m/s, off a door that begins to move and off what is destroyed.
  A cart that rolls into a rope that hangs still pushes it: the corner is looked
  for as the cart sees it, to which the rope came. The vehicle that the claw
  holds never bends its own rope. The swing is
  about the last, with the rope that is left. It comes off a corner once it
  would bend the other way, 3 cm further than where it met it, so that it
  never does both by turns. Drawn in, the body goes round the corner outside
  it, or over it where it is a ledge's, and on to the claw. A corner holds the
  rope where it was met: it does not slide along the edge. `vr_hook_cable`
  gives a hand's cable with its bends to whoever draws it.
  With `vr.hook_steer` (off by default) the arm that fired it steers while the
  rope draws the body in (`vr_hook_steer`, `vr_rope_steer`). The hand is measured
  from where it was as the draw began, up and to the right of the rope as that
  was: against the rope as it is, a flight that curves would turn it further by
  itself. An arm held still flies straight; from 20 cm up (all of it at 40) the
  way bends up, from 35 cm aside (55) to that side, by at most 20 metres a
  second a second and to 44 degrees off the rope, softer from 6.5 m of it to none at its end. It
  turns the speed and adds none: the rope then draws no more than what the way
  across leaves. A turn of the view by the stick is no movement of the hand; a
  hand not seen begins anew. Not on a claw in the ground (the sling), a foe, nor
  a rope that hangs almost straight down.
  In a network game it is there on a VR server whose host has it
  (`network.vr_hook`: "auto", in a co-op campaign if the host's own `vr.hook` is
  on; a dedicated server's owner turns it on), and on no other. The player
  flies at once on their own machine; the host checks what the claw bit and
  gives back what it does not take, and draws the weapon it holds to them
  (`network_vr_hook.c`; `port/linux/NETCODE.md` has its bounds).
  Everyone else in that game, flat or in a headset, sees the launchers on the
  forearms of the headsets' players, and their claws and cables round their
  corners, five at most (`vr_hook_draw_others`; not on Android or the web). The claw flies on
  between its machine's words, and moves with what it bit as that is drawn.
- **A foe's vehicle taken** (`vr.board_foes`; `vr_board.c`). A Ghost or a
  Banshee with a foe at its controls: a bare hand closed on it, or the hook's
  rope once it has brought the player within 3.4 m of their place, in flight
  too, and they ride: on a Banshee's flank beside its canopy, a leg over it, or
  astride a Ghost's tail behind the driver. Both hands are free. A Banshee's
  canopy opens after two blows of the game's strength (a closed fist's count
  0.7 to 3 by its speed: a hard one opens it alone), or torn up by its rim (25 cm at 1 m/s). The
  driver goes off as his shield fails under a blow, dead by one, by the fourth
  whatever he has left, or taken hold of and pulled 25 cm: thrown at 6 to 10
  m/s, the way of the blow or the pull. The blows' harm is the game's melee,
  one from behind kills included; `vr_board_struck` only counts them, each by
  its strength (`vr_player_punch_damage`; 1 but for a fist's). In the tick the
  seat empties the player is in it (`unit_enter_seat`): there is no fall
  between. The driver goes from where they sat and through the hull: the game's
  exit had a Banshee's two metres to its right, on the player's own side, to be
  thrown back off it past their face.
  A jump leaps off, and so do both hands that hold on and open within 0.12 s of
  each other; the player keeps the vehicle's speed, falls softly, as after a
  hook, and is not run over by it until they are down and clear of it (it is
  around them as they leave: the game's own collision killed them there).
  The biped sits in no seat and is attached to nothing. It is put at its place
  after the vehicle's tick, and meets only the level: so whatever ends a ride,
  the vehicle's death, its turning over, a checkpoint, a film, a wall, a driver
  who gets out, leaves a player in the air, or in the empty seat. So does a
  hook in the level that has held for a third of a second, or in anything else
  than this vehicle and its driver. One shot into those comes back: a fist
  clenched as it strikes closes the trigger too, and that shot threw the player
  off the vehicle that they were beating on. By the hull no hook is fired at all.
  A closed fist opens a canopy alone from 4.6 m/s; one at 7 m/s took an Elite's
  whole shield and most of his health, and he was off. A hand that closed near
  the driver has hold of him until it goes 10 cm at him: then it is a fist, and
  hurts by its speed; while it pulls it strikes nothing. In the seat that fist's
  trigger is the vehicle's gun: closed since before, it fires nothing until it
  has opened. The blow that won a Banshee shot its cannon in the same tick.
  The driver steers on, but gently: 15 degrees a second, 10 up or down, half the
  throttle. Unboarded, a Banshee of b30 turned at up to 225 degrees a second,
  pitched 66 and rolled 46; boarded, it went as fast (20 m/s) and rolled 18 at
  most.
  Why it should not make one sick: the view has the vehicle's place and its
  heading, nothing else of its motion. It is level whatever the vehicle does,
  so a roll or a pitch is seen on the vehicle, under the eyes, and never as the
  horizon's; the heading turns with it as in a seat, at 45 degrees a second at
  most, what a knock turns it more coming after; jolts up and down are taken by
  the legs, as standing on something that shakes. What is near, the hull, the
  driver and one's own legs, stays where it is before the eyes, in the lower
  part of the view, as a cockpit does. Getting on is one straight glide
  of 0.20 to 0.45 s, with no turn; the seat's own view comes by its blink. No
  field of view changes and nothing darkens. What remains is the turn at speed
  itself, the same as a passenger's.
  A Wraith is not taken: its driver is not to be seen, and the game has no
  seat in it for the Chief (its driver's seat has no animation of his): one
  could only wreck it, which grenades do. A foe on a gun that stands is hit
  there by any blow that reaches him, past the gun, and is off when he is dead;
  getting on the gun is the seats' own way. No foe drives a Warthog.
  Whoever hangs on the hook's rope from a vehicle is not run over by it
  (`vr_board_roped`): a Banshee's wing met the player four metres from its
  flank, before the ride began, and killed them.
  In a game of this machine alone, and on a VR server for every headset's
  player. There a client's player's hands are its machine's, and the driver and
  the seat the host's (`network_vr_board.c`; port/linux/NETCODE.md).
  With two copies of the game on one machine, a guest held on a Banshee at 20
  m/s stayed within 0.2 m of the same place of it on both for 13 seconds, tore
  its canopy, beat the driver off with one fist or threw him by hand, had the
  seat on both, and, leaping off at 20 m/s, flew the same arc on both, a tick
  apart, and landed at 22 m/s unhurt. Not tried between two houses.
- **The others' fingers.** On a VR server a hand that holds no weapon is seen
  by everyone as its player holds it, within 25 m: open, a fist, a finger
  pointed, a thumb up (`network_vr_hands.c`). The body's own hands are fists with no
  bones in them, so such a hand is drawn by the model of the hands that the player sees
  of themselves, at the body's wrist, its plate in the model's own colour. It casts no
  shadow, and a hand on a weapon stays the body's. Not on Android or the web.
  What is seen of it (`vr_hook_draw.c`, `vr_hook_gl.c`) is made by code: a
  launcher on each forearm, where the arm is this frame, the claw, the cable
  and the mark. The hands are drawn before the world with a depth of their
  own and the stencil's first bit; the launcher takes its pixels the same
  way, and the cable is drawn against both depths, so that it goes behind the
  arm and behind a rock.
- The hand aims on foot (`vr.aim`): the facing is where the hand points,
  its aim pose's -z (the pointing ray each runtime gives its controllers;
  the grip pose's -z runs along the handle, 60 degrees higher on a Touch
  controller), turned up by `vr.aim_pitch`; with both hands on the weapon,
  from both (below). The off stick is turned to move where the head faces,
  and the first-person weapon is posed from a camera behind the hand.
- Both hands hold a weapon as the game's own animations hold it. Where the
  other hand's palm is on it, from the main hand's, is learnt with the
  barrel as the weapon idles (`vr_weapon_learn`, `vr_render_off_place`; a
  map's own weapons too). The game's: 36 cm ahead on the assault rifle, 44
  on the shotgun, 39 on the sniper rifle and the rocket launcher, 44 ahead
  and 13 above on the flamethrower; 16 ahead and 11 under on the plasma
  pistol, 9 and 17 under on the plasma rifle, 14 straight under on the
  needler, 6 ahead, wrapped about the handle, on the pistol. One more than
  25 cm ahead is on a fore-end, the others under or beside the handle.
  The off grip takes hold (`vr_two_hands`, a pulse in both hands) up to 60
  cm ahead of the main hand on a weapon with a fore-end, or within 15 cm of
  the main hand (supporting it, until the hand slides ahead); on the
  others, within 30 cm of the main hand (two controllers held as two hands
  on a pistol, rings touching, are 15 to 25 cm apart) or 20 of its own
  place. Pressed there it holds at once; held already, once the hand is
  slower than 0.6 m/s from the main one's, so that a punch goes by. At the
  head it is the flashlight's, at a place that keeps a weapon that one's.
  Then nothing but the grip ends it: not how the hands turn, how far apart
  they are, the head beside them, or the tracking lost. A grip that opens
  for less than a quarter of a second takes it back. Another weapon in the
  hand is held on if the hand is on that one too.
- With the hands holding as hands do, the main hand that opens on a weapon
  both hold leaves it in the other (`vr_physical_hands`,
  `vr_input_passes`; its place follows it, `vr_places_pass`). One with a
  fore-end is held by that (`vr_input_fore`): it turns with that hand about
  the fore-end, by one hand as well as one hand can, and no trigger fires
  it. The open hand is free: the scope's lamp, a grenade, a magazine (with
  which the weapon settles in the other hand by its handle, to be
  reloaded). Its grip closed within 15 cm of the handle, or its trigger
  pulled there, takes it back (`vr_retakes`); a hand that lies open on the
  handle, its thumb on the controller, has it back when the other opens.
  With the handle in the palm but the grip open and the trigger pulled,
  the finger holds it. Another weapon, or a hand on the handle, is taken by
  the handle. The weapon is where it was at each change and settles over
  0.25 s (`vr_pass.c`); the other machines see it in the hand that holds
  it, by its grip.
- The weapon in both hands points by both (`vr_held_aim`, once a frame: the
  frame's `index`). On its fore-end, it is the main hand's pointing turned
  by the least that brings the other hand's place on the weapon toward the
  other hand, so that the hand drawn on it is where the player's is
  however the wrists bend. Beside or under its handle, it is the middle of
  the main hand's pointing and the other's, turned as it was against the
  main hand's as it took hold (the other's share gone from 60 to 120
  degrees between them), smoothed against the hands' tremor (`vr_steady`, a
  "1 euro" filter: 1.5 Hz at rest, the cutoff rising 1 Hz for each radian a
  second the aim turns). A hand lost by the tracking leaves the weapon as
  it lay against the main hand; it takes 0.12 s to turn as a hand takes
  hold, lets go or is found.
- A hand the sensors do not see (at the shoulder, the hip, behind the other
  arm) stays where it was beside the head for up to 2 s once the runtime has
  no place for it (`vr_keep.c`, `vr_hand.kept`), turned as the controller
  still feels it, and holds what it held. It goes with the head but not round
  with it. In an evening's trace the right controller alone was lost 28
  times in three hours, for 0.6 s in the middle case, and both hands and
  their weapons went from the picture each time. A place kept is no motion:
  no stroke, punch, throw, pull or whip is measured on it, nor over the leap
  to where the hand is seen again. It does not aim a weapon held in both
  hands, steer, turn a gun, draw in the hook's rope or work a pump or a
  reload. A weapon its opened grip would let fall waits until the hand is
  seen. `tools/harness/tests/test_vr_keep.py`, `test_vr_input.py`
  ("hand-kept", "held-aim"), `test_vr_hook.py` ("arm-kept"),
  `test_vr_sword.py` ("kept").
- Each weapon may be trimmed in the hand (`vr.weapon_trim`, `vr_trim.c`):
  turned up to 15 degrees up and to the side and moved up to 10 cm along
  itself, by its tag's name, the other way about in the left hand. It is the
  weapon's place in the hand that changes (`vr_weapon_held_grip`,
  `vr_trim_aim`), so its muzzle, its scope, its fore-end and its shot go with
  it, and the way each hand's weapon points as it is sent
  (`vr_weapon_pointing`). `vr.trim` (TRIM WEAPON in the menu) sets it with the hands: the free
  hand's grip takes the weapon, which goes with that hand, turned about it, in
  the hand that holds it, and stays as it is let go of; the trigger with the
  grip held puts it back as it was made, the trigger alone ends it, as 30 s
  unused do, with a weapon it can take or not. It is the weapon taken that is
  written, changed for another or lost while held. That hand's grip and trigger do nothing else meanwhile
  (`vr_render_trimming`). With both hands on it a weapon still lies from hand
  to hand: its turn is the one hand's.
- A weapon on its fore-end settles against the shoulder (`vr.stock`,
  `vr_stock.c`): it has a third point there, as a real one's stock. The
  shoulder is estimated from the head (13 cm to the weapon's side of the neck
  and 10 under it, across from where the weapon points), and is no more than
  that: only how the way to the fore-end changes comes half from it, and where
  the weapon points goes back to the hands, at 1 Hz at rest and faster by the
  square of the turn's speed. It is all there with the stock's end (16 cm
  behind the handle) within 16 cm of the shoulder, gone at 28, and never more
  than 2 degrees off the hands. Measured on a player's 52 minutes in a
  headset, the 289 s he aimed still at the shoulder: the turns
  from one frame to the next go from 0.136 degrees to 0.062, the tremor above
  2 Hz from 0.181 to 0.129 (the trace is in whole millimetres, which alone
  make some of that), and his turns of 80 degrees a second and more are 0.7 ms
  late, those of 15 to 45 6 ms, those of 4 to 15 22 ms.
- The hands and what they hold are solid (`vr.solid_hands`,
  `vr_solid_world.c`, `vr_solid.c`): on foot, each stops at the level, the
  scenery, the vehicles, the doors and the devices, and at the other hand,
  while the player's own hand goes on. A hand and its weapon are up to five
  rods with round ends: the fist, up to three about the weapon, fitted to its
  first-person model as it rests in the hand (so a map's own weapons have
  theirs), and for a bare hand its forearm, which only the other hand's weapon
  meets. Each frame the held hand goes to the real one in steps shorter than
  its thinnest rod or the way to what is nearest, and in each step takes the
  move and the turn nearest to those wanted that no face or edge near it
  forbids, a radian counted as 45 cm: a barrel pressed on a wall slides, turns
  aside or goes back, and no speed takes it through. The faces and edges are
  the game's own collision's, asked for in one sphere about the hands. A hand
  that touches nothing is the player's, bit for bit.
  - A hand begins in the open (a ray from the eyes to its ends), a long weapon
    taken out before a wall straight up, from where it comes down. Held more
    than 30 cm from the real hand (a post between them), it is let go to it if
    that is in the open, over 0.12 s; in a wall it stays at the wall.
  - Two weapons give way by half each; a bare hand gives way to a weapon,
    which does not move for it. A snap turn or a teleport starts both over.
  - Everything made of a drawn hand reads it from `vr_hand_aim`,
    `vr_weapon_hand`, `vr_weapon_pointing` and `vr_solid_camera`
    (`vr_view.c`): the weapon, its muzzle, shot, reticle and scope, the arms,
    the grapple's launcher, the sounds' places, the pose that is sent. What a
    hand does is where the player has it: the gestures read the real grips, a
    blow the real weapon (`vr_solid_undone`), a reload the real palm in the
    drawn weapon.
  - Exempt: a seat, a cinematic, the weapon being placed (`vr.trim`), a hand
    on a rope or a vehicle's handle; and of the pair, a free hand with a
    magazine or a grenade, one that reloads or is by a part it would take, one
    at the scope's lamp, both on one weapon.
  - Not the bipeds (a hand strikes them), nor weapons and items, nor surfaces
    that are not seen.
  - A touch is felt, harder the faster and the harder the material, and
    sliding is a faint grain; a weapon struck on something sounds as it does
    falling, quietly.
  - Played over a player's 187 minutes in a headset (the trace has no walls
    and no aim: this is one hand and its weapon against the other, pointed 70
    degrees down from the grip), the drawn hand left
    the real one in 1.4% of the frames with a weapon and a free hand and 5% of
    those with two weapons, by 3 cm at the median, 7 at the 95th percentile
    and 21 at the most; before each of 1,500 gestures, by 9 cm at the most
    but for blows. It costs 3 microseconds a frame with nothing near the hands
    and about 20 with a rifle pressed on a wall or beside a tank.
- The weapon stays as the hand holds it: `first_person_weapons.c` gives it
  no walking bob, no sway as the player moves or turns (the hand turns the
  player) and no idle posing; firing, reloading, throwing and meleeing keep
  their animations. Once posed, while it is idle, its model's muzzle (the
  "primary trigger" marker, up to 2 m from the camera: a sniper rifle's is
  1.6 m) and the weapon's hand's wrist are read in the camera's axes, by
  weapon type and eased over frames: the camera is turned so that the barrel
  lies along the aim (the stock models' already do), the muzzle is where the
  shot starts, and the camera is placed so that the barrel is over the
  controller's grip and the wrist as far from that grip, up and back, in
  every weapon (`vr_weapon_wrist`, the assault rifle's). Each model has the
  hand elsewhere: a pistol's is 24 cm further ahead than a rifle's, and held
  as a rifle it lay ahead of the player's hand, the other hand with it. Until
  then a fixed offset from the grip stands in.
- A map's own weapon may have none of that: the game shoots from the player's
  eyes, so what is wrong of its model is never seen there. Of the weapons
  surveyed (`debug.vr_survey`) a third had no such marker, or one that faces
  back at the player or across; others hold their free hand in the air, or
  no hand at all, the model's arms left a metre under the view while a sword
  floats before it. `vr_weapon_places.c` takes each place from what there is:
  a marker counts as a muzzle only ahead of the hand, facing within 45
  degrees of ahead and by the model's surface (`vr_weapon_drawn.c`); without
  one the muzzle is the foremost of that surface and the barrel's way is
  ahead, as the game has the weapon face. A palm off the surface holds
  nothing: the weapon is held by its lowest and nearest end, where a handle
  is, and the arm is the player's own. The other hand's place counts only on
  the surface.
- In the left hand the weapon is not mirrored: the left controller holds
  it as the right holds it, so it is the same weapon in either hand, and
  the camera, the muzzle and the scope keep their offsets. The arms are
  mirrored (the hands' model's nodes that the weapon's is not,
  `first_person_weapon_arm_nodes`) across the weapon's middle plane
  (upright along the weapon camera, through the muzzle's line), so that
  the right arm that holds it is a left arm; while the hands' model is
  drawn its triangles' winding is turned over (`halo_vr_mirror_winding`).
  The empty hands are mirrored the same way.
- A shot has one ray, and the reticle is held on it: `vr_shot_start`
  (`vr_shot.c`) takes the muzzle as the hand holds it this frame, or with that
  in something (the barrel through a wall, or in a body) the last of the
  barrel that is out of it and that the eyes see, so that the ray is the
  barrel's own line always. The game would then move the projectile onto the
  player's own body, between the camera and a hand at the hip (20 cm high and
  10 aside, at any distance): a hand's is left where it is
  (`trigger_create_projectiles`). `unit_adjust_projectile_ray` starts the shot there,
  along the barrel, not the facing the last tick left. `aim_assist.c` aims it
  from there along the aim, not turned to where the eye's ray meets the world
  (as a weapon away from the eye is on a screen). A reticle (a quad layer) is
  held where that ray meets the world, facing the head and as wide to the eye
  at any distance, red when the game's crosshair would be; the HUD draws no
  crosshair. In a network game too: the player's machine says where its shots
  leave (`network_damage_set_fire_origin_source`, distributed message 93),
  which the host's line of sight looks from when the eye had no line, and the
  other machines see the shot from the unit, as they see any. The prompts'
  button icons are the controllers' buttons.

  The game's aim aid turns a player's shot toward a foe near its line, to the
  nearest place of the line its tag draws down the foe's middle: a barrel
  held at a foe's legs shot them higher. A hand's shot is left where the
  barrel points (`vr_render_shot_unaided`, `vr.aim_aid`), and its reticle is
  red by the barrel's line, not by the eyes'. The target is still told to
  what seeks one.
- Each arm is its own (`vr.arms`, `port/linux/game/vr_arms.c`). The game
  poses its first-person model, both arms and the weapon, from the camera
  behind the aiming hand; the model's node matrices are then posed again:
  the shoulders are the player's (22 cm under the eyes, 11 cm behind them,
  18 cm either side of a body that turns after the head at once past 35
  degrees off, and within that in about 2 s, unless the head looks steeply
  down or up), the weapon's hand stays where the game holds the weapon
  (its fingers and the weapon as animated), and the weapon is held so that
  the middle of that hand's palm is the controller's grip pose, which
  OpenXR defines as that place: turned about itself, the controller turns
  the weapon and the hand about the palm. A free hand is the grip pose
  outright, its palm there, its fingers across the handle, 20 degrees
  aslant as a fist holds one; nothing of the weapon's animation is in it,
  and with no weapon at all the hands are drawn from the hands' model
  alone. The other hand goes where the weapon's animation has it, blended
  over 0.15 s, while both hands hold it (`vr_two_hands`) and while it is reloaded
  (`first_person_weapon_off_hand_busy`). A free hand's fingers are the
  controller's (`vr_fingers.c`): the last three closed as its grip is
  squeezed; the index closed by the trigger and straight when the finger is
  off it; the thumb on the stick, on either button or on its rest, wherever
  it lies, across the fingers of a fist, and up when it is off them. With
  the grip let go and the thumb off everything the hand is open, the index
  nearly straight even where it is felt on the trigger, as a CV1's always
  is. On the weapon the animation has the hand, but the index leaves the
  trigger and lies along the weapon as the player's does, and the thumb
  comes off its side. The runtime's touch actions feel it, with the
  proximity of `XR_FB_touch_controller_proximity` and, on Touch Pro and
  Touch Plus, how the index lies on the trigger
  (`XR_FB_touch_controller_pro`, `XR_META_touch_controller_plus`), each
  where the runtime has the extension. The other players see none of it: a
  pose's message has the hands' places and ways alone.
  Each arm reaches its wrist with its
  own bones' lengths (0.312 and 0.332 m for the stock arms) by two-bone IK
  (`vr_arm_elbow`, the elbow down and out); a wrist out of reach moves the
  shoulder after it; each bone turns the least that takes it there, and the
  forearm takes half the hand's turn about it, counted on past a half turn
  so that it does not flip, at 12 radians a second at most. An
  arm whose hand is at the face (a scope at the eye, a hand over a
  shoulder) ends before the eyes (`vr_arms_clear_eyes`): the hand and what
  it holds are whole and where they are, and the forearm tapers from the
  wrist to where it comes within 17 cm of an eye, the arm above it gathered
  to that end; from 24 cm on it is whole. Not on the controls of a seat. The
  arms' root goes between the shoulders, so that the skin it shares with
  the upper arms does not stretch to the weapon's camera. HaloCEVR
  (LivingFray's) draws the hands alone, at the controllers; here the arms
  are whole.
- A zoomed weapon in the hand stays in it, and draws one window more,
  before the HUD's: the world from the muzzle with the zoom's field (without
  the weapon), in a square of the back buffer, copied into the scope's
  image, a quad facing back along the barrel: over the barrel, or on the
  sight of a model that has one (`vr_scope_sights`: the sniper rifle's plate,
  which lies to the barrel's right, the pistol's rear sight). The HUD's pass
  first draws
  the game's own zoomed view alone (`hud_weapon_port_draw_zoomed`: the
  weapon's crosshair at its zoom, the ticks and numbers that follow the zoom)
  and the square at its middle goes over that image, a third of the screen's
  height, since all of it left the pistol's ring a quarter of a degree wide.
  Last the image becomes a lens (`vr_draw_lens`): round, in a dark rim, and
  clear past it.
  The picture is taken on the barrel's own line, 1.2 m past the muzzle (or
  short of a wall), out of the flash's way (half a metre was in it): the middle of the lens is
  where the shot goes. The eyes keep their field, and the HUD leaves out those
  elements (`hud_weapon.c`). The reticle in the world is not drawn while a
  weapon zooms: a scope has one, its own.
- In a campaign of this machine's alone, a reload done by hand ends with the
  hand (`vr_player_reload_ends`), from 60 in a hundred of the game's own
  time on. In every other game it takes the time it always does.
- A magazine let fall falls (`vr_dropped.c`, `vr_drop.c`): the old one the
  hand opens on, the one a new one pushes out, and with a weapon in each
  hand the one a whip flings out of the weapon, whose own stays unseen until
  the animation has put the next one in. It is the weapon's model with
  nothing but the magazine, in the world and not before it: gravity, the
  ground's grip, and it goes over onto its flat side; it strikes with the
  sound the weapon does, quietly. Eight at most, gone after ten seconds once
  the player looks elsewhere. It is this machine's alone.
- In the left hand the arms are mirrored and the weapon is not; how an
  animation moves the weapon from its rest is (`vr_arms_mirror`), or its
  reload takes it out of the hand. The rest is the pose it is seen in,
  idle, taken before anything turns it in the hand (`vr_twirl.c`); a weapon
  that was never idle yet, one drawn for the first time, has the first frame
  of its idle animation instead, with its rounds (`vr_rest.c`), and by the
  same pose where it lies in the palm. So it is in the left hand from its
  first frame as it is from then on: within 1.2 mm for the pistols, the
  rifles, the needler, the shotgun and the rocket launcher (their idle
  animations themselves breathe by 3 to 9 mm).
- The sniper rifle's scope is its own screen. Its model has a black glass
  plate at the scope's back, 11.7 by 4.2 cm, facing the eye, with a lamp
  painted at its right, "IR". The picture is drawn there in each eye
  (`vr_scope_gl.c`), on the "frame gun" node where the weapon is this frame,
  with the weapon's own depth: it follows the recoil, and a finger passes
  before it. It is a screen, not a lens: its field is what the picture hides
  at 15.5 cm, by the magnification, from wherever it is looked at
  (`vr_scope_screen_view`). That is where a player's eye was, half of the time
  between 13.6 and 17.6 cm. The scope's window is drawn before the eyes'
  (`vr_render_window_at`) but keeps its index, since the lens flares are kept
  by it. A model without that plate (it is looked for
  in the model's vertices, `vr_scope_screen_of`) has the quad above. In
  the simulator on Blood Gulch the picture costs 0.4 ms of the processor's
  time a frame while it is lit, about what an eye does, and nothing else.
- The picture lights on the whole of the plate, 41 by 15 degrees, and once the
  eye is at it opens in a fifth of a second to a pane of 13.6 by 6.8 cm, 47 by
  25 degrees, before the plate, where nothing of the rifle is nearer to the
  eye (`vr_scope_picture`). Its field widens with it, so that what is in the
  middle stays as large. The shader draws its marks on the pane itself, in
  centimetres: a point in a ring of 3 degrees, four lines with thick ends, all
  with dark edges, red on an enemy; at its foot the magnification, the metres
  to what the shot meets and the rounds in the magazine. A Rift CV1 has 13.6
  pixels in a degree: the ring is 42 of them wide, the game's own was 5.
- Held to the eye, a weapon zooms (`vr.scope_auto`, `vr_scope.c`; "scope", as
  it comes, the sniper rifle's alone; "on", the pistol's and the rocket
  launcher's sights too, which a player who only shoots met before the eyes at
  every shot; "off", by the button): the
  sniper rifle's plate within 30 cm of either eye, 12 degrees of its axis and
  20 of where the head looks, for a tenth of a second; let go past 36 cm, 20
  or 32 degrees, or, so near that those are less, 3.2 and 7 cm off its axis
  (it was angles alone, and closed for a moment at 6 to 18 cm nine times in an
  hour). A weapon with no such screen has a sight (`vr_sight.c`): the eye 4 cm
  off its line and 3 more for each metre, the head within 30 degrees of the
  barrel, which turns slower than 0.6 radians a second; let go past 7 cm and 4
  a metre. A ring of light comes up as the eye nears it. The lens there covers
  16 degrees of the view at any distance, so that its field does not change as
  the arm does, and is never nearer than 24 cm. While a scope of either kind
  is looked through and zooms, the aim is steadied (`vr_sight_steady`): of a
  still hand's tremor 0.7 is left, a turn of 3, 10 and 40 degrees a second is
  62, 26 and 7 ms late (0.2 to 0.3 degrees); the shot goes with it. It is the
  unit's own
  zoom, which the button's sets too (`player_control.c`): the shots of a
  rifle that is not zoomed go astray by half a degree. The button then goes
  round the levels. A swing, a reload or a grenade ends it at once, for the
  game refuses a melee while zoomed; a hit puts it out as the game's does, for
  half a second.
- A shot leaves the eye at the scope (`vr_scope_kick.c`). The sniper rifle's
  animation for it, made for a rifle at the hip, takes the plate 4.5 cm
  toward the eye and 3.5 up with the barrel 8 degrees up, then 14 cm away
  and 7 down: the eye, 15 cm from it, had the scope's housing before it and
  then nothing, for 0.6 s. With the eye there the whole weapon, and the
  hands on it, moves as the animation has it but no further than a kick: the
  plate by 12 mm, the barrel by 1.5 degrees. As the picture closes, the
  animation has it back.
- The night vision is the flashlight's button while the weapon zooms, and the
  lamp on the scope, which has three presses (`vr_scope_tap_update`): a free
  hand's stretched finger on the scope's back, slower than a punch, once until
  it has been away; that hand's trigger, with the finger within 5 cm of it;
  and, with the eye at the scope, the trigger of the hand on the fore-end, as
  a rifle's pressure switch is, for that long in the place of the grenade
  thrown from there. The hand is whichever does not hold the weapon. The lamp
  glows, and the hand feels a tick, as it comes near. A trigger pulled at the
  lamp does nothing else until it is let go (`vr_input_settings.scope`): no
  grenade, no microphone. Pressed before the eye is at the scope, the lamp is
  lit at once and the night vision comes with the picture
  (`vr_scope_night_update`), since the game has it only while it zooms. The
  game's filter covers the whole
  screen, which here was the HUD's picture: it is left out there
  (`interface.c`), and the scope's picture has its own, its light gathered by
  how dark the picture is and shown green. The lamp burns while it is on.
- The reload by hand (`vr.reload_gesture`): with the hands as they hold,
  the free hand's grip pressed at the hip, 45 cm under the head and away
  from the weapon, takes a magazine if the weapon has one to take
  (`vr_render_can_reload`), and brought to the weapon, where both hands
  would hold it, it presses the reload button. It is a press of the button
  to any server, so no message or rule goes with it, and the game takes the
  time it always does. The hand then holds the weapon, if the grip stays
  held.
- The reload's own steps (`vr.reload_steps` `"chief"`, one weapon in hand;
  `port/linux/game/vr_reload.c`, `vr_magazine.c`): learnt from the weapon's
  two reload animations, so a map's own weapon has them too. A part of the
  gun that the free hand's palm goes along with is a lever (pulled, or sent
  home), the part farthest from the gun in the hand the magazine (out, in,
  and knocked home), and a part that moves with no hand by it does so by
  itself. The hand does them in the animation's order: it takes a part by
  closing within 12 cm of the place the animation's palm has, and moves it
  along the animation's own way, frame by frame; the last blow can be an
  open hand's, over 0.8 m/s. A step left out is not waited for: a magazine
  let fall is replaced by one from the hip, and a hand gone from the weapon
  for a second leaves the rest to it. The first step presses the reload
  button (`VR_RELOAD_` in `vr_input.h`), so nothing new goes to any other
  machine; with its magazine out the trigger does nothing. A new magazine
  brought within 25 cm of the well lets the old one fall. What it finds, and
  the piece of the animation's sound each step has (`-`: none in it), at the
  time each comes in a PAL map's animation (seconds):

  | Weapon | Lever | Magazine out | Magazine in | Knocked home | Lever home |
  | --- | --- | --- | --- | --- | --- |
  | Assault rifle | handle pulled 0.28, sound | 0.93, sound | 1.53, - | 1.69, sound | 2.22, by hand, sound |
  | Sniper rifle | bolt back already | 0.76, sound | 1.53, sound | 1.81, sound | 2.41, by hand, sound |
  | Pistol, empty | slide back already | 0.61, sound | 1.34, sound | none | 1.58, by itself, sound |
  | Pistol | none | 0.57, sound | 1.43, sound | none | none |
  | Rocket launcher | barrels turned up 1.05, sound | 1.66, sound | 2.87, sound | none | 3.16, by hand, sound |
  | Shotgun | none | none | each shell, sound | none | the pump, three sounds |
  | Needler | none | none, the hand tosses the weapon, sound | | | |
  | Flamethrower | none for the hand: the whip, then the game's animation and its sound | | | | |

  The plasma weapons have no reload. The sniper rifle's animation with rounds
  left has no bolt: the empty one's is always done, the bolt going back as
  the magazine comes out. A part that is back as an empty weapon's reload
  begins is back from its last shot on (`vr_magazine_locked`), which tells
  that it is empty. The slide goes home 0.24 s after the magazine is in, as
  in the animation. The launcher's barrels fall open from 0.4 of their way,
  and open by themselves for rockets brought to them shut. The last step is
  heard and felt though the game's reload is over before it (it was not in 24
  of the 27 of the recorded evening's 56 reloads that ended so).
- The shotgun's shells (`port/linux/game/vr_shells.c`, with the same
  setting): the game loads it a round at a time, each its own short
  animation, and so does the hand. A shell from the pouch goes in with the
  palm within 10 cm of the animation's (on the left of the receiver, over
  the port on its top) or the shell itself within 7 cm of its own place, and
  one round goes from the reserve into the magazine. With the grip still
  closed the hand has the next shell once it is 25 cm from there, as with a
  magazine, so that the pouch is needed once. `weapons.c` asks for each: a
  shell set is loaded as the button's reload would be
  (`vr_player_shell_waits`), and the game goes on to no other
  (`vr_player_shell_loaded`), so the ammunition is all the game's count. It
  takes the game's time for a round (15 ticks), counted in the player's own
  campaign from when the hand took the shell and ended at 0.6 of it: brought
  from the pouch, the round is in as the shell is. A shot takes no shell
  away and waits for none, in the hand or set: with the trigger held a shell
  set is loaded after the shot, but in an empty weapon at once. The reload's button loads all of them
  in the game's animation, as always. On another machine's server the game's
  loading, once begun, is the server's, which nothing tells to stop after
  one: there a shell brought to the weapon begins it, as with `"simple"`,
  and the pump alone is the hand's. The hand that brought it takes hold of
  the weapon only once it has opened or the loading is over: the animation
  turns the shotgun, and two hands on it would aim it across.
- Its pump: the second hand on it pulls it back 10.4 cm and pushes it home,
  the hand going with it, each end heard and felt. After each shot it has to
  be (`vr.pump`, "hand"): the game's animation of the shot kicks the weapon
  and then works the pump from its frame 12 on, which is found in it
  (`vr_magazine_fire_learn`), and from there the weapon rests in the hands
  and the sound of that animation, the pump alone, is not started. The
  trigger is kept from the game and clicks (`VR_RELOAD_PUMP`), so any server
  takes it; the case waits in the weapon (`vr_render_case_waits`, the firing
  effect's part half a second after the shot) and is thrown out as the pump
  comes back. With the weapon waiting for it there is nothing else the pull
  could be: it may be slow, short (0.6 of the way), or with the trigger held.
  The hand that pumps soon waits for the game's own second between two shots;
  a pull of the trigger in that time is kept till it is over, and in the
  player's own campaign it is three quarters of it (`vr_player_fire_wait`).
  A whip of the hand that holds the weapon works the pump too, back in 0.12 s
  and home in 0.26, and so does the reload's button. A weapon that was empty
  is pumped after its first shells. One put away unpumped comes back so. Of
  27 shots of the recorded evening, his own movements after them, made with
  no need of it, pumped 26, half of those within a second. With "auto" the game works the pump and
  the hand's is never needed: it is then told from the hands' other
  movements. A pull is faster than 0.3 m/s, with a firm grip, done in
  half a second, and by the second hand: 1.5 times as far as the aiming one
  goes. In 775 s of a player's two hands on his weapons, none of them a
  shotgun, the hands' distance alone would have pumped 29 times, this 12.
  `tools/harness/tests/test_vr_shells.py`.
- What those steps sound like (`port/linux/game/vr_reload_sound.c`): the
  animation has one sound for all of it. Done by hand it is not started
  (`vr_render_reload_heard`); it is cut at its silences (28 dB under its
  loudest for 60 ms), each piece given to the stroke nearest to it in the
  animation's time, and a step starts the sound at its own piece's first
  block and ends it with its last (`dsound_port_queue_sound_from`). Of two
  bursts for the magazine going in, one that is over 0.12 s before it is in
  is left out, for the hand is there as the second begins; and a slide that
  snaps home close behind takes the burst after the last lull. A PAL
  map's animations have fewer frames for the same time (`pal_tags.c`),
  which is reckoned with. A sound in another format than Xbox ADPCM is
  heard whole at the first step. The shotgun's sounds have little silence in
  them, so theirs are cut by their peaks: the loudest about the end of each
  stroke, from the quietest of the 50 ms before it. Each has a channel of
  its own (`vr_reload_sound_piece`): the game has one for a weapon's reload,
  which no other sound of it may cut in its first half second, so the blow
  20 to 60 ms after the magazine was in was mostly lost, and one of the
  pump's three. `tools/harness/tests/test_vr_reload_channels.py`.
- The empty weapon (`vr.empty_reload`): the game reloads a weapon by itself
  as it runs out, which would leave the gesture nothing to do. With `"hand"`
  it does not (`network_vr_reload_waits`, asked in `weapon_update`), for a
  player on foot whose weapons are in their places, and who can always use
  the button instead. The trigger pulled on it is felt as a click, and the
  message that tells the gesture comes at once, and again. The host and the
  other machines must agree, so the player's pose says that the weapon waits
  (`_network_vr_pose_reload_waits_bit`, VR revision 9); one that has sent no
  pose for a while gets the game's reload, and so does everybody on a server
  that is not a VR server.
- The reload of a weapon with one in each hand and no hand free
  (`vr_reload_whips`, `vr_whip.c`): whipped. What makes a whip is its stop.
  In three hours of one player's play the wrist turned down at 650 to 2800
  degrees a second for 55 to 170 ms, often slanted, with the arm at up to
  5.8 m/s, and went from its fastest to a third of it in 11 to 55 ms; aiming
  slows gently, a throw and a blow carry on. So: 600 degrees a second down
  about the hand's side to side and 900 in all, down to a third within 55 ms
  of nine tenths, the arm under 6 m/s; 500, 700 and 95 ms with nothing left in
  the weapon, where a mistake costs nothing. Of the 37 whips he made with his
  hands full in turn it finds 34 (the rule before it, 5), 20 to 45 ms after the
  fastest; and in the 17 minutes he had a weapon in each hand 4 other strokes.
  Nothing reloads with the trigger held, 0.8 s after a blow of either hand,
  0.5 s after a weapon came into a hand, while the arms swing one against the
  other or with no round to load. The main hand's gives the reload action
  alone (`xinput_sdl.c`), which boards and picks up nothing; the other
  hand's reloads its own weapon (`dual_wield_set_controls`), told to the
  others with the pose (VR revision 9).
- A hand never holds what cannot be seen. A weapon whose animations show no
  hand holding its magazine (`vr_magazine_learn`: the needler, the
  flamethrower, a map's own weapon) has none at the hip, and one weapon alone
  is then whipped too (`VR_RELOAD_WHIPPED`). That is the needler's own reload:
  its animation has no part move but the needles, the hand tosses it up 47
  degrees and snaps it down (`vr_magazine_toss_learn`). The whip has done
  that, so the weapon rests in the hand, is heard at once from the snap on, and
  its needles are back half a second after it, as long after it as in the
  animation (`vr_render_reload_ahead`).
- With a weapon in each hand each controller's upper button (the action's and
  the switch's, wherever they are bound) reloads its own hand's weapon and
  nothing else. The main hand's action is still the game's: it acts, or
  reloads that hand's weapon with nothing to act on. An action under the
  other hand acts alone (`UNIT_CONTROL_PORT_ACTION_ONLY_BIT`, as the
  keyboard's action key) and reloads that hand's. The grenades' switch
  (X on Touch) reloads the weapon of the hand it is not under, the right
  one's: with both hands full there is no grenade to throw, and with one
  weapon it chooses the grenade as ever. The switch, which exchanged
  the main hand's weapon with a shoulder's, does so with one weapon only; with
  two, a hand let go at a shoulder keeps its weapon there or exchanges it.
- A strike is by touch (`port/linux/game/vr_melee.c`): each frame a hand
  that moves is looked for against what a blow can strike (a foe before all
  else, then a vehicle, glass, a machine that a blow opens), along its
  weapon from the butt to the muzzle, or at the fist, within 10 cm to each
  side and 30 cm beyond (a foe further, below), and within the game's melee reach of the eyes: a
  weapon held out is as long as it looks, a wall between stops it, a rifle
  that a foe holds before them does not. What the game's blow, from the
  body's head, would not land on is not touched: the hand feels no strike
  that does nothing. An empty hand at a seat or a weapon that its grip would
  take strikes a foe alone. The
  place that touches must swing faster than `vr.punch` says, the hand itself
  at 0.4 of it (a weapon flicked by the wrist strikes nothing), not drawn
  back toward the body, now or in the last 0.1 s (an arm slows as it reaches
  out); in one swing it strikes once. A foe struck the way the weapon's own
  melee goes needs 0.7 of the speed: the way its first-person animation
  moves the wrist up to its key frame, from the head (`vr_melee_way`: a
  pistol's jab, a plasma rifle's slap down), mirrored for a left hand. A
  swing that touches nothing is no melee at all.
  The strike presses the melee's button; as the game's blow lands
  (`unit_cause_player_melee_damage`) it goes through the place touched, to
  the object touched, or the glass, wherever the weapon aims, and
  pushes the way the arm struck. By a VR server's rules, and in a game with
  no network, it lands at once, the time to the next strike the game's; on
  any other server at the animation's key frame, as everybody's. The
  first-person animation is not played over the arm's own motion, its sound
  is. The melee's button strikes as it always has, where the weapon aims.
  A VR server's other machines are told the place with the pose
  (`network_vr_melee_point`).
  A closed fist is its own blow (`vr.fists`, `port/linux/src/vr_fist.c`,
  `port/linux/game/vr_punch.c`), in a game
  with no network and on a VR server. An empty hand with the grip closed, the trigger too or not, strikes
  as it slows or after 0.05 s of touching, so that it is as hard as it was at
  its fastest (2 m/s the softest at a foe, 6.5 the hardest; a player's own
  thrusts are 3 to 4.5 in the middle and 9 at most), with no wait but its
  drawing back: two fists strike as fast as the arms go, and a fist waits for
  no melee either: it met nothing for the half second after a slap. It hurts 0.7 to 3
  times the assault rifle's blow (whatever the other hand carries: the flag or
  an energy sword kills at a touch, and so does the cyborg's own blow with no
  weapon; an Infection zombie's is its skull's), and the body goes the way the arm went, a little
  over it, as a blast sends it (`biped_accelerate`), by the weight of its tag:
  at 6 m/s a grunt goes 14 m and 2 m high, an elite 4 m, its shield gone. A
  body in the air so bowls over the foes it runs into and takes a wall, or
  the ground, as hard as it meets it, whatever becomes of who sent it
  (`port/linux/game/vr_flung.c`). A closed hand with a foe in reach
  shoots no hook and pulls no weapon. At another player who lives it is
  one and a half of the game's blows at the most, and does not throw them: no
  single one takes a whole shield and body, and no view is thrown about. On
  another's VR server a fist is as hard: its machine tells the host of the blow and deals none
  itself, and the host deals it to its own world, so that the grunt flies on
  every screen (`network_vr_blow.c`; `port/linux/NETCODE.md` has what it
  checks). On a normal server a punch is the melee above.
  `tools/harness/tests/test_vr_fist.py`, `test_vr_flung.py`,
  `test_network_vr_blow.py`.
  `tools/harness/tests/test_vr_melee.py`, `test_vr_input.py` ("touch",
  "board"), `test_network_vr.py` ("melee").
  What the hand only seems to do strikes nothing: a hand has gone 8 cm since
  it was still, its longest frame left out (the tracking jumps); one that
  the runtime no longer sees and guesses at (`vr_hand.guessed`) for more
  than 0.1 s waits to be seen; and an arm let down beside the body strikes
  a foe alone, no body or vehicle that lies there.
  A living foe is struck a little beyond the touch, as a short weapon and
  the bodies between leave it out of reach: by half of what the weapon lacks
  to a rifle's length (a pistol 45 cm beyond its muzzle, a rifle 30), and
  brought down, 25 to 45 degrees under the eyes, by up to 75 cm (one asleep
  at the feet). An empty fist faster than 1.5 m/s strikes the living foe that
  it goes toward, 1.15 m beyond it on its way and 22 cm to each side (of an
  evening's punches three had met a foe, as the eyes put them nearer than they
  are): standing still, an Elite is hit with 2.3 m between the two bodies'
  middles, and with 2.6 no more.
- The energy sword (`vr.energy_sword`, `port/linux/game/energy_sword.c`,
  `port/linux/game/vr_sword.c`, `port/linux/src/vr_blade.c`). The game's sword
  is a weapon that blows up when an Elite lets it go, and that a player's body
  has no way to hold. By the VR rules, and in a headset's own game, it stays
  where it fell, its blade in; a player's body holds it as it holds a needler,
  on every machine of the game, so that it is a weapon of the inventory like
  any other: taken from the ground or pulled, in either hand, two at once, at
  a shoulder, dropped, thrown, kept by a checkpoint. A player without a
  headset cannot take it, and sees the others'.
  It is held as an Elite holds it, the fist on the bar and the blades ahead of
  the knuckles, 15 degrees under where the hand points. The game's own model
  is drawn at the hand at the headset's rate, with its glow and its light. The
  model has the blades on a node of their own: that node grows as a hand takes
  or draws the sword (0.22 s, a kick in the hand, sparks, its light brighter
  for a moment) and goes in as it is let go or put away (0.35 s, a hum that
  falls), the light and the glow with it. A tap of the trigger (0.28 s, the
  blade still, no foe in a lunge's reach) puts it out, and the next press
  lights it. The others see it so (two bits of the pose, `network_vr.c`).
  Held, the trigger charges the blade in 0.35 s: it shivers, the hum rises and
  the hand feels it beat, which is how a player learns that it does something.
  The other hand is free: the sword is not held in two.
  It cuts where it passes: each frame its two edges are laid from where they
  were to where they are, in steps of 12 cm of the point, through as many as
  four bodies. How hard is told by the speed of the place that touches, in the
  player's own space, where no walk and no turn moves it: across the blade
  nothing up to 2 m/s, a whole blow from 6; along it, a thrust, from 1.2 to
  2.8; between, by the square. (Of 179 blows a player struck in an evening,
  the place 60 cm ahead of the hand went 8.6 m/s or more in 95 of 100.) A
  flick of the wrist alone is a third of a blow. One pass through a body is
  one wound, as hard as the fastest it was: a stroke that gains as it goes in
  waits until it is a whole blow, or gains no more for two ticks, and is dealt
  once (dealt as it came, the first touch, 0.17 of a blow, took an Elite's
  whole shield, and the rest killed one whom a whole blow leaves half his
  life). A whole blow is the tag's own
  damage (151, what an Elite's sword does to a player), dealt as the game
  deals its melee; it opens the doors and breaks the glass that one does,
  shoves a vehicle, and burns a line in what is solid. A friend is hurt as
  by any other weapon's melee (a third of it), and not at all by a sword that
  running arms bring through them. In another's co-op by the VR rules the
  host is told of each wound and deals it, as a fist's. The melee's button
  strikes with it as with any weapon.
  Its hum and its hiss are made here (`vr_wind_sound.c` plays them); the rest
  are the map's plasma's.
  The lunge (`vr.sword_lunge`, `port/linux/src/vr_lunge.c`) is Halo 2's: the
  trigger of the hand that holds the sword and a stroke of that arm (0.4 of a
  blow, the hand at 1.4 m/s), within 0.2 s of each other, whichever is first.
  The foe is within 30 degrees of the look and 75 of the blade, seen, on the
  same level (1.3 m), and 2 to 9 m away: nearer, the arm is enough. With no
  foe there a blade charged by half leaps 6.5 m the way the player looks, and
  who is met on it takes the blow. The
  player is carried level toward them as the game's own movement (`bipeds.c`
  is given the velocity it wishes), so that walls hold and slopes slow it; the
  floor ahead is looked for every 25 cm, and an edge is where it stops. It
  quickens by 135 m/s a second to 18 m/s, and brakes by 120
  to stand 1.35 m from the foe (in the game, an Elite 8 m away: 6.65 m in
  0.53 s, and dead).
  Out of a jump it goes through the air, up or down to the foe (1.5 m over the
  player at the most) or, with none, where they look, and leaves them as fast
  as 8 m/s; it brings nobody down faster than they land unhurt, and a wall on
  the way leaves 2.5 m/s of its speed across, or they slid off it at 8 to
  where they never looked. The first touch on the way, or its end, is the blow of both blades,
  twice the tag's. Nothing turns, tilts or widens the view. Opening the hand,
  or drawing it straight back behind where the stroke began, stops it (one arm
  in five comes back 20 cm in that time by itself, one in thirty that far). While the trigger is held a foe
  that comes in reach is one light tick in the hand and a higher hum.
  In the recorded evening, played through this code, the arms alone would have
  asked for a lunge 13,101 times, foe or no foe, and with the trigger 937
  (that evening's trigger fired guns). In another's co-op its speed is within
  what a host lets a player on foot go; its blow is told as any of the blade's.
  A foe that gets in a seat on the way ends it.
  An Elite's own blow with its sword, one that would reach the player, is
  turned by a player's lit one held across it: within 40 cm of the way from its middle to theirs, 40 degrees or
  more off that way. Nobody is hurt, sparks fly where they meet, the hand
  jolts and the Elite is sent a step back (`vr_sword_turns`, from `units.c`).
  A blade pointed at the Elite guards nothing, and in another's co-op the host
  deals the blow and turns none.
  `tools/harness/tests/test_vr_blade.py`, `test_vr_lunge.py`,
  `test_energy_sword.py`.
- The pistol's twirl (`port/linux/game/vr_twirl.c`): the last third of its
  melee's animation turns it right round in the hand. After a strike that
  part alone is played, over half a second, the weapon from the wrist as
  animated, the wrist the player's, in either hand, and each of two pistols
  by itself; a shot, a reload or the other hand ends
  it. A weapon has one if its own animation has: once the blow is over the
  weapon turns in the hand that holds it, no more than 30 cm away, and comes
  back. Of the game's only the pistol does; the plasma pistol changes hands,
  the assault rifle is held turned for the blow alone, the needler, the
  shotgun, the sniper rifle and the rocket launcher are turned with both
  hands on them, and a plasma
  rifle and a flamethrower never move in the hand. `tools/harness/tests/test_vr_twirl.py`.
- A hand with a magazine, as the second hand on a weapon, lets go when its
  grip is all but open (12%), not where a press ends, as a hand on a wheel
  does (`vr_input_kept`); not seen, or the weapon unsure that it needs one,
  it keeps it for 0.25 s.
- The magazine in that hand (`port/linux/game/vr_magazine.c`) is the
  weapon's own: its model drawn once more with every node but the magazine's
  gathered to a point, and the weapon drawn without it. How the hand holds
  it is looked for once a weapon in the game's reload animations: the frame
  where the magazine, at least 6 cm from its place in the weapon and within
  45 cm of the wrist, moves least in the hand from the frame before (4 mm at
  most). The magazine and the fingers are then where that frame has them from
  the wrist. The assault rifle, the pistol, the sniper rifle, the rocket
  launcher (its tubes) and the shotgun (a shell) have such a frame; the
  needler's and the flamethrower's magazines are only felt. Brought to the
  weapon, it goes into its place over 0.12 s, and until the game has
  reloaded the arms and the weapon are the player's, not the animation's,
  whose hands would do it a second time; the weapon's other parts move as
  animated. The shotgun's shells are `vr_shells.c`'s, above.
- The holsters (`vr.holsters`): with `"hips"` the weapons' places and the
  magazines' change over (`vr_at_holster`). A weapon's place is then at a
  hip: as low and as near as the magazines' was, 12 cm to a side of the
  head's middle at least and 22 cm ahead of it at most, so that a hand
  resting before the body is at none. A shoulder's weapon is that side's
  hip's, and only this machine knows: the game, the VR server and the
  other machines have a side, not a place. For a player who crouches, the
  hips are by the ground, so a weapon there within reach comes first.
- The controllers' vibration is the game's rumble, made for a hand
  (`player_rumble.c`, `vr_input.c`). A gamepad has a heavy and a light
  motor, a controller one: it is as strong as the stronger of the two, and
  its pitch is the heavy one's share of them (110 to 300 Hz;
  `vr.vibration_pitch`), so the assault rifle, the light motor's alone,
  does not feel as the shotgun does. The shake of the camera of a shot's
  damage effect, which a headset's view is spared, is a kick of the heavy
  motor's instead, 0.15 s at most: the sniper rifle's and the rocket
  launcher's own rumble is weaker than the assault rifle's (0.4 and 0.3 of
  a motor, to 0.75), their weight is all in the camera's. The motors change
  once a tick, so a pulse is sent once a tick and lasts 50 ms, and one that
  fades does so faster than the motor: a pulse of 100 ms sent each frame ran
  an automatic weapon's shots, 67 ms apart, into each other.
- A blow is felt from its side (`vr_player_struck`): besides the game's own
  rumble in both hands, the hand on the attacker's side of the head has a low
  thump of 0.09 s, as the red mark at that edge of the HUD; from within 20
  degrees of straight ahead or behind, neither.
  `tools/harness/tests/test_vr_struck.py`.
- What a weapon does between its shots is felt too (`vr_hum.c`), made each
  tick from its state: the plasma pistol's charge climbing for its 0.6 s and
  trembling while it is held, a plasma weapon's heat past half of what
  overheats it, and the plasma vented, a hiss that dies away as it cools.
- A runtime plays one vibration at a time, a new one in place of the last,
  so a light touch in the middle of a shot cut it short. Each hand's are
  mixed (`vr_haptic_mix_next`): the strongest plays, and when it ends what is
  left of the others. The motors are one of them, each tick's in place of the
  last one's.
- The gestures are told to a player who has not found them (`vr.hints`,
  `vr_hints.c`): the draw from the shoulder, the reload at a quarter of the
  magazine (with a weapon in each hand, the whip), the grips of a wheel, of a Ghost's sticks and of a mounted
  gun's handles. Each is a message of the game's own (`hud_print_message`)
  once the moment has asked for it for 4 or 5 seconds, so that who makes
  the gesture never reads of it; once each until the game is closed, 8
  seconds apart at least.
- A vehicle is got in by hand (`vr.gestures`; `vr_board_reach`): the grip of
  an empty hand (with `vr.hands` `"game"`, of the moving hand's too)
  at a seat's handhold is the game's action, held until the player sits. The
  handhold is the model's steering node (the driver), its gun's node (the
  gunner) or the seat's marker, where the game puts a body's middle. The
  hand is within 45 cm of it, or stretched out over it as the player sees
  it: 35 cm or more from the eyes along the line to it, 20 cm off that line
  at most, 2 m from it at most. The body stops at the vehicle's side, in
  the simulator 1.5 m from a Warthog's wheel, which no arm reaches. The
  seat is the game's own choice (`unit_find_nearby_seat`), in which a seat
  a hand reaches for comes first (`vr_board_distance`) where this machine
  decides; a server's client gets the seat its host chooses. A grip still
  held as the player sits takes hold of the wheel from 25 cm
  (`VR_WHEEL_BOARD_REACH`). `tools/harness/tests/test_vr_board.py`.
- A switch is pressed with a finger (`vr.gestures`; `vr_press.c`): the game
  offers a panel or a button to a player whose weapon points straight at it,
  so that a headset's had to aim a gun at every switch. An empty hand that
  touches one (its fingertip, 11 cm from the palm, meets the control, or
  comes within 12 cm of the middle of one with no surface) is offered that
  one, whatever the weapon does (`vr_presses_device`, in the game's own
  search), and gives the game's action once it is: once a touch, the finger
  off it for a quarter of a second before the next. A VR server's host looks
  at the hands of its guest's pose; another server's at where the player
  points. A vehicle on its back that the game offers to turn is taken hold
  of by an empty hand that points at it, or is over it as the player sees it
  (2.2 m at most), and turns as
  the hand lifts 12 cm. `tools/harness/tests/test_vr_press.py`.
- A vehicle's seat is seen from it (`vr.vehicle_view`, astromaddie's
  seat view): `director_choose_game_perspective` takes the first person's
  camera there for the local view only (`director_camera_deterministic`,
  which aims the shots, is unchanged), so the eyes are at the unit's and
  a passenger's body is not drawn. A driver's or a gunner's is, from the
  waist down, exactly where the game seats it, whatever the head does
  (`first_person_legs.c`, `vr_render_seat_body`), but not in a seat the game
  hides its occupant in. Seen from such a seat the weapon is put away and
  the arms are the player's, from the shoulders to the controllers; in a
  seat with nothing to take hold of, a hand within 25 cm of where the game
  seats it lies there, with a light pulse, and leaves it beyond 35 cm
  (`vr_seat_hands_update`). The Warthog's wheel, the Ghost's sticks and a
  gun's handles are taken with the grips, and only the grips let go: a hand
  strays far from them in a fight and is not to lose them. One the headset
  no longer sees keeps them while its grip is closed, and for two seconds
  else; a grip held on them lets go below 0.12 of its way
  (`vr_grips_kept`), not where a press begins.
  The heading is the vehicle's yaw, blended between
  the ticks as the vehicle is drawn, and the seat's own turn: level, the
  vehicle's pitch and roll not tilting the horizon. Getting in, the seat's
  forward is put ahead of the head; getting out, the heading on foot goes
  on from the seat's; both with a blink. The main hand's stick turns the
  seat's view, and in a seat with a view of the game's own behind it (the
  seat's third-person camera, or the passenger camera) the move hand's
  stick click switches between the two (`vr_seat_view_switch`): it writes
  `vr.vehicle_view` as the settings' screen does, the eyes blink, and the
  director cuts between the cameras rather than flying from one to the
  other; a driver steers by the off stick in either. The eyes are the
  seated unit's head as it sat down, held in
  the frame of its seat's node turned about the vehicle's up alone
  (`vr_seat_eye`): the head as drawn sank as a gunner's gun aimed up (its
  breech rising into the eyes) and bowed with a Ghost's driver's facing;
  a turret's gunner is still carried round as the gun turns. They and the
  seat's own turn are taken once the head has kept still for a fifth of a
  second (`vr_seat_settles`): a seat with no animation of getting in, many a
  map's own, has the unit as it stood outside at first. The game
  seats its driver too far back for a player's arms: once the controls are
  found the eyes are moved, by a blink, to where the shoulders are 45 cm
  from them and the middle of the controls is ahead (`vr_seat_closer`, 40 cm
  closer and 35 aside at most; a Ghost's 15 cm at once as they sit, which
  leaves 20 for a head to lean before the hood), and a gunner's to 40 cm behind the handles
  (`vr_turret_places`). A seated
  lean's height is taken from where the player sat, as its sideways and
  ahead are.
- Behind a vehicle (the director's following camera), while the facing
  turns the view (a driver's steering, the aiming stick), the heading is
  the game's camera as drawn that frame, blended between the ticks, turned
  from it as the heading is from the facing (`vr_chase_heading`): the
  heading follows the facing a frame late and the drive's facing is the
  vehicle's yaw as the last tick left it, so the view turned in a step
  each tick. The eyes are placed at the observer's camera without its
  shake, and that camera is level (`vr_render_chase_level`,
  `following_camera_update`): pitched with the facing (the head's pitch,
  driving), it went up and down round the vehicle a tick or two after a
  nod.
- What aims in a seat (`vr.vehicle_aim`): the main hand's aim (a gun, a
  tank's cannon, where a flier goes; a passenger's own weapon is held in
  the hand as on foot), its stick as the pad's right stick (`vr_input.c`:
  the facing turns as a pad turns it, the view with the facing or, seen
  from the seat, with the vehicle), or the head. In a gunner's seat (not
  a driver's) the hands work the gun's handles (`vr_turret.c`). They are
  where the model has them: the upright pieces at the rear ends of its bars
  (`vr_turret_end`), or without such pieces where the game puts the
  gunner's palms. The gun's yaw before the player is the turn about its
  mount that best takes the handles to the hands, one to one, with a little
  of the controllers' own turn; its pitch is the hands' height over a lever
  of half a metre and the controllers' tilt, upside down as a gun on a
  mount is. Up to 7 degrees off its middle the view is still, for fine
  aim; further, the seat turns after the gun, the faster the further (150
  degrees a second at 29 degrees), eased, so that it goes all the way
  round with the hands ahead of the player. A hand that takes hold or lets
  go never moves the gun. Till they first take them the gun faces ahead of
  the seat's view, and let go it stays. The grips there press nothing and
  make no gesture (`vr_input.c`'s settings' handles), and either holding
  hand's trigger fires. A tank's driver's arm is its gun (`seat_world`,
  `vr_tank.c`). The hull turns toward where the driver aims, so the seat's
  view keeps the world's heading while the hull turns under it: carried
  round by the hull, a still arm would never be reached. The game aims the
  gun by an animation, a Scorpion's 60 degrees up where 35 are asked (17 at
  10): the facing given is the one for which that animation points the gun
  along the arm (`vr_tank_ask`, tried on the hull's own animation:
  `vr_tank_gun_points`), down to 15 degrees and up to the gun's 60. Its
  shell goes along the gun (`vr_render_shot_from_gun`, `aim_assist.c`), not
  to where the camera behind the tank looks, 2 to 5 degrees off; the other
  machines of a network game see it fly as the game has it, and what it
  hits is told as any client's hit. The aiming hand takes no lever. The
  hatch over the driver's head is not drawn to them, and the eyes go up
  until the ground 7 degrees under the level is seen over the hull
  (`vr_tank_raise`: 30 to 40 cm and 13 to 17 back in the campaign's tank, by
  how the game's driver is caught sitting, 2 cm in Blood Gulch's, whose seat
  is higher). What the driver sees and feels of the gun
  is `vr_tank_cannon_update`'s, once a frame: the reticle on the shell's own
  ray, round it a ring (`vr_tank_gl.c`, in each eye's picture) that fills
  while the next shell is loaded, 4 seconds, and flashes as it is ready; and
  while the turret, 90 degrees a second at most, is behind the arm, a thin
  broken ring where the gun will arrive (`vr_tank_swing` of what
  `vr_tank_gun_points` tells), at its limit if the arm is past it; and four
  short arcs where the machine gun's bullets land, as wide apart as they
  stray, none past their range (`vr_tank_lands`, a shell's flight tick for
  tick). The gun's hand has the shot, the case out, the breech, the shell
  ready, a blow each 6 degrees the turret turns, and a tick as the gun comes
  to a far arm or to its limit; the other about half of the shot, the
  machine gun, whose trigger it has (`vr_tank_motors`), and a blow each 1.1
  metres of track, as the first has softer. The breech is heard at the
  turret, from the map's own sounds. The shot rocks the hull 1.2 degrees back about the driver's
  eyes for half a second (`vr_tank_rocked`), in the eyes' pictures alone:
  the horizon and the driver keep still. A Warthog's or a Ghost's
  driver steers with the off stick (`vr.vehicle_steering`,
  `vr_drive_steer`): the facing is the vehicle's forward turned in
  proportion to its sideways push up to the wheels' limits (read from the
  vehicle's definition), mirrored while it backs, and the pad's left stick
  keeps its throttle alone. With `"hands"` the hands that hold a wheel
  stand for that push (`vr_seat_wheel_update`, `vr_wheel.c`). The
  wheel is the model's own node (a name with "steering"), its axis that
  node's and its rim measured from the vertices it carries
  (`vr_wheel_learn`), read as the vehicle is drawn; everything is worked
  out in its frame. A map's own vehicle of either kind that has such a node is
  driven by it; one without is driven by the thumbstick. One that steers as a
  Warthog but whose driver has a gun of its own (a tank or a walker built on
  one) is aimed as a flier is, where `vr.vehicle_aim` points, and turns after
  that as the game has it; pushed to a side the off stick steers it
  (`vr_driver_aims`). The view stays level while the vehicle pitches and
  rolls, so the wheel seen moves under still hands: what turns it is the
  hands as the vehicle would carry them (`vr_carried_by`), and a bump never
  steers. A grip
  pressed within 13 cm of the rim (or reaching it a quarter of a second
  after) takes hold where the hand is; the wheel turns by as much as the
  hand has moved about its middle since, the mean of the two hands', and a
  hand that takes hold or lets go never turns it. The hand is drawn on the
  rim (`vr_arms_hand_get`), the wrist leaning about the tube with the
  controller's within what a wrist can; one that does not hold lies on the
  wheel's face rather than through it. The wheel drawn is the hands'
  (`vr_render_node_matrices`: a copy of the nodes, on this machine alone),
  eased back to the game's once let go; a quarter turn is the stick pushed
  all the way. The holding hands' triggers are added to the throttle
  (`vr_input.c`'s settings' wheel). A Ghost has two upright grips instead,
  part of its hull: they are found in it once the biped's palms lie still
  on them, the closed outline a hand could close about nearest each palm
  in a cut 5 cm over it and one 5 cm under it (`vr_stick_section`,
  `vr_stick_grip`), and each is a stick with one work, which it does alone
  too. The moving hand's moves the Ghost and never turns it: its push, how
  far its top, 15 cm over the hand, has moved from where it was taken (so a
  push and the wrist's tilt add up; 9 cm are all the way, and within 18
  degrees of straight ahead, back or a side it is straight), is the pad's
  left stick, sideways too: the game's Ghost strafes. It is felt in the hand
  as it leaves its middle and as it is back there.
  The other aims (`vr_ghost.c`), by the hand's turn alone, for the fist's
  place follows the body and the other arm: twisted or tilted to a side the
  sight goes there, tilted back it rises, ahead it sinks. Within 10 degrees
  of where the hand rests the sight goes three quarters as far as the hand
  turns, and stops with it; past them it also goes on by itself, at 40
  degrees 110 a second to the sides and 50 up and down. The sight stays in
  the world (`vr_ghost_facing`): it is the player's facing, as a pad sets
  it, and the game turns the Ghost toward it at its own rate. A hand that
  is still, that takes hold or lets go moves it not, nor does the ground
  under the Ghost; it is kept within 42 degrees of the Ghost's forward and
  within its guns' reach. The head only looks, whatever the hands hold (but
  with `vr.vehicle_aim` `"head"`, it raises the sight). With the aiming hand
  off its stick, that controller's thumbstick is a pad's right stick, and
  the moving hand's thumbstick always the left one. The sight drawn is the
  hand's own, each frame, not the last tick's. Until the driver has climbed
  in, a stick taken asks for nothing: the eyes are carried to the seat, and
  the hands would seem to push. The hands' places are
  taken from the player's body, not from the eyes, which go no further from
  the seat than `VR_HEAD_REACH`: a player who leans over neither steers nor
  lets go. Each stick is a piece of the hull of its own, found from the
  corner nearest its grip (`vr_stick_piece`); the player's own eyes see it
  tilted about the ball at its foot, and twisted, with its hand
  (`vr_sticks_tilted`: those corners of the hull's vertex buffer moved in a
  copy, `halo_vr_moved_vertices`; not in the OpenGL ES builds, nor for
  other players), and let go it springs upright. Either's trigger fires.
  The wheel and the sticks give what the pad's stick would, so they play on
  any server. The steering is measured in the hull's own plane, as the game
  measures it (`vr_drive_heading`): from the horizon's, a hull that leans
  would turn as its guns are aimed up or down. The reticle stands for the
  HUD's crosshair in seats, along the ray of the weapon the HUD would show
  (the passenger's own, a gunner's the vehicle's), the vehicle not in its
  way.
- A Ghost's hood hides what is ahead from its driver, whom the game never
  seats a camera in. With `vr.vehicle_screen` it is a screen: a glass is
  fitted inside it, found in the hull (`vr_screen_fit`: outward from the
  eyes, level and ahead, to where the hood ends, less a rim), marked in the
  stencil before the hull, which is then not drawn there
  (`halo_vr_screen_hull`), so that the world itself is seen, in depth and
  with no second rendering. The rim's glow, the compass and the level line
  are drawn on it, the instruments at infinity (`vr_screen_gl.c`). Under
  the glass is the display the hood's lining has painted, a shield 52 cm
  wide that the game leaves black: its material is lit
  (`vr_render_cockpit_material`), and the speed drawn on the hull's own
  triangles there, a number and a band round its edge
  (`vr_display_fit`, `vr_screen_gl_display_draw`). The light the campaign's
  Ghost has in its hood, lit for who sees it from outside, is not lit for
  its driver's eyes, where its flare covered the middle of the view
  (`vr_render_own_cockpit_light`). Only for the player in the headset, in the driver's
  seat, and not in a cinematic; it opens as they sit down.
- A tank's driver, by the same setting, has the hatch to shut over the head
  (`vr_hatch.c`, `vr_hatch_frame`). A duck, 12 cm down within a moment and
  not a lean aside, shuts it, as do a fist closed over the head and pulled
  down, and the button that changes weapons, which a tank has no use for
  (`settings->hatch` in `vr_input.c`); on the toes, a hand pushed up past
  the head and the same button open it. The eyes go down 29 cm into the
  hull, in the dark; then the walls come on from where the gun points
  outward, and are glass all round. The shell is the port's own
  (`vr_hatch_shell`: nothing in the maps has an inside), drawn after the
  world with the hull itself not drawn, only its turret and gun over the
  head (`vr_tank_turret_alone`), so what is seen is the world, in depth and
  with no second rendering (`vr_hatch_gl.c`). On the glass, at infinity, are
  a compass with where the gun and the hull point and a level line that
  stay with the world; before the knees a display with the speed, the hull
  from above with its turret and what is looked at, the distance to where
  the shell will land and the shell in its breech. The player's arms are
  marked in the stencil as they are drawn (`vr_render_arms_begin`), for
  their depth is not the world's, and the body goes down with the eyes
  (`vr_render_seat_low`). A duck is the neck's height (`vr_jump_height`), not
  the eyes', which go down as a head bends to look at its hands; opened, the
  hatch takes the head where it is as its rest, so that one who sat down
  since is not ducking for good, and so does a recentre. Only this machine's
  picture: the hatch others see does not move, the tank's shadow is whole
  (`vr_render_shadows`), and the driver is hit as ever.
- A cinematic (`vr.cinematics`) is seen around the head, from its camera:
  each shot is set ahead of where the head faced as it began and turns as
  its camera turns (its pitch and roll are the head's), and a cut (the
  camera moved or turned further than it does in a frame) blacks the eyes
  for a tenth of a second (moistman42069's anchor and blink). The
  letterbox is the console window's and is not in the eyes. Meanwhile the
  facing is left to the scripts, and their turns turn the heading after.
- In the menus a hand's ray meets the panel shown (`vr_ray_panel`), and
  `halo_ui_pointer_update` takes it as the mouse; its trigger clicks, a dot
  is drawn on the panel, and a beam (a quad layer over the panel, turned
  about its length to face the head: astromaddie's) runs from the hand to
  it. A menu's panel and the flat screen are each placed where the head
  faced as it came up, and kept there through a moment of the other (a
  menu's change).
- The headset's settings have screens of their own (`tools/port_settings.py`:
  VR SETUP, in the settings' first list and so the pause menu's, and the
  screens under it), whose changes the game takes at once (`config_changes`),
  but `display.vr`'s. Their rows but the switch are the menus' platform
  `vr` (`menu_files.c`): the desktop's with `display.vr` on as the menus
  are read; the generator keeps those rows after the desktop's others, so
  that they leave no gap. The first screen has the headset's switch and a
  page for each thing the player does, nine rows at most; a row that
  another of its page makes idle (SNAP ANGLE with TURNING on SMOOTH) is
  hidden, by the choices shown and not yet saved (`vr_rows_show`). The
  list's VR SETUP, its text and its picture
  are `vr` too, each at the same place among its kind (the list numbers
  them alike). Without the headset ("flat") Gamepad Setup's VR HEADSET
  opens the first screen instead, with the switch alone.
- `debug.vr_trace` writes where the head and the hands were, each frame, with
  the log's lines at their times (`vr_trace.c`, read by `tools/vr_trace.py`:
  `--find "let fall" --around 0.4` prints the hands around each weapon let
  fall): what a player's hands did when a grip let go or a reach missed.
- `debug.vr_survey` (`vr_survey.c`) says what the headset makes of a map
  nobody made for one: in a test game it puts every weapon of the map in both
  hands and the player in every seat of every vehicle, and logs where the hand
  is on each, where the muzzle is, where each trigger's shot of either hand
  starts and goes, where the eyes are and what the hands can take.
  `tools/vr_survey.py` judges the log against what the game's own weapons
  give: right, a fallback (held, shot or driven all the same), or wrong.
- `debug.vr_simulate` gives a headset and two hands of the game's own, and
  `debug.vr_simulate_input` scripts their buttons, sticks and poses, so the
  views and the controls can be checked without a headset
  (`debug.vr_dump_frame` writes the images).

## What the player hears

The game hears with its camera, which in a headset turns with the weapon,
once a frame, and plays a player's own weapon from the copy of it that the
others see. In a headset (`port/linux/game/vr_sound.c`,
`port/linux/src/dsound_headset.inl`), and nowhere else:

- The ears are the head's: 8.5 cm behind the eyes and 2 cm below them, with
  this frame's pose (`sound_render` comes after `vr_render_windows` then).
  The mixer is given that pose in the room and every voice's place in the
  room, and moves the ears itself, each 128 frames (2.7 ms): on from the last
  pose at the speed the head had, to where it is as the block is heard. A
  turn at 300 degrees a second is 0.02 degrees off its head in the mixer's
  test, 8.4 by the frames alone. A sound goes to its new place in a line over
  a frame; the filters and the delays go from each block's to the next's.
  The 5 ms from the mixer to the ear beyond its own buffer
  (`HEADSET_LATER`) is an estimate, not a measure of any headset.
- Within 2 m the Xbox's directions, measured from afar, are not enough: each
  ear's level at each frequency is changed by what a rigid sphere of 8.75 cm
  does to a source at that distance (Duda and Martens 1998, as the distance
  variation function of Kan, Jin and van Schaik 2009), and the time between
  the ears by the way round it. The two ears together keep their power: a
  sound is as loud as the game made it. Without a headset a sound within
  76 cm fades to the middle, as on the Xbox.
- A weapon in a hand is heard there: a sound of a place on its model (the
  shot, the coil's hum) as far from the muzzle he sees as it is from the
  other's; one of the whole weapon (the dry click, the bolt, a weapon drawn)
  at the receiver, just over the grip; a step of the reload where its part is
  on the gun. Each hand has its own weapon's. The dry click, which the game
  plays at the feet of the player's own body, behind it, is no longer
  muffled by it.
- What the game plays with no place, in the middle of the head, has one where
  a hand does it (`vr_sound_unplaced`): a zoom at the weapon that zooms, what
  he picks up at his belt. The throw of a grenade, which the game plays at
  the hips of the unit, is at the hand that throws it.
- His voice is at his mouth, a blow of his hand where it landed, and the rest
  of his body's sounds as far from his head as from the copy's. What is
  within 1.2 m of the ears is not muffled by a wall; further off the wall is
  looked for from the ears. Stereo sounds with a place are heard from it, as
  the others are. The details of the air round him (`relative` in
  `sound_manager.c`) stay where they are as he looks about.
- His steps fall under his head, 12 cm to each side, each as his legs' own
  cycle has a foot fall (`vr_gait.c`), so at the pace of his run
  (`vr.run_gesture`) there are as many more of them as he covers ground. A
  landing the game counts as one is felt in both hands, 0.2 to 1 by its
  speed.

Music and the interface have no place, as ever, and the speakers of
5.1 are the game's own.

## VR servers

A host decides how its game's headsets play (`network.vr_rules`, VR SERVER
on VR SETUP's PICTURE AND SYSTEM, false by default). On any other server, a VR
player plays as any player does: the hands' holding, shoulders, bare hands
and taking with the hand all come down to the buttons and the weapon
switches a gamepad presses, a melee strikes what the hand touched, within
the game's own reach and time (the host checks a strike's closeness and
rate, no direction; glass, doors and vehicles, which each machine strikes for
itself, the others strike where the weapon aims), and nothing a
network game sends changes but where its shots leave (distributed message 93,
which a host without it drops), so that the VR build plays standard games with
every build of its network version. A VR server says so with the
game's settings (a bit of the game's port switches,
`_network_game_port_vr_rules_bit`), which every machine has, and in its LAN
advertisement and internet listing: its version with
`HALO_PORT_NETWORK_VR_SERVER_BIT`, which other builds take for a newer one
and do not join, and its VR revision (`HALO_PORT_NETWORK_VR_REVISION`),
which a VR build must match to join; the server browser shows "VR" before
its gametype (`GAME_MODES_KIND_VR`). `vr_rules_active` decides by the
host's word alone in a network game, and none before it comes.
Its own rules (weapons let go falling or thrown, a weapon in each hand, the
other players' bodies as their headsets pose them) come with the steps
below; a game with no network, the campaign or a local game, plays by them.

In a VR server's game each headset's player's machine sends the host the
head's and the hands' places from the player's unit and their axes once a
tick (`port/linux/game/network_vr.c`, VR revision 1). The host takes a
pose only of the sending machine's own player, newer than the last, its head
within 0.5 world units (1.5 m) of the unit and its hands within 0.4 (1.2 m)
of the head, and sends it on to each machine that sees the player; every
machine keeps each player's latest for a second, for its body to be posed by.
The pose is only drawn: the game's hits, shots and movement stay the unit's.

Every machine, a flat one too, draws such a player's body as the headset
poses it (`port/linux/game/network_vr_body.c`), by the same means as the
player's own is posed for their shadow (above): the head, the back, the
knees and both arms by the pose sent, a left-handed player's weapon in their
left hand, bare hands holding nothing. What the pose does not say is found:
the body faces as the game has the unit face, within 35 degrees of the head;
its height is the one its head settles at (rising to it in a third of a
second, coming down to it in ten, a head under 85% of it a crouch). Hands
that both hold the weapon are sent where the weapon has them, along its aim,
not where the controllers are. A copy of the pose is posed as a frame is
drawn, so the body's hit boxes and markers stay the game's.

A VR server's headset's player who lets go of the weapon at no shoulder
lets it fall, thrown with the hand's velocity (its last 50 ms): the game
itself drops it in a game with no network, the host when the player's
machine asks it (VR revision 1), checking that the player is the
machine's own, on foot and alive, no oftener than every half second and
no faster than 0.3 world units a tick (27 m/s). On any other server the
weapon let go goes back to its shoulder, as before.

By a VR server's rules (and in a game with no network) the other hand that
draws at a shoulder while the main hand holds its weapon holds the
shoulder's weapon itself (`port/linux/game/dual_wield.c`). The weapon is
readied as the game readies the weapon in hand, held at the unit's left
hand, and told its controls each tick from that hand's trigger (and the
reload button) as the unit tells the weapon in hand, so that its rate of
fire, heat, ammunition and effects are its own; its shots leave its
muzzle along where the hand points, and it is drawn at the hand (on an MCC
map too, whose projectiles start at an authored offset from the camera and go
along the unit's one aim: not a headset's, `mcc_projectile_ray`). That
hand's trigger throws no grenade meanwhile, and the hands holding
weapons apart do not hold one with both. Let go at a shoulder that keeps
none, the weapon is kept there; elsewhere it falls, thrown as the hand
moved; the main hand letting go of its own (to a shoulder, or falling)
passes the other hand's weapon to the main hand, the hands swapping. Before the game readies a weapon in hand, drops the unit's
inventory or deletes it, the other hand's weapon goes back first. The
HUD shows the weapon in hand's ammunition only. In a network game the
player's machine says with the pose which slot the other hand holds, how
far its trigger is pulled (VR revision 1) and whether it is reloaded
(revision 9); every other
machine's copy of the unit, the host's too, holds that weapon in its
other hand (the posed body's) and fires it with that trigger, so its shots
are seen everywhere and its ammunition is the host's. Its hits are the
player's machine's to report, as any shot of theirs; the host takes them
at twice a player's rate for three seconds after the player last held
one. A simulated headset that is to join a network game keeps time with
`debug.vr_simulate_paced` (a host drops a client whose clock runs fast).

By those rules, with the hands as they hold, a headset's player carries
four weapons, not two, each in its place: one in each hand and one at
each shoulder (`port/linux/game/vr_places.c`, kept by `vr_places_update`
in `vr_view.c`). Who begins with two has the second at the shoulder of the
other hand, so that the first has its own to go to. What the player sees is what the player has: the game
moves no weapon by itself. A weapon comes by a hand alone: an empty hand's
grip pressed at a weapon on the ground within its reach takes it into that
hand, whether or not the other grips its own; neither the game's action
nor walking over one takes a weapon (`players.c`). The reach is to any part
of it, from its butt to its muzzle, as its collision model lies
(`vr_reach.c`), and a ring shows on that part. A weapon further off, up to
3 m from the eyes and in their sight, is pulled, as Half-Life: Alyx's gloves
pull one: an empty hand that points at any part of it, by its own way
(within 28 degrees) or, the arm stretched toward it, by the eyes' line
through the hand (within 14, the wrist as it likes, the palm not turned
away), shows a ring where it points and a light pulse. Of several the best
pointed at is chosen, then the one looked at, then the nearer, and it is
kept unless another is better by 3 degrees or so. A grip closed on nothing
up to a quarter of a second before counts as pressed then. The grip arms the
pull (the ring red), and within a
second and a half the hand flicked toward the head or its wrist turned up
fast pulls it (`vr_input.c`'s `vr_pulls`). A hand where its grip would hold
the weapon in the other too (`vr_weapon_zone`) shows no ring and pulls nothing:
its grip there is that hold. A hand that holds a weapon exchanges it for one
on the ground: turned down at it (25 degrees or more) or within reach of it,
its trigger quiet for half a second, it shows the ring too, and its grip
opened and closed again (between 0.06 and 0.5 s) takes the one there, its
own laid down in its place; with no flick, and without its ever being let
go. A weapon the grip does not hold yet, or any with `vr.grip_toggle`, is
exchanged as the grip is pressed. Left open longer, or opened in a throw,
the hand lets its own fall as anywhere. The pulled weapon flies to the hand in a fifth
to a third of a second, on an arc, turning to point as the hand points,
drawn on the player's machine alone (`vr_render_node_matrices`: the game's
object stays where it lies), and at its arrival the hand asks for it as a
hand within reach does; caught even if the grip was let go meanwhile (the
game's object never moved: a miss would make it jump back). Taken by
another first, or refused, it is drawn where it lies again. A game with
no network adds the weapon itself; in a network game the player's machine
asks the host (VR revision 4), which checks the hand by the pose, or for a
pulled weapon the posed eyes' sight of it and its distance
(`network_vr_pull_sight`, the same check the headset chooses by), and adds
it readying none (`network_vr_grab`, for a player whose pose says its
weapons are in their places, `network_vr_carries_four`). A weapon let go at a shoulder that
keeps none is kept there; let go at a shoulder that keeps one, it is
exchanged for that one, which the hand then holds (by its grip once that
is pressed again); let go elsewhere, it falls. The switch button exchanges
the main hand's weapon with its own shoulder's, or the other's if its own
keeps none (with a weapon in each hand it reloads its own hand's instead). A weapon the game gives (a new life's, one a script forces)
goes to the main hand, the one held there to a shoulder that keeps none.
The other hand's weapon let fall is asked of the host with its slot (VR
revision 1), which drops it as a swap drops a weapon
(`unit_drop_inventory_slot`). On any other server a player carries two,
the shoulders as before.

## To come

- The hands' fit by weapon, should a weapon be found to aim off in the headset:
  a trim of the aim, by the player, per weapon.
- A wrist that follows a vehicle's controls as the hand holds them; the wrist
  is the controller's for now.
- Quest standalone: the desktop builds come first.

/*
VR_OPENXR.C

The headset, through OpenXR (display.vr, port/linux/include/halo_vr.h).

The runtime. The builds are 32-bit, so they need a 32-bit runtime (Windows
lists it apart, under WOW6432Node: Meta's PC runtime has one, SteamVR has
had one since 2.17). The runtime is loaded here rather than through the
Khronos loader, which is C++: its manifest is found as the loader finds it
(XR_RUNTIME_JSON, else the system's active runtime: posix_vr.c,
win32_vr.c), its library_path loaded, and xrNegotiateLoaderRuntimeInterface
gives its xrGetInstanceProcAddr, as the OpenXR loader specification
describes. API layers are not loaded. port/third_party/openxr has the
headers.

The session draws with OpenGL (XR_KHR_opengl_enable) on the game's own
context, on the thread that draws. Its images are SRGB8_ALPHA8, written
with the game's pixels as they are (they are gamma encoded already, and
GL_FRAMEBUFFER_SRGB stays off): the runtime reads them as sRGB.

A frame. vr_frame_begin, at the top of the main loop, waits for the runtime
(xrWaitFrame paces the game, in place of the window's vsync), begins the
runtime's frame and locates the eyes and the head at its predicted display
time. The game then draws the eyes (each copied into its image by
vr_resolve_eye as its window ends) and the HUD, and D3DDevice_Present hands
over the back buffer, now the HUD: it goes into the panel's image, and the
frame ends with a projection layer of the eyes and a quad of the HUD, held
ahead of the head. A frame without the eyes (the menus, a loading screen)
shows the back buffer on a quad held in the room. The window shows the left
eye (the mirror), and its swap no longer waits for the display.
*/

#ifndef HALO_GLES

/* (platform.h first, as sdl_platform.c has it: on Windows it settles the
Win32 names before SDL_opengl.h's windows.h) */
#include "platform.h"
#include "sdl_platform.h"
#include "gl.h"
#include "port_config.h"
#include "xgpu.h"
#include "vr_fingers.h"
#include "vr_input.h"
#include "vr_keep.h"
#include "vr_still.h"
#include "vr_window.h"
#include "vr_loading.h"
#include "vr_loading_gl.h"
#include "vr_trace.h"
#include "vr_visor.h"

#include <SDL3/SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define XR_NO_PROTOTYPES
#define XR_USE_GRAPHICS_API_OPENGL
#include "../../third_party/openxr/openxr/openxr.h"
#include "../../third_party/openxr/openxr/openxr_platform.h"
#include "../../third_party/openxr/openxr/openxr_loader_negotiation.h"

/* posix_vr.c, win32_vr.c: the active runtime's manifest (a UTF-8 path),
its library, and the session's binding to the current OpenGL context (an
XrGraphicsBinding*, or NULL) with the extension it needs besides
XR_KHR_opengl_enable (or NULL) */
int vr_platform_runtime_manifest(char *path, size_t size);
void *vr_platform_library_open(const char *path);
void *vr_platform_library_symbol(void *library, const char *name);
const char *vr_platform_graphics_extension(void);
const void *vr_platform_graphics_binding(void);

/* ---------- constants */

/* the image formats, as OpenGL numbers them */
#define VR_FORMAT_SRGB8_ALPHA8 0x8C43
#define VR_FORMAT_RGBA8 0x8058

/* the HUD's and the flat screen's image */
#define VR_PANEL_WIDTH 1280
#define VR_PANEL_HEIGHT 960
/* the visor's image, and how far ahead of the head it is held, in metres */
#define VR_VISOR_WIDTH 1600
#define VR_VISOR_HEIGHT 1200
#define VR_VISOR_DISTANCE 2.0f
/* a menu's panel or the flat screen not shown for this many frames (half
a second at 90 a second) is placed again ahead of the head */
#define VR_PLACE_AGAIN 45
/* the scope's (vr_view.c draws it this size) */
#define VR_SCOPE_SIZE 512
/* ... and the picture on a weapon's own screen (vr_scope_gl.c) */
#define VR_SCOPE_SCREEN_WIDTH 1024
#define VR_SCOPE_SCREEN_HEIGHT 512
/* the aiming reticle's, and how wide it looks (radians across) */
#define VR_RETICLE_SIZE 64
#define VR_RETICLE_ANGLE 0.035f
/* the reticle's image, and how wide the game's crosshair in it looks: the
tangent of half its width (its square, 128 of the HUD's 640 pixels across,
in the game's 70-degree field) */
#define VR_CROSSHAIR_SIZE 256
#define VR_CROSSHAIR_TANGENT 0.14f
/* the menus' pointing beam: its image, how thick it is (metres), how far it
reaches when it meets no panel, and how far short of the panel it stops
(layers have no depth: one through another is hidden in it) */
#define VR_BEAM_WIDTH 16
#define VR_BEAM_LENGTH 256
#define VR_BEAM_THICKNESS 0.005f
#define VR_BEAM_REACH 1.5f
#define VR_BEAM_SHORT 0.02f

#define VR_SWAPCHAIN_IMAGES 8
/* the refresh rates a headset lists, and the vertices of what a lens hides,
at most (a runtime's lists are not trusted further) */
#define VR_REFRESH_RATES 32
#define VR_HIDDEN_VERTICES 60000

#define VR_DEGREES 0.017453292519943

#define VR_COUNT(array) (sizeof(array) / sizeof((array)[0]))

/* ---------- the runtime's functions */

#define VR_GLOBAL_FUNCTIONS(F) \
	F(xrEnumerateInstanceExtensionProperties) \
	F(xrCreateInstance)

#define VR_INSTANCE_FUNCTIONS(F) \
	F(xrDestroyInstance) \
	F(xrGetInstanceProperties) \
	F(xrResultToString) \
	F(xrPollEvent) \
	F(xrGetSystem) \
	F(xrGetSystemProperties) \
	F(xrEnumerateViewConfigurationViews) \
	F(xrGetOpenGLGraphicsRequirementsKHR) \
	F(xrCreateSession) \
	F(xrDestroySession) \
	F(xrBeginSession) \
	F(xrEndSession) \
	F(xrRequestExitSession) \
	F(xrCreateReferenceSpace) \
	F(xrDestroySpace) \
	F(xrLocateSpace) \
	F(xrLocateViews) \
	F(xrEnumerateSwapchainFormats) \
	F(xrCreateSwapchain) \
	F(xrDestroySwapchain) \
	F(xrEnumerateSwapchainImages) \
	F(xrAcquireSwapchainImage) \
	F(xrWaitSwapchainImage) \
	F(xrReleaseSwapchainImage) \
	F(xrWaitFrame) \
	F(xrBeginFrame) \
	F(xrEndFrame) \
	F(xrStringToPath) \
	F(xrPathToString) \
	F(xrCreateActionSet) \
	F(xrCreateAction) \
	F(xrSuggestInteractionProfileBindings) \
	F(xrAttachSessionActionSets) \
	F(xrCreateActionSpace) \
	F(xrSyncActions) \
	F(xrGetActionStateBoolean) \
	F(xrGetActionStateFloat) \
	F(xrGetActionStateVector2f) \
	F(xrApplyHapticFeedback) \
	F(xrGetCurrentInteractionProfile)

/* (of extensions a runtime may not have: NULL without them) */
#define VR_OPTIONAL_FUNCTIONS(F) \
	F(xrGetVisibilityMaskKHR) \
	F(xrEnumerateDisplayRefreshRatesFB) \
	F(xrRequestDisplayRefreshRateFB)

#define VR_DECLARE(name) static PFN_##name name;
VR_GLOBAL_FUNCTIONS(VR_DECLARE)
VR_INSTANCE_FUNCTIONS(VR_DECLARE)
VR_OPTIONAL_FUNCTIONS(VR_DECLARE)
#undef VR_DECLARE

/* ---------- structures */

/* the controllers' actions, each with a subaction path for either hand */
enum
{
	_vr_action_grip_pose,
	_vr_action_aim_pose,
	_vr_action_haptic,
	_vr_action_trigger,
	_vr_action_squeeze,
	_vr_action_stick,
	_vr_action_stick_click,
	_vr_action_lower,
	_vr_action_upper,
	_vr_action_menu,
	/* a trackpad where the controller has no two face buttons
	(vr_trackpad_button), and its click */
	_vr_action_pad,
	_vr_action_pad_click,
	/* what is felt of the fingers (vr_fingers.c): the index on the trigger,
	near it, how it lies there; the thumb on each of its places
	(VR_THUMB_STICK and the rest, in their order), and near them */
	_vr_action_index_touch,
	_vr_action_index_near,
	_vr_action_index_curl,
	_vr_action_index_slide,
	_vr_action_thumb_touch,
	_vr_action_thumb_near = _vr_action_thumb_touch + VR_THUMB_PLACES,
	VR_ACTION_COUNT
};

struct vr_swapchain
{
	XrSwapchain handle;
	long width, height;
	unsigned long image_count;
	GLuint images[VR_SWAPCHAIN_IMAGES];
	int acquired;
	unsigned long index;
	/* what it was given last, kept for the window (vr_release_shown) */
	GLuint shown;
};

static struct
{
	void *library;
	PFN_xrGetInstanceProcAddr get_instance_proc_address;
	XrInstance instance;
	/* those of vr_finger_extensions enabled, a bit each */
	int finger_extensions;
	XrSystemId system;
	XrSession session;
	XrSpace local, view;
	/* the runtime's LOCAL, which `local` is until vr_recentre moves it; the
	recentre asked for, and whether `local` is moved */
	XrSpace runtime_local;
	int recentre, recentred;
	/* the floor's space (STAGE), where the runtime has one */
	XrSpace stage;
	/* the hands out of the sensors' sight for a moment */
	struct vr_keep keep;

	/* the controllers' actions (vr_create_actions): each per hand */
	XrActionSet action_set;
	XrAction actions[VR_ACTION_COUNT];
	XrPath hand_paths[VR_HAND_COUNT];
	XrSpace grip_spaces[VR_HAND_COUNT], aim_spaces[VR_HAND_COUNT];
	/* the buttons held last frame, for the triggers' and grips' hysteresis */
	unsigned long held[VR_HAND_COUNT];
	/* the button each trackpad's click is, till let go (vr_trackpad_button) */
	unsigned long pad_button[VR_HAND_COUNT];
	int grips_kept;
	/* each hand's aim pose was logged against its grip's pointing */
	int aim_logged[VR_HAND_COUNT];
	XrSessionState state;
	int running, exiting, lost;
	int64_t format;

	struct vr_swapchain eyes[2], panel, visor, scope, reticle[VR_RETICLE_COUNT], beam;
	/* the reticles' pictures, white and red (vr_reticle_pictures), and each
	weapon's crosshair this frame (vr_resolve_reticle), in place of them */
	GLuint reticle_pictures[2];
	GLuint crosshair[VR_RETICLE_COUNT];
	int crosshair_drawn[VR_RETICLE_COUNT];
	/* the beam's picture (vr_beam_picture) */
	GLuint beam_picture;
	GLuint framebuffers[2];
	GLuint mirror;
	long mirror_width, mirror_height;
	GLuint panel_program, lens_program, vertex_array;
	/* the visor (vr_visor.c): its program (0 without it), its shape and what
	that was made for, and whether this frame has one */
	GLuint visor_program;
	struct vr_visor visor_shape;
	float visor_spread, visor_size;
	int visor_drawn;
	/* the comfort vignette's program (0 without one), its uniforms, and this
	frame's amount (vr_vignette) */
	GLuint vignette_program;
	GLint vignette_bounds, vignette_radii;
	float vignette;
	/* the window's picture (vr_window.c): the steady camera; the eye it is from,
	whether it is both eyes' together, and which are kept for it (bits); and
	whether the HUD is over it. All but the camera are this frame's */
	struct vr_window window;
	int window_eye, window_both, window_kept, window_hud;
	/* a level's loading (vr_loading_at): this frame is one's, the ring
	(vr_loading.c), its program made at its first use, and when it was last
	stepped */
	int loading_now;
	struct vr_loading loading;
	Uint64 loading_when;
	GLuint loading_program;
	GLint loading_rows, loading_place, loading_rays, loading_state;
	int loading_tried;
	float loading_left;
	/* the still edges (vr_still_edges): their programs (0 without them), one
	that keeps an eye's picture and one that draws the edges from what is
	kept, half the eye's size each way, with the eye's turn then */
	struct vr_still still;
	float still_amount, still_turn;
	GLuint still_keep_program, still_edges_program, still_near_program, still_sampler;
	GLint still_keep_bounds, still_keep_scale;
	GLint still_bounds, still_scale, still_turns, still_middle, still_shape;
	GLuint still_pictures[2][2];
	long still_width, still_height;
	float still_orientation[2][2][4];

	/* this frame */
	XrFrameState frame_state;
	int frame_begun, eyes_drawn[2];
	XrView views[2];
	struct vr_frame frame;
	/* the last frame's display time, for vr_frame_seconds */
	XrTime last_display_time;
	double display_seconds;
	/* the head's last tracked position (kept while tracking has only the
	head's turn) */
	float positions[3][3];
	int positions_valid;
	unsigned long frames, frames_without_eyes;
	/* the reticles this frame: whether placed, where, and whether over a
	target */
	int reticle_placed[VR_RETICLE_COUNT], reticle_target[VR_RETICLE_COUNT];
	/* the eyes are black for this many seconds more (vr_blink) */
	float blink;
	float reticle_position[VR_RETICLE_COUNT][3];
	/* the scope's image is drawn this frame, where it is held, its width */
	int scope_drawn;
	/* its image is held from the world's picture to the zoomed view's over
	it (vr_scope_finish), and the picture of that view */
	int scope_held;
	GLuint scope_view;
	/* the picture is on the weapon's own screen instead, which is this */
	int scope_on_screen;
	GLuint scope_screen;
	struct vr_pose scope_pose;
	float scope_width;
	float scope_light; /* (vr_scope_light) */
	/* the panel shown last, in LOCAL space, and its size (vr_panel_pose) */
	int panel_shown;
	/* the menus' panel over the game [1], and the flat screen [2]: placed as
	each comes up (not shown for VR_PLACE_AGAIN frames, or after a
	recentre), where the head then faced */
	int menu_placed[3];
	unsigned long menu_recentres[3];
	unsigned long menu_shown[3];
	struct vr_pose menu_pose[3];
	struct vr_pose panel_pose;
	float panel_size[2];

	/* the runtime takes an OpenGL image's rows from the top, as Direct3D's
	(vr.image_rows; SteamVR's), not from the bottom as OpenGL and OpenXR keep
	them: what is written into its images is turned over */
	int rows_from_top;

	/* what each lens hides (XR_KHR_visibility_mask), its triangles drawn nearest
	as an eye's picture starts, so that nothing behind them is shaded */
	GLuint hidden_program, hidden_arrays[2], hidden_buffers[2];
	GLint hidden_bounds, hidden_depth;
	GLsizei hidden_vertices[2];
	int hidden_drawn;
	/* the eyes' recommended and largest sizes, and the vr.resolution_scale they
	are of */
	long eyes_recommended[2], eyes_maximum[2];
	double eyes_scale;
	/* the vr.refresh_rate last asked for (XR_FB_display_refresh_rate), and it
	has been asked for in this session */
	float refresh_rate;
	int refresh_rate_asked;

	/* debug.vr_simulate: a headset of the game's own, without a runtime
	(its images plain textures) */
	int simulated;
	/* debug.vr_dump_frame: the stereo frames begun, and whether this one's
	images are written */
	unsigned long stereo_frames;
	int dumping;
} vr;

static int vr_failed;
/* why, in the player's words (vr_failure) */
static const char *vr_failed_why;

/* ---------- the manifest */

/* the string value of "key" in a JSON document (a runtime manifest: its
runtime.name and runtime.library_path), decoded into UTF-8; 1 if found and
it fits */
static int vr_manifest_string(const char *text, const char *key, char *out, size_t size)
{
	size_t key_length = strlen(key), used = 0;
	const char *at = text;

	if (!size)
		return 0;
	while ((at = strstr(at, key)) != NULL)
	{
		const char *value = at + key_length;

		if (at == text || at[-1] != '"' || *value != '"')
		{
			at++;
			continue;
		}
		value++;
		while (*value == ' ' || *value == '\t' || *value == '\r' || *value == '\n')
			value++;
		if (*value != ':')
		{
			at++;
			continue;
		}
		value++;
		while (*value == ' ' || *value == '\t' || *value == '\r' || *value == '\n')
			value++;
		if (*value != '"')
			return 0;
		value++;
		while (*value && *value != '"')
		{
			unsigned long code = (unsigned char)*value++;

			/* (the text's own bytes, UTF-8 already, pass as they are) */
			if (code == '\\')
			{
				char escaped = *value++;

				switch (escaped)
				{
				case '"': case '\\': case '/': code = (unsigned char)escaped; break;
				case 'b': code = '\b'; break;
				case 'f': code = '\f'; break;
				case 'n': code = '\n'; break;
				case 'r': code = '\r'; break;
				case 't': code = '\t'; break;
				case 'u':
				{
					int digit;

					code = 0;
					for (digit = 0; digit < 4; digit++)
					{
						char c = *value++;

						code <<= 4;
						if (c >= '0' && c <= '9')
							code |= (unsigned long)(c - '0');
						else if (c >= 'a' && c <= 'f')
							code |= (unsigned long)(c - 'a' + 10);
						else if (c >= 'A' && c <= 'F')
							code |= (unsigned long)(c - 'A' + 10);
						else
							return 0;
					}
					/* (a surrogate pair's halves are not paths' characters
					a manifest needs) */
					if (!code || (code >= 0xD800 && code <= 0xDFFF))
						return 0;
					/* the code point in UTF-8 */
					if (code >= 0x800)
					{
						if (used + 3 >= size)
							return 0;
						out[used++] = (char)(0xE0 | (code >> 12));
						out[used++] = (char)(0x80 | ((code >> 6) & 0x3F));
						code = 0x80 | (code & 0x3F);
					}
					else if (code >= 0x80)
					{
						if (used + 2 >= size)
							return 0;
						out[used++] = (char)(0xC0 | (code >> 6));
						code = 0x80 | (code & 0x3F);
					}
					break;
				}
				default:
					return 0;
				}
			}
			if (used + 1 >= size)
				return 0;
			out[used++] = (char)code;
		}
		if (*value != '"')
			return 0;
		out[used] = '\0';
		return 1;
	}
	return 0;
}

/* the runtime library's path from its manifest's: a bare file name is
looked for as the system looks for libraries; any other relative path is
from the manifest's folder. 1 if it fits */
static int vr_manifest_library_path(const char *manifest, const char *library, char *out, size_t size)
{
	const char *separator = NULL, *at;
	size_t folder;
	int absolute = library[0] == '/' || library[0] == '\\' ||
		(((library[0] | 0x20) >= 'a' && (library[0] | 0x20) <= 'z') && library[1] == ':');

	if (absolute || (!strchr(library, '/') && !strchr(library, '\\')))
	{
		if (strlen(library) >= size)
			return 0;
		strcpy(out, library);
		return 1;
	}
	for (at = manifest; *at; at++)
	{
		if (*at == '/' || *at == '\\')
			separator = at;
	}
	folder = separator ? (size_t)(separator - manifest) + 1 : 0;
	if (folder + strlen(library) >= size)
		return 0;
	memcpy(out, manifest, folder);
	strcpy(out + folder, library);
	return 1;
}

/* ---------- the runtime */

static const char *vr_result(XrResult result)
{
	static char text[XR_MAX_RESULT_STRING_SIZE];

	if (vr.instance != XR_NULL_HANDLE && xrResultToString &&
		XR_SUCCEEDED(xrResultToString(vr.instance, result, text)))
	{
		return text;
	}
	snprintf(text, sizeof(text), "XrResult %d", (int)result);
	return text;
}

static int vr_check(XrResult result, const char *what)
{
	if (XR_SUCCEEDED(result))
		return 1;
	platform_log("vr: %s failed: %s", what, vr_result(result));
	return 0;
}

/* the runtime's library and its xrGetInstanceProcAddr */
static int vr_load_runtime(void)
{
	char manifest_path[1024], library_path[1024], library[1024], name[256];
	char *manifest;
	size_t manifest_size;
	PFN_xrNegotiateLoaderRuntimeInterface negotiate;

	if (!vr_platform_runtime_manifest(manifest_path, sizeof(manifest_path)))
	{
		platform_log("vr: no OpenXR runtime is installed for 32-bit programs (refer to \"VR\" in port/linux/README.md)");
		vr_failed_why = "No OpenXR runtime is installed. Install the headset's own program (Meta's app, or SteamVR) "
			"and make it the active OpenXR runtime in its settings.";
		return 0;
	}
	manifest = config_file_read(manifest_path, &manifest_size);
	if (!manifest)
	{
		platform_log("vr: cannot read the OpenXR runtime's manifest %s", manifest_path);
		return 0;
	}
	if (!vr_manifest_string(manifest, "name", name, sizeof(name)))
		strcpy(name, "an unnamed runtime");
	if (!vr_manifest_string(manifest, "library_path", library, sizeof(library)) ||
		!vr_manifest_library_path(manifest_path, library, library_path, sizeof(library_path)))
	{
		platform_log("vr: the OpenXR runtime's manifest %s names no library", manifest_path);
		free(manifest);
		return 0;
	}
	free(manifest);
	platform_log("vr: OpenXR runtime %s (%s)", name, library_path);
	vr.library = vr_platform_library_open(library_path);
	if (!vr.library)
		return 0;
	negotiate = (PFN_xrNegotiateLoaderRuntimeInterface)vr_platform_library_symbol(vr.library,
		"xrNegotiateLoaderRuntimeInterface");
	if (negotiate)
	{
		XrNegotiateLoaderInfo loader;
		XrNegotiateRuntimeRequest request;

		memset(&loader, 0, sizeof(loader));
		memset(&request, 0, sizeof(request));
		loader.structType = XR_LOADER_INTERFACE_STRUCT_LOADER_INFO;
		loader.structVersion = XR_LOADER_INFO_STRUCT_VERSION;
		loader.structSize = sizeof(loader);
		loader.minInterfaceVersion = 1;
		loader.maxInterfaceVersion = XR_CURRENT_LOADER_RUNTIME_VERSION;
		loader.minApiVersion = XR_MAKE_VERSION(1, 0, 0);
		loader.maxApiVersion = XR_MAKE_VERSION(1, 0x3FF, 0xFFF);
		request.structType = XR_LOADER_INTERFACE_STRUCT_RUNTIME_REQUEST;
		request.structVersion = XR_RUNTIME_INFO_STRUCT_VERSION;
		request.structSize = sizeof(request);
		if (!XR_SUCCEEDED(negotiate(&loader, &request)) || !request.getInstanceProcAddr)
		{
			platform_log("vr: the OpenXR runtime refused the loader's interface");
			return 0;
		}
		vr.get_instance_proc_address = request.getInstanceProcAddr;
	}
	else
	{
		/* (runtimes from before the negotiation export it themselves) */
		vr.get_instance_proc_address = (PFN_xrGetInstanceProcAddr)vr_platform_library_symbol(vr.library,
			"xrGetInstanceProcAddr");
	}
	if (!vr.get_instance_proc_address)
	{
		platform_log("vr: the OpenXR runtime has no xrGetInstanceProcAddr");
		return 0;
	}
#define VR_RESOLVE(name) \
	if (!XR_SUCCEEDED(vr.get_instance_proc_address(XR_NULL_HANDLE, #name, (PFN_xrVoidFunction *)&name)) || !name) \
	{ \
		platform_log("vr: the OpenXR runtime has no " #name); \
		return 0; \
	}
	VR_GLOBAL_FUNCTIONS(VR_RESOLVE)
#undef VR_RESOLVE
	return 1;
}

/* vr.image_rows: "auto" takes the rows from the top for SteamVR (its
OpenXR runtime shows an OpenGL image upside down, where Meta's shows it as
the specification has it), from the bottom for any other */
static void vr_image_rows(const char *runtime_name)
{
	const char *rows = config_string("vr.image_rows");

	if (rows && !strcmp(rows, "top"))
		vr.rows_from_top = 1;
	else if (rows && !strcmp(rows, "bottom"))
		vr.rows_from_top = 0;
	else
		vr.rows_from_top = runtime_name && !strncmp(runtime_name, "SteamVR", 7);
	if (vr.rows_from_top)
		platform_log("vr: the runtime's images are written with their rows from the top (vr.image_rows)");
}

/* the extensions by which controllers feel more of the fingers, each enabled
where the runtime has it */
enum
{
	_vr_fingers_near,
	_vr_fingers_pro,
	_vr_fingers_plus
};

static const char *const vr_finger_extensions[] =
{
	XR_FB_TOUCH_CONTROLLER_PROXIMITY_EXTENSION_NAME,
	XR_FB_TOUCH_CONTROLLER_PRO_EXTENSION_NAME,
	XR_META_TOUCH_CONTROLLER_PLUS_EXTENSION_NAME,
};

static int vr_create_instance(void)
{
	XrExtensionProperties *extensions;
	uint32_t count = 0, index;
	int opengl = 0, binding = 0, hidden = 0, refresh = 0, felt;
	const char *enabled[4 + VR_COUNT(vr_finger_extensions)], *binding_extension = vr_platform_graphics_extension();
	XrInstanceCreateInfo create;
	XrInstanceProperties properties;
	XrResult result;

	vr.finger_extensions = 0;
	if (!vr_check(xrEnumerateInstanceExtensionProperties(NULL, 0, &count, NULL), "listing the extensions"))
		return 0;
	extensions = calloc(count ? count : 1, sizeof(*extensions));
	if (!extensions)
		return 0;
	for (index = 0; index < count; index++)
		extensions[index].type = XR_TYPE_EXTENSION_PROPERTIES;
	if (!vr_check(xrEnumerateInstanceExtensionProperties(NULL, count, &count, extensions), "listing the extensions"))
	{
		free(extensions);
		return 0;
	}
	for (index = 0; index < count; index++)
	{
		if (!strcmp(extensions[index].extensionName, XR_KHR_OPENGL_ENABLE_EXTENSION_NAME))
			opengl = 1;
		if (binding_extension && !strcmp(extensions[index].extensionName, binding_extension))
			binding = 1;
		if (!strcmp(extensions[index].extensionName, XR_KHR_VISIBILITY_MASK_EXTENSION_NAME))
			hidden = 1;
		if (!strcmp(extensions[index].extensionName, XR_FB_DISPLAY_REFRESH_RATE_EXTENSION_NAME))
			refresh = 1;
		for (felt = 0; felt < (int)VR_COUNT(vr_finger_extensions); felt++)
		{
			if (!strcmp(extensions[index].extensionName, vr_finger_extensions[felt]))
				vr.finger_extensions |= 1 << felt;
		}
	}
	free(extensions);
	if (!opengl)
	{
		platform_log("vr: the OpenXR runtime cannot draw with OpenGL (XR_KHR_opengl_enable): "
			"refer to \"VR\" in port/linux/README.md");
		vr_failed_why = "The active OpenXR runtime cannot show this game's pictures (it takes no OpenGL): make "
			"Meta's or SteamVR the active one.";
		return 0;
	}
	if (binding_extension && !binding)
	{
		platform_log("vr: the OpenGL context is EGL's, and the OpenXR runtime has no %s", binding_extension);
		return 0;
	}
	platform_log("vr: fingers felt: touch%s%s%s", vr.finger_extensions & (1 << _vr_fingers_near) ? ", proximity" : "",
		vr.finger_extensions & (1 << _vr_fingers_pro) ? ", Touch Pro" : "",
		vr.finger_extensions & (1 << _vr_fingers_plus) ? ", Touch Plus" : "");
	count = 0;
	enabled[count++] = XR_KHR_OPENGL_ENABLE_EXTENSION_NAME;
	if (binding_extension)
		enabled[count++] = binding_extension;
	if (hidden)
		enabled[count++] = XR_KHR_VISIBILITY_MASK_EXTENSION_NAME;
	if (refresh)
		enabled[count++] = XR_FB_DISPLAY_REFRESH_RATE_EXTENSION_NAME;
	for (felt = 0; felt < (int)VR_COUNT(vr_finger_extensions); felt++)
	{
		if (vr.finger_extensions & (1 << felt))
			enabled[count++] = vr_finger_extensions[felt];
	}
	memset(&create, 0, sizeof(create));
	create.type = XR_TYPE_INSTANCE_CREATE_INFO;
	strcpy(create.applicationInfo.applicationName, "OpenCE");
	create.applicationInfo.applicationVersion = 1;
	strcpy(create.applicationInfo.engineName, "OpenCE");
	create.applicationInfo.engineVersion = 1;
	create.applicationInfo.apiVersion = XR_MAKE_VERSION(1, 0, 0);
	create.enabledExtensionCount = count;
	create.enabledExtensionNames = enabled;
	result = xrCreateInstance(&create, &vr.instance);
	if (result == XR_ERROR_RUNTIME_UNAVAILABLE)
	{
		platform_log("vr: the OpenXR runtime is not running (start Meta's app or SteamVR first)");
		vr_failed_why = "The headset's program is not running: start Meta's app or SteamVR.";
		return 0;
	}
	if (!vr_check(result, "xrCreateInstance"))
		return 0;
#define VR_RESOLVE(name) \
	if (!XR_SUCCEEDED(vr.get_instance_proc_address(vr.instance, #name, (PFN_xrVoidFunction *)&name)) || !name) \
	{ \
		platform_log("vr: the OpenXR runtime has no " #name); \
		return 0; \
	}
	VR_INSTANCE_FUNCTIONS(VR_RESOLVE)
#undef VR_RESOLVE
#define VR_RESOLVE(name) \
	if (!XR_SUCCEEDED(vr.get_instance_proc_address(vr.instance, #name, (PFN_xrVoidFunction *)&name))) \
		name = NULL;
	if (hidden)
	{
		VR_RESOLVE(xrGetVisibilityMaskKHR)
	}
	if (refresh)
	{
		VR_RESOLVE(xrEnumerateDisplayRefreshRatesFB)
		VR_RESOLVE(xrRequestDisplayRefreshRateFB)
	}
#undef VR_RESOLVE
	memset(&properties, 0, sizeof(properties));
	properties.type = XR_TYPE_INSTANCE_PROPERTIES;
	properties.runtimeName[0] = '\0';
	if (XR_SUCCEEDED(xrGetInstanceProperties(vr.instance, &properties)))
	{
		platform_log("vr: %s %u.%u.%u", properties.runtimeName, XR_VERSION_MAJOR(properties.runtimeVersion),
			XR_VERSION_MINOR(properties.runtimeVersion), XR_VERSION_PATCH(properties.runtimeVersion));
	}
	vr_image_rows(properties.runtimeName);
	return 1;
}

static int vr_create_swapchain(struct vr_swapchain *swapchain, long width, long height)
{
	XrSwapchainCreateInfo create;
	XrSwapchainImageOpenGLKHR images[VR_SWAPCHAIN_IMAGES];
	uint32_t count = 0, index;

	memset(&create, 0, sizeof(create));
	create.type = XR_TYPE_SWAPCHAIN_CREATE_INFO;
	create.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT;
	create.format = vr.format;
	create.sampleCount = 1;
	create.width = (uint32_t)width;
	create.height = (uint32_t)height;
	create.faceCount = 1;
	create.arraySize = 1;
	create.mipCount = 1;
	if (!vr_check(xrCreateSwapchain(vr.session, &create, &swapchain->handle), "xrCreateSwapchain") ||
		!vr_check(xrEnumerateSwapchainImages(swapchain->handle, 0, &count, NULL), "listing a swapchain's images"))
	{
		return 0;
	}
	if (count > VR_SWAPCHAIN_IMAGES)
	{
		platform_log("vr: a swapchain of %u images, more than %d", count, VR_SWAPCHAIN_IMAGES);
		return 0;
	}
	for (index = 0; index < count; index++)
	{
		memset(&images[index], 0, sizeof(images[index]));
		images[index].type = XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_KHR;
	}
	if (!vr_check(xrEnumerateSwapchainImages(swapchain->handle, count, &count,
		(XrSwapchainImageBaseHeader *)images), "listing a swapchain's images"))
	{
		return 0;
	}
	for (index = 0; index < count; index++)
		swapchain->images[index] = images[index].image;
	swapchain->image_count = count;
	swapchain->width = width;
	swapchain->height = height;
	return 1;
}

/* the panel's program: the HUD over a clear ground, its alpha made from its
brightness (the game draws the HUD's colours over the world as light; over
black, how bright a pixel is says how much of it there is). It draws with
the game's glClipControl(GL_UPPER_LEFT) (d3d8_gl.c), which puts clip space's
top in the image's row 0: so the picture's row 0, its top, is sampled for
the image's last row, the top as OpenGL and the runtime keep it (`rows`
-1 turns it over, for a runtime that takes the rows from the top). */
/* the panel's and the vignette's vertices: a triangle over the whole image,
`position` the picture's place in it (0 to 1, from its top left as the
image is shown: the game's glClipControl(GL_UPPER_LEFT) puts clip space's
top in row 0, the shown image's bottom, for either `rows`) */
static const char *const vr_image_vertex_text =
	"#version 330 core\n"
	"uniform float rows;\n"
	"out vec2 position;\n"
	"void main()\n"
	"{\n"
	"	vec2 corner = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));\n"
	"	position = corner;\n"
	"	gl_Position = vec4(corner.x * 2.0 - 1.0, (corner.y * 2.0 - 1.0) * rows, 0.0, 1.0);\n"
	"}\n";

static void vr_window_begin(void);
static GLuint vr_image_program(const char *fragment_text, const char *what);
static GLuint vr_build_program(const char *vertex_text, const char *fragment_text, const char *what);

static GLuint vr_panel_program(void)
{
	static const char *const fragment_text =
		"#version 330 core\n"
		"uniform sampler2D picture;\n"
		"in vec2 position;\n"
		"out vec4 colour;\n"
		"void main()\n"
		"{\n"
		"	vec3 c = texture(picture, position).rgb;\n"
		"	colour = vec4(c, max(c.r, max(c.g, c.b)));\n"
		"}\n";
	GLuint program = vr_image_program(fragment_text, "the panel's");

	if (!program)
		return 0;
	glUseProgram(program);
	glUniform1i(glGetUniformLocation(program, "picture"), 0);
	glUseProgram(0);
	return program;
}

/* the lens of a zoomed weapon without a screen of its own: round, in a dark
rim, laid over the picture drawn in its square. First the colours, each as
much of itself as the lens is clear there, then the lens's own alpha */
static GLuint vr_lens_program(void)
{
	static const char *const fragment_text =
		"#version 330 core\n"
		"uniform int shape;\n"
		"uniform float light;\n"
		"in vec2 position;\n"
		"out vec4 colour;\n"
		"void main()\n"
		"{\n"
		"	float away = length(position * 2.0 - 1.0), pixel = fwidth(away);\n"
		"	float whole = 1.0 - smoothstep(1.0 - 2.0 * pixel, 1.0, away);\n"
		"	float clear = 1.0 - smoothstep(0.94 - pixel, 0.94 + pixel, away);\n"
		"	float edge = smoothstep(0.90, 0.94, away);\n"
		"	float ring = exp(-pow((away - 0.955) / 0.022, 2.0)) * light * whole;\n"
		"	vec3 lit = vec3(0.22, 0.62, 0.85) * ring;\n"
		"	colour = shape == 1 ? vec4(whole) : shape == 2 ? vec4(lit, 0.6 * ring + 0.08 * light * whole) :\n"
		"		vec4(vec3(0.05) * (1.0 - clear) * whole + lit * 0.5, clear * (1.0 - 0.45 * edge));\n"
		"}\n";

	return vr_image_program(fragment_text, "the lens's");
}

/* the HUD's fixed pieces on the visor (vr_visor.c): a pixel's ray from the
eyes meets the piece on its side of the view, and shows what is there in the
game's picture (four of its places, which is finer than the image) */
static GLuint vr_visor_program(void)
{
	static const char *const fragment_text =
		"#version 330 core\n"
		"uniform sampler2D picture;\n"
		/* (each piece's right, up and ahead; its corner's x and y last in the
		first two) */
		"uniform vec4 pieces[18];\n"
		"uniform vec2 spans;\n"
		"uniform float units;\n"
		"uniform float middle;\n"
		"in vec2 position;\n"
		"out vec4 colour;\n"
		"const vec2 screen = vec2(640.0, 480.0);\n"
		"const vec2 cells = vec2(3.0, 2.0);\n"
		"vec3 seen(vec2 place)\n"
		"{\n"
		"	vec2 slope = vec2(place.x * 2.0 - 1.0, 1.0 - place.y * 2.0) * spans;\n"
		"	vec2 cell = vec2(slope.x < -middle ? 0.0 : slope.x > middle ? 2.0 : 1.0, slope.y > 0.0 ? 0.0 : 1.0);\n"
		"	int piece = int(cell.x + cell.y * 3.0) * 3;\n"
		"	vec3 ray = vec3(slope, -1.0);\n"
		"	vec2 across = vec2(dot(ray, pieces[piece].xyz), -dot(ray, pieces[piece + 1].xyz));\n"
		"	vec2 corner = vec2(pieces[piece].w, pieces[piece + 1].w);\n"
		"	vec2 texel = (corner + across / dot(ray, pieces[piece + 2].xyz) * units) / screen;\n"
		"	vec2 inside = texel * cells - cell;\n"
		"	if (any(lessThan(inside, vec2(0.0))) || any(greaterThan(inside, vec2(1.0))))\n"
		"		return vec3(0.0);\n"
		"	return textureLod(picture, texel, 0.0).rgb;\n"
		"}\n"
		"void main()\n"
		"{\n"
		"	vec2 near = vec2(dFdx(position.x), dFdy(position.y)) * 0.25;\n"
		"	vec3 c = (seen(position + near) + seen(position - near) + seen(position + vec2(near.x, -near.y)) +\n"
		"		seen(position + vec2(-near.x, near.y))) * 0.25;\n"
		"	colour = vec4(c, max(c.r, max(c.g, c.b)));\n"
		"}\n";
	GLuint program = vr_image_program(fragment_text, "the visor's");

	if (!program)
		return 0;
	glUseProgram(program);
	glUniform1i(glGetUniformLocation(program, "picture"), 0);
	glUseProgram(0);
	return program;
}

/* the comfort vignette over an eye's image: black, as dense as the slope
of a pixel's ray from the eye's axis (its tangents, from the eye's field:
`bounds` left, right, down, up) is past the clear field's (`radii`, its
edge and the dark's) */
static GLuint vr_vignette_program(void)
{
	static const char *const fragment_text =
		"#version 330 core\n"
		"uniform vec4 bounds;\n"
		"uniform vec2 radii;\n"
		"in vec2 position;\n"
		"out vec4 colour;\n"
		"void main()\n"
		"{\n"
		"	vec2 slope = vec2(mix(bounds.x, bounds.y, position.x), mix(bounds.w, bounds.z, position.y));\n"
		"	colour = vec4(0.0, 0.0, 0.0, smoothstep(radii.x, radii.y, length(slope)));\n"
		"}\n";
	GLuint program = vr_image_program(fragment_text, "the vignette's");

	if (!program)
		return 0;
	vr.vignette_bounds = glGetUniformLocation(program, "bounds");
	vr.vignette_radii = glGetUniformLocation(program, "radii");
	return program;
}

/* what is nearer than this (metres) at the still edges is the game's own */
#define VR_STILL_NEAR "1.3"
/* a pixel's ray along the eye's axis from its place in the picture (from its
top left, as `position` is), and whether what is there is near */
#define VR_STILL_RAY_TEXT \
	"uniform sampler2D depths;\n" \
	"uniform vec4 bounds;\n" \
	"uniform vec2 scale;\n" \
	"in vec2 position;\n" \
	"out vec4 colour;\n" \
	"vec3 ray_of(vec2 place)\n" \
	"{\n" \
	"	return vec3(mix(bounds.x, bounds.y, place.x), mix(bounds.w, bounds.z, place.y), -1.0);\n" \
	"}\n" \
	"bool is_near(vec3 ray)\n" \
	"{\n" \
	"	return length(ray) < " VR_STILL_NEAR " * (texture(depths, position).r * scale.x + scale.y);\n" \
	"}\n"

/* the still edges' two programs (vr_still.c): an eye's picture kept, what is
near left out of it (its alpha 0, the colours by it), its first row the
picture's top; and the edges over an eye's image. There a pixel past the
clear field (`middle` its direction, `shape` the cosines of its edge and of
where the edges are whole, and the newest picture's part) looks up where its
ray was in each picture kept (`turns`, from this eye's space to that
picture's). Which of the two it is, and how far the field is clear, is by the
pixel, not by mixing: two worlds mixed are seen as two */
static void vr_still_programs(void)
{
	static const char *const keep_text =
		"#version 330 core\n"
		"uniform sampler2D picture;\n"
		VR_STILL_RAY_TEXT
		"void main()\n"
		"{\n"
		"	colour = is_near(ray_of(position)) ? vec4(0.0) : vec4(texture(picture, position).rgb, 1.0);\n"
		"}\n";
	static const char *const edges_text =
		"#version 330 core\n"
		"uniform sampler2D newest, older;\n"
		"uniform vec4 turns[2];\n"
		"uniform vec4 middle, shape;\n"
		VR_STILL_RAY_TEXT
		"vec3 turned(vec4 q, vec3 v)\n"
		"{\n"
		"	return v + 2.0 * cross(q.xyz, cross(q.xyz, v) + q.w * v);\n"
		"}\n"
		"vec4 kept(sampler2D from, vec3 ray)\n"
		"{\n"
		"	vec2 slope = ray.xy / max(-ray.z, 0.01);\n"
		"	vec2 place = (slope - bounds.xw) / (bounds.yz - bounds.xw);\n"
		"	bool inside = ray.z < -0.01 && all(greaterThan(place, vec2(0.0))) && all(lessThan(place, vec2(1.0)));\n"
		"	return inside ? textureLod(from, place, 0.0) : vec4(0.0);\n"
		"}\n"
		"float grain(vec2 pixel)\n"
		"{\n"
		"	return fract(52.9829189 * fract(dot(pixel, vec2(0.06711056, 0.00583715))));\n"
		"}\n"
		"void main()\n"
		"{\n"
		"	vec3 ray = ray_of(position);\n"
		"	float along = dot(normalize(ray), middle.xyz);\n"
		"	if ((shape.x - along) <= grain(gl_FragCoord.xy + 37.0) * (shape.x - shape.y) || is_near(ray))\n"
		"		discard;\n"
		"	colour = grain(gl_FragCoord.xy) < shape.z ? kept(newest, turned(turns[0], ray)) :\n"
		"		kept(older, turned(turns[1], ray));\n"
		"	if (shape.w > 0.0 && colour.a == 0.0)\n"
		"		colour = kept(newest, turned(turns[0], ray));\n"
		"}\n";
	static const char *const near_text =
		"#version 330 core\n"
		"void main()\n"
		"{\n"
		"}\n";
	GLuint keep = vr_image_program(keep_text, "the still edges' picture's");
	GLuint edges = keep ? vr_image_program(edges_text, "the still edges'") : 0;
	GLuint near_program = edges ? vr_image_program(near_text, "the still edges' hands'") : 0;

	if (!near_program)
	{
		if (keep)
			glDeleteProgram(keep);
		if (edges)
			glDeleteProgram(edges);
		return;
	}
	glUseProgram(keep);
	/* (into the port's own texture, whose row 0 is the picture's top as the
	game's are, whichever way the runtime takes its images) */
	glUniform1f(glGetUniformLocation(keep, "rows"), -1.0f);
	glUniform1i(glGetUniformLocation(keep, "picture"), 0);
	glUniform1i(glGetUniformLocation(keep, "depths"), 1);
	vr.still_keep_bounds = glGetUniformLocation(keep, "bounds");
	vr.still_keep_scale = glGetUniformLocation(keep, "scale");
	glUseProgram(edges);
	glUniform1i(glGetUniformLocation(edges, "newest"), 0);
	glUniform1i(glGetUniformLocation(edges, "depths"), 1);
	glUniform1i(glGetUniformLocation(edges, "older"), 2);
	vr.still_bounds = glGetUniformLocation(edges, "bounds");
	vr.still_scale = glGetUniformLocation(edges, "scale");
	vr.still_turns = glGetUniformLocation(edges, "turns");
	vr.still_middle = glGetUniformLocation(edges, "middle");
	vr.still_shape = glGetUniformLocation(edges, "shape");
	glUseProgram(0);
	/* (a depth buffer's texture: one pixel, not several mixed) */
	glGenSamplers(1, &vr.still_sampler);
	glSamplerParameteri(vr.still_sampler, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	glSamplerParameteri(vr.still_sampler, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	glSamplerParameteri(vr.still_sampler, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glSamplerParameteri(vr.still_sampler, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	vr.still_keep_program = keep;
	vr.still_edges_program = edges;
	vr.still_near_program = near_program;
}

/* a program of vr_image_vertex_text's vertices and `fragment_text`, its
rows as the runtime takes them; 0 when it does not build */
static GLuint vr_image_program(const char *fragment_text, const char *what)
{
	GLuint program = vr_build_program(vr_image_vertex_text, fragment_text, what);

	if (!program)
		return 0;
	glUseProgram(program);
	glUniform1f(glGetUniformLocation(program, "rows"), vr.rows_from_top ? -1.0f : 1.0f);
	glUseProgram(0);
	return program;
}

/* a program of these two texts; 0 when it does not build */
static GLuint vr_build_program(const char *vertex_text, const char *fragment_text, const char *what)
{
	const char *const texts[2] = { vertex_text, fragment_text };
	const GLenum types[2] = { GL_VERTEX_SHADER, GL_FRAGMENT_SHADER };
	GLuint program = glCreateProgram(), shaders[2];
	GLint status = 0;
	int index;

	for (index = 0; index < 2; index++)
	{
		shaders[index] = glCreateShader(types[index]);
		glShaderSource(shaders[index], 1, &texts[index], NULL);
		glCompileShader(shaders[index]);
		glGetShaderiv(shaders[index], GL_COMPILE_STATUS, &status);
		if (!status)
		{
			char log[512];

			glGetShaderInfoLog(shaders[index], sizeof(log), NULL, log);
			platform_log("vr: %s shader: %s", what, log);
		}
		glAttachShader(program, shaders[index]);
	}
	glLinkProgram(program);
	for (index = 0; index < 2; index++)
		glDeleteShader(shaders[index]);
	glGetProgramiv(program, GL_LINK_STATUS, &status);
	if (!status)
	{
		platform_log("vr: %s program does not link", what);
		return 0;
	}
	return program;
}

/* what a lens hides: triangles in the plane a metre ahead, whose x and y are
the view's tangents, at the depth given (the game's clip space, y up, depth
0 to 1), black */
static GLuint vr_hidden_program(void)
{
	static const char *const vertex_text =
		"#version 330 core\n"
		"layout(location = 0) in vec2 tangent;\n"
		"uniform vec4 bounds;\n"
		"uniform float depth;\n"
		"void main()\n"
		"{\n"
		"	vec2 place = (tangent - bounds.xz) / (bounds.yw - bounds.xz);\n"
		"	gl_Position = vec4(place * 2.0 - 1.0, depth, 1.0);\n"
		"}\n";
	static const char *const fragment_text =
		"#version 330 core\n"
		"out vec4 colour;\n"
		"void main()\n"
		"{\n"
		"	colour = vec4(0.0, 0.0, 0.0, 1.0);\n"
		"}\n";
	GLuint program = vr_build_program(vertex_text, fragment_text, "the hidden area's");

	if (!program)
		return 0;
	vr.hidden_bounds = glGetUniformLocation(program, "bounds");
	vr.hidden_depth = glGetUniformLocation(program, "depth");
	return program;
}

/* an eye's triangles, (x, y) per vertex, for vr_hidden_draw */
static void vr_hidden_store(int eye, const float *triangles, GLsizei vertices)
{
	GLint bound = 0;

	if (!vr.hidden_program)
		return;
	if (!vr.hidden_arrays[eye])
	{
		glGenVertexArrays(1, &vr.hidden_arrays[eye]);
		glGenBuffers(1, &vr.hidden_buffers[eye]);
	}
	/* (the array holds the buffer: nothing else changes; a draw binds its own
	array, but the game's streams expect their buffer bound) */
	glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &bound);
	glBindVertexArray(vr.hidden_arrays[eye]);
	glBindBuffer(GL_ARRAY_BUFFER, vr.hidden_buffers[eye]);
	glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(vertices * 2 * sizeof(float)), triangles, GL_STATIC_DRAW);
	glEnableVertexAttribArray(0);
	glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, NULL);
	glBindBuffer(GL_ARRAY_BUFFER, (GLuint)bound);
	glBindVertexArray(0);
	vr.hidden_vertices[eye] = vertices;
}

/* what the runtime says each lens hides (none, where it says nothing). A
runtime's numbers are checked before they are drawn: one of them out of
range and that eye goes without */
static void vr_hidden_read(void)
{
	int eye;

	if (!xrGetVisibilityMaskKHR || !config_boolean("vr.visibility_mask"))
		return;
	for (eye = 0; eye < 2; eye++)
	{
		XrVisibilityMaskKHR mask;
		XrVector2f *vertices;
		uint32_t *indices;
		float *triangles;
		uint32_t index;
		int valid = 1;

		vr.hidden_vertices[eye] = 0;
		memset(&mask, 0, sizeof(mask));
		mask.type = XR_TYPE_VISIBILITY_MASK_KHR;
		if (!vr_check(xrGetVisibilityMaskKHR(vr.session, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, (uint32_t)eye,
			XR_VISIBILITY_MASK_TYPE_HIDDEN_TRIANGLE_MESH_KHR, &mask), "asking what a lens hides") ||
			!mask.vertexCountOutput || !mask.indexCountOutput || mask.indexCountOutput % 3 ||
			mask.vertexCountOutput > VR_HIDDEN_VERTICES || mask.indexCountOutput > VR_HIDDEN_VERTICES)
		{
			continue;
		}
		vertices = malloc(mask.vertexCountOutput * sizeof(*vertices));
		indices = malloc(mask.indexCountOutput * sizeof(*indices));
		triangles = malloc(mask.indexCountOutput * 2 * sizeof(*triangles));
		mask.vertexCapacityInput = mask.vertexCountOutput;
		mask.indexCapacityInput = mask.indexCountOutput;
		mask.vertices = vertices;
		mask.indices = indices;
		if (vertices && indices && triangles &&
			vr_check(xrGetVisibilityMaskKHR(vr.session, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, (uint32_t)eye,
			XR_VISIBILITY_MASK_TYPE_HIDDEN_TRIANGLE_MESH_KHR, &mask), "asking what a lens hides") &&
			mask.vertexCountOutput <= mask.vertexCapacityInput && mask.indexCountOutput <= mask.indexCapacityInput &&
			!(mask.indexCountOutput % 3))
		{
			for (index = 0; index < mask.indexCountOutput && valid; index++)
			{
				if (indices[index] >= mask.vertexCountOutput ||
					!vr_finite(&vertices[indices[index]].x, 1) || !vr_finite(&vertices[indices[index]].y, 1))
				{
					valid = 0;
					break;
				}
				triangles[index * 2] = vertices[indices[index]].x;
				triangles[index * 2 + 1] = vertices[indices[index]].y;
			}
			if (valid)
				vr_hidden_store(eye, triangles, (GLsizei)mask.indexCountOutput);
		}
		free(vertices);
		free(indices);
		free(triangles);
	}
	platform_log("vr: the lenses hide %d and %d triangles", (int)vr.hidden_vertices[0] / 3,
		(int)vr.hidden_vertices[1] / 3);
}

/* the eyes' size for vr.resolution_scale, which is returned as it was taken:
the runtime's recommended size times it */
static double vr_eyes_size(long *width, long *height)
{
	double scale = config_real("vr.resolution_scale");

	if (!(scale >= 0.5 && scale <= 2.0))
		scale = 1.0;
	*width = (long)(vr.eyes_recommended[0] * scale + 0.5);
	*height = (long)(vr.eyes_recommended[1] * scale + 0.5);
	if (*width > vr.eyes_maximum[0])
		*width = vr.eyes_maximum[0];
	if (*height > vr.eyes_maximum[1])
		*height = vr.eyes_maximum[1];
	/* (the game's 640x480 screen at the least) */
	if (*width < 640)
		*width = 640;
	if (*height < 480)
		*height = 480;
	return scale;
}

static int vr_create_drawing(long width, long height);
static int vr_create_actions(void);

/* LOCAL, with its origin at `origin` in the runtime's; 0, and as it was, if
the runtime does not make it */
static int vr_local_create(XrPosef const *origin)
{
	XrReferenceSpaceCreateInfo create;
	XrSpace space;

	memset(&create, 0, sizeof(create));
	create.type = XR_TYPE_REFERENCE_SPACE_CREATE_INFO;
	create.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL;
	create.poseInReferenceSpace = *origin;
	if (!vr_check(xrCreateReferenceSpace(vr.session, &create, &space), "placing the LOCAL space"))
		return 0;
	if (vr.local != XR_NULL_HANDLE)
		xrDestroySpace(vr.local);
	vr.local = space;
	return 1;
}
static void vr_locate_floor(XrTime time);
static void vr_log_eyes(void);
static void vr_draw_program(GLuint program, GLuint source, GLuint destination, GLsizei width, GLsizei height,
	int blended);
static void vr_draw_picture(GLuint source, GLuint destination, GLsizei width, GLsizei height);
static void vr_pose_of(const XrPosef *pose, struct vr_pose *out);

static int vr_create_session(void)
{
	XrSystemGetInfo system_info;
	XrSystemProperties properties;
	XrGraphicsRequirementsOpenGLKHR requirements;
	XrSessionCreateInfo create;
	XrReferenceSpaceCreateInfo space;
	XrViewConfigurationView views[2];
	int64_t *formats;
	uint32_t count = 0, index;
	long width, height, maximum_width, maximum_height;
	double scale;
	GLint major = 0, minor = 0;
	const void *binding;
	XrResult result;
	int eye;

	memset(&system_info, 0, sizeof(system_info));
	system_info.type = XR_TYPE_SYSTEM_GET_INFO;
	system_info.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
	result = xrGetSystem(vr.instance, &system_info, &vr.system);
	if (result == XR_ERROR_FORM_FACTOR_UNAVAILABLE)
	{
		platform_log("vr: the OpenXR runtime finds no headset (is it plugged in, and its service running?)");
		vr_failed_why = "No headset was found: check that it is plugged in and on, or connected (Link, Air Link, "
			"Steam Link).";
		return 0;
	}
	if (!vr_check(result, "finding the headset (xrGetSystem)"))
		return 0;
	memset(&properties, 0, sizeof(properties));
	properties.type = XR_TYPE_SYSTEM_PROPERTIES;
	if (XR_SUCCEEDED(xrGetSystemProperties(vr.instance, vr.system, &properties)))
		platform_log("vr: headset %s", properties.systemName);

	/* (asked for before a session can be made, whether or not it is met) */
	memset(&requirements, 0, sizeof(requirements));
	requirements.type = XR_TYPE_GRAPHICS_REQUIREMENTS_OPENGL_KHR;
	if (!vr_check(xrGetOpenGLGraphicsRequirementsKHR(vr.instance, vr.system, &requirements),
		"xrGetOpenGLGraphicsRequirementsKHR"))
	{
		return 0;
	}
	glGetIntegerv(GL_MAJOR_VERSION, &major);
	glGetIntegerv(GL_MINOR_VERSION, &minor);
	if (XR_MAKE_VERSION(major, minor, 0) < requirements.minApiVersionSupported)
	{
		platform_log("vr: the runtime needs OpenGL %u.%u", XR_VERSION_MAJOR(requirements.minApiVersionSupported),
			XR_VERSION_MINOR(requirements.minApiVersionSupported));
		return 0;
	}

	binding = vr_platform_graphics_binding();
	if (!binding)
	{
		platform_log("vr: no OpenGL context the runtime can take");
		return 0;
	}
	memset(&create, 0, sizeof(create));
	create.type = XR_TYPE_SESSION_CREATE_INFO;
	create.next = binding;
	create.systemId = vr.system;
	if (!vr_check(xrCreateSession(vr.instance, &create, &vr.session), "xrCreateSession"))
		return 0;

	memset(&space, 0, sizeof(space));
	space.type = XR_TYPE_REFERENCE_SPACE_CREATE_INFO;
	space.poseInReferenceSpace.orientation.w = 1.0f;
	space.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL;
	if (!vr_check(xrCreateReferenceSpace(vr.session, &space, &vr.runtime_local), "creating the LOCAL space") ||
		!vr_local_create(&space.poseInReferenceSpace))
	{
		return 0;
	}
	space.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_VIEW;
	if (!vr_check(xrCreateReferenceSpace(vr.session, &space, &vr.view), "creating the VIEW space"))
		return 0;
	/* (the floor, for the eyes' height over it: vr.eye_height) */
	space.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_STAGE;
	if (!XR_SUCCEEDED(xrCreateReferenceSpace(vr.session, &space, &vr.stage)))
	{
		vr.stage = XR_NULL_HANDLE;
		platform_log("vr: the runtime knows no floor (STAGE): the eyes at the game's height");
	}
	/* (without them the headset still works, with the pad or the keyboard) */
	if (!vr_create_actions())
	{
		platform_log("vr: the controllers are not used");
		vr.action_set = XR_NULL_HANDLE;
	}

	/* the image format: sRGB, as the game's pixels are */
	if (!vr_check(xrEnumerateSwapchainFormats(vr.session, 0, &count, NULL), "listing the image formats"))
		return 0;
	formats = calloc(count ? count : 1, sizeof(*formats));
	if (!formats)
		return 0;
	if (!vr_check(xrEnumerateSwapchainFormats(vr.session, count, &count, formats), "listing the image formats"))
	{
		free(formats);
		return 0;
	}
	vr.format = 0;
	for (index = 0; index < count; index++)
	{
		if (formats[index] == VR_FORMAT_SRGB8_ALPHA8)
			vr.format = VR_FORMAT_SRGB8_ALPHA8;
		else if (formats[index] == VR_FORMAT_RGBA8 && !vr.format)
			vr.format = VR_FORMAT_RGBA8;
	}
	free(formats);
	if (!vr.format)
	{
		platform_log("vr: the runtime offers no 8-bit RGBA images");
		return 0;
	}
	if (vr.format != VR_FORMAT_SRGB8_ALPHA8)
		platform_log("vr: no sRGB images: the picture will look pale");

	/* the eyes' size: the runtime's recommended, times vr.resolution_scale */
	memset(views, 0, sizeof(views));
	views[0].type = views[1].type = XR_TYPE_VIEW_CONFIGURATION_VIEW;
	if (!vr_check(xrEnumerateViewConfigurationViews(vr.instance, vr.system, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO,
		2, &count, views), "listing the eyes") || count != 2)
	{
		return 0;
	}
	vr.eyes_recommended[0] = (long)views[0].recommendedImageRectWidth;
	vr.eyes_recommended[1] = (long)views[0].recommendedImageRectHeight;
	vr.eyes_maximum[0] = maximum_width = (long)views[0].maxImageRectWidth;
	vr.eyes_maximum[1] = maximum_height = (long)views[0].maxImageRectHeight;
	vr.eyes_scale = config_real("vr.resolution_scale");
	scale = vr_eyes_size(&width, &height);
	for (eye = 0; eye < 2; eye++)
	{
		if (!vr_create_swapchain(&vr.eyes[eye], width, height))
			return 0;
	}
	if (!vr_create_swapchain(&vr.panel, VR_PANEL_WIDTH, VR_PANEL_HEIGHT) ||
		!vr_create_swapchain(&vr.visor, VR_VISOR_WIDTH, VR_VISOR_HEIGHT) ||
		!vr_create_swapchain(&vr.scope, VR_SCOPE_SIZE, VR_SCOPE_SIZE) ||
		!vr_create_swapchain(&vr.beam, VR_BEAM_WIDTH, VR_BEAM_LENGTH))
	{
		return 0;
	}
	for (index = 0; index < VR_RETICLE_COUNT; index++)
	{
		if (!vr_create_swapchain(&vr.reticle[index], VR_CROSSHAIR_SIZE, VR_CROSSHAIR_SIZE))
			return 0;
	}
	platform_log("vr: eyes %ldx%ld (recommended %ux%u, at most %ldx%ld, vr.resolution_scale %.2f), %u images", width,
		height, views[0].recommendedImageRectWidth, views[0].recommendedImageRectHeight, maximum_width, maximum_height,
		scale, (unsigned)vr.eyes[0].image_count);
	return vr_create_drawing(width, height);
}

/* what the copies and the window's mirror draw with */
/* the reticle's two pictures: a ring and a dot, light ringed with dark, in
white and in red, their alpha premultiplied */
static void vr_reticle_pictures(void)
{
	static const float colours[2][3] = { { 1.0f, 1.0f, 1.0f }, { 1.0f, 0.15f, 0.1f } };
	unsigned char *pixels = malloc(VR_RETICLE_SIZE * VR_RETICLE_SIZE * 4);
	int picture, x, y;

	if (!pixels)
		return;
	glGenTextures(2, vr.reticle_pictures);
	for (picture = 0; picture < 2; picture++)
	{
		for (y = 0; y < VR_RETICLE_SIZE; y++)
		{
			for (x = 0; x < VR_RETICLE_SIZE; x++)
			{
				float dx = x + 0.5f - VR_RETICLE_SIZE * 0.5f, dy = y + 0.5f - VR_RETICLE_SIZE * 0.5f;
				float distance = sqrtf(dx * dx + dy * dy);
				/* (how far inside the ring's band, or the dot, in pixels: a pixel
				of soft edge) */
				float ring = 2.5f - fabsf(distance - 22.0f), dot = 3.0f - distance;
				float light = ring > dot ? ring : dot, dark = light + 1.5f;
				float alpha = dark < 0.0f ? 0.0f : dark > 1.0f ? 1.0f : dark;
				float shade = light < 0.0f ? 0.0f : light > 1.0f ? 1.0f : light;
				unsigned char *pixel = pixels + (y * VR_RETICLE_SIZE + x) * 4;
				int channel;

				for (channel = 0; channel < 3; channel++)
					pixel[channel] = (unsigned char)(colours[picture][channel] * shade * 255.0f + 0.5f);
				pixel[3] = (unsigned char)(alpha * 255.0f + 0.5f);
			}
		}
		glBindTexture(GL_TEXTURE_2D, vr.reticle_pictures[picture]);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_SRGB8_ALPHA8, VR_RETICLE_SIZE, VR_RETICLE_SIZE, 0, GL_RGBA,
			GL_UNSIGNED_BYTE, pixels);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	}
	glBindTexture(GL_TEXTURE_2D, 0);
	free(pixels);
}

/* the beam's picture: a pale line, soft across, fading at its ends, its
alpha premultiplied */
static void vr_beam_picture(void)
{
	unsigned char *pixels = malloc(VR_BEAM_WIDTH * VR_BEAM_LENGTH * 4);
	int x, y;

	if (!pixels)
		return;
	for (y = 0; y < VR_BEAM_LENGTH; y++)
	{
		float along = (y + 0.5f) / VR_BEAM_LENGTH;
		float ends = 6.0f * (along < 1.0f - along ? along : 1.0f - along);

		for (x = 0; x < VR_BEAM_WIDTH; x++)
		{
			float across = 1.0f - fabsf(x + 0.5f - VR_BEAM_WIDTH * 0.5f) / (VR_BEAM_WIDTH * 0.5f);
			float alpha = across * across * (ends < 1.0f ? ends : 1.0f) * 0.8f;
			unsigned char *pixel = pixels + (y * VR_BEAM_WIDTH + x) * 4;

			pixel[0] = (unsigned char)(0.75f * alpha * 255.0f + 0.5f);
			pixel[1] = (unsigned char)(0.9f * alpha * 255.0f + 0.5f);
			pixel[2] = (unsigned char)(alpha * 255.0f + 0.5f);
			pixel[3] = (unsigned char)(alpha * 255.0f + 0.5f);
		}
	}
	glGenTextures(1, &vr.beam_picture);
	glBindTexture(GL_TEXTURE_2D, vr.beam_picture);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_SRGB8_ALPHA8, VR_BEAM_WIDTH, VR_BEAM_LENGTH, 0, GL_RGBA, GL_UNSIGNED_BYTE,
		pixels);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glBindTexture(GL_TEXTURE_2D, 0);
	free(pixels);
}

static int vr_create_drawing(long width, long height)
{
	int index;

	glGenFramebuffers(2, vr.framebuffers);
	vr_reticle_pictures();
	vr_beam_picture();
	glGenTextures(1, &vr.scope_view);
	glBindTexture(GL_TEXTURE_2D, vr.scope_view);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, VR_SCOPE_SIZE, VR_SCOPE_SIZE, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glGenTextures(1, &vr.scope_screen);
	glBindTexture(GL_TEXTURE_2D, vr.scope_screen);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, VR_SCOPE_SCREEN_WIDTH, VR_SCOPE_SCREEN_HEIGHT, 0, GL_RGBA,
		GL_UNSIGNED_BYTE, NULL);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glGenerateMipmap(GL_TEXTURE_2D);
	glGenTextures(VR_RETICLE_COUNT, vr.crosshair);
	for (index = 0; index < VR_RETICLE_COUNT; index++)
	{
		glBindTexture(GL_TEXTURE_2D, vr.crosshair[index]);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, VR_CROSSHAIR_SIZE, VR_CROSSHAIR_SIZE, 0, GL_RGBA, GL_UNSIGNED_BYTE,
			NULL);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	}
	glBindTexture(GL_TEXTURE_2D, 0);
	glGenVertexArrays(1, &vr.vertex_array);
	glGenTextures(1, &vr.mirror);
	glBindTexture(GL_TEXTURE_2D, vr.mirror);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, (GLsizei)width, (GLsizei)height, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glBindTexture(GL_TEXTURE_2D, 0);
	vr.mirror_width = width;
	vr.mirror_height = height;
	vr.panel_program = vr_panel_program();
	vr.lens_program = vr_lens_program();
	/* (without it, the HUD is all on its panel) */
	vr.visor_program = vr_visor_program();
	/* (without it, no vignette) */
	vr.vignette_program = vr_vignette_program();
	/* (nor these) */
	vr_still_programs();
	/* (without it, every pixel is drawn) */
	vr.hidden_program = vr_hidden_program();
	xgpu_gl_state_invalidate();
	return vr.panel_program != 0;
}

/* ---------- the controllers */

struct vr_binding
{
	int action;
	const char *path;
};

/* each hand's poses and vibration, which every profile has */
#define VR_HAND_BINDINGS(hand) \
	{ _vr_action_grip_pose, "/user/hand/" hand "/input/grip/pose" }, \
	{ _vr_action_aim_pose, "/user/hand/" hand "/input/aim/pose" }, \
	{ _vr_action_haptic, "/user/hand/" hand "/output/haptic" }

/* a Touch controller's, of any make */
#define VR_TOUCH_BINDINGS \
	VR_HAND_BINDINGS("left"), \
	VR_HAND_BINDINGS("right"), \
	{ _vr_action_trigger, "/user/hand/left/input/trigger/value" }, \
	{ _vr_action_trigger, "/user/hand/right/input/trigger/value" }, \
	{ _vr_action_squeeze, "/user/hand/left/input/squeeze/value" }, \
	{ _vr_action_squeeze, "/user/hand/right/input/squeeze/value" }, \
	{ _vr_action_stick, "/user/hand/left/input/thumbstick" }, \
	{ _vr_action_stick, "/user/hand/right/input/thumbstick" }, \
	{ _vr_action_stick_click, "/user/hand/left/input/thumbstick/click" }, \
	{ _vr_action_stick_click, "/user/hand/right/input/thumbstick/click" }, \
	{ _vr_action_lower, "/user/hand/left/input/x/click" }, \
	{ _vr_action_lower, "/user/hand/right/input/a/click" }, \
	{ _vr_action_upper, "/user/hand/left/input/y/click" }, \
	{ _vr_action_upper, "/user/hand/right/input/b/click" }, \
	{ _vr_action_menu, "/user/hand/left/input/menu/click" }, \
	{ _vr_action_index_touch, "/user/hand/left/input/trigger/touch" }, \
	{ _vr_action_index_touch, "/user/hand/right/input/trigger/touch" }, \
	{ _vr_action_thumb_touch + VR_THUMB_STICK, "/user/hand/left/input/thumbstick/touch" }, \
	{ _vr_action_thumb_touch + VR_THUMB_STICK, "/user/hand/right/input/thumbstick/touch" }, \
	{ _vr_action_thumb_touch + VR_THUMB_LOWER, "/user/hand/left/input/x/touch" }, \
	{ _vr_action_thumb_touch + VR_THUMB_LOWER, "/user/hand/right/input/a/touch" }, \
	{ _vr_action_thumb_touch + VR_THUMB_UPPER, "/user/hand/left/input/y/touch" }, \
	{ _vr_action_thumb_touch + VR_THUMB_UPPER, "/user/hand/right/input/b/touch" }, \
	{ _vr_action_thumb_touch + VR_THUMB_REST, "/user/hand/left/input/thumbrest/touch" }, \
	{ _vr_action_thumb_touch + VR_THUMB_REST, "/user/hand/right/input/thumbrest/touch" }

static const struct vr_binding vr_touch_bindings[] =
{
	VR_TOUCH_BINDINGS,
};

/* (with XR_FB_touch_controller_proximity) */
static const struct vr_binding vr_touch_near_bindings[] =
{
	VR_TOUCH_BINDINGS,
	{ _vr_action_index_near, "/user/hand/left/input/trigger/proximity_fb" },
	{ _vr_action_index_near, "/user/hand/right/input/trigger/proximity_fb" },
	{ _vr_action_thumb_near, "/user/hand/left/input/thumb_fb/proximity_fb" },
	{ _vr_action_thumb_near, "/user/hand/right/input/thumb_fb/proximity_fb" },
};

static const struct vr_binding vr_touch_pro_bindings[] =
{
	VR_TOUCH_BINDINGS,
	{ _vr_action_index_near, "/user/hand/left/input/trigger/proximity_fb" },
	{ _vr_action_index_near, "/user/hand/right/input/trigger/proximity_fb" },
	{ _vr_action_index_curl, "/user/hand/left/input/trigger/curl_fb" },
	{ _vr_action_index_curl, "/user/hand/right/input/trigger/curl_fb" },
	{ _vr_action_index_slide, "/user/hand/left/input/trigger/slide_fb" },
	{ _vr_action_index_slide, "/user/hand/right/input/trigger/slide_fb" },
	{ _vr_action_thumb_near, "/user/hand/left/input/thumb_fb/proximity_fb" },
	{ _vr_action_thumb_near, "/user/hand/right/input/thumb_fb/proximity_fb" },
};

static const struct vr_binding vr_touch_plus_bindings[] =
{
	VR_TOUCH_BINDINGS,
	{ _vr_action_index_near, "/user/hand/left/input/trigger/proximity_meta" },
	{ _vr_action_index_near, "/user/hand/right/input/trigger/proximity_meta" },
	{ _vr_action_index_curl, "/user/hand/left/input/trigger/curl_meta" },
	{ _vr_action_index_curl, "/user/hand/right/input/trigger/curl_meta" },
	{ _vr_action_index_slide, "/user/hand/left/input/trigger/slide_meta" },
	{ _vr_action_index_slide, "/user/hand/right/input/trigger/slide_meta" },
	{ _vr_action_thumb_near, "/user/hand/left/input/thumb_meta/proximity_meta" },
	{ _vr_action_thumb_near, "/user/hand/right/input/thumb_meta/proximity_meta" },
};

/* (the system buttons are the runtime's: a firm press of the left trackpad
is the menu button) */
static const struct vr_binding vr_index_bindings[] =
{
	VR_HAND_BINDINGS("left"),
	VR_HAND_BINDINGS("right"),
	{ _vr_action_trigger, "/user/hand/left/input/trigger/value" },
	{ _vr_action_trigger, "/user/hand/right/input/trigger/value" },
	{ _vr_action_squeeze, "/user/hand/left/input/squeeze/value" },
	{ _vr_action_squeeze, "/user/hand/right/input/squeeze/value" },
	{ _vr_action_stick, "/user/hand/left/input/thumbstick" },
	{ _vr_action_stick, "/user/hand/right/input/thumbstick" },
	{ _vr_action_stick_click, "/user/hand/left/input/thumbstick/click" },
	{ _vr_action_stick_click, "/user/hand/right/input/thumbstick/click" },
	{ _vr_action_lower, "/user/hand/left/input/a/click" },
	{ _vr_action_lower, "/user/hand/right/input/a/click" },
	{ _vr_action_upper, "/user/hand/left/input/b/click" },
	{ _vr_action_upper, "/user/hand/right/input/b/click" },
	/* (no menu button of its own: either trackpad pressed hard) */
	{ _vr_action_menu, "/user/hand/left/input/trackpad/force" },
	{ _vr_action_menu, "/user/hand/right/input/trackpad/force" },
	{ _vr_action_index_touch, "/user/hand/left/input/trigger/touch" },
	{ _vr_action_index_touch, "/user/hand/right/input/trigger/touch" },
	{ _vr_action_thumb_touch + VR_THUMB_STICK, "/user/hand/left/input/thumbstick/touch" },
	{ _vr_action_thumb_touch + VR_THUMB_STICK, "/user/hand/right/input/thumbstick/touch" },
	{ _vr_action_thumb_touch + VR_THUMB_LOWER, "/user/hand/left/input/a/touch" },
	{ _vr_action_thumb_touch + VR_THUMB_LOWER, "/user/hand/right/input/a/touch" },
	{ _vr_action_thumb_touch + VR_THUMB_UPPER, "/user/hand/left/input/b/touch" },
	{ _vr_action_thumb_touch + VR_THUMB_UPPER, "/user/hand/right/input/b/touch" },
	{ _vr_action_thumb_touch + VR_THUMB_REST, "/user/hand/left/input/trackpad/touch" },
	{ _vr_action_thumb_touch + VR_THUMB_REST, "/user/hand/right/input/trackpad/touch" },
};

/* (the trackpads stand for the sticks, and their clicks for the face
buttons and the sticks') */
static const struct vr_binding vr_vive_bindings[] =
{
	VR_HAND_BINDINGS("left"),
	VR_HAND_BINDINGS("right"),
	{ _vr_action_trigger, "/user/hand/left/input/trigger/value" },
	{ _vr_action_trigger, "/user/hand/right/input/trigger/value" },
	{ _vr_action_squeeze, "/user/hand/left/input/squeeze/click" },
	{ _vr_action_squeeze, "/user/hand/right/input/squeeze/click" },
	{ _vr_action_stick, "/user/hand/left/input/trackpad" },
	{ _vr_action_stick, "/user/hand/right/input/trackpad" },
	{ _vr_action_pad, "/user/hand/left/input/trackpad" },
	{ _vr_action_pad, "/user/hand/right/input/trackpad" },
	{ _vr_action_pad_click, "/user/hand/left/input/trackpad/click" },
	{ _vr_action_pad_click, "/user/hand/right/input/trackpad/click" },
	{ _vr_action_thumb_touch + VR_THUMB_REST, "/user/hand/left/input/trackpad/touch" },
	{ _vr_action_thumb_touch + VR_THUMB_REST, "/user/hand/right/input/trackpad/touch" },
	{ _vr_action_menu, "/user/hand/left/input/menu/click" },
	{ _vr_action_menu, "/user/hand/right/input/menu/click" },
};

/* (the trackpads' clicks are the face buttons) */
static const struct vr_binding vr_wmr_bindings[] =
{
	VR_HAND_BINDINGS("left"),
	VR_HAND_BINDINGS("right"),
	{ _vr_action_trigger, "/user/hand/left/input/trigger/value" },
	{ _vr_action_trigger, "/user/hand/right/input/trigger/value" },
	{ _vr_action_squeeze, "/user/hand/left/input/squeeze/click" },
	{ _vr_action_squeeze, "/user/hand/right/input/squeeze/click" },
	{ _vr_action_stick, "/user/hand/left/input/thumbstick" },
	{ _vr_action_stick, "/user/hand/right/input/thumbstick" },
	{ _vr_action_stick_click, "/user/hand/left/input/thumbstick/click" },
	{ _vr_action_stick_click, "/user/hand/right/input/thumbstick/click" },
	{ _vr_action_pad, "/user/hand/left/input/trackpad" },
	{ _vr_action_pad, "/user/hand/right/input/trackpad" },
	{ _vr_action_pad_click, "/user/hand/left/input/trackpad/click" },
	{ _vr_action_pad_click, "/user/hand/right/input/trackpad/click" },
	{ _vr_action_thumb_touch + VR_THUMB_REST, "/user/hand/left/input/trackpad/touch" },
	{ _vr_action_thumb_touch + VR_THUMB_REST, "/user/hand/right/input/trackpad/touch" },
	{ _vr_action_menu, "/user/hand/left/input/menu/click" },
	{ _vr_action_menu, "/user/hand/right/input/menu/click" },
};

static const struct vr_binding vr_simple_bindings[] =
{
	VR_HAND_BINDINGS("left"),
	VR_HAND_BINDINGS("right"),
	{ _vr_action_trigger, "/user/hand/left/input/select/click" },
	{ _vr_action_trigger, "/user/hand/right/input/select/click" },
	{ _vr_action_menu, "/user/hand/left/input/menu/click" },
	{ _vr_action_menu, "/user/hand/right/input/menu/click" },
};

static const struct
{
	const char *profile;
	const struct vr_binding *bindings;
	int count;
	/* the extension it needs, plus one (vr_finger_extensions) */
	int extension;
} vr_profiles[] =
{
	/* (the later of two for one profile is what the runtime keeps) */
	{ "/interaction_profiles/oculus/touch_controller", vr_touch_bindings, VR_COUNT(vr_touch_bindings) },
	{ "/interaction_profiles/oculus/touch_controller", vr_touch_near_bindings, VR_COUNT(vr_touch_near_bindings),
		_vr_fingers_near + 1 },
	{ "/interaction_profiles/facebook/touch_controller_pro", vr_touch_pro_bindings, VR_COUNT(vr_touch_pro_bindings),
		_vr_fingers_pro + 1 },
	{ "/interaction_profiles/meta/touch_controller_plus", vr_touch_plus_bindings, VR_COUNT(vr_touch_plus_bindings),
		_vr_fingers_plus + 1 },
	{ "/interaction_profiles/valve/index_controller", vr_index_bindings, VR_COUNT(vr_index_bindings) },
	{ "/interaction_profiles/htc/vive_controller", vr_vive_bindings, VR_COUNT(vr_vive_bindings) },
	{ "/interaction_profiles/microsoft/motion_controller", vr_wmr_bindings, VR_COUNT(vr_wmr_bindings) },
	{ "/interaction_profiles/khr/simple_controller", vr_simple_bindings, VR_COUNT(vr_simple_bindings) },
};

static XrPath vr_path(const char *text)
{
	XrPath path = XR_NULL_PATH;

	vr_check(xrStringToPath(vr.instance, text, &path), text);
	return path;
}

static int vr_create_action(int index, XrActionType type, const char *name, const char *label)
{
	XrActionCreateInfo create;

	memset(&create, 0, sizeof(create));
	create.type = XR_TYPE_ACTION_CREATE_INFO;
	create.actionType = type;
	strcpy(create.actionName, name);
	strcpy(create.localizedActionName, label);
	create.countSubactionPaths = VR_HAND_COUNT;
	create.subactionPaths = vr.hand_paths;
	return vr_check(xrCreateAction(vr.action_set, &create, &vr.actions[index]), name);
}

/* the controllers' actions, their suggested bindings for each profile the
runtime knows, and the spaces of each hand's poses */
static int vr_create_actions(void)
{
	XrActionSetCreateInfo set;
	XrSessionActionSetsAttachInfo attach;
	XrActionSpaceCreateInfo space;
	XrActionSuggestedBinding suggested[48];
	XrInteractionProfileSuggestedBinding profile;
	int index, binding, hand, ok = 1, profiles = 0;

	vr.hand_paths[VR_HAND_LEFT] = vr_path("/user/hand/left");
	vr.hand_paths[VR_HAND_RIGHT] = vr_path("/user/hand/right");
	memset(&set, 0, sizeof(set));
	set.type = XR_TYPE_ACTION_SET_CREATE_INFO;
	strcpy(set.actionSetName, "gameplay");
	strcpy(set.localizedActionSetName, "Gameplay");
	if (!vr_check(xrCreateActionSet(vr.instance, &set, &vr.action_set), "creating the actions"))
		return 0;
	ok &= vr_create_action(_vr_action_grip_pose, XR_ACTION_TYPE_POSE_INPUT, "hand", "Hand");
	ok &= vr_create_action(_vr_action_aim_pose, XR_ACTION_TYPE_POSE_INPUT, "aim", "Aim");
	ok &= vr_create_action(_vr_action_haptic, XR_ACTION_TYPE_VIBRATION_OUTPUT, "vibration", "Vibration");
	ok &= vr_create_action(_vr_action_trigger, XR_ACTION_TYPE_FLOAT_INPUT, "trigger", "Trigger (fire, throw a grenade)");
	ok &= vr_create_action(_vr_action_squeeze, XR_ACTION_TYPE_FLOAT_INPUT, "grip", "Grip (melee, flashlight)");
	ok &= vr_create_action(_vr_action_stick, XR_ACTION_TYPE_VECTOR2F_INPUT, "stick", "Stick (move, turn)");
	ok &= vr_create_action(_vr_action_stick_click, XR_ACTION_TYPE_BOOLEAN_INPUT, "stick_click",
		"Stick click (crouch, zoom)");
	ok &= vr_create_action(_vr_action_lower, XR_ACTION_TYPE_BOOLEAN_INPUT, "lower_button",
		"Lower button (jump, switch grenades)");
	ok &= vr_create_action(_vr_action_upper, XR_ACTION_TYPE_BOOLEAN_INPUT, "upper_button",
		"Upper button (action and reload, switch weapons)");
	ok &= vr_create_action(_vr_action_menu, XR_ACTION_TYPE_BOOLEAN_INPUT, "menu", "Menu (pause; held, back)");
	ok &= vr_create_action(_vr_action_pad, XR_ACTION_TYPE_VECTOR2F_INPUT, "pad", "Trackpad (where it is pressed)");
	ok &= vr_create_action(_vr_action_pad_click, XR_ACTION_TYPE_BOOLEAN_INPUT, "pad_click",
		"Trackpad click (top: upper button, bottom: lower button)");
	ok &= vr_create_action(_vr_action_index_touch, XR_ACTION_TYPE_BOOLEAN_INPUT, "index_touch", "Index finger resting");
	ok &= vr_create_action(_vr_action_index_near, XR_ACTION_TYPE_BOOLEAN_INPUT, "index_near", "Index finger near");
	ok &= vr_create_action(_vr_action_index_curl, XR_ACTION_TYPE_FLOAT_INPUT, "index_curl", "Index finger curled");
	ok &= vr_create_action(_vr_action_index_slide, XR_ACTION_TYPE_FLOAT_INPUT, "index_slide", "Index finger drawn back");
	ok &= vr_create_action(_vr_action_thumb_touch + VR_THUMB_STICK, XR_ACTION_TYPE_BOOLEAN_INPUT, "thumb_stick",
		"Thumb on the stick");
	ok &= vr_create_action(_vr_action_thumb_touch + VR_THUMB_LOWER, XR_ACTION_TYPE_BOOLEAN_INPUT, "thumb_lower",
		"Thumb on the lower button");
	ok &= vr_create_action(_vr_action_thumb_touch + VR_THUMB_UPPER, XR_ACTION_TYPE_BOOLEAN_INPUT, "thumb_upper",
		"Thumb on the upper button");
	ok &= vr_create_action(_vr_action_thumb_touch + VR_THUMB_REST, XR_ACTION_TYPE_BOOLEAN_INPUT, "thumb_rest",
		"Thumb on its rest");
	ok &= vr_create_action(_vr_action_thumb_near, XR_ACTION_TYPE_BOOLEAN_INPUT, "thumb_near", "Thumb near");
	if (!ok)
		return 0;
	for (index = 0; index < (int)VR_COUNT(vr_profiles); index++)
	{
		XrResult result;

		if (vr_profiles[index].extension && !(vr.finger_extensions & (1 << (vr_profiles[index].extension - 1))))
			continue;
		for (binding = 0; binding < vr_profiles[index].count; binding++)
		{
			suggested[binding].action = vr.actions[vr_profiles[index].bindings[binding].action];
			suggested[binding].binding = vr_path(vr_profiles[index].bindings[binding].path);
		}
		memset(&profile, 0, sizeof(profile));
		profile.type = XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING;
		profile.interactionProfile = vr_path(vr_profiles[index].profile);
		profile.countSuggestedBindings = (uint32_t)vr_profiles[index].count;
		profile.suggestedBindings = suggested;
		result = xrSuggestInteractionProfileBindings(vr.instance, &profile);
		if (XR_SUCCEEDED(result))
			profiles++;
		else
			platform_log("vr: no bindings for %s: %s", vr_profiles[index].profile, vr_result(result));
	}
	if (!profiles)
		return 0;
	memset(&attach, 0, sizeof(attach));
	attach.type = XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO;
	attach.countActionSets = 1;
	attach.actionSets = &vr.action_set;
	if (!vr_check(xrAttachSessionActionSets(vr.session, &attach), "attaching the actions"))
		return 0;
	memset(&space, 0, sizeof(space));
	space.type = XR_TYPE_ACTION_SPACE_CREATE_INFO;
	space.poseInActionSpace.orientation.w = 1.0f;
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		space.subactionPath = vr.hand_paths[hand];
		space.action = vr.actions[_vr_action_grip_pose];
		ok &= vr_check(xrCreateActionSpace(vr.session, &space, &vr.grip_spaces[hand]), "a hand's space");
		space.action = vr.actions[_vr_action_aim_pose];
		ok &= vr_check(xrCreateActionSpace(vr.session, &space, &vr.aim_spaces[hand]), "a hand's aiming space");
	}
	return ok;
}

/* on or off, or -1 where the controller has no such input */
static int vr_action_sensed(int action, int hand)
{
	XrActionStateGetInfo get;
	XrActionStateBoolean state;

	memset(&get, 0, sizeof(get));
	get.type = XR_TYPE_ACTION_STATE_GET_INFO;
	get.action = vr.actions[action];
	get.subactionPath = vr.hand_paths[hand];
	memset(&state, 0, sizeof(state));
	state.type = XR_TYPE_ACTION_STATE_BOOLEAN;
	if (!XR_SUCCEEDED(xrGetActionStateBoolean(vr.session, &get, &state)) || !state.isActive)
		return -1;
	return state.currentState != XR_FALSE;
}

static int vr_action_boolean(int action, int hand)
{
	return vr_action_sensed(action, hand) > 0;
}

/* 0 to 1, or -1 where the controller has no such input */
static float vr_action_amount(int action, int hand)
{
	XrActionStateGetInfo get;
	XrActionStateFloat state;

	memset(&get, 0, sizeof(get));
	get.type = XR_TYPE_ACTION_STATE_GET_INFO;
	get.action = vr.actions[action];
	get.subactionPath = vr.hand_paths[hand];
	memset(&state, 0, sizeof(state));
	state.type = XR_TYPE_ACTION_STATE_FLOAT;
	if (!XR_SUCCEEDED(xrGetActionStateFloat(vr.session, &get, &state)) || !state.isActive ||
		!vr_finite(&state.currentState, 1))
	{
		return -1.0f;
	}
	return state.currentState < 0.0f ? 0.0f : state.currentState > 1.0f ? 1.0f : state.currentState;
}

static float vr_action_float(int action, int hand)
{
	float amount = vr_action_amount(action, hand);

	return amount > 0.0f ? amount : 0.0f;
}

static int vr_action_vector(int action, int hand, float out[2])
{
	XrActionStateGetInfo get;
	XrActionStateVector2f state;

	out[0] = out[1] = 0.0f;
	memset(&get, 0, sizeof(get));
	get.type = XR_TYPE_ACTION_STATE_GET_INFO;
	get.action = vr.actions[action];
	get.subactionPath = vr.hand_paths[hand];
	memset(&state, 0, sizeof(state));
	state.type = XR_TYPE_ACTION_STATE_VECTOR2F;
	if (!XR_SUCCEEDED(xrGetActionStateVector2f(vr.session, &get, &state)) || !state.isActive ||
		!vr_finite(&state.currentState.x, 2))
	{
		return 0;
	}
	out[0] = state.currentState.x < -1.0f ? -1.0f : state.currentState.x > 1.0f ? 1.0f : state.currentState.x;
	out[1] = state.currentState.y < -1.0f ? -1.0f : state.currentState.y > 1.0f ? 1.0f : state.currentState.y;
	return 1;
}

/* a pose of the hand's for the frame's display time; 0 (the pose kept, but
for a turn the controller still feels) if it is not tracked. `guessed`, whether its place is no more than inferred */
static int vr_locate_hand(XrSpace space, XrTime time, struct vr_pose *out, int *guessed)
{
	XrSpaceLocation location;
	struct vr_pose pose;

	memset(&location, 0, sizeof(location));
	location.type = XR_TYPE_SPACE_LOCATION;
	if (space == XR_NULL_HANDLE || !XR_SUCCEEDED(xrLocateSpace(space, vr.local, time, &location)) ||
		!(location.locationFlags & XR_SPACE_LOCATION_ORIENTATION_VALID_BIT))
	{
		return 0;
	}
	vr_pose_of(&location.pose, &pose);
	if (!vr_finite(pose.orientation, 4))
		return 0;
	if (!(location.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT) || !vr_finite(pose.position, 3))
	{
		memcpy(out->orientation, pose.orientation, sizeof(out->orientation));
		return 0;
	}
	*out = pose;
	*guessed = !(location.locationFlags & XR_SPACE_LOCATION_POSITION_TRACKED_BIT);
	return 1;
}

/* what the controller feels of the hand's fingers */
static void vr_read_fingers(int hand, struct vr_fingers_felt *felt)
{
	int place;

	felt->index_touch = vr_action_sensed(_vr_action_index_touch, hand);
	felt->index_near = vr_action_sensed(_vr_action_index_near, hand);
	felt->index_curl = vr_action_amount(_vr_action_index_curl, hand);
	felt->index_slide = vr_action_amount(_vr_action_index_slide, hand);
	for (place = 0; place < VR_THUMB_PLACES; place++)
		felt->thumb_touch[place] = vr_action_sensed(_vr_action_thumb_touch + place, hand);
	felt->thumb_near = vr_action_sensed(_vr_action_thumb_near, hand);
}

/* a trigger or grip held past its threshold, with some hysteresis */
static int vr_pressed(float value, int was)
{
	return was ? value > 0.35f : value > 0.55f;
}

void vr_grips_kept(int hands)
{
	vr.grips_kept = hands;
}

static int vr_gripped(int hand, float value, int was)
{
	return was && ((vr.grips_kept | vr_input_grips_kept()) & (1 << hand)) ? value > 0.12f : vr_pressed(value, was);
}

/* the controllers' input and poses for the frame (the session focused:
else nothing is held) */
/* (the runtime's aim pose, which the weapon follows (vr_hand_pointing),
against the grip pose's -z, which runs along the handle: for the log) */
static void vr_log_aim(int hand, struct vr_hand const *state)
{
	static float const axes[3][3] = { { 1.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, -1.0f } };
	float aim[3], grip[3][3], along[3];
	int axis, k;

	vr_rotate(state->aim.orientation, axes[2], aim);
	for (axis = 0; axis < 3; axis++)
	{
		vr_rotate(state->grip.orientation, axes[axis], grip[axis]);
		along[axis] = 0.0f;
		for (k = 0; k < 3; k++)
			along[axis] += aim[k] * grip[axis][k];
	}
	platform_log("vr: the %s hand's aim pose points %.1f degrees above its grip's pointing, %.1f to its left",
		hand == VR_HAND_LEFT ? "left" : "right", (double)(atan2f(along[1], along[2]) / VR_DEGREES),
		(double)(atan2f(-along[0], along[2]) / VR_DEGREES));
	vr.aim_logged[hand] = 1;
}

/* each hand's vibrations asked for (vr_haptic_mix_next, vr_input.c) */
static struct vr_haptic_mix vr_haptics[VR_HAND_COUNT];

/* the hand's controller told what to play, if it is not what it plays */
static void vr_haptic_play(int hand)
{
	XrHapticActionInfo info;
	XrHapticVibration vibration;
	float amplitude, seconds, frequency;

	if (!vr_haptic_mix_next(&vr_haptics[hand], SDL_GetTicksNS() * 1e-9, &amplitude, &seconds, &frequency) ||
		vr.simulated || vr.action_set == XR_NULL_HANDLE || vr.state != XR_SESSION_STATE_FOCUSED)
	{
		return;
	}
	memset(&info, 0, sizeof(info));
	info.type = XR_TYPE_HAPTIC_ACTION_INFO;
	info.action = vr.actions[_vr_action_haptic];
	info.subactionPath = vr.hand_paths[hand];
	memset(&vibration, 0, sizeof(vibration));
	vibration.type = XR_TYPE_HAPTIC_VIBRATION;
	vibration.duration = (XrDuration)(seconds * 1e9);
	vibration.frequency = frequency;
	vibration.amplitude = amplitude;
	xrApplyHapticFeedback(vr.session, &info, (const XrHapticBaseHeader *)&vibration);
}

static void vr_read_controllers(XrTime time)
{
	XrActiveActionSet active;
	XrActionsSyncInfo sync;
	struct vr_fingers_felt felt;
	int hand;

	vr_fingers_unfelt(&felt);
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		struct vr_hand *state = &vr.frame.hand[hand];

		state->buttons = 0;
		state->trigger = state->squeeze = 0.0f;
		state->stick[0] = state->stick[1] = 0.0f;
		vr_fingers_pose(state, &felt);
		state->tracked = 0;
	}
	if (vr.action_set == XR_NULL_HANDLE || vr.state != XR_SESSION_STATE_FOCUSED)
	{
		vr.held[VR_HAND_LEFT] = vr.held[VR_HAND_RIGHT] = 0;
		vr.pad_button[VR_HAND_LEFT] = vr.pad_button[VR_HAND_RIGHT] = 0;
		return;
	}
	memset(&active, 0, sizeof(active));
	active.actionSet = vr.action_set;
	memset(&sync, 0, sizeof(sync));
	sync.type = XR_TYPE_ACTIONS_SYNC_INFO;
	sync.countActiveActionSets = 1;
	sync.activeActionSets = &active;
	/* (one that ended leaves the hand to what is left of another) */
	vr_haptic_play(VR_HAND_LEFT);
	vr_haptic_play(VR_HAND_RIGHT);
	if (xrSyncActions(vr.session, &sync) != XR_SUCCESS)
	{
		/* (no input this frame: as unfocused, not as every button let go) */
		vr.frame.focused = 0;
		return;
	}
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		struct vr_hand *state = &vr.frame.hand[hand];
		unsigned long held = vr.held[hand];
		float pad[2];

		state->trigger = vr_action_float(_vr_action_trigger, hand);
		state->squeeze = vr_action_float(_vr_action_squeeze, hand);
		vr_action_vector(_vr_action_stick, hand, state->stick);
		if (vr_action_boolean(_vr_action_stick_click, hand))
			state->buttons |= VR_BUTTON_STICK;
		if (vr_action_boolean(_vr_action_lower, hand))
			state->buttons |= VR_BUTTON_LOWER;
		if (vr_action_boolean(_vr_action_upper, hand))
			state->buttons |= VR_BUTTON_UPPER;
		if (vr_action_boolean(_vr_action_menu, hand))
			state->buttons |= VR_BUTTON_MENU;
		vr_action_vector(_vr_action_pad, hand, pad);
		/* (the middle is the lower button's where a stick clicks too) */
		vr.pad_button[hand] = vr_trackpad_button(vr_action_boolean(_vr_action_pad_click, hand), pad[1],
			vr_action_sensed(_vr_action_stick_click, hand) < 0 ? VR_BUTTON_STICK : VR_BUTTON_LOWER,
			vr.pad_button[hand]);
		state->buttons |= vr.pad_button[hand];
		if (vr_pressed(state->trigger, (held & VR_BUTTON_TRIGGER) != 0))
			state->buttons |= VR_BUTTON_TRIGGER;
		if (vr_gripped(hand, state->squeeze, (held & VR_BUTTON_GRIP) != 0))
			state->buttons |= VR_BUTTON_GRIP;
		vr.held[hand] = state->buttons;
		vr_read_fingers(hand, &felt);
		vr_fingers_pose(state, &felt);
		state->tracked = vr_locate_hand(vr.grip_spaces[hand], time, &state->grip, &state->guessed);
		state->tracked &= vr_locate_hand(vr.aim_spaces[hand], time, &state->aim, &state->guessed);
		if (state->tracked && !vr.aim_logged[hand])
			vr_log_aim(hand, state);
		if (state->tracked || state->buttons || state->trigger > 0.0f || state->stick[0] != 0.0f ||
			state->stick[1] != 0.0f)
		{
			vr.frame.controllers = 1;
		}
	}
}

/* the runtime's choice of profile for each hand: for the prompts
(vr_prompt_label) and the log */
static void vr_log_profiles(void)
{
	int hand;

	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		XrInteractionProfileState state;
		char text[XR_MAX_PATH_LENGTH];
		uint32_t length = 0;

		memset(&state, 0, sizeof(state));
		state.type = XR_TYPE_INTERACTION_PROFILE_STATE;
		if (!XR_SUCCEEDED(xrGetCurrentInteractionProfile(vr.session, vr.hand_paths[hand], &state)))
			continue;
		if (state.interactionProfile == XR_NULL_PATH)
			strcpy(text, "none");
		else if (!XR_SUCCEEDED(xrPathToString(vr.instance, state.interactionProfile, sizeof(text), &length, text)))
			continue;
		if (state.interactionProfile != XR_NULL_PATH)
			vr.frame.lettered = strstr(text, "touch") != NULL;
		platform_log("vr: %s hand: %s", hand == VR_HAND_LEFT ? "left" : "right", text);
	}
}

void vr_haptic(int hand, float amplitude, float seconds)
{
	if (hand < 0 || hand >= VR_HAND_COUNT)
		return;
	vr_haptic_mix_add(&vr_haptics[hand], SDL_GetTicksNS() * 1e-9, amplitude, seconds, XR_FREQUENCY_UNSPECIFIED);
	vr_haptic_play(hand);
}

/* (a Rift's lower tone; a runtime plays the nearest its controllers have) */
#define VR_HAPTIC_LOW 160.0f

void vr_haptic_low(int hand, float amplitude, float seconds)
{
	if (hand < 0 || hand >= VR_HAND_COUNT)
		return;
	vr_haptic_mix_add(&vr_haptics[hand], SDL_GetTicksNS() * 1e-9, amplitude, seconds, VR_HAPTIC_LOW);
	vr_haptic_play(hand);
}

void vr_haptic_motors(int hand, float amplitude, float seconds, float frequency)
{
	if (hand < 0 || hand >= VR_HAND_COUNT)
		return;
	vr_haptic_mix_motors(&vr_haptics[hand], SDL_GetTicksNS() * 1e-9, amplitude, seconds, frequency);
	vr_haptic_play(hand);
}

/* ---------- the simulated headset (debug.vr_simulate) */

/* a Rift CV1's eyes, as its runtime gives them: 1328x1584 images, fields
wider toward the nose's far side, 64 mm apart */
#define VR_SIMULATED_WIDTH 1328
#define VR_SIMULATED_HEIGHT 1584
#define VR_SIMULATED_IPD 0.064f
/* the simulated controllers' grip pose's -z, along the handle, above where
they point (their aim pose), as a Touch controller's (radians) */
#define VR_SIMULATED_GRIP_TILT (60.0f * (float)VR_DEGREES)
/* the simulated head's LOCAL origin over the floor: a standing player's
eyes (an adult's average, 1.75 m tall) */
#define VR_SIMULATED_FLOOR 1.63f

/* the simulated eyes' fields: left, right, up, down */
static const struct vr_fov vr_simulated_fields[2] =
{
	{ -0.96f, 0.75f, 0.94f, -0.94f },
	{ -0.75f, 0.96f, 0.94f, -0.94f }
};

/* debug.vr_simulate_hidden: what a lens might hide, the field past an ellipse
inside it */
static void vr_simulate_hidden(void)
{
	enum { SEGMENTS = 48 };
	float triangles[SEGMENTS * 6 * 2];
	int eye, segment, corner;

	if (!config_boolean("debug.vr_simulate_hidden"))
		return;
	for (eye = 0; eye < 2; eye++)
	{
		float left = (float)tan(vr_simulated_fields[eye].left), right = (float)tan(vr_simulated_fields[eye].right);
		float down = (float)tan(vr_simulated_fields[eye].down), up = (float)tan(vr_simulated_fields[eye].up);

		for (segment = 0; segment < SEGMENTS; segment++)
		{
			static const int steps[6] = { 0, 0, 1, 0, 1, 1 }, rings[6] = { 0, 1, 1, 0, 1, 0 };

			for (corner = 0; corner < 6; corner++)
			{
				float angle = (float)((segment + steps[corner]) * 2.0 * VR_DEGREES * 180.0 / SEGMENTS);
				float reach = rings[corner] ? 3.0f : 0.97f;

				triangles[(segment * 6 + corner) * 2] = (left + right) * 0.5f + (right - left) * 0.5f * reach * cosf(angle);
				triangles[(segment * 6 + corner) * 2 + 1] = (down + up) * 0.5f + (up - down) * 0.5f * reach * sinf(angle);
			}
		}
		vr_hidden_store(eye, triangles, SEGMENTS * 6);
	}
	platform_log("vr: the lenses hide %d and %d triangles", (int)vr.hidden_vertices[0] / 3,
		(int)vr.hidden_vertices[1] / 3);
}

static GLuint vr_simulated_image(long width, long height)
{
	GLuint texture;

	glGenTextures(1, &texture);
	glBindTexture(GL_TEXTURE_2D, texture);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_SRGB8_ALPHA8, (GLsizei)width, (GLsizei)height, 0, GL_RGBA, GL_UNSIGNED_BYTE,
		NULL);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glBindTexture(GL_TEXTURE_2D, 0);
	return texture;
}

/* the headset without a runtime: its images are textures of the game's, and
its frames come at once, with a head held still (debug.vr_simulate_yaw,
_pitch and _roll), for tests and for images of what the headset shows
(debug.vr_dump_frame) */
static int vr_simulate_create(void)
{
	long width, height;
	int eye;

	vr.eyes_recommended[0] = VR_SIMULATED_WIDTH;
	vr.eyes_recommended[1] = VR_SIMULATED_HEIGHT;
	vr.eyes_maximum[0] = VR_SIMULATED_WIDTH * 2;
	vr.eyes_maximum[1] = VR_SIMULATED_HEIGHT * 2;
	vr.eyes_scale = config_real("vr.resolution_scale");
	vr_eyes_size(&width, &height);
	vr.simulated = 1;
	vr_image_rows("simulated");
	vr.format = VR_FORMAT_SRGB8_ALPHA8;
	for (eye = 0; eye < 2; eye++)
	{
		vr.eyes[eye].width = width;
		vr.eyes[eye].height = height;
		vr.eyes[eye].image_count = 1;
		vr.eyes[eye].images[0] = vr_simulated_image(width, height);
	}
	vr.panel.width = VR_PANEL_WIDTH;
	vr.panel.height = VR_PANEL_HEIGHT;
	vr.panel.image_count = 1;
	vr.panel.images[0] = vr_simulated_image(VR_PANEL_WIDTH, VR_PANEL_HEIGHT);
	vr.visor.width = VR_VISOR_WIDTH;
	vr.visor.height = VR_VISOR_HEIGHT;
	vr.visor.image_count = 1;
	vr.visor.images[0] = vr_simulated_image(VR_VISOR_WIDTH, VR_VISOR_HEIGHT);
	vr.scope.width = vr.scope.height = VR_SCOPE_SIZE;
	vr.scope.image_count = 1;
	vr.scope.images[0] = vr_simulated_image(VR_SCOPE_SIZE, VR_SCOPE_SIZE);
	for (eye = 0; eye < VR_RETICLE_COUNT; eye++)
	{
		vr.reticle[eye].width = vr.reticle[eye].height = VR_CROSSHAIR_SIZE;
		vr.reticle[eye].image_count = 1;
		vr.reticle[eye].images[0] = vr_simulated_image(VR_CROSSHAIR_SIZE, VR_CROSSHAIR_SIZE);
	}
	vr.beam.width = VR_BEAM_WIDTH;
	vr.beam.height = VR_BEAM_LENGTH;
	vr.beam.image_count = 1;
	vr.beam.images[0] = vr_simulated_image(VR_BEAM_WIDTH, VR_BEAM_LENGTH);
	if (!vr_create_drawing(width, height))
		return 0;
	vr_simulate_hidden();
	vr.running = 1;
	vr.state = XR_SESSION_STATE_FOCUSED;
	platform_log("vr: a simulated headset (debug.vr_simulate), eyes %ldx%ld", width, height);
	return 1;
}

/* a turn of `yaw` about +y, then `pitch` about +x, then `roll` about -z, its
right side down (radians) */
static void vr_simulate_turn(float yaw, float pitch, float roll, float out[4])
{
	float turn[4] = { 0.0f, 0.0f, 0.0f, 0.0f }, tilt[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	float lean[4] = { 0.0f, 0.0f, 0.0f, 0.0f }, both[4];

	turn[1] = (float)sin(yaw * 0.5f);
	turn[3] = (float)cos(yaw * 0.5f);
	tilt[0] = (float)sin(pitch * 0.5f);
	tilt[3] = (float)cos(pitch * 0.5f);
	lean[2] = -(float)sin(roll * 0.5f);
	lean[3] = (float)cos(roll * 0.5f);
	vr_quaternion_multiply(turn, tilt, both);
	vr_quaternion_multiply(both, lean, out);
}

/* the simulated hands, held before the body, pointing ahead (their grips
turned up as a Touch controller's: VR_SIMULATED_GRIP_TILT), and what
debug.vr_simulate_input has them do: a list of FIRST[-LAST]:HAND.CONTROL
or FIRST[-LAST]:HAND.CONTROL=VALUES (the frames, counted from 1; HAND left
or right; CONTROL trigger, grip, stick=X,Y, click, lower, upper, menu,
index=TOUCH, 1 on the trigger, 0 off it, -1 near it, and thumb=PLACE, 1 on
the stick, 2 the lower button, 3 the upper, 4 the rest, 0 on none, -1 near
them, else as if not felt,
aim=YAW,PITCH,ROLL in degrees, at=X,Y,Z in LOCAL metres), separated by spaces or
semicolons; and head.at=X,Y,Z, the head's place (a hand not placed goes
with it), and head.aim=YAW,PITCH, a turn of the head after the settings' */
static void vr_simulate_hands(void)
{
	const char *at = config_string("debug.vr_simulate_input");
	struct vr_hand head;
	int placed[VR_HAND_COUNT] = { 0, 0 };
	struct vr_fingers_felt felt[VR_HAND_COUNT];
	int hand, axis;

	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		struct vr_hand *state = &vr.frame.hand[hand];

		vr_fingers_unfelt(&felt[hand]);
		memset(state, 0, sizeof(*state));
		state->tracked = 1;
		state->grip.position[0] = hand == VR_HAND_LEFT ? -0.2f : 0.2f;
		state->grip.position[1] = -0.35f;
		state->grip.position[2] = -0.35f;
		state->grip.orientation[3] = 1.0f;
		state->aim = state->grip;
	}
	memset(&head, 0, sizeof(head));
	head.grip.orientation[3] = 1.0f;
	while (at && *at)
	{
		long first, last;
		char *end;
		const char *control;
		size_t length;
		float values[3] = { 1.0f, 0.0f, 0.0f };
		struct vr_hand *state;
		int count = 0;

		while (*at == ' ' || *at == ';')
			at++;
		if (!*at)
			break;
		first = strtol(at, &end, 10);
		if (end == at)
			break;
		at = end;
		last = first;
		if (*at == '-')
		{
			last = strtol(at + 1, &end, 10);
			at = end;
		}
		if (*at++ != ':')
			break;
		if (!strncmp(at, "left.", 5))
		{
			state = &vr.frame.hand[VR_HAND_LEFT];
			at += 5;
		}
		else if (!strncmp(at, "right.", 6))
		{
			state = &vr.frame.hand[VR_HAND_RIGHT];
			at += 6;
		}
		else if (!strncmp(at, "head.", 5))
		{
			state = &head;
			at += 5;
		}
		else
		{
			break;
		}
		control = at;
		while (*at && *at != '=' && *at != ' ' && *at != ';')
			at++;
		length = (size_t)(at - control);
		if (*at == '=')
		{
			do
			{
				values[count++] = (float)strtod(at + 1, &end);
				at = end;
			} while (*at == ',' && count < 3);
		}
		if ((long)vr.frames < first || (long)vr.frames > last)
			continue;
		if (length == 7 && !strncmp(control, "trigger", 7))
			state->trigger = values[0];
		else if (length == 4 && !strncmp(control, "grip", 4))
			state->squeeze = values[0];
		else if (length == 5 && !strncmp(control, "stick", 5))
		{
			state->stick[0] = values[0];
			state->stick[1] = count > 1 ? values[1] : 0.0f;
		}
		else if (length == 5 && !strncmp(control, "click", 5))
			state->buttons |= VR_BUTTON_STICK;
		else if (length == 5 && !strncmp(control, "lower", 5))
			state->buttons |= VR_BUTTON_LOWER;
		else if (length == 5 && !strncmp(control, "upper", 5))
			state->buttons |= VR_BUTTON_UPPER;
		else if (length == 4 && !strncmp(control, "menu", 4))
			state->buttons |= VR_BUTTON_MENU;
		else if (length == 4 && !strncmp(control, "away", 4))
		{
			if (state == &head)
				vr.frame.focused = 0;
			else
				state->tracked = 0;
		}
		else if (length == 5 && !strncmp(control, "index", 5) && state != &head)
		{
			struct vr_fingers_felt *finger = &felt[state == &vr.frame.hand[VR_HAND_LEFT] ? VR_HAND_LEFT : VR_HAND_RIGHT];

			finger->index_touch = values[0] > 0.0f;
			finger->index_near = values[0] != 0.0f;
		}
		else if (length == 5 && !strncmp(control, "thumb", 5) && state != &head)
		{
			struct vr_fingers_felt *finger = &felt[state == &vr.frame.hand[VR_HAND_LEFT] ? VR_HAND_LEFT : VR_HAND_RIGHT];

			for (axis = 0; axis < VR_THUMB_PLACES; axis++)
				finger->thumb_touch[axis] = values[0] == (float)(axis + 1);
			finger->thumb_near = values[0] != 0.0f;
		}
		else if (length == 3 && !strncmp(control, "aim", 3))
		{
			vr_simulate_turn((float)(values[0] * VR_DEGREES), (float)(values[1] * VR_DEGREES),
				(float)(values[2] * VR_DEGREES), state->grip.orientation);
			memcpy(state->aim.orientation, state->grip.orientation, sizeof(state->aim.orientation));
		}
		else if (length == 2 && !strncmp(control, "at", 2))
		{
			memcpy(state->grip.position, values, sizeof(values));
			memcpy(state->aim.position, values, sizeof(values));
			if (state != &head)
				placed[state == &vr.frame.hand[VR_HAND_LEFT] ? VR_HAND_LEFT : VR_HAND_RIGHT] = 1;
		}
	}
	memcpy(vr.frame.head.position, head.grip.position, sizeof(vr.frame.head.position));
	{
		float turned[4];

		vr_quaternion_multiply(head.grip.orientation, vr.frame.head.orientation, turned);
		memcpy(vr.frame.head.orientation, turned, sizeof(turned));
	}
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		for (axis = 0; axis < 3 && !placed[hand]; axis++)
		{
			vr.frame.hand[hand].grip.position[axis] += head.grip.position[axis];
			vr.frame.hand[hand].aim.position[axis] += head.grip.position[axis];
		}
	}
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		struct vr_hand *state = &vr.frame.hand[hand];
		float tilt[4] = { 0.0f, 0.0f, 0.0f, 0.0f };

		/* (a turn about x by a positive angle takes -z toward +y) */
		tilt[0] = sinf(VR_SIMULATED_GRIP_TILT * 0.5f);
		tilt[3] = cosf(VR_SIMULATED_GRIP_TILT * 0.5f);
		vr_quaternion_multiply(state->aim.orientation, tilt, state->grip.orientation);
		if (vr_pressed(state->trigger, (vr.held[hand] & VR_BUTTON_TRIGGER) != 0))
			state->buttons |= VR_BUTTON_TRIGGER;
		if (vr_gripped(hand, state->squeeze, (vr.held[hand] & VR_BUTTON_GRIP) != 0))
			state->buttons |= VR_BUTTON_GRIP;
		vr.held[hand] = state->buttons;
		vr_fingers_pose(state, &felt[hand]);
	}
	vr.frame.controllers = vr.frame.lettered = 1;
}

/* a still head, turned by the settings: yaw left, pitch up, roll to the left */
static void vr_simulate_frame(void)
{
	float yaw = (float)(config_real("debug.vr_simulate_yaw") * VR_DEGREES);
	float pitch = (float)(config_real("debug.vr_simulate_pitch") * VR_DEGREES);
	float roll = (float)(config_real("debug.vr_simulate_roll") * VR_DEGREES);
	float turn[4] = { 0.0f, 0.0f, 0.0f, 0.0f }, tilt[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	float lean[4] = { 0.0f, 0.0f, 0.0f, 0.0f }, both[4], offset[3], side[3] = { 0.0f, 0.0f, 0.0f };
	int eye, axis;

	/* (about LOCAL's +y, +x and +z) */
	turn[1] = (float)sin(yaw * 0.5f);
	turn[3] = (float)cos(yaw * 0.5f);
	tilt[0] = (float)sin(pitch * 0.5f);
	tilt[3] = (float)cos(pitch * 0.5f);
	lean[2] = (float)sin(roll * 0.5f);
	lean[3] = (float)cos(roll * 0.5f);
	vr_quaternion_multiply(turn, tilt, both);
	vr_quaternion_multiply(both, lean, vr.frame.head.orientation);
	vr.frame.focused = 1;
	vr_simulate_hands();
	for (eye = 0; eye < 2; eye++)
	{
		side[0] = eye ? VR_SIMULATED_IPD * 0.5f : -VR_SIMULATED_IPD * 0.5f;
		vr_rotate(vr.frame.head.orientation, side, offset);
		vr.frame.eye[eye] = vr.frame.head;
		for (axis = 0; axis < 3; axis++)
			vr.frame.eye[eye].position[axis] += offset[axis];
		vr.frame.fov[eye] = vr_simulated_fields[eye];
	}
	vr.frame.display_period = 1.0f / 90.0f;
	vr.frame.floor_known = 1;
	vr.frame.floor_height = VR_SIMULATED_FLOOR;
	vr.frame.stereo = 1;
	vr.frame_state.shouldRender = XR_TRUE;
	vr.display_seconds = 1.0 / 90.0;
}

/* ---------- images of the headset's frames (debug.vr_dump_frame) */

/* this stereo frame's images are written: the debug.vr_dump_frame'th, and
every debug.vr_dump_every'th after it */
static int vr_dump_due(void)
{
	long first = config_integer("debug.vr_dump_frame");
	long every = config_integer("debug.vr_dump_every");

	if (first <= 0 || (long)vr.stereo_frames < first)
		return 0;
	if ((long)vr.stereo_frames == first)
		return 1;
	return every > 0 && ((long)vr.stereo_frames - first) % every == 0;
}

/* a texture's pixels into <debug.screenshot_directory>/vr-<name>-<frame>.bmp:
`top_down` for the game's targets, whose row 0 is the picture's top; the
alpha kept for the HUD's panel */
static void vr_dump_texture(GLuint texture, long width, long height, const char *name, int top_down, int alpha)
{
	const char *directory = config_string("debug.screenshot_directory");
	unsigned char header[54] = { 'B', 'M' };
	unsigned long size = (unsigned long)width * (unsigned long)height * 4, index;
	unsigned char *pixels;
	char path[512];
	FILE *file;

	if (!*directory || width <= 0 || height <= 0)
		return;
	pixels = malloc(size);
	if (!pixels)
		return;
	glBindFramebuffer(GL_READ_FRAMEBUFFER, vr.framebuffers[0]);
	glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
	glPixelStorei(GL_PACK_ALIGNMENT, 4);
	glReadPixels(0, 0, (GLsizei)width, (GLsizei)height, GL_BGRA, GL_UNSIGNED_BYTE, pixels);
	glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
	glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
	if (!alpha)
	{
		for (index = 0; index < size; index += 4)
			pixels[index + 3] = 0xff;
	}
	snprintf(path, sizeof(path), "%s/vr-%s-%05lu.bmp", directory, name, vr.stereo_frames);
	file = fopen(path, "wb");
	if (file)
	{
		*(unsigned int *)(header + 2) = (unsigned int)(54 + size);
		*(unsigned int *)(header + 10) = 54;
		*(unsigned int *)(header + 14) = 40;
		*(int *)(header + 18) = (int)width;
		*(int *)(header + 22) = top_down ? -(int)height : (int)height;
		*(unsigned short *)(header + 26) = 1;
		*(unsigned short *)(header + 28) = 32;
		*(unsigned int *)(header + 34) = (unsigned int)size;
		fwrite(header, 1, sizeof(header), file);
		fwrite(pixels, 1, size, file);
		fclose(file);
		platform_log("vr: wrote %s", path);
	}
	free(pixels);
	xgpu_gl_state_invalidate();
}

void vr_initialize(void)
{
	if (!config_boolean("display.vr") || vr.instance != XR_NULL_HANDLE || vr.simulated || vr_failed)
		return;
	vr_trace_start();
	if (config_boolean("debug.vr_simulate"))
	{
		if (!vr_simulate_create())
		{
			vr_dispose();
			vr_failed = 1;
		}
		return;
	}
	vr_failed_why = "The headset did not start. The game's log says why.";
	if (!vr_load_runtime() || !vr_create_instance() || !vr_create_session())
	{
		platform_log("vr: the headset is not used; the game is drawn on the display");
		vr_dispose();
		vr_failed = 1;
		return;
	}
	vr_failed_why = NULL;
	platform_log("vr: session made; waiting for the runtime to start it");
}

const char *vr_failure(void)
{
	return vr_failed ? vr_failed_why : NULL;
}

void vr_try_again(void)
{
	vr_failed = 0;
	vr_initialize();
}

void vr_dispose(void)
{
	void *library = vr.library;
	PFN_xrGetInstanceProcAddr get_instance_proc_address = vr.get_instance_proc_address;
	int eye;

	if (vr.session != XR_NULL_HANDLE)
	{
		for (eye = 0; eye < 2; eye++)
		{
			if (vr.eyes[eye].handle != XR_NULL_HANDLE)
				xrDestroySwapchain(vr.eyes[eye].handle);
		}
		if (vr.panel.handle != XR_NULL_HANDLE)
			xrDestroySwapchain(vr.panel.handle);
		if (vr.visor.handle != XR_NULL_HANDLE)
			xrDestroySwapchain(vr.visor.handle);
		if (vr.scope.handle != XR_NULL_HANDLE)
			xrDestroySwapchain(vr.scope.handle);
		for (eye = 0; eye < VR_RETICLE_COUNT; eye++)
		{
			if (vr.reticle[eye].handle != XR_NULL_HANDLE)
				xrDestroySwapchain(vr.reticle[eye].handle);
		}
		if (vr.beam.handle != XR_NULL_HANDLE)
			xrDestroySwapchain(vr.beam.handle);
		if (vr.local != XR_NULL_HANDLE)
			xrDestroySpace(vr.local);
		if (vr.runtime_local != XR_NULL_HANDLE)
			xrDestroySpace(vr.runtime_local);
		if (vr.view != XR_NULL_HANDLE)
			xrDestroySpace(vr.view);
		if (vr.stage != XR_NULL_HANDLE)
			xrDestroySpace(vr.stage);
		xrDestroySession(vr.session);
	}
	if (vr.instance != XR_NULL_HANDLE && xrDestroyInstance)
		xrDestroyInstance(vr.instance);
	/* (the vertex array and the program are a few bytes, left to the
	context) */
	if (vr.simulated)
	{
		for (eye = 0; eye < 2; eye++)
			glDeleteTextures(1, &vr.eyes[eye].images[0]);
		glDeleteTextures(1, &vr.panel.images[0]);
		glDeleteTextures(1, &vr.visor.images[0]);
		glDeleteTextures(1, &vr.scope.images[0]);
		for (eye = 0; eye < VR_RETICLE_COUNT; eye++)
			glDeleteTextures(1, &vr.reticle[eye].images[0]);
		glDeleteTextures(1, &vr.beam.images[0]);
	}
	if (vr.reticle_pictures[0])
		glDeleteTextures(2, vr.reticle_pictures);
	if (vr.beam_picture)
		glDeleteTextures(1, &vr.beam_picture);
	if (vr.scope_view)
		glDeleteTextures(1, &vr.scope_view);
	if (vr.scope_screen)
		glDeleteTextures(1, &vr.scope_screen);
	if (vr.still_sampler)
		glDeleteSamplers(1, &vr.still_sampler);
	/* (0 for those never made, which it passes over) */
	glDeleteTextures(4, &vr.still_pictures[0][0]);
	if (vr.crosshair[0])
		glDeleteTextures(VR_RETICLE_COUNT, vr.crosshair);
	if (vr.framebuffers[0])
	{
		glDeleteFramebuffers(2, vr.framebuffers);
		glDeleteTextures(1, &vr.mirror);
		glDeleteTextures(1, &vr.panel.shown);
		glDeleteTextures(1, &vr.visor.shown);
		glDeleteTextures(1, &vr.scope.shown);
		for (eye = 0; eye < VR_RETICLE_COUNT; eye++)
			glDeleteTextures(1, &vr.reticle[eye].shown);
		glDeleteTextures(1, &vr.beam.shown);
		vr_window_gl_dispose();
		xgpu_gl_state_invalidate();
	}
	/* (the runtime's library stays loaded: runtimes leave threads behind) */
	memset(&vr, 0, sizeof(vr));
	vr.library = library;
	vr.get_instance_proc_address = get_instance_proc_address;
}

int vr_active(void)
{
	return vr.running;
}

/* ---------- the session's states */

static void vr_session_state(XrSessionState state)
{
	static const char *const names[] =
	{
		"unknown", "idle", "ready", "synchronized", "visible", "focused", "stopping", "loss pending", "exiting"
	};

	platform_log("vr: session %s", state >= 0 && state <= XR_SESSION_STATE_EXITING ? names[state] : "?");
	vr.state = state;
	switch (state)
	{
	case XR_SESSION_STATE_READY:
	{
		XrSessionBeginInfo begin;

		memset(&begin, 0, sizeof(begin));
		begin.type = XR_TYPE_SESSION_BEGIN_INFO;
		begin.primaryViewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
		if (vr_check(xrBeginSession(vr.session, &begin), "xrBeginSession"))
		{
			vr.running = 1;
			vr.refresh_rate_asked = 0;
			vr_hidden_read();
			xgpu_gl_state_invalidate();
		}
		break;
	}
	case XR_SESSION_STATE_STOPPING:
		vr_check(xrEndSession(vr.session), "xrEndSession");
		vr.running = 0;
		break;
	case XR_SESSION_STATE_LOSS_PENDING:
		/* the runtime or the headset went away: the game goes on, on the
		display (vr_frame_begin lets the session go) */
		vr.running = 0;
		vr.lost = 1;
		break;
	case XR_SESSION_STATE_EXITING:
		vr.running = 0;
		if (!vr.exiting)
		{
			SDL_Event quit;

			/* the runtime's own menu quit the game: quit as the window's
			close button does */
			vr.exiting = 1;
			platform_log("vr: the runtime ended the session: quitting");
			memset(&quit, 0, sizeof(quit));
			quit.type = SDL_EVENT_QUIT;
			SDL_PushEvent(&quit);
		}
		break;
	default:
		break;
	}
}

static void vr_poll_events(void)
{
	XrEventDataBuffer event;

	for (;;)
	{
		memset(&event, 0, sizeof(event));
		event.type = XR_TYPE_EVENT_DATA_BUFFER;
		if (xrPollEvent(vr.instance, &event) != XR_SUCCESS)
			break;
		switch (event.type)
		{
		case XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED:
			vr_session_state(((const XrEventDataSessionStateChanged *)&event)->state);
			break;
		case XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING:
			vr_session_state(XR_SESSION_STATE_LOSS_PENDING);
			break;
		case XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING:
			if (((const XrEventDataReferenceSpaceChangePending *)&event)->referenceSpaceType ==
				XR_REFERENCE_SPACE_TYPE_LOCAL)
			{
				/* (the runtime's own takes the place of the button's) */
				vr.recentre = 0;
				if (vr.recentred)
				{
					static const XrPosef origin = { { 0.0f, 0.0f, 0.0f, 1.0f }, { 0.0f, 0.0f, 0.0f } };

					vr.recentred = !vr_local_create(&origin);
				}
				vr.frame.recentres++;
				platform_log("vr: recentred");
			}
			break;
		case XR_TYPE_EVENT_DATA_INTERACTION_PROFILE_CHANGED:
			vr_log_profiles();
			break;
		case XR_TYPE_EVENT_DATA_VISIBILITY_MASK_CHANGED_KHR:
			vr_hidden_read();
			xgpu_gl_state_invalidate();
			break;
		case XR_TYPE_EVENT_DATA_DISPLAY_REFRESH_RATE_CHANGED_FB:
			platform_log("vr: the headset now shows %.1f frames a second, from %.1f",
				((const XrEventDataDisplayRefreshRateChangedFB *)&event)->toDisplayRefreshRate,
				((const XrEventDataDisplayRefreshRateChangedFB *)&event)->fromDisplayRefreshRate);
			break;
		default:
			break;
		}
	}
}

/* ---------- frames */

/* vr.resolution_scale changed: the eyes' new images are made before the old
are let go, so that a runtime short of memory leaves the game as it was. No
image is held between frames. The game's targets follow the new size at
their next look at it (halo_screen_commit); until then the picture is scaled */
static void vr_eyes_resize(void)
{
	struct vr_swapchain eyes[2];
	double scale = config_real("vr.resolution_scale");
	long width, height;
	int eye;

	if (scale == vr.eyes_scale)
		return;
	vr.eyes_scale = scale;
	vr_eyes_size(&width, &height);
	if (width == vr.eyes[0].width && height == vr.eyes[0].height)
		return;
	memset(eyes, 0, sizeof(eyes));
	if (vr.simulated)
	{
		for (eye = 0; eye < 2; eye++)
		{
			eyes[eye].width = width;
			eyes[eye].height = height;
			eyes[eye].image_count = 1;
			eyes[eye].images[0] = vr_simulated_image(width, height);
			glDeleteTextures(1, &vr.eyes[eye].images[0]);
		}
	}
	else if (vr_create_swapchain(&eyes[0], width, height) && vr_create_swapchain(&eyes[1], width, height))
	{
		xrDestroySwapchain(vr.eyes[0].handle);
		xrDestroySwapchain(vr.eyes[1].handle);
	}
	else
	{
		if (eyes[0].handle != XR_NULL_HANDLE)
			xrDestroySwapchain(eyes[0].handle);
		if (eyes[1].handle != XR_NULL_HANDLE)
			xrDestroySwapchain(eyes[1].handle);
		platform_log("vr: no images of %ldx%ld: the eyes stay %ldx%ld", width, height, vr.eyes[0].width,
			vr.eyes[0].height);
		xgpu_gl_state_invalidate();
		return;
	}
	vr.eyes[0] = eyes[0];
	vr.eyes[1] = eyes[1];
	platform_log("vr: eyes %ldx%ld (vr.resolution_scale %.2f)", width, height, scale);
	xgpu_gl_state_invalidate();
}

/* vr.refresh_rate, at the session's start and when it changes: the nearest
rate the headset has, or the runtime's own choice. It is only a request: the
runtime's event says what came of it */
static void vr_refresh_rate(void)
{
	float wanted = (float)config_real("vr.refresh_rate"), rates[VR_REFRESH_RATES], chosen;
	uint32_t count = 0, index;

	if (!xrEnumerateDisplayRefreshRatesFB || !xrRequestDisplayRefreshRateFB ||
		(vr.refresh_rate_asked && wanted == vr.refresh_rate))
	{
		return;
	}
	vr.refresh_rate = wanted;
	if (!vr_check(xrEnumerateDisplayRefreshRatesFB(vr.session, 0, &count, NULL), "listing the refresh rates") ||
		count > VR_REFRESH_RATES ||
		!vr_check(xrEnumerateDisplayRefreshRatesFB(vr.session, count, &count, rates), "listing the refresh rates"))
	{
		vr.refresh_rate_asked = 1;
		return;
	}
	if (!vr.refresh_rate_asked)
	{
		for (index = 0; index < count; index++)
			platform_log("vr: the headset can show %.1f frames a second", rates[index]);
	}
	chosen = vr_nearest_refresh_rate(rates, count, wanted);
	/* (no preference, at the session's start, is what it has already) */
	if (chosen > 0.0f || vr.refresh_rate_asked)
		vr_check(xrRequestDisplayRefreshRateFB(vr.session, chosen), "asking for a refresh rate");
	vr.refresh_rate_asked = 1;
}

static void vr_pose_of(const XrPosef *pose, struct vr_pose *out)
{
	out->position[0] = pose->position.x;
	out->position[1] = pose->position.y;
	out->position[2] = pose->position.z;
	out->orientation[0] = pose->orientation.x;
	out->orientation[1] = pose->orientation.y;
	out->orientation[2] = pose->orientation.z;
	out->orientation[3] = pose->orientation.w;
}

static void vr_scope_finish(void);

static void vr_end_frame(const XrCompositionLayerBaseHeader *const *layers, uint32_t layer_count)
{
	XrFrameEndInfo end;

	/* (held from a frame that ends with no picture) */
	vr_scope_finish();
	if (vr.blink > 0.0f)
		vr.blink -= vr.frame.display_period;
	if (vr.simulated)
	{
		vr.frame_begun = 0;
		return;
	}
	memset(&end, 0, sizeof(end));
	end.type = XR_TYPE_FRAME_END_INFO;
	end.displayTime = vr.frame_state.predictedDisplayTime;
	end.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
	end.layerCount = layer_count;
	end.layers = layers;
	vr_check(xrEndFrame(vr.session, &end), "xrEndFrame");
	vr.frame_begun = 0;
}

void vr_recentre(void)
{
	vr.recentre = 1;
}

/* the recentre asked for: LOCAL from the head's place, ahead where it faces,
level. Between the frames: everything this one locates is in the new one */
static void vr_recentre_now(XrTime time)
{
	XrSpaceLocation head;
	XrSpaceLocationFlags valid = XR_SPACE_LOCATION_ORIENTATION_VALID_BIT | XR_SPACE_LOCATION_POSITION_VALID_BIT;
	XrPosef origin;
	float length;

	if (!vr.recentre)
		return;
	memset(&head, 0, sizeof(head));
	head.type = XR_TYPE_SPACE_LOCATION;
	/* (not tracked just now: at the next frame) */
	if (!XR_SUCCEEDED(xrLocateSpace(vr.view, vr.runtime_local, time, &head)) || (head.locationFlags & valid) != valid ||
		!vr_finite(&head.pose.position.x, 3) || !vr_finite(&head.pose.orientation.x, 4))
	{
		return;
	}
	/* (the turn about the upright alone: the orientation's y and w) */
	origin = head.pose;
	origin.orientation.x = origin.orientation.z = 0.0f;
	length = (float)sqrt(origin.orientation.y * origin.orientation.y + origin.orientation.w * origin.orientation.w);
	/* (the head hangs upside down) */
	if (!(length > 0.1f))
		return;
	origin.orientation.y /= length;
	origin.orientation.w /= length;
	vr.recentre = 0;
	if (!vr_local_create(&origin))
		return;
	vr.recentred = 1;
	vr.frame.recentres++;
	platform_log("vr: recentred by the button, %.2f %.2f %.2f m and %.0f degrees from the runtime's",
		(double)origin.position.x, (double)origin.position.y, (double)origin.position.z,
		2.0 * atan2(origin.orientation.y, origin.orientation.w) * 57.29578);
}

int vr_frame_begin(void)
{
	XrFrameWaitInfo wait;
	XrFrameBeginInfo begin;
	XrViewLocateInfo locate;
	XrViewState view_state;
	XrSpaceLocation head;
	uint32_t count = 0;
	int eye, positions = 0;

	vr.frame.stereo = 0;
	vr.display_seconds = 0.0;
	vr.dumping = 0;
	if (vr.simulated)
	{
		/* (paced as a runtime paces its frames, debug.vr_simulate_paced) */
		if (config_boolean("debug.vr_simulate_paced"))
		{
			static Uint64 next = 0;
			Uint64 now = SDL_GetTicksNS();

			if (now < next)
				SDL_DelayNS(next - now);
			next = (now < next ? next : now) + SDL_NS_PER_SECOND / 90;
		}
		if (vr.frame_begun)
			vr_end_frame(NULL, 0);
		/* (debug.vr_simulate_resolution "FRAME:SCALE": as the menu sets it) */
		if (atol(config_string("debug.vr_simulate_resolution")) == (long)vr.stereo_frames + 1 &&
			strchr(config_string("debug.vr_simulate_resolution"), ':'))
		{
			config_write("vr.resolution_scale", strchr(config_string("debug.vr_simulate_resolution"), ':') + 1);
		}
		vr_eyes_resize();
		vr.frame_begun = 1;
		vr_window_begin();
		vr.eyes_drawn[0] = vr.eyes_drawn[1] = 0;
		vr.scope_drawn = 0;
		vr.visor_drawn = 0;
		memset(vr.reticle_placed, 0, sizeof(vr.reticle_placed));
		memset(vr.crosshair_drawn, 0, sizeof(vr.crosshair_drawn));
		vr.frames++;
		vr_simulate_frame();
		vr.stereo_frames++;
		vr.frame.index = vr.stereo_frames;
		/* (the pace of a run, to compare two) */
		if (!(vr.stereo_frames % 500))
			platform_log("vr: %lu frames, at %.2f seconds", vr.stereo_frames, (double)SDL_GetTicks() / 1000.0);
		vr.dumping = vr_dump_due();
		vr_trace_frame(&vr.frame);
		vr_hands_keep(&vr.keep, &vr.frame, (float)vr.display_seconds);
		return 1;
	}
	if (vr.instance == XR_NULL_HANDLE)
		return 0;
	vr_poll_events();
	if (vr.lost)
	{
		platform_log("vr: the runtime lost the headset; the game is drawn on the display");
		vr_dispose();
		vr_failed = 1;
		return 0;
	}
	if (vr.frame_begun)
		vr_end_frame(NULL, 0);
	if (!vr.running)
		return 0;
	vr_refresh_rate();
	vr_eyes_resize();

	memset(&wait, 0, sizeof(wait));
	wait.type = XR_TYPE_FRAME_WAIT_INFO;
	memset(&vr.frame_state, 0, sizeof(vr.frame_state));
	vr.frame_state.type = XR_TYPE_FRAME_STATE;
	if (!vr_check(xrWaitFrame(vr.session, &wait, &vr.frame_state), "xrWaitFrame"))
		return 0;
	memset(&begin, 0, sizeof(begin));
	begin.type = XR_TYPE_FRAME_BEGIN_INFO;
	if (!vr_check(xrBeginFrame(vr.session, &begin), "xrBeginFrame"))
		return 0;
	vr.frame_begun = 1;
	vr_window_begin();
	vr.eyes_drawn[0] = vr.eyes_drawn[1] = 0;
	vr.scope_drawn = 0;
	vr.visor_drawn = 0;
	memset(vr.reticle_placed, 0, sizeof(vr.reticle_placed));
	memset(vr.crosshair_drawn, 0, sizeof(vr.crosshair_drawn));
	vr.frames++;
	if (vr.last_display_time && vr.frame_state.predictedDisplayTime > vr.last_display_time)
		vr.display_seconds = (double)(vr.frame_state.predictedDisplayTime - vr.last_display_time) * 1e-9;
	vr.last_display_time = vr.frame_state.predictedDisplayTime;
	vr.frame.display_period = (float)((double)vr.frame_state.predictedDisplayPeriod * 1e-9);
	vr.frame.focused = vr.state == XR_SESSION_STATE_FOCUSED;
	vr_recentre_now(vr.frame_state.predictedDisplayTime);
	/* (the menus' frames too, which draw no eyes) */
	vr_read_controllers(vr.frame_state.predictedDisplayTime);
	if (!vr.frame_state.shouldRender)
		return 0;

	memset(&locate, 0, sizeof(locate));
	locate.type = XR_TYPE_VIEW_LOCATE_INFO;
	locate.viewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
	locate.displayTime = vr.frame_state.predictedDisplayTime;
	locate.space = vr.local;
	memset(&view_state, 0, sizeof(view_state));
	view_state.type = XR_TYPE_VIEW_STATE;
	memset(vr.views, 0, sizeof(vr.views));
	vr.views[0].type = vr.views[1].type = XR_TYPE_VIEW;
	if (!XR_SUCCEEDED(xrLocateViews(vr.session, &locate, &view_state, 2, &count, vr.views)) || count != 2 ||
		!(view_state.viewStateFlags & XR_VIEW_STATE_ORIENTATION_VALID_BIT))
	{
		return 0;
	}
	memset(&head, 0, sizeof(head));
	head.type = XR_TYPE_SPACE_LOCATION;
	if (!XR_SUCCEEDED(xrLocateSpace(vr.view, vr.local, vr.frame_state.predictedDisplayTime, &head)) ||
		!(head.locationFlags & XR_SPACE_LOCATION_ORIENTATION_VALID_BIT))
	{
		return 0;
	}
	vr_pose_of(&head.pose, &vr.frame.head);
	vr_locate_floor(vr.frame_state.predictedDisplayTime);
	for (eye = 0; eye < 2; eye++)
	{
		vr_pose_of(&vr.views[eye].pose, &vr.frame.eye[eye]);
		vr.frame.fov[eye].left = vr.views[eye].fov.angleLeft;
		vr.frame.fov[eye].right = vr.views[eye].fov.angleRight;
		vr.frame.fov[eye].up = vr.views[eye].fov.angleUp;
		vr.frame.fov[eye].down = vr.views[eye].fov.angleDown;
	}
	/* tracking that has only the head's turn (a Rift's sensors out of
	sight) keeps the last positions: the eyes' offsets from the head stay
	the turned IPD */
	positions = (view_state.viewStateFlags & XR_VIEW_STATE_POSITION_VALID_BIT) &&
		(head.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT);
	if (positions)
	{
		memcpy(vr.positions[0], vr.frame.head.position, sizeof(vr.positions[0]));
		memcpy(vr.positions[1], vr.frame.eye[0].position, sizeof(vr.positions[1]));
		memcpy(vr.positions[2], vr.frame.eye[1].position, sizeof(vr.positions[2]));
		vr.positions_valid = 1;
	}
	else if (vr.positions_valid)
	{
		memcpy(vr.frame.head.position, vr.positions[0], sizeof(vr.positions[0]));
		memcpy(vr.frame.eye[0].position, vr.positions[1], sizeof(vr.positions[1]));
		memcpy(vr.frame.eye[1].position, vr.positions[2], sizeof(vr.positions[2]));
	}
	if (!vr_finite(vr.frame.head.position, 3) || !vr_finite(vr.frame.head.orientation, 4) ||
		!vr_finite(vr.frame.eye[0].position, 3) || !vr_finite(vr.frame.eye[1].position, 3) ||
		!vr_finite(&vr.frame.fov[0].left, 4) || !vr_finite(&vr.frame.fov[1].left, 4))
	{
		return 0;
	}
	vr.frame.stereo = 1;
	vr.stereo_frames++;
	vr.frame.index = vr.stereo_frames;
	vr.dumping = vr_dump_due();
	/* (the trace has what the runtime gave) */
	vr_trace_frame(&vr.frame);
	vr_hands_keep(&vr.keep, &vr.frame, (float)vr.display_seconds);
	if (vr.stereo_frames == 1)
		vr_log_eyes();
	return 1;
}

/* once, what each eye sees and how far apart the eyes are: a player's log
says how much of the view the still edges and the HUD have on that headset */
static void vr_log_eyes(void)
{
	float const degrees = 57.29578f;
	float apart[3];
	short axis, eye;

	for (axis = 0; axis < 3; axis++)
		apart[axis] = vr.frame.eye[1].position[axis] - vr.frame.eye[0].position[axis];
	for (eye = 0; eye < 2; eye++)
	{
		struct vr_fov const *fov = &vr.frame.fov[eye];

		platform_log("vr: the %s eye sees %.1f degrees left, %.1f right, %.1f up, %.1f down", eye ? "right" : "left",
			-fov->left * degrees, fov->right * degrees, fov->up * degrees, -fov->down * degrees);
	}
	platform_log("vr: the eyes %.1f mm apart",
		1000.0 * sqrt(apart[0] * apart[0] + apart[1] * apart[1] + apart[2] * apart[2]));
}

/* the floor under LOCAL's origin (the last known while the runtime loses
it: a guardian not set, the sensors covered) */
static void vr_locate_floor(XrTime time)
{
	XrSpaceLocation floor;

	if (vr.stage == XR_NULL_HANDLE)
		return;
	memset(&floor, 0, sizeof(floor));
	floor.type = XR_TYPE_SPACE_LOCATION;
	if (!XR_SUCCEEDED(xrLocateSpace(vr.local, vr.stage, time, &floor)) ||
		!(floor.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT) || !vr_finite(&floor.pose.position.y, 1) ||
		!(floor.pose.position.y > 0.3f && floor.pose.position.y < 2.5f))
	{
		return;
	}
	if (!vr.frame.floor_known)
		platform_log("vr: the floor %.2f m under LOCAL's origin", (double)floor.pose.position.y);
	vr.frame.floor_known = 1;
	vr.frame.floor_height = floor.pose.position.y;
}

struct vr_frame const *vr_frame_get(void)
{
	return &vr.frame;
}

int vr_frame_seconds(double *seconds)
{
	if (!vr.running || vr.display_seconds <= 0.0)
		return 0;
	*seconds = vr.display_seconds;
	return 1;
}

int vr_screen_size(long *width, long *height)
{
	/* (while the runtime runs the session: else the window's own) */
	if (!vr.running || !vr.eyes[0].width)
		return 0;
	*width = vr.eyes[0].width;
	*height = vr.eyes[0].height;
	return 1;
}

static GLuint vr_acquire(struct vr_swapchain *swapchain)
{
	XrSwapchainImageAcquireInfo acquire;
	XrSwapchainImageWaitInfo wait;
	uint32_t index = 0;

	if (vr.simulated)
	{
		swapchain->acquired = 1;
		swapchain->index = 0;
		return swapchain->images[0];
	}
	memset(&acquire, 0, sizeof(acquire));
	acquire.type = XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO;
	if (!vr_check(xrAcquireSwapchainImage(swapchain->handle, &acquire, &index), "xrAcquireSwapchainImage"))
		return 0;
	memset(&wait, 0, sizeof(wait));
	wait.type = XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO;
	wait.timeout = XR_INFINITE_DURATION;
	/* (an image acquired goes back, whatever then fails: else the chain runs
	out of them) */
	if (index >= swapchain->image_count ||
		!vr_check(xrWaitSwapchainImage(swapchain->handle, &wait), "xrWaitSwapchainImage"))
	{
		XrSwapchainImageReleaseInfo release;

		memset(&release, 0, sizeof(release));
		release.type = XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO;
		xrReleaseSwapchainImage(swapchain->handle, &release);
		return 0;
	}
	swapchain->acquired = 1;
	swapchain->index = index;
	return swapchain->images[index];
}

static void vr_release(struct vr_swapchain *swapchain)
{
	XrSwapchainImageReleaseInfo release;

	if (!swapchain->acquired)
		return;
	if (vr.simulated)
	{
		swapchain->acquired = 0;
		return;
	}
	memset(&release, 0, sizeof(release));
	release.type = XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO;
	vr_check(xrReleaseSwapchainImage(swapchain->handle, &release), "xrReleaseSwapchainImage");
	swapchain->acquired = 0;
}

/* what the window shows this frame (vr.window_view, vr.window_hud) */
static void vr_window_begin(void)
{
	const char *view = config_string("vr.window_view");

	vr.window_kept = 0;
	vr.window_both = strcmp(view, "left") && strcmp(view, "right");
	/* (both: from the weapon's side, vr_window.c) */
	vr.window_eye = vr.window_both ? !config_boolean("vr.left_handed") : !strcmp(view, "right");
	vr.window_hud = config_boolean("vr.window_hud");
}

/* a layer's image goes to the runtime, which takes it for itself: the window
keeps what it shows (small ones shown small: with their mipmaps) */
static void vr_release_shown(struct vr_swapchain *swapchain)
{
	GLuint image = swapchain->images[swapchain->index];

	if (swapchain->acquired && vr.window_hud)
	{
		if (!swapchain->shown)
		{
			glGenTextures(1, &swapchain->shown);
			glBindTexture(GL_TEXTURE_2D, swapchain->shown);
			glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, (GLsizei)swapchain->width, (GLsizei)swapchain->height, 0, GL_RGBA,
				GL_UNSIGNED_BYTE, NULL);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		}
		glBindFramebuffer(GL_READ_FRAMEBUFFER, vr.framebuffers[0]);
		glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, image, 0);
		glBindFramebuffer(GL_DRAW_FRAMEBUFFER, vr.framebuffers[1]);
		glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, swapchain->shown, 0);
		glDisable(GL_SCISSOR_TEST);
		glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
		glBlitFramebuffer(0, 0, (GLint)swapchain->width, (GLint)swapchain->height, 0, 0, (GLint)swapchain->width,
			(GLint)swapchain->height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
		glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
		glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
		glBindFramebuffer(GL_FRAMEBUFFER, 0);
		glBindTexture(GL_TEXTURE_2D, swapchain->shown);
		glGenerateMipmap(GL_TEXTURE_2D);
		glBindTexture(GL_TEXTURE_2D, 0);
	}
	vr_release(swapchain);
}

/* the picture (a texture whose rows are from the top) into a texture
whose rows are from the bottom, as OpenGL's and the runtime's are; into a
runtime's `image`, as that runtime takes them */
static void vr_copy(GLuint source, long source_width, long source_height, GLuint destination, long width, long height,
	int image)
{
	GLint top = image && vr.rows_from_top ? 0 : (GLint)height, bottom = (GLint)height - top;

	glBindFramebuffer(GL_READ_FRAMEBUFFER, vr.framebuffers[0]);
	glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, source, 0);
	glBindFramebuffer(GL_DRAW_FRAMEBUFFER, vr.framebuffers[1]);
	glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, destination, 0);
	glDisable(GL_SCISSOR_TEST);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	glBlitFramebuffer(0, 0, (GLint)source_width, (GLint)source_height, 0, top, (GLint)width, bottom,
		GL_COLOR_BUFFER_BIT, source_width == width && source_height == height ? GL_NEAREST : GL_LINEAR);
	glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
	glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
}

/* the comfort vignette (vr.vignette) over an eye's image: from a clear
field 85 degrees from the eye's axis at rest to 35 at its fullest, the dark
20 degrees beyond */
static void vr_draw_vignette(int eye, GLuint image)
{
	float clear, dark, bounds[4];

	if (!vr.vignette_program || !(vr.vignette > 0.01f))
		return;
	clear = (85.0f - 50.0f * (vr.vignette < 1.0f ? vr.vignette : 1.0f)) * VR_DEGREES;
	dark = clear + 20.0f * VR_DEGREES;
	if (dark > 89.0f * VR_DEGREES)
		dark = 89.0f * VR_DEGREES;
	glBindFramebuffer(GL_FRAMEBUFFER, vr.framebuffers[1]);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, image, 0);
	glViewport(0, 0, (GLsizei)vr.eyes[eye].width, (GLsizei)vr.eyes[eye].height);
	glDisable(GL_SCISSOR_TEST);
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_STENCIL_TEST);
	glDisable(GL_CULL_FACE);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	glEnable(GL_BLEND);
	glBlendEquation(GL_FUNC_ADD);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	glUseProgram(vr.vignette_program);
	bounds[0] = (float)tan(vr.frame.fov[eye].left);
	bounds[1] = (float)tan(vr.frame.fov[eye].right);
	bounds[2] = (float)tan(vr.frame.fov[eye].down);
	bounds[3] = (float)tan(vr.frame.fov[eye].up);
	glUniform4fv(vr.vignette_bounds, 1, bounds);
	glUniform2f(vr.vignette_radii, (float)tan(clear), (float)tan(dark));
	glBindVertexArray(vr.vertex_array);
	glDrawArrays(GL_TRIANGLES, 0, 3);
	glDisable(GL_BLEND);
	glUseProgram(0);
	if (vr.dumping)
		vr_dump_texture(image, vr.eyes[eye].width, vr.eyes[eye].height, eye ? "vignette1" : "vignette0",
			vr.rows_from_top, 0);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
	glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void vr_mark_near(int width, int height, float nearest)
{
	if (!vr.still_near_program || !vr.still.held)
		return;
	glViewport(0, 0, width, height);
	glDisable(GL_SCISSOR_TEST);
	glDisable(GL_CULL_FACE);
	glDisable(GL_BLEND);
	glEnable(GL_STENCIL_TEST);
	glStencilFunc(GL_EQUAL, 1, 1);
	glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
	glEnable(GL_DEPTH_TEST);
	glDepthFunc(GL_ALWAYS);
	glDepthMask(GL_TRUE);
	/* (whatever the triangle's own depth) */
	glDepthRange(nearest, nearest);
	glUseProgram(vr.still_near_program);
	glBindVertexArray(vr.vertex_array);
	glDrawArrays(GL_TRIANGLES, 0, 3);
	glUseProgram(0);
	glDepthRange(0.0, 1.0);
	glDisable(GL_STENCIL_TEST);
	glDisable(GL_DEPTH_TEST);
}

/* the hidden area of an eye over the target just cleared: black and nearest,
so that nothing behind it is shaded; 1 when it drew (the GL state is then
the caller's to forget). The clip space's y is up the picture, as the eye's
own projection's */
int vr_hidden_draw(int eye, int x, int y, int width, int height, float nearest)
{
	float bounds[4];

	if (eye < 0 || eye > 1 || !vr.hidden_program || !vr.hidden_vertices[eye] || !vr.frame.stereo)
		return 0;
	glViewport(x, y, width, height);
	glDisable(GL_SCISSOR_TEST);
	glDisable(GL_STENCIL_TEST);
	glDisable(GL_CULL_FACE);
	glDisable(GL_BLEND);
	glEnable(GL_DEPTH_TEST);
	glDepthFunc(GL_ALWAYS);
	glDepthMask(GL_TRUE);
	glDepthRange(0.0, 1.0);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	glUseProgram(vr.hidden_program);
	bounds[0] = (float)tan(vr.frame.fov[eye].left);
	bounds[1] = (float)tan(vr.frame.fov[eye].right);
	bounds[2] = (float)tan(vr.frame.fov[eye].down);
	bounds[3] = (float)tan(vr.frame.fov[eye].up);
	glUniform4fv(vr.hidden_bounds, 1, bounds);
	glUniform1f(vr.hidden_depth, nearest);
	glBindVertexArray(vr.hidden_arrays[eye]);
	glDrawArrays(GL_TRIANGLES, 0, vr.hidden_vertices[eye]);
	/* (once: that it is drawn at all) */
	if (!vr.hidden_drawn)
		platform_log("vr: the hidden area drawn, %d triangles in eye %d", (int)vr.hidden_vertices[eye] / 3, eye);
	vr.hidden_drawn = 1;
	glUseProgram(0);
	return 1;
}

int vr_wants_depth(void)
{
	return (vr.still_edges_program && vr.still.held) || vr.window_both;
}

void vr_still_edges(float amount, float turn, float heading, int cut, int quick)
{
	vr.still.quick = quick;
	vr.still_amount = amount > 0.01f ? amount : 0.0f;
	vr.still_turn = turn;
	vr_still_step(&vr.still, vr.still_amount, heading, vr.frame.display_period, cut || vr.blink > 0.0f);
}

/* the pictures the still edges are kept in, for the eyes' size, with nothing
in them as they are made; 0 when there are none */
static int vr_still_pictures(void)
{
	long width = (vr.eyes[0].width + 1) / 2, height = (vr.eyes[0].height + 1) / 2;
	int eye, slot;

	if (width <= 0 || height <= 0)
		return 0;
	if (vr.still_width == width && vr.still_height == height)
		return 1;
	glBindFramebuffer(GL_FRAMEBUFFER, vr.framebuffers[1]);
	glDisable(GL_SCISSOR_TEST);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
	for (eye = 0; eye < 2; eye++)
	{
		for (slot = 0; slot < 2; slot++)
		{
			if (!vr.still_pictures[eye][slot])
				glGenTextures(1, &vr.still_pictures[eye][slot]);
			glBindTexture(GL_TEXTURE_2D, vr.still_pictures[eye][slot]);
			glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, (GLsizei)width, (GLsizei)height, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
			glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, vr.still_pictures[eye][slot], 0);
			glClear(GL_COLOR_BUFFER_BIT);
			memcpy(vr.still_orientation[eye][slot], vr.frame.eye[eye].orientation, sizeof(vr.still_orientation[eye][slot]));
		}
	}
	glBindTexture(GL_TEXTURE_2D, 0);
	vr.still_width = width;
	vr.still_height = height;
	return 1;
}

/* the still edges (vr.still_edges, vr_still.c) of an eye: its picture kept
when this frame's is to be (`image` 0), or the edges drawn over its image */
static void vr_draw_still(int eye, GLuint image, GLuint texture, GLuint depth, const float scale[2])
{
	float bounds[4], back[4], turns[8], middle[4] = { 0.0f }, shape[4] = { 0.0f }, about[4] = { 0.0f }, now[4];
	int slot, unit;

	if (!vr.still_edges_program || !vr.still.held || !depth || !vr_still_pictures() || (!image && vr.still.take < 0))
		return;
	bounds[0] = (float)tan(vr.frame.fov[eye].left);
	bounds[1] = (float)tan(vr.frame.fov[eye].right);
	bounds[2] = (float)tan(vr.frame.fov[eye].down);
	bounds[3] = (float)tan(vr.frame.fov[eye].up);
	glBindFramebuffer(GL_FRAMEBUFFER, vr.framebuffers[1]);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
		image ? image : vr.still_pictures[eye][vr.still.take], 0);
	glDisable(GL_SCISSOR_TEST);
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_STENCIL_TEST);
	glDisable(GL_CULL_FACE);
	glDisable(GL_BLEND);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	glActiveTexture(GL_TEXTURE1);
	glBindTexture(GL_TEXTURE_2D, depth);
	glBindSampler(1, vr.still_sampler);
	glBindSampler(0, 0);
	if (!image)
	{
		glViewport(0, 0, (GLsizei)vr.still_width, (GLsizei)vr.still_height);
		glUseProgram(vr.still_keep_program);
		glUniform4fv(vr.still_keep_bounds, 1, bounds);
		glUniform2f(vr.still_keep_scale, scale[0], scale[1]);
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, texture);
		memcpy(vr.still_orientation[eye][vr.still.take], vr.frame.eye[eye].orientation,
			sizeof(vr.still_orientation[eye][vr.still.take]));
	}
	else
	{
		glViewport(0, 0, (GLsizei)vr.eyes[eye].width, (GLsizei)vr.eyes[eye].height);
		glUseProgram(vr.still_edges_program);
		glUniform4fv(vr.still_bounds, 1, bounds);
		glUniform2f(vr.still_scale, scale[0], scale[1]);
		for (unit = 0; unit < 2; unit++)
		{
			slot = unit ? !vr.still.newest : vr.still.newest;
			memcpy(back, vr.still_orientation[eye][slot], sizeof(back));
			back[0] = -back[0];
			back[1] = -back[1];
			back[2] = -back[2];
			/* (the older one's world where the newest has it: vr_still.c) */
			about[1] = (float)sin(unit ? vr_still_older_turn(&vr.still) * 0.5f : 0.0f);
			about[3] = (float)cos(unit ? vr_still_older_turn(&vr.still) * 0.5f : 0.0f);
			vr_quaternion_multiply(about, vr.frame.eye[eye].orientation, now);
			vr_quaternion_multiply(back, now, &turns[unit * 4]);
			glActiveTexture(unit ? GL_TEXTURE2 : GL_TEXTURE0);
			glBindTexture(GL_TEXTURE_2D, vr.still_pictures[eye][slot]);
			glBindSampler(unit ? 2 : 0, 0);
		}
		vr_still_field(vr.still_amount, vr.still_turn, middle, shape);
		shape[2] = vr.still.fade;
		shape[3] = vr.still.quick ? 1.0f : 0.0f;
		glUniform4fv(vr.still_turns, 2, turns);
		glUniform4fv(vr.still_middle, 1, middle);
		glUniform4fv(vr.still_shape, 1, shape);
		glEnable(GL_BLEND);
		glBlendEquation(GL_FUNC_ADD);
		glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
	}
	glBindVertexArray(vr.vertex_array);
	glDrawArrays(GL_TRIANGLES, 0, 3);
	glDisable(GL_BLEND);
	glUseProgram(0);
	for (unit = 0; unit < 3; unit++)
	{
		glActiveTexture(GL_TEXTURE0 + unit);
		glBindTexture(GL_TEXTURE_2D, 0);
		glBindSampler(unit, 0);
	}
	glActiveTexture(GL_TEXTURE0);
	if (image && vr.dumping)
		vr_dump_texture(image, vr.eyes[eye].width, vr.eyes[eye].height, eye ? "still1" : "still0", vr.rows_from_top, 0);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
	glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void vr_vignette(float amount)
{
	vr.vignette = amount > 0.0f && amount <= 1.0f ? amount : amount > 1.0f ? 1.0f : 0.0f;
}

/* ---------- a level's loading (vr.loading) */

static GLuint vr_loading_program(void)
{
	GLuint program = vr_image_program(vr_loading_fragment_text, "the loading's");

	if (!program)
		return 0;
	vr.loading_rows = glGetUniformLocation(program, "rows");
	vr.loading_place = glGetUniformLocation(program, "place");
	vr.loading_rays = glGetUniformLocation(program, "rays");
	vr.loading_state = glGetUniformLocation(program, "state");
	return program;
}

/* the seconds since the ring was last stepped: a load's frames come as they can */
static float vr_loading_seconds(void)
{
	Uint64 now = SDL_GetTicksNS(), was = vr.loading_when;

	vr.loading_when = now;
	return was ? (float)((double)(now - was) * 1e-9) : 0.0f;
}

/* the ring as an eye sees it over `image`, so much of it (1: all, with nothing
of the image left) */
static void vr_draw_loading(int eye, GLuint image, long width, long height, float rows, float shown)
{
	struct vr_fov const *fov = &vr.frame.fov[eye];
	float tangents[4], place[4], rays[3][3], given[3][4];
	int ray;

	tangents[0] = tanf(fov->left);
	tangents[1] = tanf(fov->right);
	tangents[2] = tanf(fov->down);
	tangents[3] = tanf(fov->up);
	vr_loading_rays(&vr.loading, &vr.frame.eye[eye], tangents, place, rays);
	place[3] = (tangents[1] - tangents[0]) / (float)width;
	memset(given, 0, sizeof(given));
	for (ray = 0; ray < 3; ray++)
		memcpy(given[ray], rays[ray], sizeof(rays[ray]));
	glUseProgram(vr.loading_program);
	glUniform1f(vr.loading_rows, rows);
	glUniform4fv(vr.loading_place, 1, place);
	glUniform4fv(vr.loading_rays, 3, &given[0][0]);
	glUniform2f(vr.loading_state, vr.loading.built, shown);
	vr_draw_program(vr.loading_program, 0, image, (GLsizei)width, (GLsizei)height, shown < 1.0f);
	glDisable(GL_BLEND);
	glUseProgram(0);
}

/* the eyes of a load's frame, and the window's mirror; 0 if they are not drawn
(vr.loading "screen", or no program): the flat screen is, then */
static int vr_loading_eyes(void)
{
	int eye;

	if (!vr.frame.stereo || !vr.frame_state.shouldRender || !vr.loading.on)
		return 0;
	if (!vr.loading_program && !vr.loading_tried)
		vr.loading_program = vr_loading_program();
	vr.loading_tried = 1;
	if (!vr.loading_program)
		return 0;
	for (eye = 0; eye < 2; eye++)
	{
		GLuint image = vr_acquire(&vr.eyes[eye]);

		if (!image)
			return 0;
		vr_draw_loading(eye, image, vr.eyes[eye].width, vr.eyes[eye].height, vr.rows_from_top ? -1.0f : 1.0f, 1.0f);
		if (vr.dumping)
			vr_dump_texture(image, vr.eyes[eye].width, vr.eyes[eye].height, eye ? "loading1" : "loading0",
				vr.rows_from_top, 0);
		vr_release(&vr.eyes[eye]);
		vr.eyes_drawn[eye] = 1;
	}
	vr_draw_loading(vr.window_eye, vr.mirror, vr.mirror_width, vr.mirror_height, 1.0f, 1.0f);
	return 1;
}

void vr_loading_at(float done)
{
	if (!vr_active())
		return;
	/* (a load runs inside one pass of the main loop, which began one frame: the
	others are begun here, or the headset is shown nothing till it is over) */
	if (!vr.frame_begun)
		vr_frame_begin();
	if (!vr.frame_begun)
		return;
	vr.loading_now = 1;
	if (vr.frame.stereo && !strcmp(config_string("vr.loading"), "ring"))
		vr_loading_step(&vr.loading, &vr.frame.head, done, vr_loading_seconds());
}

void vr_keep_eye(int eye, unsigned int texture, int width, int height, unsigned int depth, const float near_scale[2],
	float weapon, float nearest)
{
	if (vr.window_both && vr.frame_begun && vr.frame.stereo && (eye == 0 || eye == 1) &&
		vr_window_gl_keep(eye, texture, depth, width, height, near_scale, weapon, nearest))
	{
		vr.window_kept |= 1 << eye;
	}
}

void vr_resolve_eye(int eye, unsigned int texture, int width, int height, unsigned int depth,
	const float near_scale[2])
{
	GLuint image;

	if (!vr.frame_begun || !vr.frame.stereo || eye < 0 || eye > 1)
		return;
	if (vr.dumping)
		vr_dump_texture(texture, width, height, eye ? "eye1" : "eye0", 1, 0);
	vr_draw_still(eye, 0, texture, depth, near_scale);
	image = vr_acquire(&vr.eyes[eye]);
	if (image)
	{
		if (vr.blink > 0.0f)
		{
			glBindFramebuffer(GL_DRAW_FRAMEBUFFER, vr.framebuffers[1]);
			glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, image, 0);
			glDisable(GL_SCISSOR_TEST);
			glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
			glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
			glClear(GL_COLOR_BUFFER_BIT);
			glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
		}
		else
		{
			vr_copy(texture, width, height, image, vr.eyes[eye].width, vr.eyes[eye].height, 1);
			vr_draw_still(eye, image, texture, depth, near_scale);
			vr_draw_vignette(eye, image);
			/* (the level shows through a loading's ring as that goes) */
			if (vr.loading.on && vr.loading_program)
			{
				if (eye == 0 || !vr.loading.leaving)
					vr.loading_left = vr_loading_leave(&vr.loading, vr_loading_seconds());
				if (vr.loading_left > 0.0f)
				{
					vr_draw_loading(eye, image, vr.eyes[eye].width, vr.eyes[eye].height,
						vr.rows_from_top ? -1.0f : 1.0f, vr.loading_left < 1.0f ? vr.loading_left : 0.999f);
					if (vr.dumping)
						vr_dump_texture(image, vr.eyes[eye].width, vr.eyes[eye].height,
							eye ? "loading1" : "loading0", vr.rows_from_top, 0);
				}
			}
		}
		vr_release(&vr.eyes[eye]);
		vr.eyes_drawn[eye] = 1;
	}
	/* the window's mirror: its eye's, unless it has both, kept with their depth */
	if (eye == vr.window_eye && !(vr.window_kept & 1 << eye))
		vr_copy(texture, width, height, vr.mirror, vr.mirror_width, vr.mirror_height, 0);
	glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
	glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
}

void vr_resolve_scope(unsigned int texture, int width, int height, int x0, int y0, int x1, int y1)
{
	GLuint image;

	(void)width;
	(void)height;
	if (!vr.frame_begun || !vr.frame.stereo || x1 <= x0 || y1 <= y0)
		return;
	image = vr.scope_on_screen ? vr.scope_screen : vr_acquire(&vr.scope);
	if (!image)
		return;
	/* (rows from the top into an image's from the bottom, or as the runtime
	takes them) */
	glBindFramebuffer(GL_READ_FRAMEBUFFER, vr.framebuffers[0]);
	glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
	glBindFramebuffer(GL_DRAW_FRAMEBUFFER, vr.framebuffers[1]);
	glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, image, 0);
	glDisable(GL_SCISSOR_TEST);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	if (vr.scope_on_screen)
	{
		glBlitFramebuffer(x0, y0, x1, y1, 0, VR_SCOPE_SCREEN_HEIGHT, VR_SCOPE_SCREEN_WIDTH, 0, GL_COLOR_BUFFER_BIT,
			GL_LINEAR);
	}
	else
	{
		glBlitFramebuffer(x0, y0, x1, y1, 0, vr.rows_from_top ? 0 : VR_SCOPE_SIZE, VR_SCOPE_SIZE,
			vr.rows_from_top ? VR_SCOPE_SIZE : 0, GL_COLOR_BUFFER_BIT, GL_LINEAR);
	}
	glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
	glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
	glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
	glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
	if (vr.scope_on_screen)
	{
		glBindTexture(GL_TEXTURE_2D, image);
		glGenerateMipmap(GL_TEXTURE_2D);
		glBindTexture(GL_TEXTURE_2D, 0);
		return;
	}
	vr.scope_held = 1;
	vr.scope_drawn = 1;
}

/* the lens cut out of the picture in its image; or, with no `picture`, its
light alone over a clear ground */
static void vr_draw_lens(GLuint image, int picture)
{
	if (!vr.lens_program)
		return;
	glBindFramebuffer(GL_FRAMEBUFFER, vr.framebuffers[1]);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, image, 0);
	glViewport(0, 0, VR_SCOPE_SIZE, VR_SCOPE_SIZE);
	glDisable(GL_SCISSOR_TEST);
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_STENCIL_TEST);
	glDisable(GL_CULL_FACE);
	glUseProgram(vr.lens_program);
	glBindVertexArray(vr.vertex_array);
	glUniform1f(glGetUniformLocation(vr.lens_program, "light"), vr.scope_light);
	if (picture)
	{
		glEnable(GL_BLEND);
		glBlendEquation(GL_FUNC_ADD);
		glBlendFunc(GL_ONE, GL_SRC_ALPHA);
		glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
		glUniform1i(glGetUniformLocation(vr.lens_program, "shape"), 0);
		glDrawArrays(GL_TRIANGLES, 0, 3);
		glDisable(GL_BLEND);
		glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_TRUE);
		glUniform1i(glGetUniformLocation(vr.lens_program, "shape"), 1);
		glDrawArrays(GL_TRIANGLES, 0, 3);
	}
	else
	{
		glDisable(GL_BLEND);
		glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
		glUniform1i(glGetUniformLocation(vr.lens_program, "shape"), 2);
		glDrawArrays(GL_TRIANGLES, 0, 3);
	}
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
	glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

/* the scope's image is finished: given to the runtime */
static void vr_scope_finish(void)
{
	int light = !vr.scope_drawn && vr.scope_light > 0.0f && vr.lens_program && vr.frame_begun && vr.frame.stereo &&
		vr_acquire(&vr.scope);

	if (!vr.scope_held && !light)
		return;
	vr_draw_lens(vr.scope.images[vr.scope.index], !light);
	if (vr.dumping)
	{
		vr_dump_texture(vr.scope.images[vr.scope.index], VR_SCOPE_SIZE, VR_SCOPE_SIZE, "scope", 0, 0);
		platform_log("vr: frame %lu scope at %.3f %.3f %.3f, turned %.4f %.4f %.4f %.4f, %.3f m wide", vr.stereo_frames,
			vr.scope_pose.position[0], vr.scope_pose.position[1], vr.scope_pose.position[2],
			vr.scope_pose.orientation[0], vr.scope_pose.orientation[1], vr.scope_pose.orientation[2],
			vr.scope_pose.orientation[3], vr.scope_width);
	}
	vr_release_shown(&vr.scope);
	vr.scope_held = 0;
	vr.scope_drawn = 1;
}

void vr_blink(float seconds)
{
	if (seconds > vr.blink)
		vr.blink = seconds;
}

void vr_reticle_place(int reticle, const float position[3], int target)
{
	if (reticle < 0 || reticle >= VR_RETICLE_COUNT || !vr_finite(position, 3))
		return;
	memcpy(vr.reticle_position[reticle], position, sizeof(vr.reticle_position[reticle]));
	vr.reticle_target[reticle] = target != 0;
	vr.reticle_placed[reticle] = 1;
}

/* a reticle's layer: its picture into its image, a quad where the shot
lands, facing the head, as wide to the eye wherever it is */
static int vr_reticle_layer(int reticle, XrCompositionLayerQuad *quad)
{
	float offset[3], distance, yaw, pitch, turn[4] = { 0.0f, 0.0f, 0.0f, 0.0f }, tilt[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	float both[4];
	GLuint image;
	int axis;

	/* (the crosshairs are the HUD's, which the helmet takes along) */
	if (!vr.reticle_placed[reticle] || vr_input_menus() || vr_input_hud_power() < 1.0f)
		return 0;
	for (axis = 0; axis < 3; axis++)
		offset[axis] = vr.frame.head.position[axis] - vr.reticle_position[reticle][axis];
	distance = sqrtf(offset[0] * offset[0] + offset[1] * offset[1] + offset[2] * offset[2]);
	if (!(distance > 0.05f))
		return 0;
	image = vr_acquire(&vr.reticle[reticle]);
	if (!image)
		return 0;
	/* (the weapon's crosshair as the HUD drew it, or the ring) */
	if (vr.crosshair_drawn[reticle])
	{
		vr_draw_picture(vr.crosshair[reticle], image, VR_CROSSHAIR_SIZE, VR_CROSSHAIR_SIZE);
	}
	else
	{
		vr_copy(vr.reticle_pictures[vr.reticle_target[reticle]], VR_RETICLE_SIZE, VR_RETICLE_SIZE, image,
			VR_CROSSHAIR_SIZE, VR_CROSSHAIR_SIZE, 1);
	}
	if (vr.dumping)
	{
		vr_dump_texture(image, VR_CROSSHAIR_SIZE, VR_CROSSHAIR_SIZE, reticle ? "reticle1" : "reticle", vr.rows_from_top,
			1);
	}
	vr_release_shown(&vr.reticle[reticle]);
	/* (its +z toward the head: a turn about +y, then a tilt about +x) */
	yaw = (float)atan2(offset[0], offset[2]);
	pitch = (float)-asin(offset[1] / distance);
	turn[1] = (float)sin(yaw * 0.5f);
	turn[3] = (float)cos(yaw * 0.5f);
	tilt[0] = (float)sin(pitch * 0.5f);
	tilt[3] = (float)cos(pitch * 0.5f);
	vr_quaternion_multiply(turn, tilt, both);
	memset(quad, 0, sizeof(*quad));
	quad->type = XR_TYPE_COMPOSITION_LAYER_QUAD;
	quad->layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
	quad->space = vr.local;
	quad->eyeVisibility = XR_EYE_VISIBILITY_BOTH;
	quad->subImage.swapchain = vr.reticle[reticle].handle;
	quad->subImage.imageRect.extent.width = VR_CROSSHAIR_SIZE;
	quad->subImage.imageRect.extent.height = VR_CROSSHAIR_SIZE;
	quad->pose.position.x = vr.reticle_position[reticle][0];
	quad->pose.position.y = vr.reticle_position[reticle][1];
	quad->pose.position.z = vr.reticle_position[reticle][2];
	quad->pose.orientation.x = both[0];
	quad->pose.orientation.y = both[1];
	quad->pose.orientation.z = both[2];
	quad->pose.orientation.w = both[3];
	quad->size.width = quad->size.height = vr.crosshair_drawn[reticle] ? distance * 2.0f * VR_CROSSHAIR_TANGENT :
		distance * VR_RETICLE_ANGLE;
	if (vr.dumping)
	{
		platform_log("vr: frame %lu reticle %d at %.3f %.3f %.3f, %.2f m, %s", vr.stereo_frames, reticle,
			vr.reticle_position[reticle][0], vr.reticle_position[reticle][1], vr.reticle_position[reticle][2],
			distance, vr.reticle_target[reticle] ? "on a target" : "no target");
	}
	return 1;
}

/* the menus' pointing beam: from the pointing hand along its ray, to the
panel where it meets it (short of it) or a reach ahead, turned about its
length to face the head (astromaddie's beam) */
static int vr_beam_layer(XrCompositionLayerQuad *quad)
{
	static const float local_forward[3] = { 0.0f, 0.0f, -1.0f };
	int hand = vr_input_pointer_hand();
	struct vr_pose const *aim;
	struct vr_pose panel;
	float ray[3], end[3], x[3], y[3], z[3], centre[3], length, across, u, v, width, height;
	GLuint image;
	int axis;

	if (hand < 0)
		return 0;
	aim = &vr.frame.hand[hand].aim;
	vr_rotate(aim->orientation, local_forward, ray);
	length = VR_BEAM_REACH;
	if (vr_input_pointer_shown(&u, &v) && vr_panel_pose(&panel, &width, &height))
	{
		float on_panel[3], offset[3];

		on_panel[0] = (u - 0.5f) * width;
		on_panel[1] = (0.5f - v) * height;
		on_panel[2] = 0.0f;
		vr_rotate(panel.orientation, on_panel, offset);
		for (axis = 0; axis < 3; axis++)
			end[axis] = panel.position[axis] + offset[axis] - aim->position[axis];
		length = sqrtf(end[0] * end[0] + end[1] * end[1] + end[2] * end[2]) - VR_BEAM_SHORT;
	}
	if (!(length > 0.05f) || !vr_finite(ray, 3))
		return 0;
	/* (its length along +y, its face toward the head: +z) */
	for (axis = 0; axis < 3; axis++)
	{
		y[axis] = ray[axis];
		centre[axis] = aim->position[axis] + ray[axis] * length * 0.5f;
		z[axis] = vr.frame.head.position[axis] - centre[axis];
	}
	across = z[0] * y[0] + z[1] * y[1] + z[2] * y[2];
	for (axis = 0; axis < 3; axis++)
		z[axis] -= y[axis] * across;
	across = sqrtf(z[0] * z[0] + z[1] * z[1] + z[2] * z[2]);
	if (!(across > 1e-4f))
		return 0;
	for (axis = 0; axis < 3; axis++)
		z[axis] /= across;
	x[0] = y[1] * z[2] - y[2] * z[1];
	x[1] = y[2] * z[0] - y[0] * z[2];
	x[2] = y[0] * z[1] - y[1] * z[0];
	image = vr_acquire(&vr.beam);
	if (!image)
		return 0;
	vr_copy(vr.beam_picture, VR_BEAM_WIDTH, VR_BEAM_LENGTH, image, VR_BEAM_WIDTH, VR_BEAM_LENGTH, 1);
	vr_release_shown(&vr.beam);
	memset(quad, 0, sizeof(*quad));
	quad->type = XR_TYPE_COMPOSITION_LAYER_QUAD;
	quad->layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
	quad->space = vr.local;
	quad->eyeVisibility = XR_EYE_VISIBILITY_BOTH;
	quad->subImage.swapchain = vr.beam.handle;
	quad->subImage.imageRect.extent.width = VR_BEAM_WIDTH;
	quad->subImage.imageRect.extent.height = VR_BEAM_LENGTH;
	quad->pose.position.x = centre[0];
	quad->pose.position.y = centre[1];
	quad->pose.position.z = centre[2];
	{
		float orientation[4];

		vr_quaternion_from_axes(x, y, z, orientation);
		quad->pose.orientation.x = orientation[0];
		quad->pose.orientation.y = orientation[1];
		quad->pose.orientation.z = orientation[2];
		quad->pose.orientation.w = orientation[3];
	}
	quad->size.width = VR_BEAM_THICKNESS;
	quad->size.height = length;
	return 1;
}

void vr_resolve_reticle(int reticle, unsigned int texture, int width, int height, int x0, int y0, int x1, int y1)
{
	if (reticle < 0 || reticle >= VR_RETICLE_COUNT || !vr.frame_begun || !vr.frame.stereo || !vr.crosshair[reticle] ||
		x1 <= x0 || y1 <= y0 || x0 < 0 || y0 < 0 || x1 > width || y1 > height)
	{
		return;
	}
	/* (the rows as they are: vr_draw_picture takes the back buffer's) */
	glBindFramebuffer(GL_READ_FRAMEBUFFER, vr.framebuffers[0]);
	glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
	glBindFramebuffer(GL_DRAW_FRAMEBUFFER, vr.framebuffers[1]);
	glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, vr.crosshair[reticle], 0);
	glDisable(GL_SCISSOR_TEST);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	glBlitFramebuffer(x0, y0, x1, y1, 0, 0, VR_CROSSHAIR_SIZE, VR_CROSSHAIR_SIZE, GL_COLOR_BUFFER_BIT, GL_LINEAR);
	glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
	glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
	glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
	glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
	vr.crosshair_drawn[reticle] = 1;
}

static void vr_draw_picture_blended(GLuint source, GLuint destination, GLsizei width, GLsizei height, int blended);

void vr_resolve_scope_view(unsigned int texture, int width, int height, int x0, int y0, int x1, int y1)
{
	if (!vr.scope_held || !vr.scope_view || x1 <= x0 || y1 <= y0 || x0 < 0 || y0 < 0 || x1 > width || y1 > height)
		return;
	/* (the rows as they are: vr_draw_picture takes the back buffer's) */
	glBindFramebuffer(GL_READ_FRAMEBUFFER, vr.framebuffers[0]);
	glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
	glBindFramebuffer(GL_DRAW_FRAMEBUFFER, vr.framebuffers[1]);
	glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, vr.scope_view, 0);
	glDisable(GL_SCISSOR_TEST);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	glBlitFramebuffer(x0, y0, x1, y1, 0, 0, VR_SCOPE_SIZE, VR_SCOPE_SIZE, GL_COLOR_BUFFER_BIT, GL_LINEAR);
	glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
	glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
	glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
	glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
	vr_draw_picture_blended(vr.scope_view, vr.scope.images[vr.scope.index], VR_SCOPE_SIZE, VR_SCOPE_SIZE, 1);
	glDisable(GL_BLEND);
	vr_scope_finish();
}

int vr_wants_visor(void)
{
	return vr.visor_program && vr.frame_begun && vr.frame.stereo && !strcmp(config_string("vr.hud"), "helmet");
}

int vr_resolve_visor(unsigned int texture)
{
	float spread = (float)config_real("vr.hud_spread"), size = (float)config_real("vr.hud_width") * 0.1f;
	const struct vr_visor *shape = &vr.visor_shape;
	GLuint image, program = vr.visor_program;
	int index;

	if (!vr_wants_visor() || !vr.frame_state.shouldRender || !(image = vr_acquire(&vr.visor)))
		return 0;
	glUseProgram(program);
	if (vr.visor_spread != spread || vr.visor_size != size)
	{
		float pieces[VR_VISOR_PIECES][3][4];

		vr.visor_spread = spread;
		vr.visor_size = size;
		vr_visor_shape(&vr.visor_shape, spread >= 18.0f ? spread <= 45.0f ? spread : 45.0f : spread == spread ? 18.0f : 34.0f,
			size >= 0.4f ? size <= 2.0f ? size : 2.0f : size == size ? 0.4f : 1.0f);
		for (index = 0; index < VR_VISOR_PIECES; index++)
		{
			memcpy(pieces[index][0], shape->pieces[index].right, sizeof(float[3]));
			memcpy(pieces[index][1], shape->pieces[index].up, sizeof(float[3]));
			memcpy(pieces[index][2], shape->pieces[index].ahead, sizeof(float[3]));
			pieces[index][0][3] = shape->pieces[index].corner[0];
			pieces[index][1][3] = shape->pieces[index].corner[1];
			pieces[index][2][3] = 0.0f;
		}
		glUniform4fv(glGetUniformLocation(program, "pieces"), VR_VISOR_PIECES * 3, &pieces[0][0][0]);
		glUniform2f(glGetUniformLocation(program, "spans"), shape->across, shape->along);
		glUniform1f(glGetUniformLocation(program, "units"), shape->units);
		glUniform1f(glGetUniformLocation(program, "middle"), shape->middle);
	}
	vr_draw_program(program, texture, image, VR_VISOR_WIDTH, VR_VISOR_HEIGHT, 0);
	if (vr.dumping)
		vr_dump_texture(image, VR_VISOR_WIDTH, VR_VISOR_HEIGHT, "visor", 0, 1);
	vr_release_shown(&vr.visor);
	vr.visor_drawn = 1;
	return 1;
}

void vr_scope_on_screen(int on)
{
	vr.scope_on_screen = on;
}

unsigned int vr_scope_picture_drawn(void)
{
	return vr.scope_screen;
}

void vr_scope_light(float glow)
{
	vr.scope_light = glow;
}

void vr_scope_place(const struct vr_pose *pose, float width)
{
	vr.scope_pose = *pose;
	vr.scope_width = width;
}

/* a picture of the HUD's (the panel's, the reticle's) over a clear ground:
`source`, rows from the top as the back buffer's, into the runtime's image
`destination`, width by height */
static void vr_draw_picture_blended(GLuint source, GLuint destination, GLsizei width, GLsizei height, int blended)
{
	vr_draw_program(vr.panel_program, source, destination, width, height, blended);
}

/* ... by another program of the image's vertices (vr_image_program) */
static void vr_draw_program(GLuint program, GLuint source, GLuint destination, GLsizei width, GLsizei height,
	int blended)
{
	glBindFramebuffer(GL_FRAMEBUFFER, vr.framebuffers[1]);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, destination, 0);
	glViewport(0, 0, width, height);
	glDisable(GL_SCISSOR_TEST);
	if (blended)
	{
		/* (its colours are already as much of themselves as its alpha says) */
		glEnable(GL_BLEND);
		glBlendEquation(GL_FUNC_ADD);
		glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
	}
	else
	{
		glDisable(GL_BLEND);
	}
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_STENCIL_TEST);
	glDisable(GL_CULL_FACE);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	glUseProgram(program);
	glBindVertexArray(vr.vertex_array);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, source);
	glBindSampler(0, 0);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glDrawArrays(GL_TRIANGLES, 0, 3);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
	glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

static void vr_draw_picture(GLuint source, GLuint destination, GLsizei width, GLsizei height)
{
	vr_draw_picture_blended(source, destination, width, height, 0);
}

/* the eyes' picture into the framebuffer bound, and the layers over it in the
headset's own order; 0 when it could not be drawn */
static int vr_draw_window_picture(const XrCompositionLayerQuad *const *layers, struct vr_swapchain *const *shown, int count,
	int width, int height, float seconds)
{
	struct vr_window_eye eyes[2];
	int both = vr.window_kept == 3, own = vr.window_eye, eye, layer;
	float tangents[4], rays[3][3];

	for (eye = 0; eye < 2; eye++)
	{
		eyes[eye].pose = vr.frame.eye[eye];
		eyes[eye].tangents[0] = tanf(vr.frame.fov[eye].left);
		eyes[eye].tangents[1] = tanf(vr.frame.fov[eye].right);
		eyes[eye].tangents[2] = tanf(vr.frame.fov[eye].down);
		eyes[eye].tangents[3] = tanf(vr.frame.fov[eye].up);
		if (!(eyes[eye].tangents[0] < 0.0f) || !(eyes[eye].tangents[1] > 0.0f) || !(eyes[eye].tangents[2] < 0.0f) ||
			!(eyes[eye].tangents[3] > 0.0f))
		{
			return 0;
		}
	}
	if (both)
		vr_window_field(&eyes[own], &eyes[!own], tangents);
	else
		memcpy(tangents, eyes[own].tangents, sizeof(tangents));
	if (config_boolean("vr.window_steady"))
	{
		vr_window_step(&vr.window, eyes[own].pose.orientation, tangents, (float)width / (float)height, seconds, rays);
	}
	else
	{
		vr.window.valid = 0;
		vr_window_crop(tangents, (float)width / (float)height, rays);
	}
	if (!vr_window_gl_draw(both ? 0 : vr.mirror, own, eyes, rays, width, height))
		return 0;
	for (layer = 0; layer < count; layer++)
	{
		const XrCompositionLayerQuad *quad = layers[layer];
		struct vr_pose place;
		float from[3], turned[3][3];

		place.position[0] = quad->pose.position.x;
		place.position[1] = quad->pose.position.y;
		place.position[2] = quad->pose.position.z;
		place.orientation[0] = quad->pose.orientation.x;
		place.orientation[1] = quad->pose.orientation.y;
		place.orientation[2] = quad->pose.orientation.z;
		place.orientation[3] = quad->pose.orientation.w;
		/* (what turns with the head: the HUD's panel has its place already) */
		if (shown[layer] == &vr.visor)
		{
			float offset[3];
			int axis;

			vr_rotate(vr.frame.head.orientation, place.position, offset);
			for (axis = 0; axis < 3; axis++)
				place.position[axis] = vr.frame.head.position[axis] + offset[axis];
			memcpy(place.orientation, vr.frame.head.orientation, sizeof(place.orientation));
		}
		else if (shown[layer] == &vr.panel)
		{
			place = vr.panel_pose;
		}
		if (shown[layer]->shown && vr_window_before(&place, &eyes[own].pose, rays, from, turned))
		{
			vr_window_gl_layer(shown[layer]->shown, from, turned, quad->size.width, quad->size.height, vr.rows_from_top,
				(quad->layerFlags & XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT) != 0, width, height);
		}
	}
	return 1;
}

/* the window: what the eyes saw (vr.window_view) and, with vr.window_hud, the
layers the runtime laid over it, cut to the window's shape */
static void vr_draw_mirror(const XrCompositionLayerQuad *const *layers, struct vr_swapchain *const *shown, int count)
{
	int window_width, window_height;
	long width = vr.mirror_width, height = vr.mirror_height, x = 0, y = 0;

	platform_video_drawable_size(&window_width, &window_height);
	if (window_width <= 0 || window_height <= 0)
		return;
	if (!vr.window_hud)
		count = 0;
	if (vr.dumping)
	{
		/* (a hidden window's own pixels are nobody's: drawn once more) */
		GLuint picture;

		glGenTextures(1, &picture);
		glBindTexture(GL_TEXTURE_2D, picture);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, window_width, window_height, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
		glBindTexture(GL_TEXTURE_2D, 0);
		glBindFramebuffer(GL_FRAMEBUFFER, vr.framebuffers[1]);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, picture, 0);
		vr_draw_window_picture(layers, shown, count, window_width, window_height, 0.0f);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
		glBindFramebuffer(GL_FRAMEBUFFER, 0);
		vr_dump_texture(picture, window_width, window_height, "window", 0, 0);
		glDeleteTextures(1, &picture);
	}
	glBindFramebuffer(GL_FRAMEBUFFER, 0);
	if (vr_draw_window_picture(layers, shown, count, window_width, window_height, vr.frame.display_period))
		return;
	/* (without its programs: the eye's picture) */
	if (width * window_height > height * window_width)
	{
		width = height * window_width / window_height;
		x = (vr.mirror_width - width) / 2;
	}
	else
	{
		height = width * window_height / window_width;
		y = (vr.mirror_height - height) / 2;
	}
	glBindFramebuffer(GL_READ_FRAMEBUFFER, vr.framebuffers[0]);
	glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, vr.mirror, 0);
	glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
	glDisable(GL_SCISSOR_TEST);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	glBlitFramebuffer((GLint)x, (GLint)y, (GLint)(x + width), (GLint)(y + height), 0, 0, window_width, window_height,
		GL_COLOR_BUFFER_BIT, GL_LINEAR);
	glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
	glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
}

/* a frame without the eyes in the window: the back buffer (the eyes' size,
holding the game's 4:3 screen) letterboxed to 4:3 */
static void vr_draw_flat(GLuint texture, long width, long height)
{
	int window_width, window_height, x, y, shown_width, shown_height;

	platform_video_drawable_size(&window_width, &window_height);
	if (window_width <= 0 || window_height <= 0)
		return;
	shown_width = window_width;
	shown_height = window_width * 3 / 4;
	if (shown_height > window_height)
	{
		shown_height = window_height;
		shown_width = window_height * 4 / 3;
	}
	x = (window_width - shown_width) / 2;
	y = (window_height - shown_height) / 2;
	glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
	glDisable(GL_SCISSOR_TEST);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
	glClear(GL_COLOR_BUFFER_BIT);
	glBindFramebuffer(GL_READ_FRAMEBUFFER, vr.framebuffers[0]);
	glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
	/* (row 0 of the back buffer is the top of the picture) */
	glBlitFramebuffer(0, 0, (GLint)width, (GLint)height, x, y + shown_height, x + shown_width, y,
		GL_COLOR_BUFFER_BIT, GL_LINEAR);
	glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
	glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
}

/* the visor's image before the eyes, turning with the head at the
compositor's rate */
static void vr_visor_layer(XrCompositionLayerQuad *quad)
{
	memset(quad, 0, sizeof(*quad));
	quad->type = XR_TYPE_COMPOSITION_LAYER_QUAD;
	quad->layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
	quad->space = vr.view;
	quad->eyeVisibility = XR_EYE_VISIBILITY_BOTH;
	quad->subImage.swapchain = vr.visor.handle;
	quad->subImage.imageRect.extent.width = VR_VISOR_WIDTH;
	quad->subImage.imageRect.extent.height = VR_VISOR_HEIGHT;
	quad->pose.orientation.w = 1.0f;
	quad->pose.position.z = -VR_VISOR_DISTANCE;
	quad->size.width = vr.visor_shape.across * 2.0f * VR_VISOR_DISTANCE;
	/* (a helmet taken off, or put on again: its picture shuts to a line, or
	opens from one: vr_helmet.c) */
	quad->size.height = vr.visor_shape.along * 2.0f * VR_VISOR_DISTANCE * vr_input_hud_power();
}

/* a panel's pose: the HUD's ahead of the head (VIEW space, so that it
turns with it at the compositor's rate); with a menu up over the game (the
pause menu, the main menu's), the HUD's image, and the flat screen
(loading screens), held in the room where the head faced as it came up,
level, at the head's height */
static void vr_panel_layer(XrCompositionLayerQuad *quad, int stereo)
{
	int hud = stereo && !vr_input_menus();
	int placed = stereo ? 1 : 2;
	float distance = (float)config_real(hud ? "vr.hud_distance" : "vr.screen_distance");
	float width = (float)config_real(hud ? "vr.hud_width" : "vr.screen_width");

	if (!(distance >= 0.5f && distance <= 100.0f))
		distance = hud ? 15.0f : 2.0f;
	if (!(width >= 0.2f && width <= 100.0f))
		width = hud ? 10.0f : 2.4f;
	/* (vr.hud_width is the width at 15 m: nearer, as much of the view) */
	if (hud)
		width *= distance / 15.0f;
	memset(quad, 0, sizeof(*quad));
	quad->type = XR_TYPE_COMPOSITION_LAYER_QUAD;
	quad->layerFlags = stereo ? XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT : 0;
	quad->space = hud ? vr.view : vr.local;
	quad->eyeVisibility = XR_EYE_VISIBILITY_BOTH;
	quad->subImage.swapchain = vr.panel.handle;
	quad->subImage.imageRect.extent.width = VR_PANEL_WIDTH;
	quad->subImage.imageRect.extent.height = VR_PANEL_HEIGHT;
	quad->pose.orientation.w = 1.0f;
	quad->pose.position.z = -distance;
	quad->size.width = width;
	quad->size.height = width * VR_PANEL_HEIGHT / VR_PANEL_WIDTH;

	/* where it is in LOCAL space, for the hands that point at it (the
	HUD's from the head of the frame) */
	memset(&vr.panel_pose, 0, sizeof(vr.panel_pose));
	vr.panel_pose.orientation[3] = 1.0f;
	vr.panel_pose.position[2] = -distance;
	if (hud)
	{
		float offset[3];

		vr_rotate(vr.frame.head.orientation, vr.panel_pose.position, offset);
		vr.panel_pose.position[0] = vr.frame.head.position[0] + offset[0];
		vr.panel_pose.position[1] = vr.frame.head.position[1] + offset[1];
		vr.panel_pose.position[2] = vr.frame.head.position[2] + offset[2];
		memcpy(vr.panel_pose.orientation, vr.frame.head.orientation, sizeof(vr.panel_pose.orientation));
	}
	if (!hud)
	{
		static const float local_forward[3] = { 0.0f, 0.0f, -1.0f };
		struct vr_pose *pose = &vr.menu_pose[placed];

		/* (kept through a few frames of the other: a menu's change) */
		if (!vr.menu_placed[placed] || vr.frames - vr.menu_shown[placed] > VR_PLACE_AGAIN ||
			vr.menu_recentres[placed] != vr.frame.recentres)
		{
			float forward[3], yaw;

			vr_rotate(vr.frame.head.orientation, local_forward, forward);
			yaw = (float)atan2(-forward[0], -forward[2]);
			memset(pose, 0, sizeof(*pose));
			pose->position[0] = vr.frame.head.position[0] - (float)sin(yaw) * distance;
			pose->position[1] = vr.frame.head.position[1];
			pose->position[2] = vr.frame.head.position[2] - (float)cos(yaw) * distance;
			pose->orientation[1] = (float)sin(yaw * 0.5f);
			pose->orientation[3] = (float)cos(yaw * 0.5f);
			vr.menu_placed[placed] = 1;
			vr.menu_recentres[placed] = vr.frame.recentres;
		}
		vr.menu_shown[placed] = vr.frames;
		vr.panel_pose = *pose;
		quad->pose.position.x = pose->position[0];
		quad->pose.position.y = pose->position[1];
		quad->pose.position.z = pose->position[2];
		quad->pose.orientation.y = pose->orientation[1];
		quad->pose.orientation.w = pose->orientation[3];
	}
	vr.panel_size[0] = quad->size.width;
	vr.panel_size[1] = quad->size.height;
	vr.panel_shown = 1;
}

int vr_panel_pose(struct vr_pose *pose, float *width, float *height)
{
	if (!vr.running || !vr.panel_shown)
		return 0;
	*pose = vr.panel_pose;
	*width = vr.panel_size[0];
	*height = vr.panel_size[1];
	return 1;
}

/* the menus' pointer on the panel's image: a dot, light ringed with dark */
static void vr_draw_pointer(GLuint image)
{
	static const struct
	{
		int radius;
		float shade, alpha;
	} rings[] = { { 9, 0.0f, 0.8f }, { 6, 1.0f, 1.0f } };
	float u, v;
	int ring, x, y;

	if (!vr_input_pointer_shown(&u, &v))
		return;
	x = (int)(u * VR_PANEL_WIDTH);
	/* (the image's rows are from the bottom, unless the runtime takes them
	from the top) */
	y = (int)((vr.rows_from_top ? v : 1.0f - v) * VR_PANEL_HEIGHT);
	glBindFramebuffer(GL_FRAMEBUFFER, vr.framebuffers[1]);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, image, 0);
	glEnable(GL_SCISSOR_TEST);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	for (ring = 0; ring < (int)VR_COUNT(rings); ring++)
	{
		int radius = rings[ring].radius;
		float shade = rings[ring].shade * rings[ring].alpha;

		glScissor(x - radius, y - radius, radius * 2, radius * 2);
		glClearColor(shade, shade, shade, rings[ring].alpha);
		glClear(GL_COLOR_BUFFER_BIT);
	}
	glDisable(GL_SCISSOR_TEST);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
	glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

int vr_present(unsigned int texture, int width, int height)
{
	XrCompositionLayerProjectionView views[2];
	XrCompositionLayerProjection projection;
	XrCompositionLayerQuad quad, visor, scope, reticles[VR_RETICLE_COUNT], beam;
	const XrCompositionLayerBaseHeader *layers[5 + VR_RETICLE_COUNT];
	/* those over the eyes, for the window, and whose image each shows */
	const XrCompositionLayerQuad *over[4 + VR_RETICLE_COUNT];
	struct vr_swapchain *shown[4 + VR_RETICLE_COUNT];
	int over_count = 0;
	uint32_t layer_count = 0;
	GLuint image;
	int eye, stereo, reticle, loading = vr.loading_now;

	vr.loading_now = 0;
	if (!vr.frame_begun)
		return 0;
	/* (the ring is all there is to see: no panel over it) */
	loading = loading && vr_loading_eyes();
	stereo = vr.frame.stereo && vr.eyes_drawn[0] && vr.eyes_drawn[1];
	/* (nothing for it to show through to) */
	if (!stereo)
		vr.loading.on = 0;
	if (!vr.frame_state.shouldRender)
	{
		/* (the runtime shows nothing of this frame: no layers) */
	}
	else if (stereo)
	{
		memset(views, 0, sizeof(views));
		for (eye = 0; eye < 2; eye++)
		{
			views[eye].type = XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW;
			views[eye].pose = vr.views[eye].pose;
			views[eye].fov = vr.views[eye].fov;
			views[eye].subImage.swapchain = vr.eyes[eye].handle;
			views[eye].subImage.imageRect.extent.width = (int32_t)vr.eyes[eye].width;
			views[eye].subImage.imageRect.extent.height = (int32_t)vr.eyes[eye].height;
		}
		memset(&projection, 0, sizeof(projection));
		projection.type = XR_TYPE_COMPOSITION_LAYER_PROJECTION;
		projection.space = vr.local;
		projection.viewCount = 2;
		projection.views = views;
		layers[layer_count++] = (const XrCompositionLayerBaseHeader *)&projection;
	}
	else
	{
		vr.frames_without_eyes++;
	}
	/* the visor, under the panel: a menu is over it */
	if (stereo && vr.visor_drawn)
	{
		vr_visor_layer(&visor);
		over[over_count] = &visor;
		shown[over_count++] = &vr.visor;
		layers[layer_count++] = (const XrCompositionLayerBaseHeader *)&visor;
	}
	image = vr.frame_state.shouldRender && !loading ? vr_acquire(&vr.panel) : 0;
	if (image)
	{
		if (vr.dumping && stereo)
			vr_dump_texture(texture, width, height, "hudsource", 1, 1);
		if (stereo)
			vr_draw_picture(texture, image, VR_PANEL_WIDTH, VR_PANEL_HEIGHT);
		else
			vr_copy(texture, width, height, image, VR_PANEL_WIDTH, VR_PANEL_HEIGHT, 1);
		vr_draw_pointer(image);
		if (vr.dumping)
			vr_dump_texture(image, VR_PANEL_WIDTH, VR_PANEL_HEIGHT, stereo ? "hud" : "flat", 0, 1);
		if (stereo)
			vr_release_shown(&vr.panel);
		else
			vr_release(&vr.panel);
		vr_panel_layer(&quad, stereo);
		over[over_count] = &quad;
		shown[over_count++] = &vr.panel;
		layers[layer_count++] = (const XrCompositionLayerBaseHeader *)&quad;
		/* the menus' beam, over the panel */
		if (vr_beam_layer(&beam))
		{
			over[over_count] = &beam;
			shown[over_count++] = &vr.beam;
			layers[layer_count++] = (const XrCompositionLayerBaseHeader *)&beam;
		}
	}
	/* the reticles, over the world and the HUD (the scope's is its own) */
	for (reticle = 0; reticle < VR_RETICLE_COUNT; reticle++)
	{
		if (stereo && vr.frame_state.shouldRender && vr_reticle_layer(reticle, &reticles[reticle]))
		{
			over[over_count] = &reticles[reticle];
			shown[over_count++] = &vr.reticle[reticle];
			layers[layer_count++] = (const XrCompositionLayerBaseHeader *)&reticles[reticle];
		}
	}
	/* the scope's picture, over the HUD: it is nearer (no zoomed view drawn
	over it, a HUD hidden by a script: as it is) */
	vr_scope_finish();
	if (stereo && vr.scope_drawn && vr.frame_state.shouldRender)
	{
		memset(&scope, 0, sizeof(scope));
		scope.type = XR_TYPE_COMPOSITION_LAYER_QUAD;
		scope.space = vr.local;
		scope.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
		/* (round: without its program, the whole square) */
		if (vr.lens_program)
			scope.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
		scope.subImage.swapchain = vr.scope.handle;
		scope.subImage.imageRect.extent.width = VR_SCOPE_SIZE;
		scope.subImage.imageRect.extent.height = VR_SCOPE_SIZE;
		scope.pose.position.x = vr.scope_pose.position[0];
		scope.pose.position.y = vr.scope_pose.position[1];
		scope.pose.position.z = vr.scope_pose.position[2];
		scope.pose.orientation.x = vr.scope_pose.orientation[0];
		scope.pose.orientation.y = vr.scope_pose.orientation[1];
		scope.pose.orientation.z = vr.scope_pose.orientation[2];
		scope.pose.orientation.w = vr.scope_pose.orientation[3];
		scope.size.width = scope.size.height = vr.scope_width;
		over[over_count] = &scope;
		shown[over_count++] = &vr.scope;
		layers[layer_count++] = (const XrCompositionLayerBaseHeader *)&scope;
	}
	glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
	glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
	vr_end_frame(layers, layer_count);
	if (stereo)
		vr_draw_mirror(over, shown, over_count);
	else
		vr_draw_flat(texture, width, height);
	xgpu_gl_state_invalidate();
	return 1;
}

void vr_frame_finish(void)
{
	if (vr.frame_begun)
		vr_end_frame(NULL, 0);
}

#endif

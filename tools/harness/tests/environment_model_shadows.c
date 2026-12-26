#include "harness.h"
#include <math.h>
#define MIN(a,b) ((a)<(b)?(a):(b))
#define REAL_MAX 3.4e38f
#define _object_shadowless_bit 2
#define _object_invisible_bit 0
typedef struct { float v[16]; } real_matrix4x3;
struct render_distant_light { struct {float red,green,blue;} color; real_vector3d direction; };
struct render_lighting {int distant_light_count;struct render_distant_light distant_lights[2];};
struct rasterizer_model_begin_parameters { long unique_identifier; struct render_lighting lighting; };
static struct object_datum { long definition_index; struct {long parent_object_index, first_child_object_index, next_object_index;unsigned flags;struct {short cluster_index;} location;} object; } objects[3];
static struct object_definition { struct {struct {long index;} model;} object; } definitions[3];
static struct object_definition *object_definition_get(long i){return definitions+i;}
static struct { int rasterizer_target; } global_window_parameters;
static struct { int draw_environment_shadows; } rasterizer_debug_options;
static const void *cached_bsp;
static short prepared_sky = NONE;
static int sun_enabled;
static short sun_cluster_sky(int cluster){return cluster;}
static void modern_environment_sun_model(int enabled){sun_enabled=enabled;}
static int mode, map_soft_filter, begins, valid, enabled, collected, mask_seen, soft_seen;
static float radius=2, expected_radius=3, direction_seen;
static int setting(void){return mode;}
static struct object_datum *object_try_and_get(long i){return i>=0 && i<3?objects+i:NULL;}
static struct object_datum *object_get(long i){CHECK(i>=0 && i<3,"validated child");return objects+i;}
static void object_get_bounding_sphere(long i,real_point3d *p,real *r){p->x=i;p->y=p->z=0;*r=radius;}
static void object_get_render_bounding_sphere(long i,real_point3d *p,real *r){object_get_bounding_sphere(i,p,r);*r=3;}
static real distance3d(const real_point3d *a,const real_point3d *b){real x=a->x-b->x,y=a->y-b->y,z=a->z-b->z;return sqrtf(x*x+y*y+z*z);}
static void render_interpolation_object_point(long i,real_point3d *p){p->x+=.25f;}
static float normalize3d(real_vector3d *v){float n=sqrtf(v->i*v->i+v->j*v->j+v->k*v->k);if(n){v->i/=n;v->j/=n;v->k/=n;}return n;}
static void perpendicular3d(const real_vector3d *v,real_vector3d *r){r->i=1;r->j=r->k=0;}
static void matrix4x3_from_point_and_vectors(real_matrix4x3 *m,const real_point3d *p,const real_vector3d *r,const real_vector3d *d){memset(m,0,sizeof(*m));m->v[12]=p->x;m->v[10]=d->k;direction_seen=d->k;}
static void matrix_to_gl(const real_matrix4x3 *m,float *p){memcpy(p,m->v,64);}
static int ahead, prepared_owner = NONE, prepared_mask;
static float prepared_frames[32], prepared_radius;
static void modern_environment_models_begin(void){ahead=1;}
static void modern_environment_models_end(void){ahead=0;enabled=0;}
static int modern_environment_model_prepared(long owner,const float frames[32],float r,int soft,int mask){
 if(owner!=prepared_owner || mask!=prepared_mask || r!=prepared_radius || memcmp(frames,prepared_frames,sizeof(prepared_frames)))return 0;
 valid=enabled=1;return 1;
}
static void modern_environment_model_clear(void){enabled=sun_enabled=0;}
static int modern_environment_model_reuse(void){enabled=valid;return valid;}
static int modern_environment_model_begin(long owner,const float *m,float r,int soft){if(ahead){memcpy(prepared_frames,m,sizeof(prepared_frames));prepared_radius=r;}CHECK(!owner,"the family is its root object's");begins++;valid=enabled=0;soft_seen=soft;CHECK(m[12]==.25f,"interpolated family center");CHECK(r==expected_radius,"family projection encloses the visible models");return 1;}
static int environmental_casters(long root,int *remaining,long projected){CHECK(projected==NONE && root==0,"held weapon shares owner family");collected++;return 1;}
static void modern_environment_model_end(int complete,int mask){if(ahead)prepared_mask=mask;mask_seen=mask;valid=enabled=complete;}
#include "under_test.inc"
int main(int argc,char **argv){
 struct rasterizer_model_begin_parameters p={0};int before,i;
 for(i=0;i<3;i++)objects[i].object.first_child_object_index=objects[i].object.next_object_index=NONE;
 objects[0].object.first_child_object_index=1;
 objects[0].object.parent_object_index=NONE;objects[1].object.parent_object_index=0;objects[2].object.parent_object_index=2;
 {
  real_point3d center={0};real extent=0;int remaining=128;
  objects[1].definition_index=1;definitions[1].object.model.index=NONE;
  CHECK(environmental_family_bounds(0,&center,&extent,&remaining) && extent<4,"logical turret has no silhouette");
  objects[1].object.first_child_object_index=2;remaining=128;
  CHECK(environmental_family_bounds(0,&center,&extent,&remaining) && extent>4,"visible attachment past logical gun is retained");
  objects[1].object.first_child_object_index=NONE;
 }
 p.lighting.distant_light_count=2;
 p.lighting.distant_lights[0].color.red=1;p.lighting.distant_lights[0].direction.k=-2;
 p.lighting.distant_lights[1].color.blue=1;p.lighting.distant_lights[1].direction.k=1;
 cached_bsp=&p;rasterizer_debug_options.draw_environment_shadows=1;
 modern_shadows_environment_model(&p,0);CHECK(!begins && !enabled,"Off skips GPU setup");
 mode=2;map_soft_filter=2;
 modern_shadows_environment_model(&p,0);
 CHECK(begins==1 && collected==1 && mask_seen==3 && soft_seen==2,"both independent distant sources use PCSS");
 CHECK(direction_seen==1,"direction normalized");
 modern_environment_model_clear();p.unique_identifier=1;
 modern_shadows_environment_model(&p,0);CHECK(begins==1 && enabled,"attached weapon reuses current family maps");
 definitions[1].object.model.index=0;expected_radius=4;
 valid=0;modern_shadows_environment_model(&p,0);CHECK(begins==2,"new window invalidation rebuilds pose");
 /* the window's maps drawn ahead of its objects */
 prepared_owner=0;valid=0;before=begins;
 CHECK(modern_shadows_environment_models_begin() && ahead,"with Modern shadows on they are");
 modern_shadows_environment_models_object(1,&p.lighting);
 modern_shadows_environment_models_end();
 CHECK(begins==before+1 && !ahead && mask_seen==3,"a held weapon's family is its owner's");
 valid=0;modern_shadows_environment_model(&p,0);
 CHECK(begins==before+1 && enabled,"its object draws nothing again");
 p.lighting.distant_lights[1].color.blue=0;
 valid=0;modern_shadows_environment_model(&p,0);
 CHECK(begins==before+2 && enabled,"another light than was expected has its own maps drawn");
 p.lighting.distant_lights[1].color.blue=1;prepared_owner=NONE;
 before=begins;
 objects[0].object.flags=1U<<_object_shadowless_bit;modern_shadows_environment_models_object(0,&p.lighting);
 objects[0].object.flags=0;modern_shadows_environment_models_object(2,&p.lighting);
 CHECK(begins==before,"no maps for a shadowless model or a parent cycle");
 global_window_parameters.rasterizer_target=1;CHECK(!modern_shadows_environment_models_begin(),"nor in a secondary target");
 global_window_parameters.rasterizer_target=0;mode=0;CHECK(!modern_shadows_environment_models_begin(),"nor when Off");
 mode=2;cached_bsp=NULL;CHECK(!modern_shadows_environment_models_begin() && !ahead,"nor without a map");cached_bsp=&p;
 modern_shadows_environment_model(&p,1);CHECK(!enabled,"world body does not shade first-person projection");
 before=begins;p.unique_identifier=2;modern_shadows_environment_model(&p,0);CHECK(begins==before && !enabled,"parent cycle bounded");
 p.unique_identifier=0;objects[0].object.flags=1U<<_object_shadowless_bit;
 modern_shadows_environment_model(&p,0);CHECK(!enabled && begins==before,"authored shadowless flag preserved");
 objects[0].object.flags=0;global_window_parameters.rasterizer_target=1;
 modern_shadows_environment_model(&p,0);CHECK(!enabled && begins==before,"secondary targets excluded");
 global_window_parameters.rasterizer_target=0;cached_bsp=NULL;
 modern_shadows_environment_model(&p,0);CHECK(!enabled && begins==before,"unloaded map excludes stale geometry");
 cached_bsp=&p;prepared_sky=1;p.lighting.distant_light_count=0;
 objects[0].object.location.cluster_index=1;
 modern_shadows_environment_model(&p,0);CHECK(sun_enabled && !enabled,"sunlit sky participates without a distant family light");
 objects[0].object.location.cluster_index=0;
 modern_shadows_environment_model(&p,0);CHECK(!sun_enabled,"a different sky retains its authored lighting");
 return 0;
}

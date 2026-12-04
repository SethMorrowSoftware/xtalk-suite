/*
 * smoke_test.c - render3dxt's native test: every export of the shim is
 * CALLED here (tools/check-smoke-coverage.py holds that), and what is drawn
 * is checked by reading pixels back, not by trusting a return value.
 *
 * It runs from anywhere: the model and picture files of tests/assets/ travel
 * inside it (tests/test_assets.h, generated) and are put on disk in a scratch
 * folder for the run. Exit status 0 is a pass; the last line says how many checks
 * ran. Under -DRENDER3DXT_SANITIZE=address every check also runs under
 * ASan/UBSan, and under =thread the parallel drawing runs under TSan.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <time.h>

#include "test_assets.h"
#if defined(__EMSCRIPTEN__)
#include <emscripten.h>
#include <emscripten/html5.h>
#endif

/* >>> BEGIN SHIM DECLARATIONS (generated: tools/check-smoke-coverage.py --write) >>> */
extern int r3x_abi_version(void);
extern const char *r3x_library_version(void);
extern const char *r3x_last_error(void);
extern int r3x_text_length(const void *text);
extern const char *r3x_live_counts(void);
extern int r3x_texture_load(const char *path);
extern int r3x_texture_decode(const unsigned char *bytes, int length);
extern int r3x_texture_from_image_data(const unsigned char *bytes, int length, int width, int height);
extern int r3x_texture_checker(int size, int cells, double r1, double g1, double b1, double r2, double g2, double b2);
extern void r3x_texture_destroy(int texture);
extern int r3x_texture_is_valid(int texture);
extern int r3x_texture_width(int texture);
extern int r3x_texture_height(int texture);
extern void r3x_texture_set_smooth(int texture, int flag);
extern int r3x_texture_is_smooth(int texture);
extern void r3x_texture_set_repeat(int texture, int flag);
extern int r3x_texture_is_repeat(int texture);
extern int r3x_material_create(double r, double g, double b);
extern void r3x_material_destroy(int material);
extern int r3x_material_is_valid(int material);
extern void r3x_material_set_color(int material, double r, double g, double b);
extern const char *r3x_material_color(int material);
extern void r3x_material_set_texture(int material, int texture);
extern int r3x_material_texture(int material);
extern void r3x_material_set_specular(int material, double strength, double shininess);
extern const char *r3x_material_specular(int material);
extern void r3x_material_set_emissive(int material, double r, double g, double b);
extern void r3x_material_set_unlit(int material, int flag);
extern int r3x_material_is_unlit(int material);
extern void r3x_material_set_double_sided(int material, int flag);
extern int r3x_material_is_double_sided(int material);
extern void r3x_material_set_flat(int material, int flag);
extern int r3x_material_is_flat(int material);
extern void r3x_material_set_cutout(int material, int flag);
extern int r3x_material_is_cutout(int material);
extern void r3x_material_set_normal_map(int material, int texture);
extern int r3x_material_normal_map(int material);
extern void r3x_mesh_destroy(int mesh);
extern int r3x_mesh_is_valid(int mesh);
extern int r3x_mesh_vertex_count(int mesh);
extern int r3x_mesh_triangle_count(int mesh);
extern const char *r3x_mesh_bounds(int mesh);
extern int r3x_mesh_create(void);
extern int r3x_mesh_add_vertex(int mesh, double x, double y, double z, double nx, double ny, double nz, double u, double v);
extern int r3x_mesh_add_triangle(int mesh, int a, int b, int c, int slot);
extern void r3x_mesh_compute_normals(int mesh);
extern int r3x_mesh_slot_count(int mesh);
extern int r3x_mesh_slot_material(int mesh, int slot);
extern void r3x_mesh_set_slot_material(int mesh, int slot, int material);
extern const char *r3x_mesh_slot_name(int mesh, int slot);
extern const char *r3x_mesh_slot_texture_name(int mesh, int slot);
extern int r3x_mesh_box(double hx, double hy, double hz);
extern int r3x_mesh_plane(double hx, double hz, double uRepeat, double vRepeat);
extern int r3x_mesh_sphere(double radius, int slices, int stacks);
extern int r3x_mesh_cylinder(double radius, double halfHeight, int slices);
extern int r3x_mesh_capsule(double radius, double halfHeight, int slices, int stacks);
extern int r3x_mesh_from_triangles_text(const char *text);
extern int r3x_mesh_load_obj(const char *path);
extern int r3x_mesh_parse_obj(const char *objText, const char *mtlText);
extern int r3x_scene_create(void);
extern void r3x_scene_destroy(int scene);
extern int r3x_scene_is_valid(int scene);
extern void r3x_scene_set_background(int scene, double r, double g, double b);
extern const char *r3x_scene_background(int scene);
extern void r3x_scene_set_ambient(int scene, double r, double g, double b);
extern const char *r3x_scene_ambient(int scene);
extern void r3x_scene_set_fog(int scene, double r, double g, double b, double fogNear, double fogFar);
extern void r3x_scene_set_sky(int scene, int texture, double turn, double r, double g, double b);
extern const char *r3x_scene_sky(int scene);
extern void r3x_scene_set_supersample(int scene, int n);
extern int r3x_scene_supersample(int scene);
extern void r3x_scene_set_shadow_distance(int scene, double distance);
extern double r3x_scene_shadow_distance(int scene);
extern void r3x_scene_set_bloom(int scene, double strength, double threshold, double spread);
extern const char *r3x_scene_bloom(int scene);
extern void r3x_scene_set_camera(int scene, double ex, double ey, double ez, double tx, double ty, double tz, double fov);
extern void r3x_scene_set_camera_text(int scene, const char *text);
extern const char *r3x_scene_camera(int scene);
extern void r3x_scene_set_clip(int scene, double nearZ, double farZ);
extern const char *r3x_scene_clip(int scene);
extern const char *r3x_scene_project(int scene, int w, int h, double x, double y, double z);
extern const char *r3x_scene_ray(int scene, int w, int h, double px, double py);
extern int r3x_light_create_directional(int scene, double dx, double dy, double dz, double r, double g, double b, double intensity);
extern int r3x_light_create_point(int scene, double x, double y, double z, double r, double g, double b, double intensity, double range);
extern void r3x_light_destroy(int light);
extern int r3x_light_is_valid(int light);
extern int r3x_scene_light_count(int scene);
extern int r3x_scene_light(int scene, int index);
extern void r3x_light_set_color(int light, double r, double g, double b, double intensity);
extern const char *r3x_light_color(int light);
extern void r3x_light_set_direction(int light, double dx, double dy, double dz);
extern void r3x_light_set_position(int light, double x, double y, double z);
extern const char *r3x_light_vector(int light);
extern int r3x_light_kind(int light);
extern void r3x_light_set_enabled(int light, int flag);
extern int r3x_light_is_enabled(int light);
extern void r3x_light_set_casts_shadows(int light, int flag);
extern int r3x_light_is_casting_shadows(int light);
extern int r3x_node_create(int scene, int mesh);
extern void r3x_node_destroy(int node);
extern int r3x_node_is_valid(int node);
extern int r3x_node_scene(int node);
extern int r3x_scene_node_count(int scene);
extern int r3x_scene_node(int scene, int index);
extern void r3x_node_set_mesh(int node, int mesh);
extern int r3x_node_mesh(int node);
extern void r3x_node_set_material(int node, int material);
extern int r3x_node_material(int node);
extern void r3x_node_set_position(int node, double x, double y, double z);
extern void r3x_node_set_rotation(int node, double qx, double qy, double qz, double qw);
extern void r3x_node_set_transform(int node, double x, double y, double z, double qx, double qy, double qz, double qw);
extern void r3x_node_set_transform_text(int node, const char *text);
extern void r3x_node_set_scale(int node, double sx, double sy, double sz);
extern const char *r3x_node_position(int node);
extern const char *r3x_node_rotation(int node);
extern const char *r3x_node_scale(int node);
extern const char *r3x_node_transform(int node);
extern void r3x_node_set_visible(int node, int flag);
extern int r3x_node_is_visible(int node);
extern void r3x_node_set_shadow_caster(int node, int flag);
extern int r3x_node_is_shadow_caster(int node);
extern void r3x_node_set_tag(int node, int tag);
extern int r3x_node_tag(int node);
extern int r3x_scene_node_by_tag(int scene, int tag);
extern int r3x_scene_apply_moves(int scene, const char *text);
extern void r3x_set_thread_count(int n);
extern int r3x_thread_count(void);
extern int r3x_scene_render(int scene, int w, int h);
extern int r3x_scene_render_begin(int scene, int w, int h);
extern int r3x_scene_is_render_ready(int scene);
extern const unsigned char *r3x_scene_frame(int scene);
extern int r3x_scene_frame_length(int scene);
extern const char *r3x_scene_stats(int scene);
extern void r3x_scene_set_renderer(int scene, const char *name);
extern const char *r3x_scene_renderer(int scene);
extern int r3x_gpu_is_available(void);
extern const char *r3x_gpu_info(void);
extern int r3x_scene_pick(int scene, int w, int h, double px, double py);
extern int r3x_scene_ray_cast(int scene, double ox, double oy, double oz, double dx, double dy, double dz);
extern const char *r3x_hit_text(void);
/* <<< END SHIM DECLARATIONS <<< */

static int g_checks = 0, g_failed = 0;

#define CHECK(cond, ...) do { g_checks++; if (!(cond)) { g_failed++; \
    printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static char g_copy[1024];
static const char *cp(const char *s) { snprintf(g_copy, sizeof g_copy, "%s", s ? s : "(null)"); return g_copy; }

/* item n (from 1) of a comma list, as a number */
static double item(const char *s, int n)
{
    const char *p = s;
    for (int i = 1; i < n && p; i++) { p = strchr(p, ','); if (p) p++; }
    return p ? atof(p) : NAN;
}

static int near(double a, double b, double tol) { return fabs(a - b) <= tol; }

typedef struct RGB { int r, g, b; } RGB;
static RGB px(int scene, int w, int x, int y)
{
    const unsigned char *f = r3x_scene_frame(scene);
    RGB c = { -1, -1, -1 };
    if (!f) return c;
    const unsigned char *p = f + ((size_t)y * w + x) * 4;
    c.r = p[1]; c.g = p[2]; c.b = p[3];
    return c;
}
static int is_rgb(RGB c, int r, int g, int b, int tol)
{
    return abs(c.r - r) <= tol && abs(c.g - g) <= tol && abs(c.b - b) <= tol;
}

static unsigned char *read_file(const char *path, int *len)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    unsigned char *b = (unsigned char *)malloc((size_t)n + 1);
    if (b && fread(b, 1, (size_t)n, f) != (size_t)n) { free(b); b = NULL; }
    fclose(f);
    if (b) { b[n] = 0; *len = (int)n; }
    return b;
}

/* A scene with one unlit box of a colour, seen from +z. */
static int unlit_material(int r, int g, int b)
{
    int m = r3x_material_create(r, g, b);
    r3x_material_set_unlit(m, 1);
    return m;
}

static void test_library(void)
{
    CHECK(r3x_abi_version() == 4, "ABI %d", r3x_abi_version());
    const char *v = r3x_library_version();
    CHECK(strstr(v, "render3dxt") && strstr(v, "ABI 4"), "version %s", v);
    CHECK(r3x_text_length(v) == (int)strlen(v), "text length");
    CHECK(r3x_text_length(NULL) == 0, "text length of NULL");
    r3x_scene_destroy(0);
    CHECK(strstr(r3x_last_error(), "not alive") != NULL, "error after a stale destroy: %s", r3x_last_error());
    CHECK(r3x_scene_create() > 0, "a scene");
    CHECK(r3x_last_error()[0] == 0, "error cleared by a good call");
    CHECK(item(r3x_live_counts(), 1) >= 1, "live counts %s", r3x_live_counts());
    r3x_set_thread_count(0);
    CHECK(r3x_last_error()[0] != 0, "0 threads refused");
    r3x_set_thread_count(17);
    CHECK(r3x_last_error()[0] != 0, "17 threads refused");
    r3x_set_thread_count(3);
#if defined(__EMSCRIPTEN__)
    /* the web build has no threads: any accepted number draws on one */
    CHECK(r3x_thread_count() == 1, "threads %d on the web", r3x_thread_count());
#else
    CHECK(r3x_thread_count() == 3, "threads %d", r3x_thread_count());
#endif
}

static void test_scene_defaults(void)
{
    int s = r3x_scene_create();
    CHECK(r3x_scene_is_valid(s), "valid");
    CHECK(strcmp(r3x_scene_background(s), "31,33,41") == 0, "background %s", cp(r3x_scene_background(s)));
    CHECK(strcmp(r3x_scene_ambient(s), "64,64,64") == 0, "ambient %s", cp(r3x_scene_ambient(s)));
    CHECK(strcmp(r3x_scene_camera(s), "0,2,8,0,0,0,50") == 0, "camera %s", cp(r3x_scene_camera(s)));
    CHECK(strcmp(r3x_scene_clip(s), "0.05,0") == 0, "clip %s", cp(r3x_scene_clip(s)));
    CHECK(r3x_scene_supersample(s) == 1, "supersample");
    CHECK(r3x_scene_light_count(s) == 1, "one light to start");
    int L = r3x_scene_light(s, 1);
    CHECK(r3x_light_is_valid(L) && r3x_light_kind(L) == 1, "a directional light");
    CHECK(near(item(r3x_light_vector(L), 2), -0.74 / sqrt(0.37 * 0.37 + 0.74 * 0.74 + 0.56 * 0.56), 1e-6),
          "box3dxt's default light direction %s", cp(r3x_light_vector(L)));
    CHECK(strcmp(r3x_light_color(L), "255,255,255,1") == 0, "light colour %s", cp(r3x_light_color(L)));
    CHECK(r3x_light_is_enabled(L), "enabled");
    CHECK(r3x_scene_light(s, 2) == 0 && r3x_scene_light(s, 0) == 0, "light index out of range");

    /* an empty scene is all background, byte 0 of every pixel 0 */
    int n = r3x_scene_render(s, 8, 6);
    CHECK(n == 8 * 6 * 4 && r3x_scene_frame_length(s) == n, "frame length %d", n);
    const unsigned char *f = r3x_scene_frame(s);
    int allbg = 1;
    for (int i = 0; i < 48; i++)
        if (f[i * 4] != 0 || f[i * 4 + 1] != 31 || f[i * 4 + 2] != 33 || f[i * 4 + 3] != 41) allbg = 0;
    CHECK(allbg, "empty scene is background");
    CHECK(item(r3x_scene_stats(s), 1) == 0, "no triangles %s", cp(r3x_scene_stats(s)));

    r3x_scene_set_background(s, 10, 20, 30);
    CHECK(strcmp(r3x_scene_background(s), "10,20,30") == 0, "background set");
    r3x_scene_set_background(s, 256, 0, 0);
    CHECK(r3x_last_error()[0] && strcmp(r3x_scene_background(s), "10,20,30") == 0, "256 refused");
    r3x_scene_set_ambient(s, 1, 2, 3);
    CHECK(strcmp(r3x_scene_ambient(s), "1,2,3") == 0, "ambient set");
    r3x_scene_set_ambient(s, NAN, 0, 0);
    CHECK(r3x_last_error()[0], "NaN refused");

    CHECK(r3x_scene_render(s, 0, 10) == 0 && r3x_last_error()[0], "width 0 refused");
    CHECK(r3x_scene_render(s, 4097, 10) == 0, "width 4097 refused");
    r3x_scene_set_supersample(s, 4);
    CHECK(r3x_scene_render(s, 4096, 4096) == 0 && strstr(r3x_last_error(), "supersampling"),
          "a 16384^2 buffer refused: %s", r3x_last_error());
    r3x_scene_set_supersample(s, 5);
    CHECK(r3x_last_error()[0] && r3x_scene_supersample(s) == 4, "supersample 5 refused");
    r3x_scene_destroy(s);
    CHECK(!r3x_scene_is_valid(s) && !r3x_light_is_valid(L), "scene and its light gone");
}

static void test_camera_contract(void)
{
    int s = r3x_scene_create();
    r3x_scene_set_camera(s, 0, 0, 5, 0, 0, 0, 60);
    CHECK(strcmp(r3x_scene_camera(s), "0,0,5,0,0,0,60") == 0, "camera %s", cp(r3x_scene_camera(s)));
    /* the target projects to the centre, at its depth */
    const char *p = r3x_scene_project(s, 200, 100, 0, 0, 0);
    CHECK(near(item(p, 1), 100, 1e-6) && near(item(p, 2), 50, 1e-6) && near(item(p, 3), 5, 1e-9), "centre %s", cp(p));
    /* +x to the right, +y up (picture y down) */
    p = r3x_scene_project(s, 200, 100, 1, 1, 0);
    CHECK(item(p, 1) > 100 && item(p, 2) < 50, "right and up %s", cp(p));
    /* a point at the top edge of a 60 degree view, 5 m away */
    double top = 5 * tan(30 * 3.14159265358979323846 / 180);
    p = r3x_scene_project(s, 200, 100, 0, top, 0);
    CHECK(near(item(p, 2), 0, 1e-6), "top edge %s", cp(p));
    /* behind the near plane: empty */
    CHECK(r3x_scene_project(s, 200, 100, 0, 0, 4.99)[0] == 0, "nearer than the near plane");
    CHECK(r3x_scene_project(s, 200, 100, 0, 0, 6)[0] == 0, "behind the eye");
    /* the ray through a projected point comes back to it */
    double P[3] = { 0.7, -0.4, -1.3 };
    p = r3x_scene_project(s, 200, 100, P[0], P[1], P[2]);
    double sx = item(p, 1), sy = item(p, 2);
    const char *r = r3x_scene_ray(s, 200, 100, sx, sy);
    double o[3] = { item(r, 1), item(r, 2), item(r, 3) }, d[3] = { item(r, 4), item(r, 5), item(r, 6) };
    CHECK(near(d[0] * d[0] + d[1] * d[1] + d[2] * d[2], 1, 1e-6), "unit direction %s", cp(r));
    double t = (P[2] - o[2]) / d[2];
    CHECK(near(o[0] + d[0] * t, P[0], 1e-6) && near(o[1] + d[1] * t, P[1], 1e-6), "round trip");
    /* the up fallback: looking straight down, x is right and -z is UP the picture */
    r3x_scene_set_camera(s, 0, 10, 0, 0, 0, 0, 60);
    p = r3x_scene_project(s, 100, 100, 1, 0, 0);
    CHECK(item(p, 1) > 50 && near(item(p, 2), 50, 1e-6), "down: +x right %s", cp(p));
    p = r3x_scene_project(s, 100, 100, 0, 0, -1);
    CHECK(item(p, 2) < 50 && near(item(p, 1), 50, 1e-6), "down: -z up %s", cp(p));
    /* camera as text, b3RenderCamera()'s form */
    r3x_scene_set_camera_text(s, " 1 , 2 ,3,4,5,6.5,45 ");
    CHECK(strcmp(r3x_scene_camera(s), "1,2,3,4,5,6.5,45") == 0, "camera text %s", cp(r3x_scene_camera(s)));
    r3x_scene_set_camera_text(s, "1,2,3,4,5,6");
    CHECK(r3x_last_error()[0] && strcmp(r3x_scene_camera(s), "1,2,3,4,5,6.5,45") == 0, "six items refused");
    r3x_scene_set_camera(s, 1, 1, 1, 1, 1, 1, 50);
    CHECK(strstr(r3x_last_error(), "same point") != NULL, "eye = target refused");
    r3x_scene_set_camera(s, 0, 0, 5, 0, 0, 0, 4);
    CHECK(r3x_last_error()[0], "fov 4 refused");
    r3x_scene_set_camera(s, 0, 0, 5, 0, 0, 0, 151);
    CHECK(r3x_last_error()[0], "fov 151 refused");
    r3x_scene_set_clip(s, 0.5, 100);
    CHECK(strcmp(r3x_scene_clip(s), "0.5,100") == 0, "clip");
    r3x_scene_set_clip(s, 2, 1);
    CHECK(r3x_last_error()[0], "far before near refused");
    CHECK(r3x_scene_ray(s, 0, 10, 1, 1)[0] == 0, "ray in a 0-wide picture refused");
    CHECK(r3x_scene_project(0, 10, 10, 0, 0, 0)[0] == 0, "project on a stale scene");
    r3x_scene_destroy(s);
}

static void test_draw_and_depth(void)
{
    int s = r3x_scene_create();
    r3x_scene_set_camera(s, 0, 0, 5, 0, 0, 0, 50);
    int box = r3x_mesh_box(0.5, 0.5, 0.5);
    CHECK(r3x_mesh_vertex_count(box) == 24 && r3x_mesh_triangle_count(box) == 12, "box %d %d",
          r3x_mesh_vertex_count(box), r3x_mesh_triangle_count(box));
    CHECK(strcmp(r3x_mesh_bounds(box), "-0.5,-0.5,-0.5,0.5,0.5,0.5") == 0, "bounds %s", cp(r3x_mesh_bounds(box)));
    int red = unlit_material(255, 0, 0), green = unlit_material(0, 255, 0);
    int far = r3x_node_create(s, box);
    r3x_node_set_material(far, red);
    r3x_node_set_position(far, 0, 0, -2);
    r3x_scene_render(s, 64, 48);
    CHECK(is_rgb(px(s, 64, 32, 24), 255, 0, 0, 0), "red box at the centre");
    CHECK(is_rgb(px(s, 64, 1, 1), 31, 33, 41, 0), "background at the corner");
    /* a nearer green box, created SECOND: the depth test, not the order */
    int nearN = r3x_node_create(s, box);
    r3x_node_set_material(nearN, green);
    r3x_node_set_position(nearN, 0, 0, 1);
    r3x_scene_render(s, 64, 48);
    CHECK(is_rgb(px(s, 64, 32, 24), 0, 255, 0, 0), "near box wins");
    r3x_node_set_position(nearN, 0, 0, -4);
    r3x_scene_render(s, 64, 48);
    CHECK(is_rgb(px(s, 64, 32, 24), 255, 0, 0, 0), "now it is behind");
    CHECK(item(r3x_scene_stats(s), 1) >= 2 && item(r3x_scene_stats(s), 2) > 0, "stats %s", cp(r3x_scene_stats(s)));
    /* hidden nodes are not drawn and not picked */
    r3x_node_set_visible(far, 0);
    CHECK(!r3x_node_is_visible(far), "hidden");
    r3x_scene_render(s, 64, 48);
    CHECK(is_rgb(px(s, 64, 32, 24), 0, 255, 0, 0), "the far one shows once the near is hidden");
    r3x_node_set_visible(far, 1);
    /* picking: the red box's front face is 4.5 m from the eye at z = 5 */
    CHECK(r3x_scene_pick(s, 64, 48, 32, 24) == far, "pick the box");
    const char *h = r3x_hit_text();
    CHECK(near(item(h, 4), 6.5, 1e-5), "hit distance %s", cp(h));
    CHECK(near(item(h, 3), -1.5, 1e-5), "hit z %s", cp(h));
    CHECK(item(h, 5) >= 1, "hit triangle");
    CHECK(r3x_scene_pick(s, 64, 48, 1, 1) == 0 && r3x_hit_text()[0] == 0, "pick nothing");
    CHECK(r3x_scene_ray_cast(s, 0, 0, -10, 0, 0, 1) == nearN, "a ray from behind meets the far-away green first");
    CHECK(r3x_scene_ray_cast(s, 0, 0, 10, 0, 0, 0) == 0 && r3x_last_error()[0], "zero direction refused");
    CHECK(r3x_scene_pick(s, 64, 48, NAN, 1) == 0, "NaN pick refused");
    /* the far plane cuts what is beyond it */
    r3x_scene_set_clip(s, 0.05, 7);
    r3x_scene_render(s, 64, 48);
    CHECK(is_rgb(px(s, 64, 32, 24), 255, 0, 0, 0), "red within 7 m");
    r3x_scene_set_clip(s, 0.05, 5);
    r3x_scene_render(s, 64, 48);
    CHECK(is_rgb(px(s, 64, 32, 24), 31, 33, 41, 0), "beyond the far plane is not drawn");
    r3x_scene_set_clip(s, 0.05, 0);
    /* node getters and setters */
    CHECK(r3x_node_scene(far) == s && r3x_node_mesh(far) == box && r3x_node_material(far) == red, "node getters");
    CHECK(r3x_scene_node_count(s) == 2 && r3x_scene_node(s, 1) == far && r3x_scene_node(s, 3) == 0, "node list");
    r3x_node_set_mesh(far, 0);
    CHECK(r3x_node_mesh(far) == 0, "no mesh");
    r3x_node_set_mesh(far, 12345);
    CHECK(r3x_last_error()[0] && r3x_node_mesh(far) == 0, "stale mesh refused");
    r3x_node_set_mesh(far, box);
    r3x_node_set_material(far, 999);
    CHECK(r3x_last_error()[0] && r3x_node_material(far) == red, "stale material refused");
    r3x_node_set_rotation(far, 0, 0, 0, 0);
    CHECK(r3x_last_error()[0], "zero quaternion refused");
    r3x_node_set_rotation(far, 0, 0, 0, 2);
    CHECK(strcmp(r3x_node_rotation(far), "0,0,0,1") == 0, "quaternion normalised %s", cp(r3x_node_rotation(far)));
    r3x_node_set_scale(far, 2, 3, 4);
    CHECK(strcmp(r3x_node_scale(far), "2,3,4") == 0, "scale");
    r3x_node_set_scale(far, 0, 1, 1);
    CHECK(r3x_last_error()[0], "zero scale refused");
    /* a mirror (negative scale) still draws its outside */
    r3x_node_set_scale(far, -1, 1, 1);
    r3x_node_set_position(nearN, 0, 5, 0);
    r3x_scene_render(s, 64, 48);
    CHECK(is_rgb(px(s, 64, 32, 24), 255, 0, 0, 0), "mirrored box drawn");
    CHECK(strcmp(r3x_node_position(far), "0,0,-2") == 0, "position %s", cp(r3x_node_position(far)));
    r3x_node_set_position(far, INFINITY, 0, 0);
    CHECK(r3x_last_error()[0] && strcmp(r3x_node_position(far), "0,0,-2") == 0, "infinity refused");
    r3x_node_destroy(nearN);
    CHECK(!r3x_node_is_valid(nearN) && r3x_scene_node_count(s) == 1, "node destroyed");
    r3x_node_destroy(nearN);
    CHECK(r3x_last_error()[0], "twice is a harmless refusal");
    /* destroying the mesh leaves the node drawing nothing */
    r3x_mesh_destroy(box);
    CHECK(!r3x_mesh_is_valid(box) && r3x_node_mesh(far) == 0, "mesh gone");
    r3x_scene_render(s, 64, 48);
    CHECK(is_rgb(px(s, 64, 32, 24), 31, 33, 41, 0), "nothing drawn");
    r3x_material_destroy(red);
    r3x_material_destroy(green);
    CHECK(!r3x_material_is_valid(red), "material gone");
    r3x_scene_destroy(s);
    CHECK(!r3x_node_is_valid(far), "nodes go with their scene");
}

static void test_transforms_and_moves(void)
{
    int s = r3x_scene_create();
    int box = r3x_mesh_box(0.25, 0.25, 0.25);
    int a = r3x_node_create(s, box), b = r3x_node_create(s, box), c = r3x_node_create(s, box);
    r3x_node_set_tag(a, 7);
    r3x_node_set_tag(b, 7);
    r3x_node_set_tag(c, 9);
    CHECK(r3x_node_tag(c) == 9 && r3x_scene_node_by_tag(s, 9) == c && r3x_scene_node_by_tag(s, 8) == 0, "tags");
    /* b3MovesText's lines, an unknown body included */
    int n = r3x_scene_apply_moves(s, "7,1,2,3,0,0,0,1,0\n5,9,9,9,0,0,0,1,1\r\n9,-1,0.5,2,0,0.70710678,0,0.70710678,1\n");
    CHECK(n == 3 && r3x_last_error()[0] == 0, "three nodes moved: %d %s", n, r3x_last_error());
    CHECK(strcmp(r3x_node_transform(a), "1,2,3,0,0,0,1") == 0, "a %s", cp(r3x_node_transform(a)));
    CHECK(strcmp(r3x_node_position(b), "1,2,3") == 0, "b moves with a");
    CHECK(near(item(r3x_node_transform(c), 5), 0.70710678, 1e-6), "c rotated %s", cp(r3x_node_transform(c)));
    /* without the asleep flag too (b3MoveTransform's 7 numbers, with a body) */
    n = r3x_scene_apply_moves(s, "9,0,0,0,0,0,0,1");
    CHECK(n == 1, "eight items accepted");
    n = r3x_scene_apply_moves(s, "7,0,0,0,0,0,0,1\n7,x,0,0,0,0,0,1\n9,4,4,4,0,0,0,1");
    CHECK(n == 2 && strstr(r3x_last_error(), "line 2") != NULL, "line 2 refused, line 1 kept: %d %s", n, r3x_last_error());
    CHECK(strcmp(r3x_node_position(c), "0,0,0") == 0, "lines after the bad one are not applied");
    n = r3x_scene_apply_moves(s, "7,1,1,1,0,0,0,0");
    CHECK(n == 0 && r3x_last_error()[0], "a zero quaternion is not a transform");
    CHECK(r3x_scene_apply_moves(s, "") == 0 && r3x_scene_apply_moves(0, "7,1,1,1,0,0,0,1") == 0, "empty and stale");
    /* transform text, b3BodyTransform's form */
    r3x_node_set_transform_text(a, "0.5,0.25,-1,0,0,0,1");
    CHECK(strcmp(r3x_node_transform(a), "0.5,0.25,-1,0,0,0,1") == 0, "transform text");
    r3x_node_set_transform_text(a, "1,2,3");
    CHECK(r3x_last_error()[0], "three items refused");
    r3x_node_set_transform(a, 1, 2, 3, 0, 0, 0, 1);
    CHECK(strcmp(r3x_node_transform(a), "1,2,3,0,0,0,1") == 0, "transform");
    /* a quarter turn about y carries the box's +x face to -z: picked from -z */
    int m = r3x_material_create(200, 0, 0);
    int lone = r3x_scene_create();
    int q = r3x_node_create(lone, box);
    r3x_node_set_material(q, m);
    r3x_node_set_transform(q, 3, 0, 0, 0, 0.70710678, 0, 0.70710678);
    CHECK(r3x_scene_ray_cast(lone, 3, 0, -5, 0, 0, 1) == q && near(item(r3x_hit_text(), 3), -0.25, 1e-5),
          "rotated box hit at z = -0.25: %s", cp(r3x_hit_text()));
    /* 2000 bodies in one call */
    int many = r3x_scene_create();
    char *text = (char *)malloc(2000 * 64);
    int at = 0;
    for (int i = 1; i <= 2000; i++) {
        int nd = r3x_node_create(many, box);
        r3x_node_set_tag(nd, 1000 + i);
        at += sprintf(text + at, "%d,%d,0,0,0,0,0,1,0\n", 1000 + i, i);
    }
    CHECK(r3x_scene_apply_moves(many, text) == 2000, "2000 moved");
    CHECK(strcmp(r3x_node_position(r3x_scene_node_by_tag(many, 2500)), "1500,0,0") == 0, "body 2500 at x 1500");
    free(text);
    r3x_scene_destroy(many);
    r3x_scene_destroy(lone);
    r3x_material_destroy(m);
    r3x_mesh_destroy(box);
    r3x_scene_destroy(s);
}

static void test_textures(void)
{
    int t = r3x_texture_load(asset("quadrants.png"));
    CHECK(r3x_texture_is_valid(t) && r3x_texture_width(t) == 4 && r3x_texture_height(t) == 4,
          "loaded %d %s", t, r3x_last_error());
    CHECK(r3x_texture_is_smooth(t) && r3x_texture_is_repeat(t), "smooth and repeat by default");
    r3x_texture_set_smooth(t, 0);
    r3x_texture_set_repeat(t, 0);
    CHECK(!r3x_texture_is_smooth(t) && !r3x_texture_is_repeat(t), "flags");
    CHECK(r3x_texture_load(asset("no-such-file.png")) == 0 && r3x_last_error()[0], "missing file refused");
    CHECK(r3x_texture_load(asset("broken.png")) == 0, "broken file refused");
    CHECK(r3x_texture_load("") == 0 && r3x_texture_load(NULL) == 0, "no name refused");
    int len = 0;
    unsigned char *bytes = read_file(asset("quadrants.png"), &len);
    CHECK(bytes != NULL, "read the png");
    int t2 = r3x_texture_decode(bytes, len);
    CHECK(r3x_texture_width(t2) == 4, "decoded from bytes");
    CHECK(r3x_texture_decode(bytes, 10) == 0, "a truncated picture refused");
    CHECK(r3x_texture_decode(NULL, 0) == 0, "nothing refused");
    free(bytes);
    /* imageData: 0,R,G,B a pixel; a 2x1 of blue then yellow */
    unsigned char id[8] = { 0, 0, 0, 255, 0, 255, 255, 0 };
    int t3 = r3x_texture_from_image_data(id, 8, 2, 1);
    CHECK(r3x_texture_width(t3) == 2 && r3x_texture_height(t3) == 1, "from imageData");
    CHECK(r3x_texture_from_image_data(id, 7, 2, 1) == 0, "short imageData refused");
    CHECK(r3x_texture_from_image_data(id, 8, 0, 1) == 0, "0 wide refused");
    int t4 = r3x_texture_checker(64, 8, 255, 255, 255, 0, 0, 0);
    CHECK(r3x_texture_width(t4) == 64, "checker");
    CHECK(r3x_texture_checker(64, 65, 0, 0, 0, 0, 0, 0) == 0 && r3x_texture_checker(1, 1, 0, 0, 0, 0, 0, 0) == 0,
          "bad checkers refused");

    /* the quadrants on a plane seen from straight above, unlit, nearest:
     * (0,0) is the texture's top-left, which a plane puts at -x,-z, the top
     * of the picture when looking down */
    int s = r3x_scene_create();
    r3x_scene_set_camera(s, 0, 10, 0, 0, 0, 0, 40);
    int plane = r3x_mesh_plane(3, 3, 1, 1);
    int m = r3x_material_create(255, 255, 255);
    r3x_material_set_unlit(m, 1);
    r3x_material_set_texture(m, t);
    CHECK(r3x_material_texture(m) == t, "material texture");
    int nd = r3x_node_create(s, plane);
    r3x_node_set_material(nd, m);
    r3x_scene_render(s, 100, 100);
    CHECK(is_rgb(px(s, 100, 35, 35), 255, 0, 0, 0), "top-left red");
    CHECK(is_rgb(px(s, 100, 65, 35), 0, 255, 0, 0), "top-right green");
    CHECK(is_rgb(px(s, 100, 35, 65), 0, 0, 255, 0), "bottom-left blue");
    CHECK(is_rgb(px(s, 100, 65, 65), 255, 255, 255, 0), "bottom-right white");
    /* the material colour tints the texture */
    r3x_material_set_color(m, 128, 255, 255);
    CHECK(strcmp(r3x_material_color(m), "128,255,255") == 0, "colour");
    r3x_scene_render(s, 100, 100);
    CHECK(is_rgb(px(s, 100, 65, 65), 128, 255, 255, 1), "tinted white");
    r3x_material_set_color(m, 255, 255, 255);
    /* smooth sampling blends across the quadrant border */
    r3x_texture_set_smooth(t, 1);
    r3x_scene_render(s, 100, 100);
    RGB mid = px(s, 100, 50, 35);
    CHECK(mid.r > 20 && mid.g > 20, "bilinear blend red/green at the border %d %d %d", mid.r, mid.g, mid.b);
    /* the imageData texture: blue on the left, yellow on the right */
    r3x_material_set_texture(m, t3);
    r3x_texture_set_smooth(t3, 0);
    r3x_scene_render(s, 100, 100);
    CHECK(is_rgb(px(s, 100, 30, 50), 0, 0, 255, 0) && is_rgb(px(s, 100, 70, 50), 255, 255, 0, 0), "imageData order");
    /* destroying a texture in use: the material forgets it, harmlessly */
    r3x_texture_destroy(t3);
    CHECK(r3x_material_texture(m) == 0, "dead texture reads as none");
    r3x_scene_render(s, 100, 100);
    CHECK(is_rgb(px(s, 100, 30, 50), 255, 255, 255, 0), "drawn untextured");
    r3x_material_set_texture(m, 54321);
    CHECK(r3x_last_error()[0], "stale texture refused");
    /* cutout: the transparent half shows what is behind */
    int cut = r3x_texture_load(asset("cutout.png"));
    r3x_texture_set_smooth(cut, 0);
    r3x_material_set_texture(m, cut);
    r3x_material_set_cutout(m, 1);
    CHECK(r3x_material_is_cutout(m), "cutout");
    r3x_scene_set_background(s, 0, 0, 0);
    r3x_scene_render(s, 100, 100);
    CHECK(is_rgb(px(s, 100, 30, 50), 255, 255, 0, 0) && is_rgb(px(s, 100, 70, 50), 0, 0, 0, 0), "cut out");
    r3x_material_set_cutout(m, 0);
    r3x_scene_render(s, 100, 100);
    CHECK(is_rgb(px(s, 100, 70, 50), 0, 0, 0, 0), "without cutout the clear texel's colour (black) is drawn");
    r3x_scene_destroy(s);
    r3x_material_destroy(m);
    r3x_mesh_destroy(plane);
    r3x_texture_destroy(t);
    r3x_texture_destroy(t2);
    r3x_texture_destroy(t4);
    r3x_texture_destroy(cut);
    CHECK(!r3x_texture_is_valid(t) && r3x_texture_width(t) == 0, "texture gone");
}

/* The texture sampler has three paths (a repeating texture with power-of-two
 * sides, a clamped one of any size, a repeating one of any other size), each
 * with a nearest and a smooth half. One picture of six distinct texels goes
 * through all of them, at 4x2 and at 3x2 texels, laid once and laid twice
 * across a plane, and every texel is looked for at its own centre. */
static int texel_seen(int s, double wx, double wz, const unsigned char *rgb, int tol)
{
    const char *at = r3x_scene_project(s, 240, 240, wx, 0, wz);
    return is_rgb(px(s, 240, (int)item(at, 1), (int)item(at, 2)), rgb[0], rgb[1], rgb[2], tol);
}

static void test_texture_paths(void)
{
    static const unsigned char k_colors[8][3] = {
        { 255, 0, 0 }, { 0, 255, 0 }, { 0, 0, 255 }, { 255, 255, 0 },
        { 255, 0, 255 }, { 0, 255, 255 }, { 255, 255, 255 }, { 90, 90, 90 } };
    int s = r3x_scene_create();
    r3x_scene_set_camera(s, 0, 10, 0, 0, 0, 0, 40);
    int m = r3x_material_create(255, 255, 255);
    r3x_material_set_unlit(m, 1);
    int once = r3x_mesh_plane(3, 3, 1, 1), twice = r3x_mesh_plane(3, 3, 2, 2);
    int nd = r3x_node_create(s, once);
    r3x_node_set_material(nd, m);
    for (int tw = 3; tw <= 4; tw++) {
        const int th = 2;
        unsigned char id[4 * 2 * 4];
        for (int i = 0; i < tw * th; i++) {
            id[i * 4] = 0; id[i * 4 + 1] = k_colors[i][0]; id[i * 4 + 2] = k_colors[i][1]; id[i * 4 + 3] = k_colors[i][2];
        }
        int t = r3x_texture_from_image_data(id, tw * th * 4, tw, th);
        r3x_material_set_texture(m, t);
        for (int mode = 0; mode < 4; mode++) {
            int rep = mode & 1, smooth = mode >> 1;
            r3x_texture_set_repeat(t, rep);
            r3x_texture_set_smooth(t, smooth);
            /* laid once: texel (i,j) is centred at its own place on the 6 m plane */
            r3x_node_set_mesh(nd, once);
            r3x_scene_render(s, 240, 240);
            int good = 0;
            for (int j = 0; j < th; j++) {
                for (int i = 0; i < tw; i++)
                    good += texel_seen(s, -3 + (i + 0.5) * 6.0 / tw, -3 + (j + 0.5) * 6.0 / th, k_colors[j * tw + i], smooth ? 12 : 0);
            }
            CHECK(good == tw * th, "%dx%d texels, repeat %d smooth %d, laid once: %d of %d texels in place",
                  tw, th, rep, smooth, good, tw * th);
            /* laid twice each way: repeating, every texel is there four
             * times; clamped, the first copy is whole and the rest is its
             * last column and row drawn out */
            r3x_node_set_mesh(nd, twice);
            r3x_scene_render(s, 240, 240);
            good = 0;
            int want = 0;
            for (int cy = 0; cy < 2; cy++) {
                for (int cx = 0; cx < 2; cx++) {
                    for (int j = 0; j < th; j++) {
                        for (int i = 0; i < tw; i++) {
                            int si = i, sj = j;
                            if (!rep && cx) si = tw - 1;
                            if (!rep && cy) sj = th - 1;
                            want++;
                            good += texel_seen(s, -3 + (cx * tw + i + 0.5) * 3.0 / tw, -3 + (cy * th + j + 0.5) * 3.0 / th,
                                               k_colors[sj * tw + si], smooth ? 12 : 0);
                        }
                    }
                }
            }
            CHECK(good == want, "%dx%d texels, repeat %d smooth %d, laid twice: %d of %d texels in place",
                  tw, th, rep, smooth, good, want);
        }
        /* a coordinate thousands of repeats out still lands on a texel, and
         * the picture is the same from any thread count */
        r3x_texture_set_repeat(t, 1);
        r3x_texture_set_smooth(t, 1);
        int far = r3x_mesh_plane(3, 3, 5000, 5000);
        r3x_node_set_mesh(nd, far);
        CHECK(r3x_scene_render(s, 240, 240) == 240 * 240 * 4, "five thousand repeats drawn");
        r3x_mesh_destroy(far);
        r3x_texture_destroy(t);
    }
    r3x_scene_destroy(s);
    r3x_material_destroy(m);
    r3x_mesh_destroy(once);
    r3x_mesh_destroy(twice);
}

static void test_obj(void)
{
    int cube = r3x_mesh_load_obj(asset("cube.obj"));
    CHECK(cube > 0, "cube.obj %s", r3x_last_error());
    CHECK(r3x_mesh_triangle_count(cube) == 12 && r3x_mesh_vertex_count(cube) == 36, "12 triangles");
    CHECK(r3x_mesh_slot_count(cube) == 2, "two materials");
    CHECK(strcmp(r3x_mesh_slot_name(cube, 1), "front") == 0 && strcmp(r3x_mesh_slot_name(cube, 2), "rest") == 0,
          "slot names");
    CHECK(strcmp(r3x_mesh_slot_texture_name(cube, 1), "quadrants.png") == 0, "texture name %s",
          cp(r3x_mesh_slot_texture_name(cube, 1)));
    CHECK(r3x_mesh_slot_texture_name(cube, 2)[0] == 0 && r3x_mesh_slot_name(cube, 3)[0] == 0, "no texture, no slot 3");
    int front = r3x_mesh_slot_material(cube, 1), rest = r3x_mesh_slot_material(cube, 2);
    CHECK(r3x_material_is_valid(front) && r3x_material_texture(front) > 0, "the MTL's texture was loaded");
    CHECK(strcmp(r3x_material_color(rest), "51,102,204") == 0, "Kd %s", cp(r3x_material_color(rest)));
    CHECK(near(item(r3x_material_specular(rest), 1), 0.5, 1e-6) && near(item(r3x_material_specular(rest), 2), 64, 1e-6),
          "Ks and Ns %s", cp(r3x_material_specular(rest)));
    CHECK(strcmp(r3x_mesh_bounds(cube), "-0.5,-0.5,-0.5,0.5,0.5,0.5") == 0, "bounds");
    int tex = r3x_material_texture(front);
    r3x_texture_set_smooth(tex, 0);
    r3x_material_set_unlit(front, 1);
    CHECK(r3x_material_is_unlit(front), "unlit");
    int s = r3x_scene_create();
    r3x_scene_set_camera(s, 0, 0, 3, 0, 0, 0, 50);
    int nd = r3x_node_create(s, cube);
    r3x_scene_render(s, 100, 100);
    CHECK(is_rgb(px(s, 100, 40, 40), 255, 0, 0, 0), "front face top-left red (OBJ v flipped)");
    CHECK(is_rgb(px(s, 100, 60, 40), 0, 255, 0, 0), "top-right green");
    CHECK(is_rgb(px(s, 100, 40, 60), 0, 0, 255, 0), "bottom-left blue");
    /* turned to show the +x face: the "rest" material, lit */
    r3x_node_set_rotation(nd, 0, -0.70710678, 0, 0.70710678);
    r3x_scene_render(s, 100, 100);
    RGB side = px(s, 100, 50, 50);
    CHECK(side.b > side.r && side.b > side.g && side.b < 255, "lit blue side %d %d %d", side.r, side.g, side.b);
    /* the slot can be given another material, and back */
    int red = r3x_material_create(255, 0, 0);
    r3x_material_set_unlit(red, 1);
    r3x_mesh_set_slot_material(cube, 2, red);
    r3x_scene_render(s, 100, 100);
    CHECK(is_rgb(px(s, 100, 50, 50), 255, 0, 0, 0), "slot material replaced");
    r3x_mesh_set_slot_material(cube, 2, rest);
    r3x_mesh_set_slot_material(cube, 1025, red);
    CHECK(r3x_last_error()[0], "slot 1025 refused");
    /* destroying the mesh takes the materials and texture it loaded, not ours */
    r3x_mesh_destroy(cube);
    CHECK(!r3x_material_is_valid(front) && !r3x_material_is_valid(rest) && !r3x_texture_is_valid(tex),
          "the model's own materials and texture go with it");
    CHECK(r3x_material_is_valid(red), "ours stays");
    r3x_material_destroy(red);

    /* ... and from wherever the script has moved them: slot 1 given none,
     * slot 2 ours, slot 2's own moved to a new slot 3 and put on a node */
    int c4 = r3x_mesh_load_obj(asset("cube.obj"));
    int front4 = r3x_mesh_slot_material(c4, 1), rest4 = r3x_mesh_slot_material(c4, 2);
    int tex4 = r3x_material_texture(front4);
    int green = r3x_material_create(0, 255, 0);
    char counts[128];
    snprintf(counts, sizeof counts, "%s", r3x_live_counts());
    r3x_mesh_set_slot_material(c4, 1, 0);
    r3x_mesh_set_slot_material(c4, 2, green);
    r3x_mesh_set_slot_material(c4, 3, rest4);
    CHECK(r3x_mesh_slot_count(c4) == 3 && r3x_mesh_slot_material(c4, 3) == rest4, "moved to slot 3");
    int nd4 = r3x_node_create(s, c4);
    r3x_node_set_material(nd4, rest4);
    r3x_scene_render(s, 100, 100);
    r3x_mesh_destroy(c4);
    CHECK(!r3x_material_is_valid(front4) && !r3x_material_is_valid(rest4) && !r3x_texture_is_valid(tex4),
          "the model's own materials and texture go with it from any slot");
    CHECK(r3x_material_is_valid(green), "ours stays again");
    CHECK(item(r3x_live_counts(), 4) == item(counts, 4) - 2 && item(r3x_live_counts(), 5) == item(counts, 5) - 1,
          "two materials and a texture fewer: %s, was %s", cp(r3x_live_counts()), counts);
    r3x_scene_render(s, 100, 100); /* a node naming them draws nothing, harmlessly */
    /* the script may destroy one first: the mesh forgets it, and a material
     * made after it (which may reuse its place in the table) stays */
    int c5 = r3x_mesh_load_obj(asset("cube.obj"));
    int front5 = r3x_mesh_slot_material(c5, 1), rest5 = r3x_mesh_slot_material(c5, 2);
    r3x_material_destroy(front5);
    CHECK(!r3x_material_is_valid(front5) && r3x_mesh_slot_material(c5, 1) == 0, "the script destroyed it");
    int after = r3x_material_create(1, 2, 3);
    r3x_mesh_destroy(c5);
    CHECK(!r3x_material_is_valid(rest5) && r3x_material_is_valid(after), "only what is still the mesh's goes");
    r3x_material_destroy(after);
    r3x_material_destroy(green);

    /* from text: the MTL as text too, no texture loaded (no disk) */
    int olen = 0, mlen = 0;
    char *obj = (char *)read_file(asset("cube.obj"), &olen);
    char *mtl = (char *)read_file(asset("cube.mtl"), &mlen);
    int c2 = r3x_mesh_parse_obj(obj, mtl);
    CHECK(c2 > 0 && r3x_mesh_triangle_count(c2) == 12 && r3x_mesh_slot_count(c2) == 2, "parsed %s", r3x_last_error());
    CHECK(r3x_material_texture(r3x_mesh_slot_material(c2, 1)) == 0, "no texture read from text");
    CHECK(strcmp(r3x_mesh_slot_texture_name(c2, 1), "quadrants.png") == 0, "but its name is known");
    int c3 = r3x_mesh_parse_obj(obj, "");
    CHECK(c3 > 0 && r3x_mesh_slot_count(c3) == 2, "without the MTL: fallback materials %d", r3x_mesh_slot_count(c3));
    r3x_mesh_destroy(c2);
    r3x_mesh_destroy(c3);
    free(obj); free(mtl);
    /* a quad, a pentagon (fan-triangulated), negative indices, no normals */
    int poly = r3x_mesh_parse_obj("v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nv -1 0.5 0\nf 1 2 3 4\nf -5 -4 -3 -2 -1\n", NULL);
    CHECK(r3x_mesh_triangle_count(poly) == 5, "2 + 3 triangles: %d %s", r3x_mesh_triangle_count(poly), r3x_last_error());
    r3x_mesh_destroy(poly);
    CHECK(r3x_mesh_load_obj(asset("bad-index.obj")) == 0 && strstr(r3x_last_error(), "does not exist"),
          "a bad index refused: %s", r3x_last_error());
    CHECK(r3x_mesh_parse_obj("f 1 2 3\n", NULL) == 0, "faces without vertices refused");
    CHECK(r3x_mesh_parse_obj("v 1 2 3\n", NULL) == 0, "no faces refused");
    CHECK(r3x_mesh_parse_obj("v 100000000 0 0\nv 0 0 0\nv 0 1 0\nf 1 2 3\n", NULL) == 0, "a huge coordinate refused");
    CHECK(r3x_mesh_load_obj(asset("none.obj")) == 0 && r3x_mesh_load_obj("") == 0, "missing file refused");
    CHECK(r3x_mesh_parse_obj("", NULL) == 0 && r3x_mesh_parse_obj(NULL, NULL) == 0, "empty text refused");
    r3x_scene_destroy(s);
}

static void test_meshes(void)
{
    int sp = r3x_mesh_sphere(1, 16, 8);
    CHECK(r3x_mesh_triangle_count(sp) == 16 * 8 * 2, "sphere %d", r3x_mesh_triangle_count(sp));
    CHECK(near(item(r3x_mesh_bounds(sp), 5), 1, 1e-6), "sphere top at 1");
    int cy = r3x_mesh_cylinder(0.5, 1, 12);
    CHECK(near(item(r3x_mesh_bounds(cy), 2), -1, 1e-6) && near(item(r3x_mesh_bounds(cy), 5), 1, 1e-6), "cylinder %s",
          cp(r3x_mesh_bounds(cy)));
    int ca = r3x_mesh_capsule(0.5, 1, 12, 6);
    CHECK(near(item(r3x_mesh_bounds(ca), 2), -1.5, 1e-6) && near(item(r3x_mesh_bounds(ca), 5), 1.5, 1e-6),
          "capsule from -1.5 to 1.5 %s", cp(r3x_mesh_bounds(ca)));
    int pl = r3x_mesh_plane(2, 3, 4, 6);
    CHECK(strcmp(r3x_mesh_bounds(pl), "-2,0,-3,2,0,3") == 0, "plane %s", cp(r3x_mesh_bounds(pl)));
    CHECK(r3x_mesh_sphere(1, 2, 8) == 0 && r3x_mesh_sphere(1, 257, 8) == 0 && r3x_mesh_sphere(0, 8, 8) == 0,
          "bad spheres refused");
    CHECK(r3x_mesh_box(NAN, 1, 1) == 0 && r3x_mesh_box(1e6, 1, 1) == 0, "bad boxes refused");
    CHECK(r3x_mesh_plane(1, 1, 0, 1) == 0 && r3x_mesh_cylinder(1, 0, 8) == 0 && r3x_mesh_capsule(1, 1, 8, 1) == 0,
          "bad shapes refused");
    /* every primitive is closed and faces out: seen from six sides, each
     * covers the centre of the picture with its front faces */
    int prims[4] = { sp, cy, ca, r3x_mesh_box(0.5, 0.5, 0.5) };
    int s = r3x_scene_create();
    int m = r3x_material_create(255, 255, 255);
    r3x_material_set_unlit(m, 1);
    int nd = r3x_node_create(s, sp);
    r3x_node_set_material(nd, m);
    const double eyes[6][3] = { { 0, 0, 6 }, { 0, 0, -6 }, { 6, 0, 0 }, { -6, 0, 0 }, { 0, 6, 0 }, { 0, -6, 0 } };
    for (int i = 0; i < 4; i++) {
        r3x_node_set_mesh(nd, prims[i]);
        for (int e = 0; e < 6; e++) {
            r3x_scene_set_camera(s, eyes[e][0], eyes[e][1], eyes[e][2], 0, 0, 0, 50);
            r3x_scene_render(s, 40, 40);
            CHECK(is_rgb(px(s, 40, 20, 20), 255, 255, 255, 0), "primitive %d from side %d", i, e);
        }
    }
    /* a mesh built from script, and from triangle text */
    int mm = r3x_mesh_create();
    CHECK(r3x_mesh_add_vertex(mm, -1, -1, 0, 0, 0, 1, 0, 1) == 1, "vertex 1");
    CHECK(r3x_mesh_add_vertex(mm, 1, -1, 0, 0, 0, 0, 1, 1) == 2, "vertex 2 (zero normal accepted)");
    CHECK(r3x_mesh_add_vertex(mm, 0, 1, 0, 0, 0, 1, 0.5, 0) == 3, "vertex 3");
    CHECK(r3x_mesh_add_vertex(mm, NAN, 0, 0, 0, 0, 1, 0, 0) == 0, "NaN vertex refused");
    CHECK(r3x_mesh_add_triangle(mm, 1, 2, 3, 2) == 1 && r3x_mesh_slot_count(mm) == 2, "triangle in slot 2");
    CHECK(r3x_mesh_add_triangle(mm, 1, 2, 4, 1) == 0 && r3x_mesh_add_triangle(mm, 0, 1, 2, 1) == 0, "bad indices refused");
    CHECK(r3x_mesh_add_triangle(mm, 1, 2, 3, 0) == 0, "slot 0 refused");
    r3x_mesh_compute_normals(mm);
    r3x_node_set_mesh(nd, mm);
    r3x_scene_set_camera(s, 0, 0, 5, 0, 0, 0, 50);
    r3x_scene_render(s, 40, 40);
    CHECK(is_rgb(px(s, 40, 20, 22), 255, 255, 255, 0), "script mesh drawn");
    int tm = r3x_mesh_from_triangles_text("-1,-1,0, 1,-1,0, 0,1,0\n\n  \n0,0,1,1,0,1,0,1,1\n");
    CHECK(r3x_mesh_triangle_count(tm) == 2, "two triangles from text %s", r3x_last_error());
    CHECK(r3x_mesh_from_triangles_text("1,2,3\n") == 0 && strstr(r3x_last_error(), "line 1"), "short line refused");
    CHECK(r3x_mesh_from_triangles_text("") == 0 && r3x_mesh_from_triangles_text(NULL) == 0, "nothing refused");
    CHECK(r3x_mesh_from_triangles_text("0,0,0,1,0,0,0,1,0\n1,2,3,4,5,6,7,8,nan\n") == 0 && strstr(r3x_last_error(), "line 2"),
          "nan refused");
    r3x_node_set_mesh(nd, tm);
    r3x_scene_render(s, 40, 40);
    CHECK(is_rgb(px(s, 40, 20, 22), 255, 255, 255, 0), "text mesh drawn");
    /* the stale mesh calls */
    r3x_mesh_destroy(tm);
    CHECK(r3x_mesh_add_vertex(tm, 0, 0, 0, 0, 1, 0, 0, 0) == 0 && r3x_mesh_vertex_count(tm) == 0 &&
          r3x_mesh_bounds(tm)[0] == 0 && r3x_mesh_slot_count(tm) == 0 && r3x_mesh_slot_material(tm, 1) == 0,
          "stale mesh harmless");
    r3x_mesh_compute_normals(tm);
    r3x_mesh_set_slot_material(tm, 1, 0);
    r3x_scene_destroy(s);
    for (int i = 0; i < 4; i++) r3x_mesh_destroy(prims[i]);
    r3x_mesh_destroy(pl);
    r3x_mesh_destroy(mm);
    r3x_material_destroy(m);
}

static double brightness(int s, int w, int x, int y) { RGB c = px(s, w, x, y); return c.r + c.g + c.b; }

static void test_lighting(void)
{
    int s = r3x_scene_create();
    r3x_scene_set_camera(s, 0, 0, 5, 0, 0, 0, 50);
    int box = r3x_mesh_box(1, 1, 0.1);
    int m = r3x_material_create(200, 200, 200);
    int nd = r3x_node_create(s, box);
    r3x_node_set_material(nd, m);
    int L = r3x_scene_light(s, 1);
    /* a light straight at the face is brighter than one at a slant */
    r3x_light_set_direction(L, 0, 0, -1);
    r3x_scene_render(s, 40, 40);
    double head = brightness(s, 40, 20, 20);
    r3x_light_set_direction(L, 0, -1, -1);
    r3x_scene_render(s, 40, 40);
    double slant = brightness(s, 40, 20, 20);
    CHECK(head > slant, "head-on %g > slant %g", head, slant);
    /* behind the face: ambient only */
    r3x_light_set_direction(L, 0, 0, 1);
    r3x_scene_render(s, 40, 40);
    CHECK(is_rgb(px(s, 40, 20, 20), 50, 50, 50, 1), "ambient only");
    r3x_light_set_direction(L, 0, 0, 0);
    CHECK(r3x_last_error()[0], "zero direction refused");
    r3x_light_set_direction(L, 0, 0, -1);
    r3x_light_set_enabled(L, 0);
    CHECK(!r3x_light_is_enabled(L), "disabled");
    r3x_scene_render(s, 40, 40);
    CHECK(is_rgb(px(s, 40, 20, 20), 50, 50, 50, 1), "disabled light gives nothing");
    r3x_light_set_enabled(L, 1);
    r3x_light_set_color(L, 255, 0, 0, 1);
    CHECK(strcmp(r3x_light_color(L), "255,0,0,1") == 0, "light colour");
    r3x_scene_render(s, 40, 40);
    RGB c = px(s, 40, 20, 20);
    CHECK(c.r > c.g + 100 && c.g == c.b, "red light %d %d %d", c.r, c.g, c.b);
    r3x_light_set_color(L, 255, 255, 255, 101);
    CHECK(r3x_last_error()[0], "intensity 101 refused");
    r3x_light_set_position(L, 0, 0, 0);
    CHECK(r3x_last_error()[0], "a directional light has no position");
    r3x_light_destroy(L);
    CHECK(r3x_scene_light_count(s) == 0 && !r3x_light_is_valid(L), "light destroyed");
    /* a point light: near the face brighter than far, and out of range dark */
    int P = r3x_light_create_point(s, 0, 0, 1, 255, 255, 255, 1, 10);
    CHECK(r3x_light_kind(P) == 2 && strcmp(r3x_light_vector(P), "0,0,1") == 0, "point light");
    r3x_scene_render(s, 40, 40);
    double close = brightness(s, 40, 20, 20);
    r3x_light_set_position(P, 0, 0, 5);
    r3x_scene_render(s, 40, 40);
    double away = brightness(s, 40, 20, 20);
    CHECK(close > away, "closer is brighter %g %g", close, away);
    r3x_light_set_position(P, 0, 0, 20);
    r3x_scene_render(s, 40, 40);
    CHECK(is_rgb(px(s, 40, 20, 20), 50, 50, 50, 1), "beyond its range");
    r3x_light_set_direction(P, 0, 0, 1);
    CHECK(r3x_last_error()[0], "a point light has no direction");
    int P2 = r3x_light_create_point(s, 0, 0, 3, 255, 255, 255, 1, 0);
    r3x_scene_render(s, 40, 40);
    CHECK(brightness(s, 40, 20, 20) > 150, "no range: inverse square");
    r3x_light_destroy(P2);
    /* highlights: a shiny material is brighter at the mirror angle */
    r3x_light_set_position(P, 0, 0, 3);
    r3x_scene_render(s, 40, 40);
    double dull = brightness(s, 40, 20, 20);
    r3x_material_set_specular(m, 1, 16);
    r3x_scene_render(s, 40, 40);
    CHECK(brightness(s, 40, 20, 20) > dull, "specular highlight");
    r3x_material_set_specular(m, 2, 16);
    CHECK(r3x_last_error()[0], "strength 2 refused");
    r3x_material_set_specular(m, 0, 16);
    /* emissive adds light of its own */
    r3x_light_set_enabled(P, 0);
    r3x_scene_set_ambient(s, 0, 0, 0);
    r3x_material_set_emissive(m, 0, 0, 100);
    r3x_scene_render(s, 40, 40);
    CHECK(is_rgb(px(s, 40, 20, 20), 0, 0, 100, 1), "emissive");
    r3x_material_set_emissive(m, 0, 0, 0);
    r3x_light_set_enabled(P, 1);
    r3x_scene_set_ambient(s, 64, 64, 64);
    /* thirty-three lights: the thirty-third refused (until ABI 3 the
     * ninth was: a scene held eight) */
    int had = r3x_scene_light_count(s);
    for (int i = had; i < 32; i++)
        CHECK(r3x_light_create_directional(s, 0, -1, 0, 10, 10, 10, 0.1) > 0, "light %d", i + 1);
    CHECK(r3x_scene_light_count(s) == 32, "32 lights");
    CHECK(r3x_light_create_directional(s, 0, -1, 0, 10, 10, 10, 0.1) == 0 && strstr(r3x_last_error(), "32 lights"),
          "the thirty-third refused: %s", r3x_last_error());
    /* back to the eight the checks below were written with */
    while (r3x_scene_light_count(s) > had + 7) r3x_light_destroy(r3x_scene_light(s, r3x_scene_light_count(s)));
    CHECK(r3x_light_create_point(0, 0, 0, 0, 1, 1, 1, 1, 0) == 0, "stale scene refused");
    CHECK(r3x_light_create_point(s, 0, 0, 0, 1, 1, 1, 1, -1) == 0, "negative range refused");
    /* flat and double-sided */
    r3x_material_set_flat(m, 1);
    CHECK(r3x_material_is_flat(m), "flat");
    r3x_scene_render(s, 40, 40);
    r3x_material_set_flat(m, 0);
    int quad = r3x_mesh_plane(1, 1, 1, 1);
    r3x_node_set_mesh(nd, quad);
    r3x_node_set_rotation(nd, -0.70710678, 0, 0, 0.70710678);  /* plane faces -z now */
    r3x_scene_render(s, 40, 40);
    CHECK(is_rgb(px(s, 40, 20, 20), 31, 33, 41, 0), "a back face is culled");
    r3x_material_set_double_sided(m, 1);
    CHECK(r3x_material_is_double_sided(m), "double-sided");
    r3x_scene_render(s, 40, 40);
    CHECK(!is_rgb(px(s, 40, 20, 20), 31, 33, 41, 0), "and drawn when double-sided");
    r3x_scene_destroy(s);
    r3x_mesh_destroy(box);
    r3x_mesh_destroy(quad);
    r3x_material_destroy(m);
}

/* A face toward the camera, no ambient light, and 32 lights: 31 from
 * behind it (each adds nothing to it) and the last straight on, so the face
 * is lit only if the 32nd light is. */
static int last_light_scene(int *box, int *mat, int *last)
{
    int s = r3x_scene_create();
    r3x_scene_set_camera(s, 0, 0, 5, 0, 0, 0, 50);
    r3x_scene_set_ambient(s, 0, 0, 0);
    r3x_scene_set_background(s, 0, 0, 0);
    r3x_light_destroy(r3x_scene_light(s, 1));
    *box = r3x_mesh_box(1, 1, 0.1);
    *mat = r3x_material_create(200, 200, 200);
    r3x_node_set_material(r3x_node_create(s, *box), *mat);
    for (int i = 0; i < 31; i++) r3x_light_create_directional(s, 0, 0, -1, 255, 255, 255, 1);
    *last = r3x_light_create_directional(s, 0, 0, -1, 255, 255, 255, 1);
    /* the 31 travel along +z, away from the face; the last toward it */
    for (int i = 1; i <= 31; i++) r3x_light_set_direction(r3x_scene_light(s, i), 0, 0, 1);
    return s;
}

static void test_many_lights(void)
{
    int box, mat, last;
    int s = last_light_scene(&box, &mat, &last);
    CHECK(r3x_scene_light_count(s) == 32 && r3x_scene_light(s, 32) == last, "32 lights, the last last");
    r3x_scene_render(s, 40, 40);
    CHECK(is_rgb(px(s, 40, 20, 20), 200, 200, 200, 1), "the processor draws the 32nd light");
    r3x_light_set_enabled(last, 0);
    r3x_scene_render(s, 40, 40);
    CHECK(is_rgb(px(s, 40, 20, 20), 0, 0, 0, 0), "and with it off, the 31 from behind add nothing");
    r3x_scene_destroy(s);
    r3x_mesh_destroy(box);
    r3x_material_destroy(mat);
}

static void test_fog_supersample_threads(void)
{
    int s = r3x_scene_create();
    r3x_scene_set_camera(s, 0, 0, 10, 0, 0, 0, 50);
    int box = r3x_mesh_box(1, 1, 1);
    int m = unlit_material(255, 255, 255);
    int nd = r3x_node_create(s, box);
    r3x_node_set_material(nd, m);
    r3x_scene_set_fog(s, 0, 0, 255, 1, 5);
    r3x_scene_render(s, 40, 40);
    CHECK(is_rgb(px(s, 40, 20, 20), 0, 0, 255, 0), "all fog beyond its end");
    r3x_scene_set_fog(s, 0, 0, 255, 8, 10);
    r3x_scene_render(s, 40, 40);
    RGB f = px(s, 40, 20, 20);
    CHECK(f.r > 100 && f.r < 200 && f.b == 255, "half fog %d %d %d", f.r, f.g, f.b);
    r3x_scene_set_fog(s, 0, 0, 0, 5, 1);
    CHECK(r3x_last_error()[0], "fog ending before it starts refused");
    r3x_scene_set_fog(s, 0, 0, 0, 0, 0);
    r3x_scene_render(s, 40, 40);
    CHECK(is_rgb(px(s, 40, 20, 20), 255, 255, 255, 0), "fog off");
    /* supersampling: the inside is the same colour, an edge pixel is a blend */
    r3x_scene_set_supersample(s, 4);
    r3x_scene_render(s, 40, 40);
    CHECK(is_rgb(px(s, 40, 20, 20), 255, 255, 255, 0), "inside unchanged");
    int blended = 0;
    for (int x = 0; x < 40; x++) {
        RGB c = px(s, 40, x, 20);
        if (c.r > 40 && c.r < 240) blended++;
    }
    CHECK(blended >= 2, "edges blended (%d)", blended);
    r3x_scene_set_supersample(s, 1);
    /* the same picture on 1 thread and on 8: byte for byte */
    int tex = r3x_texture_checker(128, 8, 250, 120, 30, 20, 60, 200);
    int lit = r3x_material_create(255, 255, 255);
    r3x_material_set_texture(lit, tex);
    r3x_material_set_specular(lit, 0.6, 24);
    int sp = r3x_mesh_sphere(1.5, 48, 24);
    r3x_node_set_mesh(nd, sp);
    r3x_node_set_material(nd, lit);
    r3x_node_set_rotation(nd, 0.2, 0.3, 0.1, 0.9);
    r3x_light_create_point(s, 2, 2, 3, 255, 240, 200, 2, 20);
    for (int i = 0; i < 30; i++) {
        int k = r3x_node_create(s, box);
        r3x_node_set_material(k, lit);
        r3x_node_set_position(k, (i % 6) - 2.5, (i / 6) - 2, -2 - i * 0.1);
        r3x_node_set_scale(k, 0.3, 0.3, 0.3);
    }
    r3x_scene_set_supersample(s, 2);
    r3x_set_thread_count(1);
    int n = r3x_scene_render(s, 320, 240);
    unsigned char *one = (unsigned char *)malloc((size_t)n);
    memcpy(one, r3x_scene_frame(s), (size_t)n);
    int same = 1;
    for (int t = 2; t <= 16; t *= 2) {
        r3x_set_thread_count(t);
        r3x_scene_render(s, 320, 240);
        if (memcmp(one, r3x_scene_frame(s), (size_t)n) != 0) { same = 0; printf("threads %d differ\n", t); }
    }
    CHECK(same, "every thread count draws the same picture");
    free(one);
    r3x_scene_destroy(s);
    r3x_mesh_destroy(box);
    r3x_mesh_destroy(sp);
    r3x_material_destroy(m);
    r3x_material_destroy(lit);
    r3x_texture_destroy(tex);
}

/* A picture begun (r3x_scene_render_begin) is the picture r3x_scene_render
 * draws, byte for byte; nothing a script does while it is drawing can reach
 * it, and nothing it reads can be freed under it. */
static void test_background(void)
{
    int s = r3x_scene_create();
    r3x_scene_set_camera(s, 0, 0, 10, 0, 0, 0, 50);
    r3x_scene_set_background(s, 10, 20, 30);
    r3x_scene_set_supersample(s, 2);
    int tex = r3x_texture_checker(128, 8, 250, 120, 30, 20, 60, 200);
    int lit = r3x_material_create(255, 255, 255);
    r3x_material_set_texture(lit, tex);
    r3x_material_set_double_sided(lit, 1);
    int sp = r3x_mesh_sphere(1.5, 48, 24);
    int box = r3x_mesh_box(1, 1, 1);
    int nd = r3x_node_create(s, sp);
    r3x_node_set_material(nd, lit);
    for (int i = 0; i < 20; i++) {
        int k = r3x_node_create(s, box);
        r3x_node_set_material(k, lit);
        r3x_node_set_position(k, (i % 5) - 2, (i / 5) - 1.5, -3);
        r3x_node_set_scale(k, 0.4, 0.4, 0.4);
    }
    CHECK(r3x_scene_is_render_ready(s) == 1, "nothing begun: ready");
    int n = r3x_scene_render(s, 320, 240);
    unsigned char *want = (unsigned char *)malloc((size_t)n);
    memcpy(want, r3x_scene_frame(s), (size_t)n);
    double wantTris = item(r3x_scene_stats(s), 1);
    int same = 1, counted = 1, lengths = 1;
    for (int t = 1; t <= 8; t *= 2) {
        r3x_set_thread_count(t);
        int got = r3x_scene_render_begin(s, 320, 240);
        if (got != n) lengths = 0;
        /* never waits, and is 0 or 1 */
        int r = r3x_scene_is_render_ready(s);
        if (r != 0 && r != 1) lengths = 0;
        const unsigned char *f = r3x_scene_frame(s);          /* waits */
        if (!f || memcmp(want, f, (size_t)n) != 0) { same = 0; printf("begun on %d threads differs\n", t); }
        if (r3x_scene_is_render_ready(s) != 1) lengths = 0;
        if (r3x_scene_frame_length(s) != n) lengths = 0;
        if (item(r3x_scene_stats(s), 1) != wantTris) counted = 0;
    }
    CHECK(same, "a picture begun is the picture drawn at once");
    CHECK(lengths, "begin returns the byte count, and the picture is ready once taken");
    CHECK(counted, "a picture begun counts its triangles");

    /* what changes after the begin belongs to the next picture */
    r3x_scene_render_begin(s, 320, 240);
    r3x_scene_set_background(s, 200, 0, 0);
    r3x_node_set_position(nd, 50, 0, 0);
    CHECK(memcmp(want, r3x_scene_frame(s), (size_t)n) == 0, "a change after the begin is not in that picture");
    r3x_scene_render_begin(s, 320, 240);
    CHECK(is_rgb(px(s, 320, 2, 2), 200, 0, 0, 0), "and is in the next");
    r3x_scene_set_background(s, 10, 20, 30);
    r3x_node_set_position(nd, 0, 0, 0);

    /* a second begin waits for the first; a render does too */
    r3x_scene_render_begin(s, 320, 240);
    r3x_scene_render_begin(s, 160, 120);
    CHECK(r3x_scene_frame_length(s) == 160 * 120 * 4, "the second begin's picture is the one kept");
    r3x_scene_render_begin(s, 160, 120);
    r3x_scene_render(s, 320, 240);
    CHECK(memcmp(want, r3x_scene_frame(s), (size_t)n) == 0, "a render after a begin draws its own picture");

    /* more triangles than the queue holds: the earlier passes are drawn in
     * the call and only the last is left to the background */
    int big = r3x_mesh_sphere(1.5, 256, 128);
    int bn = r3x_node_create(s, big);
    r3x_node_set_material(bn, lit);
    r3x_node_set_position(bn, 0, 0, 2);
    int n2 = r3x_scene_render(s, 320, 240);
    unsigned char *want2 = (unsigned char *)malloc((size_t)n2);
    memcpy(want2, r3x_scene_frame(s), (size_t)n2);
    CHECK(item(r3x_scene_stats(s), 1) > 32768, "more triangles than one queue (%d)", (int)item(r3x_scene_stats(s), 1));
    r3x_scene_render_begin(s, 320, 240);
    CHECK(memcmp(want2, r3x_scene_frame(s), (size_t)n2) == 0, "the same picture over several passes");
    free(want2);

    /* refusals, and a scene with nothing in it */
    CHECK(r3x_scene_render_begin(0, 320, 240) == 0 && r3x_last_error()[0], "begin on no scene refused");
    CHECK(r3x_scene_render_begin(s, 0, 240) == 0 && r3x_last_error()[0], "begin with no width refused");
    CHECK(r3x_scene_is_render_ready(0) == 1 && r3x_scene_is_render_ready(-5) == 1, "no scene: nothing drawing");
    int e = r3x_scene_create();
    CHECK(r3x_scene_render_begin(e, 64, 64) == 64 * 64 * 4 && r3x_scene_frame(e) != NULL, "an empty scene begun");
    r3x_scene_destroy(e);

    /* everything the threads read, destroyed while they draw: each call
     * waits, so this is safe (ASan and TSan run it) */
    r3x_scene_render_begin(s, 320, 240);
    r3x_texture_destroy(tex);
    r3x_scene_render_begin(s, 320, 240);
    r3x_material_destroy(lit);
    r3x_scene_render_begin(s, 320, 240);
    r3x_mesh_destroy(sp);
    r3x_scene_render_begin(s, 320, 240);
    r3x_set_thread_count(3);
    r3x_scene_render_begin(s, 320, 240);
    r3x_scene_destroy(s);
    CHECK(r3x_scene_is_render_ready(s) == 1 && r3x_scene_frame(s) == NULL, "a scene destroyed while drawing");
    r3x_mesh_destroy(box);
    r3x_mesh_destroy(big);
    free(want);
}

static void test_edges_and_clipping(void)
{
    /* a plane of two triangles filling part of the picture exactly: no pixel
     * along the shared diagonal is missed */
    int s = r3x_scene_create();
    r3x_scene_set_camera(s, 0, 10, 0, 0, 0, 0, 90);
    int pl = r3x_mesh_plane(5, 5, 1, 1);
    int m = unlit_material(255, 255, 255);
    int nd = r3x_node_create(s, pl);
    r3x_node_set_material(nd, m);
    r3x_scene_render(s, 64, 64);
    int holes = 0;
    for (int y = 17; y < 47; y++)
        for (int x = 17; x < 47; x++)
            if (!is_rgb(px(s, 64, x, y), 255, 255, 255, 0)) holes++;
    CHECK(holes == 0, "no gaps along the shared edge (%d)", holes);
    /* the camera inside a double-sided box: every triangle crosses or meets
     * the near plane somewhere, and the picture is full */
    int box = r3x_mesh_box(2, 2, 2);
    r3x_node_set_mesh(nd, box);
    r3x_material_set_double_sided(m, 1);
    r3x_scene_set_camera(s, 0.3, 0.2, 0.1, 5, 1, -3, 100);
    r3x_scene_render(s, 64, 64);
    int bg = 0;
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++)
            if (is_rgb(px(s, 64, x, y), 31, 33, 41, 0)) bg++;
    CHECK(bg == 0, "inside a box, every pixel is a wall (%d background)", bg);
    /* a triangle crossing the near plane and reaching far behind the eye */
    r3x_material_set_double_sided(m, 0);
    int big = r3x_mesh_from_triangles_text("-1000,-1,1000, 1000,-1,1000, 0,-1,-1000\n");
    r3x_node_set_mesh(nd, big);
    r3x_scene_set_camera(s, 0, 0, 0, 0, 0, -1, 60);
    r3x_scene_render(s, 64, 64);
    CHECK(is_rgb(px(s, 64, 32, 60), 255, 255, 255, 0) && is_rgb(px(s, 64, 32, 10), 31, 33, 41, 0),
          "a floor clipped at the near plane");
    /* coordinates far off the picture still draw only what is on it */
    r3x_node_set_scale(nd, 10000, 1, 10000);
    r3x_scene_render(s, 64, 64);
    CHECK(is_rgb(px(s, 64, 32, 60), 255, 255, 255, 0), "huge floor");
    r3x_scene_destroy(s);
    r3x_mesh_destroy(pl);
    r3x_mesh_destroy(box);
    r3x_mesh_destroy(big);
    r3x_material_destroy(m);
}

static void test_stale_handles(void)
{
    /* every getter on handle 0 and on a dead handle answers 0 or empty */
    int handles[2] = { 0, 0 };
    int s = r3x_scene_create(), mesh = r3x_mesh_box(1, 1, 1), mat = r3x_material_create(1, 2, 3);
    int tex = r3x_texture_checker(8, 2, 0, 0, 0, 1, 1, 1);
    int nd = r3x_node_create(s, mesh), L = r3x_light_create_point(s, 0, 0, 0, 1, 1, 1, 1, 0);
    r3x_node_destroy(nd); r3x_light_destroy(L); r3x_texture_destroy(tex);
    r3x_material_destroy(mat); r3x_mesh_destroy(mesh); r3x_scene_destroy(s);
    handles[1] = s;
    for (int i = 0; i < 2; i++) {
        int h = handles[i];
        CHECK(r3x_scene_background(h)[0] == 0 && r3x_scene_ambient(h)[0] == 0 && r3x_scene_camera(h)[0] == 0 &&
              r3x_scene_clip(h)[0] == 0 && r3x_scene_stats(h)[0] == 0 && r3x_scene_frame(h) == NULL &&
              r3x_scene_frame_length(h) == 0 && r3x_scene_supersample(h) == 0 && r3x_scene_node_count(h) == 0 &&
              r3x_scene_light_count(h) == 0 && r3x_scene_node_by_tag(h, 1) == 0 && r3x_scene_render(h, 4, 4) == 0,
              "stale scene");
        r3x_scene_set_fog(h, 0, 0, 0, 0, 0);
        r3x_scene_set_supersample(h, 2);
        r3x_scene_set_clip(h, 1, 2);
        r3x_scene_set_camera(h, 0, 0, 1, 0, 0, 0, 50);
        r3x_scene_set_camera_text(h, "0,0,1,0,0,0,50");
        r3x_scene_set_background(h, 0, 0, 0);
        r3x_scene_set_ambient(h, 0, 0, 0);
        CHECK(r3x_scene_pick(h, 4, 4, 1, 1) == 0 && r3x_scene_ray_cast(h, 0, 0, 0, 0, 0, 1) == 0 &&
              r3x_scene_ray(h, 4, 4, 1, 1)[0] == 0 && r3x_scene_node(h, 1) == 0 && r3x_scene_light(h, 1) == 0,
              "stale scene queries");
        CHECK(r3x_node_create(h, 0) == 0, "no node in a stale scene");
        r3x_node_set_visible(nd, 1); r3x_node_set_tag(nd, 1); r3x_node_set_scale(nd, 1, 1, 1);
        r3x_node_set_position(nd, 0, 0, 0); r3x_node_set_rotation(nd, 0, 0, 0, 1);
        r3x_node_set_transform(nd, 0, 0, 0, 0, 0, 0, 1); r3x_node_set_transform_text(nd, "0,0,0,0,0,0,1");
        r3x_node_set_mesh(nd, 0); r3x_node_set_material(nd, 0);
        CHECK(r3x_node_is_valid(nd) == 0 && r3x_node_tag(nd) == 0 && r3x_node_is_visible(nd) == 0 &&
              r3x_node_transform(nd)[0] == 0 && r3x_node_position(nd)[0] == 0 && r3x_node_rotation(nd)[0] == 0 &&
              r3x_node_scale(nd)[0] == 0 && r3x_node_scene(nd) == 0 && r3x_node_mesh(nd) == 0 &&
              r3x_node_material(nd) == 0, "stale node");
        r3x_light_set_color(L, 1, 1, 1, 1); r3x_light_set_position(L, 0, 0, 0);
        r3x_light_set_direction(L, 0, -1, 0); r3x_light_set_enabled(L, 1);
        CHECK(r3x_light_is_enabled(L) == 0 && r3x_light_kind(L) == 0 && r3x_light_color(L)[0] == 0 &&
              r3x_light_vector(L)[0] == 0, "stale light");
        r3x_material_set_color(mat, 1, 1, 1); r3x_material_set_texture(mat, 0); r3x_material_set_unlit(mat, 1);
        r3x_material_set_flat(mat, 1); r3x_material_set_cutout(mat, 1); r3x_material_set_double_sided(mat, 1);
        r3x_material_set_specular(mat, 1, 2); r3x_material_set_emissive(mat, 1, 1, 1);
        CHECK(r3x_material_color(mat)[0] == 0 && r3x_material_specular(mat)[0] == 0 && r3x_material_texture(mat) == 0 &&
              r3x_material_is_unlit(mat) == 0 && r3x_material_is_flat(mat) == 0 && r3x_material_is_cutout(mat) == 0 &&
              r3x_material_is_double_sided(mat) == 0, "stale material");
        r3x_texture_set_smooth(tex, 1); r3x_texture_set_repeat(tex, 1);
        CHECK(r3x_texture_is_smooth(tex) == 0 && r3x_texture_is_repeat(tex) == 0 && r3x_texture_height(tex) == 0,
              "stale texture");
        CHECK(r3x_mesh_triangle_count(mesh) == 0 && r3x_mesh_slot_name(mesh, 1)[0] == 0 &&
              r3x_mesh_slot_texture_name(mesh, 1)[0] == 0 && r3x_mesh_add_triangle(mesh, 1, 1, 1, 1) == 0,
              "stale mesh");
        r3x_texture_destroy(tex); r3x_material_destroy(mat); r3x_light_destroy(L);
        r3x_mesh_destroy(mesh); r3x_node_destroy(nd);
        nd = 0; L = 0; tex = 0; mat = 0; mesh = 0;
    }
    /* churn: a slot reused 3000 times never brings an old handle back */
    int first = r3x_material_create(0, 0, 0);
    r3x_material_destroy(first);
    int alive_again = 0;
    for (int i = 0; i < 3000; i++) {
        int h = r3x_material_create(0, 0, 0);
        if (r3x_material_is_valid(first)) alive_again = 1;
        r3x_material_destroy(h);
    }
    CHECK(!alive_again, "a dead handle stays dead through 3000 reuses");
}

/* The fill's sixteen variants and the culling of whole nodes
 * (2026-11-27) must draw the pictures the renderer drew before them, byte
 * for byte. A scene that reaches every variant (textured or not, lit or
 * unlit, with and without a highlight, fogged and clear, a repeating side of
 * a power of two and of another size, a cutout), drawn from cameras that
 * leave nodes behind, beside, above and below the view, at two
 * supersamplings: on x86_64 Linux the hashes are those the renderer of
 * f6c0b1a drew (other compilers and libraries round powf and the fused
 * multiplies their own way, so elsewhere they are printed, not checked).
 * Everywhere: nodes added wholly outside the view change neither the
 * picture nor the triangle count, and a node across an edge is drawn. */
static uint64_t frame_hash(int s)
{
    const unsigned char *f = r3x_scene_frame(s);
    int n = r3x_scene_frame_length(s);
    uint64_t h = 1469598103934665603ull;
    for (int i = 0; f && i < n; i++) { h ^= f[i]; h *= 1099511628211ull; }
    return h;
}

static int g_uMesh[8], g_uMat[8], g_uTex[3], g_nuMesh;

static int unchanged_scene(void)
{
    int s = r3x_scene_create();
    r3x_scene_set_background(s, 120, 170, 220);
    r3x_scene_set_ambient(s, 60, 60, 70);
    r3x_scene_set_fog(s, 150, 170, 200, 12, 40);
    r3x_light_create_point(s, 0, 3, 0, 255, 200, 120, 1.5, 9);
    r3x_light_create_point(s, 6, 2, 6, 100, 150, 255, 1.0, 0);
    int pow2 = r3x_texture_checker(64, 8, 80, 180, 80, 60, 150, 60);
    r3x_texture_set_repeat(pow2, 1); r3x_texture_set_smooth(pow2, 1);
    int odd = r3x_texture_checker(48, 6, 200, 200, 200, 120, 100, 80);
    r3x_texture_set_repeat(odd, 1); r3x_texture_set_smooth(odd, 0);
    int clamp = r3x_texture_checker(32, 4, 250, 120, 40, 40, 40, 40);
    g_uTex[0] = pow2; g_uTex[1] = odd; g_uTex[2] = clamp;
    int *mats = g_uMat;
    mats[0] = r3x_material_create(255, 255, 255); r3x_material_set_texture(mats[0], pow2);
    mats[1] = r3x_material_create(230, 80, 50); r3x_material_set_specular(mats[1], 0.6, 24);
    mats[2] = r3x_material_create(50, 120, 230);
    mats[3] = r3x_material_create(255, 255, 255); r3x_material_set_texture(mats[3], odd);
    r3x_material_set_specular(mats[3], 0.3, 12);
    mats[4] = r3x_material_create(250, 220, 80); r3x_material_set_emissive(mats[4], 120, 100, 20);
    mats[5] = r3x_material_create(255, 255, 255); r3x_material_set_texture(mats[5], clamp);
    r3x_material_set_unlit(mats[5], 1);
    mats[6] = r3x_material_create(255, 255, 255); r3x_material_set_texture(mats[6], pow2);
    r3x_material_set_cutout(mats[6], 1); r3x_material_set_double_sided(mats[6], 1);
    mats[7] = r3x_material_create(150, 150, 150); r3x_material_set_flat(mats[7], 1);
    r3x_material_set_unlit(mats[2], 0);
    g_uMesh[0] = r3x_mesh_plane(30, 30, 15, 15);
    int ground = r3x_node_create(s, g_uMesh[0]);
    r3x_node_set_material(ground, mats[0]);
    g_uMesh[1] = r3x_mesh_box(0.5, 0.5, 0.5); g_uMesh[2] = r3x_mesh_sphere(0.6, 12, 8);
    g_uMesh[3] = r3x_mesh_cylinder(0.4, 0.8, 10);
    g_nuMesh = 4;
    const int *meshes = g_uMesh + 1;
    uint32_t seed = 4242;
    for (int i = 0; i < 90; i++) {
        seed = seed * 1664525u + 1013904223u; int mi = (int)((seed >> 8) % 3);
        seed = seed * 1664525u + 1013904223u; double x = (seed >> 8) % 6000 / 100.0 - 30;
        seed = seed * 1664525u + 1013904223u; double z = (seed >> 8) % 6000 / 100.0 - 30;
        seed = seed * 1664525u + 1013904223u; double y = (seed >> 8) % 400 / 100.0;
        seed = seed * 1664525u + 1013904223u; int mat = (int)((seed >> 8) % 9);
        int nd = r3x_node_create(s, meshes[mi]);
        r3x_node_set_position(nd, x, y, z);
        r3x_node_set_rotation(nd, 0, 0.38268343, 0, 0.92387953);
        r3x_node_set_scale(nd, 1 + (i % 3) * 0.5, 1 + (i % 2), 1 + (i % 4) * 0.25);
        if (mat < 8) r3x_node_set_material(nd, mats[mat]);
    }
    /* mirrored, so the winding turns over */
    int mir = r3x_node_create(s, meshes[1]);
    r3x_node_set_position(mir, 1, 1, 2);
    r3x_node_set_scale(mir, -1, 1, 1);
    r3x_node_set_material(mir, mats[1]);
    return s;
}

static void test_unchanged_pictures(void)
{
    static const double cams[5][6] = {
        { 0, 2, 10, 0, 1, 0 }, { 15, 8, 15, 0, 0, 0 }, { -5, 1.2, 3, 12, 1, 3 },
        { 0, 25, 0.5, 0, 0, 0 }, { 3, 0.4, 3, -20, 2, -25 } };
    /* the hashes from the renderer of f6c0b1a (before 2026-11-27), at
     * 160 x 96, supersampling 1 then 2 */
    static const uint64_t k_before[2][5] = {
        { 0x08097b4a7ed02f93ull, 0x3ad63f6d21b72714ull, 0xc2157a2e1a1aed8eull, 0x4e59f36f23abd380ull, 0x117380d17b5480ceull },
        { 0x50a934f41c80aeafull, 0xee56231439fc733full, 0xfa11a9d70c654299ull, 0x22612c4661e7a392ull, 0x9b53a01244d35f23ull } };
    int s = unchanged_scene();
    uint64_t got[2][5];
    int tris[2][5];
    for (int ss = 1; ss <= 2; ss++) {
        r3x_scene_set_supersample(s, ss);
        for (int c = 0; c < 5; c++) {
            r3x_scene_set_camera(s, cams[c][0], cams[c][1], cams[c][2], cams[c][3], cams[c][4], cams[c][5], 55);
            CHECK(r3x_scene_render(s, 160, 96) == 160 * 96 * 4, "unchanged: drawn");
            got[ss - 1][c] = frame_hash(s);
            tris[ss - 1][c] = (int)item(r3x_scene_stats(s), 1);
        }
    }
#if defined(__linux__) && defined(__x86_64__) && defined(__GNUC__)
    for (int ss = 0; ss < 2; ss++)
        for (int c = 0; c < 5; c++)
            CHECK(got[ss][c] == k_before[ss][c], "unchanged: supersampling %d camera %d hash %016llx, before %016llx",
                  ss + 1, c, (unsigned long long)got[ss][c], (unsigned long long)k_before[ss][c]);
#else
    for (int ss = 0; ss < 2; ss++)
        for (int c = 0; c < 5; c++)
            printf("unchanged: supersampling %d camera %d hash %016llx (checked on x86_64 Linux only)\n",
                   ss + 1, c, (unsigned long long)got[ss][c]);
#endif
    /* five lamps of short range among the nodes (2026-11-27: a node beyond
     * a lamp's range is lit without it, so it must come out the same): the
     * hashes from the same renderer of f6c0b1a, supersampling 1 (camera 2
     * sees no lamp light, so its hash is the one without them) */
    static const uint64_t k_lamps[5] = {
        0x76f13b52fb3b3184ull, 0xe65872a34029a290ull, 0xc2157a2e1a1aed8eull, 0xe4a0d1efaface421ull, 0x42d8a47633f69e67ull };
    static const double lamps[5][4] = {
        { -3, 1, -2, 2.5 }, { 4, 0.5, 1, 3.5 }, { 1, 2.5, -8, 5 }, { -9, 1, 4, 4 }, { 8, 3, -14, 6 } };
    int lampH[5];
    for (int i = 0; i < 5; i++)
        lampH[i] = r3x_light_create_point(s, lamps[i][0], lamps[i][1], lamps[i][2], 255, 230, 160, 2.0, lamps[i][3]);
    r3x_scene_set_supersample(s, 1);
    for (int c = 0; c < 5; c++) {
        r3x_scene_set_camera(s, cams[c][0], cams[c][1], cams[c][2], cams[c][3], cams[c][4], cams[c][5], 55);
        r3x_scene_render(s, 160, 96);
        uint64_t h = frame_hash(s);
#if defined(__linux__) && defined(__x86_64__) && defined(__GNUC__)
        CHECK(h == k_lamps[c], "unchanged: with lamps, camera %d hash %016llx, before %016llx",
              c, (unsigned long long)h, (unsigned long long)k_lamps[c]);
#else
        printf("unchanged: with lamps, camera %d hash %016llx (checked on x86_64 Linux only)\n", c, (unsigned long long)h);
#endif
    }
    for (int i = 0; i < 5; i++) r3x_light_destroy(lampH[i]);
    /* nodes wholly outside the view: behind the eye, beside, above and
     * below the picture, and behind the near plane */
    r3x_scene_set_supersample(s, 1);
    r3x_scene_set_camera(s, cams[0][0], cams[0][1], cams[0][2], cams[0][3], cams[0][4], cams[0][5], 55);
    r3x_scene_render(s, 160, 96);
    uint64_t was = frame_hash(s);
    int wasTris = (int)item(r3x_scene_stats(s), 1);
    int big = r3x_mesh_sphere(2, 16, 12), tiny = r3x_mesh_box(0.01, 0.01, 0.01);
    g_uMesh[g_nuMesh++] = big; g_uMesh[g_nuMesh++] = tiny;
    static const double away[6][3] = { { 0, 2, 20 }, { -40, 2, -10 }, { 40, 2, -10 }, { 0, 40, -10 }, { 0, -40, -10 }, { 0, 2, 10.02 } };
    int added[6];
    for (int i = 0; i < 6; i++) {
        added[i] = r3x_node_create(s, i == 5 ? tiny : big);
        r3x_node_set_position(added[i], away[i][0], away[i][1], away[i][2]);
    }
    r3x_scene_render(s, 160, 96);
    CHECK(frame_hash(s) == was, "unchanged: nodes outside the view change no pixel");
    CHECK((int)item(r3x_scene_stats(s), 1) == wasTris, "unchanged: and no triangle count (%d, was %d)",
          (int)item(r3x_scene_stats(s), 1), wasTris);
    /* one across the left edge is drawn */
    int across = r3x_node_create(s, big);
    r3x_node_set_position(across, -9.5, 1, -6);
    r3x_scene_render(s, 160, 96);
    CHECK(frame_hash(s) != was && (int)item(r3x_scene_stats(s), 1) > wasTris, "unchanged: a node across the edge is drawn");
    /* and one scaled up from outside the view into it */
    r3x_node_destroy(across);
    r3x_node_set_scale(added[1], 18, 18, 18);
    r3x_scene_render(s, 160, 96);
    CHECK(frame_hash(s) != was, "unchanged: a node scaled into the view is drawn");
    (void)tris;
    r3x_scene_destroy(s);
    for (int i = 0; i < g_nuMesh; i++) r3x_mesh_destroy(g_uMesh[i]);
    for (int i = 0; i < 8; i++) r3x_material_destroy(g_uMat[i]);
    for (int i = 0; i < 3; i++) r3x_texture_destroy(g_uTex[i]);
}

/* ================================================================== */
/* The GPU renderer (render3d_gpu.c). Its settings are checked         */
/* everywhere; its pictures where a GPU can be had: a graphics card, or */
/* a processor standing in for one (Mesa's llvmpipe on the Linux lanes, */
/* which RENDER3DXT_REQUIRE_GPU=1 makes a failure to be without).       */
/* ================================================================== */
static int lum(RGB c) { return c.r * 3 + c.g * 6 + c.b; }

static unsigned char *frame_copy(int s, int w, int h)
{
    const unsigned char *f = r3x_scene_frame(s);
    unsigned char *c = (unsigned char *)malloc((size_t)w * h * 4);
    if (c && f) memcpy(c, f, (size_t)w * h * 4);
    else if (c) memset(c, 0, (size_t)w * h * 4);
    return c;
}

/* mean channel difference, and the share of pixels off by more than tol */
static void frame_diff(const unsigned char *a, const unsigned char *b, int w, int h, int tol,
                       double *mean, double *share)
{
    double sum = 0;
    long off = 0;
    for (long i = 0; i < (long)w * h; i++) {
        int m = 0;
        for (int c = 1; c < 4; c++) {
            int d = abs(a[i * 4 + c] - b[i * 4 + c]);
            sum += d;
            if (d > m) m = d;
        }
        if (m > tol) off++;
    }
    *mean = sum / ((double)w * h * 3);
    *share = (double)off / ((double)w * h);
}

/* THE SKY (ABI 4). A picture of 8 x 4 texels, each its own colour, so a
 * pixel says which texel it looked at: texel (i, j) is sky_r(i), sky_g(j),
 * sky_b(i). Column i covers 45 degrees of bearing, 0 at straight behind
 * (+z) and going round by -x, -z and +x; row j covers 45 degrees from
 * straight up. */
#define SKY_W 8
#define SKY_H 4
static int sky_r(int i) { return 10 + 30 * i; }
static int sky_g(int j) { return 15 + 60 * j; }
static int sky_b(int i) { return 200 - 20 * i; }
static int sky_texture(int smooth)
{
    unsigned char id[SKY_W * SKY_H * 4];
    for (int j = 0; j < SKY_H; j++)
        for (int i = 0; i < SKY_W; i++) {
            unsigned char *p = id + (j * SKY_W + i) * 4;
            p[0] = 0; p[1] = (unsigned char)sky_r(i); p[2] = (unsigned char)sky_g(j); p[3] = (unsigned char)sky_b(i);
        }
    int t = r3x_texture_from_image_data(id, sizeof id, SKY_W, SKY_H);
    r3x_texture_set_smooth(t, smooth);
    return t;
}
static int is_sky(RGB c, int i, int j, int tol) { return is_rgb(c, sky_r(i), sky_g(j), sky_b(i), tol); }

/* the camera at the origin, looking along a bearing (degrees from -z
 * toward +x) and a height over the horizon */
static void sky_look(int s, double bearing, double height, double fov)
{
    const double k = 3.14159265358979323846 / 180.0;
    r3x_scene_set_camera(s, 0, 0, 0, sin(bearing * k) * cos(height * k), sin(height * k),
                         -cos(bearing * k) * cos(height * k), fov);
}

/* The texel a pixel of a w x h picture should show, worked out for that
 * pixel alone (no grid, no fixed point): what sky_rows carries across its
 * cells is held to this. */
static void sky_expect(double bearing, double height, double fov, double turn, int w, int h, int x, int y, int *ti, int *tj)
{
    const double pi = 3.14159265358979323846, k = pi / 180.0;
    double f[3] = { sin(bearing * k) * cos(height * k), sin(height * k), -cos(bearing * k) * cos(height * k) };
    /* the camera's right is f x up, and its up is +y unless it looks
     * nearly straight up or down, when it is -z (the shim's cam_frame) */
    double up[3] = { 0, 1, 0 };
    if (fabs(f[1]) > 0.999) { up[1] = 0; up[2] = -1; }
    double r[3] = { f[1] * up[2] - f[2] * up[1], f[2] * up[0] - f[0] * up[2], f[0] * up[1] - f[1] * up[0] };
    double rl = sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]);
    r[0] /= rl; r[1] /= rl; r[2] /= rl;
    double u[3] = { r[1] * f[2] - r[2] * f[1], r[2] * f[0] - r[0] * f[2], r[0] * f[1] - r[1] * f[0] };
    double t = tan(fov * k / 2), nx = (x + 0.5) / w * 2 - 1, ny = 1 - (y + 0.5) / h * 2;
    double d[3];
    for (int a = 0; a < 3; a++) d[a] = f[a] + r[a] * nx * t * w / h + u[a] * ny * t;
    double l = sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    double uu = 0.5 + atan2(d[0], -d[2]) / (2 * pi) - turn / 360.0, vv = acos(d[1] / l) / pi;
    uu -= floor(uu);
    *ti = (int)(uu * SKY_W) % SKY_W;
    *tj = (int)(vv * SKY_H);
    if (*tj > SKY_H - 1) *tj = SKY_H - 1;
}

/* how many pixels of the scene's w x h picture are not the texel worked
 * out for them */
static int sky_wrong(int s, double bearing, double height, double fov, double turn, int w, int h)
{
    int wrong = 0;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            int i, j;
            sky_expect(bearing, height, fov, turn, w, h, x, y, &i, &j);
            if (!is_sky(px(s, w, x, y), i, j, 0)) wrong++;
        }
    return wrong;
}

static void test_sky(void)
{
    const int W = 160, H = 120;
    int s = r3x_scene_create();
    int sky = sky_texture(0);
    r3x_scene_set_background(s, 1, 2, 3);
    CHECK(r3x_scene_sky(s)[0] == 0, "a scene starts with no sky: %s", cp(r3x_scene_sky(s)));
    r3x_scene_set_sky(s, sky, 0, 255, 255, 255);
    CHECK(r3x_last_error()[0] == 0, "a sky is taken: %s", r3x_last_error());
    const char *t = cp(r3x_scene_sky(s));
    CHECK(item(t, 1) == sky && item(t, 2) == 0 && item(t, 3) == 255 && item(t, 4) == 255 && item(t, 5) == 255, "the sky reads back: %s", t);

    /* the four ways and up and down, the middle of the picture in the middle of a texel */
    static const struct { double bearing, height; int i, j; const char *what; } look[] = {
        { 22.5, 22.5, 4, 1, "ahead (-z) and to the right of it, up" },
        { 112.5, 22.5, 6, 1, "to +x and round from it, up" },
        { 202.5, 22.5, 0, 1, "behind (+z) and round from it, up" },
        { -67.5, 22.5, 2, 1, "to -x and round from it, up" },
        { 22.5, -22.5, 4, 2, "ahead, under the horizon" },
        { 22.5, 67.5, 4, 0, "ahead, high up" },
        { 22.5, -67.5, 4, 3, "ahead, far down" },
    };
    for (size_t k = 0; k < sizeof look / sizeof look[0]; k++) {
        sky_look(s, look[k].bearing, look[k].height, 30);
        r3x_scene_render(s, W, H);
        RGB c = px(s, W, W / 2, H / 2);
        CHECK(is_sky(c, look[k].i, look[k].j, 0), "looking %s the sky's texel %d,%d is seen: %d %d %d",
              look[k].what, look[k].i, look[k].j, c.r, c.g, c.b);
        CHECK(is_sky(px(s, W, 0, 0), look[k].i, look[k].j, 0) || !is_rgb(px(s, W, 0, 0), 1, 2, 3, 0),
              "and no pixel is the background's");
    }
    /* every pixel against the texel worked out for it alone: the cells'
     * straight lines stay within a texel but along the texels' edges */
    static const double views[][3] = { { 22.5, 22.5, 50 }, { 100, 5, 70 }, { 185, -12, 40 }, { -30, 40, 90 },
                                       { 0, 0, 62 }, { 180, 0, 62 }, { 77, 88, 60 }, { 0, -89.9, 60 }, { 140, 65, 100 } };
    for (size_t k = 0; k < sizeof views / sizeof views[0]; k++) {
        sky_look(s, views[k][0], views[k][1], views[k][2]);
        r3x_scene_render(s, W, H);
        int wrong = sky_wrong(s, views[k][0], views[k][1], views[k][2], 0, W, H);
        CHECK(wrong * 100 < W * H, "the sky at bearing %g, height %g: %d of %d pixels are not their texel",
              views[k][0], views[k][1], wrong, W * H);
    }
    /* where the picture's two ends meet: behind, the last column is to
     * the left of the seam and the first to the right of it */
    sky_look(s, 180, 22.5, 50);
    r3x_scene_render(s, W, H);
    CHECK(is_sky(px(s, W, W / 8, H / 2), 7, 1, 0) && is_sky(px(s, W, W - W / 8, H / 2), 0, 1, 0),
          "the picture's two ends meet behind: %d and %d", px(s, W, W / 8, H / 2).r, px(s, W, W - W / 8, H / 2).r);
    /* straight up, where all the columns come together: the top row, whichever column */
    r3x_scene_set_camera(s, 0, 0, 0, 0, 1, 0, 40);
    r3x_scene_render(s, W, H);
    CHECK(px(s, W, W / 2, H / 2).g == sky_g(0) && px(s, W, 3, 3).g == sky_g(0), "straight up is the picture's top row");
    r3x_scene_set_camera(s, 0, 0, 0, 0, -1, 0, 40);
    r3x_scene_render(s, W, H);
    CHECK(px(s, W, W / 2, H / 2).g == sky_g(3) && px(s, W, W - 3, 3).g == sky_g(3), "and straight down its bottom row");

    /* against the scene's own projection: a far box at a bearing is in the
     * middle of the picture, and the sky's texel of that bearing round it */
    int box = r3x_mesh_box(1, 1, 1);
    int white = unlit_material(255, 255, 255);
    int nd = r3x_node_create(s, box);
    r3x_node_set_material(nd, white);
    {
        const double k = 3.14159265358979323846 / 180.0;
        r3x_node_set_position(nd, 40 * sin(112.5 * k) * cos(22.5 * k), 40 * sin(22.5 * k), -40 * cos(112.5 * k) * cos(22.5 * k));
    }
    sky_look(s, 112.5, 22.5, 50);
    r3x_scene_render(s, W, H);
    CHECK(is_rgb(px(s, W, W / 2, H / 2), 255, 255, 255, 0), "the box is drawn over the sky");
    CHECK(is_sky(px(s, W, W / 2 + 10, H / 2), 6, 1, 0) && is_sky(px(s, W, W / 2, H / 2 + 10), 6, 1, 0),
          "the sky round it is the sky of its bearing");
    /* 20 degrees to its right is further round: column 7; to its left, column 5 */
    CHECK(is_sky(px(s, W, W - 4, H / 2), 7, 1, 0) && is_sky(px(s, W, 3, H / 2), 5, 1, 0),
          "and the sky goes round the way the scene does: %d and %d", px(s, W, W - 4, H / 2).r, px(s, W, 3, H / 2).r);
    /* above the box is higher in the sky's picture */
    sky_look(s, 112.5, 35, 50);
    r3x_scene_render(s, W, H);
    CHECK(is_sky(px(s, W, W / 2, 2), 6, 0, 0) && is_sky(px(s, W, W / 2, H - 3), 6, 1, 0), "and up is up");
    r3x_node_set_visible(nd, 0);

    /* turned: what was ahead is a quarter round to the right */
    r3x_scene_set_sky(s, sky, 90, 255, 255, 255);
    sky_look(s, 112.5, 22.5, 30);
    r3x_scene_render(s, W, H);
    CHECK(is_sky(px(s, W, W / 2, H / 2), 4, 1, 0), "a turn of 90 puts what was ahead toward +x: %d", px(s, W, W / 2, H / 2).r);
    CHECK(sky_wrong(s, 112.5, 22.5, 30, 90, W, H) * 100 < W * H, "and every pixel with it");
    r3x_scene_set_sky(s, sky, -90, 255, 255, 255);
    CHECK(item(cp(r3x_scene_sky(s)), 2) == 270, "a turn is kept as 0 to 360: %s", cp(r3x_scene_sky(s)));
    r3x_scene_set_sky(s, sky, 360 + 45, 255, 255, 255);
    CHECK(near(item(cp(r3x_scene_sky(s)), 2), 45, 1e-9), "and more than a whole turn is what is left of it");
    /* tinted */
    r3x_scene_set_sky(s, sky, 0, 128, 255, 0);
    sky_look(s, 22.5, 22.5, 30);
    r3x_scene_render(s, W, H);
    {
        RGB c = px(s, W, W / 2, H / 2);
        CHECK(abs(c.r - sky_r(4) * 128 / 255) <= 2 && abs(c.g - sky_g(1)) <= 1 && c.b == 0, "a tint multiplies: %d %d %d", c.r, c.g, c.b);
    }
    r3x_scene_set_sky(s, sky, 0, 255, 255, 255);

    /* smooth: the middle of a texel is still that texel, and between two
     * texels is between their colours */
    r3x_texture_set_smooth(sky, 1);
    sky_look(s, 22.5, 22.5, 30);
    r3x_scene_render(s, W, H);
    CHECK(is_sky(px(s, W, W / 2, H / 2), 4, 1, 3), "a smooth sky's texel from its middle");
    sky_look(s, 45, 22.5, 30);
    r3x_scene_render(s, W, H);
    {
        RGB c = px(s, W, W / 2, H / 2);
        CHECK(c.r > sky_r(4) + 8 && c.r < sky_r(5) - 8 && abs(c.g - sky_g(1)) <= 3, "and between two is between them: %d %d %d", c.r, c.g, c.b);
    }
    sky_look(s, 180, 22.5, 30);
    r3x_scene_render(s, W, H);
    {
        /* across the seam it blends the last column with the first, not with anything else */
        RGB c = px(s, W, W / 2, H / 2);
        CHECK(c.r > sky_r(0) + 20 && c.r < sky_r(7) - 20 && c.b > sky_b(7) + 20 && c.b < sky_b(0) - 20,
              "the seam blends the picture's two ends: %d %d %d", c.r, c.g, c.b);
    }
    r3x_texture_set_smooth(sky, 0);

    /* the same picture on 1 thread and on 8, supersampled, and begun */
    r3x_node_set_visible(nd, 1);
    r3x_node_set_position(nd, 0.3, 0.2, -3);
    sky_look(s, 10, 12, 70);
    r3x_scene_set_supersample(s, 2);
    r3x_set_thread_count(1);
    int n = r3x_scene_render(s, 320, 240);
    unsigned char *one = (unsigned char *)malloc((size_t)n);
    memcpy(one, r3x_scene_frame(s), (size_t)n);
    int same = 1;
    for (int th = 2; th <= 16; th *= 2) {
        r3x_set_thread_count(th);
        r3x_scene_render(s, 320, 240);
        if (memcmp(one, r3x_scene_frame(s), (size_t)n) != 0) { same = 0; printf("sky: threads %d differ\n", th); }
    }
    CHECK(same, "every thread count draws the same sky");
    r3x_scene_render_begin(s, 320, 240);
    CHECK(r3x_scene_frame(s) && memcmp(one, r3x_scene_frame(s), (size_t)n) == 0, "a begun picture has the same sky");
    free(one);
    r3x_scene_set_supersample(s, 1);
    r3x_set_thread_count(0);

    /* refused, and the sky as it was */
    r3x_scene_set_sky(s, sky, 45, 10, 20, 30);
    char was[96];
    snprintf(was, sizeof was, "%s", r3x_scene_sky(s));
    r3x_scene_set_sky(s, sky + 99999, 0, 255, 255, 255);
    CHECK(r3x_last_error()[0] && strcmp(was, r3x_scene_sky(s)) == 0, "a texture that is none is refused");
    r3x_scene_set_sky(s, sky, 0, 256, 0, 0);
    CHECK(r3x_last_error()[0] && strcmp(was, r3x_scene_sky(s)) == 0, "a tint past 255 is refused");
    r3x_scene_set_sky(s, sky, 0, 0, -1, 0);
    CHECK(r3x_last_error()[0] && strcmp(was, r3x_scene_sky(s)) == 0, "a tint under 0 is refused");
    r3x_scene_set_sky(s, sky, NAN, 255, 255, 255);
    CHECK(r3x_last_error()[0] && strcmp(was, r3x_scene_sky(s)) == 0, "a turn that is no number is refused: %s", cp(r3x_scene_sky(s)));
    r3x_scene_set_sky(0, sky, 0, 255, 255, 255);
    CHECK(r3x_last_error()[0] && r3x_scene_sky(0)[0] == 0, "a scene that is none is refused");
    /* taken away: the background colour again */
    r3x_node_set_visible(nd, 0);
    r3x_scene_set_sky(s, 0, 0, 255, 255, 255);
    CHECK(r3x_last_error()[0] == 0 && r3x_scene_sky(s)[0] == 0, "a texture of 0 takes the sky away");
    r3x_scene_render(s, W, H);
    CHECK(is_rgb(px(s, W, W / 2, H / 2), 1, 2, 3, 0) && is_rgb(px(s, W, 0, 0), 1, 2, 3, 0), "and the background colour shows");
    /* a sky whose texture is destroyed is no sky, and nothing is read from it */
    r3x_scene_set_sky(s, sky, 0, 255, 255, 255);
    r3x_scene_render(s, W, H);
    CHECK(!is_rgb(px(s, W, 0, 0), 1, 2, 3, 0), "the sky is back");
    r3x_texture_destroy(sky);
    CHECK(r3x_scene_sky(s)[0] == 0, "a destroyed texture's sky reads as none");
    r3x_scene_render(s, W, H);
    CHECK(is_rgb(px(s, W, W / 2, H / 2), 1, 2, 3, 0), "and the background colour shows for it");
    r3x_scene_destroy(s);
    r3x_mesh_destroy(box);
    r3x_material_destroy(white);
}

/* The sky on the GPU: the processor's, within what two samplers differ by. */
static void test_gpu_sky(void)
{
    if (!r3x_gpu_is_available()) {
        printf("gpu: the sky not checked (no GPU here)\n");
        return;
    }
    const int W = 160, H = 120;
    int s = r3x_scene_create();
    r3x_scene_set_background(s, 1, 2, 3);
    int box = r3x_mesh_box(1, 1, 1);
    int white = unlit_material(255, 255, 255);
    int nd = r3x_node_create(s, box);
    r3x_node_set_material(nd, white);
    r3x_node_set_position(nd, 0.4, 0.3, -4);
    for (int smooth = 0; smooth <= 1; smooth++) {
        int sky = sky_texture(smooth);
        r3x_scene_set_sky(s, sky, 30, 255, 200, 128);
        static const double views[][3] = { { 10, 12, 62 }, { 185, -12, 40 }, { -100, 40, 90 }, { 77, 80, 60 } };
        for (size_t k = 0; k < sizeof views / sizeof views[0]; k++) {
            sky_look(s, views[k][0], views[k][1], views[k][2]);
            r3x_node_set_visible(nd, k == 0);
            r3x_scene_set_renderer(s, "cpu");
            r3x_scene_render(s, W, H);
            unsigned char *cpu = frame_copy(s, W, H);
            r3x_scene_set_renderer(s, "gpu");
            CHECK(r3x_scene_render(s, W, H) == W * H * 4 && r3x_last_error()[0] == 0, "the GPU draws a sky: %s", r3x_last_error());
            CHECK(strcmp(r3x_scene_renderer(s), "gpu") == 0, "and is still in use: %s", cp(r3x_gpu_info()));
            double mean, share;
            frame_diff(cpu, r3x_scene_frame(s), W, H, 24, &mean, &share);
            /* a sharp sky differs along its texels' edges, a pixel wide */
            CHECK(mean < 1.5 && share < 0.03, "the GPU's %s sky is the processor's at bearing %g (mean %.2f, %.2f%% off)",
                  smooth ? "smooth" : "sharp", views[k][0], mean, share * 100);
            int zero = 1;
            for (long i = 0; i < (long)W * H; i++) if (r3x_scene_frame(s)[i * 4] != 0) { zero = 0; break; }
            CHECK(zero, "every pixel's first byte is still 0");
            free(cpu);
        }
        /* bloom on: the sky gives off nothing, so the picture is the one without */
        sky_look(s, 10, 12, 62);
        r3x_node_set_visible(nd, 0);
        r3x_scene_render(s, W, H);
        unsigned char *plain = frame_copy(s, W, H);
        r3x_scene_set_bloom(s, 2.5, 1, 0.2);
        r3x_scene_render(s, W, H);
        CHECK(memcmp(plain, r3x_scene_frame(s), (size_t)W * H * 4) == 0, "a sky gives off no bloom");
        r3x_scene_set_bloom(s, 0, 1, 0.1);
        free(plain);
        /* supersampled, as multisampling: a sky has no edges to move */
        r3x_scene_set_supersample(s, 2);
        CHECK(r3x_scene_render(s, W, H) == W * H * 4 && r3x_last_error()[0] == 0, "a multisampled sky: %s", r3x_last_error());
        r3x_scene_set_supersample(s, 1);
        /* its texture destroyed: the background colour, and the GPU still in use */
        r3x_texture_destroy(sky);
        r3x_scene_render(s, W, H);
        CHECK(is_rgb(px(s, W, 2, 2), 1, 2, 3, 1) && strcmp(r3x_scene_renderer(s), "gpu") == 0,
              "a destroyed sky is the background colour on the GPU too");
    }
    r3x_scene_destroy(s);
    r3x_mesh_destroy(box);
    r3x_material_destroy(white);
}

static void test_gpu_settings(void)
{
    int s = r3x_scene_create();
    CHECK(strcmp(r3x_scene_renderer(s), "cpu") == 0, "a scene starts on the processor: %s", cp(r3x_scene_renderer(s)));
    r3x_scene_set_renderer(s, "vulkan");
    CHECK(strstr(r3x_last_error(), "cpu, gpu or auto") != NULL, "an unknown renderer refused: %s", r3x_last_error());
    r3x_scene_set_renderer(s, "");
    CHECK(r3x_last_error()[0] != 0, "an empty renderer refused");
    r3x_scene_set_renderer(s, NULL);
    CHECK(r3x_last_error()[0] != 0, "no renderer refused");
    r3x_scene_set_renderer(s, "cpu-and-more");
    CHECK(r3x_last_error()[0] != 0, "a long renderer name refused");
    CHECK(strcmp(r3x_scene_renderer(s), "cpu") == 0, "still the processor after refusals");
    r3x_scene_set_renderer(0, "gpu");
    CHECK(strstr(r3x_last_error(), "not alive") != NULL, "a stale scene refused");
    CHECK(r3x_scene_renderer(0)[0] == 0, "a stale scene has no renderer");
    r3x_scene_set_renderer(s, "CPU");
    CHECK(r3x_last_error()[0] == 0, "case does not matter");

    CHECK(near(r3x_scene_shadow_distance(s), 50, 1e-9), "shadow distance starts at 50");
    r3x_scene_set_shadow_distance(s, 0.5);
    CHECK(r3x_last_error()[0] != 0, "a shadow distance under 1 refused");
    r3x_scene_set_shadow_distance(s, NAN);
    CHECK(r3x_last_error()[0] != 0, "a shadow distance that is not a number refused");
    r3x_scene_set_shadow_distance(s, 200000);
    CHECK(r3x_last_error()[0] != 0, "a shadow distance over 100000 refused");
    r3x_scene_set_shadow_distance(s, 12.5);
    CHECK(near(r3x_scene_shadow_distance(s), 12.5, 1e-9), "shadow distance set");
    r3x_scene_set_shadow_distance(0, 10);
    CHECK(r3x_last_error()[0] != 0, "a stale scene's shadow distance refused");
    CHECK(r3x_scene_shadow_distance(0) == 0, "a stale scene has no shadow distance");

    CHECK(strcmp(cp(r3x_scene_bloom(s)), "0,1,0.1") == 0, "bloom starts off: %s", g_copy);
    r3x_scene_set_bloom(s, -0.5, 1, 0.1);
    CHECK(strstr(r3x_last_error(), "strength") != NULL, "a negative bloom strength refused: %s", r3x_last_error());
    r3x_scene_set_bloom(s, 4.5, 1, 0.1);
    CHECK(r3x_last_error()[0] != 0, "a bloom strength over 4 refused");
    r3x_scene_set_bloom(s, NAN, 1, 0.1);
    CHECK(r3x_last_error()[0] != 0, "a bloom strength that is not a number refused");
    r3x_scene_set_bloom(s, 1, -0.1, 0.1);
    CHECK(strstr(r3x_last_error(), "threshold") != NULL, "a negative bloom threshold refused: %s", r3x_last_error());
    r3x_scene_set_bloom(s, 1, 4.5, 0.1);
    CHECK(r3x_last_error()[0] != 0, "a bloom threshold over 4 refused");
    r3x_scene_set_bloom(s, 1, INFINITY, 0.1);
    CHECK(r3x_last_error()[0] != 0, "an endless bloom threshold refused");
    r3x_scene_set_bloom(s, 1, 1, 0.005);
    CHECK(strstr(r3x_last_error(), "spread") != NULL, "a bloom spread under 0.01 refused: %s", r3x_last_error());
    r3x_scene_set_bloom(s, 1, 1, 0.6);
    CHECK(r3x_last_error()[0] != 0, "a bloom spread over 0.5 refused");
    r3x_scene_set_bloom(s, 1, 1, NAN);
    CHECK(r3x_last_error()[0] != 0, "a bloom spread that is not a number refused");
    CHECK(strcmp(cp(r3x_scene_bloom(s)), "0,1,0.1") == 0, "and still off after refusals: %s", g_copy);
    r3x_scene_set_bloom(s, 1.5, 0.75, 0.2);
    CHECK(r3x_last_error()[0] == 0, "bloom set");
    CHECK(strcmp(cp(r3x_scene_bloom(s)), "1.5,0.75,0.2") == 0, "bloom read back: %s", g_copy);
    r3x_scene_set_bloom(s, 4, 4, 0.5);
    r3x_scene_set_bloom(s, 0, 0, 0.01);
    CHECK(r3x_last_error()[0] == 0 && strcmp(cp(r3x_scene_bloom(s)), "0,0,0.01") == 0, "bloom's ends taken: %s", g_copy);
    r3x_scene_set_bloom(0, 1, 1, 0.1);
    CHECK(strstr(r3x_last_error(), "not alive") != NULL, "a stale scene's bloom refused");
    CHECK(r3x_scene_bloom(0)[0] == 0, "a stale scene has no bloom");
    r3x_scene_set_bloom(s, 0, 1, 0.1);

    int L = r3x_scene_light(s, 1);
    CHECK(!r3x_light_is_casting_shadows(L), "a light casts no shadows to begin with");
    r3x_light_set_casts_shadows(L, 1);
    CHECK(r3x_light_is_casting_shadows(L), "a light set to cast shadows");
    r3x_light_set_casts_shadows(0, 1);
    CHECK(!r3x_light_is_casting_shadows(0), "a stale light casts nothing");

    int box = r3x_mesh_box(0.5, 0.5, 0.5);
    int n = r3x_node_create(s, box);
    CHECK(r3x_node_is_shadow_caster(n), "a node casts a shadow to begin with");
    r3x_node_set_shadow_caster(n, 0);
    CHECK(!r3x_node_is_shadow_caster(n), "a node told not to");
    r3x_node_set_shadow_caster(0, 1);
    CHECK(!r3x_node_is_shadow_caster(0), "a stale node casts nothing");

    int m = r3x_material_create(200, 200, 200);
    int t = r3x_texture_checker(8, 2, 128, 128, 255, 128, 128, 255);
    CHECK(r3x_material_normal_map(m) == 0, "no normal map to begin with");
    r3x_material_set_normal_map(m, t);
    CHECK(r3x_material_normal_map(m) == t, "a normal map set");
    r3x_material_set_normal_map(m, 12345);
    CHECK(strstr(r3x_last_error(), "not alive") != NULL, "a stale normal map refused");
    CHECK(r3x_material_normal_map(m) == t, "and the one set kept");
    r3x_material_set_normal_map(0, t);
    CHECK(r3x_last_error()[0] != 0, "a stale material refused");
    CHECK(r3x_material_normal_map(0) == 0, "a stale material has no normal map");
    r3x_texture_destroy(t);
    CHECK(r3x_material_normal_map(m) == 0, "a destroyed normal map is gone");
    r3x_material_set_normal_map(m, 0);
    CHECK(r3x_last_error()[0] == 0, "0 removes a normal map");

    /* the processor ignores every GPU-only setting: the same bytes */
    r3x_scene_set_renderer(s, "cpu");
    r3x_light_set_casts_shadows(L, 0);
    r3x_node_set_shadow_caster(n, 1);
    r3x_scene_render(s, 64, 48);
    uint64_t plain = frame_hash(s);
    int nm = r3x_texture_checker(8, 2, 200, 128, 230, 60, 128, 230);
    r3x_material_set_normal_map(m, nm);
    r3x_node_set_material(n, m);
    r3x_scene_render(s, 64, 48);
    uint64_t withMat = frame_hash(s);
    r3x_material_set_normal_map(m, 0);
    r3x_scene_render(s, 64, 48);
    CHECK(frame_hash(s) == withMat, "the processor draws no normal map");
    r3x_light_set_casts_shadows(L, 1);
    r3x_scene_render(s, 64, 48);
    CHECK(frame_hash(s) == withMat, "the processor draws no shadow");
    r3x_node_set_shadow_caster(n, 0);
    r3x_scene_set_shadow_distance(s, 3);
    r3x_scene_render(s, 64, 48);
    CHECK(frame_hash(s) == withMat, "nor do the shadow settings change its picture");
    r3x_scene_set_bloom(s, 4, 0, 0.5);
    r3x_material_set_emissive(m, 255, 255, 255);
    r3x_scene_render(s, 64, 48);
    uint64_t glowing = frame_hash(s);
    r3x_scene_set_bloom(s, 0, 1, 0.1);
    r3x_scene_render(s, 64, 48);
    CHECK(frame_hash(s) == glowing, "the processor draws no bloom");
    r3x_material_set_emissive(m, 0, 0, 0);
    (void)plain;

    /* the GPU, as far as it is there */
    int avail = r3x_gpu_is_available();
    const char *info = r3x_gpu_info();
    if (avail) {
        int lines = 1;
        for (const char *p = info; *p; p++) if (*p == '\n') lines++;
        CHECK(lines == 3 && (strstr(info, "\nhardware") || strstr(info, "\nsoftware")), "GPU info: %s", cp(info));
        printf("gpu: %s\n", cp(info));
    } else {
        CHECK(info[0] == 0 && r3x_last_error()[0] != 0, "no GPU: no info, and why (%s)", r3x_last_error());
        printf("gpu: none (%s)\n", r3x_last_error());
        const char *need = getenv("RENDER3DXT_REQUIRE_GPU");
        CHECK(!(need && strcmp(need, "1") == 0), "RENDER3DXT_REQUIRE_GPU=1 but there is no GPU: %s", r3x_last_error());
        /* "gpu" falls back to the processor, to the byte */
        r3x_scene_set_renderer(s, "gpu");
        CHECK(strcmp(r3x_scene_renderer(s), "cpu") == 0, "with no GPU, gpu draws on the processor");
        r3x_scene_render(s, 64, 48);
        CHECK(frame_hash(s) == withMat, "and draws the same bytes");
    }
    r3x_scene_set_renderer(s, "auto");
    if (avail) {
        int hw = strstr(cp(r3x_gpu_info()), "\nhardware") != NULL;
        CHECK(strcmp(r3x_scene_renderer(s), hw ? "gpu" : "cpu") == 0, "auto takes a graphics card only: %s",
              cp(r3x_scene_renderer(s)));
    } else {
        CHECK(strcmp(r3x_scene_renderer(s), "cpu") == 0, "auto with no GPU");
    }
    r3x_scene_destroy(s);
    r3x_mesh_destroy(box);
    r3x_material_destroy(m);
    r3x_texture_destroy(nm);
}

/* A scene both renderers should draw alike: flat faces, a directional
 * light (per-vertex and per-pixel lighting agree on a flat face), nearest
 * texture sampling, emission, an unlit face and a double-sided plane seen
 * from behind. */
static int parity_scene(int *meshes, int *mats, int *tex)
{
    int s = r3x_scene_create();
    r3x_scene_set_camera(s, 2.5, 3, 7, 0, 0.6, 0, 45);
    r3x_scene_set_background(s, 40, 60, 90);
    tex[0] = r3x_texture_checker(64, 8, 240, 240, 230, 50, 80, 150);
    r3x_texture_set_smooth(tex[0], 0);
    meshes[0] = r3x_mesh_plane(4, 4, 1, 1);
    meshes[1] = r3x_mesh_box(0.6, 0.6, 0.6);
    meshes[2] = r3x_mesh_box(0.3, 0.9, 0.3);
    mats[0] = r3x_material_create(255, 255, 255);
    r3x_material_set_texture(mats[0], tex[0]);
    mats[1] = r3x_material_create(220, 90, 60);
    mats[2] = r3x_material_create(60, 200, 120);
    r3x_material_set_emissive(mats[2], 30, 10, 0);
    mats[3] = unlit_material(250, 220, 40);
    mats[4] = r3x_material_create(120, 120, 220);
    r3x_material_set_double_sided(mats[4], 1);
    int n = r3x_node_create(s, meshes[0]);
    r3x_node_set_material(n, mats[0]);
    n = r3x_node_create(s, meshes[1]);
    r3x_node_set_position(n, -1.2, 0.6, 0.2);
    r3x_node_set_rotation(n, 0, 0.2588, 0, 0.9659);
    r3x_node_set_material(n, mats[1]);
    n = r3x_node_create(s, meshes[2]);
    r3x_node_set_position(n, 1.2, 0.9, -0.5);
    r3x_node_set_material(n, mats[2]);
    n = r3x_node_create(s, meshes[1]);
    r3x_node_set_position(n, 0.3, 0.3, 1.6);
    r3x_node_set_scale(n, 0.5, 0.5, 0.5);
    r3x_node_set_material(n, mats[3]);
    /* a plane turned over, its back to the camera, drawn because double-sided */
    n = r3x_node_create(s, meshes[0]);
    r3x_node_set_position(n, 0, 1.6, -2.5);
    r3x_node_set_rotation(n, 0.7071, 0, 0, -0.7071);
    r3x_node_set_scale(n, 0.25, 1, 0.25);
    r3x_node_set_material(n, mats[4]);
    return s;
}

/* When a GPU picture is wrong on a machine this test cannot be run on by
 * hand (a CI runner's): the picture's middle column, its renderer, stats
 * and last error, the same picture with fog off, and on the processor,
 * each as every sixth row's red, green, blue */
static void gpu_column_print(int s, int w, int h, const char *what)
{
    /* one at a time: the library's text answers share one buffer */
    char rn[16], st[160], er[256];
    snprintf(rn, sizeof rn, "%s", r3x_scene_renderer(s));
    snprintf(st, sizeof st, "%s", r3x_scene_stats(s));
    snprintf(er, sizeof er, "%s", r3x_last_error());
    printf("  %s (%s; stats %s; %s):", what, rn, st, er[0] ? er : "no error");
    for (int y = 0; y < h; y += 6) {
        RGB c = px(s, w, w / 2, y);
        printf(" %d:%d,%d,%d", y, c.r, c.g, c.b);
    }
    printf("\n");
}

static void gpu_column_report(int s, int w, int h, const char *what)
{
    char was[16];
    snprintf(was, sizeof was, "%s", r3x_scene_renderer(s));
    printf("%s, column %d from the top, every sixth row:\n", what, w / 2);
    gpu_column_print(s, w, h, "as drawn");
    r3x_scene_render(s, w, h);
    gpu_column_print(s, w, h, "drawn again");
    r3x_scene_set_renderer(s, "cpu");
    r3x_scene_render(s, w, h);
    gpu_column_print(s, w, h, "on the processor");
    r3x_scene_set_renderer(s, was);
}

static void test_gpu_pictures(void)
{
    if (!r3x_gpu_is_available()) {
        printf("gpu: pictures not checked (no GPU here)\n");
        return;
    }
    const int W = 200, H = 150;
    int meshes[3], mats[5], tex[1];
    int s = parity_scene(meshes, mats, tex);
    r3x_scene_render(s, W, H);
    unsigned char *cpu = frame_copy(s, W, H);
    r3x_scene_set_renderer(s, "gpu");
    CHECK(strcmp(r3x_scene_renderer(s), "gpu") == 0, "gpu chosen");
    CHECK(r3x_scene_render(s, W, H) == W * H * 4, "the GPU draws");
    CHECK(r3x_last_error()[0] == 0, "and nothing is refused: %s", r3x_last_error());
    CHECK(strcmp(r3x_scene_renderer(s), "gpu") == 0, "and the GPU is still in use: %s", cp(r3x_gpu_info()));
    unsigned char *gpu = frame_copy(s, W, H);
    double mean, share;
    frame_diff(cpu, gpu, W, H, 24, &mean, &share);
    printf("gpu: parity with the processor: mean difference %.2f, %.2f%% of pixels off by more than 24\n",
           mean, share * 100);
    CHECK(mean < 2.5 && share < 0.03, "the GPU draws the processor's picture (mean %.2f, %.2f%% off)", mean, share * 100);
    int zero = 1;
    for (long i = 0; i < (long)W * H; i++) if (gpu[i * 4] != 0) { zero = 0; break; }
    CHECK(zero, "every pixel's first byte is 0, as imageData's is");
    /* rows from the top: the sky is at the top, the floor at the bottom */
    CHECK(is_rgb(px(s, W, W / 2, 1), 40, 60, 90, 2), "the top row is the sky");
    CHECK(!is_rgb(px(s, W, W / 2, H - 2), 40, 60, 90, 10), "the bottom row is not");
    /* the stats: triangles sent, and the picture's pixels */
    const char *st = r3x_scene_stats(s);
    CHECK(item(st, 1) >= 30 && item(st, 2) == W * H && item(st, 3) >= 0, "GPU stats %s", cp(st));
    /* the same picture again, and begun, collected later */
    r3x_scene_render(s, W, H);
    CHECK(memcmp(r3x_scene_frame(s), gpu, (size_t)W * H * 4) == 0, "the GPU draws the same picture twice");
    CHECK(r3x_scene_render_begin(s, W, H) == W * H * 4, "a GPU picture begun");
#if defined(__EMSCRIPTEN__)
    /* the web reads it back at once: a page cannot wait for WebGL's fence,
     * which signals only once the browser's event loop has turned */
    CHECK(r3x_scene_is_render_ready(s), "on the web a begun GPU picture is ready when the begin returns");
#endif
    int spins = 0;
    while (!r3x_scene_is_render_ready(s) && spins < 1000000) spins++;
    CHECK(spins < 1000000, "a begun GPU picture comes to be ready");
    CHECK(r3x_scene_frame_length(s) == W * H * 4, "a begun GPU picture's length");
    CHECK(r3x_scene_frame(s) && memcmp(r3x_scene_frame(s), gpu, (size_t)W * H * 4) == 0,
          "a begun GPU picture is the one drawn at once");
    CHECK(r3x_scene_is_render_ready(s), "and nothing is pending after it is taken");
    /* begun twice: the second is the one taken */
    r3x_scene_render_begin(s, W, H);
    r3x_scene_set_background(s, 200, 0, 0);
    r3x_scene_render_begin(s, W, H);
    CHECK(is_rgb(px(s, W, W / 2, 1), 200, 0, 0, 2), "the later of two begun pictures is the one taken");
    r3x_scene_set_background(s, 40, 60, 90);
    /* sizes up and down: the framebuffer grows and is reused */
    CHECK(r3x_scene_render(s, 37, 23) == 37 * 23 * 4, "a small GPU picture");
    CHECK(is_rgb(px(s, 37, 18, 0), 40, 60, 90, 2), "its top row");
    CHECK(r3x_scene_render(s, 640, 400) == 640 * 400 * 4, "a large one");
    CHECK(r3x_scene_render(s, 1, 1) == 4, "a 1 x 1 one");
    CHECK(r3x_scene_render(s, W, H) == W * H * 4, "and back");
    CHECK(memcmp(r3x_scene_frame(s), gpu, (size_t)W * H * 4) == 0, "the same picture after the sizes changed");
    /* supersampling, as multisampling: only edges move */
    r3x_scene_set_supersample(s, 2);
    r3x_scene_render(s, W, H);
    frame_diff(gpu, r3x_scene_frame(s), W, H, 8, &mean, &share);
    CHECK(share > 0.002 && share < 0.12, "supersampled on the GPU, edges change (%.2f%%)", share * 100);
    r3x_scene_set_supersample(s, 1);
    free(cpu);
    free(gpu);

    /* per-pixel light: a lamp over the middle of a two-triangle floor. The
     * processor lights the corners (beyond its reach) and blends; the GPU
     * lights every pixel. */
    int s2 = r3x_scene_create();
    r3x_scene_set_camera(s2, 0, 6, 0.01, 0, 0, 0, 60);
    r3x_light_destroy(r3x_scene_light(s2, 1));
    r3x_scene_set_ambient(s2, 20, 20, 20);
    int fl = r3x_mesh_plane(5, 5, 1, 1);
    int fm = r3x_material_create(255, 255, 255);
    int fn = r3x_node_create(s2, fl);
    r3x_node_set_material(fn, fm);
    r3x_light_create_point(s2, 0, 1, 0, 255, 255, 255, 2, 3);
    r3x_scene_render(s2, 80, 80);
    int cpuMid = lum(px(s2, 80, 40, 40));
    r3x_scene_set_renderer(s2, "gpu");
    r3x_scene_render(s2, 80, 80);
    int gpuMid = lum(px(s2, 80, 40, 40)), gpuEdge = lum(px(s2, 80, 2, 40));
    CHECK(gpuMid > cpuMid + 400 && gpuMid > gpuEdge + 400,
          "the GPU lights the floor under the lamp (GPU %d, processor %d, GPU edge %d)", gpuMid, cpuMid, gpuEdge);

    /* fog per pixel: nearer is clearer */
    r3x_scene_set_camera(s2, 0, 1.5, 5, 0, 0, -5, 50);
    r3x_scene_set_fog(s2, 255, 0, 255, 2, 9);
    r3x_scene_set_ambient(s2, 200, 200, 200);
    r3x_scene_render(s2, 80, 80);
    /* row 44 is the floor some 6 m out (the floor's far edge is row 40;
     * until 2026-12-01 the far pixel was row 30, the sky, which held the
     * check up whatever the floor did), row 78 the floor at the eye's feet */
    RGB nearC = px(s2, 80, 40, 78), farC = px(s2, 80, 40, 44);
    int fogRight = farC.g < nearC.g - 30 && farC.r > 200 && farC.b > 200 && nearC.g > 120;
    CHECK(fogRight, "fog: the far floor is nearer the fog colour, the near floor clearer (near %d,%d,%d far %d,%d,%d)",
          nearC.r, nearC.g, nearC.b, farC.r, farC.g, farC.b);
    if (!fogRight) {
        gpu_column_report(s2, 80, 80, "fog");
        r3x_scene_set_fog(s2, 0, 0, 0, 0, 0);
        r3x_scene_render(s2, 80, 80);
        gpu_column_print(s2, 80, 80, "fog off");
    }
    r3x_scene_set_fog(s2, 0, 0, 0, 0, 0);
    r3x_scene_set_ambient(s2, 30, 30, 30);

    /* shadows: a box over the floor, the sun from the side */
    r3x_scene_set_camera(s2, 0, 7, 4, 0, 0, 0, 50);
    int L = r3x_light_create_directional(s2, -1, -1.5, 0, 255, 255, 255, 1);
    int bx = r3x_mesh_box(0.5, 0.5, 0.5);
    int bn = r3x_node_create(s2, bx);
    r3x_node_set_position(bn, 0, 1.5, 0);
    /* where the box's shadow falls: 1.5 m up, the light falls 1.5 a metre of
     * x, so the shadow's middle is 1 m along -x */
    char at[64];
    snprintf(at, sizeof at, "%s", r3x_scene_project(s2, 80, 80, -1.0, 0, 0));
    int sx = (int)item(at, 1), sy = (int)item(at, 2);
    r3x_scene_render(s2, 80, 80);
    int lit = lum(px(s2, 80, sx, sy));
    r3x_light_set_casts_shadows(L, 1);
    r3x_scene_render(s2, 80, 80);
    int shaded = lum(px(s2, 80, sx, sy));
    int beside = lum(px(s2, 80, sx > 40 ? sx - 25 : sx + 30, sy));
    CHECK(shaded < lit * 3 / 4, "a shadow falls where it should (lit %d, shaded %d, at %d,%d)", lit, shaded, sx, sy);
    CHECK(beside > shaded + 200, "and not beside it (%d)", beside);
    r3x_node_set_shadow_caster(bn, 0);
    r3x_scene_render(s2, 80, 80);
    CHECK(lum(px(s2, 80, sx, sy)) > shaded + 200, "a node told not to casts none");
    r3x_node_set_shadow_caster(bn, 1);
    /* an unlit material casts none either */
    int um = unlit_material(255, 255, 255);
    r3x_node_set_material(bn, um);
    r3x_scene_render(s2, 80, 80);
    CHECK(lum(px(s2, 80, sx, sy)) > shaded + 200, "an unlit node casts none");
    r3x_node_set_material(bn, 0);
    /* a shadow distance too short to reach the box's shadow */
    r3x_scene_set_shadow_distance(s2, 1);
    r3x_scene_render(s2, 80, 80);
    CHECK(r3x_last_error()[0] == 0, "a short shadow distance draws");
    r3x_scene_set_shadow_distance(s2, 50);
    r3x_light_set_enabled(L, 0);
    r3x_scene_render(s2, 80, 80);
    CHECK(r3x_last_error()[0] == 0, "a shadowing light turned off draws");
    r3x_light_destroy(L);
    r3x_node_destroy(bn);

    /* normal maps: one colour, a normal leaning along u (+x on a plane), lit
     * from +x: brighter than the flat floor; leaning along -v ("up the
     * picture", -z on a plane), lit from -z: brighter too */
    r3x_scene_set_camera(s2, 0, 6, 0.01, 0, 0, 0, 40);
    r3x_scene_set_ambient(s2, 0, 0, 0);
    while (r3x_scene_light_count(s2) > 0) r3x_light_destroy(r3x_scene_light(s2, 1));
    int Lx = r3x_light_create_directional(s2, -1, -1, 0, 255, 255, 255, 1);
    r3x_scene_render(s2, 60, 60);
    int flat = lum(px(s2, 60, 30, 30));
    unsigned char id[4] = { 0, 191, 128, 238 };   /* imageData: 0,R,G,B */
    int nmX = r3x_texture_from_image_data(id, 4, 1, 1);
    r3x_material_set_normal_map(fm, nmX);
    r3x_scene_render(s2, 60, 60);
    int leanX = lum(px(s2, 60, 30, 30));
    CHECK(leanX > flat + 150, "a normal map leaning toward the light brightens (flat %d, leaning %d)", flat, leanX);
    r3x_light_destroy(Lx);
    r3x_light_create_directional(s2, 0, -1, 1, 255, 255, 255, 1);
    r3x_material_set_normal_map(fm, 0);
    r3x_scene_render(s2, 60, 60);
    flat = lum(px(s2, 60, 30, 30));
    unsigned char idUp[4] = { 0, 128, 191, 238 };
    int nmUp = r3x_texture_from_image_data(idUp, 4, 1, 1);
    r3x_material_set_normal_map(fm, nmUp);
    r3x_scene_render(s2, 60, 60);
    int leanUp = lum(px(s2, 60, 30, 30));
    CHECK(leanUp > flat + 150, "green is up the picture (flat %d, leaning %d)", flat, leanUp);
    /* the texture goes while the GPU holds it: the next picture has none */
    r3x_texture_destroy(nmUp);
    r3x_scene_render(s2, 60, 60);
    CHECK(abs(lum(px(s2, 60, 30, 30)) - flat) < 30, "a destroyed normal map is not drawn");
    r3x_material_set_normal_map(fm, 0);
    r3x_texture_destroy(nmX);

    /* a mesh changed after the GPU copied it is copied again */
    int ms = r3x_mesh_create();
    r3x_mesh_add_vertex(ms, -1, 0.1, -1, 0, 1, 0, 0, 0);
    r3x_mesh_add_vertex(ms, -1, 0.1, 0, 0, 1, 0, 0, 1);
    r3x_mesh_add_vertex(ms, 0, 0.1, 0, 0, 1, 0, 1, 1);
    r3x_mesh_add_triangle(ms, 1, 2, 3, 1);
    int red = unlit_material(255, 0, 0);
    int mn = r3x_node_create(s2, ms);
    r3x_node_set_material(mn, red);
    r3x_scene_render(s2, 60, 60);
    snprintf(at, sizeof at, "%s", r3x_scene_project(s2, 60, 60, 0.6, 0.1, 0.4));
    RGB before = px(s2, 60, (int)item(at, 1), (int)item(at, 2));
    r3x_mesh_add_vertex(ms, 1, 0.1, 1, 0, 1, 0, 0, 0);
    r3x_mesh_add_triangle(ms, 3, 2, 4, 1);
    r3x_mesh_add_vertex(ms, 1, 0.1, 0, 0, 1, 0, 0, 0);
    r3x_mesh_add_triangle(ms, 3, 4, 5, 1);
    r3x_scene_render(s2, 60, 60);
    RGB after = px(s2, 60, (int)item(at, 1), (int)item(at, 2));
    CHECK(!is_rgb(before, 255, 0, 0, 10) && is_rgb(after, 255, 0, 0, 10),
          "a triangle added after the GPU copied the mesh is drawn (%d,%d,%d then %d,%d,%d)",
          before.r, before.g, before.b, after.r, after.g, after.b);
    r3x_mesh_compute_normals(ms);
    r3x_scene_render(s2, 60, 60);
    CHECK(is_rgb(px(s2, 60, (int)item(at, 1), (int)item(at, 2)), 255, 0, 0, 10), "and after its normals change");

    /* two scenes, each with a picture begun, taken in the other order */
    r3x_scene_render_begin(s, W, H);
    r3x_scene_render_begin(s2, 60, 60);
    CHECK(r3x_scene_frame_length(s2) == 60 * 60 * 4 && r3x_scene_frame_length(s) == W * H * 4,
          "two begun GPU pictures, taken");
    /* a scene destroyed with a picture begun */
    int s3 = r3x_scene_create();
    r3x_scene_set_renderer(s3, "gpu");
    r3x_scene_render_begin(s3, 50, 50);
    r3x_scene_destroy(s3);
    CHECK(r3x_last_error()[0] == 0, "a scene destroyed with a GPU picture begun");
    /* a mesh destroyed after the GPU copied it, then the scene drawn */
    r3x_node_destroy(mn);
    r3x_mesh_destroy(ms);
    r3x_scene_render(s2, 60, 60);
    CHECK(r3x_last_error()[0] == 0, "drawn after a copied mesh was destroyed");
    /* a large mesh */
    int big = r3x_mesh_sphere(1, 256, 256);
    int bigN = r3x_node_create(s2, big);
    r3x_scene_render(s2, 60, 60);
    CHECK((int)item(r3x_scene_stats(s2), 1) >= 100000, "a mesh of %d triangles on the GPU", (int)item(r3x_scene_stats(s2), 1));
    r3x_node_destroy(bigN);
    r3x_mesh_destroy(big);

    r3x_scene_destroy(s);
    r3x_scene_destroy(s2);
    for (int i = 0; i < 3; i++) r3x_mesh_destroy(meshes[i]);
    for (int i = 0; i < 5; i++) r3x_material_destroy(mats[i]);
    r3x_texture_destroy(tex[0]);
    r3x_mesh_destroy(fl);
    r3x_mesh_destroy(bx);
    r3x_material_destroy(fm);
    r3x_material_destroy(red);
    r3x_material_destroy(um);
}

/* ABI 3's extras: the GPU draws all 32 lights a scene can hold, and adds
 * bloom. Bloom is checked by what it must do and must not: light spreads
 * past a glowing box's edge, and only there; its colour is the glow's; a
 * scene that asks for none, or whose glow is lost in fog or under the
 * threshold, gets the picture it got before, to the byte. */
/* A begun GPU picture that is not taken is not the scene's picture once
 * another is drawn, on either renderer. Until 2026-12-01 a picture drawn by
 * the processor after one begun on the GPU was overwritten by it at the
 * next r3x_scene_frame, _frame_length or _stats: the old size, the old
 * pixels (the audit of 2026-12-01). */
static void test_gpu_begun_then_cpu(void)
{
    if (!r3x_gpu_is_available()) return;
    int s = r3x_scene_create();
    r3x_scene_set_renderer(s, "gpu");
    r3x_scene_set_background(s, 255, 0, 0);
    CHECK(r3x_scene_render_begin(s, 64, 48) == 64 * 48 * 4, "a red GPU picture begun and not taken");
    r3x_scene_set_renderer(s, "cpu");
    r3x_scene_set_background(s, 0, 0, 255);
    CHECK(r3x_scene_render(s, 32, 24) == 32 * 24 * 4, "then a blue picture on the processor");
    CHECK(r3x_scene_frame_length(s) == 32 * 24 * 4, "its length is the processor picture's (%d)",
          r3x_scene_frame_length(s));
    CHECK(is_rgb(px(s, 32, 3, 3), 0, 0, 255, 0), "and its pixels are too");
    /* "auto" on a processor standing in for a card draws on the processor;
     * on a real card, the GPU: the new picture either way */
    r3x_scene_set_renderer(s, "gpu");
    r3x_scene_set_background(s, 255, 0, 0);
    r3x_scene_render_begin(s, 64, 48);
    r3x_scene_set_renderer(s, "auto");
    r3x_scene_set_background(s, 0, 255, 0);
    CHECK(r3x_scene_render(s, 40, 30) == 40 * 30 * 4, "a GPU picture begun, then one on auto");
    CHECK(r3x_scene_frame_length(s) == 40 * 30 * 4 && is_rgb(px(s, 40, 3, 3), 0, 255, 0, 0),
          "auto's picture is the one taken (%d)", r3x_scene_frame_length(s));
    /* a processor picture begun after a GPU one */
    r3x_scene_set_renderer(s, "gpu");
    r3x_scene_set_background(s, 255, 0, 0);
    r3x_scene_render_begin(s, 64, 48);
    r3x_scene_set_renderer(s, "cpu");
    r3x_scene_set_background(s, 0, 0, 255);
    CHECK(r3x_scene_render_begin(s, 48, 36) == 48 * 36 * 4, "a GPU picture begun, then one begun on the processor");
    CHECK(r3x_scene_frame_length(s) == 48 * 36 * 4 && is_rgb(px(s, 48, 3, 3), 0, 0, 255, 0),
          "the processor's is the one taken (%d)", r3x_scene_frame_length(s));
    /* and the stats are the processor's, which counts the pixels its
     * triangles wrote (none here), where the GPU gives the picture's */
    CHECK(item(r3x_scene_stats(s), 2) == 0, "the stats are the processor picture's: %s", cp(r3x_scene_stats(s)));
    /* a GPU picture after all that is the GPU's, as before */
    r3x_scene_set_renderer(s, "gpu");
    r3x_scene_set_background(s, 255, 0, 0);
    CHECK(r3x_scene_render(s, 20, 10) == 20 * 10 * 4 && is_rgb(px(s, 20, 3, 3), 255, 0, 0, 0),
          "and a GPU picture after it is the GPU's");
    r3x_scene_destroy(s);
}

/* With a light casting shadows, a node out of the view is drawn into the
 * shadow map only. Until 2026-12-01 the casters' reorder lost that mark, so
 * the picture's pass drew every caster out of view and counted its
 * triangles (the audit of 2026-12-01: 12 triangles became 252 for one box
 * in view and twenty behind the camera; the card clipped them, so the
 * picture was the same). */
static void test_gpu_shadow_only(void)
{
    if (!r3x_gpu_is_available()) return;
    int s = r3x_scene_create();
    r3x_scene_set_renderer(s, "gpu");
    r3x_scene_set_camera(s, 0, 2, 6, 0, 0, 0, 60);
    int box = r3x_mesh_box(0.5, 0.5, 0.5);
    int inView = r3x_node_create(s, box);
    r3x_node_set_position(inView, 0, 0, 0);
    int behind[20];
    for (int i = 0; i < 20; i++) {
        behind[i] = r3x_node_create(s, box);
        r3x_node_set_position(behind[i], -5 + (i % 5) * 2.5, 0, 14 + (i / 5) * 3);
    }
    int sun = r3x_scene_light(s, 1);
    r3x_light_set_casts_shadows(sun, 0);
    r3x_scene_render(s, 80, 60);
    unsigned char *plain = frame_copy(s, 80, 60);
    int trisOff = (int)item(r3x_scene_stats(s), 1);
    r3x_light_set_casts_shadows(sun, 1);
    r3x_scene_render(s, 80, 60);
    int trisOn = (int)item(r3x_scene_stats(s), 1);
    CHECK(trisOff == 12 && trisOn == trisOff,
          "with a light casting shadows, the picture's pass draws only what is in view (%d triangles, %d without shadows)",
          trisOn, trisOff);
    for (int i = 0; i < 20; i++) r3x_node_set_shadow_caster(behind[i], 0);
    r3x_scene_render(s, 80, 60);
    CHECK((int)item(r3x_scene_stats(s), 1) == trisOff, "and the same with those behind told to cast none: %s",
          cp(r3x_scene_stats(s)));
    /* the box out of the view still casts into it: one beside the light's
     * path, moved in front of the box in view's floor... here only the
     * count is the point; the shadow pictures are test_gpu_pictures' */
    free(plain);
    for (int i = 0; i < 20; i++) r3x_node_destroy(behind[i]);
    r3x_node_destroy(inView);
    r3x_mesh_destroy(box);
    r3x_scene_destroy(s);
}

static void test_gpu_lights_and_bloom(void)
{
    if (!r3x_gpu_is_available()) {
        printf("gpu: lights and bloom not checked (no GPU here)\n");
        return;
    }
    int box, mat, last;
    int s = last_light_scene(&box, &mat, &last);
    r3x_scene_set_renderer(s, "gpu");
    r3x_scene_render(s, 40, 40);
    CHECK(is_rgb(px(s, 40, 20, 20), 200, 200, 200, 2), "the GPU draws the 32nd light (%d,%d,%d)",
          px(s, 40, 20, 20).r, px(s, 40, 20, 20).g, px(s, 40, 20, 20).b);
    r3x_light_set_enabled(last, 0);
    r3x_scene_render(s, 40, 40);
    CHECK(is_rgb(px(s, 40, 20, 20), 0, 0, 0, 1), "and with it off, the 31 from behind add nothing on the GPU");
    r3x_light_set_enabled(last, 1);
    /* 32 lamps across a floor, each lighting its own patch */
    r3x_scene_destroy(s);
    s = r3x_scene_create();
    r3x_scene_set_renderer(s, "gpu");
    r3x_scene_set_camera(s, 0, 12, 0.01, 0, 0, 0, 60);
    r3x_scene_set_ambient(s, 0, 0, 0);
    r3x_light_destroy(r3x_scene_light(s, 1));
    int fl = r3x_mesh_plane(8, 8, 1, 1);
    r3x_node_set_material(r3x_node_create(s, fl), mat);
    int lamps[32];
    for (int i = 0; i < 32; i++)
        lamps[i] = r3x_light_create_point(s, -5.25 + 1.5 * (i % 8), 0.5, -4.5 + 3 * (i / 8), 255, 255, 255, 1, 1.2);
    r3x_scene_render(s, 120, 120);
    int litPatches = 0;
    char at[64];
    for (int i = 0; i < 32; i++) {
        snprintf(at, sizeof at, "%s", r3x_scene_project(s, 120, 120, -5.25 + 1.5 * (i % 8), 0, -4.5 + 3 * (i / 8)));
        if (lum(px(s, 120, (int)item(at, 1), (int)item(at, 2))) > 300) litPatches++;
    }
    CHECK(litPatches == 32, "32 lamps light 32 patches of floor on the GPU (%d did)", litPatches);
    r3x_light_set_enabled(lamps[31], 0);
    r3x_scene_render(s, 120, 120);
    snprintf(at, sizeof at, "%s", r3x_scene_project(s, 120, 120, 5.25, 0, 4.5));
    CHECK(lum(px(s, 120, (int)item(at, 1), (int)item(at, 2))) < 30, "and the last one's patch is dark without it");
    r3x_scene_destroy(s);
    r3x_mesh_destroy(fl);
    r3x_mesh_destroy(box);
    r3x_material_destroy(mat);

    /* bloom: a small glowing box on black, nothing else lit */
    const int W = 120, H = 90;
    s = r3x_scene_create();
    r3x_scene_set_renderer(s, "gpu");
    r3x_scene_set_camera(s, 0, 0, 5, 0, 0, 0, 40);
    r3x_scene_set_ambient(s, 0, 0, 0);
    r3x_scene_set_background(s, 0, 0, 0);
    int glowL = r3x_scene_light(s, 1);
    r3x_light_set_enabled(glowL, 0);
    box = r3x_mesh_box(0.3, 0.3, 0.3);
    int gm = r3x_material_create(0, 0, 0);
    r3x_material_set_emissive(gm, 255, 200, 60);
    int gn = r3x_node_create(s, box);
    r3x_node_set_material(gn, gm);
    r3x_scene_render(s, W, H);
    unsigned char *plain = frame_copy(s, W, H);
    /* the box's right edge, and a pixel 5 to its right */
    snprintf(at, sizeof at, "%s", r3x_scene_project(s, W, H, 0.3, 0, 0.3));
    int edge = (int)item(at, 1), ey = H / 2;
    RGB centre = px(s, W, W / 2, ey), outside = px(s, W, edge + 5, ey), corner = px(s, W, 2, 2);
    CHECK(is_rgb(centre, 255, 200, 60, 2) && is_rgb(outside, 0, 0, 0, 0),
          "without bloom: the box glows and the black beside it is black (%d,%d,%d; %d,%d,%d at %d)",
          centre.r, centre.g, centre.b, outside.r, outside.g, outside.b, edge + 5);
    r3x_scene_set_bloom(s, 2, 1, 0.1);
    CHECK(r3x_scene_render(s, W, H) == W * H * 4 && strcmp(r3x_scene_renderer(s), "gpu") == 0,
          "with bloom, the GPU still draws: %s", r3x_last_error());
    unsigned char *bloomed = frame_copy(s, W, H);
    outside = px(s, W, edge + 5, ey);
    corner = px(s, W, 2, 2);
    CHECK(lum(outside) > 150, "with bloom: light spreads past the edge (%d,%d,%d at %d)", outside.r, outside.g,
          outside.b, edge + 5);
    CHECK(outside.r > outside.b + 20, "in the glow's colour (%d,%d,%d)", outside.r, outside.g, outside.b);
    CHECK(lum(corner) < 10, "and not across the picture (%d,%d,%d at the corner)", corner.r, corner.g, corner.b);
    RGB farther = px(s, W, edge + 15, ey);
    CHECK(lum(farther) < lum(outside), "fading with distance (%d at 5, %d at 15)", lum(outside), lum(farther));
    int zero = 1;
    for (long i = 0; i < (long)W * H; i++) if (bloomed[i * 4] != 0) { zero = 0; break; }
    CHECK(zero, "every pixel's first byte still 0 with bloom");
    /* begun and collected: the same */
    r3x_scene_render_begin(s, W, H);
    CHECK(r3x_scene_frame_length(s) == W * H * 4 && memcmp(r3x_scene_frame(s), bloomed, (size_t)W * H * 4) == 0,
          "a begun picture with bloom is the one drawn at once");
    /* a wider spread reaches farther */
    r3x_scene_set_bloom(s, 2, 1, 0.4);
    r3x_scene_render(s, W, H);
    CHECK(lum(px(s, W, edge + 15, ey)) > lum(farther), "a wider spread reaches farther (%d, was %d)",
          lum(px(s, W, edge + 15, ey)), lum(farther));
    /* strength 0 is off: the picture it drew before, to the byte */
    r3x_scene_set_bloom(s, 0, 1, 0.1);
    r3x_scene_render(s, W, H);
    CHECK(memcmp(r3x_scene_frame(s), plain, (size_t)W * H * 4) == 0, "bloom turned off: the picture without it");
    /* a glow lost in fog spreads nothing */
    r3x_scene_set_fog(s, 0, 0, 0, 1, 2);
    r3x_scene_render(s, W, H);
    unsigned char *fogged = frame_copy(s, W, H);
    r3x_scene_set_bloom(s, 2, 1, 0.1);
    r3x_scene_render(s, W, H);
    CHECK(memcmp(r3x_scene_frame(s), fogged, (size_t)W * H * 4) == 0, "a glow lost in fog spreads nothing");
    r3x_scene_set_fog(s, 0, 0, 0, 0, 0);
    /* a lit surface spreads only what is above the threshold */
    r3x_material_set_emissive(gm, 0, 0, 0);
    r3x_material_set_color(gm, 255, 255, 255);
    r3x_light_set_enabled(glowL, 1);
    r3x_light_set_direction(glowL, 0, 0, -1);
    r3x_light_set_color(glowL, 255, 255, 255, 3);
    r3x_scene_set_bloom(s, 0, 1, 0.1);
    r3x_scene_render(s, W, H);
    unsigned char *lit = frame_copy(s, W, H);
    r3x_scene_set_bloom(s, 2, 4, 0.1);
    r3x_scene_render(s, W, H);
    CHECK(memcmp(r3x_scene_frame(s), lit, (size_t)W * H * 4) == 0, "nothing above the threshold: nothing added");
    r3x_scene_set_bloom(s, 2, 1, 0.1);
    r3x_scene_render(s, W, H);
    CHECK(lum(px(s, W, edge + 5, ey)) > 150, "a surface lit three times white spreads past a threshold of 1 (%d)",
          lum(px(s, W, edge + 5, ey)));
    r3x_light_set_color(glowL, 255, 255, 255, 0.8);
    r3x_scene_render(s, W, H);
    CHECK(lum(px(s, W, edge + 5, ey)) == lum(px(s, W, 2, 2)), "and one lit below white does not (%d)",
          lum(px(s, W, edge + 5, ey)));
    /* supersampled: the glow is resolved from the multisampled picture */
    r3x_material_set_emissive(gm, 255, 200, 60);
    r3x_light_set_enabled(glowL, 0);
    r3x_scene_set_supersample(s, 2);
    r3x_scene_render(s, W, H);
    CHECK(lum(px(s, W, edge + 5, ey)) > 150 && strcmp(r3x_scene_renderer(s), "gpu") == 0,
          "bloom on a supersampled picture (%d)", lum(px(s, W, edge + 5, ey)));
    r3x_scene_set_supersample(s, 1);
    /* sizes: too small to bloom, then large, then back */
    CHECK(r3x_scene_render(s, 6, 6) == 6 * 6 * 4 && r3x_last_error()[0] == 0, "a picture too small to bloom draws");
    CHECK(r3x_scene_render(s, 7, 300) == 7 * 300 * 4, "and a narrow one");
    CHECK(r3x_scene_render(s, 640, 400) == 640 * 400 * 4, "and a large one");
    r3x_scene_render(s, W, H);
    CHECK(memcmp(r3x_scene_frame(s), bloomed, (size_t)W * H * 4) == 0, "and the same picture after the sizes changed");
    /* a second scene without bloom, drawn between, is not touched by it */
    int s2 = r3x_scene_create();
    r3x_scene_set_renderer(s2, "gpu");
    r3x_scene_set_ambient(s2, 0, 0, 0);
    r3x_scene_set_background(s2, 0, 0, 0);
    r3x_light_set_enabled(r3x_scene_light(s2, 1), 0);
    r3x_scene_set_camera(s2, 0, 0, 5, 0, 0, 0, 40);
    r3x_node_set_material(r3x_node_create(s2, box), gm);
    r3x_scene_render(s2, W, H);
    CHECK(memcmp(r3x_scene_frame(s2), plain, (size_t)W * H * 4) == 0, "a scene without bloom beside one with it");
    r3x_scene_destroy(s2);
    r3x_scene_destroy(s);
    r3x_mesh_destroy(box);
    r3x_material_destroy(gm);
    free(plain);
    free(bloomed);
    free(fogged);
    free(lit);
}

static void test_speed(void)
{
    /* not a pass/fail line (machines differ): the number, for the log */
    int s = r3x_scene_create();
    r3x_scene_set_camera(s, 0, 3, 9, 0, 0, 0, 50);
    int tex = r3x_texture_checker(256, 16, 230, 230, 230, 40, 90, 160);
    int m = r3x_material_create(255, 255, 255);
    r3x_material_set_texture(m, tex);
    r3x_material_set_specular(m, 0.4, 32);
    int sp = r3x_mesh_sphere(0.5, 32, 16);
    for (int i = 0; i < 100; i++) {
        int nd = r3x_node_create(s, sp);
        r3x_node_set_material(nd, m);
        r3x_node_set_position(nd, (i % 10) - 4.5, 0, -(i / 10) + 2);
    }
    r3x_set_thread_count(1);
    r3x_scene_render(s, 640, 480);
    double one = item(r3x_scene_stats(s), 3);
    r3x_set_thread_count(8);
    r3x_scene_render(s, 640, 480);
    double eight = item(r3x_scene_stats(s), 3);
    printf("speed: 640x480, %d triangles: %.2f ms on 1 thread, %.2f ms on %d\n",
           (int)item(r3x_scene_stats(s), 1), one, eight, r3x_thread_count());
    CHECK(one > 0 && eight > 0, "timed");
    r3x_scene_destroy(s);
    r3x_mesh_destroy(sp);
    r3x_material_destroy(m);
    r3x_texture_destroy(tex);
}

/* More meshes than the GPU's table first holds (64), so it grows while a
 * picture's draws are gathered: every draw must still find its own mesh.
 * The draws once kept pointers into the table, and realloc left them
 * pointing at freed memory: Orb Island's first GPU picture, some 300
 * meshes, crashed the engine (2026-11-30; the parity scene has three). */
static void test_gpu_many_meshes(void)
{
    enum { N = 150 };
    const int W = 160, H = 120;
    int mesh[N];
    if (!r3x_gpu_is_available()) return;
    int s = r3x_scene_create();
    r3x_scene_set_camera(s, 0, 10, 13, 0, 0, -1, 50);
    r3x_scene_set_background(s, 20, 30, 40);
    int m = r3x_material_create(200, 120, 60);
    for (int i = 0; i < N; i++) {
        /* each its own size, so no two are one mesh */
        mesh[i] = r3x_mesh_box(0.4 + 0.001 * i, 0.4, 0.4);
        int nd = r3x_node_create(s, mesh[i]);
        r3x_node_set_material(nd, m);
        r3x_node_set_position(nd, (i % 15) - 7, 0.2, (i / 15) - 6);
    }
    r3x_scene_render(s, W, H);
    unsigned char *cpu = frame_copy(s, W, H);
    r3x_scene_set_renderer(s, "gpu");
    CHECK(r3x_scene_render(s, W, H) == W * H * 4, "150 meshes: the GPU draws");
    CHECK(strcmp(r3x_scene_renderer(s), "gpu") == 0, "and is still drawing: %s", r3x_last_error());
    CHECK(item(r3x_scene_stats(s), 1) == N * 12, "every mesh's triangles sent: %s", cp(r3x_scene_stats(s)));
    unsigned char *gpu = frame_copy(s, W, H);
    double mean, share;
    frame_diff(cpu, gpu, W, H, 24, &mean, &share);
    CHECK(mean < 2.5 && share < 0.03, "150 meshes: the processor's picture (mean %.2f, %.2f%% off)", mean, share * 100);
    /* the table no longer grows: the same picture, at once and begun */
    r3x_scene_render(s, W, H);
    CHECK(memcmp(r3x_scene_frame(s), gpu, (size_t)W * H * 4) == 0, "150 meshes: the same picture twice");
    r3x_scene_render_begin(s, W, H);
    CHECK(r3x_scene_frame(s) && memcmp(r3x_scene_frame(s), gpu, (size_t)W * H * 4) == 0,
          "150 meshes: the same picture begun");
    free(cpu);
    free(gpu);
    r3x_scene_destroy(s);
    for (int i = 0; i < N; i++) r3x_mesh_destroy(mesh[i]);
    r3x_material_destroy(m);
}

/* ctest's smoke_canary (render3dxt_smoke --canary): with
 * RENDER3DXT_GPU_CANARY=drop-a-light, set here before the GPU is first
 * asked for (the Android and Rosetta runners launch a test with its
 * arguments but not ctest's environment), the GPU's test picture
 * (gpu_canary in render3d_gpu.c) is drawn with its blue light left out,
 * so a GPU that would be taken otherwise must be refused, saying what it
 * wanted, and a scene asking for "gpu" must draw on the processor. Where
 * there is no GPU at all there is nothing to refuse (a skip, which
 * RENDER3DXT_REQUIRE_GPU=1 makes a failure). */
/* `mode` is the library's RENDER3DXT_GPU_CANARY: "drop-a-light" leaves the
 * blue light out of the lit square, "drop-a-triangle" the near triangle out
 * of the floor (the Apple Software Renderer's fault, 2026-12-01) */
static int canary_main(const char *mode)
{
    int floorMode = strcmp(mode, "drop-a-triangle") == 0;
#if defined(_WIN32)
    CHECK(_putenv_s("RENDER3DXT_GPU_CANARY", mode) == 0, "the canary's setting is made");
#else
    CHECK(setenv("RENDER3DXT_GPU_CANARY", mode, 1) == 0, "the canary's setting is made");
#endif
    int avail = r3x_gpu_is_available();
    CHECK(!avail, "a GPU that draws its test picture wrong is refused (%s): %s", mode, cp(r3x_gpu_info()));
    const char *info = r3x_gpu_info();
    char why[512];
    snprintf(why, sizeof why, "%s", r3x_last_error());
    CHECK(info[0] == 0, "and has no info");
    if (strstr(why, floorMode ? "test picture's floor wrong" : "test picture wrong")) {
        /* the lit square: red and green as wanted, blue 0.1 (ambient
         * alone) for 0.3. The floor: its far triangle drawn, so the first
         * pixel wrong is the near one's at row 62, black where white was
         * wanted, and no culling brings it back */
        if (floorMode) {
            CHECK(strstr(why, "(0,0,0 at 40,62; wanted 255,255,255;") != NULL,
                  "the refusal names the near triangle's pixel: %s", why);
            CHECK(strstr(why, "with culling off it was wrong too") != NULL,
                  "and says culling was not why: %s", why);
        }
        CHECK(strstr(why, "; wanted ") != NULL, "the refusal says what it wanted: %s", why);
        CHECK(strstr(why, "so the processor draws") != NULL, "and what happens instead: %s", why);
        printf("canary: %s\n", why);
        int s = r3x_scene_create();
        r3x_scene_set_renderer(s, "gpu");
        CHECK(strcmp(r3x_scene_renderer(s), "cpu") == 0, "a scene asking for gpu draws on the processor: %s",
              cp(r3x_scene_renderer(s)));
        r3x_scene_set_renderer(s, "auto");
        CHECK(strcmp(r3x_scene_renderer(s), "cpu") == 0, "and so does auto");
        CHECK(r3x_scene_render(s, 32, 24) == 32 * 24 * 4, "and draws: %s", r3x_last_error());
        r3x_scene_destroy(s);
    } else {
        const char *need = getenv("RENDER3DXT_REQUIRE_GPU");
        CHECK(!(need && strcmp(need, "1") == 0), "RENDER3DXT_REQUIRE_GPU=1 but there is no GPU: %s", why);
        printf("SKIP no GPU here to refuse (%s)\n", why);
    }
    printf("smoke_canary: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}

#if defined(__EMSCRIPTEN__)
/* In a page, a WebGL context the host had current is current again once
 * render3dxt's GPU has started. Until 2026-12-01 the start-up nested one
 * begin inside another and saved render3dxt's own context as the one to
 * put back, so the host's never came back (the audit of 2026-12-01). Run
 * before anything else starts the GPU; node has no page, so it is the
 * browser's test only. */
static void test_web_host_context(void)
{
    if (!EM_ASM_INT({ return typeof document !== 'undefined' ? 1 : 0; })) return;
    EM_ASM({
        var c = document.createElement('canvas');
        c.id = 'r3xhost';
        c.width = 8;
        c.height = 8;
        document.body.appendChild(c);
    });
    EmscriptenWebGLContextAttributes a;
    emscripten_webgl_init_context_attributes(&a);
    a.majorVersion = 2;
    a.minorVersion = 0;
    EMSCRIPTEN_WEBGL_CONTEXT_HANDLE host = emscripten_webgl_create_context("#r3xhost", &a);
    if (host <= 0) {
        printf("web: no WebGL context of the page's own to keep current (not checked)\n");
        return;
    }
    emscripten_webgl_make_context_current(host);
    int avail = r3x_gpu_is_available();
    CHECK(emscripten_webgl_get_current_context() == host,
          "the page's own WebGL context is current again after render3dxt's GPU starts (GPU %d)", avail);
    emscripten_webgl_make_context_current(0);
    emscripten_webgl_destroy_context(host);
}
#endif

/* ctest's smoke_lost_picture (--canary fail-a-readback): the GPU fails
 * between a picture's begin and its collect, as a lost context or a
 * failed readback makes it fail. Both scenes' begun pictures are drawn by
 * the processor; until 2026-12-01 they were lost, an empty picture and no
 * error (the audit of 2026-12-01). */
static int lost_picture_main(void)
{
#if defined(_WIN32)
    CHECK(_putenv_s("RENDER3DXT_GPU_CANARY", "fail-a-readback") == 0, "the test's setting is made");
#else
    CHECK(setenv("RENDER3DXT_GPU_CANARY", "fail-a-readback", 1) == 0, "the test's setting is made");
#endif
    if (!r3x_gpu_is_available()) {
        const char *need = getenv("RENDER3DXT_REQUIRE_GPU");
        CHECK(!(need && strcmp(need, "1") == 0), "RENDER3DXT_REQUIRE_GPU=1 but there is no GPU: %s", r3x_last_error());
        printf("SKIP no GPU here to fail (%s)\n", r3x_last_error());
        printf("smoke_lost_picture: %d checks, %d failed\n", g_checks, g_failed);
        return g_failed ? 1 : 0;
    }
    int a = r3x_scene_create(), b = r3x_scene_create();
    r3x_scene_set_renderer(a, "gpu");
    r3x_scene_set_renderer(b, "gpu");
    r3x_scene_set_background(a, 10, 200, 30);
    r3x_scene_set_background(b, 200, 10, 30);
    CHECK(r3x_scene_render_begin(a, 64, 48) == 64 * 48 * 4, "a picture begun on the GPU");
    CHECK(r3x_scene_render_begin(b, 32, 24) == 32 * 24 * 4, "and another scene's");
    CHECK(r3x_scene_frame_length(a) == 64 * 48 * 4,
          "a begun picture the GPU could not read back is drawn by the processor (length %d)", r3x_scene_frame_length(a));
    CHECK(is_rgb(px(a, 64, 5, 5), 10, 200, 30, 0), "its pixels are the scene's");
    CHECK(strcmp(r3x_scene_renderer(a), "cpu") == 0, "and the GPU is given up: %s", cp(r3x_scene_renderer(a)));
    CHECK(r3x_scene_frame_length(b) == 32 * 24 * 4,
          "the other scene's, begun before the GPU failed, is drawn by the processor too (length %d)",
          r3x_scene_frame_length(b));
    CHECK(is_rgb(px(b, 32, 5, 5), 200, 10, 30, 0), "its pixels are its scene's");
    CHECK(r3x_scene_render(a, 16, 16) == 16 * 16 * 4, "and later pictures draw");
    r3x_scene_destroy(a);
    r3x_scene_destroy(b);
    printf("smoke_lost_picture: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}

/* ctest's smoke_gpu_off (--gpu-off): RENDER3DXT_GPU=off set after the
 * library has answered a call, and before its GPU starts, keeps the
 * process on the processor. Until 2026-12-01 a Windows library, whose own
 * C runtime keeps the environment it was loaded with, did not see it (the
 * audit of 2026-12-01). */
static int gpu_off_main(void)
{
    CHECK(r3x_abi_version() > 0, "the library answers first");
#if defined(_WIN32)
    CHECK(_putenv_s("RENDER3DXT_GPU", "off") == 0, "then the setting is made");
#else
    CHECK(setenv("RENDER3DXT_GPU", "off", 1) == 0, "then the setting is made");
#endif
    CHECK(!r3x_gpu_is_available(), "RENDER3DXT_GPU=off set after loading turns the GPU off");
    CHECK(r3x_gpu_info()[0] == 0, "and there is no GPU info");
    CHECK(strstr(r3x_last_error(), "RENDER3DXT_GPU=off") != NULL, "and says so: %s", r3x_last_error());
    int s = r3x_scene_create();
    r3x_scene_set_renderer(s, "gpu");
    CHECK(strcmp(r3x_scene_renderer(s), "cpu") == 0, "a scene asking for gpu draws on the processor");
    CHECK(r3x_scene_render(s, 32, 24) == 32 * 24 * 4, "and draws");
    r3x_scene_destroy(s);
    printf("smoke_gpu_off: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}

int main(int argc, char **argv)
{
    const char *before;
    if (argc > 2 && strcmp(argv[1], "--canary") == 0 && strcmp(argv[2], "fail-a-readback") == 0) return lost_picture_main();
    if (argc > 1 && strcmp(argv[1], "--gpu-off") == 0) return gpu_off_main();
    if (argc > 1 && strcmp(argv[1], "--canary") == 0) return canary_main(argc > 2 ? argv[2] : "drop-a-light");
#if defined(__EMSCRIPTEN__)
    test_web_host_context();
#endif
    if (!assets_write()) {
        printf("FAIL no folder to put the test's model and picture files in\n");
        printf("smoke: 0 checks, 1 failed\n");
        return 1;
    }
    test_library();
    char base[128];
    snprintf(base, sizeof base, "%s", r3x_live_counts());
    test_scene_defaults();
    test_camera_contract();
    test_draw_and_depth();
    test_transforms_and_moves();
    test_textures();
    test_texture_paths();
    test_obj();
    test_meshes();
    test_lighting();
    test_many_lights();
    test_fog_supersample_threads();
    test_background();
    test_edges_and_clipping();
    test_stale_handles();
    test_unchanged_pictures();
    test_gpu_settings();
    test_gpu_pictures();
    test_gpu_begun_then_cpu();
    test_gpu_shadow_only();
    test_gpu_lights_and_bloom();
    test_sky();
    test_gpu_sky();
    test_gpu_many_meshes();
    test_speed();
    before = r3x_live_counts();
    CHECK(strcmp(before, base) == 0, "nothing leaked: %s, was %s", before, base);
    assets_remove();
    printf("smoke: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}

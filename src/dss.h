/* Webfoot scene graphs (.dss). The format is described in docs/model-format.md. */
#ifndef DSS_H
#define DSS_H
#include "wf.h"

typedef struct { float t, inv, c3, c2, c1, c0; } BezKey;       /* 0x61; 0x62 uses t, c1 (slope), c0 */
typedef struct { float t; v3 c3, c2, c1, c0; } PathKey;        /* 0x80 */
typedef struct { v3 p, n; float u, v; u8 c[4]; } Vert;
typedef struct { int mat, first, count; } Group;               /* a triangle list */
typedef struct { int bone, first, count; v3 mid, half; } SkinBone; /* mid, half: the box around what it holds, in its own space */
typedef struct { int vert; v3 p; float w; } SkinRec;           /* p already includes weight * scale */

typedef struct {
    u8 type;
    const char *name;
    int nchild, *child;
    int xf, shape, mat, path;                /* references, 0 = none */
    m34 m; bool scaled;                      /* constant matrix */
    int nseq; float fps; m34 *seq;           /* 0x22 */
    v3 pos;                                  /* 0x23, 0x24, 0x30 */
    int ref[3]; float val;                   /* 0x21, 0x31, 0x41; 0x60 */
    int nkeys; BezKey *keys; PathKey *pkeys; /* 0x61, 0x62; 0x80 */
    int nmix; int *mix, *mixw;               /* 0x32 */
    int ngroup; Group *groups;               /* meshes */
    int nvert; Vert *verts;                  /* static meshes: expanded triangles, node space */
    v3 lo, hi;                               /* static meshes: bounds */
    int vbase;                               /* first vertex in the model's static vertex buffer */
    int nbone; SkinBone *bones; SkinRec *recs; int nskin, ncorner; int *corner; /* 0x74: skin vertex of each corner */
    int nitem, *item; float mfps, mofs;      /* 0x75, 0x90, 0x94 */
    u16 colour; u32 difamb; const char *tex; int texid; /* 0x91-0x93; texid belongs to gfx.c */
    float proj[16];                          /* 0xA0 */
    int parent;                              /* first parent among named nodes */
} Node;

typedef struct Model {
    char dir[96], file[96];
    int n; Node *nodes;                      /* index 0 unused, 1 is the root */
    int nrender, *render;                    /* 0x12 nodes in draw order */
    u32 vbo; int nstatic;                    /* static vertices, uploaded by gfx.c */
    u8 *arena; size_t bytes;
    int users;                               /* scenes that show this model */
    bool has_mesh;
} Model;

enum { NF_DRAW = 1, NF_PICK = 2, NF_GONE = 4 };

/* A model in use: which nodes are shown, and the pose of the last evaluation. */
typedef struct {
    const Model *model;
    u8 *flags;
    m34 *world;
    u8 *vis;                                 /* NF_DRAW / NF_PICK with the ancestors taken into account */
    v3 cam_right, cam_up, cam_back;          /* billboard axes, in the scene's own space */
    double time;
} Scene;

typedef struct { float t; v3 n, p; int node; } Hit;

Model *dss_load(const char *dir, const char *file); /* cached until the next sweep; NULL if missing or broken */
void dss_sweep(void (*gone)(Model *)); /* frees the models that no scene shows; gone is told about each one first */
extern int dss_count; extern size_t dss_bytes;
int dss_find(const Model *m, const char *name);     /* named node or camera, 0 = none */
float dss_length(const Model *m);                   /* seconds in one animation loop */

void scene_init(Scene *s, const Model *m);
void scene_free(Scene *s);
void scene_eval(Scene *s, double time);
bool scene_node_world(Scene *s, int node, m34 *out);
void scene_mark(Scene *s, int node, u8 set, u8 clear);
/* Front faces only, like the original. max_t bounds the distance. */
bool scene_ray(const Scene *s, v3 o, v3 d, float max_t, Hit *hit);
void scene_rays(const Scene *s, v3 o, const v3 *d, float *t, int n);
bool scene_bounds(const Scene *s, v3 *lo, v3 *hi);

/* CPU skinning: fills verts (corner order, scene space) for one 0x74 node */
void scene_skin(const Scene *s, const Node *mesh, v3 *pos, v3 *nrm);
void scene_skin_box(const Scene *s, v3 *lo, v3 *hi); /* makes the box larger until all skinned meshes are in it */
bool dss_same_skin(const Node *a, const Node *b);

/* Material of a group: resolves composites and animated materials. */
const Node *dss_material(const Model *m, int mat, int index, double time);
#endif

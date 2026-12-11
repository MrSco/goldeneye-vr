/* #404: chr.c gevrChrClearBloodStains, the respawn's clean body. Built by
 * test_crash_hangs.py with the function pasted in from chr.c. */
#include <assert.h>
#include <stddef.h>
#include <stdint.h>

typedef int32_t s32;
typedef int16_t s16;
typedef uint16_t u16;
typedef uint8_t u8;

enum { MODELNODE_OPCODE_DLCOLLISION = 24 };

typedef struct Vertex {
    s16 x, y, z;
    s16 index;
    s16 s, t;
    u8 r, g, b, a;
} Vertex;

typedef struct ModelRoData_DisplayList_CollisionRecord {
    void *Primary;
    void *Secondary;
    Vertex *Vertices;
    s16 numVertices;
} ModelRoData_DisplayList_CollisionRecord;

typedef struct ModelRwData_DisplayList_CollisionRecord {
    Vertex *Vertices;
    void *gdl;
} ModelRwData_DisplayList_CollisionRecord;

typedef union ModelRoData { ModelRoData_DisplayList_CollisionRecord DisplayListCollisions; } ModelRoData;
typedef struct ModelNode {
    u16 Opcode;
    ModelRoData *Data;
    struct ModelNode *Parent, *Next, *Prev, *Child;
} ModelNode;
typedef struct ModelFileHeader { ModelNode *RootNode; } ModelFileHeader;
typedef struct Model { ModelFileHeader *obj; void *datas; } Model;

static ModelRwData_DisplayList_CollisionRecord s_rw[3];
static ModelNode s_nodes[3];
static void *modelGetNodeRwData(Model *model, ModelNode *node) { (void)model; return &s_rw[node - s_nodes]; }
static int s_forgot;
void gevrBeanForgetWounds(Model *model) { (void)model; s_forgot++; }

/* INSERT_BLOOD_CLEAN */

int main(void)
{
    Vertex file0[2] = {{.a = 200}, {.a = 180}}, copy0[2] = {{.a = 60}, {.a = 180}};
    Vertex file2[3] = {{.a = 255}, {.a = 255}, {.a = 90}}, copy2[3] = {{.a = 120}, {.a = 255}, {.a = 30}};
    Vertex file1[1] = {{.a = 255}};
    ModelRoData ro[3] = {{{.Vertices = file0, .numVertices = 2}}, {{.Vertices = file1, .numVertices = 1}},
                         {{.Vertices = file2, .numVertices = 3}}};
    /* root (stained) -> a child never hit -> its sibling (stained) */
    s_nodes[0] = (ModelNode){.Opcode = MODELNODE_OPCODE_DLCOLLISION, .Data = &ro[0], .Child = &s_nodes[1]};
    s_nodes[1] = (ModelNode){.Opcode = MODELNODE_OPCODE_DLCOLLISION, .Data = &ro[1], .Parent = &s_nodes[0], .Next = &s_nodes[2]};
    s_nodes[2] = (ModelNode){.Opcode = MODELNODE_OPCODE_DLCOLLISION, .Data = &ro[2], .Parent = &s_nodes[0]};
    s_rw[0].Vertices = copy0;
    s_rw[1].Vertices = file1;   /* never hit: still the file's own vertices, left alone */
    s_rw[2].Vertices = copy2;
    ModelFileHeader header = {.RootNode = &s_nodes[0]};
    int datas;
    Model model = {.obj = &header, .datas = &datas};

    gevrChrClearBloodStains(&model);
    assert(copy0[0].a == 200 && copy0[1].a == 180);
    assert(copy2[0].a == 255 && copy2[1].a == 255 && copy2[2].a == 90);
    assert(s_rw[1].Vertices == file1 && file1[0].a == 255);
    assert(s_rw[0].Vertices == copy0 && s_rw[2].Vertices == copy2);   /* the copies stay: no store growth */
    assert(s_forgot == 1);

    gevrChrClearBloodStains(NULL);   /* no body */
    Model empty = {0};
    gevrChrClearBloodStains(&empty);
    assert(s_forgot == 1);
    return 0;
}

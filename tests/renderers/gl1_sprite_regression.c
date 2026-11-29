/* Exercise the actual GL1 sprite vertex generation with a stubbed GL context. */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "../../src/client/refresh/gl1/gl1_main.c"

static const GLfloat (*vertices)[3];
static GLfloat drawn[4][3];
static GLboolean culling = GL_TRUE;
static int projection_pushes, projection_pops;
static double near_clip, projection_scale;
static double saved_depth;
refdef_t r_newrefdef;
void R_EnableMultitexture(qboolean enabled) { (void)enabled; }
qboolean R_Bind(int texnum) { (void)texnum; return true; }
void R_TexEnv(GLenum mode) { (void)mode; }
void glVertexPointer(GLint size, GLenum type, GLsizei stride, const GLvoid *p)
{ (void)size; (void)type; (void)stride; vertices = p; }
__attribute__((noinline)) void glDrawArrays(GLenum mode, GLint first, GLsizei count)
{ (void)mode; (void)first; assert(count == 4); memcpy(drawn, vertices, sizeof(drawn)); }
GLboolean glIsEnabled(GLenum what) { (void)what; return culling; }
void glDisable(GLenum what) { if (what == GL_CULL_FACE) culling = GL_FALSE; }
void glEnable(GLenum what) { if (what == GL_CULL_FACE) culling = GL_TRUE; }
void glColor4f(GLfloat r, GLfloat g, GLfloat b, GLfloat a) { (void)r; (void)g; (void)b; (void)a; }
void glEnableClientState(GLenum array) { (void)array; }
void glDisableClientState(GLenum array) { (void)array; }
void glTexCoordPointer(GLint size, GLenum type, GLsizei stride, const GLvoid *p)
{ (void)size; (void)type; (void)stride; (void)p; }
void glMatrixMode(GLenum mode) { (void)mode; }
void glPushMatrix(void) { ++projection_pushes; }
void glPopMatrix(void) { ++projection_pops; }
void glLoadIdentity(void) {}
void glScalef(GLfloat x, GLfloat y, GLfloat z) { (void)x; (void)y; (void)z; }
void glCullFace(GLenum mode) { (void)mode; }
void glDepthRange(GLdouble near_value, GLdouble far_value)
{ (void)near_value; saved_depth = far_value; }
void glFrustum(GLdouble left, GLdouble right, GLdouble bottom, GLdouble top, GLdouble near_value, GLdouble far_value)
{
    (void)left; (void)right; (void)bottom; (void)far_value;
    near_clip = near_value;
    projection_scale = near_value / top;
}
static float length_between(const GLfloat *a, const GLfloat *b)
{ float x=a[0]-b[0], y=a[1]-b[1], z=a[2]-b[2]; return sqrtf(x*x+y*y+z*z); }
int main(void)
{
    dsprite_t sprite = {0};
    model_t model = {0};
    image_t skin = {0};
    entity_t ent = {0};
    sprite.numframes = 1;
    sprite.frames[0].width = sprite.frames[0].height = 100;
    sprite.frames[0].origin_x = sprite.frames[0].origin_y = 50;
    model.extradata = &sprite;
    model.skins[0] = &skin;
    VectorSet(vup, 0, 0, 1);
    VectorSet(vright, 0, -1, 0);
    ent.skinnum = -26;
    R_DrawSpriteModel(&ent, &model);
    assert(fabsf(length_between(drawn[0], drawn[1]) - 100.0f * 26 / 255) < 0.001f);
    ent.skinnum = 0;
    R_DrawSpriteModel(&ent, &model);
    assert(fabsf(length_between(drawn[0], drawn[1]) - 100) < 0.001f);
    ent.flags = RF_ORIENTED_SPRITE;
    ent.skinnum = -26;
    ent.angles[1] = 90;
    R_DrawSpriteModel(&ent, &model);
    assert(fabsf(drawn[1][1] - drawn[0][1]) > 10.0f);
    assert(fabsf(drawn[1][2] - drawn[0][2]) < 0.001f);
    assert(culling == GL_TRUE);
    culling = GL_FALSE;
    R_DrawSpriteModel(&ent, &model);
    assert(culling == GL_FALSE);
    cvar_t zero = {0}, fov = {.value = 80}, clip = {.value = 4};
    gl_lefthand = &zero; r_gunfov = &fov; gl_znear = &clip; r_farsee = &zero;
    r_newrefdef.width = 1280; r_newrefdef.height = 360;
    gldepthmax = 1;
    ent.flags |= RF_WEAPONMODEL | RF_DEPTHHACK;
    R_DrawSpriteModel(&ent, &model);
    assert(projection_pushes == 1 && projection_pops == 1 && saved_depth == 1);
    assert(fabs(near_clip - PP_WEAPON_NEAR_CLIP) < 0.001 && fabs(projection_scale - 1/tan(40*M_PI/180)) < 0.001);
    puts("GL1 sprites preserve tuned scale, orientation and culling state");
    return 0;
}

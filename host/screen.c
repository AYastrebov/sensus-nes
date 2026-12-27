/* SPDX-License-Identifier: MIT
 * From host/screen.c of the Slint Showcase (sensus-slint, MIT), with a small picture made large. Puts it on the screen with OpenGL ES 2, on top of what Qt has just drawn and in Qt's own context.
 * Every setting it changes is put back. No function that takes a float by value is called. The library is loaded by
 * name while running, so that a unit without it gives a line in the log and not an app that does not start. */
#include <ihu/ihu.h>
#include <ihu/gles2.h>
#include "app.h"
enum { GL_CURRENT_PROGRAM = 0x8B8D, GL_ARRAY_BUFFER_BINDING = 0x8894, GL_ACTIVE_TEXTURE = 0x84E0, GL_TEXTURE_BINDING_2D = 0x8069,
       GL_VERTEX_ATTRIB_ARRAY_ENABLED = 0x8622 };         /* not in the SDK's header */

#define GL(X) \
  X(GLuint, glCreateShader, (GLenum)) X(void, glShaderSource, (GLuint, GLsizei, const char *const *, const GLint *)) \
  X(void, glCompileShader, (GLuint)) X(void, glGetShaderiv, (GLuint, GLenum, GLint *)) X(GLuint, glCreateProgram, (void)) \
  X(void, glAttachShader, (GLuint, GLuint)) X(void, glBindAttribLocation, (GLuint, GLuint, const char *)) \
  X(void, glLinkProgram, (GLuint)) X(void, glGetProgramiv, (GLuint, GLenum, GLint *)) X(void, glUseProgram, (GLuint)) \
  X(void, glGenTextures, (GLsizei, GLuint *)) X(void, glBindTexture, (GLenum, GLuint)) X(void, glActiveTexture, (GLenum)) \
  X(void, glTexParameteri, (GLenum, GLenum, GLint)) X(void, glPixelStorei, (GLenum, GLint)) \
  X(GLint, glGetUniformLocation, (GLuint, const char *)) X(void, glUniform2fv, (GLint, GLsizei, const GLfloat *)) \
  X(void, glTexImage2D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *)) \
  X(void, glTexSubImage2D, (GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void *)) \
  X(void, glViewport, (GLint, GLint, GLsizei, GLsizei)) X(void, glGetIntegerv, (GLenum, GLint *)) \
  X(GLboolean, glIsEnabled, (GLenum)) X(void, glEnable, (GLenum)) X(void, glDisable, (GLenum)) X(void, glBindBuffer, (GLenum, GLuint)) \
  X(void, glGetVertexAttribiv, (GLuint, GLenum, GLint *)) X(void, glEnableVertexAttribArray, (GLuint)) \
  X(void, glDisableVertexAttribArray, (GLuint)) X(void, glVertexAttribPointer, (GLuint, GLint, GLenum, GLboolean, GLsizei, const void *)) \
  X(void, glDrawArrays, (GLenum, GLint, GLsizei)) X(GLenum, glGetError, (void))
#define X(r, n, a) static r (*p_##n) a;
GL(X)
#undef X

static int place_x, place_y, place_w, place_h;
static unsigned drawn;
static int state;                                      /* 0 to be set up, 1 ready, -1 not possible */
static GLuint program, texture;
static GLint scale_at;

int screen_load(void)
{
  HANDLE dll = LoadLibraryW(L"libGLESv2.dll");
  if (!dll) { ihu_log(L"[screen] libGLESv2.dll: error %u", GetLastError()); state = -1; return 0; }
#define X(r, n, a) if (!(p_##n = GetProcAddressW(dll, L## #n))) { ihu_log(L"[screen] libGLESv2.dll has no " L## #n); state = -1; return 0; }
  GL(X)
#undef X
  return 1;
}

void screen_place(int x, int y, int w, int h) { place_x = x; place_y = y; place_w = w; place_h = h; }
unsigned screen_drawn(void) { return __atomic_exchange_n(&drawn, 0, __ATOMIC_SEQ_CST); }

static GLuint shader(GLenum kind, const char *text)
{
  GLint ok = 0;
  GLuint s = p_glCreateShader(kind);
  p_glShaderSource(s, 1, &text, 0);
  p_glCompileShader(s);
  p_glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
  if (!ok) ihu_log(L"[screen] shader %x does not compile", kind);
  return ok ? s : 0;
}

static int set_up(void)
{
  GLint ok = 0;
  GLuint v = shader(GL_VERTEX_SHADER, "attribute highp vec4 p; varying highp vec2 at; void main() { at = p.zw; gl_Position = vec4(p.xy, 0.0, 1.0); }");
  /* 256 dots on 748 would be uneven with hard edges and dull with soft ones: only a line of one pixel of the screen between two dots is mixed */
  GLuint f = shader(GL_FRAGMENT_SHADER, "uniform sampler2D t; uniform highp vec2 scale; varying highp vec2 at; void main() {"
    " highp vec2 size = vec2(256.0, 224.0); highp vec2 p = at * size + 0.5; highp vec2 cell = floor(p);"
    " highp vec2 mixed = clamp((p - cell - 0.5) * scale + 0.5, 0.0, 1.0);"
    " gl_FragColor = vec4(texture2D(t, (cell - 0.5 + mixed) / size).rgb, 1.0); }");
  if (!v || !f) return -1;
  program = p_glCreateProgram();
  p_glAttachShader(program, v);
  p_glAttachShader(program, f);
  p_glBindAttribLocation(program, 0, "p");
  p_glLinkProgram(program);
  p_glGetProgramiv(program, GL_LINK_STATUS, &ok);
  if (!ok) { ihu_log(L"[screen] the program does not link"); return -1; }
  scale_at = p_glGetUniformLocation(program, "scale");
  p_glGenTextures(1, &texture);
  p_glBindTexture(GL_TEXTURE_2D, texture);
  p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  p_glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, PICTURE_W, PICTURE_H, 0, GL_RGB, GL_UNSIGNED_SHORT_5_6_5, 0);
  return 1;
}

/* Qt's afterRendering signal */
void screen_draw(void)
{
  static const GLenum switches[] = { GL_BLEND, GL_DEPTH_TEST, GL_SCISSOR_TEST, GL_CULL_FACE, GL_STENCIL_TEST };
  GLint view[4], prog, buffer, unit, bound, align, attrib;
  GLboolean on[5];
  int i, first = state == 0, fresh;
  if (state < 0 || place_w <= 0 || place_h <= 0) return;
  const unsigned short *picture = game_picture(&fresh);
  if (!picture) return;
  p_glGetIntegerv(GL_VIEWPORT, view);
  p_glGetIntegerv(GL_CURRENT_PROGRAM, &prog);
  p_glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &buffer);
  p_glGetIntegerv(GL_UNPACK_ALIGNMENT, &align);
  p_glGetIntegerv(GL_ACTIVE_TEXTURE, &unit);
  p_glActiveTexture(GL_TEXTURE0);
  p_glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
  p_glGetVertexAttribiv(0, GL_VERTEX_ATTRIB_ARRAY_ENABLED, &attrib);
  for (i = 0; i < 5; i++) if ((on[i] = p_glIsEnabled(switches[i]))) p_glDisable(switches[i]);
  p_glPixelStorei(GL_UNPACK_ALIGNMENT, 2);

  if (first) state = set_up();
  if (state > 0) {
    static const float quad[16] = { -1, 1, 0, 0,  1, 1, 1, 0,  -1, -1, 0, 1,  1, -1, 1, 1 };
    const float scale[2] = { (float)place_w / PICTURE_W, (float)place_h / PICTURE_H };
    p_glBindTexture(GL_TEXTURE_2D, texture);
    if (fresh || first) {
      p_glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, PICTURE_W, PICTURE_H, GL_RGB, GL_UNSIGNED_SHORT_5_6_5, picture);
      __atomic_add_fetch(&drawn, 1, __ATOMIC_SEQ_CST);
    }
    p_glUseProgram(program);
    p_glUniform2fv(scale_at, 1, scale);
    p_glBindBuffer(GL_ARRAY_BUFFER, 0);
    p_glViewport(place_x, view[3] - place_y - place_h, place_w, place_h);      /* OpenGL counts from the bottom */
    p_glEnableVertexAttribArray(0);
    p_glVertexAttribPointer(0, 4, GL_FLOAT, 0, 0, quad);
    p_glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    if (first) ihu_log(L"[screen] first picture, window %d x %d, OpenGL error %u", view[2], view[3], p_glGetError());
  }

  if (!attrib) p_glDisableVertexAttribArray(0);
  for (i = 0; i < 5; i++) if (on[i]) p_glEnable(switches[i]);
  p_glPixelStorei(GL_UNPACK_ALIGNMENT, align);
  p_glBindTexture(GL_TEXTURE_2D, (GLuint)bound);
  p_glActiveTexture((GLenum)unit);
  p_glBindBuffer(GL_ARRAY_BUFFER, (GLuint)buffer);
  p_glUseProgram((GLuint)prog);
  p_glViewport(view[0], view[1], view[2], view[3]);
}

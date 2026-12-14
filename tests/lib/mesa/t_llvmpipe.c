/*-
 * Copyright (c) 2026 The aiBSD contributors
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

/*
 * llvmpipe, Mesa's renderer that compiles shaders with LLVM, through
 * EGL without a window system: draw a triangle with a fragment shader,
 * read a pixel back.  Each case runs in its own process, so a shader
 * that crashes fails its case only.
 */

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>

#include <atf-c.h>
#include <stdlib.h>
#include <string.h>

#define	SIZE	64

static const char vs[] =
    "attribute vec2 pos; varying vec2 v; void main() {"
    " v = pos * 0.5 + 0.5; gl_Position = vec4(pos, 0.0, 1.0); }";

/*
 * Set up an llvmpipe context on a SIZE x SIZE pbuffer; skip if EGL
 * without a window system or llvmpipe is not there.
 */
static void
setup(void)
{
	PFNEGLGETPLATFORMDISPLAYEXTPROC gpd;
	EGLDisplay d;
	EGLConfig cfg;
	EGLSurface s;
	EGLContext c;
	EGLint maj, min, n;
	const EGLint ca[] = { EGL_SURFACE_TYPE, EGL_PBUFFER_BIT,
	    EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_RED_SIZE, 8,
	    EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_NONE };
	const EGLint cta[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
	const EGLint pa[] = { EGL_WIDTH, SIZE, EGL_HEIGHT, SIZE, EGL_NONE };
	const char *r;

	/* Shaders compiled now, not taken from an earlier run's cache. */
	setenv("MESA_SHADER_CACHE_DISABLE", "true", 1);
	setenv("GALLIUM_DRIVER", "llvmpipe", 1);
	gpd = (PFNEGLGETPLATFORMDISPLAYEXTPROC)
	    eglGetProcAddress("eglGetPlatformDisplayEXT");
	if (gpd == NULL)
		atf_tc_skip("no eglGetPlatformDisplayEXT");
	d = gpd(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, NULL);
	if (d == EGL_NO_DISPLAY || !eglInitialize(d, &maj, &min))
		atf_tc_skip("no EGL display without a window system");
	ATF_REQUIRE(eglChooseConfig(d, ca, &cfg, 1, &n) && n == 1);
	s = eglCreatePbufferSurface(d, cfg, pa);
	ATF_REQUIRE(s != EGL_NO_SURFACE);
	c = eglCreateContext(d, cfg, EGL_NO_CONTEXT, cta);
	ATF_REQUIRE(c != EGL_NO_CONTEXT);
	ATF_REQUIRE(eglMakeCurrent(d, s, s, c));
	r = (const char *)glGetString(GL_RENDERER);
	ATF_REQUIRE(r != NULL);
	if (strncmp(r, "llvmpipe", 8) != 0)
		atf_tc_skip("renderer is %s, not llvmpipe", r);
}

static GLuint
shader(GLenum type, const char *src)
{
	GLuint sh;
	GLint ok;
	char log[512];

	sh = glCreateShader(type);
	glShaderSource(sh, 1, &src, NULL);
	glCompileShader(sh);
	glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
	if (!ok) {
		glGetShaderInfoLog(sh, sizeof(log), NULL, log);
		atf_tc_fail("shader does not compile: %s", log);
	}
	return sh;
}

/*
 * Fill the pbuffer with a triangle covering it, shaded by fs, and
 * return the colour of the pixel at the centre.
 */
static void
draw(const char *fs, unsigned char px[4])
{
	static const GLfloat tri[] = { -1, -1, 3, -1, -1, 3 };
	GLuint p;
	GLint ok;

	p = glCreateProgram();
	glAttachShader(p, shader(GL_VERTEX_SHADER, vs));
	glAttachShader(p, shader(GL_FRAGMENT_SHADER, fs));
	glBindAttribLocation(p, 0, "pos");
	glLinkProgram(p);
	glGetProgramiv(p, GL_LINK_STATUS, &ok);
	ATF_REQUIRE(ok);
	glUseProgram(p);
	glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, tri);
	glEnableVertexAttribArray(0);
	glViewport(0, 0, SIZE, SIZE);
	glClearColor(0, 0, 1, 1);
	glClear(GL_COLOR_BUFFER_BIT);
	glDrawArrays(GL_TRIANGLES, 0, 3);
	glReadPixels(SIZE / 2, SIZE / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
	ATF_REQUIRE_EQ(glGetError(), GL_NO_ERROR);
}

/*
 * At the centre v.x is about 0.5, so the shaders below give
 * (1, 1, 0.25, 1): green from sin(pi/2) or cos(0).
 */
static void
check(const unsigned char px[4])
{
	ATF_CHECK_MSG(px[0] == 255 && px[1] >= 250 && px[2] >= 60 &&
	    px[2] <= 68 && px[3] == 255,
	    "pixel is %u %u %u %u, not about 255 255 64 255",
	    px[0], px[1], px[2], px[3]);
}

ATF_TC(llvmpipe_highp_sin);
ATF_TC_HEAD(llvmpipe_highp_sin, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "llvmpipe draws with a highp fragment shader calling sin");
}
ATF_TC_BODY(llvmpipe_highp_sin, tc)
{
	unsigned char px[4];

	setup();
	draw("precision highp float; varying vec2 v; void main() {"
	    " gl_FragColor = vec4(1.0, sin(v.x * 3.14159), 0.25, 1.0); }",
	    px);
	check(px);
}

/*
 * mediump arithmetic is on 16-bit floats, and sin and cos of those
 * are calls from the compiled shader to sinf and cosf.  This program
 * does not link libm, so the calls must be resolved without it being
 * among the process's global symbols.
 */
ATF_TC(llvmpipe_mediump_sin);
ATF_TC_HEAD(llvmpipe_mediump_sin, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "llvmpipe draws with a mediump fragment shader calling sin, "
	    "in a program without libm");
}
ATF_TC_BODY(llvmpipe_mediump_sin, tc)
{
	unsigned char px[4];

	setup();
	draw("precision mediump float; varying vec2 v; void main() {"
	    " gl_FragColor = vec4(1.0, sin(v.x * 3.14159), 0.25, 1.0); }",
	    px);
	check(px);
}

ATF_TC(llvmpipe_mediump_cos);
ATF_TC_HEAD(llvmpipe_mediump_cos, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "llvmpipe draws with a mediump fragment shader calling cos, "
	    "in a program without libm");
}
ATF_TC_BODY(llvmpipe_mediump_cos, tc)
{
	unsigned char px[4];

	setup();
	draw("precision mediump float; varying vec2 v; void main() {"
	    " gl_FragColor = vec4(1.0, cos(v.x * 3.14159 - 1.5708), 0.25,"
	    " 1.0); }",
	    px);
	check(px);
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, llvmpipe_highp_sin);
	ATF_TP_ADD_TC(tp, llvmpipe_mediump_sin);
	ATF_TP_ADD_TC(tp, llvmpipe_mediump_cos);
	return atf_no_error();
}

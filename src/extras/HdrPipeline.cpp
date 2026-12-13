// HDR / MSAA scene pipeline implementation (desktop GL3 only).
//
// The scene renders into a GL_RGBA16F CAMERATEXTURE raster (multisampled
// when [Rendering] MSAA > 1, created through rw::gl3::setNextRasterSamples)
// plus a matching multisampled ZBUFFER. At composite time:
//   1. MSAA resolve (glBlitFramebuffer) into a plain RGBA16F texture,
//   2. bright-pass + separable gaussian blur (half resolution) = soft bloom,
//   3. composite pass on the backbuffer: bloom add + highlight-weighted
//      ACES filmic rolloff (midtone values keep the legacy tone; only
//      overbright highlights are compressed),
//   4. camera rasters are restored and the camera is re-begun so
//      Render2dStuff draws the HUD on top of the tone-mapped image.
//
// The gamma/sRGB chain itself is untouched: materials keep writing their
// legacy display-encoded values, so midtones match the LDR build exactly.
//
// Failsafe: the camera is only ever swapped away from the backbuffer when
// the whole composite chain is known to exist (programs linked, FBOs
// complete). Any problem found later disables HDR for the rest of the
// session and the game stays on the legacy LDR path instead of presenting
// a black frame with just the HUD on top. Every decision is logged once.

#include "common.h"

#if defined(RW_OPENGL) && !defined(RW_GLES)

#include "main.h"
#include "Game.h"
#include "RwHelper.h"
#include "VisibilityPlugins.h"
#include "GL3Atmosphere.h"
#include "GraphicsConfig.h"
#include "HdrPipeline.h"
// rw.h (rwgl3.h -> glad) already arrives through common.h -> rwcore.h;
// a second direct include would redefine the guardless rwbase.h structs.

namespace HdrPipeline
{

static RwRaster *s_sceneRaster = nil;
static RwRaster *s_sceneZBuffer = nil;
static RwRaster *s_savedColor = nil;
static RwRaster *s_savedZ = nil;
static int32 s_width = 0;
static int32 s_height = 0;
static bool s_active = false;

static bool s_hdrFailed = false;	// after a failure: legacy path for good
static bool s_glTried = false;		// one-shot composite chain creation
static bool s_glInfoLogged = false;
static bool s_activeLogged = false;
static bool s_problemLogged = false;
static bool s_probeDone = false;	// one-time pixel content probe
static int32 s_glW = 0;			// size of the resolve/bloom textures
static int32 s_glH = 0;

static GLuint s_resolveFbo = 0;
static GLuint s_resolveTex = 0;
static GLuint s_brightFbo[2] = { 0, 0 };
static GLuint s_brightTex[2] = { 0, 0 };
static GLuint s_vao = 0;
static GLuint s_progComposite = 0;
static GLuint s_progBright = 0;
static GLuint s_progBlur = 0;
static bool s_glCreated = false;

static const int32 BLOOM_DIV = 2;	// bloom works at half resolution

// ---------------------------------------------------------------------------
// GL helpers
// ---------------------------------------------------------------------------

static void
LogGlInfo(void)
{
	if(s_glInfoLogged)
		return;
	s_glInfoLogged = true;
	const char *vendor = (const char*)glGetString(GL_VENDOR);
	const char *renderer = (const char*)glGetString(GL_RENDERER);
	const char *version = (const char*)glGetString(GL_VERSION);
	REVC_LOG_INFO("HdrPipeline: GL %s | %s | %s",
		vendor ? vendor : "?", renderer ? renderer : "?", version ? version : "?");
}

static GLuint
CompileShader(GLenum type, const char *src)
{
	GLuint sh = glCreateShader(type);
	glShaderSource(sh, 1, &src, nil);
	glCompileShader(GLuint(sh));
	GLint ok = 0;
	glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
	if(!ok){
		char log[1024];
		glGetShaderInfoLog(sh, sizeof(log), nil, log);
		log[sizeof(log) - 1] = '\0';
		REVC_LOG_ERROR("HdrPipeline: shader compile failed: %s", log);
		glDeleteShader(sh);
		return 0;
	}
	return sh;
}

static GLuint
MakeProgram(const char *vs, const char *fs)
{
	GLuint v = CompileShader(GL_VERTEX_SHADER, vs);
	GLuint f = CompileShader(GL_FRAGMENT_SHADER, fs);
	if(v == 0 || f == 0){
		if(v) glDeleteShader(v);
		if(f) glDeleteShader(f);
		return 0;
	}
	GLuint p = glCreateProgram();
	glAttachShader(p, v);
	glAttachShader(p, f);
	glLinkProgram(p);
	glDeleteShader(v);
	glDeleteShader(f);
	GLint ok = 0;
	glGetProgramiv(p, GL_LINK_STATUS, &ok);
	if(!ok){
		char log[1024];
		glGetProgramInfoLog(p, sizeof(log), nil, log);
		log[sizeof(log) - 1] = '\0';
		REVC_LOG_ERROR("HdrPipeline: program link failed: %s", log);
		glDeleteProgram(p);
		return 0;
	}
	return p;
}

static const char *s_vs =
	"#version 330\n"
	"out vec2 vUV;\n"
	"void main(){\n"
	"\tvec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));\n"
	"\tvUV = p;\n"
	"\tgl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);\n"
	"}\n";

// Filmic ACES (Narkowicz fit) used for overbright highlights.
static const char *s_fsComposite =
	"#version 330\n"
	"in vec2 vUV;\n"
	"out vec4 fragColor;\n"
	"uniform sampler2D u_scene;\n"
	"uniform sampler2D u_bloom;\n"
	"uniform float u_bloomStrength;\n"
	"vec3 ACESFilmic(vec3 x){\n"
	"\tconst float a = 2.51, b = 0.03, c = 2.43, d = 0.59, e = 0.14;\n"
	"\treturn clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);\n"
	"}\n"
	"float Luma(vec3 c){ return dot(c, vec3(0.2126, 0.7152, 0.0722)); }\n"
	"void main(){\n"
	"\tvec3 scene = texture(u_scene, vUV).rgb;\n"
	"\tvec3 bloom = texture(u_bloom, vUV).rgb;\n"
	"\tvec3 x = scene + bloom * u_bloomStrength;\n"
	"\t// Legacy midtones pass through untouched; only highlights get the\n"
	"\t// filmic shoulder, so the ACES curve never double-tonemaps the frame.\n"
	"\tfloat w = smoothstep(0.85, 1.6, Luma(x));\n"
	"\tvec3 mapped = mix(x, ACESFilmic(x), w);\n"
	"\tfragColor = vec4(mapped, 1.0);\n"
	"}\n";

static const char *s_fsBright =
	"#version 330\n"
	"in vec2 vUV;\n"
	"out vec4 fragColor;\n"
	"uniform sampler2D u_scene;\n"
	"uniform vec2 u_texel;\n"
	"void main(){\n"
	"\tvec3 c = vec3(0.0);\n"
	"\tc += texture(u_scene, vUV + u_texel * vec2(-1.0, -1.0)).rgb;\n"
	"\tc += texture(u_scene, vUV + u_texel * vec2( 1.0, -1.0)).rgb;\n"
	"\tc += texture(u_scene, vUV + u_texel * vec2(-1.0,  1.0)).rgb;\n"
	"\tc += texture(u_scene, vUV + u_texel * vec2( 1.0,  1.0)).rgb;\n"
	"\tc *= 0.25;\n"
	"\tfloat l = dot(c, vec3(0.2126, 0.7152, 0.0722));\n"
	"\t// Soft-knee threshold: sun disc / headlight coronas sit above 0.75,\n"
	"\t// ordinary surface highlights stay below.\n"
	"\tfloat knee = 0.2;\n"
	"\tfloat soft = clamp(l - 0.75 + knee, 0.0, 2.0 * knee);\n"
	"\tsoft = soft * soft / (4.0 * knee + 1e-5);\n"
	"\tfloat contrib = max(soft, l - 0.75) / max(l, 1e-5);\n"
	"\tfragColor = vec4(c * contrib, 1.0);\n"
	"}\n";

static const char *s_fsBlur =
	"#version 330\n"
	"in vec2 vUV;\n"
	"out vec4 fragColor;\n"
	"uniform sampler2D u_src;\n"
	"uniform vec2 u_dir;\n"	// (1/w, 0) or (0, 1/h) already scaled by radius
	"void main(){\n"
	"\tvec3 c = texture(u_src, vUV).rgb * 0.2270270270;\n"
	"\tc += texture(u_src, vUV + u_dir * 1.3846153846).rgb * 0.3162162162;\n"
	"\tc += texture(u_src, vUV - u_dir * 1.3846153846).rgb * 0.3162162162;\n"
	"\tc += texture(u_src, vUV + u_dir * 3.2307692308).rgb * 0.0702702703;\n"
	"\tc += texture(u_src, vUV - u_dir * 3.2307692308).rgb * 0.0702702703;\n"
	"\tfragColor = vec4(c, 1.0);\n"
	"}\n";

static bool
CheckFbo(GLuint fbo, const char *name)
{
	// Cached binds: raw glBindFramebuffer would desync librw's
	// currentFramebuffer cache and later cached binds could be skipped.
	rw::gl3::bindExternalFramebuffer(fbo);
	GLenum st = glCheckFramebufferStatus(GL_FRAMEBUFFER);
	rw::gl3::bindExternalFramebuffer(0);
	if(st != GL_FRAMEBUFFER_COMPLETE){
		REVC_LOG_ERROR("HdrPipeline: %s FBO incomplete (status 0x%x)", name, (unsigned)st);
		return false;
	}
	return true;
}

static void
CreateGLObjects(int32 w, int32 h)
{
	if(s_resolveFbo)
		return;	// created once; sizes are handled by ResizeGLObjects

	glGenFramebuffers(1, &s_resolveFbo);
	glGenTextures(1, &s_resolveTex);
	glBindTexture(GL_TEXTURE_2D, s_resolveTex);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, w, h, 0, GL_RGBA, GL_FLOAT, nil);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	rw::gl3::bindExternalFramebuffer(s_resolveFbo);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, s_resolveTex, 0);
	rw::gl3::bindExternalFramebuffer(0);

	int32 bw = w / BLOOM_DIV, bh = h / BLOOM_DIV;
	glGenFramebuffers(2, s_brightFbo);
	glGenTextures(2, s_brightTex);
	for(int i = 0; i < 2; i++){
		glBindTexture(GL_TEXTURE_2D, s_brightTex[i]);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, bw, bh, 0, GL_RGBA, GL_FLOAT, nil);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		rw::gl3::bindExternalFramebuffer(s_brightFbo[i]);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, s_brightTex[i], 0);
		rw::gl3::bindExternalFramebuffer(0);
	}

	glGenVertexArrays(1, &s_vao);

	s_progComposite = MakeProgram(s_vs, s_fsComposite);
	s_progBright = MakeProgram(s_vs, s_fsBright);
	s_progBlur = MakeProgram(s_vs, s_fsBlur);

	s_glW = w;
	s_glH = h;

	bool fboOk = CheckFbo(s_resolveFbo, "resolve")
		&& CheckFbo(s_brightFbo[0], "bloom0")
		&& CheckFbo(s_brightFbo[1], "bloom1");
	s_glCreated = fboOk
		&& (s_progComposite != 0 && s_progBright != 0 && s_progBlur != 0);
}

static void
ResizeGLObjects(int32 w, int32 h)
{
	// Re-specify the float textures in place; FBO attachments persist.
	int32 bw = w / BLOOM_DIV, bh = h / BLOOM_DIV;
	glBindTexture(GL_TEXTURE_2D, s_resolveTex);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, w, h, 0, GL_RGBA, GL_FLOAT, nil);
	for(int i = 0; i < 2; i++){
		glBindTexture(GL_TEXTURE_2D, s_brightTex[i]);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, bw, bh, 0, GL_RGBA, GL_FLOAT, nil);
	}
	s_glW = w;
	s_glH = h;
}

static uint32
RasterTex(RwRaster *raster)
{
	if(raster == nil)
		return 0;
	return PLUGINOFFSET(rw::gl3::Gl3Raster, raster, rw::gl3::nativeRasterOffset)->texid;
}

static uint32
RasterFbo(RwRaster *raster)
{
	if(raster == nil)
		return 0;
	return PLUGINOFFSET(rw::gl3::Gl3Raster, raster, rw::gl3::nativeRasterOffset)->fbo;
}

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

void
BeginSceneFrame(void)
{
	// Self-heal: a previous frame aborted between Begin and Composite
	// (DoRWStuffStart failure); put the camera back on the backbuffer first.
	// This must run BEFORE s_active is cleared — clearing it first (as an
	// earlier version did) made the heal dead code and could strand the
	// camera on the scene raster for the rest of the session.
	if(s_active && Scene.camera != nil){
		RwCameraSetRaster(Scene.camera, s_savedColor);
		RwCameraSetZRaster(Scene.camera, s_savedZ);
		s_active = false;
	}

	if(!graphicsconfig::HdrEnabled())
		return;
	if(s_hdrFailed)
		return;	// after a failure the legacy path is used for good
	if(!GL3Atmosphere::Enabled)
		return;	// legacy LDR combo stays byte-identical
	if(Scene.camera == nil)
		return;

	int32 w = (int32)SCREEN_WIDTH;
	int32 h = (int32)SCREEN_HEIGHT;
	if(w < 16 || h < 16)
		return;

	// The composite chain must exist BEFORE the camera is swapped: without
	// it Composite() can't write the backbuffer and every frame would be
	// black with only the HUD on top.
	if(!s_glCreated){
		if(s_glTried)
			return;	// creation failed once already (and was logged)
		s_glTried = true;
		LogGlInfo();
		CreateGLObjects(w, h);
		if(!s_glCreated){
			REVC_LOG_ERROR("HdrPipeline: composite chain unavailable, staying on the legacy LDR path");
			return;
		}
	}else if(w != s_glW || h != s_glH){
		ResizeGLObjects(w, h);
	}

	if(s_sceneRaster == nil || w != s_width || h != s_height){
		if(s_sceneRaster){
			RwRasterDestroy(s_sceneRaster);
			s_sceneRaster = nil;
		}
		if(s_sceneZBuffer){
			RwRasterDestroy(s_sceneZBuffer);
			s_sceneZBuffer = nil;
		}
		int32 samples = graphicsconfig::MsaaSamples();
		rw::gl3::setNextRasterSamples(samples);
		s_sceneRaster = RwRasterCreate(w, h, 0,
			(rw::Raster::C16F << 8) | rwRASTERTYPECAMERATEXTURE);
		rw::gl3::setNextRasterSamples(samples);
		s_sceneZBuffer = RwRasterCreate(w, h, 0, rwRASTERTYPEZBUFFER);
		if(s_sceneRaster == nil || s_sceneZBuffer == nil){
			if(s_sceneRaster){ RwRasterDestroy(s_sceneRaster); s_sceneRaster = nil; }
			if(s_sceneZBuffer){ RwRasterDestroy(s_sceneZBuffer); s_sceneZBuffer = nil; }
			// No swap happened — the frame stays on the legacy path.
			if(!s_problemLogged){
				REVC_LOG_ERROR("HdrPipeline: scene raster %dx%d samples=%d creation failed",
					w, h, graphicsconfig::MsaaSamples());
				s_problemLogged = true;
			}
			return;
		}
		s_width = w;
		s_height = h;
	}

	s_savedColor = Scene.camera->frameBuffer;
	s_savedZ = Scene.camera->zBuffer;
	RwCameraSetRaster(Scene.camera, s_sceneRaster);
	RwCameraSetZRaster(Scene.camera, s_sceneZBuffer);
	s_active = true;

	if(!s_activeLogged){
		REVC_LOG_INFO("HDR/MSAA active: %dx%d, samples=%d",
			w, h, graphicsconfig::MsaaSamples());
		s_activeLogged = true;
	}

	int32 samples = graphicsconfig::MsaaSamples();
	if(samples > 1){
		glEnable(GL_SAMPLE_ALPHA_TO_COVERAGE);
	}
}

void
Composite(void)
{
	if(!s_active || s_sceneRaster == nil)
		return;
	s_active = false;

	// One-time content probe: the resolved scene pixels and the final
	// backbuffer pixel, so a black screen pinpoints its stage in the log
	// (-1 = stage not reached / not read).
	float prScene[4] = { -1.0f, -1.0f, -1.0f, -1.0f };
	float prTop[4] = { -1.0f, -1.0f, -1.0f, -1.0f };
	float prBack[4] = { -1.0f, -1.0f, -1.0f, -1.0f };
	bool prOk = false;

	bool doComposite = s_glCreated;
	if(doComposite){
		int32 w = s_width, h = s_height;
		int32 samples = graphicsconfig::MsaaSamples();
		uint32 sceneFbo = RasterFbo(s_sceneRaster);
		uint32 sceneTex = RasterTex(s_sceneRaster);
		GLuint srcTex = 0;

		if(sceneFbo == 0){
			// A camera raster without an FBO can't be resolved or sampled
			// reliably; fall back instead of presenting black.
			if(!s_problemLogged){
				REVC_LOG_ERROR("HdrPipeline: scene raster has no FBO, disabling HDR for this session");
				s_problemLogged = true;
			}
			s_hdrFailed = true;
			doComposite = false;
		}else{
			// The scene FBO only becomes complete once the MSAA depth is
			// attached (RsCameraBeginUpdate -> setFrameBuffer), so verify
			// right before the resolve.
			rw::gl3::bindExternalFramebuffer(sceneFbo);
			GLenum st = glCheckFramebufferStatus(GL_FRAMEBUFFER);
			if(st != GL_FRAMEBUFFER_COMPLETE){
				if(!s_problemLogged){
					REVC_LOG_ERROR("HdrPipeline: scene FBO incomplete (0x%x), disabling HDR for this session",
						(unsigned)st);
					s_problemLogged = true;
				}
				s_hdrFailed = true;
				doComposite = false;
			}else if(samples > 1){
				// Drop stale errors from the scene pass, then check the resolve.
				while(glGetError() != GL_NO_ERROR)
					;
				glBindFramebuffer(GL_DRAW_FRAMEBUFFER, s_resolveFbo);
				glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
				GLenum err = glGetError();
				if(err != GL_NO_ERROR){
					if(!s_problemLogged){
						REVC_LOG_ERROR("HdrPipeline: MSAA resolve failed (GL 0x%x), disabling HDR for this session",
							(unsigned)err);
						s_problemLogged = true;
					}
					s_hdrFailed = true;
					doComposite = false;
				}
				srcTex = s_resolveTex;
			}else{
				srcTex = (GLuint)sceneTex;
			}
			// Content probe from the resolved (non-multisample) scene.
			if(doComposite && !s_probeDone){
				GLuint probeFbo = (samples > 1) ? s_resolveFbo : (GLuint)sceneFbo;
				glBindFramebuffer(GL_READ_FRAMEBUFFER, probeFbo);
				while(glGetError() != GL_NO_ERROR)
					;
				glReadPixels(w / 2, h / 2, 1, 1, GL_RGBA, GL_FLOAT, prScene);
				glReadPixels(w / 2, h - 2, 1, 1, GL_RGBA, GL_FLOAT, prTop);
				if(glGetError() == GL_NO_ERROR)
					prOk = true;
			}
			rw::gl3::bindExternalFramebuffer(0);
		}

		if(doComposite){
			GLint prevVao = 0;
			glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &prevVao);
			glBindVertexArray(s_vao);
			glDisable(GL_DEPTH_TEST);
			glDisable(GL_BLEND);
			glDisable(GL_CULL_FACE);
			glDisable(GL_SCISSOR_TEST);
			glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
			glDepthMask(GL_FALSE);

			int32 bw = w / BLOOM_DIV, bh = h / BLOOM_DIV;

			// 2. Bright pass into bloom[0] (sampling the scene directly).
			glUseProgram(s_progBright);
			glActiveTexture(GL_TEXTURE0);
			glBindTexture(GL_TEXTURE_2D, srcTex);
			glUniform1i(glGetUniformLocation(s_progBright, "u_scene"), 0);
			glUniform2f(glGetUniformLocation(s_progBright, "u_texel"), 1.0f / (float)w, 1.0f / (float)h);
			rw::gl3::bindExternalFramebuffer(s_brightFbo[0]);
			glViewport(0, 0, bw, bh);
			glDrawArrays(GL_TRIANGLES, 0, 3);

			// 3. Separable gaussian blur, two ping-pong passes (H+V twice for
			//    a wide, soft glow around sun/headlights).
			glUseProgram(s_progBlur);
			GLint locSrc = glGetUniformLocation(s_progBlur, "u_src");
			GLint locDir = glGetUniformLocation(s_progBlur, "u_dir");
			glUniform1i(locSrc, 0);
			for(int pass = 0; pass < 2; pass++){
				rw::gl3::bindExternalFramebuffer(s_brightFbo[1]);
				glBindTexture(GL_TEXTURE_2D, s_brightTex[0]);
				glUniform2f(locDir, (1.6f + pass) / (float)bw, 0.0f);
				glViewport(0, 0, bw, bh);
				glDrawArrays(GL_TRIANGLES, 0, 3);

				rw::gl3::bindExternalFramebuffer(s_brightFbo[0]);
				glBindTexture(GL_TEXTURE_2D, s_brightTex[1]);
				glUniform2f(locDir, 0.0f, (1.6f + pass) / (float)bh);
				glViewport(0, 0, bw, bh);
				glDrawArrays(GL_TRIANGLES, 0, 3);
			}

			// 4. Composite onto the backbuffer (tonemap + bloom).
			rw::gl3::bindExternalFramebuffer(0);
			glViewport(0, 0, w, h);
			glUseProgram(s_progComposite);
			glActiveTexture(GL_TEXTURE0);
			glBindTexture(GL_TEXTURE_2D, srcTex);
			glUniform1i(glGetUniformLocation(s_progComposite, "u_scene"), 0);
			glActiveTexture(GL_TEXTURE1);
			glBindTexture(GL_TEXTURE_2D, s_brightTex[0]);
			glUniform1i(glGetUniformLocation(s_progComposite, "u_bloom"), 1);
			glUniform1f(glGetUniformLocation(s_progComposite, "u_bloomStrength"), 0.085f);
			glDrawArrays(GL_TRIANGLES, 0, 3);

			// Probe the final backbuffer pixel the user would actually see.
			if(!s_probeDone){
				while(glGetError() != GL_NO_ERROR)
					;
				glReadPixels(w / 2, h / 2, 1, 1, GL_RGBA, GL_FLOAT, prBack);
				(void)glGetError();
			}

			glActiveTexture(GL_TEXTURE0);
			glDepthMask(GL_TRUE);
			glBindVertexArray(prevVao > 0 ? (GLuint)prevVao : s_vao);
		}
	}

	if(!s_probeDone && prOk){
		s_probeDone = true;
		REVC_LOG_INFO("HdrPipeline: probe scene=(%.3f,%.3f,%.3f) top=(%.3f,%.3f,%.3f) backbuffer=(%.3f,%.3f,%.3f)",
			prScene[0], prScene[1], prScene[2],
			prTop[0], prTop[1], prTop[2],
			prBack[0], prBack[1], prBack[2]);
	}

	// 5. Put the camera back on the backbuffer and re-begin the update so
	//    Render2dStuff (HUD/menus) draws on top of the frame. Runs even when
	//    the composite was skipped so the HUD never lands on the scene raster.
	RwCameraEndUpdate(Scene.camera);
	RwCameraSetRaster(Scene.camera, s_savedColor);
	RwCameraSetZRaster(Scene.camera, s_savedZ);
	CVisibilityPlugins::SetRenderWareCamera(Scene.camera);
	RsCameraBeginUpdate(Scene.camera);
}

bool
IsActive(void)
{
	return s_active;
}

} // namespace HdrPipeline

#else // !RW_OPENGL || RW_GLES

#include "HdrPipeline.h"

namespace HdrPipeline
{
void BeginSceneFrame(void) {}
void Composite(void) {}
bool IsActive(void) { return false; }
}

#endif

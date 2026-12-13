#include "common.h"

#ifdef RW_OPENGL
#include <vector>
#include "main.h"
#include "RwHelper.h"
#include "Lights.h"
#include "Timecycle.h"
#include "FileMgr.h"
#include "Clock.h"
#include "Weather.h"
#include "TxdStore.h"
#include "Renderer.h"
#include "World.h"
#include "custompipes.h"
#include "custom/GraphicsBtx.h"
#if defined(CUSTOM_BPC_TEXDB) && defined(CUSTOM_MODELS)
#include "CustomModels.h"
#endif

#ifdef EXTENDED_PIPELINES

#ifndef LIBRW
#error "Need librw for EXTENDED_PIPELINES"
#endif

namespace CustomPipes {

static int32 u_viewVec;
static int32 u_rampStart;
static int32 u_rampEnd;
static int32 u_rimData;

static int32 u_lightMap;
static int32 u_brLightmap;
#if defined(CUSTOM_BPC_TEXDB) && defined(CUSTOM_MODELS)
static int32 u_terrainTileMult;
static int32 u_terrainLayerValid;
static int32 u_terrainFlipV;
static int32 u_terrainMaskAlpha;
static int32 u_terrainMaskFlipV;
static int32 u_terrainAlphaFade;
#endif

static int32 u_reflProps;
static int32 u_specDir;
static int32 u_specColor;
static int32 u_vehPaintProps;
static int32 u_vehReflParams;

#define U(i) currentShader->uniformLocations[i]

/*
 * Neo Vehicle pipe
 */

rw::gl3::Shader *neoVehicleShader;

static void
uploadSpecLights(void)
{
	using namespace rw::gl3;

	rw::RGBAf colors[1 + NUMEXTRADIRECTIONALS];
	struct {
		rw::V3d dir;
		float power;
	} dirs[1 + NUMEXTRADIRECTIONALS];
	memset(colors, 0, sizeof(colors));
	memset(dirs, 0, sizeof(dirs));
	for(int i = 0; i < 1+NUMEXTRADIRECTIONALS; i++)
		dirs[i].power = 1.0f;
	float power = Power.Get();
	Color speccol = SpecColor.Get();
	colors[0].red = speccol.r;
	colors[0].green = speccol.g;
	colors[0].blue = speccol.b;
	dirs[0].dir = pDirect->getFrame()->getLTM()->at;
	dirs[0].power = power;
	for(int i = 0; i < NUMEXTRADIRECTIONALS; i++){
		if(pExtraDirectionals[i]->getFlags() & rw::Light::LIGHTATOMICS){
			colors[1+i] = pExtraDirectionals[i]->color;
			dirs[1+i].dir = pExtraDirectionals[i]->getFrame()->getLTM()->at;
			dirs[1+i].power = power*2.0f;
		}
	}
	glUniform4fv(U(u_specDir), 1 + NUMEXTRADIRECTIONALS, (float*)&dirs);
	glUniform4fv(U(u_specColor), 1 + NUMEXTRADIRECTIONALS, (float*)&colors);
}

static void
vehicleRenderCB(rw::Atomic *atomic, rw::gl3::InstanceDataHeader *header)
{
	using namespace rw;
	using namespace rw::gl3;

	// The Neo vehicle callback replaces the stock GL3 pipeline's render callback,
	// so route vehicles through librw's cutout-aware depth-only pass explicitly.
	if(isShadowPass()){
		shadowRenderAtomic(atomic, header, false);
		return;
	}

	// TODO: make this less of a kludge
	if(VehiclePipeSwitch == VEHICLEPIPE_MATFX || (EnvMapTex == nil && EnvCubemapTex == 0)){
		matFXGlobals.pipelines[rw::platform]->render(atomic);
		return;
	}

	Material *m;

	rw::uint32 flags = atomic->geometry->flags;
	setWorldMatrix(atomic->getFrame()->getLTM());
	lightingCB(atomic);

	setupVertexInput(header);

	InstanceData *inst = header->inst;
	rw::int32 n = header->numMeshes;

	neoVehicleShader->use();

	// The shared u_eye vec4 comes from gl3::setViewMatrix. Do not upload a
	// conflicting vec3 uniform here (header.vert declares u_eye as vec4).
	uploadSpecLights();

	float reflProps[4];
	reflProps[0] = Fresnel.Get();
	reflProps[1] = SpecColor.Get().a;

	bool useCubemap = (!bRenderingEnvMap && EnvCubemapTex != 0);
	bindEnvCubemapStage(9, useCubemap ? EnvCubemapTex : 0);
	setTexture(1, bRenderingEnvMap ? nil : EnvMapTex);

	SetRenderState(SRCBLEND, BLENDONE);

	while(n--){
		m = inst->material;

		setMaterial(flags, m->color, m->surfaceProps, m->texture ? 1.0f : 0.0f);

		setTexture(0, m->texture);
		uint32 prevCull = rw::CULLBACK;
		bool restoreCull = false;
		setupBrMaterialForMesh(m, flags, &prevCull, &restoreCull);
		CustomMatExt *cext = GetCustomMatExt(m);
		float brEnvCoef = (cext && cext->hasSaEnv) ? cext->saShininess : m->surfaceProps.specular;
		rw::setEnvMapCoef(brEnvCoef);

		rw::SetRenderState(VERTEXALPHA, inst->vertexAlpha || m->color.alpha != 0xFF);

		reflProps[2] = m->surfaceProps.specular * VehicleShininess;
		reflProps[3] = m->surfaceProps.specular * VehicleSpecularity;
		glUniform4fv(U(u_reflProps), 1, reflProps);

		float paintProps[4] = {
			cext ? (float)cext->matRole : 0.0f,
			PaintClearcoat,
			PaintMetallic,
			PaintPearl
		};
		float reflParams[4] = {
			PaintRoughness,
			PaintFlakes,
			EnvReflectionMult,
			useCubemap ? 1.0f : 0.0f
		};
		glUniform4fv(U(u_vehPaintProps), 1, paintProps);
		glUniform4fv(U(u_vehReflParams), 1, reflParams);

		drawBrInstWithSmoothAlpha(header, inst, m);
		finishBrMaterialForMesh(prevCull, restoreCull);
		inst++;
	}

	setTexture(1, nil);
	bindEnvCubemapStage(9, 0);

	SetRenderState(SRCBLEND, BLENDSRCALPHA);

	teardownVertexInput(header);
}

void
CreateVehiclePipe(void)
{
	using namespace rw;
	using namespace rw::gl3;

	if(CFileMgr::LoadFile("neo/carTweakingTable.dat", work_buff, sizeof(work_buff), "r") <= 0)
		printf("Error: couldn't open 'neo/carTweakingTable.dat'\n");
	else{
		char *fp = (char*)work_buff;
		fp = ReadTweakValueTable(fp, Fresnel);
		fp = ReadTweakValueTable(fp, Power);
		fp = ReadTweakValueTable(fp, DiffColor);
		fp = ReadTweakValueTable(fp, SpecColor);
	}


	{
#include "shaders/obj/neoVehicle_frag.inc"
#include "shaders/obj/neoVehicle_vert.inc"
	const char *vs[] = { shaderDecl, "#define DIRECTIONALS\n#define POINTLIGHTS\n#define SPOTLIGHTS\n", header_vert_src, neoVehicle_vert_src, nil };
	const char *fs[] = { shaderDecl, header_frag_src, neoVehicle_frag_src, nil };
	neoVehicleShader = Shader::create(vs, fs);
	assert(neoVehicleShader);
	}


	rw::gl3::ObjPipeline *pipe = rw::gl3::ObjPipeline::create();
	pipe->instanceCB = rw::gl3::defaultInstanceCB;
	pipe->uninstanceCB = nil;
	pipe->renderCB = vehicleRenderCB;
	vehiclePipe = pipe;
}

void
DestroyVehiclePipe(void)
{
	if(neoVehicleShader){
		neoVehicleShader->destroy();
		neoVehicleShader = nil;
	}

	if(vehiclePipe){
		((rw::gl3::ObjPipeline*)vehiclePipe)->destroy();
		vehiclePipe = nil;
	}
}



/*
 * Neo World pipe
 */

rw::gl3::Shader *neoWorldShader;
#if defined(CUSTOM_BPC_TEXDB) && defined(CUSTOM_MODELS)
static rw::gl3::Shader *neoTerrainShader;

static const char *neoTerrain_vert_src =
"VSIN(ATTRIB_POS) vec3 in_pos;\n"
"VSOUT vec4 v_color;\n"
"VSOUT vec2 v_tex0;\n"
"VSOUT float v_fog;\n"
"VSOUT vec3 v_worldPos;\n"
"VSOUT vec3 v_worldNormal;\n"
"void main(void)\n"
"{\n"
"	vec4 Vertex = u_world * vec4(in_pos, 1.0);\n"
"	gl_Position = u_proj * u_view * Vertex;\n"
"	vec3 Normal = u_normalMat * in_normal;\n"
"	v_tex0 = in_tex0;\n"
"	if(u_atmosphere.x > 0.5 || u_surfProps.w >= 1.5){\n"
"		vec4 brCol = mix(in_weights, in_color, clamp(u_colorInterp.x, 0.0, 1.0));\n"
"		v_color = BR_EvalBuildingVertexColor(brCol, u_matColor, Vertex.xyz, Normal);\n"
"	}else{\n"
"		v_color = in_color;\n"
"		v_color.rgb += HemisphereAmbientVS(Normal, u_ambLight.rgb*surfAmbient);\n"
"		v_color.rgb += DoDynamicLight(Vertex.xyz, Normal)*surfDiffuse;\n"
"		v_color = clamp(v_color, 0.0, 1.0);\n"
"		v_color *= u_matColor;\n"
"	}\n"
"	v_worldPos = Vertex.xyz;\n"
"	v_worldNormal = Normal;\n"
"	v_fog = DoFogEye(Vertex.xyz);\n"
"}\n";

static const char *neoTerrain_frag_src =
"uniform sampler2D tex1;\n"
"uniform sampler2D tex2;\n"
"uniform sampler2D tex4;\n"
"uniform sampler2D tex6;\n"
"uniform sampler2D tex7;\n"
"uniform vec4 u_terrainTileMult;\n"
"uniform vec4 u_terrainLayerValid;\n"
"uniform vec4 u_terrainFlipV;\n"
"uniform float u_terrainMaskAlpha;\n"
"uniform float u_terrainMaskFlipV;\n"
"uniform float u_terrainAlphaFade;\n"
"FSIN vec4 v_color;\n"
"FSIN vec2 v_tex0;\n"
"FSIN float v_fog;\n"
"FSIN vec3 v_worldPos;\n"
"FSIN vec3 v_worldNormal;\n"
"void main(void)\n"
"{\n"
"	BR_CheckClipPlane(v_worldPos);\n"
"	vec2 maskUv = vec2(v_tex0.x, u_terrainMaskFlipV > 0.5 ? (1.0 - v_tex0.y) : v_tex0.y);\n"
"	vec4 m = texture(tex7, maskUv);\n"
"	float w3 = u_terrainMaskAlpha > 0.5 ? m.a : max(0.0, 1.0 - min(1.0, m.r + m.g + m.b));\n"
"	vec4 w = vec4(m.rgb, w3) * u_terrainLayerValid;\n"
"	float wSum = w.x + w.y + w.z + w.w;\n"
"	if(wSum <= 1.0e-4){\n"
"		if(u_terrainLayerValid.x > 0.5) w = vec4(1.0, 0.0, 0.0, 0.0);\n"
"		else if(u_terrainLayerValid.y > 0.5) w = vec4(0.0, 1.0, 0.0, 0.0);\n"
"		else if(u_terrainLayerValid.z > 0.5) w = vec4(0.0, 0.0, 1.0, 0.0);\n"
"		else w = vec4(0.0, 0.0, 0.0, 1.0);\n"
"	}else{\n"
"		w /= wSum;\n"
"	}\n"
"	vec2 baseTile = v_worldPos.xy * 0.2;\n"
"	vec3 splat = vec3(0.0);\n"
"	if(w.x > 0.005){\n"
"		vec2 uv0 = baseTile * u_terrainTileMult.x; if(u_terrainFlipV.x < 0.5) uv0.y = -uv0.y;\n"
"		splat += texture(tex1, uv0).rgb * w.x;\n"
"	}\n"
"	if(w.y > 0.005){\n"
"		vec2 uv1 = baseTile * u_terrainTileMult.y; if(u_terrainFlipV.y < 0.5) uv1.y = -uv1.y;\n"
"		splat += texture(tex2, uv1).rgb * w.y;\n"
"	}\n"
"	if(w.z > 0.005){\n"
"		vec2 uv2 = baseTile * u_terrainTileMult.z; if(u_terrainFlipV.z < 0.5) uv2.y = -uv2.y;\n"
"		splat += texture(tex4, uv2).rgb * w.z;\n"
"	}\n"
"	if(w.w > 0.005){\n"
"		vec2 uv3 = baseTile * u_terrainTileMult.w; if(u_terrainFlipV.w < 0.5) uv3.y = -uv3.y;\n"
"		splat += texture(tex6, uv3).rgb * w.w;\n"
"	}\n"
"	float visibility = AtmosphereVisibility(v_worldPos, v_fog);\n"
"	vec4 color;\n"
"	color.rgb = ShadeWorldSurfaceEx(splat, v_color.rgb, v_worldPos, v_worldNormal, visibility, 0.0);\n"
"	color.a = clamp(u_terrainAlphaFade, 0.0, 1.0);\n"
"	FRAGCOLOR(color);\n"
"}\n";
#endif

#if defined(CUSTOM_BPC_TEXDB) && defined(CUSTOM_MODELS)
static bool
IsGpuTerrainSplatMaterial(rw::Material *m)
{
	CCustomModels::GpuTerrainSplatInfo dummy;
	return neoTerrainShader != nil && m != nil && m->texture != nil &&
	       m->texture->raster != nil && CCustomModels::FindGpuTerrainSplat(m->texture, dummy);
}

static bool
TryRenderTerrainMesh(rw::gl3::InstanceDataHeader *header, rw::gl3::InstanceData *inst, rw::uint32 flags,
                     float alphaFade = 1.0f, bool manageVertexAlpha = true)
{
	using namespace rw;
	using namespace rw::gl3;

	Material *m = inst->material;
	CCustomModels::GpuTerrainSplatInfo splat;
	if(neoTerrainShader == nil || m == nil || m->texture == nil || m->texture->raster == nil ||
	   !CCustomModels::FindGpuTerrainSplat(m->texture, splat))
		return false;

	neoTerrainShader->use();
	RGBA color = { 255, 255, 255, 255 };
	setMaterial(flags, color, m->surfaceProps, (flags & rw::Geometry::PRELIT) ? 1.0f : 0.0f);
	bindSnowTextureStage();
	setTexture(7, m->texture);

	static const int stageUnits[4] = { 1, 2, 4, 6 };
	float valid4[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	float flip4[4]  = { 1.0f, 1.0f, 1.0f, 1.0f };
	for(int li = 0; li < 4; li++){
		Texture *lt = splat.layers[li];
		if(lt && lt->raster){
			if(lt->getAddressU() != Texture::WRAP) lt->setAddressU(Texture::WRAP);
			if(lt->getAddressV() != Texture::WRAP) lt->setAddressV(Texture::WRAP);
			setTexture(stageUnits[li], lt);
			valid4[li] = 1.0f;
			Gl3Raster *lr = GETGL3RASTEREXT(lt->raster);
			flip4[li] = lr->unflippedKtx ? 1.0f : 0.0f;
		}else{
			setTexture(stageUnits[li], nil);
		}
	}
	Gl3Raster *mr = GETGL3RASTEREXT(m->texture->raster);
	float maskHasAlpha = mr->hasAlpha ? 1.0f : 0.0f;
	float maskFlipV = mr->unflippedKtx ? 1.0f : 0.0f;
	float fade = alphaFade < 0.0f ? 0.0f : (alphaFade > 1.0f ? 1.0f : alphaFade);
	rw::gl3::setUniform(u_terrainTileMult, splat.scale);
	glUniform4fv(U(u_terrainLayerValid), 1, valid4);
	glUniform4fv(U(u_terrainFlipV), 1, flip4);
	glUniform1f(U(u_terrainMaskAlpha), maskHasAlpha);
	glUniform1f(U(u_terrainMaskFlipV), maskFlipV);
	glUniform1f(U(u_terrainAlphaFade), fade);

	if(manageVertexAlpha){
		bool useBlend = (fade < 0.999f);
		rw::SetRenderState(VERTEXALPHA, useBlend ? TRUE : FALSE);
		gl3::setAlphaBlend(useBlend);
	}
	drawInst(header, inst);
	setTexture(1, nil);
	setTexture(2, nil);
	setTexture(4, nil);
	setTexture(6, nil);
	setTexture(7, nil);
	return true;
}
#endif

static void
RenderNeoWorldMesh(rw::gl3::InstanceDataHeader *header, rw::gl3::InstanceData *inst,
                   rw::uint32 flags, rw::uint8 outAlpha, bool manageVertexAlpha, bool vertexAlphaVal)
{
	using namespace rw;
	using namespace rw::gl3;

	Material *m = inst->material;
	neoWorldShader->use();
	bool brLightmap = false;
	float lightfactor[4];

	if(MatFX::getEffects(m) == MatFX::DUAL){
		MatFX *matfx = MatFX::get(m);
		Texture *dualtex = matfx->getDualTexture();
		if(dualtex == nil)
			goto notex;
		setTexture(1, dualtex);
		brLightmap = graphicsbtx::IsMarkedLightmap(dualtex->mask);
		lightfactor[0] = lightfactor[1] = lightfactor[2] = WorldLightmapBlend.Get()*LightmapMult;
	}else{
	notex:
		setTexture(1, nil);
		lightfactor[0] = lightfactor[1] = lightfactor[2] = 0.0f;
	}
	lightfactor[3] = outAlpha/255.0f;
	glUniform4fv(U(u_lightMap), 1, lightfactor);
	glUniform1f(U(u_brLightmap), brLightmap ? 1.0f : 0.0f);

	RGBA color = { 255, 255, 255, outAlpha };
	float packedExtra = ((flags & rw::Geometry::PRELIT) ? 1.0f : 0.0f) +
	                    ((flags & rw::Geometry::LIGHT) ? 0.0f : 2.0f);
	setMaterial(color, m->surfaceProps, packedExtra);

	setTexture(0, m->texture);
	uint32 prevCull = rw::CULLBACK;
	bool restoreCull = false;
	setupBrMaterialForMesh(m, flags, &prevCull, &restoreCull);

	if(manageVertexAlpha)
		rw::SetRenderState(VERTEXALPHA, vertexAlphaVal);

	drawBrInstWithSmoothAlpha(header, inst, m);
	finishBrMaterialForMesh(prevCull, restoreCull);
	setTexture(1, nil);
}

static void
worldRenderCB(rw::Atomic *atomic, rw::gl3::InstanceDataHeader *header)
{
	using namespace rw;
	using namespace rw::gl3;

#if defined(CUSTOM_BPC_TEXDB) && defined(CUSTOM_MODELS)
	bool hasGpuTerrain = false;
	if(neoTerrainShader != nil){
		CCustomModels::GpuTerrainSplatInfo dummy;
		for(rw::uint32 mi = 0; mi < header->numMeshes; mi++){
			if(header->inst[mi].material &&
			   CCustomModels::FindGpuTerrainSplat(header->inst[mi].material->texture, dummy)){
				hasGpuTerrain = true;
				break;
			}
		}
	}
	if(!hasGpuTerrain && (!LightmapEnable || atomic->geometry->numTexCoordSets < 2)){
		gl3::defaultRenderCB(atomic, header);
		return;
	}
#else
	// A DUAL material alone is not a baked lightmap. The source geometry must
	// also contain the second UV set sampled by this pipeline.
	if(!LightmapEnable || atomic->geometry->numTexCoordSets < 2){
		gl3::defaultRenderCB(atomic, header);
		return;
	}
#endif

	Material *m;

	setWorldMatrix(atomic->getFrame()->getLTM());
	int32 vsBits = lightingCB(atomic);
#if !defined(CUSTOM_BPC_TEXDB) || !defined(CUSTOM_MODELS)
	(void)vsBits;
#endif

	setupVertexInput(header);

	InstanceData *inst = header->inst;
	rw::int32 n = header->numMeshes;

	while(n--){
		m = inst->material;
#if defined(CUSTOM_BPC_TEXDB) && defined(CUSTOM_MODELS)
		if(TryRenderTerrainMesh(header, inst, atomic->geometry->flags, m->color.alpha / 255.0f, true)){
			inst++;
			continue;
		}
		if(!LightmapEnable || atomic->geometry->numTexCoordSets < 2){
			setMaterial(atomic->geometry->flags, m->color, m->surfaceProps,
			            (atomic->geometry->flags & rw::Geometry::PRELIT) ? 1.0f : 0.0f);
			setTexture(0, m->texture);
			uint32 prevCull = rw::CULLBACK;
			bool restoreCull = false;
			setupBrMaterialForMesh(m, atomic->geometry->flags, &prevCull, &restoreCull);
			rw::SetRenderState(VERTEXALPHA, inst->vertexAlpha || m->color.alpha != 0xFF);
			if((vsBits & VSLIGHT_MASK) == 0){
				if(getAlphaTest()) defaultShader->use();
				else defaultShader_noAT->use();
			}else{
				if(getAlphaTest()) defaultShader_fullLight->use();
				else defaultShader_fullLight_noAT->use();
			}
			drawBrInstWithSmoothAlpha(header, inst, m);
			finishBrMaterialForMesh(prevCull, restoreCull);
			inst++;
			continue;
		}
#endif
		RenderNeoWorldMesh(header, inst, atomic->geometry->flags, m->color.alpha,
		                   true, inst->vertexAlpha || m->color.alpha != 0xFF);
		inst++;
	}
	teardownVertexInput(header);
}

void
CreateWorldPipe(void)
{
	using namespace rw;
	using namespace rw::gl3;

	if(CFileMgr::LoadFile("neo/worldTweakingTable.dat", work_buff, sizeof(work_buff), "r") <= 0)
		printf("Error: couldn't open 'neo/worldTweakingTable.dat'\n");
	else
		ReadTweakValueTable((char*)work_buff, WorldLightmapBlend);

	{
#include "shaders/obj/neoWorldVC_frag.inc"
#include "shaders/obj/default_UV2_vert.inc"
	const char *vs[] = { shaderDecl, "#define DIRECTIONALS\n#define POINTLIGHTS\n#define SPOTLIGHTS\n", header_vert_src, default_UV2_vert_src, nil };
	const char *fs[] = { shaderDecl, header_frag_src, neoWorldVC_frag_src, nil };
	neoWorldShader = Shader::create(vs, fs);
	assert(neoWorldShader);
	}
#if defined(CUSTOM_BPC_TEXDB) && defined(CUSTOM_MODELS)
	{
	const char *tvs[] = { shaderDecl, "#define DIRECTIONALS\n#define POINTLIGHTS\n#define SPOTLIGHTS\n", header_vert_src, neoTerrain_vert_src, nil };
	const char *tfs[] = { shaderDecl, header_frag_src, neoTerrain_frag_src, nil };
	neoTerrainShader = Shader::create(tvs, tfs);
	}
#endif


	rw::gl3::ObjPipeline *pipe = rw::gl3::ObjPipeline::create();
	pipe->instanceCB = rw::gl3::defaultInstanceCB;
	pipe->uninstanceCB = nil;
	pipe->renderCB = worldRenderCB;
	worldPipe = pipe;
}

void
DestroyWorldPipe(void)
{
	if(neoWorldShader){
		neoWorldShader->destroy();
		neoWorldShader = nil;
	}
#if defined(CUSTOM_BPC_TEXDB) && defined(CUSTOM_MODELS)
	if(neoTerrainShader){
		neoTerrainShader->destroy();
		neoTerrainShader = nil;
	}
#endif

	if(worldPipe){
		((rw::gl3::ObjPipeline*)worldPipe)->destroy();
		worldPipe = nil;
	}
}




/*
 * Neo Gloss pipe
 */

rw::gl3::Shader *neoGlossShader;

static void
glossRenderCB(rw::Atomic *atomic, rw::gl3::InstanceDataHeader *header)
{
	using namespace rw;
	using namespace rw::gl3;

	worldRenderCB(atomic, header);
	if(!GlossEnable)
		return;

	Material *m;

	setupVertexInput(header);

	InstanceData *inst = header->inst;
	rw::int32 n = header->numMeshes;

	neoGlossShader->use();

	// gl3::setViewMatrix supplies the shared u_eye to this shader as well.
	float reflProps[4];
	reflProps[0] = GlossMult;
	reflProps[1] = 0.0f;
	reflProps[2] = 0.0f;
	reflProps[3] = 0.0f;
	glUniform4fv(U(u_reflProps), 1, reflProps);

	SetRenderState(VERTEXALPHA, TRUE);
	SetRenderState(SRCBLEND, BLENDONE);
	SetRenderState(DESTBLEND, BLENDONE);
	SetRenderState(ZWRITEENABLE, FALSE);
	SetRenderState(ALPHATESTFUNC, ALPHAALWAYS);

	while(n--){
		m = inst->material;

		RGBA color = { 255, 255, 255, m->color.alpha };
		setMaterial(color, m->surfaceProps);

		if(m->texture){
			Texture *tex = GetGlossTex(m);
			if(tex){
				setTexture(0, tex);
				drawInst(header, inst);
			}
		}
		inst++;
	}

	SetRenderState(ZWRITEENABLE, TRUE);
	SetRenderState(ALPHATESTFUNC, ALPHAGREATEREQUAL);
	SetRenderState(SRCBLEND, BLENDSRCALPHA);
	SetRenderState(DESTBLEND, BLENDINVSRCALPHA);

	teardownVertexInput(header);
}

void
CreateGlossPipe(void)
{
	using namespace rw;
	using namespace rw::gl3;

	{
#include "shaders/obj/neoGloss_frag.inc"
#include "shaders/obj/neoGloss_vert.inc"
	const char *vs[] = { shaderDecl, header_vert_src, neoGloss_vert_src, nil };
	const char *fs[] = { shaderDecl, header_frag_src, neoGloss_frag_src, nil };
	neoGlossShader = Shader::create(vs, fs);
	assert(neoGlossShader);
	}

	rw::gl3::ObjPipeline *pipe = rw::gl3::ObjPipeline::create();
	pipe->instanceCB = rw::gl3::defaultInstanceCB;
	pipe->uninstanceCB = nil;
	pipe->renderCB = glossRenderCB;
	glossPipe = pipe;
}

void
DestroyGlossPipe(void)
{
	if(neoGlossShader){
		neoGlossShader->destroy();
		neoGlossShader = nil;
	}

	if(glossPipe){
		((rw::gl3::ObjPipeline*)glossPipe)->destroy();
		glossPipe = nil;
	}
}



/*
 * Neo Rim pipes
 */

rw::gl3::Shader *neoRimShader;
rw::gl3::Shader *neoRimSkinShader;

static void
uploadRimData(bool enable)
{
	using namespace rw;
	using namespace rw::gl3;

	V3d viewVec = rw::engine->currentCamera->getFrame()->getLTM()->at;
	glUniform3fv(U(u_viewVec), 1, (float*)&viewVec);
	float rimData[4];
	rimData[0] = Offset.Get();
	rimData[1] = Scale.Get();
	if(enable)
		rimData[2] = Scaling.Get()*RimlightMult;
	else
		rimData[2] = 0.0f;
	rimData[3] = 0.0f;
	glUniform3fv(U(u_rimData), 1, rimData);
	Color col = RampStart.Get();
	glUniform4fv(U(u_rampStart), 1, (float*)&col);
	col = RampEnd.Get();
	glUniform4fv(U(u_rampEnd), 1, (float*)&col);
}

static void
rimSkinRenderCB(rw::Atomic *atomic, rw::gl3::InstanceDataHeader *header)
{
	using namespace rw;
	using namespace rw::gl3;

	if(!RimlightEnable){
		gl3::skinRenderCB(atomic, header);
		return;
	}

	Material *m;

	rw::uint32 flags = atomic->geometry->flags;
	setWorldMatrix(atomic->getFrame()->getLTM());
	lightingCB(atomic);

	setupVertexInput(header);

	InstanceData *inst = header->inst;
	rw::int32 n = header->numMeshes;

	neoRimSkinShader->use();

	uploadRimData(atomic->geometry->flags & Geometry::LIGHT);

	uploadSkinMatrices(atomic);

	while(n--){
		m = inst->material;

		setMaterial(flags, m->color, m->surfaceProps, (flags & Geometry::PRELIT) ? 1.0f : 0.0f);

		setTexture(0, m->texture);
		uint32 prevCull = rw::CULLBACK;
		bool restoreCull = false;
		setupBrMaterialForMesh(m, flags, &prevCull, &restoreCull);

		rw::SetRenderState(VERTEXALPHA, inst->vertexAlpha || m->color.alpha != 0xFF);

		drawBrInstWithSmoothAlpha(header, inst, m);
		finishBrMaterialForMesh(prevCull, restoreCull);
		inst++;
	}
	teardownVertexInput(header);
}

static void
rimRenderCB(rw::Atomic *atomic, rw::gl3::InstanceDataHeader *header)
{
	using namespace rw;
	using namespace rw::gl3;

	if(!RimlightEnable){
		gl3::defaultRenderCB(atomic, header);
		return;
	}

	Material *m;

	rw::uint32 flags = atomic->geometry->flags;
	setWorldMatrix(atomic->getFrame()->getLTM());
	lightingCB(atomic);

	setupVertexInput(header);

	InstanceData *inst = header->inst;
	rw::int32 n = header->numMeshes;

	neoRimShader->use();

	uploadRimData(atomic->geometry->flags & Geometry::LIGHT);

	while(n--){
		m = inst->material;

		setMaterial(flags, m->color, m->surfaceProps, (flags & Geometry::PRELIT) ? 1.0f : 0.0f);

		setTexture(0, m->texture);
		uint32 prevCull = rw::CULLBACK;
		bool restoreCull = false;
		setupBrMaterialForMesh(m, flags, &prevCull, &restoreCull);

		rw::SetRenderState(VERTEXALPHA, inst->vertexAlpha || m->color.alpha != 0xFF);

		drawBrInstWithSmoothAlpha(header, inst, m);
		finishBrMaterialForMesh(prevCull, restoreCull);
		inst++;
	}
	teardownVertexInput(header);
}

void
CreateRimLightPipes(void)
{
	using namespace rw::gl3;

	if(CFileMgr::LoadFile("neo/rimTweakingTable.dat", work_buff, sizeof(work_buff), "r") <= 0)
		printf("Error: couldn't open 'neo/rimTweakingTable.dat'\n");
	else{
		char *fp = (char*)work_buff;
		fp = ReadTweakValueTable(fp, RampStart);
		fp = ReadTweakValueTable(fp, RampEnd);
		fp = ReadTweakValueTable(fp, Offset);
		fp = ReadTweakValueTable(fp, Scale);
		fp = ReadTweakValueTable(fp, Scaling);
	}

	{
#include "shaders/obj/simple_frag.inc"
#include "shaders/obj/neoRimSkin_vert.inc"
	const char *vs[] = { shaderDecl, "#define DIRECTIONALS\n#define POINTLIGHTS\n#define SPOTLIGHTS\n", header_vert_src, neoRimSkin_vert_src, nil };
	const char *fs[] = { shaderDecl, "#define BRMATERIAL\n#define BRSKIN\n", header_frag_src, simple_frag_src, nil };
	neoRimSkinShader = Shader::create(vs, fs);
	assert(neoRimSkinShader);
	}

	{
#include "shaders/obj/simple_frag.inc"
#include "shaders/obj/neoRim_vert.inc"
	const char *vs[] = { shaderDecl, "#define DIRECTIONALS\n#define POINTLIGHTS\n#define SPOTLIGHTS\n", header_vert_src, neoRim_vert_src, nil };
	const char *fs[] = { shaderDecl, "#define BRMATERIAL\n", header_frag_src, simple_frag_src, nil };
	neoRimShader = Shader::create(vs, fs);
	assert(neoRimShader);
	}


	rw::gl3::ObjPipeline *pipe = rw::gl3::ObjPipeline::create();
	pipe->instanceCB = rw::gl3::defaultInstanceCB;
	pipe->uninstanceCB = nil;
	pipe->renderCB = rimRenderCB;
	rimPipe = pipe;

	pipe = rw::gl3::ObjPipeline::create();
	pipe->instanceCB = rw::gl3::skinInstanceCB;
	pipe->uninstanceCB = nil;
	pipe->renderCB = rimSkinRenderCB;
	rimSkinPipe = pipe;
}

void
DestroyRimLightPipes(void)
{
	if(neoRimShader){
		neoRimShader->destroy();
		neoRimShader = nil;
	}

	if(neoRimSkinShader){
		neoRimSkinShader->destroy();
		neoRimSkinShader = nil;
	}

	if(rimPipe){
		((rw::gl3::ObjPipeline*)rimPipe)->destroy();
		rimPipe = nil;
	}

	if(rimSkinPipe){
		((rw::gl3::ObjPipeline*)rimSkinPipe)->destroy();
		rimSkinPipe = nil;
	}
}



void
CustomPipeRegisterGL(void)
{
	u_viewVec = rw::gl3::registerUniform("u_viewVec");
	u_rampStart = rw::gl3::registerUniform("u_rampStart");
	u_rampEnd = rw::gl3::registerUniform("u_rampEnd");
	u_rimData = rw::gl3::registerUniform("u_rimData");

	u_lightMap = rw::gl3::registerUniform("u_lightMap");
	u_brLightmap = rw::gl3::registerUniform("u_brLightmap");
#if defined(CUSTOM_BPC_TEXDB) && defined(CUSTOM_MODELS)
	u_terrainTileMult = rw::gl3::registerUniform("u_terrainTileMult", rw::gl3::UNIFORM_VEC4);
	u_terrainLayerValid = rw::gl3::registerUniform("u_terrainLayerValid");
	u_terrainFlipV = rw::gl3::registerUniform("u_terrainFlipV");
	u_terrainMaskAlpha = rw::gl3::registerUniform("u_terrainMaskAlpha");
	u_terrainMaskFlipV = rw::gl3::registerUniform("u_terrainMaskFlipV");
	u_terrainAlphaFade = rw::gl3::registerUniform("u_terrainAlphaFade");
#endif

	// u_eye is owned by librw (vec4). Registering it here as an unmanaged
	// uniform would conflict with gl3::initOpenGL's typed registration.
	u_reflProps = rw::gl3::registerUniform("u_reflProps");
	u_specDir = rw::gl3::registerUniform("u_specDir");
	u_specColor = rw::gl3::registerUniform("u_specColor");
	u_vehPaintProps = rw::gl3::registerUniform("u_vehPaintProps");
	u_vehReflParams = rw::gl3::registerUniform("u_vehReflParams");
}


}

#endif

#ifdef NEW_RENDERER
#ifndef LIBRW
#error "Need librw for NEW_PIPELINES"
#endif

namespace WorldRender
{

struct BuildingInst
{
	rw::Matrix matrix;
	rw::gl3::InstanceDataHeader *instHeader;
	rw::uint32 flags;
	uint8 numTexCoordSets;
	uint8 fadeAlpha;
	bool lighting;
};
static std::vector<BuildingInst> blendInsts[3];
int numBlendInsts[3];

static RwRGBAReal black;

static BuildingInst *
AllocBlendInstSlot(int pass)
{
	if(pass < 0 || pass >= 3)
		return nil;
	size_t idx = (size_t)numBlendInsts[pass];
	if(idx >= blendInsts[pass].size()){
		size_t newCap = blendInsts[pass].empty() ? 2048u : blendInsts[pass].size() * 2u;
		if(newCap <= idx)
			newCap = idx + 1u;
		blendInsts[pass].resize(newCap);
	}
	return &blendInsts[pass][idx];
}

static bool
IsTextureTransparent(RwTexture *tex)
{
	if(tex == nil || tex->raster == nil)
		return false;
	return PLUGINOFFSET(rw::gl3::Gl3Raster, tex->raster, rw::gl3::nativeRasterOffset)->hasAlpha;
}

// Render all opaque meshes and put atomics that needs blending
// into the deferred list.
void
AtomicFirstPass(RpAtomic *atomic, int pass)
{
	using namespace rw;
	using namespace rw::gl3;

	if(atomic == nil || atomic->geometry == nil)
		return;
	if(!(atomic->geometry->flags & rw::Geometry::NATIVE) &&
	   (atomic->geometry->meshHeader == nil || atomic->geometry->meshHeader->totalIndices == 0))
		return;

	BuildingInst *building = AllocBlendInstSlot(pass);
	if(building == nil)
		return;

	atomic->getPipeline()->instance(atomic);
	building->instHeader = (gl3::InstanceDataHeader*)atomic->geometry->instData;
	if(building->instHeader == nil)
		return;
	assert(building->instHeader->platform == PLATFORM_GL3);
	building->flags = atomic->geometry->flags;
	building->numTexCoordSets = (uint8)atomic->geometry->numTexCoordSets;
	building->fadeAlpha = 255;
	building->lighting = !!(atomic->geometry->flags & rw::Geometry::LIGHT);
	rw::uint32 flags = building->flags;

	WorldLights lights;
	lights.numAmbients = 1;
	lights.numDirectionals = 0;
	lights.numLocals = 0;
	if(building->lighting)
		lights.ambient = pAmbient->color;
	else
		lights.ambient = black;

	bool setupDone = false;
	bool defer = false;
	building->matrix = *atomic->getFrame()->getLTM();

	InstanceData *inst = building->instHeader->inst;
	for(rw::uint32 i = 0; i < building->instHeader->numMeshes; i++, inst++){
		Material *m = inst->material;
		bool isTerrainSplat = false;
#if defined(EXTENDED_PIPELINES) && defined(CUSTOM_BPC_TEXDB) && defined(CUSTOM_MODELS)
		isTerrainSplat = CustomPipes::IsGpuTerrainSplatMaterial(m);
#endif

		// For terrain splat masks, the mask alpha channel encodes layer 4 weight,
		// not transparency; keep opaque terrain meshes in the first pass.
		if(inst->vertexAlpha || m->color.alpha != 255 ||
		   (!isTerrainSplat && IsTextureTransparent(m->texture))){
			defer = true;
			continue;
		}

		// alright we're rendering this atomic
		if(!setupDone){
			setWorldMatrix(&building->matrix);
			setupVertexInput(building->instHeader);
			setLights(&lights);
			setupDone = true;
		}

#if defined(EXTENDED_PIPELINES) && defined(CUSTOM_BPC_TEXDB) && defined(CUSTOM_MODELS)
		if(CustomPipes::TryRenderTerrainMesh(building->instHeader, inst, flags))
			continue;
#endif
#ifdef EXTENDED_PIPELINES
		if(CustomPipes::neoWorldShader != nil && CustomPipes::LightmapEnable &&
		   building->numTexCoordSets >= 2 && rw::MatFX::getEffects(m) == rw::MatFX::DUAL){
			CustomPipes::RenderNeoWorldMesh(building->instHeader, inst, flags, m->color.alpha, true, false);
			continue;
		}
#endif

		setMaterial(flags, m->color, m->surfaceProps,
		            (flags & rw::Geometry::PRELIT) ? 1.0f : 0.0f);

		setTexture(0, m->texture);
		uint32 prevCull = rw::CULLBACK;
		bool restoreCull = false;
		setupBrMaterialForMesh(m, flags, &prevCull, &restoreCull);

		rw::SetRenderState(VERTEXALPHA, FALSE);
		const BrMaterialExt *brmat = getBrMaterialExt(m);
		bool useAlphaTest = getAlphaTest() || (brmat && (brmat->flags & BR_MATF_SMOOTH_ALPHA));
		if(useAlphaTest)
			defaultShader->use();
		else
			defaultShader_noAT->use();

		drawBrInstWithSmoothAlpha(building->instHeader, inst, m);
		finishBrMaterialForMesh(prevCull, restoreCull);
	}
	if(setupDone)
		teardownVertexInput(building->instHeader);
	if(defer)
		numBlendInsts[pass]++;
}

void
AtomicFullyTransparent(RpAtomic *atomic, int pass, int fadeAlpha)
{
	using namespace rw;
	using namespace rw::gl3;

	if(atomic == nil || atomic->geometry == nil)
		return;
	if(!(atomic->geometry->flags & rw::Geometry::NATIVE) &&
	   (atomic->geometry->meshHeader == nil || atomic->geometry->meshHeader->totalIndices == 0))
		return;

	BuildingInst *building = AllocBlendInstSlot(pass);
	if(building == nil)
		return;

	atomic->getPipeline()->instance(atomic);
	building->instHeader = (gl3::InstanceDataHeader*)atomic->geometry->instData;
	if(building->instHeader == nil)
		return;
	assert(building->instHeader->platform == PLATFORM_GL3);
	building->flags = atomic->geometry->flags;
	building->numTexCoordSets = (uint8)atomic->geometry->numTexCoordSets;
	building->fadeAlpha = fadeAlpha;
	building->lighting = !!(atomic->geometry->flags & rw::Geometry::LIGHT);
	building->matrix = *atomic->getFrame()->getLTM();
	numBlendInsts[pass]++;
}

void
RenderBlendPass(int pass)
{
	using namespace rw;
	using namespace rw::gl3;

	WorldLights lights;
	lights.numAmbients = 1;
	lights.numDirectionals = 0;
	lights.numLocals = 0;

	int i;
	for(i = 0; i < numBlendInsts[pass]; i++){
		BuildingInst *building = &blendInsts[pass][i];

		setupVertexInput(building->instHeader);
		setWorldMatrix(&building->matrix);
		if(building->lighting)
			lights.ambient = pAmbient->color;
		else
			lights.ambient = black;
		setLights(&lights);

		InstanceData *inst = building->instHeader->inst;
		for(rw::uint32 j = 0; j < building->instHeader->numMeshes; j++, inst++){
			Material *m = inst->material;
			bool isTerrainSplat = false;
#if defined(EXTENDED_PIPELINES) && defined(CUSTOM_BPC_TEXDB) && defined(CUSTOM_MODELS)
			isTerrainSplat = CustomPipes::IsGpuTerrainSplatMaterial(m);
#endif
			if(!inst->vertexAlpha && m->color.alpha == 255 &&
			   (isTerrainSplat || !IsTextureTransparent(m->texture)) && building->fadeAlpha == 255)
				continue;	// already done this one

			rw::RGBA color = m->color;
			color.alpha = (color.alpha * building->fadeAlpha)/255;

#if defined(EXTENDED_PIPELINES) && defined(CUSTOM_BPC_TEXDB) && defined(CUSTOM_MODELS)
			if(CustomPipes::TryRenderTerrainMesh(building->instHeader, inst, building->flags, color.alpha / 255.0f, false))
				continue;
#endif

#ifdef EXTENDED_PIPELINES
			if(CustomPipes::neoWorldShader != nil && CustomPipes::LightmapEnable &&
			   building->numTexCoordSets >= 2 && rw::MatFX::getEffects(m) == rw::MatFX::DUAL){
				CustomPipes::RenderNeoWorldMesh(building->instHeader, inst, building->flags, color.alpha, false, false);
				continue;
			}
#endif

			float packedExtra = ((building->flags & rw::Geometry::PRELIT) ? 1.0f : 0.0f) +
			                    ((building->flags & rw::Geometry::LIGHT) ? 0.0f : 2.0f);
			setMaterial(color, m->surfaceProps, packedExtra);	// always modulate here

			setTexture(0, m->texture);
			uint32 prevCull = rw::CULLBACK;
			bool restoreCull = false;
			setupBrMaterialForMesh(m, building->flags, &prevCull, &restoreCull);

			const BrMaterialExt *brmat = getBrMaterialExt(m);
			bool useAlphaTest = getAlphaTest() || (brmat && (brmat->flags & BR_MATF_SMOOTH_ALPHA));
			if(useAlphaTest)
				defaultShader->use();
			else
				defaultShader_noAT->use();

			drawBrInstWithSmoothAlpha(building->instHeader, inst, m);
			finishBrMaterialForMesh(prevCull, restoreCull);
		}
		teardownVertexInput(building->instHeader);
	}
}
}
#endif

#endif

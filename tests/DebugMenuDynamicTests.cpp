#include "common.h"
#include "Pad.h"
#include "ControllerConfig.h"
#include "Timer.h"
#include "RwHelper.h"
#include "rtcharse.h"
#include "debugmenu.h"

#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#ifdef DEBUGMENU

// Minimal Pad/Controller/Timer/RW stubs for exercising src/extras/debugmenu.cpp directly.
uint32 CTimer::m_snTimeInMilliseconds = 0;

CMouseControllerState::CMouseControllerState() { Clear(); }
void CMouseControllerState::Clear()
{
	LMB = RMB = MMB = WHEELUP = WHEELDN = MXB1 = MXB2 = false;
	_pad0 = 0;
	x = y = 0.0f;
}
CControllerConfigManager::CControllerConfigManager() {}

CMouseControllerState CPad::OldMouseControllerState;
CMouseControllerState CPad::NewMouseControllerState;
CMousePointerStateHelper MousePointerStateHelper;
static CPad g_stubPad0;
CPad *CPad::GetPad(int32) { return &g_stubPad0; }

CControllerConfigManager ControlsManager;
static bool g_keysDown[1280];
static bool g_keysJustDown[1280];

static int KeyIdx(RsKeyCodes k)
{
	int v = (int)k;
	return (v >= 0 && v < 1280) ? v : 1279;
}
bool CControllerConfigManager::GetIsKeyboardKeyDown(RsKeyCodes k) { return g_keysDown[KeyIdx(k)]; }
bool CControllerConfigManager::GetIsKeyboardKeyJustDown(RsKeyCodes k) { return g_keysJustDown[KeyIdx(k)]; }

void re3_assert(const char *, const char *, unsigned int, const char *) { std::abort(); }
void OpenCharsetSafe() {}

static int g_dummyImage[4];
static int g_dummyRaster[4];
static int g_dummyCharset[4];
static int g_dummyCamera[4];

RwImage *RwImageCreate(RwInt32 w, RwInt32, RwInt32) { g_dummyImage[0] = w; return (RwImage*)g_dummyImage; }
RwBool RwImageDestroy(RwImage *) { return TRUE; }
RwInt32 RwImageGetWidth(const RwImage *) { return 16; }
RwImage *RwImageSetPixels(RwImage *img, RwUInt8 *) { return img; }
RwImage *RwImageSetStride(RwImage *img, RwInt32) { return img; }
RwImage *RwImageFindRasterFormat(RwImage *img, RwInt32, RwInt32 *w, RwInt32 *h, RwInt32 *d, RwInt32 *f)
{
	if(w) *w = 16;
	if(h) *h = 16;
	if(d) *d = 32;
	if(f) *f = 0;
	return img;
}
RwRaster *RwRasterCreate(RwInt32, RwInt32, RwInt32, RwInt32) { return (RwRaster*)g_dummyRaster; }
RwBool RwRasterDestroy(RwRaster *) { return TRUE; }
RwRaster *RwRasterSetFromImage(RwRaster *r, RwImage *) { return r; }
RwInt32 RwRasterGetWidth(const RwRaster *) { return 1280; }
RwInt32 RwRasterGetHeight(const RwRaster *) { return 720; }
RwCamera *RwCameraGetCurrentCamera(void) { return (RwCamera*)g_dummyCamera; }
RwRaster *RwCameraGetRaster(const RwCamera *) { return (RwRaster*)g_dummyRaster; }
RwReal RwCameraGetNearClipPlane(const RwCamera *) { return 0.1f; }
RwBool RwRenderStateSet(RwRenderState, void *) { return TRUE; }

RtCharset *RtCharsetCreate(const RwRGBA *, const RwRGBA *) { return (RtCharset*)g_dummyCharset; }
RwBool RtCharsetDestroy(RtCharset *) { return TRUE; }
RtCharset *RtCharsetGetDesc(RtCharset *c, RtCharsetDesc *desc)
{
	if(desc){
		desc->width = 8;
		desc->height = 14;
		desc->width_internal = 8;
	}
	return c;
}
RtCharset *RtCharsetPrintBuffered(RtCharset *c, const RwChar *, RwInt32, RwInt32, RwBool) { return c; }
RwBool RtCharsetBufferFlush(void) { return TRUE; }

RwReal RwIm2DGetNearScreenZ(void) { return 0.0f; }
RwBool RwIm2DRenderIndexedPrimitive(RwPrimitiveType, RwIm2DVertex *, RwInt32, RwImVertexIndex *, RwInt32) { return TRUE; }
void RwIm2DVertexSetCameraZ(RwIm2DVertex *, RwReal) {}
void RwIm2DVertexSetRecipCameraZ(RwIm2DVertex *, RwReal) {}
void RwIm2DVertexSetScreenX(RwIm2DVertex *, RwReal) {}
void RwIm2DVertexSetScreenY(RwIm2DVertex *, RwReal) {}
void RwIm2DVertexSetScreenZ(RwIm2DVertex *, RwReal) {}
void RwIm2DVertexSetU(RwIm2DVertex *, RwReal, RwReal) {}
void RwIm2DVertexSetV(RwIm2DVertex *, RwReal, RwReal) {}
void RwIm2DVertexSetIntRGBA(RwIm2DVertex *, RwUInt8, RwUInt8, RwUInt8, RwUInt8) {}

static void ClearKeys()
{
	std::memset(g_keysDown, 0, sizeof(g_keysDown));
	std::memset(g_keysJustDown, 0, sizeof(g_keysJustDown));
	CPad::OldMouseControllerState = CMouseControllerState();
	CPad::NewMouseControllerState = CMouseControllerState();
}

static void PressCtrlM()
{
	ClearKeys();
	g_keysDown[KeyIdx(rsLCTRL)] = true;
	g_keysJustDown[KeyIdx((RsKeyCodes)'M')] = true;
	DebugMenuProcess();
	ClearKeys();
}

static int g_openCalls = 0;
static int g_cmdCalls = 0;
static int g_varCalls = 0;
static int32 g_partChoice = 0;
static int32 g_otherVar = 1;

static void OnOpen()
{
	g_openCalls++;
}

static void OnCmdTrigger()
{
	g_cmdCalls++;
}

static void OnVarChanged()
{
	g_varCalls++;
}

static void OnSelfClearingCmd()
{
	g_cmdCalls++;
	DebugMenuClearMenu("Vehicle Tuning|Compatible Parts");
	static const char *rebuilt[] = { "Stock", "bnt_b_sq" };
	DebugMenuEntry *e = DebugMenuAddVar("Vehicle Tuning|Compatible Parts", "Bonnet",
		&g_partChoice, OnVarChanged, 1, 0, 1, rebuilt);
	DebugMenuEntrySetWrap(e, true);
}

int main()
{
	static const char *slotOpts1[] = { "Stock", "spl_b_bab_m", "spl_b_bbr_m" };
	static const char *slotOpts2[] = { "Stock", "wg_l_b_s" };

	DebugMenuSetOnOpenCallback(OnOpen);

	DebugMenuAddCmd("Vehicle Tuning", "Refresh Catalog", OnCmdTrigger);
	DebugMenuEntry *spoiler = DebugMenuAddVar("Vehicle Tuning|Compatible Parts",
		"Spoiler", &g_partChoice, OnVarChanged, 1, 0, 2, slotOpts1);
	DebugMenuEntrySetWrap(spoiler, true);
	DebugMenuAddVar("Vehicle Tuning|Compatible Parts",
		"Sideskirt", &g_otherVar, nil, 1, 0, 1, slotOpts2);
	DebugMenuAddCmd("Vehicle Tuning|Compatible Parts", "Quick Action", OnSelfClearingCmd);

	// 1. Opening with Ctrl+M invokes onOpenCallback once; closing does not.
	assert(g_openCalls == 0);
	PressCtrlM();
	assert(g_openCalls == 1);
	DebugMenuRender();

	PressCtrlM(); // close
	assert(g_openCalls == 1);

	PressCtrlM(); // open again
	assert(g_openCalls == 2);

	// 2. Navigate into Vehicle Tuning (top entry) -> Compatible Parts -> select and activate cmd.
	g_keysJustDown[KeyIdx(rsENTER)] = true; // enter Vehicle Tuning
	DebugMenuRender();
	ClearKeys();

	g_keysJustDown[KeyIdx(rsDOWN)] = true; // move past "Refresh Catalog" to "Compatible Parts"
	DebugMenuRender();
	ClearKeys();

	g_keysJustDown[KeyIdx(rsENTER)] = true; // enter "Compatible Parts"
	DebugMenuRender();
	ClearKeys();

	// Select Spoiler and bump it right -> wrap works (0 -> 1 -> 2 -> 0) and trigger callback fires
	g_keysJustDown[KeyIdx(rsRIGHT)] = true;
	DebugMenuRender();
	ClearKeys();
	assert(g_partChoice == 1);
	assert(g_varCalls == 1);

	g_keysJustDown[KeyIdx(rsRIGHT)] = true;
	DebugMenuRender();
	ClearKeys();
	assert(g_partChoice == 2);
	assert(g_varCalls == 2);

	g_keysJustDown[KeyIdx(rsRIGHT)] = true;
	DebugMenuRender();
	ClearKeys();
	assert(g_partChoice == 0);
	assert(g_varCalls == 3);

	// Move mouse over the submenu area so mouseOverMenu / mouseOverEntry are populated
	CPad::NewMouseControllerState.x = 260.0f;
	CPad::NewMouseControllerState.y = 95.0f;
	DebugMenuProcess();
	DebugMenuRender();
	ClearKeys();

	// Move down to "Quick Action" (which clears Compatible Parts from inside processInput/rsENTER!)
	g_keysJustDown[KeyIdx(rsDOWN)] = true;
	DebugMenuRender();
	ClearKeys();
	g_keysJustDown[KeyIdx(rsDOWN)] = true;
	DebugMenuRender();
	ClearKeys();

	// Fire MENUVAR_CMD via rsENTER (new feature) while inside the cleared submenu
	g_keysJustDown[KeyIdx(rsENTER)] = true;
	DebugMenuRender();
	ClearKeys();
	assert(g_cmdCalls == 1);

	// Re-render after DebugMenuClearMenu moved activeMenu safely to parent; no UAF under ASan
	DebugMenuRender();

	// Clear again directly and ensure mouse/active state stays safe
	DebugMenuClearMenu("Vehicle Tuning|Compatible Parts");
	DebugMenuClearMenu("NonExistent|Submenu");
	DebugMenuRender();

	// Also verify Refresh Catalog command in parent menu responds to rsENTER
	g_keysJustDown[KeyIdx(rsUP)] = true;
	DebugMenuRender();
	ClearKeys();
	g_keysJustDown[KeyIdx(rsENTER)] = true;
	DebugMenuRender();
	ClearKeys();
	assert(g_cmdCalls == 2);

	DebugMenuShutdown();
	std::printf("DebugMenuDynamicTests: ALL PASSED\n");
	return 0;
}
#else
int main()
{
	std::printf("DebugMenuDynamicTests: skipped (DEBUGMENU disabled)\n");
	return 0;
}
#endif

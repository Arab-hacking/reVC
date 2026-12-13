// Runtime graphics pipeline configuration (reVC.ini [Rendering] section).
// Header-only with function-local statics so every consumer (render loop,
// shadow code, HDR pipeline, tests) shares one storage in C++11.
//
// First-run defaults per design plan:
//   HDR = 1, MSAA = 4, ShadowCascades = 2 (3 available via reVC.ini).

#ifndef __GTA_GRAPHICSCONFIG_H__
#define __GTA_GRAPHICSCONFIG_H__

namespace graphicsconfig
{

// HDR pipeline (RGBA16F scene target -> ACES -> bloom -> sRGB composite).
// 0 = legacy LDR path (colourfilterVC grade stays as before).
inline int &HdrEnabled(void) { static int v = 1; return v; }

// MSAA samples for the scene render target: 0/1 = off, 2/4/8 allowed.
inline int &MsaaSamples(void) { static int v = 4; return v; }

// Sun shadow cascades: 2 default, 3 via reVC.ini.
inline int &ShadowCascades(void) { static int v = 2; return v; }

// Normalize everything after ini load; safe to call repeatedly.
inline void ClampAll(void)
{
	int &hdr = HdrEnabled();
	hdr = hdr ? 1 : 0;

	int &msaa = MsaaSamples();
	if(msaa < 0) msaa = 0;
	if(msaa == 3) msaa = 4;	// snap to a supported sample count
	if(msaa > 8) msaa = 8;
	if(msaa == 5 || msaa == 6 || msaa == 7) msaa = 4;

	int &cascades = ShadowCascades();
	if(cascades < 2) cascades = 2;
	if(cascades > 3) cascades = 3;
}

} // namespace graphicsconfig

#endif // __GTA_GRAPHICSCONFIG_H__

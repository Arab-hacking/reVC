// HDR / MSAA scene pipeline.
//
// BeginSceneFrame() swaps the game camera onto a GL_RGBA16F (optionally
// multisampled) scene target before the frame starts; Composite() resolves
// it, adds a soft bloom from bright sources (sun, headlights), applies a
// filmic ACES highlight rolloff and presents the result on the backbuffer,
// then puts the camera back so the 2D UI (HUD/menus) renders on top of the
// tone-mapped image.
//
// No-ops when HDR is disabled (reVC.ini [Rendering] HDR=0) or on GLES.

#ifndef __HDRPIPELINE_H__
#define __HDRPIPELINE_H__

namespace HdrPipeline
{

// Swap Scene.camera to the HDR/MSAA target. Call once per game frame,
// before DoRWStuffStartOfFrame_Horizon.
void BeginSceneFrame(void);

// Resolve + bloom + ACES composite to the backbuffer and restore the
// camera raster. Call after the 3D scene (after RenderMotionBlur), before
// Render2dStuff.
void Composite(void);

// True while a game frame is rendering into the HDR target.
bool IsActive(void);

} // namespace HdrPipeline

#endif // __HDRPIPELINE_H__

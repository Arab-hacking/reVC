// brtex::Texture adapter for the alpha-aware mip rebuild (TextureAlphaCore.h).

#ifndef REVC_TEXTURE_ALPHA_H
#define REVC_TEXTURE_ALPHA_H

#include "br/brtex.h"

namespace texalpha {

// Rebuilds tex.mips from level 0 with alpha-weighted downsampling and RGB
// dilation when the texture declares alpha. Idempotent through
// tex.alphaMipsReady; returns true when the chain was rebuilt.
bool RebuildBrTexAlphaMips(brtex::Texture &tex);

} // namespace texalpha

#endif // REVC_TEXTURE_ALPHA_H

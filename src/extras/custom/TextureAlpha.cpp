// common.h first: brformats.h relies on the game preamble (nil, rw integer
// typedefs) exactly like CustomModels.cpp does.
#include "common.h"

#include "TextureAlpha.h"
#include "TextureAlphaCore.h"

namespace texalpha {

bool
RebuildBrTexAlphaMips(brtex::Texture &tex)
{
	if(!tex.hasAlpha || tex.alphaMipsReady || tex.mips.empty())
		return false;
	if(tex.mips[0].w == 0 || tex.mips[0].h == 0 ||
	   tex.mips[0].rgba.size() < (size_t)tex.mips[0].w * tex.mips[0].h * 4)
		return false;

	std::vector<MipLevel> mips(tex.mips.size());
	for(size_t i = 0; i < tex.mips.size(); i++){
		mips[i].w = tex.mips[i].w;
		mips[i].h = tex.mips[i].h;
		mips[i].rgba = tex.mips[i].rgba;
	}
	RebuildMipsAlphaWeighted(mips);

	tex.mips.clear();
	tex.mips.reserve(mips.size());
	for(size_t i = 0; i < mips.size(); i++){
		brtex::Mip mip;
		mip.w = mips[i].w;
		mip.h = mips[i].h;
		mip.rgba.swap(mips[i].rgba);
		tex.mips.push_back(mip);
	}
	tex.alphaMipsReady = true;
	return true;
}

} // namespace texalpha

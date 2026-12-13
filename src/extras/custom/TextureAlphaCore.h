// Alpha-aware mipmap rebuild + RGB dilation for cutout textures.
//
// The BTX/SA asset pipeline builds mip chains with a plain box filter that
// averages RGB across transparent texels, so foliage edges pick up black
// fringes once linear filtering mixes them in. This module rebuilds the chain
// from level 0 with an alpha-weighted filter and dilates opaque RGB into
// transparent texels at every level.
//
// Pure C++11 core (unit-tested in tests/TextureAlphaTests.cpp); the brtex
// adapter lives in TextureAlpha.cpp.

#ifndef REVC_TEXTURE_ALPHA_CORE_H
#define REVC_TEXTURE_ALPHA_CORE_H

#include <cstdint>
#include <vector>
#include <cstring>

namespace texalpha {

struct MipLevel
{
	unsigned w, h;
	std::vector<uint8_t> rgba;
	MipLevel() : w(0), h(0) {}
};

// Bleeds RGB from neighbouring texels with alpha >= alphaThreshold into
// transparent texels (in place). `passes` wavefront iterations; each pass
// grows the opaque region by one texel.
inline void
DilateRGB(std::vector<uint8_t> &data, unsigned w, unsigned h, int passes = 4,
          uint8_t alphaThreshold = 8)
{
	if(w == 0 || h == 0 || data.size() < (size_t)w * h * 4 || passes <= 0)
		return;
	const size_t stride = (size_t)w * 4;
	std::vector<uint8_t> src(data);
	for(int pass = 0; pass < passes; pass++){
		src.swap(data);
		bool changed = false;
		for(unsigned y = 0; y < h; y++){
			for(unsigned x = 0; x < w; x++){
				size_t o = (size_t)y * stride + (size_t)x * 4;
				if(src[o + 3] >= alphaThreshold)
					continue;
				int r = 0, g = 0, b = 0, n = 0;
				for(int dy = -1; dy <= 1; dy++){
					int yy = (int)y + dy;
					if(yy < 0 || yy >= (int)h)
						continue;
					for(int dx = -1; dx <= 1; dx++){
						int xx = (int)x + dx;
						if(xx < 0 || xx >= (int)w)
							continue;
						size_t i = (size_t)yy * stride + (size_t)xx * 4;
						if(src[i + 3] < alphaThreshold)
							continue;
						r += src[i + 0];
						g += src[i + 1];
						b += src[i + 2];
						n++;
					}
				}
				if(n > 0){
					data[o + 0] = (uint8_t)(r / n);
					data[o + 1] = (uint8_t)(g / n);
					data[o + 2] = (uint8_t)(b / n);
					// alpha stays untouched (0 -> stays transparent)
					changed = true;
				}
			}
		}
		if(!changed)
			break;
	}
}

// Alpha-weighted 2x2 -> 1 downsample: RGB is averaged with alpha as weight
// (coverage), alpha itself is the mean. Fully transparent quads keep a plain
// RGB average so the dilation pass has something to bleed from.
inline void
DownsampleAlphaWeighted(const std::vector<uint8_t> &src, unsigned sw, unsigned sh,
                        std::vector<uint8_t> &dst, unsigned dw, unsigned dh)
{
	dst.assign((size_t)dw * dh * 4, 0);
	const size_t sstride = (size_t)sw * 4;
	for(unsigned y = 0; y < dh; y++){
		for(unsigned x = 0; x < dw; x++){
			int r = 0, g = 0, b = 0, a = 0;
			int wr = 0, wg = 0, wb = 0, wa = 0;
			for(unsigned dy = 0; dy < 2; dy++){
				unsigned sy = y * 2 + dy;
				if(sy >= sh)
					continue;
				for(unsigned dx = 0; dx < 2; dx++){
					unsigned sx = x * 2 + dx;
					if(sx >= sw)
						continue;
					size_t i = (size_t)sy * sstride + (size_t)sx * 4;
					int pa = src[i + 3];
					r += src[i + 0] * pa;
					g += src[i + 1] * pa;
					b += src[i + 2] * pa;
					a += pa;
					wr += src[i + 0];
					wg += src[i + 1];
					wb += src[i + 2];
					wa += 1;
				}
			}
			size_t o = ((size_t)y * dw + x) * 4;
			if(a > 0){
				dst[o + 0] = (uint8_t)(r / a);
				dst[o + 1] = (uint8_t)(g / a);
				dst[o + 2] = (uint8_t)(b / a);
			}else if(wa > 0){
				dst[o + 0] = (uint8_t)(wr / wa);
				dst[o + 1] = (uint8_t)(wg / wa);
				dst[o + 2] = (uint8_t)(wb / wa);
			}
			dst[o + 3] = (uint8_t)(a > 0 ? (a + wa / 2) / wa : 0);
		}
	}
}

// Rebuilds the whole mip chain from level 0 with alpha-weighted downsampling
// and per-level RGB dilation. `mips[0]` must be the base level; the chain is
// replaced in place (always >= 1 level).
inline void
RebuildMipsAlphaWeighted(std::vector<MipLevel> &mips)
{
	if(mips.empty() || mips[0].w == 0 || mips[0].h == 0)
		return;
	if(mips[0].rgba.size() < (size_t)mips[0].w * mips[0].h * 4)
		return;

	std::vector<MipLevel> out;
	out.reserve(16);
	MipLevel base;
	base.w = mips[0].w;
	base.h = mips[0].h;
	base.rgba = mips[0].rgba;
	DilateRGB(base.rgba, base.w, base.h);
	out.push_back(base);

	while(out.back().w > 1 || out.back().h > 1){
		const MipLevel &prev = out.back();
		unsigned dw = prev.w > 1 ? prev.w / 2 : 1;
		unsigned dh = prev.h > 1 ? prev.h / 2 : 1;
		MipLevel next;
		next.w = dw;
		next.h = dh;
		DownsampleAlphaWeighted(prev.rgba, prev.w, prev.h, next.rgba, dw, dh);
		DilateRGB(next.rgba, next.w, next.h);
		out.push_back(next);
		if(out.size() >= 16)
			break;
	}
	mips.swap(out);
}

} // namespace texalpha

#endif // REVC_TEXTURE_ALPHA_CORE_H

// Unit tests for the alpha-aware mip rebuild + RGB dilation core
// (TextureAlphaCore.h). Plain C++11, no RenderWare.

#include "TextureAlphaCore.h"

#include <cstdio>
#include <cstring>

using namespace texalpha;

static int failures = 0;

#define CHECK(cond) \
	do{ \
		if(!(cond)){ \
			printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
			failures++; \
		} \
	}while(0)

// 4x4 texture: opaque red 2x2 block in the middle, transparent BLACK around
// it (the classic foliage fringe setup).
static void
MakeFoliageTexture(std::vector<uint8_t> &rgba)
{
	rgba.assign(4 * 4 * 4, 0);
	for(unsigned y = 0; y < 4; y++){
		for(unsigned x = 0; x < 4; x++){
			size_t o = ((size_t)y * 4 + x) * 4;
			if(x >= 1 && x <= 2 && y >= 1 && y <= 2){
				rgba[o + 0] = 220;
				rgba[o + 1] = 30;
				rgba[o + 2] = 40;
				rgba[o + 3] = 255;
			}else{
				rgba[o + 0] = 0;
				rgba[o + 1] = 0;
				rgba[o + 2] = 0;
				rgba[o + 3] = 0;
			}
		}
	}
}

static void
TestDilationBleedsOpaqueRgb()
{
	std::vector<uint8_t> rgba;
	MakeFoliageTexture(rgba);
	DilateRGB(rgba, 4, 4, 4);
	// every texel of a 4x4 image touches the centre block: RGB must now be
	// the opaque red, while alpha stays exactly as it was.
	for(unsigned i = 0; i < 16; i++){
		uint8_t a = rgba[i * 4 + 3];
		CHECK(rgba[i * 4 + 0] == 220);
		CHECK(rgba[i * 4 + 1] == 30);
		CHECK(rgba[i * 4 + 2] == 40);
		CHECK(a == (i == 5 || i == 6 || i == 9 || i == 10 ? 255 : 0));
	}
}

static void
TestMipRebuildChain()
{
	std::vector<MipLevel> mips(1);
	mips[0].w = 4;
	mips[0].h = 4;
	MakeFoliageTexture(mips[0].rgba);

	RebuildMipsAlphaWeighted(mips);
	CHECK(mips.size() == 3);	// 4x4 -> 2x2 -> 1x1
	CHECK(mips[0].w == 4 && mips[0].h == 4);
	CHECK(mips[1].w == 2 && mips[1].h == 2);
	CHECK(mips[2].w == 1 && mips[2].h == 1);
	CHECK(mips[1].rgba.size() == 2 * 2 * 4);
	CHECK(mips[2].rgba.size() == 1 * 1 * 4);

	// level 0: alpha untouched by dilation, transparent RGB now red
	CHECK(mips[0].rgba[0 * 4 + 3] == 0);
	CHECK(mips[0].rgba[0 * 4 + 0] == 220);

	// level 1: every texel overlaps the opaque block -> red RGB, alpha is the
	// alpha-weighted average (not the raw box mean of black RGB).
	for(unsigned i = 0; i < 4; i++){
		CHECK(mips[1].rgba[i * 4 + 0] == 220);
		CHECK(mips[1].rgba[i * 4 + 3] > 0);
	}

	// level 2: whole-image average stays red with partial alpha
	CHECK(mips[2].rgba[0] == 220);
	CHECK(mips[2].rgba[3] > 0 && mips[2].rgba[3] < 255);
}

static void
TestOpaqueTextureUntouchedByAlphaLogic()
{
	// alpha-weighted rebuild of a fully opaque texture equals a plain box
	// filter for RGB and alpha (no transparency to weight against).
	std::vector<uint8_t> src(8 * 8 * 4);
	for(unsigned i = 0; i < 64; i++){
		src[i * 4 + 0] = 100;
		src[i * 4 + 1] = 150;
		src[i * 4 + 2] = 200;
		src[i * 4 + 3] = 255;
	}
	std::vector<uint8_t> dst;
	DownsampleAlphaWeighted(src, 8, 8, dst, 4, 4);
	CHECK(dst.size() == 4 * 4 * 4);
	for(unsigned i = 0; i < 16; i++){
		CHECK(dst[i * 4 + 0] == 100);
		CHECK(dst[i * 4 + 1] == 150);
		CHECK(dst[i * 4 + 2] == 200);
		CHECK(dst[i * 4 + 3] == 255);
	}
}

int
main()
{
	TestDilationBleedsOpaqueRgb();
	TestMipRebuildChain();
	TestOpaqueTextureUntouchedByAlphaLogic();
	if(failures){
		printf("texture_alpha_tests: %d check(s) FAILED\n", failures);
		return 1;
	}
	printf("texture_alpha_tests: all checks passed\n");
	return 0;
}

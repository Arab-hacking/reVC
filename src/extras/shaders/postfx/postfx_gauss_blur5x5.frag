#version 300 es
#define VSIN(index) layout(location = index) in
#define VSOUT out
#define FSIN in
#define pow2(a) ((a) * (a))
#define FRAGCOLOR(c) (fragColor = c)
precision highp float;

uniform sampler2D tex0;
FSIN mediump vec2 v_tex0;
out highp vec4 fragColor;


float normpdf(in float x, in float sigma)
{
	return 0.39894*exp(-0.5*x*x/(sigma*sigma))/sigma;
}


void main()
{
	//declare stuff
vec2 tex_offset = 1.0 / vec2(textureSize(tex0, 0)); // gets size of single texel
	const int mSize = 5;
	const int kSize = (mSize-1)/2;
	float kernel[mSize];
	vec3 final_colour = vec3(0.0);
		
	//create the 1-D kernel
	float sigma = 7.0;
	float Z = 0.0;
	for (int j = 0; j <= kSize; ++j)
	{
		kernel[kSize+j] = kernel[kSize-j] = normpdf(float(j), sigma);
	}
		
	//get the normalization factor (as the gaussian has been clamped)
	for (int j = 0; j < mSize; ++j)
	{
		Z += kernel[j];
	}
		
	//read out the texels
	for (int i=-kSize; i <= kSize; ++i)
	{
		for (int j=-kSize; j <= kSize; ++j)
		{
			final_colour += kernel[kSize+j]*kernel[kSize+i]*texture(tex0, v_tex0.xy + (vec2(float(i),float(j)) * tex_offset)).rgb;
	
		}
	}
		
		
	fragColor = vec4(final_colour/(Z*Z), 1.0);
}
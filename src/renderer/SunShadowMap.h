#ifndef __GTA_SUNSHADOWMAP_H__
#define __GTA_SUNSHADOWMAP_H__

class CSunShadowMap
{
public:
	static void Render(void);
	static bool IsActive(void);
	static void RequestPendingCasters(void);
};

#endif // __GTA_SUNSHADOWMAP_H__

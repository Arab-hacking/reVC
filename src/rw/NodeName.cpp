#include "common.h"

#include "NodeName.h"

static int32 gPluginOffset;

enum
{
	ID_NODENAME = MAKECHUNKID(rwVENDORID_ROCKSTAR, 0xFE),
};

#define NODENAMEEXT(o) (RWPLUGINOFFSET(char, o, gPluginOffset))

void*
NodeNameConstructor(void *object, RwInt32 offsetInObject, RwInt32 sizeInObject)
{
	if(gPluginOffset > 0)
		NODENAMEEXT(object)[0] = '\0';
	return object;
}

void*
NodeNameDestructor(void *object, RwInt32 offsetInObject, RwInt32 sizeInObject)
{
	return object;
}

void*
NodeNameCopy(void *dstObject, const void *srcObject, RwInt32 offsetInObject, RwInt32 sizeInObject)
{
	strncpy(NODENAMEEXT(dstObject), NODENAMEEXT(srcObject), 23);
	return nil;
}

RwStream*
NodeNameStreamRead(RwStream *stream, RwInt32 binaryLength, void *object, RwInt32 offsetInObject, RwInt32 sizeInObject)
{
	// The plugin field is 24 bytes including the terminator; a chunk
	// that claims a longer node name must not write past it. The chunk
	// reader re-syncs to the chunk end either way, but stay aligned.
	RwInt32 keep = binaryLength;
	if(keep > 23)
		keep = 23;
	if(keep < 0)
		keep = 0;
	if(keep > 0)
		RwStreamRead(stream, NODENAMEEXT(object), keep);
	if(binaryLength > keep)
		RwStreamSkip(stream, binaryLength - keep);
	NODENAMEEXT(object)[keep] = '\0';
	return stream;
}

RwStream*
NodeNameStreamWrite(RwStream *stream, RwInt32 binaryLength, const void *object, RwInt32 offsetInObject, RwInt32 sizeInObject)
{
	RwStreamWrite(stream, NODENAMEEXT(object), binaryLength);
	return stream;
}

RwInt32
NodeNameStreamGetSize(const void *object, RwInt32 offsetInObject, RwInt32 sizeInObject)
{
	char *name = NODENAMEEXT(object);	// can't be nil
	return name ? (RwInt32)rwstrlen(name) : 0;
}

bool
NodeNamePluginAttach(void)
{
	gPluginOffset = RwFrameRegisterPlugin(24, ID_NODENAME,
                                NodeNameConstructor,
                                NodeNameDestructor,
                                NodeNameCopy);
	RwFrameRegisterPluginStream(ID_NODENAME,
		NodeNameStreamRead,
		NodeNameStreamWrite,
		NodeNameStreamGetSize);
	return gPluginOffset != -1;
}

char*
GetFrameNodeName(RwFrame *frame)
{
	if(gPluginOffset < 0 || frame == nil)
		return nil;
	return NODENAMEEXT(frame);
}

void
SetFrameNodeName(RwFrame *frame, const char *name)
{
	if(gPluginOffset < 0)
		return;
	strncpy(NODENAMEEXT(frame), name, 23);
	NODENAMEEXT(frame)[23] = '\0';
}

#include "common.h"
#include "rwcore.h"
#include "rpworld.h"
#include <cassert>
#include <cstdio>

#ifdef main
#undef main
#endif

static RpAtomic *
FirstAtomicCB(RpAtomic *atomic, void *data)
{
	*(RpAtomic**)data = atomic;
	return nil;
}

int main()
{
	rw::Engine::init();
	rw::EngineOpenParams openParams = {};
	assert(rw::Engine::open(&openParams));
	assert(rw::Engine::start());

	// 1. Standalone frame (what CSimpleModelInfo::CreateInstance produces for
	//    hydralics / VC-SA simple part models): parent is nil.
	RwFrame *carRoot = RwFrameCreate();
	RwFrame *chassis = RwFrameCreate();
	assert(carRoot != nil && chassis != nil);
	RwFrameAddChild(carRoot, chassis);

	RpClump *carClump = RpClumpCreate();
	assert(carClump != nil);
	RpClumpSetFrame(carClump, carRoot);

	// 2. Regression check: RwFrameRemoveChild on a parentless frame must be a safe no-op,
	//    never dereferencing nil parent->child (offset 0xB0 crash on hydralics).
	RpAtomic *hydAtomic = RpAtomicCreate();
	RwFrame *hydFrame = RwFrameCreate();
	assert(hydAtomic != nil && hydFrame != nil);
	RpAtomicSetFrame(hydAtomic, hydFrame);
	assert(RwFrameGetParent(hydFrame) == nil);

	RwFrameRemoveChild(hydFrame);
	assert(RwFrameGetParent(hydFrame) == nil);

	// 3. Replicate CVehicle::AddUpgrade attachment onto chassis:
	RpClumpAddAtomic(carClump, hydAtomic);
	if(RwFrameGetParent(hydFrame))
		RwFrameRemoveChild(hydFrame);
	RwFrameAddChild(chassis, hydFrame);
	RwFrameUpdateObjects(hydFrame);
	assert(RwFrameGetParent(hydFrame) == chassis);
	assert(RpAtomicGetClump(hydAtomic) == carClump);

	// 4. Replicate RemoveUpgradeAtomicCB cleanup:
	{
		RwFrame *f = RpAtomicGetFrame(hydAtomic);
		RpClumpRemoveAtomic(RpAtomicGetClump(hydAtomic), hydAtomic);
		RpAtomicDestroy(hydAtomic);
		if(f)
			RwFrameDestroy(f);
	}

	// 5. Replicate ExtractUpgradeAtomic from a sub-clump (BR/SA clump part):
	RpClump *partClump = RpClumpCreate();
	RwFrame *partRoot = RwFrameCreate();
	RwFrame *partChild = RwFrameCreate();
	RpAtomic *partAtomic = RpAtomicCreate();
	RwFrameAddChild(partRoot, partChild);
	RpClumpSetFrame(partClump, partRoot);
	RpAtomicSetFrame(partAtomic, partChild);
	RpClumpAddAtomic(partClump, partAtomic);

	RpAtomic *extracted = nil;
	RpClumpForAllAtomics(partClump, FirstAtomicCB, &extracted);
	assert(extracted == partAtomic);
	RpClumpRemoveAtomic(partClump, extracted);
	RwFrame *ef = RpAtomicGetFrame(extracted);
	if(ef && RwFrameGetParent(ef))
		RwFrameRemoveChild(ef);
	RpClumpDestroy(partClump);
	assert(RwFrameGetParent(ef) == nil);

	RpClumpAddAtomic(carClump, extracted);
	if(RwFrameGetParent(ef))
		RwFrameRemoveChild(ef);
	RwFrameAddChild(chassis, ef);
	RwFrameUpdateObjects(ef);
	assert(RwFrameGetParent(ef) == chassis);

	// Clean up car clump & frames
	RpClumpRemoveAtomic(carClump, extracted);
	RpAtomicDestroy(extracted);
	RwFrameDestroy(ef);
	RpClumpDestroy(carClump);

	rw::Engine::stop();
	rw::Engine::close();
	rw::Engine::term();

	std::printf("UpgradeFrameHierarchyTests: ALL PASSED\n");
	return 0;
}

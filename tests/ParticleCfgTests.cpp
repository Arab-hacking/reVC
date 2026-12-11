// Tests of the SA/BR particle.cfg parser (90 particle types, 46 columns,
// UTF-8 BOM, empty/comment lines, and ;the end terminator).
#include "common.h"
#include "main.h"
#include "FileMgr.h"
#include "ParticleMgr.h"
#ifdef CUSTOM_MODELS
#include "CustomModels.h"
#endif
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

uint8 work_buff[55000];

void re3_log(const char *, const char *, unsigned int, const char *, const char *, ...) {}
// ParticleMgr.cpp calls re3_assert (src/core/DebugLog.cpp in the full game);
// this target does not link it — abort like every other test-side stub.
void re3_assert(const char *, const char *, unsigned int, const char *) { std::abort(); }

static std::string gParticleCfg;

void CFileMgr::SetDir(const char *) {}
int CFileMgr::OpenFile(const char *, const char *) { return -1; }
int CFileMgr::OpenFileForWriting(const char *) { return -1; }
size_t CFileMgr::Read(int, char *, ssize_t) { return 0; }
size_t CFileMgr::Write(int, const char *, ssize_t) { return 0; }
bool CFileMgr::Seek(int, int, int) { return false; }
bool CFileMgr::ReadLine(int, char *, int) { return false; }
int CFileMgr::CloseFile(int) { return 0; }
int CFileMgr::GetErrorReadWrite(int) { return 0; }
void CFileMgr::ChangeDir(const char *) {}
#ifdef CUSTOM_MODELS
bool CCustomModels::ReadCommonDataFile(const char *, std::vector<uint8> &) { return false; }
#endif
ssize_t CFileMgr::LoadFile(const char *, uint8 *buf, int maxlen, const char *)
{
	if(gParticleCfg.empty())
		return -1;
	ssize_t n = (ssize_t)gParticleCfg.size();
	if(n > maxlen)
		return -2;
	memcpy(buf, gParticleCfg.data(), (size_t)n);
	return n;
}

static void Check(bool ok, const char *why)
{
	if(!ok){
		std::fprintf(stderr, "ParticleCfgTests: %s\n", why);
		std::abort();
	}
}

static std::string MakeParticleLine(const char *name, bool fortySixCols)
{
	// Columns 0..40 (41 cols total) + optional 41..45 (5 BR cols = 46 total).
	std::string line = name;
	for(int i = 1; i <= 40; ++i)
		line += "\t1";
	if(fortySixCols)
		line += "\t11\t22\t33\t44\t55";
	line += "\r\n";
	return line;
}

int main(void)
{
	Check(MAX_PARTICLES == 90, "MAX_PARTICLES must be 90 for BR particle.cfg");

	gParticleCfg.clear();
	gParticleCfg += "\xEF\xBB\xBF";
	gParticleCfg += "; classic comment\r\n";
	gParticleCfg += "# hash comment\r\n";
	gParticleCfg += "   \t  \r\n";

	for(int i = 0; i < MAX_PARTICLES; ++i){
		char name[32];
		std::snprintf(name, sizeof(name), "BR_PART_%02d", i);
		gParticleCfg += MakeParticleLine(name, i == 89);
	}
	// Line 91 must be ignored safely without overflowing m_aParticles.
	gParticleCfg += MakeParticleLine("BR_PART_OVERFLOW", true);
	gParticleCfg += ";the end\r\n";

	mod_ParticleSystemManager.Initialise();

	Check(std::strcmp(mod_ParticleSystemManager.m_aParticles[0].m_aName, "BR_PART_00") == 0,
		"first particle type parsed past BOM/comments/blank line");
	Check(std::strcmp(mod_ParticleSystemManager.m_aParticles[89].m_aName, "BR_PART_89") == 0,
		"90th particle type name must not be overwritten by 46th column");
	Check(mod_ParticleSystemManager.m_aParticles[89].m_nBrField41 == 11, "BR field 41 parsed");
	Check(mod_ParticleSystemManager.m_aParticles[89].m_nBrField42 == 22, "BR field 42 parsed");
	Check(mod_ParticleSystemManager.m_aParticles[89].m_nBrField43 == 33, "BR field 43 parsed");
	Check(mod_ParticleSystemManager.m_aParticles[89].m_nBrField44 == 44, "BR field 44 parsed");
	Check(mod_ParticleSystemManager.m_aParticles[89].m_nBrField45 == 55, "BR field 45 parsed");

	std::puts("ParticleCfgTests: ALL PASSED");
	return 0;
}

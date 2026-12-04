#include "ArianeLauncher.h"

#include <cstdlib>
#include <string>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#else
#include <cerrno>
#include <spawn.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>

extern char **environ;
#endif

namespace {

#ifdef _WIN32
const char *kEditorExecutable = "ariane.exe";
#else
const char *kEditorExecutable = "ariane";
#endif

std::string
JoinPath(const std::string &directory, const std::string &name)
{
	if (directory.empty())
		return name;
#ifdef _WIN32
	const char separator = '\\';
#else
	const char separator = '/';
#endif
	if (directory[directory.size() - 1] == '/' || directory[directory.size() - 1] == '\\')
		return directory + name;
	return directory + separator + name;
}

bool
IsLaunchable(const std::string &path)
{
#ifdef _WIN32
	DWORD attributes = GetFileAttributesA(path.c_str());
	return attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY);
#else
	return access(path.c_str(), X_OK) == 0;
#endif
}

std::string
CurrentDirectory()
{
#ifdef _WIN32
	char path[MAX_PATH];
	DWORD length = GetCurrentDirectoryA(MAX_PATH, path);
	return length > 0 && length < MAX_PATH ? std::string(path, length) : std::string();
#else
	char path[4096];
	return getcwd(path, sizeof(path)) != nullptr ? std::string(path) : std::string();
#endif
}

std::string
ExecutableDirectory()
{
#ifdef _WIN32
	char path[MAX_PATH];
	DWORD length = GetModuleFileNameA(nullptr, path, MAX_PATH);
	if (length == 0 || length >= MAX_PATH)
		return std::string();
	std::string result(path, length);
	std::string::size_type separator = result.find_last_of("/\\");
	return separator == std::string::npos ? std::string() : result.substr(0, separator);
#elif defined(__APPLE__)
	// The game directory is the preferred lookup root. An executable-relative
	// fallback is unnecessary on macOS because app bundles are found from cwd.
	return std::string();
#else
	char path[4096];
	ssize_t length = readlink("/proc/self/exe", path, sizeof(path) - 1);
	if (length <= 0 || static_cast<size_t>(length) >= sizeof(path) - 1)
		return std::string();
	path[length] = '\0';
	std::string result(path, static_cast<size_t>(length));
	std::string::size_type separator = result.find_last_of('/');
	return separator == std::string::npos ? std::string() : result.substr(0, separator);
#endif
}

void
AddCandidates(std::vector<std::string> &candidates, const std::string &root)
{
	if (root.empty())
		return;
	candidates.push_back(JoinPath(root, kEditorExecutable));
	candidates.push_back(JoinPath(JoinPath(root, "ariane"), kEditorExecutable));
	candidates.push_back(JoinPath(JoinPath(root, "tools"), JoinPath("ariane", kEditorExecutable)));
#ifndef _WIN32
#ifdef __APPLE__
	candidates.push_back(JoinPath(root, "Ariane.app/Contents/MacOS/ariane"));
#endif
#endif
}

bool
LaunchExecutable(const std::string &path)
{
#ifdef _WIN32
	std::string commandLine = "\"" + path + "\"";
	STARTUPINFOA startupInfo;
	PROCESS_INFORMATION processInfo;
	ZeroMemory(&startupInfo, sizeof(startupInfo));
	ZeroMemory(&processInfo, sizeof(processInfo));
	startupInfo.cb = sizeof(startupInfo);
	if (!CreateProcessA(path.c_str(), &commandLine[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr,
	                    &startupInfo, &processInfo))
		return false;
	CloseHandle(processInfo.hThread);
	CloseHandle(processInfo.hProcess);
	return true;
#else
	pid_t process;
	char *const arguments[] = { const_cast<char *>(path.c_str()), nullptr };
	int result = posix_spawnp(&process, path.c_str(), nullptr, nullptr, arguments, environ);
	if (result != 0)
		return false;

	// Reap the editor when it exits instead of leaving a zombie process in the
	// game process. This thread does not block game input or rendering.
	std::thread([process]() {
		int status;
		while (waitpid(process, &status, 0) == -1 && errno == EINTR) {}
	}).detach();
	return true;
#endif
}

} // namespace

bool
LaunchArianeEditor()
{
	std::vector<std::string> candidates;
	const char *configuredPath = std::getenv("ARIANE_PATH");
	if (configuredPath != nullptr && configuredPath[0] != '\0')
		candidates.push_back(configuredPath);

	const std::string currentDirectory = CurrentDirectory();
	AddCandidates(candidates, currentDirectory);
	AddCandidates(candidates, ExecutableDirectory());

	for (std::vector<std::string>::const_iterator candidate = candidates.begin();
	     candidate != candidates.end(); ++candidate) {
		if (IsLaunchable(*candidate))
			return LaunchExecutable(*candidate);
	}

	// Last resort: allow Ariane to be installed in PATH.
#ifdef _WIN32
	return LaunchExecutable(kEditorExecutable);
#else
	pid_t process;
	char *const arguments[] = { const_cast<char *>(kEditorExecutable), nullptr };
	int result = posix_spawnp(&process, kEditorExecutable, nullptr, nullptr, arguments, environ);
	if (result != 0)
		return false;
	std::thread([process]() {
		int status;
		while (waitpid(process, &status, 0) == -1 && errno == EINTR) {}
	}).detach();
	return true;
#endif
}

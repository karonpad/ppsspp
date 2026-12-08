#include <algorithm>
#include <string_view>

#include "Common/File/Path.h"
#include "Common/File/DirListing.h"
#include "Common/File/FileUtil.h"
#include "Common/StringUtils.h"
#include "Common/System/System.h"
#include "Common/Log.h"
#include "Core/Util/PathUtil.h"
#include "Core/Util/DarwinFileSystemServices.h"
#include "Core/Config.h"
#include "Common/VR/PPSSPPVR.h"

bool HasParentDirComponent(std::string_view path) {
	for (size_t i = 0; i < path.size(); ) {
		size_t end = path.find_first_of("/\\", i);
		size_t len = end == std::string_view::npos ? path.size() - i : end - i;
		if (len == 2 && path[i] == '.' && path[i + 1] == '.')
			return true;
		if (end == std::string_view::npos)
			break;
		i = end + 1;
	}
	return false;
}

bool HasPathTraversal(std::string_view path) {
	if (path.find_first_of("/\\") != std::string_view::npos)
		return true;
	return path == "." || path == "..";
}

bool IsSafePathComponent(std::string_view name) {
	// The trailing dot check also catches "." and "..".
	if (name.empty() || name.back() == ' ' || name.back() == '.') {
		return false;
	}
	for (unsigned char c : name) {
		if (c < 0x20 || c == 0x7F || c == '/' || c == '\\' || c == ':') {
			return false;
		}
	}
	return true;
}

Path FindConfigFile(const Path &searchPath, std::string_view baseFilename, bool *exists) {
	// Don't search for an absolute path.
	if (baseFilename.size() > 1 && baseFilename[0] == '/') {
		Path path(baseFilename);
		*exists = File::Exists(path);
		return path;
	}
#ifdef _WIN32
	// Handle paths starting with a drive letter.
	if (baseFilename.size() > 3 && baseFilename[1] == ':' && (baseFilename[2] == '/' || baseFilename[2] == '\\')) {
		Path path(baseFilename);
		*exists = File::Exists(path);
		return path;
	}
#endif

	Path filename = searchPath / baseFilename;
	if (File::Exists(filename)) {
		*exists = true;
		return filename;
	}
	*exists = false;
	// Make sure at least the directory it's supposed to be in exists.
	Path parent = filename.NavigateUp();

	// We try to create the path and ignore if it fails (already exists).
	if (parent != GetSysDirectory(DIRECTORY_SYSTEM)) {
		File::CreateFullPath(parent);
	}
	return filename;
}

// The custom shader and theme directories are lower case for legacy reasons, which is confusing
// since every other directory is upper case - and on a case sensitive file system, like the one
// iOS uses, the case actually matters. So we prefer the upper case name now, but keep using a
// lower case directory that already exists, so nobody has to move their files.
static Path PreferUpperCaseDir(const Path &parent, const char *upperCase, const char *lowerCase) {
	const Path upper = parent / upperCase;
	// Android's shared storage is case-insensitive, so either spelling is found as the upper case one. And
	// on content URIs, each Exists is a call to the storage provider.
	if (parent.Type() == PathType::CONTENT_URI || File::Exists(upper)) {
		return upper;
	}
	const Path lower = parent / lowerCase;
	if (File::Exists(lower)) {
		return lower;
	}
	return upper;
}

Path GetPSPFolderOf(const Path &memStickDirectory) {
	if (!strcasecmp(memStickDirectory.GetFilename().c_str(), "PSP")) {
		// Let's strip this off, to easily allow choosing a root directory named "PSP" on Android.
		return memStickDirectory;
	}
	return memStickDirectory / "PSP";
}

// Changed only on the main thread with emulation stopped.
static int experimentalNandSlot = 1;
static int experimentalMemstickSlot = 1;
static Path experimentalMemstickBase;

int ParseExperimentalSlot(std::string_view value) {
	if (value.empty() || value.size() > 3)
		return 0;
	int slot = 0;
	for (char ch : value) {
		if (ch < '0' || ch > '9')
			return 0;
		slot = slot * 10 + ch - '0';
	}
	return slot >= 1 && slot <= 999 ? slot : 0;
}

Path GetExperimentalMemstickBase() {
	return experimentalMemstickBase.empty() ? g_Config.memStickDirectory : experimentalMemstickBase;
}

int GetExperimentalMemstickSlot() {
	return experimentalMemstickSlot;
}

void SetExperimentalMemstickBase(const Path &base) {
	experimentalMemstickBase = base;
	experimentalMemstickSlot = 1;
}

static Path ExperimentalBasePSP() {
	return GetPSPFolderOf(GetExperimentalMemstickBase());
}

Path GetExperimentalMemstickSlotPath(int slot) {
	if (slot <= 1 || slot > EXPERIMENTAL_MEMSTICK_SLOT_COUNT)
		return GetExperimentalMemstickBase();
	return ExperimentalBasePSP() / "MEMSTICK-SLOTS" / StringFromFormat("slot-%03d", slot);
}

static Path MemstickSlotMarker() {
	return ExperimentalBasePSP() / "SYSTEM" / "experimental-memstick-slot.txt";
}

static bool WriteVerifiedSlotText(const Path &path, std::string_view value) {
	std::string readBack;
	return File::CreateFullPath(path.NavigateUp()) &&
		File::WriteDataToFile(false, value.data(), value.size(), path) &&
		File::ReadBinaryFileToString(path, &readBack) && readBack == value;
}

void LoadExperimentalMemstickSlot() {
	SetExperimentalMemstickBase(g_Config.memStickDirectory);
	if (experimentalMemstickBase.empty())
		return;
	std::string saved;
	if (!File::ReadBinaryFileToString(MemstickSlotMarker(), &saved))
		return;
	const int slot = ParseExperimentalSlot(saved);
	if (slot > 1) {
		const Path target = GetExperimentalMemstickSlotPath(slot);
		if (File::IsDirectory(target)) {
			experimentalMemstickSlot = slot;
			g_Config.memStickDirectory = target;
		} else {
			WARN_LOG(Log::System, "Selected memstick slot missing; using slot 1");
		}
	}
}

bool ScheduleExperimentalMemstickSlot(int slot, std::string *error) {
	if (slot < 1 || slot > EXPERIMENTAL_MEMSTICK_SLOT_COUNT || GetExperimentalMemstickBase().empty()) {
		*error = "Invalid memory stick slot";
		return false;
	}
	const Path target = GetExperimentalMemstickSlotPath(slot);
	if (!File::CreateFullPath(target) || !File::IsDirectory(target) || !File::IsDirectoryWritable(target)) {
		*error = "Couldn't create memory stick slot: " + target.ToString();
		return false;
	}
	if (!WriteVerifiedSlotText(MemstickSlotMarker(), std::to_string(slot))) {
		*error = "Couldn't save memory stick slot selection";
		return false;
	}
	// Do not change the running config or its save destination. NativeShutdown
	// saves the old user's settings; the next NativeInit selects the new user.
	return true;
}

static Path SlotNamePath(ExperimentalSlotKind kind, int slot) {
	const char *folder = kind == ExperimentalSlotKind::Nand ? "EXPERIMENTAL-NAND-NAMES" : "EXPERIMENTAL-MEMSTICK-NAMES";
	return ExperimentalBasePSP() / "SYSTEM" / folder / StringFromFormat("slot-%03d.txt", slot);
}

std::string GetExperimentalSlotName(ExperimentalSlotKind kind, int slot) {
	std::string name;
	if (slot >= 1 && slot <= 999 && !GetExperimentalMemstickBase().empty())
		File::ReadBinaryFileToString(SlotNamePath(kind, slot), &name);
	if (name.empty() || name.size() > 180)
		return StringFromFormat("Slot %03d", slot);
	return name;
}

bool SetExperimentalSlotName(ExperimentalSlotKind kind, int slot, std::string_view name, std::string *error) {
	if (slot < 1 || slot > 999 || GetExperimentalMemstickBase().empty() || name.size() > 180) {
		*error = "Invalid slot name (maximum 180 UTF-8 bytes)";
		return false;
	}
	for (unsigned char ch : name) {
		if (ch < 32 || ch == 127) {
			*error = "Slot name contains control characters";
			return false;
		}
	}
	const Path path = SlotNamePath(kind, slot);
	if (name.empty()) {
		if (!File::Exists(path) || File::Delete(path))
			return true;
	} else if (WriteVerifiedSlotText(path, name)) {
		return true;
	}
	*error = "Couldn't save slot name";
	return false;
}

std::vector<int> ListExperimentalSlots(ExperimentalSlotKind kind) {
	std::vector<int> slots{1};
	const Path root = ExperimentalBasePSP() / (kind == ExperimentalSlotKind::Nand ? "NAND-SLOTS" : "MEMSTICK-SLOTS");
	std::vector<File::FileInfo> dirs;
	if (File::GetFilesInDir(root, &dirs)) {
		for (const auto &dir : dirs) {
			if (!dir.isDirectory || dir.name.compare(0, 5, "slot-") != 0)
				continue;
			const int slot = ParseExperimentalSlot(std::string_view(dir.name).substr(5));
			if (slot > 1)
				slots.push_back(slot);
		}
	}
	std::sort(slots.begin(), slots.end());
	slots.erase(std::unique(slots.begin(), slots.end()), slots.end());
	return slots;
}

int GetExperimentalNandSlot() {
	return experimentalNandSlot;
}

Path GetExperimentalNandSlotPath(int slot) {
	const Path psp = ExperimentalBasePSP();
	if (slot <= 1 || slot > EXPERIMENTAL_NAND_SLOT_COUNT)
		return psp / "NAND";
	return psp / "NAND-SLOTS" / StringFromFormat("slot-%02d", slot);
}

static Path ExperimentalNandSlotFile() {
	return ExperimentalBasePSP() / "SYSTEM" / "experimental-nand-slot.txt";
}

void LoadExperimentalNandSlot() {
	experimentalNandSlot = 1;
	if (g_Config.memStickDirectory.empty())
		return;
	std::string saved;
	if (!File::ReadBinaryFileToString(ExperimentalNandSlotFile(), &saved))
		return;
	const int slot = ParseExperimentalSlot(saved);
	if (slot) {
		experimentalNandSlot = slot;
		return;
	}
	WARN_LOG(Log::System, "Invalid experimental NAND slot marker; using slot 1");
}

bool SelectExperimentalNandSlot(int slot, std::string *error) {
	if (slot < 1 || slot > EXPERIMENTAL_NAND_SLOT_COUNT || g_Config.memStickDirectory.empty()) {
		*error = "Invalid NAND slot or memory stick not configured";
		return false;
	}
	if (g_Config.nandRootDirectory != GetExperimentalNandSlotPath(experimentalNandSlot)) {
		*error = "An external NAND override is active";
		return false;
	}
	const Path target = GetExperimentalNandSlotPath(slot);
	if (!File::CreateFullPath(target) || !File::IsDirectory(target)) {
		*error = "Couldn't create NAND slot: " + target.ToString();
		return false;
	}
	const Path marker = ExperimentalNandSlotFile();
	const std::string value = std::to_string(slot);
	std::string verified;
	if (!File::CreateFullPath(marker.NavigateUp()) ||
		!File::WriteDataToFile(false, value.data(), value.size(), marker) ||
		!File::ReadBinaryFileToString(marker, &verified) || verified != value) {
		*error = "Couldn't save NAND slot selection";
		return false;
	}
	experimentalNandSlot = slot;
	g_Config.nandRootDirectory = target;
	INFO_LOG(Log::System, "Selected NAND slot %d: %s", slot, target.c_str());
	return true;
}

Path GetSysDirectory(PSPDirectories directoryType) {
	const Path &memStickDirectory = g_Config.memStickDirectory;
	const Path pspDirectory = GetPSPFolderOf(memStickDirectory);

	switch (directoryType) {
	case DIRECTORY_PSP:
		return pspDirectory;
	case DIRECTORY_CHEATS:
		return pspDirectory / "Cheats";
	case DIRECTORY_GAME:
		return pspDirectory / "GAME";
	case DIRECTORY_SAVEDATA:
		return pspDirectory / "SAVEDATA";
	case DIRECTORY_SCREENSHOT:
		return pspDirectory / "SCREENSHOT";
	case DIRECTORY_SYSTEM:
		return pspDirectory / "SYSTEM";
	case DIRECTORY_PAUTH:
		return memStickDirectory / "PAUTH";  // This one's at the root...
	case DIRECTORY_EXDATA:
		return memStickDirectory / "EXDATA";  // This one's traditionally at the root...
	case DIRECTORY_DUMP:
		return pspDirectory / "SYSTEM/DUMP";
	case DIRECTORY_SAVESTATE:
		return pspDirectory / "PPSSPP_STATE";
	case DIRECTORY_CACHE:
		return pspDirectory / "SYSTEM/CACHE";
	case DIRECTORY_TEXTURES:
		return pspDirectory / "TEXTURES";
	case DIRECTORY_PLUGINS:
		return pspDirectory / "PLUGINS";
	case DIRECTORY_APP_CACHE:
		if (!g_Config.appCacheDirectory.empty()) {
			return g_Config.appCacheDirectory;
		}
		return pspDirectory / "SYSTEM/CACHE";
	case DIRECTORY_VIDEO:
		return pspDirectory / "VIDEO";
	case DIRECTORY_AUDIO:
		return pspDirectory / "AUDIO";
	case DIRECTORY_CUSTOM_SHADERS:
		return PreferUpperCaseDir(pspDirectory, "SHADERS", "shaders");
	case DIRECTORY_CUSTOM_THEMES:
		return PreferUpperCaseDir(pspDirectory, "THEMES", "themes");
	case DIRECTORY_CUSTOM_OVERLAYS:
		return PreferUpperCaseDir(pspDirectory, "OVERLAYS", "overlays");
	case DIRECTORY_NAND:
		return GetExperimentalNandSlotPath(experimentalNandSlot);

	case DIRECTORY_MEMSTICK_ROOT:
		return g_Config.memStickDirectory;
		// Just return the memory stick root if we run into some sort of problem.
	default:
		ERROR_LOG(Log::FileSystem, "Unknown directory type.");
		return g_Config.memStickDirectory;
	}
}

bool CreateSysDirectories() {
#if PPSSPP_PLATFORM(ANDROID)
	const bool createNoMedia = true;
#else
	const bool createNoMedia = false;
#endif

	Path pspDir = GetSysDirectory(DIRECTORY_PSP);
	INFO_LOG(Log::IO, "Creating '%s' and subdirs:", pspDir.c_str());
	// One listing says which are there already. On Android content URIs, asking about each one is a call to the
	// storage provider, and this runs at every startup.
	std::vector<File::FileInfo> listing;
	if (!File::GetFilesInDir(pspDir, &listing)) {
		File::CreateFullPath(pspDir);
		if (!File::Exists(pspDir)) {
			INFO_LOG(Log::IO, "Not a workable memstick directory (%s). Giving up for now", pspDir.c_str());
			return false;
		}
	}
	auto exists = [&](const Path &path) {
		std::string name;
		if (!pspDir.ComputePathTo(path, name) || name.find('/') != std::string::npos) {
			// Deeper than the listing.
			return File::Exists(path);
		}
		return std::any_of(listing.begin(), listing.end(), [&](const File::FileInfo &f) {
			return f.isDirectory && f.name == name;
		});
	};

	// Create the default directories that a real PSP creates. Good for homebrew so they can
	// expect a standard environment. Skipping THEME though, that's pointless.
	static const PSPDirectories sysDirs[] = {
		DIRECTORY_CHEATS,
		DIRECTORY_SAVEDATA,
		DIRECTORY_SAVESTATE,
		DIRECTORY_GAME,
		DIRECTORY_SYSTEM,
		DIRECTORY_TEXTURES,
		DIRECTORY_PLUGINS,
		DIRECTORY_CACHE,
	};

	for (auto dir : sysDirs) {
		Path path = GetSysDirectory(dir);
		if (exists(path)) {
			// With its .nomedia, from when it was created.
			continue;
		}
		File::CreateFullPath(path);
		if (createNoMedia) {
			// Create a nomedia file in each specified subdirectory.
			File::CreateEmptyFile(path / ".nomedia");
		}
	}
	return true;
}

Path GetGameConfigFilePath(const Path &searchPath, std::string_view gameId, bool *exists) {
	std::string_view ppssppIniFilename = IsVREnabled() ? "_ppssppvr.ini" : "_ppsspp.ini";
	std::string iniFileName = join(gameId, ppssppIniFilename);
	Path iniFileNameFull = FindConfigFile(searchPath, iniFileName, exists);
	return iniFileNameFull;
}

// On iOS, the path to the app documents directory changes on each launch.
// Example path:
// /var/mobile/Containers/Data/Application/0E0E89DE-8D8E-485A-860C-700D8BC87B86/Documents/PSP/GAME/SuicideBarbie
// The GUID part changes on each launch.
bool TryUpdateSavedPath(Path *path) {
#if PPSSPP_PLATFORM(IOS) && !defined(__LIBRETRO__)
	// DEBUG_LOG(Log::Loader, "Original path: %s", path->c_str());
	std::string pathStr = path->ToString();
	if (startsWith(pathStr, "/private/var/mobile/Containers/Data/Application/")) {
		// For in-application files only, strip off the /private prefix if present - it's sometimes there, sometimes not.
		pathStr = pathStr.substr(8);
	}

	const std::string_view applicationRoot = "/var/mobile/Containers/Data/Application/";
	if (startsWith(pathStr, applicationRoot)) {
		size_t documentsPos = pathStr.find("/Documents/");
		if (documentsPos == std::string::npos) {
			return false;
		}
		std::string memstick = g_Config.memStickDirectory.ToString();
		size_t memstickDocumentsPos = memstick.find("/Documents");  // Note: No trailing slash, or we won't find it.
		*path = Path(memstick.substr(0, memstickDocumentsPos) + pathStr.substr(documentsPos));
	}

	if (File::Exists(*path)) {
		return true;
	}

	// Still doesn't exist? Maybe got de-authorized
	// Try to "unlock" the path before the file loader hits it
	Path newFilename = DarwinFileSystemServices::reauthorizeBookmarkByPath(*path);
	if (!newFilename.empty()) {
		INFO_LOG(Log::UI, "Bookmark rename: %s -> %s", path->c_str(), newFilename.c_str());
		*path = newFilename;
		return true;
	}
	
	// Path can't be auto-updated.
#endif
	return false;
}

Path GetFailedBackendsDir() {
	Path failedBackendsDir;
	if (System_GetPropertyBool(SYSPROP_SUPPORTS_PERMISSIONS)) {
		failedBackendsDir = GetSysDirectory(DIRECTORY_APP_CACHE);
	} else {
		failedBackendsDir = GetSysDirectory(DIRECTORY_SYSTEM);
	}
	return failedBackendsDir;
}

std::string GetFriendlyPath(Path path, const Path &rootMatch, std::string_view rootDisplay) {
	const Path &root = rootMatch.empty() ? g_Config.memStickDirectory : rootMatch;

	// Show relative to memstick root if there.
	if (path.StartsWith(root)) {
		std::string p;
		if (root.ComputePathTo(path, p)) {
			return join(rootDisplay, p);
		}
		std::string str = path.ToString();
		if (root.size() < str.length()) {
			return join(rootDisplay, str.substr(root.size()));
		} else {
			return std::string(rootDisplay);
		}
	}

// On iOS and tvOS, HOME is the app's container.
#if !PPSSPP_PLATFORM(ANDROID) && (PPSSPP_PLATFORM(LINUX) || PPSSPP_PLATFORM(MAC) || PPSSPP_PLATFORM(IOS))
	std::string str = path.ToString();
	char *home = getenv("HOME");
	if (home != nullptr && !strncmp(str.c_str(), home, strlen(home))) {
		return "~" + str.substr(strlen(home));
	}
#endif
	return path.ToVisualString();
}

Path GetDefaultDesktopMemStickDirectory() {
	const char *home = getenv("HOME");
#if PPSSPP_PLATFORM(MAC)
	return Path(home ? home : ".") / ".config/ppsspp";
#else
	std::string config;
	if (getenv("XDG_CONFIG_HOME") != nullptr) {
		config = getenv("XDG_CONFIG_HOME");
	} else if (home) {
		config = home + std::string("/.config");
	} else {
		// Just in case.
		config = "./config";
	}
	return Path(config) / "ppsspp";
#endif
}

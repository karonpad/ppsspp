#include <algorithm>
#include <mutex>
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
static int experimentalActiveCombo = 0;
static ExperimentalSlotLimits experimentalSlotLimits;
static bool experimentalSlotLimitsLoaded = false;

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
	experimentalSlotLimits = {};
	experimentalSlotLimitsLoaded = false;
	experimentalMemstickSlot = 1;
	experimentalActiveCombo = 0;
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

// The user bank is deliberately independent of the active user's slot bank.
// Only NativeInit applies the selection, after resolving the host storage tree.
static Path experimentalUserRoot;
static int experimentalUser = 1;

void SetExperimentalUserRoot(const Path &root) {
	experimentalUserRoot = root;
	experimentalUser = 1;
}

bool ExperimentalUsersAvailable() {
	return !experimentalUserRoot.empty();
}

int GetExperimentalUser() {
	return experimentalUser;
}

static Path UserBank() {
	return experimentalUserRoot / "PSP-USERS";
}

Path GetExperimentalUserPath(int id) {
	if (experimentalUserRoot.empty() || id < 1 || id > EXPERIMENTAL_USER_COUNT)
		return Path();
	if (id == 1)
		return experimentalUserRoot;
	return UserBank() / StringFromFormat("PSP-%03d", id);
}

// Independent of both the selected top-level user and per-user slot limits.
// Two records keep the last good value if writing the other fails.
static Path UserLimitPath(int index) {
	return UserBank() / StringFromFormat("limit-%d.txt", index);
}
static std::string EncodeUserLimit(int generation, int limit) {
	return StringFromFormat("UL1:%09d:%03d\n", generation, limit);
}
static int LatestUserLimit(int *generation, int *limit) {
	*generation = 0;
	*limit = EXPERIMENTAL_USER_COUNT;
	int latest = -1;
	for (int i = 0; i < 2; ++i) {
		std::string data;
		if (!File::ReadBinaryFileToString(UserLimitPath(i), &data) || data.size() != 18 || data.compare(0, 4, "UL1:") != 0)
			continue;
		int gen = 0;
		bool valid = true;
		for (size_t j = 4; j < 13; ++j) {
			if (data[j] < '0' || data[j] > '9') {
				valid = false;
				break;
			}
			gen = gen * 10 + data[j] - '0';
		}
		const int count = ParseExperimentalSlot(std::string_view(data).substr(14, 3));
		if (!valid || gen <= *generation || !count || EncodeUserLimit(gen, count) != data)
			continue;
		*generation = gen;
		*limit = count;
		latest = i;
	}
	return latest;
}
int GetExperimentalUserLimit() {
	if (!ExperimentalUsersAvailable())
		return EXPERIMENTAL_USER_COUNT;
	int generation, limit;
	// If existing limit records are both unreadable, fail closed for new users.
	if (LatestUserLimit(&generation, &limit) < 0 && (File::Exists(UserLimitPath(0)) || File::Exists(UserLimitPath(1))))
		return 1;
	return limit;
}
bool SaveExperimentalUserLimit(int limit, std::string *error) {
	if (!ExperimentalUsersAvailable() || limit < 1 || limit > EXPERIMENTAL_USER_COUNT) {
		*error = "Invalid PSP user limit (1-999)";
		return false;
	}
	int generation, oldLimit;
	const int latest = LatestUserLimit(&generation, &oldLimit);
	if (generation >= 999999999 ||
		(latest < 0 && (File::Exists(UserLimitPath(0)) || File::Exists(UserLimitPath(1))))) {
		*error = "Existing PSP user limit could not be safely updated";
		return false;
	}
	if (!WriteVerifiedSlotText(UserLimitPath(latest == 0 ? 1 : 0), EncodeUserLimit(generation + 1, limit))) {
		*error = "Couldn't save PSP user limit";
		return false;
	}
	return true;
}

Path GetExperimentalISOPath(ExperimentalISOFolder folder) {
	if (!ExperimentalUsersAvailable() || g_Config.memStickDirectory.empty())
		return Path();
	switch (folder) {
	case ExperimentalISOFolder::Shared:
		return experimentalUserRoot / "ISO-SHARED";
	case ExperimentalISOFolder::User:
		return GetExperimentalUserPath(GetExperimentalUser()) / "ISO-USER";
	case ExperimentalISOFolder::Memstick:
		return g_Config.memStickDirectory / "ISO";
	}
	return Path();
}

bool EnsureExperimentalISOFolders() {
	// This is also called during startup; do not use a stale root before slots are loaded.
	if (!ExperimentalUsersAvailable() || GetExperimentalUserPath(GetExperimentalUser()) != GetExperimentalMemstickBase() ||
		g_Config.memStickDirectory != GetExperimentalMemstickSlotPath(GetExperimentalMemstickSlot()))
		return false;
	bool success = true;
	for (auto kind : {ExperimentalISOFolder::Shared, ExperimentalISOFolder::User, ExperimentalISOFolder::Memstick}) {
		const Path path = GetExperimentalISOPath(kind);
		if (path.empty() || (!File::IsDirectory(path) && (!File::CreateFullPath(path) || !File::IsDirectory(path)))) {
			WARN_LOG(Log::IO, "Could not create managed ISO folder: %s", path.c_str());
			success = false;
		}
	}
	return success;
}

static Path UserNamePath(int id) {
	return UserBank() / StringFromFormat("user-%03d.name.txt", id);
}

static bool UserExists(int id) {
	if (!ExperimentalUsersAvailable() || id < 1 || id > EXPERIMENTAL_USER_COUNT)
		return false;
	const Path root = GetExperimentalUserPath(id);
	if (id == 1)
		return File::IsDirectory(root);
	std::string marker;
	return File::IsDirectory(root) &&
		File::ReadBinaryFileToString(root / "experimental-user.txt", &marker) &&
		marker == StringFromFormat("PSPU1:%03d\n", id) &&
		File::IsDirectory(GetPSPFolderOf(root) / "SYSTEM");
}

static bool ValidUserName(std::string_view name) {
	if (name.empty() || name.size() > 180)
		return false;
	for (unsigned char c : name)
		if (c < 32 || c == 127)
			return false;
	return true;
}

std::vector<int> ListExperimentalUsers() {
	std::vector<int> users;
	if (!ExperimentalUsersAvailable())
		return users;
	users.push_back(1);
	std::vector<File::FileInfo> listing;
	if (File::GetFilesInDir(UserBank(), &listing)) {
		for (const auto &entry : listing) {
			if (!entry.isDirectory || entry.name.size() != 7 || entry.name.compare(0, 4, "PSP-") != 0)
				continue;
			const int id = ParseExperimentalSlot(std::string_view(entry.name).substr(4));
			if (id > 1 && UserExists(id))
				users.push_back(id);
		}
	}
	std::sort(users.begin(), users.end());
	users.erase(std::unique(users.begin(), users.end()), users.end());
	return users;
}

std::string GetExperimentalUserName(int id) {
	std::string name;
	if (ExperimentalUsersAvailable() && id >= 1 && id <= EXPERIMENTAL_USER_COUNT &&
		File::ReadBinaryFileToString(UserNamePath(id), &name) && ValidUserName(name))
		return name;
	return id == 1 ? "PSP" : StringFromFormat("PSP-%03d", id);
}

bool RenameExperimentalUser(int id, std::string_view name, std::string *error) {
	if (!UserExists(id) || !ValidUserName(name)) {
		*error = "Invalid user or name (1-180 UTF-8 bytes)";
		return false;
	}
	if (!WriteVerifiedSlotText(UserNamePath(id), name)) {
		*error = "Couldn't write user name";
		return false;
	}
	return true;
}

bool CreateExperimentalUser(int id, std::string_view name, std::string *error) {
	if (!ExperimentalUsersAvailable() || id < 2 || id > EXPERIMENTAL_USER_COUNT || !ValidUserName(name)) {
		*error = "Invalid new user or name (002-999, 1-180 UTF-8 bytes)";
		return false;
	}
	if (id > GetExperimentalUserLimit()) {
		*error = "New PSP user exceeds the configured limit";
		return false;
	}
	const Path root = GetExperimentalUserPath(id);
	// Never adopt or overwrite an unrelated / incomplete directory.
	if (File::Exists(root)) {
		*error = "User folder already exists; choose another number";
		return false;
	}
	const Path system = GetPSPFolderOf(root) / "SYSTEM";
	if (!File::CreateFullPath(system) || !File::IsDirectoryWritable(system) ||
		!WriteVerifiedSlotText(UserNamePath(id), name) ||
		!WriteVerifiedSlotText(root / "experimental-user.txt", StringFromFormat("PSPU1:%03d\n", id))) {
		*error = "Couldn't create user; any partial folder was left intact";
		return false;
	}
	if (!UserExists(id)) {
		*error = "New user could not be verified";
		return false;
	}
	// These are convenience directories, not a condition of a valid PSP environment.
	File::CreateFullPath(root / "ISO-USER");
	File::CreateFullPath(root / "ISO");
	return true;
}

// Two alternating records preserve the previous selection on a failed write.
// The record has strict length/digit validation and a read-back check on write.
struct ExperimentalUserSelection {
	int generation = 0;
	int id = 1;
};
static Path UserSelectionPath(int index) {
	return UserBank() / StringFromFormat("active-%d.txt", index);
}
static std::string EncodeUserSelection(const ExperimentalUserSelection &s) {
	return StringFromFormat("PU1:%09d:%03d\n", s.generation, s.id);
}
static bool ReadUserSelection(int index, ExperimentalUserSelection *s) {
	std::string data;
	if (!File::ReadBinaryFileToString(UserSelectionPath(index), &data) ||
		data.size() != 18 || data.compare(0, 4, "PU1:") != 0)
		return false;
	int generation = 0;
	for (size_t i = 4; i < 13; ++i) {
		if (data[i] < '0' || data[i] > '9')
			return false;
		generation = generation * 10 + data[i] - '0';
	}
	ExperimentalUserSelection candidate;
	candidate.generation = generation;
	candidate.id = ParseExperimentalSlot(std::string_view(data).substr(14, 3));
	if (generation <= 0 || !candidate.id || EncodeUserSelection(candidate) != data)
		return false;
	*s = candidate;
	return true;
}
static int LatestUserSelection(ExperimentalUserSelection *selection, bool requireExistingUser) {
	int latest = -1;
	*selection = {};
	for (int i = 0; i < 2; ++i) {
		ExperimentalUserSelection candidate;
		if (ReadUserSelection(i, &candidate) && candidate.generation > selection->generation &&
			(!requireExistingUser || UserExists(candidate.id))) {
			*selection = candidate;
			latest = i;
		}
	}
	return latest;
}
void LoadExperimentalUser(const Path &root) {
	SetExperimentalUserRoot(root);
	if (!ExperimentalUsersAvailable())
		return;
	ExperimentalUserSelection selection;
	if (LatestUserSelection(&selection, true) >= 0) {
		experimentalUser = selection.id;
		g_Config.memStickDirectory = GetExperimentalUserPath(selection.id);
	}
}
bool ScheduleExperimentalUser(int id, std::string *error) {
	if (!UserExists(id)) {
		*error = "User does not exist or its storage cannot be read";
		return false;
	}
	const Path system = GetPSPFolderOf(GetExperimentalUserPath(id)) / "SYSTEM";
	if (!File::CreateFullPath(system) || !File::IsDirectoryWritable(system)) {
		*error = "Target user storage is not writable";
		return false;
	}
	ExperimentalUserSelection latest, usable;
	const int newest = LatestUserSelection(&latest, false);
	const int previous = LatestUserSelection(&usable, true);
	if (latest.generation >= 999999999 ||
		(newest < 0 && (File::Exists(UserSelectionPath(0)) || File::Exists(UserSelectionPath(1))))) {
		*error = "User selection records could not be safely updated";
		return false;
	}
	ExperimentalUserSelection next;
	next.generation = latest.generation + 1;
	next.id = id;
	// Preserve the last usable record even if the newest points at a missing user.
	if (!WriteVerifiedSlotText(UserSelectionPath(previous == 0 ? 1 : 0), EncodeUserSelection(next))) {
		*error = "Couldn't save user selection";
		return false;
	}
	// Do not change the live config or paths. The old user's shutdown still saves there.
	return true;
}

// Two alternating selection records. Keep the previous complete record intact
// until the new pair has been written and read back, even on SAF without rename.
struct SlotSelection {
	int generation = 0;
	int nand = 1;
	int memstick = 1;
	int combo = 0;
};
static Path SelectionPath(int index) {
	return ExperimentalBasePSP() / "SYSTEM" / StringFromFormat("experimental-selection-%d.txt", index);
}
static std::string EncodeSelection(const SlotSelection &s) {
	return StringFromFormat("%09d:%03d:%03d:%03d\n", s.generation, s.nand, s.memstick, s.combo);
}
static int ParseDigits(std::string_view str) {
	if (str.empty() || str.size() > 9)
		return -1;
	int number = 0;
	for (char ch : str) {
		if (ch < '0' || ch > '9')
			return -1;
		number = number * 10 + ch - '0';
	}
	return number;
}
static bool ReadSelection(int index, SlotSelection *s) {
	std::string data;
	if (!File::ReadBinaryFileToString(SelectionPath(index), &data) || data.size() != 22 ||
		data[9] != ':' || data[13] != ':' || data[17] != ':' || data[21] != '\n')
		return false;
	const std::string_view v(data);
	SlotSelection parsed;
	parsed.generation = ParseDigits(v.substr(0, 9));
	parsed.nand = ParseExperimentalSlot(v.substr(10, 3));
	parsed.memstick = ParseExperimentalSlot(v.substr(14, 3));
	parsed.combo = ParseDigits(v.substr(18, 3));
	if (parsed.generation <= 0 || !parsed.nand || !parsed.memstick || parsed.combo < 0 ||
		EncodeSelection(parsed) != data)
		return false;
	*s = parsed;
	return true;
}
static int LatestSelection(SlotSelection *s) {
	SlotSelection a, b;
	const bool hasA = ReadSelection(0, &a);
	const bool hasB = ReadSelection(1, &b);
	if (!hasA && !hasB)
		return -1;
	if (hasA && (!hasB || a.generation >= b.generation)) {
		*s = a;
		return 0;
	}
	*s = b;
	return 1;
}
static bool SelectionTargetsExist(const SlotSelection &s) {
	return (s.nand == 1 || File::IsDirectory(GetExperimentalNandSlotPath(s.nand))) &&
		File::IsDirectory(GetExperimentalMemstickSlotPath(s.memstick));
}
static bool LoadUsableSelection(SlotSelection *s) {
	const int latest = LatestSelection(s);
	if (latest < 0)
		return false;
	if (SelectionTargetsExist(*s))
		return true;
	WARN_LOG(Log::System, "Experimental selection target missing, trying previous pair");
	return ReadSelection(1 - latest, s) && SelectionTargetsExist(*s);
}
// The limits have their own alternating journal in the shared base. They
// never alter selection markers, filenames, or existing profile definitions.
static Path SlotLimitsPath(int index) {
	return ExperimentalBasePSP() / "SYSTEM" / StringFromFormat("experimental-slot-limits-%d.txt", index);
}

static bool ValidSlotLimits(const ExperimentalSlotLimits &limits) {
	for (int n : {limits.nand, limits.memstick, limits.combo, limits.gameProfiles})
		if (n < 1 || n > 999)
			return false;
	return true;
}

static std::string EncodeSlotLimits(int generation, const ExperimentalSlotLimits &limits) {
	return StringFromFormat("SL1:%09d:%03d:%03d:%03d:%03d\n",
		generation, limits.nand, limits.memstick, limits.combo, limits.gameProfiles);
}

static int LatestSlotLimits(ExperimentalSlotLimits *limits, int *generation) {
	int latest = -1;
	*generation = 0;
	*limits = {};
	for (int i = 0; i < 2; ++i) {
		std::string data;
		if (!File::ReadBinaryFileToString(SlotLimitsPath(i), &data))
			continue;
		if (data.size() != 30 || data.compare(0, 4, "SL1:") != 0)
			continue;
		const std::string_view v(data);
		const int gen = ParseDigits(v.substr(4, 9));
		ExperimentalSlotLimits candidate;
		candidate.nand = ParseDigits(v.substr(14, 3));
		candidate.memstick = ParseDigits(v.substr(18, 3));
		candidate.combo = ParseDigits(v.substr(22, 3));
		candidate.gameProfiles = ParseDigits(v.substr(26, 3));
		if (gen <= *generation || !ValidSlotLimits(candidate) || EncodeSlotLimits(gen, candidate) != data)
			continue;
		*generation = gen;
		*limits = candidate;
		latest = i;
	}
	return latest;
}

ExperimentalSlotLimits GetExperimentalSlotLimits() {
	if (GetExperimentalMemstickBase().empty())
		return {};
	if (!experimentalSlotLimitsLoaded) {
		int generation;
		LatestSlotLimits(&experimentalSlotLimits, &generation);
		experimentalSlotLimitsLoaded = true;
	}
	return experimentalSlotLimits;
}

bool SaveExperimentalSlotLimits(const ExperimentalSlotLimits &limits, std::string *error) {
	if (GetExperimentalMemstickBase().empty() || !ValidSlotLimits(limits)) {
		*error = "Invalid slot limits (1-999)";
		return false;
	}
	ExperimentalSlotLimits old;
	int generation;
	const int latest = LatestSlotLimits(&old, &generation);
	if (generation >= 999999999) {
		*error = "Slot limits generation limit reached";
		return false;
	}
	// If neither record is readable but one exists, avoid replacing it.
	if (latest < 0 && (File::Exists(SlotLimitsPath(0)) || File::Exists(SlotLimitsPath(1)))) {
		*error = "Existing slot limits could not be read";
		return false;
	}
	if (!WriteVerifiedSlotText(SlotLimitsPath(latest == 0 ? 1 : 0), EncodeSlotLimits(generation + 1, limits))) {
		*error = "Couldn't save slot limits";
		return false;
	}
	experimentalSlotLimits = limits;
	experimentalSlotLimitsLoaded = true;
	return true;
}

static bool PersistSelection(int nand, int memstick, int combo, std::string *error) {
	SlotSelection old;
	const int latest = LatestSelection(&old);
	if (old.generation >= 999999999) {
		*error = "Selection generation limit reached";
		return false;
	}
	SlotSelection next;
	next.generation = old.generation + 1;
	next.nand = nand;
	next.memstick = memstick;
	next.combo = combo;
	if (!WriteVerifiedSlotText(SelectionPath(latest == 0 ? 1 : 0), EncodeSelection(next))) {
		*error = "Couldn't save slot combination";
		return false;
	}
	return true;
}

void LoadExperimentalMemstickSlot() {
	SetExperimentalMemstickBase(g_Config.memStickDirectory);
	if (experimentalMemstickBase.empty())
		return;
	SlotSelection selection;
	int slot = 1;
	if (LoadUsableSelection(&selection)) {
		slot = selection.memstick;
		experimentalActiveCombo = selection.combo;
	} else {
		std::string saved;
		if (!File::ReadBinaryFileToString(MemstickSlotMarker(), &saved))
			return;
		slot = ParseExperimentalSlot(saved);
	}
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
	if (slot > GetExperimentalSlotLimits().memstick && !File::IsDirectory(target)) {
		*error = "New Memory Stick slot exceeds the configured limit";
		return false;
	}
	if (!File::CreateFullPath(target) || !File::IsDirectory(target) || !File::IsDirectoryWritable(target)) {
		*error = "Couldn't create memory stick slot: " + target.ToString();
		return false;
	}
	if (!PersistSelection(experimentalNandSlot, slot, 0, error))
		return false;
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
	const bool nand = kind == ExperimentalSlotKind::Nand;
	std::vector<int> slots{1, nand ? experimentalNandSlot : experimentalMemstickSlot};
	const Path root = ExperimentalBasePSP() / (nand ? "NAND-SLOTS" : "MEMSTICK-SLOTS");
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
	// Recover known slots from independent metadata when the storage provider
	// omits them from the directory listing. No 999-slot filesystem sweep.
	auto addKnown = [&](int slot) {
		if (slot <= 1 || slot > 999 || std::find(slots.begin(), slots.end(), slot) != slots.end())
			return;
		const Path path = nand ? GetExperimentalNandSlotPath(slot) : GetExperimentalMemstickSlotPath(slot);
		if (File::IsDirectory(path))
			slots.push_back(slot);
	};
	for (int index = 0; index < 2; ++index) {
		SlotSelection selection;
		if (ReadSelection(index, &selection))
			addKnown(nand ? selection.nand : selection.memstick);
	}
	std::vector<File::FileInfo> names;
	const Path namesRoot = SlotNamePath(kind, 1).NavigateUp();
	if (File::GetFilesInDir(namesRoot, &names)) {
		for (const auto &name : names) {
			if (!name.isDirectory && name.name.size() == 12 && name.name.compare(0, 5, "slot-") == 0 &&
				name.name.compare(8, 4, ".txt") == 0)
				addKnown(ParseExperimentalSlot(std::string_view(name.name).substr(5, 3)));
		}
	}
	for (const auto &combo : ListExperimentalCombos())
		addKnown(nand ? combo.nand : combo.memstick);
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
	SlotSelection selection;
	if (LoadUsableSelection(&selection)) {
		experimentalNandSlot = selection.nand;
		experimentalActiveCombo = selection.combo;
		return;
	}
	experimentalActiveCombo = 0;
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
	if (slot > GetExperimentalSlotLimits().nand && !File::IsDirectory(target)) {
		*error = "New NAND slot exceeds the configured limit";
		return false;
	}
	if (!File::CreateFullPath(target) || !File::IsDirectory(target)) {
		*error = "Couldn't create NAND slot: " + target.ToString();
		return false;
	}
	if (!PersistSelection(slot, experimentalMemstickSlot, 0, error))
		return false;
	experimentalActiveCombo = 0;
	experimentalNandSlot = slot;
	g_Config.nandRootDirectory = target;
	INFO_LOG(Log::System, "Selected NAND slot %d: %s", slot, target.c_str());
	return true;
}

static Path ComboDirectory() {
	return ExperimentalBasePSP() / "SYSTEM" / "EXPERIMENTAL-COMBOS";
}
static Path ComboFile(int id) {
	return ComboDirectory() / StringFromFormat("combo-%03d.txt", id);
}
static bool ValidComboName(std::string_view name) {
	if (name.empty() || name.size() > 180)
		return false;
	for (unsigned char ch : name) {
		if (ch < 32 || ch == 127)
			return false;
	}
	return true;
}
bool ReadExperimentalCombo(int id, ExperimentalCombo *combo) {
	if (id < 1 || id > EXPERIMENTAL_COMBO_COUNT || GetExperimentalMemstickBase().empty())
		return false;
	std::string data;
	if (!File::ReadBinaryFileToString(ComboFile(id), &data) || data.size() < 9 ||
		data.size() > 188 || data[3] != ':' || data[7] != '\n')
		return false;
	ExperimentalCombo result;
	result.id = id;
	result.nand = ParseExperimentalSlot(std::string_view(data).substr(0, 3));
	result.memstick = ParseExperimentalSlot(std::string_view(data).substr(4, 3));
	result.name = data.substr(8);
	if (!result.nand || !result.memstick || !ValidComboName(result.name))
		return false;
	*combo = result;
	return true;
}
std::vector<ExperimentalCombo> ListExperimentalCombos() {
	std::vector<ExperimentalCombo> combos;
	if (GetExperimentalMemstickBase().empty())
		return combos;
	std::vector<File::FileInfo> files;
	if (File::GetFilesInDir(ComboDirectory(), &files)) {
		for (const auto &file : files) {
			if (file.isDirectory || file.name.size() != 13 || file.name.compare(0, 6, "combo-") != 0 ||
				file.name.compare(9, 4, ".txt") != 0)
				continue;
			ExperimentalCombo combo;
			if (ReadExperimentalCombo(ParseExperimentalSlot(std::string_view(file.name).substr(6, 3)), &combo))
				combos.push_back(combo);
		}
	}
	std::sort(combos.begin(), combos.end(), [](const ExperimentalCombo &a, const ExperimentalCombo &b) { return a.id < b.id; });
	return combos;
}
bool SaveExperimentalCombo(const ExperimentalCombo &combo, std::string *error) {
	if (GetExperimentalMemstickBase().empty() || combo.id < 1 || combo.id > 999 ||
		combo.nand < 1 || combo.nand > 999 || combo.memstick < 1 || combo.memstick > 999 ||
		!ValidComboName(combo.name)) {
		*error = "Invalid combo number or name (1-180 UTF-8 bytes)";
		return false;
	}
	if (combo.id > GetExperimentalSlotLimits().combo) {
		ExperimentalCombo existing;
		if (!ReadExperimentalCombo(combo.id, &existing)) {
			*error = "New combo exceeds the configured limit";
			return false;
		}
	}
	const std::string record = StringFromFormat("%03d:%03d\n", combo.nand, combo.memstick) + combo.name;
	if (!WriteVerifiedSlotText(ComboFile(combo.id), record)) {
		*error = "Couldn't save combo";
		return false;
	}
	return true;
}
bool DeleteExperimentalCombo(int id, std::string *error) {
	ExperimentalCombo combo;
	if (!ReadExperimentalCombo(id, &combo) || !File::Delete(ComboFile(id))) {
		*error = "Couldn't delete combo";
		return false;
	}
	if (experimentalActiveCombo == id)
		experimentalActiveCombo = 0;
	return true;
}
int GetExperimentalActiveCombo() {
	ExperimentalCombo combo;
	if (ReadExperimentalCombo(experimentalActiveCombo, &combo) &&
		combo.nand == experimentalNandSlot && combo.memstick == experimentalMemstickSlot)
		return experimentalActiveCombo;
	return 0;
}
bool ScheduleExperimentalCombo(int id, std::string *error) {
	ExperimentalCombo combo;
	if (!ReadExperimentalCombo(id, &combo)) {
		*error = "Combo not found";
		return false;
	}
	if (g_Config.nandRootDirectory != GetExperimentalNandSlotPath(experimentalNandSlot)) {
		*error = "An external NAND override is active";
		return false;
	}
	SlotSelection selection;
	selection.nand = combo.nand;
	selection.memstick = combo.memstick;
	if (!SelectionTargetsExist(selection)) {
		*error = "A referenced slot is missing; no changes made";
		return false;
	}
	// Never change the live NAND or memory stick while the old config is active.
	return PersistSelection(combo.nand, combo.memstick, combo.id, error);
}

// Only standard PSP disc IDs are accepted, never arbitrary guest paths.
bool IsExperimentalGameComboID(std::string_view gameId) {
	if (gameId.size() != 9)
		return false;
	for (size_t i = 0; i < gameId.size(); ++i) {
		const char ch = gameId[i];
		if (i < 4 ? (ch < 'A' || ch > 'Z') : (ch < '0' || ch > '9'))
			return false;
	}
	return true;
}

static Path GameComboFile(std::string_view gameId) {
	return ExperimentalBasePSP() / "SYSTEM" / "EXPERIMENTAL-GAME-COMBOS" / (std::string(gameId) + ".txt");
}

bool ReadExperimentalGameCombo(std::string_view gameId, int *comboId) {
	*comboId = 0;
	if (!IsExperimentalGameComboID(gameId) || GetExperimentalMemstickBase().empty())
		return true;
	const Path path = GameComboFile(gameId);
	std::string record;
	if (!File::ReadBinaryFileToString(path, &record))
		return !File::Exists(path);
	if (record.size() != 4 || record[3] != '\n')
		return false;
	const int id = ParseDigits(std::string_view(record).substr(0, 3));
	if (id < 0 || id > EXPERIMENTAL_COMBO_COUNT)
		return false;
	*comboId = id;
	return true;
}

bool SaveExperimentalGameCombo(std::string_view gameId, int comboId, std::string *error) {
	if (!IsExperimentalGameComboID(gameId) || GetExperimentalMemstickBase().empty() ||
		comboId < 0 || comboId > EXPERIMENTAL_COMBO_COUNT) {
		*error = "Invalid game or combo ID";
		return false;
	}
	ExperimentalCombo combo;
	if (comboId != 0 && !ReadExperimentalCombo(comboId, &combo)) {
		*error = "Combo not found";
		return false;
	}
	// Keep an explicit zero rather than deleting files. The shared binding
	// is independent of the currently selected Memory Stick's game INI.
	if (!WriteVerifiedSlotText(GameComboFile(gameId), StringFromFormat("%03d\n", comboId))) {
		*error = "Couldn't save game combo binding";
		return false;
	}
	return true;
}

static Path GameProfilesFile(std::string_view gameId, int index) {
	return ExperimentalBasePSP() / "SYSTEM" / "EXPERIMENTAL-GAME-COMBOS" /
		(std::string(gameId) + StringFromFormat(".multi-%d.txt", index));
}

const ExperimentalGameComboEntry *FindExperimentalGameEntry(const ExperimentalGameProfiles &p, int id) {
	for (const auto &entry : p.entries)
		if (entry.id == id)
			return &entry;
	return nullptr;
}

std::string DescribeExperimentalGameEntry(const ExperimentalGameComboEntry &entry) {
	ExperimentalCombo combo;
	std::string label = StringFromFormat("%03d - %s [C:%03d", entry.id, entry.name.c_str(), entry.combo);
	if (ReadExperimentalCombo(entry.combo, &combo))
		label += StringFromFormat(" N:%03d / MS:%03d]", combo.nand, combo.memstick);
	else
		label += " / missing]";
	if (!entry.memo.empty())
		label += " - " + entry.memo;
	return label;
}

static bool ValidGameProfiles(const ExperimentalGameProfiles &p) {
	const int mode = (int)p.mode;
	if (p.generation < 0 || p.generation > 999999999 || mode < 0 || mode > 3 || p.entries.size() > 999)
		return false;
	bool used[1000]{};
	for (const auto &e : p.entries) {
		if (e.id < 1 || e.id > 999 || used[e.id] || e.combo < 1 || e.combo > 999 ||
			!ValidComboName(e.name) || e.memo.size() > 512)
			return false;
		used[e.id] = true;
		for (unsigned char ch : e.memo)
			if (ch < 32 || ch == 127)
				return false;
	}
	const auto validRef = [&](int id) { return id == 0 || (id >= 1 && id <= 999 && used[id]); };
	return validRef(p.defaultId) && validRef(p.lastId) &&
		(p.mode == ExperimentalGameComboMode::Current || (!p.entries.empty() && p.defaultId != 0));
}

static std::string EncodeGameProfiles(const ExperimentalGameProfiles &p) {
	std::string data = StringFromFormat("GCP1:%09d:%d:%03d:%03d\n", p.generation, (int)p.mode, p.defaultId, p.lastId);
	for (const auto &e : p.entries)
		data += StringFromFormat("%03d:%03d:", e.id, e.combo) + e.name + "\t" + e.memo + "\n";
	return data;
}

static bool DecodeGameProfiles(std::string_view data, ExperimentalGameProfiles *out) {
	if (data.size() < 25 || data.size() > 710000 || data.substr(0, 5) != "GCP1:" ||
		data[14] != ':' || data[16] != ':' || data[20] != ':' || data[24] != '\n')
		return false;
	ExperimentalGameProfiles p;
	p.generation = ParseDigits(data.substr(5, 9));
	p.mode = (ExperimentalGameComboMode)ParseDigits(data.substr(15, 1));
	p.defaultId = ParseDigits(data.substr(17, 3));
	p.lastId = ParseDigits(data.substr(21, 3));
	if (p.generation <= 0)
		return false;
	size_t offset = 25;
	while (offset < data.size()) {
		const size_t end = data.find('\n', offset);
		if (end == std::string_view::npos || p.entries.size() >= 999)
			return false;
		const auto line = data.substr(offset, end - offset);
		const size_t tab = line.find('\t');
		if (line.size() < 10 || line[3] != ':' || line[7] != ':' || tab == std::string_view::npos || tab < 9)
			return false;
		ExperimentalGameComboEntry e;
		e.id = ParseDigits(line.substr(0, 3));
		e.combo = ParseDigits(line.substr(4, 3));
		e.name = std::string(line.substr(8, tab - 8));
		e.memo = std::string(line.substr(tab + 1));
		p.entries.push_back(std::move(e));
		offset = end + 1;
	}
	if (!ValidGameProfiles(p) || EncodeGameProfiles(p) != data)
		return false;
	*out = std::move(p);
	return true;
}

// A separate two-record journal leaves the old single-binding file untouched.
static int LatestGameProfiles(std::string_view gameId, ExperimentalGameProfiles *out) {
	int latest = -1;
	bool hadFile = false;
	for (int i = 0; i < 2; ++i) {
		const Path path = GameProfilesFile(gameId, i);
		std::string data;
		if (!File::ReadBinaryFileToString(path, &data)) {
			hadFile |= File::Exists(path);
			continue;
		}
		hadFile = true;
		ExperimentalGameProfiles p;
		if (DecodeGameProfiles(data, &p) && (latest < 0 || p.generation > out->generation)) {
			*out = std::move(p);
			latest = i;
		}
	}
	return latest < 0 && hadFile ? -2 : latest;
}

bool ReadExperimentalGameProfiles(std::string_view gameId, ExperimentalGameProfiles *profiles) {
	*profiles = {};
	if (!IsExperimentalGameComboID(gameId) || GetExperimentalMemstickBase().empty())
		return true;
	const int latest = LatestGameProfiles(gameId, profiles);
	if (latest >= 0)
		return true;
	if (latest == -2)
		return false;
	int legacy = 0;
	if (!ReadExperimentalGameCombo(gameId, &legacy))
		return false;
	if (legacy) {
		ExperimentalCombo combo;
		const std::string name = ReadExperimentalCombo(legacy, &combo) ? combo.name : StringFromFormat("Combo %03d", legacy);
		profiles->entries.push_back({1, legacy, name, ""});
		profiles->mode = ExperimentalGameComboMode::Default;
		profiles->defaultId = 1;
	}
	return true;
}

bool SaveExperimentalGameProfiles(std::string_view gameId, const ExperimentalGameProfiles &profiles, std::string *error) {
	if (!IsExperimentalGameComboID(gameId) || GetExperimentalMemstickBase().empty() || !ValidGameProfiles(profiles)) {
		*error = "Invalid game profile (name: 1-180 bytes, memo: 0-512 bytes, single line)";
		return false;
	}
	ExperimentalGameProfiles old;
	const int latest = LatestGameProfiles(gameId, &old);
	if (latest == -2 || old.generation != profiles.generation || old.generation >= 999999999) {
		*error = "Game profile changed or could not be read; reopen the settings";
		return false;
	}
	// Existing over-limit profiles can still be edited, reordered and used.
	// Only growth is blocked, so reducing the cap cannot invalidate a journal.
	if (profiles.entries.size() > old.entries.size() &&
		profiles.entries.size() > (size_t)GetExperimentalSlotLimits().gameProfiles) {
		*error = "New game profile exceeds the configured limit";
		return false;
	}
	ExperimentalGameProfiles next = profiles;
	++next.generation;
	if (!WriteVerifiedSlotText(GameProfilesFile(gameId, latest == 0 ? 1 : 0), EncodeGameProfiles(next))) {
		*error = "Couldn't save game profiles";
		return false;
	}
	return true;
}

// NativeInit runs after the previous Android activity's native shutdown.
// Keep the handoff in memory only: a process kill or crash must not cause a later surprise launch.
struct ExperimentalGameBoot {
	Path path;
	Path base;
	std::string gameId;
	int user = 0;
	int entry = 0;
	ExperimentalCombo combo;
	uint64_t initSerial = 0;
	uint64_t shutdownSerial = 0;
};
static ExperimentalGameBoot experimentalGameBoot;
static std::mutex experimentalRestartMutex;
static uint64_t experimentalInitSerial = 0;
static uint64_t experimentalShutdownSerial = 0;
static std::string experimentalRestartReport;
static std::string experimentalRestartOutcome;

void MarkExperimentalNativeInit() {
	std::lock_guard<std::mutex> lock(experimentalRestartMutex);
	++experimentalInitSerial;
}
void MarkExperimentalNativeShutdown() {
	std::lock_guard<std::mutex> lock(experimentalRestartMutex);
	++experimentalShutdownSerial;
}
std::string GetExperimentalRestartDiagnostic() {
	std::lock_guard<std::mutex> lock(experimentalRestartMutex);
	std::string report = StringFromFormat("NativeInit: %llu / NativeShutdown completed: %llu",
		(unsigned long long)experimentalInitSerial, (unsigned long long)experimentalShutdownSerial);
	if (!experimentalRestartReport.empty())
		report += "\n" + experimentalRestartReport + "\n" + experimentalRestartOutcome;
	else
		report += "\nNo game combo restart recorded in this process.";
	return report;
}
void RecordExperimentalGameBootOutcome(std::string_view outcome) {
	std::lock_guard<std::mutex> lock(experimentalRestartMutex);
	experimentalRestartOutcome = std::string(outcome);
	INFO_LOG(Log::System, "Extend combo restart: %s; %s", experimentalRestartReport.c_str(), experimentalRestartOutcome.c_str());
}

void QueueExperimentalGameBoot(const Path &path, std::string_view gameId, int entryId, const ExperimentalCombo &combo) {
	std::lock_guard<std::mutex> lock(experimentalRestartMutex);
	experimentalGameBoot.initSerial = experimentalInitSerial;
	experimentalGameBoot.shutdownSerial = experimentalShutdownSerial;
	experimentalRestartReport = StringFromFormat("Before: U%03d C%03d N%03d MS%03d\nRequested: U%03d C%03d N%03d MS%03d\nGame: %.*s / profile %03d",
		GetExperimentalUser(), GetExperimentalActiveCombo(), GetExperimentalNandSlot(), GetExperimentalMemstickSlot(),
		GetExperimentalUser(), combo.id, combo.nand, combo.memstick, (int)gameId.size(), gameId.data(), entryId);
	experimentalRestartOutcome = "Restart requested; awaiting native shutdown and init.";
	INFO_LOG(Log::System, "Extend combo restart requested: %s", experimentalRestartReport.c_str());
	experimentalGameBoot.path = path;
	experimentalGameBoot.base = GetExperimentalMemstickBase();
	experimentalGameBoot.gameId = std::string(gameId);
	experimentalGameBoot.user = GetExperimentalUser();
	experimentalGameBoot.entry = entryId;
	experimentalGameBoot.combo = combo;
}

Path TakeExperimentalGameBoot(std::string *error) {
	ExperimentalGameBoot pending;
	bool lifecycleOK = false;
	{
		std::lock_guard<std::mutex> lock(experimentalRestartMutex);
		pending = experimentalGameBoot;
		experimentalGameBoot = {};
		if (pending.path.empty())
			return Path();
		lifecycleOK = experimentalInitSerial == pending.initSerial + 1 &&
			experimentalShutdownSerial == pending.shutdownSerial + 1;
		experimentalRestartReport += StringFromFormat("\nAfter: U%03d C%03d N%03d MS%03d\nNativeInit: %llu -> %llu\nNativeShutdown completed: %llu -> %llu",
			GetExperimentalUser(), GetExperimentalActiveCombo(), GetExperimentalNandSlot(), GetExperimentalMemstickSlot(),
			(unsigned long long)pending.initSerial, (unsigned long long)experimentalInitSerial,
			(unsigned long long)pending.shutdownSerial, (unsigned long long)experimentalShutdownSerial);
	}
	if (!lifecycleOK) {
		*error = "Native shutdown/init sequence did not match";
		return Path();
	}
	const auto &combo = pending.combo;
	ExperimentalCombo currentCombo;
	if (pending.user != GetExperimentalUser() || pending.base != GetExperimentalMemstickBase() ||
		GetExperimentalActiveCombo() != combo.id || !ReadExperimentalCombo(combo.id, &currentCombo) ||
		currentCombo.nand != combo.nand || currentCombo.memstick != combo.memstick ||
		GetExperimentalNandSlot() != combo.nand || GetExperimentalMemstickSlot() != combo.memstick ||
		g_Config.nandRootDirectory != GetExperimentalNandSlotPath(combo.nand) ||
		g_Config.memStickDirectory != GetExperimentalMemstickSlotPath(combo.memstick) ||
		!File::IsDirectory(g_Config.memStickDirectory) ||
		(combo.nand != 1 && !File::IsDirectory(g_Config.nandRootDirectory))) {
		*error = "Selected PSP environment did not match after restart";
		return Path();
	}
	ExperimentalGameProfiles profiles;
	if (!ReadExperimentalGameProfiles(pending.gameId, &profiles)) {
		*error = "Could not read game profiles after restart";
		return Path();
	}
	const auto *entry = FindExperimentalGameEntry(profiles, pending.entry);
	if (!entry || entry->combo != combo.id) {
		*error = "Selected game profile changed";
		return Path();
	}
	if (profiles.lastId != pending.entry) {
		profiles.lastId = pending.entry;
		if (!SaveExperimentalGameProfiles(pending.gameId, profiles, error))
			return Path();
	}
	return pending.path;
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
	if (ExperimentalUsersAvailable())
		EnsureExperimentalISOFolders();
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

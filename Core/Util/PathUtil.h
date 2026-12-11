#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "Common/File/Path.h"

// Use these in conjunction with GetSysDirectory.
enum PSPDirectories {
	DIRECTORY_PSP,
	DIRECTORY_CHEATS,
	DIRECTORY_SCREENSHOT,
	DIRECTORY_SYSTEM,
	DIRECTORY_NAND,
	DIRECTORY_GAME,
	DIRECTORY_SAVEDATA,
	DIRECTORY_PAUTH,
	DIRECTORY_DUMP,
	DIRECTORY_SAVESTATE,
	DIRECTORY_CACHE,
	DIRECTORY_TEXTURES,
	DIRECTORY_PLUGINS,
	DIRECTORY_APP_CACHE,  // Use the OS app cache if available
	DIRECTORY_VIDEO,
	DIRECTORY_AUDIO,
	DIRECTORY_MEMSTICK_ROOT,
	DIRECTORY_EXDATA,
	DIRECTORY_CUSTOM_SHADERS,
	DIRECTORY_CUSTOM_THEMES,
	DIRECTORY_CUSTOM_OVERLAYS,
	COUNT,
};

// Returns true if the given path (e.g. a zip entry name) contains a parent
// directory ("..") component. Used to guard against path traversal when
// extracting or writing files to disk.
bool HasParentDirComponent(std::string_view path);

// Returns true if the given string contains a path separator ('/' or '\\')
// or is a bare dot component ("." or ".."). Used to reject guest-controlled
// strings that would otherwise become host filesystem path components.
bool HasPathTraversal(std::string_view path);

// Returns true if an untrusted string (a disc ID, a texture pack's game ID) can be used as a single
// directory or file name. Stricter than HasPathTraversal: also rejects empty names, control
// characters, ':' (drive letters, NTFS streams) and the trailing dots and spaces Win32 strips,
// which would turn "..." into "..".
bool IsSafePathComponent(std::string_view name);

Path FindConfigFile(const Path &searchPath, std::string_view baseFilename, bool *exists);
// The PSP folder of a memory stick. A folder named PSP is used as it is (the legacy layout, where its
// parent acts as the root), anything else gets a PSP folder inside.
Path GetPSPFolderOf(const Path &memStickDirectory);
Path GetSysDirectory(PSPDirectories directoryType);

// Experimental VSH: slot 1 preserves the original PSP/NAND layout.
constexpr int EXPERIMENTAL_NAND_SLOT_COUNT = 999;
constexpr int EXPERIMENTAL_MEMSTICK_SLOT_COUNT = 999;
enum class ExperimentalSlotKind { Nand, Memstick };
// Creation limits are separate from the persistent ID range. Existing slots
// and combo references remain valid even above the configured limit.
struct ExperimentalSlotLimits {
	int nand = 999;
	int memstick = 999;
	int combo = 999;
	int gameProfiles = 999;
};
ExperimentalSlotLimits GetExperimentalSlotLimits();
bool SaveExperimentalSlotLimits(const ExperimentalSlotLimits &limits, std::string *error);
int ParseExperimentalSlot(std::string_view value);
// Top-level PSP environments. User 1 is the original storage root, unchanged.
// The configured Android tree remains the bank; each other user has a separate root.
constexpr int EXPERIMENTAL_USER_COUNT = 999;
void SetExperimentalUserRoot(const Path &root);
void LoadExperimentalUser(const Path &root);
bool ExperimentalUsersAvailable();
int GetExperimentalUser();
int GetExperimentalUserLimit();
bool SaveExperimentalUserLimit(int limit, std::string *error);
Path GetExperimentalUserPath(int id);
// ISO paths are distinct even when the first Memory Stick is the user root.
enum class ExperimentalISOFolder { Shared, User, Memstick };
Path GetExperimentalISOPath(ExperimentalISOFolder folder);
bool EnsureExperimentalISOFolders();
std::vector<int> ListExperimentalUsers();
std::string GetExperimentalUserName(int id);
bool CreateExperimentalUser(int id, std::string_view name, std::string *error);
bool RenameExperimentalUser(int id, std::string_view name, std::string *error);
bool ScheduleExperimentalUser(int id, std::string *error);
Path GetExperimentalMemstickBase();
int GetExperimentalMemstickSlot();
Path GetExperimentalMemstickSlotPath(int slot);
void SetExperimentalMemstickBase(const Path &base);
void LoadExperimentalMemstickSlot();
bool ScheduleExperimentalMemstickSlot(int slot, std::string *error);
std::string GetExperimentalSlotName(ExperimentalSlotKind kind, int slot);
bool SetExperimentalSlotName(ExperimentalSlotKind kind, int slot, std::string_view name, std::string *error);
std::vector<int> ListExperimentalSlots(ExperimentalSlotKind kind);
int GetExperimentalNandSlot();
Path GetExperimentalNandSlotPath(int slot);
void LoadExperimentalNandSlot();
bool SelectExperimentalNandSlot(int slot, std::string *error);
// Combo profiles reference existing slots; they never copy or delete slot data.
struct ExperimentalCombo {
	int id = 0;
	int nand = 1;
	int memstick = 1;
	std::string name;
};
constexpr int EXPERIMENTAL_COMBO_COUNT = 999;
bool ReadExperimentalCombo(int id, ExperimentalCombo *combo);
std::vector<ExperimentalCombo> ListExperimentalCombos();
bool SaveExperimentalCombo(const ExperimentalCombo &combo, std::string *error);
bool DeleteExperimentalCombo(int id, std::string *error);
int GetExperimentalActiveCombo();
bool ScheduleExperimentalCombo(int id, std::string *error);
// One-shot Android in-process restart handoff, deliberately not persisted.
void QueueExperimentalGameBoot(const Path &path, std::string_view gameId, int entryId, const ExperimentalCombo &combo);
Path TakeExperimentalGameBoot(std::string *error);
// In-process lifecycle diagnostic; no filenames, paths or persisted launch requests.
void MarkExperimentalNativeInit();
void MarkExperimentalNativeShutdown();
std::string GetExperimentalRestartDiagnostic();
void RecordExperimentalGameBootOutcome(std::string_view outcome);
// Shared, per-disc-ID binding. Zero means use the current environment.
bool IsExperimentalGameComboID(std::string_view gameId);
bool ReadExperimentalGameCombo(std::string_view gameId, int *comboId);
bool SaveExperimentalGameCombo(std::string_view gameId, int comboId, std::string *error);
enum class ExperimentalGameComboMode { Current = 0, Ask = 1, Default = 2, Last = 3 };
struct ExperimentalGameComboEntry {
	int id = 0;
	int combo = 0;
	std::string name;
	std::string memo;
};
struct ExperimentalGameProfiles {
	int generation = 0;
	ExperimentalGameComboMode mode = ExperimentalGameComboMode::Current;
	int defaultId = 0;
	int lastId = 0;
	std::vector<ExperimentalGameComboEntry> entries;
};
bool ReadExperimentalGameProfiles(std::string_view gameId, ExperimentalGameProfiles *profiles);
bool SaveExperimentalGameProfiles(std::string_view gameId, const ExperimentalGameProfiles &profiles, std::string *error);
const ExperimentalGameComboEntry *FindExperimentalGameEntry(const ExperimentalGameProfiles &profiles, int id);
std::string DescribeExperimentalGameEntry(const ExperimentalGameComboEntry &entry);
bool CreateSysDirectories();
Path GetGameConfigFilePath(const Path &searchPath, std::string_view gameId, bool *exists);
bool TryUpdateSavedPath(Path *path);
Path GetFailedBackendsDir();
// The default memory stick of the Mac and Linux builds, shared by the app and headless. The Mac app may use
// another one, if the user picked it.
Path GetDefaultDesktopMemStickDirectory();
std::string GetFriendlyPath(Path path, const Path &rootMatch = Path(), std::string_view rootDisplay = "ms:/");

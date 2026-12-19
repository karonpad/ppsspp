#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <chrono>
#include <memory>
#include <mutex>
#include <map>
#include <cstdlib>
#include <cerrno>
#include <cctype>
#include "Common/File/AndroidContentURI.h"
#ifdef __ANDROID__
#ifdef SHARED_LIBZIP
#include <zip.h>
#else
#include "ext/libzip/zip.h"
#endif
#endif
#if defined(__ANDROID__)
#include <sys/stat.h>
#endif
#include "Common/File/FileUtil.h"
#include "Common/File/DirListing.h"
#include "UI/MainScreen.h"
// Copyright (c) 2026- PPSSPP Project.

// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, version 2.0 or later versions.

// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License 2.0 for more details.

// A copy of the GPL 2.0 should have been included with the program.
// If not, see http://www.gnu.org/licenses/

// Official git repository and contact information can be found at
// https://github.com/hrydgard/ppsspp and http://www.ppsspp.org/.

#include "Common/Data/Text/I18n.h"
#include "Common/System/OSD.h"
#include "Common/Data/Text/Parsers.h"
#include "Common/Log.h"
#include "Common/File/AndroidStorage.h"
#include "Common/StringUtils.h"
#include "Common/System/Request.h"
#include "Common/System/System.h"
#include "Common/Thread/Promise.h"
#include "Common/Thread/ThreadManager.h"
#include "Common/UI/Notice.h"
#include "Common/UI/PopupScreens.h"
#include "Common/UI/ScreenManager.h"
#include "Common/UI/View.h"
#include "Common/UI/ViewGroup.h"

#include "Core/Config.h"
#include "Core/SaveState.h"
#include "Core/HW/MemoryStick.h"
#include <functional>
#include "Core/System.h"
#include "Core/Util/PathUtil.h"

#include "UI/BackgroundAudio.h"
#include "UI/FirmwareScreen.h"
#include "UI/GameInfoCache.h"
#include "UI/InstallUpdateScreen.h"
#include "UI/MiscViews.h"
#include "UI/MiscScreens.h"

std::string_view FirmwareScreen::GetTitle() const {
	auto sy = GetI18NCategory(I18NCat::SYSTEM);
	return sy->T("PSP firmware (XMB)");
}

void FirmwareScreen::BeforeCreateViews() {
	if (!scanned_ && !scan_) {
		nandRoot_ = GetSysDirectory(DIRECTORY_NAND);
		StartScan(false);
	}
}

void FirmwareScreen::StartScan(bool eraseFirst) {
	if (scan_) {
		rescanPending_ = true;
		erasePending_ = erasePending_ || eraseFirst;
		return;
	}
	scan_ = std::make_shared<ScanState>();
	g_threadManager.EnqueueTask(new IndependentTask(TaskType::IO_BLOCKING, TaskPriority::NORMAL,
		[state = scan_, nandRoot = nandRoot_, eraseFirst]() {
		if (eraseFirst) {
			EraseInstalledFirmware(nandRoot, &state->eraseError);
			state->erased = true;
		}
		ReadInstalledFirmwareInfo(nandRoot, &state->info);
		// Everything above is published by this store.
		state->done = true;
	}));
	// Disables the buttons that would touch the NAND while this runs.
	RecreateViews();
}

void FirmwareScreen::update() {
	UITwoPaneBaseDialogScreen::update();
	if (!scan_ || !scan_->done) {
		return;
	}
	if (!scan_->eraseError.empty()) {
		ERROR_LOG(Log::Loader, "Failed to erase the firmware: %s", scan_->eraseError.c_str());
		// Otherwise the firmware just stays listed, with no word on why.
		g_OSD.Show(OSDType::MESSAGE_ERROR, T(I18NCat::SYSTEM, "Failed"), scan_->eraseError);
	}
	if (scan_->erased) {
		// Back to our own UI sounds.
		g_BackgroundAudio.SFX().ReloadSamples();
	}
	info_ = scan_->info;
	scan_.reset();
	scanned_ = true;
	if (rescanPending_) {
		const bool erase = erasePending_;
		rescanPending_ = false;
		erasePending_ = false;
		StartScan(erase);
	} else {
		RecreateViews();
	}
}

void FirmwareScreen::CreateContentViews(UI::ViewGroup *parent) {
	using namespace UI;

	auto sy = GetI18NCategory(I18NCat::SYSTEM);
	auto iz = GetI18NCategory(I18NCat::INSTALLZIP);
	auto di = GetI18NCategory(I18NCat::DIALOG);
	auto st = GetI18NCategory(I18NCat::STORE);  // Borrow "Size" from here, like GameScreen does.

	ChoiceGroupList *list = parent->Add(new ChoiceGroupList());

	// The description needs no scan, so it's there while loading too.
	list->Add(new HintView(sy->T("FirmwareSources", "Installing a PSP firmware can improve game compatibility, gives some games their proper fonts, and lets you run the XMB, the real PSP's main menu. PPSSPP works without one, but having one installed is highly recommended.")));

	// Matters most when there's no firmware yet, since that's when a disc's updater gets installed.
	ChoiceGroup *contentSettings = list->Add(new ChoiceGroup());
	contentSettings->Add(new CheckBox(&g_Config.bAutoUpgradeFirmware, sy->T("Install or upgrade firmware from game discs"),
		sy->T("AutoUpgradeFirmwareDesc", "Most game discs carry a firmware updater. Install it when there's no firmware yet, or when the disc's is newer.")));

	if (info_.hasVsh) {
		// XmbDiscImageSource
		static const char *discImageSources[] = {"Off", "Current games folder", "ISO folder on the memory stick", "Extend active ISO libraries"};
		contentSettings->Add(new PopupMultiChoice(&g_Config.iXmbDiscImageSource, sy->T("Show ISOs in the XMB from"), discImageSources, 0, ARRAY_SIZE(discImageSources), I18NCat::SYSTEM, screenManager()));
		contentSettings->Add(new HintView(sy->T("Extend XMB library hint", "Extend libraries use the active PSP user and Memory Stick. Changes apply on the next XMB boot.")));
	}

	if (ExperimentalUsersAvailable()) {
		ChoiceGroup *user = list->Add(new ChoiceGroup(sy->T("ExperimentalPSPUsers", "PSP environment users")));
		const int userLimit = GetExperimentalUserLimit();
		user->Add(new TextView(StringFromFormat("%03d / %03d - %s%s", GetExperimentalUser(), userLimit, GetExperimentalUserName(GetExperimentalUser()).c_str(), GetExperimentalUser() > userLimit ? " *" : ""), ALIGN_LEFT | FLAG_WRAP_TEXT, false))->SetBig(true);
		user->Add(new TextWithImage(ImageID("I_FOLDER"), GetFriendlyPath(GetExperimentalUserPath(GetExperimentalUser()))));
		user->Add(new HintView(sy->T("ExperimentalPSPUserHint", "Each PSP user has independent NAND, Memory Stick, combo profiles, settings and saves. Switching restarts the app.")));
	}
	if (ExperimentalUsersAvailable()) {
		ChoiceGroup *isoInfo = list->Add(new ChoiceGroup(sy->T("ExperimentalISOManagement", "ISO library management")));
		const struct {
			ExperimentalISOFolder kind;
			const char *key;
			const char *label;
		} folders[] = {
			{ExperimentalISOFolder::Shared, "ExperimentalISOShared", "Shared ISO"},
			{ExperimentalISOFolder::User, "ExperimentalISOUser", "User ISO"},
			{ExperimentalISOFolder::Memstick, "ExperimentalISOMemstick", "Memory Stick ISO"},
		};
		for (const auto &folder : folders) {
			isoInfo->Add(new TextView(sy->T(folder.key, folder.label), ALIGN_LEFT | FLAG_WRAP_TEXT, false));
			isoInfo->Add(new TextWithImage(ImageID("I_FOLDER"), GetExperimentalISOPath(folder.kind).ToVisualString()));
		}
		isoInfo->Add(new HintView(sy->T("ExperimentalISOHint", "These folders are independent. Enabled libraries appear as separate tabs in the main menu. Files are not moved or copied.")));
	}
	const auto limits = GetExperimentalSlotLimits();
	ChoiceGroup *slotInfo = list->Add(new ChoiceGroup(sy->T("ExperimentalNandSlots", "NAND slots")));
	slotInfo->Add(new TextView(StringFromFormat("%03d / %03d - %s", GetExperimentalNandSlot(), limits.nand, GetExperimentalSlotName(ExperimentalSlotKind::Nand, GetExperimentalNandSlot()).c_str()), ALIGN_LEFT | FLAG_WRAP_TEXT, false))->SetBig(true);
	slotInfo->Add(new TextWithImage(ImageID("I_FOLDER"), GetFriendlyPath(nandRoot_)));
	ChoiceGroup *msInfo = list->Add(new ChoiceGroup(sy->T("ExperimentalMemstickSlots", "Memory Stick users")));
	msInfo->Add(new TextView(StringFromFormat("%03d / %03d - %s", GetExperimentalMemstickSlot(), limits.memstick, GetExperimentalSlotName(ExperimentalSlotKind::Memstick, GetExperimentalMemstickSlot()).c_str()), ALIGN_LEFT | FLAG_WRAP_TEXT, false));
	msInfo->Add(new HintView(sy->T("ExperimentalSlotsHint", "NAND and Memory Stick slots are independent. Switching Memory Stick users restarts the app.")));

	ChoiceGroup *comboInfo = list->Add(new ChoiceGroup(sy->T("ExperimentalCombos", "Combo profiles")));
	ExperimentalCombo active;
	if (ReadExperimentalCombo(GetExperimentalActiveCombo(), &active))
		comboInfo->Add(new TextView(StringFromFormat("%03d - %s", active.id, active.name.c_str()), ALIGN_LEFT | FLAG_WRAP_TEXT, false));
	else
		comboInfo->Add(new TextView(sy->T("ExperimentalManualPair", "Manual combination"), ALIGN_LEFT, false));

	ChoiceGroup *limitInfo = list->Add(new ChoiceGroup(sy->T("ExperimentalSlotLimits", "Slot limits")));
	limitInfo->Add(new TextView(StringFromFormat("NAND: %d / MS: %d / Combo: %d", limits.nand, limits.memstick, limits.combo), ALIGN_LEFT | FLAG_WRAP_TEXT, false));
	limitInfo->Add(new HintView(sy->T("ExperimentalSlotLimitsHint", "New slots are limited; existing NAND, Memory Stick, combos and game profiles remain available. Save states outside their limit are hidden in the pause menu until the limit is raised. No files are deleted.")));

	ChoiceGroup *capacityInfo = list->Add(new ChoiceGroup(sy->T("ExperimentalCapacityTitle", "Virtual Memory Stick capacity")));
	capacityInfo->Add(new TextView(StringFromFormat("%d GiB (%.3g TiB)", g_Config.iMemStickSizeGB, g_Config.iMemStickSizeGB / 1024.0), ALIGN_LEFT, false));
	capacityInfo->Add(new HintView(sy->T("ExperimentalCapacityHint", "No space is preallocated. Large capacity reports may overflow in old PSP software. Legacy mode preserves the original report.")));

	if (!scanned_) {
		auto mm = GetI18NCategory(I18NCat::MAINMENU);
		list->Add(new TextView(mm->T("Loading..."), ALIGN_LEFT, false));
		return;
	}

	if (info_.scanIncomplete) {
		list->Add(new NoticeView(NoticeLevel::WARN, sy->T("ExperimentalFirmwareScanIncomplete", "Firmware scan incomplete"), sy->T("ExperimentalFirmwareScanHint", "Some directory entries could not be read. Existing files may still be present. Refresh before installing or deleting firmware.")));
		if (nandRoot_.Type() == PathType::CONTENT_URI) {
			for (const char *dir : {"flash0", "flash0/font"}) {
				const std::string diagnostic = Android_GetListingDiagnostic((nandRoot_ / dir).ToString());
				if (!diagnostic.empty())
					list->Add(new TextView(std::string(dir) + ": " + diagnostic, ALIGN_LEFT | FLAG_WRAP_TEXT, false));
			}
		}
	}

	if (!info_.anythingInstalled) {
		if (!info_.scanIncomplete)
			list->Add(new NoticeView(NoticeLevel::INFO, sy->T("No firmware installed"), ""));
		list->Add(new TextWithImage(ImageID("I_FOLDER"), GetFriendlyPath(nandRoot_)));
		return;
	}

	if (!info_.version.empty()) {
		std::string versionLine = std::string(sy->T("Firmware version")) + ": " + info_.version;
		list->Add(new TextView(versionLine, ALIGN_LEFT, false))->SetBig(true);
		if (!info_.buildDate.empty() || !info_.target.empty()) {
			std::string details = info_.buildDate;
			if (!info_.target.empty()) {
				if (!details.empty()) {
					details += " - ";
				}
				details += info_.target;
			}
			list->Add(new TextView(details, ALIGN_LEFT, false));
		}
	} else {
		// No flash0:/vsh/etc/version.txt, so this isn't a full firmware - most likely just the
		// fonts, which is what installing from a running game's disc leaves behind.
		list->Add(new NoticeView(NoticeLevel::INFO, sy->T("Partial firmware installed"),
			sy->T("Some system files are present, but not a complete firmware")));
	}

	// Without any kernel modules there's no firmware here to speak of - it's the fonts we pulled
	// off a game's disc, and rows reading "Kernel modules: 0 / XMB: No" say nothing useful.
	const bool fullFirmware = info_.kernelModuleCount > 0;

	ChoiceGroup *content = list->Add(new ChoiceGroup(sy->T("Contents")));
	if (!info_.scanIncomplete || info_.fontCount > 0)
		content->Add(new InfoItem(sy->T("Fonts"), info_.fontCount));
	else
		content->Add(new InfoItem(sy->T("Fonts"), sy->T("ExperimentalFirmwareCountUnknown", "Unknown (scan incomplete)")));
	if (fullFirmware || info_.hasVsh) {
		content->Add(new InfoItem(sy->T("XMB (VSH)"), info_.hasVsh ? di->T("Yes") : di->T("No")));
	}
	if (!info_.scanIncomplete)
		content->Add(new InfoItem(st->T("Size"), NiceSizeFormat(info_.totalSize)));
}

void FirmwareScreen::CreateSettingsViews(UI::ViewGroup *parent, bool inPopup) {
	using namespace UI;

	auto sy = GetI18NCategory(I18NCat::SYSTEM);
	auto iz = GetI18NCategory(I18NCat::INSTALLZIP);

	// Booting anything replaces the running game, and erasing the NAND out from under a game
	// that has flash0 mounted is worse - so while a game is running, this screen is read-only.
	const bool gameRunning = PSP_IsInited();
	const bool scanning = scan_ != nullptr;

	ChoiceGroupList *groups = parent->Add(new ChoiceGroupList());
	if (info_.hasVsh && !FirmwareVersionSupportsVSH(info_.version)) {
		groups->Add(new NoticeView(NoticeLevel::WARN, sy->T("XMB unsupported"),
			sy->T("XMBUnknownVersion", "Couldn't detect firmware version. Try reinstalling it.")));
	}

	ChoiceGroup *userActions = ExperimentalUsersAvailable() ? groups->Add(new ChoiceGroup(sy->T("ExperimentalPSPUsers", "PSP environment users"))) : nullptr;
	ChoiceGroup *slotActions = groups->Add(new ChoiceGroup(sy->T("ExperimentalNandSlots", "NAND slots")));
	const int slot = GetExperimentalNandSlot();
	const auto limits = GetExperimentalSlotLimits();
	const bool canSwitch = !restartPending_ && !gameRunning && !scanning && scanned_ &&
		g_Config.nandRootDirectory == GetExperimentalNandSlotPath(slot);
	Choice *previous = slotActions->Add(new Choice(sy->T("ExperimentalPreviousSlot", "Previous slot")));
	previous->SetEnabled(canSwitch && slot > 1);
	previous->OnClick.Add([this, slot, limits](UI::EventParams &) { SwitchNandSlot(std::min(slot - 1, limits.nand)); });
	Choice *next = slotActions->Add(new Choice(sy->T("ExperimentalNextSlot", "Next slot")));
	next->SetEnabled(canSwitch && slot < limits.nand);
	next->OnClick.Add([this, slot](UI::EventParams &) { SwitchNandSlot(slot + 1); });
	auto addSlotAction = [&](ChoiceGroup *group, std::string_view label, std::function<void()> callback) {
		Choice *choice = group->Add(new Choice(label));
		choice->SetEnabled(canSwitch);
		choice->OnClick.Add([callback](UI::EventParams &) { callback(); });
	};
	if (userActions) {
		addSlotAction(userActions, sy->T("ExperimentalPSPUserChoose", "Switch PSP user (restart)"), [this]() { ChoosePSPUser(); });
		addSlotAction(userActions, sy->T("ExperimentalPSPUserCreate", "Create PSP user"), [this]() { CreatePSPUser(); });
		addSlotAction(userActions, sy->T("ExperimentalPSPUserRename", "Rename current PSP user"), [this]() { RenamePSPUser(); });
	}
	addSlotAction(slotActions, sy->T("ExperimentalSlotList", "Select saved slot"), [this]() { ChooseSlot(false); });
	addSlotAction(slotActions, sy->T("ExperimentalSlotNumber", "Enter slot number (001-999)"), [this]() { EnterSlot(false); });
	addSlotAction(slotActions, sy->T("ExperimentalRenameSlot", "Rename current slot"), [this]() { RenameSlot(false); });
	Choice *refresh = slotActions->Add(new Choice(sy->T("ExperimentalFirmwareRefresh", "Rescan firmware")));
	refresh->SetEnabled(!restartPending_ && !gameRunning && !scanning);
	refresh->OnClick.Add([this](UI::EventParams &) {
		if (!restartPending_ && !PSP_IsInited() && !scan_) {
			nandRoot_ = GetSysDirectory(DIRECTORY_NAND);
			StartScan(false);
		}
	});
	ChoiceGroup *msActions = groups->Add(new ChoiceGroup(sy->T("ExperimentalMemstickSlots", "Memory Stick users")));
	addSlotAction(msActions, sy->T("ExperimentalSlotList", "Select saved slot"), [this]() { ChooseSlot(true); });
	addSlotAction(msActions, sy->T("ExperimentalSlotNumber", "Enter slot number (001-999)"), [this]() { EnterSlot(true); });
	addSlotAction(msActions, sy->T("ExperimentalRenameSlot", "Rename current slot"), [this]() { RenameSlot(true); });
	if (ExperimentalUsersAvailable()) {
		addSlotAction(msActions, sy->T("ExperimentalMSCopy", "Copy between Memory Sticks"), [this]() { ChooseMemstickCopy(false); });
		addSlotAction(msActions, sy->T("ExperimentalMSMove", "Move between Memory Sticks"), [this]() { ChooseMemstickCopy(true); });
	}


	ChoiceGroup *combos = groups->Add(new ChoiceGroup(sy->T("ExperimentalCombos", "Combo profiles")));
	addSlotAction(combos, sy->T("ExperimentalChooseCombo", "Select combo (restart)"), [this]() { ChooseCombo(); });
	addSlotAction(combos, sy->T("ExperimentalSaveCombo", "Save current pair as combo"), [this]() { EditCombo(false); });
	addSlotAction(combos, sy->T("ExperimentalRenameCombo", "Rename combo"), [this]() { EditCombo(true); });
	addSlotAction(combos, sy->T("ExperimentalDeleteCombo", "Delete combo"), [this]() { RemoveCombo(); });

	ChoiceGroup *tools = groups->Add(new ChoiceGroup(sy->T("ExperimentalEnvironmentTools", "Environment tools")));
	if (ExperimentalUsersAvailable()) {
		addSlotAction(tools, sy->T("ExperimentalISOCopy", "Copy between ISO libraries"), [this]() { ChooseISOTransfer(false); });
		addSlotAction(tools, sy->T("ExperimentalISOMove", "Move between ISO libraries"), [this]() { ChooseISOTransfer(true); });
	}
	tools->Add(new Choice(GetI18NCategory(I18NCat::MAINMENU)->T("ExperimentalRestartDiagnosticMenu", "Restart diagnostics")))->OnClick.Add([this](UI::EventParams &) {
		screenManager()->push(new ExperimentalRestartDiagnosticScreen());
	});
#if defined(__ANDROID__)
	if (ExperimentalUsersAvailable()) {
		addSlotAction(tools, sy->T("ExperimentalEnvironmentBackup", "Back up all PSP environments"), [this]() { ChooseEnvironmentBackup(false); });
		addSlotAction(tools, sy->T("ExperimentalEnvironmentRestore", "Restore to a new folder"), [this]() { ChooseEnvironmentBackup(true); });
		addSlotAction(tools, sy->T("ExperimentalZipBackup", "Back up to ZIP"), [this]() { ChooseEnvironmentBackup(false, true); });
		addSlotAction(tools, sy->T("ExperimentalZipRestore", "Restore ZIP to a new folder"), [this]() { ChooseEnvironmentBackup(true, true); });
	}
#endif
	ChoiceGroup *limitGroup = groups->Add(new ChoiceGroup(sy->T("ExperimentalSlotLimits", "Slot limits")));
	if (ExperimentalUsersAvailable()) {
		const std::string title(sy->T("ExperimentalPSPUserLimit", "PSP user creation limit"));
		Choice *userLimit = limitGroup->Add(new Choice(title + StringFromFormat(": %d", GetExperimentalUserLimit())));
		userLimit->SetEnabled(!restartPending_ && !gameRunning && System_GetPropertyBool(SYSPROP_HAS_TEXT_INPUT_DIALOG));
		userLimit->OnClick.Add([this, title](UI::EventParams &) {
			if (restartPending_ || PSP_IsInited())
				return;
			auto sy = GetI18NCategory(I18NCat::SYSTEM);
			System_InputBoxGetString(GetRequesterToken(), title + " " + std::string(sy->T("ExperimentalLimitRange", "(1-999)")),
				std::to_string(GetExperimentalUserLimit()), false, [this](std::string_view value, int) {
					if (restartPending_ || PSP_IsInited())
						return;
					auto sy = GetI18NCategory(I18NCat::SYSTEM);
					const int limit = ParseExperimentalSlot(value);
					if (!limit) {
						g_OSD.Show(OSDType::MESSAGE_ERROR, sy->T("ExperimentalPSPUserInvalidLimit", "Enter a limit from 1 to 999"), 4.0f);
						return;
					}
					std::string error;
					if (!SaveExperimentalUserLimit(limit, &error))
						g_OSD.Show(OSDType::MESSAGE_ERROR, sy->T("ExperimentalPSPUserFailed", "PSP user operation failed"), error);
					RecreateViews();
				});
		});
		limitGroup->Add(new HintView(sy->T("ExperimentalPSPUserLimitHint", "The PSP user limit is shared. Existing users above it remain usable (*).")));
	}
	const char *limitKeys[] = {"ExperimentalNandLimit", "ExperimentalMemstickLimit", "ExperimentalComboLimit", "ExperimentalGameProfileLimit", "Savestate slot count"};
	const char *limitNames[] = {"NAND creation limit", "Memory Stick creation limit", "Combo creation limit", "Game profiles per game", "Savestate slot count"};
	const int values[] = {limits.nand, limits.memstick, limits.combo, limits.gameProfiles, g_Config.iSaveStateSlotCount};
	for (int kind = 0; kind < 5; ++kind) {
		const std::string title(sy->T(limitKeys[kind], limitNames[kind]));
		Choice *choice = limitGroup->Add(new Choice(title + StringFromFormat(": %d", values[kind])));
		choice->SetEnabled(!restartPending_ && !gameRunning && System_GetPropertyBool(SYSPROP_HAS_TEXT_INPUT_DIALOG));
		choice->OnClick.Add([this, kind, title, initial = values[kind]](UI::EventParams &) {
			if (restartPending_ || PSP_IsInited())
				return;
			auto sy = GetI18NCategory(I18NCat::SYSTEM);
			const std::string prompt = title + " " + std::string(sy->T("ExperimentalLimitRange", "(1-999)"));
			System_InputBoxGetString(GetRequesterToken(), prompt, std::to_string(initial), false,
				[this, kind](std::string_view value, int) {
				if (restartPending_ || PSP_IsInited())
					return;
				const int limit = ParseExperimentalSlot(value);
				if (!limit) {
					g_OSD.Show(OSDType::MESSAGE_ERROR, "Invalid slot limit (1-999)", 4.0f);
					return;
				}
				if (kind == 4) {
					const int oldCount = g_Config.iSaveStateSlotCount;
					const int oldSlot = g_Config.iCurrentStateSlot;
					g_Config.iSaveStateSlotCount = limit;
					g_Config.iCurrentStateSlot = std::clamp(oldSlot, 0, limit - 1);
					if (!g_Config.Save("Experimental savestate slot limit")) {
						g_Config.iSaveStateSlotCount = oldCount;
						g_Config.iCurrentStateSlot = oldSlot;
						g_OSD.Show(OSDType::MESSAGE_ERROR, "Couldn't save savestate slot limit", 4.0f);
					}
				} else {
					auto next = GetExperimentalSlotLimits();
					if (kind == 0)
						next.nand = limit;
					else if (kind == 1)
						next.memstick = limit;
					else if (kind == 2)
						next.combo = limit;
					else
						next.gameProfiles = limit;
					std::string error;
					if (!SaveExperimentalSlotLimits(next, &error))
						g_OSD.Show(OSDType::MESSAGE_ERROR, "Slot limit save failed", error);
				}
				RecreateViews();
			});
		});
	}

	if (ExperimentalUsersAvailable()) {
		ChoiceGroup *isoGroup = groups->Add(new ChoiceGroup(sy->T("ExperimentalISOManagement", "ISO library management")));
		const struct {
			const char *key;
			const char *label;
			bool *enabled;
		} isoOptions[] = {
			{"ExperimentalISOShowShared", "Show shared ISO tab", &g_Config.bExperimentalISOShared},
			{"ExperimentalISOShowUser", "Show user ISO tab", &g_Config.bExperimentalISOUser},
			{"ExperimentalISOShowMemstick", "Show Memory Stick ISO tab", &g_Config.bExperimentalISOMemstick},
		};
		for (const auto &option : isoOptions) {
			bool *enabled = option.enabled;
			Choice *choice = isoGroup->Add(new Choice(std::string(sy->T(option.key, option.label)) + ": " +
				std::string(*enabled ? sy->T("ExperimentalISOOn", "On") : sy->T("ExperimentalISOOff", "Off"))));
			choice->SetEnabled(!restartPending_ && !gameRunning && !scanning);
			choice->OnClick.Add([this, enabled](UI::EventParams &) {
				if (restartPending_ || PSP_IsInited() || scan_)
					return;
				*enabled = !*enabled;
				if (!g_Config.Save("Experimental ISO library visibility")) {
					*enabled = !*enabled;
					g_OSD.Show(OSDType::MESSAGE_ERROR, GetI18NCategory(I18NCat::SYSTEM)->T("ExperimentalISOSaveFailed", "Could not save ISO library settings"), 4.0f);
				}
				screenManager()->RecreateAllViews();
			});
		}
		addSlotAction(isoGroup, sy->T("ExperimentalISOCreateFolders", "Create missing ISO folders"), [this]() {
			if (restartPending_ || PSP_IsInited() || scan_)
				return;
			auto sy = GetI18NCategory(I18NCat::SYSTEM);
			if (EnsureExperimentalISOFolders())
				g_OSD.Show(OSDType::MESSAGE_SUCCESS, sy->T("ExperimentalISOReady", "ISO folders are ready"), 4.0f);
			else
				g_OSD.Show(OSDType::MESSAGE_ERROR, sy->T("ExperimentalISOFolderFailed", "Some ISO folders could not be created. Check storage access."), 5.0f);
			screenManager()->RecreateAllViews();
		});
	}

	ChoiceGroup *capacityGroup = groups->Add(new ChoiceGroup(sy->T("ExperimentalCapacityTitle", "Virtual Memory Stick capacity")));
	const int currentSize = g_Config.iMemStickSizeGB;
	addSlotAction(capacityGroup, StringFromFormat("%s: %d GiB", std::string(sy->T("Memory Stick size")).c_str(), currentSize), [this]() {
		auto sy = GetI18NCategory(I18NCat::SYSTEM);
		System_InputBoxGetString(GetRequesterToken(), sy->T("ExperimentalCapacityInput", "Capacity in GiB (1-16384)"),
			std::to_string(g_Config.iMemStickSizeGB), false, [this](std::string_view value, int) {
			if (restartPending_ || PSP_IsInited() || scan_)
				return;
			int size = 0;
			if (value.empty() || value.size() > 5)
				return;
			for (char ch : value) {
				if (ch < '0' || ch > '9')
					return;
				size = size * 10 + ch - '0';
			}
			if (size < 1 || size > EXPERIMENTAL_MEMSTICK_MAX_GIB) {
				g_OSD.Show(OSDType::MESSAGE_ERROR, "Invalid capacity (1-16384 GiB)", 4.0f);
				return;
			}
			g_Config.iMemStickSizeGB = size;
			if (!g_Config.Save("Experimental memory stick capacity"))
				g_OSD.Show(OSDType::MESSAGE_ERROR, "Couldn't save capacity setting", 4.0f);
			RecreateViews();
		});
	});
	std::vector<std::string> capacityModes{
		std::string(sy->T("ExperimentalCapacityLegacy", "Legacy compatibility")),
		std::string(sy->T("ExperimentalCapacityXMB", "Expanded XMB only")),
		std::string(sy->T("ExperimentalCapacityAll", "Expanded all software (experimental)")),
	};
	const int currentMode = g_Config.iExperimentalMemstickCapacityMode;
	const int selectedMode = currentMode >= 0 && currentMode < (int)capacityModes.size() ? currentMode : 1;
	addSlotAction(capacityGroup, capacityModes[selectedMode], [this, capacityModes, selectedMode]() {
		auto sy = GetI18NCategory(I18NCat::SYSTEM);
		screenManager()->push(new UI::ListPopupScreen(sy->T("ExperimentalCapacityMode", "Capacity reporting mode"), capacityModes, selectedMode, [this](int index) {
			if (index < 0 || index > 2 || restartPending_ || PSP_IsInited() || scan_)
				return;
			g_Config.iExperimentalMemstickCapacityMode = index;
			if (!g_Config.Save("Experimental memory stick capacity mode"))
				g_OSD.Show(OSDType::MESSAGE_ERROR, "Couldn't save capacity mode", 4.0f);
			RecreateViews();
		}));
	});

	ChoiceGroup *launchGroup = groups->Add(new ChoiceGroup());
	Choice *launch = launchGroup->Add(new Choice(sy->T("Launch XMB"), ImageID("I_PLAY")));

	// Only added if something ends up in it.
	ChoiceGroup *actions = new ChoiceGroup();
	launch->OnClick.Add([this](UI::EventParams &) {
		LaunchVSH();
	});
	launch->SetEnabled(!restartPending_ && !gameRunning && !scanning && scanned_ && info_.hasVsh && FirmwareVersionSupportsVSH(info_.version));

	if (System_GetPropertyBool(SYSPROP_HAS_FILE_BROWSER)) {
		Choice *install = actions->Add(new Choice(iz->T("Install PSP firmware update"), ImageID("I_FOLDER_UPLOAD")));
		install->OnClick.Add([this](UI::EventParams &) {
			BrowseForUpdater();
		});
		install->SetEnabled(!restartPending_ && !gameRunning && !scanning && scanned_ && !info_.scanIncomplete);
	}

	if (info_.anythingInstalled) {
		Choice *erase = actions->Add(new Choice(sy->T("Uninstall firmware"), ImageID("I_TRASHCAN")));
		erase->OnClick.Add([this](UI::EventParams &) {
			AskToErase();
		});
		erase->SetEnabled(!restartPending_ && !gameRunning && !scanning && scanned_ && !info_.scanIncomplete);
	}

	if (System_GetPropertyBool(SYSPROP_HAS_OPEN_DIRECTORY)) {
		actions->Add(new Choice(sy->T("Show firmware folder")))->OnClick.Add([this](UI::EventParams &) {
			System_LaunchUrl(LaunchUrlType::LOCAL_FOLDER, nandRoot_.ToString());
		});
	}
	if (actions->GetNumSubviews() > 0) {
		groups->Add(actions);
	} else {
		delete actions;
	}

	auto di = GetI18NCategory(I18NCat::DIALOG);

	Choice *moreInfo = groups->Add(new ChoiceGroup())->Add(new Choice(di->T("More info")));
	moreInfo->OnClick.Add([](UI::EventParams &) {
		System_LaunchUrl(LaunchUrlType::BROWSER_URL, "https://www.ppsspp.org/docs/getting-started/how-to-run-the-xmb/");
	});
	moreInfo->SetIconRight(ImageID("I_LINK_OUT"));

	if (gameRunning) {
		groups->Add(new NoticeView(NoticeLevel::INFO,
			sy->T("FirmwareNeedsNoGame", "Stop the game to change the installed firmware"), ""));
	}
}

void FirmwareScreen::dialogFinished(const Screen *dialog, DialogResult result) {
	// Coming back from the installer, the NAND may well look different than it did when we
	// scanned it, so always rescan.
	if (!restartPending_ && !scan_)
		StartScan(false);
	UITwoPaneBaseDialogScreen::dialogFinished(dialog, result);
}

void FirmwareScreen::ChoosePSPUser() {
	if (restartPending_ || PSP_IsInited() || scan_ || !ExperimentalUsersAvailable())
		return;
	auto sy = GetI18NCategory(I18NCat::SYSTEM);
	const auto users = ListExperimentalUsers();
	const int userLimit = GetExperimentalUserLimit();
	std::vector<std::string> labels;
	int selected = -1;
	for (int id : users) {
		if (id == GetExperimentalUser())
			selected = (int)labels.size();
		labels.push_back(StringFromFormat("%03d - %s%s", id, GetExperimentalUserName(id).c_str(), id > userLimit ? " *" : ""));
	}
	screenManager()->push(new UI::ListPopupScreen(sy->T("ExperimentalPSPUserChoose", "Switch PSP user (restart)"), labels, selected, [this, users](int index) {
		if (index >= 0 && index < (int)users.size())
			SwitchPSPUser(users[index]);
	}));
}

void FirmwareScreen::CreatePSPUser() {
	if (restartPending_ || PSP_IsInited() || scan_ || !ExperimentalUsersAvailable())
		return;
	auto sy = GetI18NCategory(I18NCat::SYSTEM);
	int freeId = 2;
	for (int id : ListExperimentalUsers()) {
		if (id == freeId)
			++freeId;
		else if (id > freeId)
			break;
	}
	if (freeId > GetExperimentalUserLimit()) {
		g_OSD.Show(OSDType::MESSAGE_INFO, sy->T("ExperimentalPSPUserLimitFull", "No free PSP user number within the limit. Increase the limit first."), 4.0f);
		return;
	}
	System_InputBoxGetString(GetRequesterToken(), sy->T("ExperimentalPSPUserNumber", "New PSP user number (002-999)"),
		StringFromFormat("%03d", freeId), false, [this](std::string_view value, int) {
			if (restartPending_ || PSP_IsInited() || scan_)
				return;
			auto sy = GetI18NCategory(I18NCat::SYSTEM);
			const int id = ParseExperimentalSlot(value);
			if (id < 2) {
				g_OSD.Show(OSDType::MESSAGE_ERROR, sy->T("ExperimentalPSPUserNumber", "New PSP user number (002-999)"), 4.0f);
				return;
			}
			if (id > GetExperimentalUserLimit()) {
				g_OSD.Show(OSDType::MESSAGE_ERROR, sy->T("ExperimentalPSPUserOverLimit", "New PSP user exceeds the configured limit"), 4.0f);
				return;
			}
			System_InputBoxGetString(GetRequesterToken(), sy->T("ExperimentalPSPUserName", "PSP user name"),
				StringFromFormat("PSP-%03d", id), false, [this, id](std::string_view name, int) {
					if (restartPending_ || PSP_IsInited() || scan_)
						return;
					auto sy = GetI18NCategory(I18NCat::SYSTEM);
					std::string error;
					if (!CreateExperimentalUser(id, name, &error)) {
						g_OSD.Show(OSDType::MESSAGE_ERROR, sy->T("ExperimentalPSPUserFailed", "PSP user operation failed"), error);
						return;
					}
					g_OSD.Show(OSDType::MESSAGE_SUCCESS, sy->T("ExperimentalPSPUserCreated", "PSP user created. Select it to switch."), 4.0f);
					RecreateViews();
				});
		});
}

void FirmwareScreen::RenamePSPUser() {
	if (restartPending_ || PSP_IsInited() || scan_ || !ExperimentalUsersAvailable())
		return;
	auto sy = GetI18NCategory(I18NCat::SYSTEM);
	const int id = GetExperimentalUser();
	System_InputBoxGetString(GetRequesterToken(), sy->T("ExperimentalPSPUserName", "PSP user name"),
		GetExperimentalUserName(id), false, [this, id](std::string_view name, int) {
			if (restartPending_ || PSP_IsInited() || scan_ || id != GetExperimentalUser())
				return;
			std::string error;
			if (!RenameExperimentalUser(id, name, &error)) {
				g_OSD.Show(OSDType::MESSAGE_ERROR, GetI18NCategory(I18NCat::SYSTEM)->T("ExperimentalPSPUserFailed", "PSP user operation failed"), error);
				return;
			}
			RecreateViews();
		});
}

void FirmwareScreen::SwitchPSPUser(int id) {
	if (restartPending_ || PSP_IsInited() || scan_ || id == GetExperimentalUser() || !ExperimentalUsersAvailable())
		return;
	auto sy = GetI18NCategory(I18NCat::SYSTEM);
	auto di = GetI18NCategory(I18NCat::DIALOG);
	std::string message = GetExperimentalUserName(id) + "\n\n" +
		std::string(sy->T("ExperimentalPSPUserConfirm", "Switch PSP user? The app will restart. Existing data will not be moved."));
	screenManager()->push(new UI::MessagePopupScreen(sy->T("ExperimentalPSPUserChoose", "Switch PSP user (restart)"), message,
		di->T("OK"), di->T("Cancel"), [this, id](bool yes) {
			if (!yes || restartPending_ || PSP_IsInited() || scan_)
				return;
			auto sy = GetI18NCategory(I18NCat::SYSTEM);
			if (!g_Config.Save("Experimental PSP user switch")) {
				g_OSD.Show(OSDType::MESSAGE_ERROR, sy->T("ExperimentalPSPUserFailed", "PSP user operation failed"), "Couldn't save current user settings");
				return;
			}
			std::string error;
			if (!ScheduleExperimentalUser(id, &error)) {
				g_OSD.Show(OSDType::MESSAGE_ERROR, sy->T("ExperimentalPSPUserFailed", "PSP user operation failed"), error);
				return;
			}
			restartPending_ = true;
			System_RestartApp("");
		}));
}

void FirmwareScreen::SwitchNandSlot(int slot) {
	if (restartPending_ || PSP_IsInited() || scan_ || !scanned_ || slot == GetExperimentalNandSlot())
		return;
	std::string error;
	if (!SelectExperimentalNandSlot(slot, &error)) {
		g_OSD.Show(OSDType::MESSAGE_ERROR, "NAND slot switch failed", error);
		return;
	}
	// The registry schema is currently shared in PPSSPP's config; let the
	// selected firmware initialize its schema instead of inheriting a newer one.
	g_Config.iSceRegCategoryVersion = 1;
	// Protect archived firmware from disc updates when changing slots.
	g_Config.bAutoUpgradeFirmware = false;
	if (!g_Config.Save("Experimental NAND slot switch"))
		g_OSD.Show(OSDType::MESSAGE_WARNING, "NAND slot changed; settings could not be saved", 5.0f);
	nandRoot_ = GetSysDirectory(DIRECTORY_NAND);
	info_ = InstalledFirmwareInfo{};
	scanned_ = false;
	g_BackgroundAudio.SFX().ReloadSamples();
	StartScan(false);
}

void FirmwareScreen::ChooseSlot(bool memstick) {
	if (restartPending_ || PSP_IsInited() || scan_)
		return;
	const auto kind = memstick ? ExperimentalSlotKind::Memstick : ExperimentalSlotKind::Nand;
	const auto slots = ListExperimentalSlots(kind);
	const int current = memstick ? GetExperimentalMemstickSlot() : GetExperimentalNandSlot();
	std::vector<std::string> labels;
	int selected = -1;
	for (int slot : slots) {
		if (slot == current)
			selected = (int)labels.size();
		std::string label = StringFromFormat("%03d - %s", slot, GetExperimentalSlotName(kind, slot).c_str());
		const auto limits = GetExperimentalSlotLimits();
		if (slot > (memstick ? limits.memstick : limits.nand))
			label += " *";
		labels.push_back(std::move(label));
	}
	auto sy = GetI18NCategory(I18NCat::SYSTEM);
	screenManager()->push(new UI::ListPopupScreen(sy->T("ExperimentalSlotList", "Select saved slot"), labels, selected, [this, memstick, slots](int index) {
		if (index < 0 || index >= (int)slots.size())
			return;
		if (memstick)
			SwitchMemstickSlot(slots[index]);
		else
			SwitchNandSlot(slots[index]);
	}));
}

void FirmwareScreen::EnterSlot(bool memstick) {
	if (restartPending_ || PSP_IsInited() || scan_)
		return;
	auto sy = GetI18NCategory(I18NCat::SYSTEM);
	System_InputBoxGetString(GetRequesterToken(), sy->T("ExperimentalSlotNumber", "Enter slot number (001-999)"),
		std::to_string(memstick ? GetExperimentalMemstickSlot() : GetExperimentalNandSlot()), false,
		[this, memstick](std::string_view value, int) {
		const int slot = ParseExperimentalSlot(value);
		if (!slot) {
			g_OSD.Show(OSDType::MESSAGE_ERROR, "Invalid slot (001-999)", 4.0f);
			return;
		}
		if (memstick)
			SwitchMemstickSlot(slot);
		else
			SwitchNandSlot(slot);
	});
}

void FirmwareScreen::RenameSlot(bool memstick) {
	if (restartPending_ || PSP_IsInited() || scan_)
		return;
	const auto kind = memstick ? ExperimentalSlotKind::Memstick : ExperimentalSlotKind::Nand;
	const int slot = memstick ? GetExperimentalMemstickSlot() : GetExperimentalNandSlot();
	auto sy = GetI18NCategory(I18NCat::SYSTEM);
	System_InputBoxGetString(GetRequesterToken(), sy->T("ExperimentalRenameSlot", "Rename current slot"),
		GetExperimentalSlotName(kind, slot), false, [this, kind, slot](std::string_view name, int) {
		if (restartPending_ || PSP_IsInited() || scan_)
			return;
		std::string error;
		if (!SetExperimentalSlotName(kind, slot, name, &error))
			g_OSD.Show(OSDType::MESSAGE_ERROR, "Slot rename failed", error);
		RecreateViews();
	});
}

namespace {

// Copy only explicitly chosen data directories, never a complete Memory Stick
// root: slot 001 also contains the slot bank, NAND and shared metadata.
enum class MSCopyKind { Homebrew, Savedata, ISO, State };
struct MSCopyResult {
	int copied = 0;
	int skipped = 0;
	std::string error;
};

static const char *MSCopyTitle(MSCopyKind kind) {
	switch (kind) {
	case MSCopyKind::Homebrew: return "PSP/GAME";
	case MSCopyKind::Savedata: return "PSP/SAVEDATA";
	case MSCopyKind::ISO: return "ISO";
	case MSCopyKind::State: return "PSP/PPSSPP_STATE";
	}
	return "";
}
static Path MSCopyPath(const Path &root, MSCopyKind kind) {
	switch (kind) {
	case MSCopyKind::Homebrew: return GetPSPFolderOf(root) / "GAME";
	case MSCopyKind::Savedata: return GetPSPFolderOf(root) / "SAVEDATA";
	case MSCopyKind::ISO: return root / "ISO";
	case MSCopyKind::State: return GetPSPFolderOf(root) / "PPSSPP_STATE";
	}
	return Path();
}
static bool MSCopySafeExisting(const Path &path, bool directory) {
	if (path.Type() == PathType::CONTENT_URI) {
		File::FileInfo info;
		return File::GetFileInfo(path, &info) && info.exists && info.isDirectory == directory;
	}
#if defined(__ANDROID__)
	// Do not follow native symlinks or copy special files.
	struct stat st{};
	return path.Type() == PathType::NATIVE && lstat(path.c_str(), &st) == 0 &&
		(directory ? S_ISDIR(st.st_mode) : S_ISREG(st.st_mode));
#else
	return false;
#endif
}
// The worker publishes snapshots; the UI never reads mutable worker fields directly.
enum class CopyPhase { Prepare, Listing, Directory, File, Verify, Finalize, Publish, Skip, Compare, Remove, ZipCompress, ZipExtract, ZipPublish };
using CopyClock = std::chrono::steady_clock;
struct CopyProgressSnapshot {
	CopyPhase phase = CopyPhase::Prepare;
	std::string path;
	uint64_t current = 0;
	uint64_t expected = 0;
	uint64_t written = 0;
	uint64_t files = 0;
	uint64_t directories = 0;
	int rootsDone = 0;
	int rootsTotal = 0;
	CopyClock::time_point started = CopyClock::now();
	CopyClock::time_point last = started;
};
class CopyProgress {
public:
	CopyProgressSnapshot Read() {
		std::lock_guard<std::mutex> lock(mutex_);
		return value_;
	}
	void Phase(CopyPhase phase, std::string_view path = {}, uint64_t expected = 0) {
		std::lock_guard<std::mutex> lock(mutex_);
		value_.phase = phase;
		value_.path = std::string(path);
		value_.current = 0;
		value_.expected = expected;
		value_.last = CopyClock::now();
	}
	void Bytes(uint64_t count) {
		std::lock_guard<std::mutex> lock(mutex_);
		value_.current += count;
		value_.written += count;
		value_.last = CopyClock::now();
	}
	void Verify() {
		std::lock_guard<std::mutex> lock(mutex_);
		value_.phase = CopyPhase::Verify;
		value_.last = CopyClock::now();
	}
	void EntryDone(bool directory) {
		std::lock_guard<std::mutex> lock(mutex_);
		if (directory)
			++value_.directories;
		else
			++value_.files;
		value_.last = CopyClock::now();
	}
	void Heartbeat() {
		std::lock_guard<std::mutex> lock(mutex_);
		value_.last = CopyClock::now();
	}
	void RootTotal(int total) {
		std::lock_guard<std::mutex> lock(mutex_);
		value_.rootsTotal = total;
		value_.last = CopyClock::now();
	}
	void RootDone() {
		std::lock_guard<std::mutex> lock(mutex_);
		++value_.rootsDone;
		value_.last = CopyClock::now();
	}
private:
	std::mutex mutex_;
	CopyProgressSnapshot value_;
};
static bool MSCopyFile(const Path &from, const Path &to, uint64_t expected, CopyProgress *progress = nullptr, std::string_view relative = {}) {
	if (progress)
		progress->Phase(CopyPhase::File, relative, expected);
	if (!MSCopySafeExisting(from, false) || File::Exists(to))
		return false;
	FILE *input = File::OpenCFile(from, "rb");
	if (!input)
		return false;
	FILE *output = File::OpenCFile(to, "wb");
	if (!output) {
		fclose(input);
		return false;
	}
	std::vector<char> buffer(256 * 1024);
	uint64_t total = 0;
	bool ok = true;
	for (;;) {
		const size_t count = fread(buffer.data(), 1, buffer.size(), input);
		if (count) {
			if (fwrite(buffer.data(), 1, count, output) != count) {
				ok = false;
				break;
			}
			total += count;
			if (progress)
				progress->Bytes(count);
		}
		if (count < buffer.size()) {
			if (ferror(input) || !feof(input))
				ok = false;
			break;
		}
	}
	if (progress)
		progress->Verify();
	if (fclose(input) != 0)
		ok = false;
	if (fclose(output) != 0)
		ok = false;
	File::FileInfo verify;
	const bool verified = ok && total == expected && File::GetFileInfo(to, &verify) &&
		verify.exists && !verify.isDirectory && verify.size == total;
	if (verified && progress)
		progress->EntryDone(false);
	return verified;
}
static bool MSCopyEntry(const Path &from, const Path &to, const File::FileInfo &info, int depth, CopyProgress *progress = nullptr, const std::string &relative = {}) {
	if (depth > 64 || !MSCopySafeExisting(from, info.isDirectory) || File::Exists(to))
		return false;
	if (!info.isDirectory)
		return MSCopyFile(from, to, info.size, progress, relative);
	if (progress)
		progress->Phase(CopyPhase::Directory, relative);
	if (!File::CreateDir(to) || !MSCopySafeExisting(to, true))
		return false;
	std::vector<File::FileInfo> children;
	if (progress)
		progress->Phase(CopyPhase::Listing, relative);
	if (!File::GetFilesInDir(from, &children, nullptr, File::GETFILES_GETHIDDEN))
		return false;
	for (const auto &child : children) {
		if (!IsSafePathComponent(child.name) ||
			!MSCopyEntry(from / child.name, to / child.name, child, depth + 1, progress, progress ? relative + "/" + child.name : std::string()))
			return false;
	}
	if (progress)
		progress->EntryDone(true);
	return true;
}

static std::string CopySize(uint64_t bytes) {
	if (bytes >= 1073741824ULL)
		return StringFromFormat("%.2f GiB", (double)bytes / 1073741824.0);
	if (bytes >= 1048576ULL)
		return StringFromFormat("%.2f MiB", (double)bytes / 1048576.0);
	return StringFromFormat("%.1f KiB", (double)bytes / 1024.0);
}
static const char *CopyPhaseKey(CopyPhase phase) {
	switch (phase) {
	case CopyPhase::Prepare: return "ExperimentalBackupPhasePrepare";
	case CopyPhase::Listing: return "ExperimentalBackupPhaseListing";
	case CopyPhase::Directory: return "ExperimentalBackupPhaseDirectory";
	case CopyPhase::File: return "ExperimentalBackupPhaseFile";
	case CopyPhase::Verify: return "ExperimentalBackupPhaseVerify";
	case CopyPhase::Finalize: return "ExperimentalBackupPhaseFinalize";
	case CopyPhase::Publish: return "ExperimentalMSCopyPhasePublish";
	case CopyPhase::Skip: return "ExperimentalMSCopyPhaseSkip";
	case CopyPhase::Compare: return "ExperimentalMSMoveCompare";
	case CopyPhase::Remove: return "ExperimentalMSMoveRemove";
	case CopyPhase::ZipCompress: return "ExperimentalZipCompress";
	case CopyPhase::ZipExtract: return "ExperimentalZipExtract";
	case CopyPhase::ZipPublish: return "ExperimentalZipPublish";
	}
	return "ExperimentalBackupPhasePrepare";
}
static std::string EnvironmentProgressText(const CopyProgressSnapshot &p, bool selectedCopy = false, bool zip = false) {
	auto sy = GetI18NCategory(I18NCat::SYSTEM);
	const auto now = CopyClock::now();
	const auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(now - p.started).count();
	const auto idle = std::chrono::duration_cast<std::chrono::seconds>(now - p.last).count();
	std::string out(sy->T(CopyPhaseKey(p.phase)));
	out += "\n" + (p.path.empty() ? std::string("-") : p.path);
	if (p.phase == CopyPhase::File || p.phase == CopyPhase::Verify || p.phase == CopyPhase::ZipCompress || p.phase == CopyPhase::ZipExtract) {
		out += "\n" + std::string(sy->T("ExperimentalBackupCurrentFile")) + ": " + CopySize(p.current) + " / " + CopySize(p.expected);
		if (p.expected)
			out += StringFromFormat(" (%.1f%%)", std::min(100.0, 100.0 * (double)p.current / (double)p.expected));
	}
	out += "\n" + std::string(sy->T(zip ? "ExperimentalZipEntries" : (selectedCopy ? "ExperimentalMSCopyProcessed" : "ExperimentalBackupRootProgress"))) + StringFromFormat(": %d / %d", p.rootsDone, p.rootsTotal);
	out += "\n" + std::string(sy->T(zip ? "ExperimentalZipBytes" : "ExperimentalBackupWritten")) + ": " + CopySize(p.written);
	out += "\n" + std::string(sy->T(zip ? "ExperimentalZipFiles" : "ExperimentalBackupVerifiedFiles")) + StringFromFormat(": %llu", (unsigned long long)p.files);
	out += "\n" + std::string(sy->T("ExperimentalBackupCompletedDirectories")) + StringFromFormat(": %llu", (unsigned long long)p.directories);
	out += "\n" + std::string(sy->T("ExperimentalBackupElapsed")) + StringFromFormat(": %lld s", (long long)elapsed);
	out += " / " + std::string(sy->T("ExperimentalBackupLastActivity")) + StringFromFormat(": %lld s", (long long)idle);
	return out;
}
// Keep a stable snapshot of the source listing. The UI owns the checkboxes;
// the copy worker receives only the selected entries, never the entire folder.
struct MSCopySelection {
	File::FileInfo info;
	bool selected = false;
};
struct MSCopyListing {
	std::vector<MSCopySelection> entries;
	std::string error;
};
static bool MSCopyIgnored(std::string_view name) {
	return name == ".nomedia" || name.substr(0, 19) == ".experimental-copy-";
}
static bool StateMainFile(std::string_view name) {
	return name.size() > 5 && name.substr(name.size() - 5) == ".ppst" &&
		name != "load_undo.ppst" && !(name.size() >= 10 && name.substr(name.size() - 10) == ".undo.ppst");
}
static Path TransferPath(const Path &root, MSCopyKind kind, bool direct) {
	return direct ? root : MSCopyPath(root, kind);
}
static MSCopyListing *ListMSCopyEntries(const Path &root, MSCopyKind kind, bool direct) {
	auto *result = new MSCopyListing();
	const Path from = TransferPath(root, kind, direct);
	std::vector<File::FileInfo> entries;
	if (!MSCopySafeExisting(root, true) ||
		(kind != MSCopyKind::ISO && !MSCopySafeExisting(GetPSPFolderOf(root), true)) ||
		!MSCopySafeExisting(from, true) ||
		!File::GetFilesInDir(from, &entries, nullptr, File::GETFILES_GETHIDDEN)) {
		result->error = "Source folder is missing or could not be listed";
		return result;
	}
	for (const auto &entry : entries) {
		if (MSCopyIgnored(entry.name) || (kind == MSCopyKind::State && (entry.isDirectory || !StateMainFile(entry.name))))
			continue;
		if (!IsSafePathComponent(entry.name)) {
			result->error = "Unsafe source entry";
			break;
		}
		result->entries.push_back({entry, false});
	}
	std::sort(result->entries.begin(), result->entries.end(), [](const MSCopySelection &a, const MSCopySelection &b) {
		return a.info.name < b.info.name;
	});
	for (size_t i = 1; i < result->entries.size(); ++i) {
		if (result->entries[i - 1].info.name == result->entries[i].info.name) {
			result->error = "Ambiguous duplicate names in source listing";
			break;
		}
	}
	return result;
}

// Reject aliases/ancestor layouts as far as the managed Path API can identify them.
static bool TransferContains(const Path &parent, Path child) {
	for (int i = 0; i < 128; ++i) {
		if (parent == child)
			return true;
		if (!child.CanNavigateUp())
			return false;
		const Path next = child.NavigateUp();
		if (next == child)
			return false;
		child = next;
	}
	return true;
}
static bool TransferNameExists(const Path &dir, const std::string &name, const std::vector<File::FileInfo> &listing) {
	return File::Exists(dir / name) || std::any_of(listing.begin(), listing.end(), [&](const File::FileInfo &f) { return f.name == name; });
}
static Path TransferStage(const Path &to, const std::vector<File::FileInfo> &listing, int &serial) {
	for (int attempts = 0; attempts < 10000; ++attempts) {
		const std::string name = StringFromFormat(".experimental-copy-%08d", ++serial);
		if (!TransferNameExists(to, name, listing))
			return to / name;
	}
	return Path();
}
// Compare bytes from the published copy, not merely the size or buffered write.
static bool TransferEqualFile(const Path &a, const Path &b, CopyProgress *progress, uint64_t expected) {
	if (!MSCopySafeExisting(a, false) || !MSCopySafeExisting(b, false))
		return false;
	FILE *left = File::OpenCFile(a, "rb");
	if (!left)
		return false;
	FILE *right = File::OpenCFile(b, "rb");
	if (!right) {
		fclose(left);
		return false;
	}
	std::vector<char> x(256 * 1024), y(x.size());
	uint64_t total = 0;
	bool ok = true;
	for (;;) {
		const size_t n = fread(x.data(), 1, x.size(), left);
		const size_t m = fread(y.data(), 1, y.size(), right);
		if (n != m || memcmp(x.data(), y.data(), n) != 0 || ferror(left) || ferror(right)) {
			ok = false;
			break;
		}
		total += n;
		progress->Heartbeat();
		if (n < x.size()) {
			ok = feof(left) && feof(right);
			break;
		}
	}
	if (fclose(left) != 0)
		ok = false;
	if (fclose(right) != 0)
		ok = false;
	return ok && total == expected;
}
struct TransferVerifiedEntry {
	Path source;
	Path target;
	File::FileInfo info;
};
// Build an exact post-order removal list only if both trees match completely.
static bool TransferVerifyTree(const Path &from, const Path &to, const File::FileInfo &info,
	int depth, CopyProgress *progress, std::vector<TransferVerifiedEntry> *verified, const std::string &relative) {
	if (depth > 64 || !MSCopySafeExisting(from, info.isDirectory) || !MSCopySafeExisting(to, info.isDirectory))
		return false;
	progress->Phase(CopyPhase::Compare, relative);
	File::FileInfo fresh;
	if (!File::GetFileInfo(from, &fresh) || !fresh.exists || fresh.isDirectory != info.isDirectory ||
		(!info.isDirectory && (fresh.size != info.size || fresh.mtime != info.mtime)))
		return false;
	if (!info.isDirectory) {
		if (!TransferEqualFile(from, to, progress, info.size))
			return false;
	} else {
		std::vector<File::FileInfo> a, b;
		if (!File::GetFilesInDir(from, &a, nullptr, File::GETFILES_GETHIDDEN) ||
			!File::GetFilesInDir(to, &b, nullptr, File::GETFILES_GETHIDDEN) || a.size() != b.size())
			return false;
		for (const auto &child : a) {
			const auto match = [&](const File::FileInfo &f) { return f.name == child.name; };
			if (!IsSafePathComponent(child.name) || std::count_if(a.begin(), a.end(), match) != 1 ||
				std::count_if(b.begin(), b.end(), match) != 1 ||
				!TransferVerifyTree(from / child.name, to / child.name, child, depth + 1, progress, verified, relative + "/" + child.name))
				return false;
		}
	}
	verified->push_back({from, to, fresh});
	return true;
}
static bool TransferRemoveVerified(const std::vector<TransferVerifiedEntry> &verified, CopyProgress *progress) {
	// Never use recursive delete: an unverified newly added file must survive.
	for (const auto &entry : verified) {
		progress->Phase(CopyPhase::Remove, entry.source.GetFilename());
		if (!MSCopySafeExisting(entry.source, entry.info.isDirectory) || !MSCopySafeExisting(entry.target, entry.info.isDirectory))
			return false;
		if (entry.info.isDirectory) {
			std::vector<File::FileInfo> remaining;
			if (!File::GetFilesInDir(entry.source, &remaining, nullptr, File::GETFILES_GETHIDDEN) || !remaining.empty() ||
				!File::DeleteDir(entry.source) || File::Exists(entry.source))
				return false;
		} else {
			File::FileInfo fresh;
			if (!File::GetFileInfo(entry.source, &fresh) || fresh.size != entry.info.size || fresh.mtime != entry.info.mtime ||
				!File::Delete(entry.source) || File::Exists(entry.source))
				return false;
		}
		progress->Heartbeat();
	}
	return true;
}
// A state is a logical bundle. Publish companions before the main .ppst,
// and skip if any target filename in that slot is already occupied.
static bool CopyStateBundle(const Path &from, const Path &to, const File::FileInfo &main,
	const std::vector<File::FileInfo> &sourceListing, int &serial, CopyProgress *progress, MSCopyResult *result) {
	const auto companions = SaveState::GetCompanionFilePaths(from / main.name);
	std::vector<std::string> reserved{main.name};
	std::vector<File::FileInfo> files;
	for (const auto &path : companions) {
		const std::string name = path.GetFilename();
		if (!IsSafePathComponent(name))
			return false;
		reserved.push_back(name);
		const auto match = [&](const File::FileInfo &f) { return f.name == name; };
		const auto it = std::find_if(sourceListing.begin(), sourceListing.end(), match);
		if (std::count_if(sourceListing.begin(), sourceListing.end(), match) > 1)
			return false;
		if (it != sourceListing.end() || File::Exists(path)) {
			File::FileInfo info;
			if (!MSCopySafeExisting(path, false) || !File::GetFileInfo(path, &info))
				return false;
			info.name = name;
			files.push_back(info);
		}
	}
	const std::string stem = main.name.substr(0, main.name.size() - 5);
	reserved.push_back(stem + ".undo.ppst");
	reserved.push_back(stem + ".undo.jpg");
	files.push_back(main);
	std::vector<File::FileInfo> dest;
	if (!File::GetFilesInDir(to, &dest, nullptr, File::GETFILES_GETHIDDEN))
		return false;
	for (const auto &name : reserved) {
		if (TransferNameExists(to, name, dest)) {
			progress->Phase(CopyPhase::Skip, main.name);
			++result->skipped;
			return true;
		}
	}
	std::vector<Path> stages;
	for (const auto &file : files) {
		const Path stage = TransferStage(to, dest, serial);
		if (stage.empty() || !MSCopyFile(from / file.name, stage, file.size, progress, std::string("PPSSPP_STATE/") + file.name))
			return false;
		stages.push_back(stage);
	}
	if (!File::GetFilesInDir(to, &dest, nullptr, File::GETFILES_GETHIDDEN))
		return false;
	for (const auto &name : reserved)
		if (TransferNameExists(to, name, dest))
			return false;
	for (size_t i = 0; i < files.size(); ++i) {
		const Path target = to / files[i].name;
		progress->Phase(CopyPhase::Publish, files[i].name);
		if (File::Exists(target) || !File::Rename(stages[i], target) ||
			!MSCopySafeExisting(target, false) || File::GetFileSize(target) != files[i].size)
			return false;
	}
	++result->copied;
	return true;
}
static MSCopyResult *RunMSCopy(const Path &sourceRoot, const Path &targetRoot, MSCopyKind kind,
	const std::vector<File::FileInfo> &selected, CopyProgress *progress, bool move, bool direct) {
	auto *result = new MSCopyResult();
	progress->Phase(CopyPhase::Prepare);
	progress->RootTotal((int)selected.size());
	const Path from = TransferPath(sourceRoot, kind, direct);
	const Path to = TransferPath(targetRoot, kind, direct);
	if (selected.empty() || (move && kind == MSCopyKind::State) || (direct && kind != MSCopyKind::ISO) ||
		sourceRoot == targetRoot || TransferContains(from, to) || TransferContains(to, from) ||
		!MSCopySafeExisting(sourceRoot, true) || !MSCopySafeExisting(targetRoot, true) ||
		(kind != MSCopyKind::ISO && !MSCopySafeExisting(GetPSPFolderOf(sourceRoot), true)) ||
		!MSCopySafeExisting(from, true)) {
		result->error = "Source folder is missing, invalid or identical to destination";
		return result;
	}
	progress->Phase(CopyPhase::Listing, MSCopyTitle(kind));
	std::vector<File::FileInfo> entries, destination;
	if (!File::GetFilesInDir(from, &entries, nullptr, File::GETFILES_GETHIDDEN)) {
		result->error = "Could not list source";
		return result;
	}
	// Recheck all selected top-level entries before writing anything. Do not
	// silently substitute a new entry if the original disappeared or changed.
	for (const auto &entry : selected) {
		const auto match = [&](const File::FileInfo &f) { return f.name == entry.name; };
		const auto it = std::find_if(entries.begin(), entries.end(), match);
		if (!IsSafePathComponent(entry.name) || MSCopyIgnored(entry.name) ||
			std::count_if(entries.begin(), entries.end(), match) != 1 || it == entries.end() ||
			it->isDirectory != entry.isDirectory || (!entry.isDirectory && it->size != entry.size) ||
			it->mtime != entry.mtime || !MSCopySafeExisting(from / entry.name, entry.isDirectory)) {
			result->error = "Selected source entry changed; select again: " + entry.name;
			return result;
		}
	}
	if (kind != MSCopyKind::ISO) {
		const Path psp = GetPSPFolderOf(targetRoot);
		if ((!File::Exists(psp) && !File::CreateFullPath(psp)) || !MSCopySafeExisting(psp, true)) {
			result->error = "Destination PSP folder is unavailable";
			return result;
		}
	}
	if ((!File::Exists(to) && !File::CreateFullPath(to)) || !MSCopySafeExisting(to, true)) {
		result->error = "Destination folder is unavailable";
		return result;
	}
	if (!File::GetFilesInDir(to, &destination, nullptr, File::GETFILES_GETHIDDEN)) {
		result->error = "Could not list destination";
		return result;
	}
	// Never merge an existing save or homebrew directory. Skip it as a whole.
	// Copy each item into a temporary sibling, check sizes, then publish.
	int serial = 0;
	for (const auto &entry : selected) {
		const std::string relative = std::string(MSCopyTitle(kind)) + "/" + entry.name;
		if (kind == MSCopyKind::State) {
			if (!StateMainFile(entry.name) || !CopyStateBundle(from, to, entry, entries, serial, progress, result)) {
				result->error = "State bundle copy failed; source kept: " + entry.name;
				break;
			}
			progress->RootDone();
			continue;
		}
		const Path finalPath = to / entry.name;
		if (File::Exists(finalPath) || std::any_of(destination.begin(), destination.end(),
			[&](const File::FileInfo &f) { return f.name == entry.name; })) {
			progress->Phase(CopyPhase::Skip, relative);
			++result->skipped;
			progress->RootDone();
			continue;
		}
		Path stage;
		for (int attempts = 0; attempts < 10000; ++attempts) {
			stage = to / StringFromFormat(".experimental-copy-%08d", ++serial);
			if (!File::Exists(stage) && std::none_of(destination.begin(), destination.end(),
				[&](const File::FileInfo &f) { return f.name == stage.GetFilename(); }))
				break;
			stage.clear();
		}
		if (stage.empty() || !MSCopyEntry(from / entry.name, stage, entry, 0, progress, relative)) {
			result->error = "Copy/size verification failed: " + entry.name;
			break;
		}
		progress->Phase(CopyPhase::Publish, relative);
		// Re-list before rename as some SAF providers can report Exists poorly.
		std::vector<File::FileInfo> current;
		if (!File::GetFilesInDir(to, &current, nullptr, File::GETFILES_GETHIDDEN) ||
			File::Exists(finalPath) || std::any_of(current.begin(), current.end(),
				[&](const File::FileInfo &f) { return f.name == entry.name; }) ||
			!File::Rename(stage, finalPath) || !MSCopySafeExisting(finalPath, entry.isDirectory)) {
			result->error = "Could not publish copy: " + entry.name;
			break;
		}
		if (move) {
			std::vector<TransferVerifiedEntry> verified;
			if (!TransferVerifyTree(from / entry.name, finalPath, entry, 0, progress, &verified, relative)) {
				result->error = "Destination verification failed; source kept: " + entry.name;
				break;
			}
			if (!TransferRemoveVerified(verified, progress)) {
				result->error = "Source cleanup incomplete; verified destination kept: " + entry.name;
				break;
			}
		}
		++result->copied;
		progress->RootDone();
	}
	return result;
}

// Both workers own only immutable paths/snapshots and shared progress state.
// Keep the modal open until the running task has completed.
class MSCopyPopup : public UI::PopupScreen {
public:
	MSCopyPopup(const Path &source, const Path &target, int sourceId, int targetId, MSCopyKind kind,
		bool move = false, bool direct = false, std::string route = {})
		: UI::PopupScreen(T(I18NCat::SYSTEM, direct ? (move ? "ExperimentalISOMove" : "ExperimentalISOCopy") : (move ? "ExperimentalMSMove" : "ExperimentalMSCopy")), T(I18NCat::DIALOG, "OK")),
		  source_(source), target_(target), sourceId_(sourceId), targetId_(targetId), kind_(kind), move_(move), direct_(direct), route_(std::move(route)) {
		if (kind == MSCopyKind::State)
			SaveState::WaitForWorker();
		listTask_ = Promise<MSCopyListing *>::Spawn(&g_threadManager,
			[source, kind, direct]() { return ListMSCopyEntries(source, kind, direct); }, TaskType::IO_BLOCKING, TaskPriority::NORMAL);
	}
	const char *tag() const override { return "ExperimentalMSCopy"; }
	~MSCopyPopup() override {
		if (listTask_) {
			delete listTask_->BlockUntilReady();
			delete listTask_;
		}
		if (task_) {
			delete task_->BlockUntilReady();
			delete task_;
		}
	}
	void CreatePopupContents(UI::ViewGroup *parent) override {
		using namespace UI;
		auto sy = GetI18NCategory(I18NCat::SYSTEM);
		progressText_ = nullptr;
		countText_ = nullptr;
		startChoice_ = nullptr;
		parent->Add(new TextView(direct_ ? route_ : StringFromFormat("MS %03d -> MS %03d  %s", sourceId_, targetId_, MSCopyTitle(kind_)), ALIGN_LEFT | FLAG_WRAP_TEXT, true));
		if (listTask_) {
			parent->Add(new TextView(sy->T("ExperimentalMSCopyListing", "Reading source data list..."), ALIGN_LEFT | FLAG_WRAP_TEXT, false));
		} else if (task_) {
			auto *scroll = parent->Add(new ScrollView(ORIENT_VERTICAL, new LinearLayoutParams(FILL_PARENT, WRAP_CONTENT, 1.0f)));
			auto *content = scroll->Add(new LinearLayout(ORIENT_VERTICAL));
			content->Add(new TextView(sy->T(move_ ? "ExperimentalMSMoveRunning" : "ExperimentalMSCopyRunning"), ALIGN_LEFT | FLAG_WRAP_TEXT, true));
			progressText_ = content->Add(new TextView(EnvironmentProgressText(progress_->Read(), true), ALIGN_LEFT | FLAG_WRAP_TEXT, true));
		} else if (finished_) {
			auto *scroll = parent->Add(new ScrollView(ORIENT_VERTICAL, new LinearLayoutParams(FILL_PARENT, WRAP_CONTENT, 1.0f)));
			auto *content = scroll->Add(new LinearLayout(ORIENT_VERTICAL));
			content->Add(new TextView(status_, ALIGN_LEFT | FLAG_WRAP_TEXT, false));
		} else {
			countText_ = parent->Add(new TextView("", ALIGN_LEFT | FLAG_WRAP_TEXT, true));
			auto *actions = parent->Add(new LinearLayout(ORIENT_HORIZONTAL, new LinearLayoutParams(FILL_PARENT, WRAP_CONTENT)));
			actions->Add(new Choice(sy->T("ExperimentalMSCopySelectAll", "Select all"), new LinearLayoutParams(1.0f)))->OnClick.Add([this](UI::EventParams &) {
				for (auto &entry : entries_)
					entry.selected = true;
				UpdateSelection();
			});
			actions->Add(new Choice(sy->T("ExperimentalMSCopyClear", "Clear all"), new LinearLayoutParams(1.0f)))->OnClick.Add([this](UI::EventParams &) {
				for (auto &entry : entries_)
					entry.selected = false;
				UpdateSelection();
			});
			auto *scroll = parent->Add(new ScrollView(ORIENT_VERTICAL, new LinearLayoutParams(FILL_PARENT, WRAP_CONTENT, 1.0f)));
			auto *content = scroll->Add(new LinearLayout(ORIENT_VERTICAL));
			for (auto &entry : entries_) {
				const std::string detail = entry.info.isDirectory ? std::string(sy->T("ExperimentalMSCopyFolder", "Folder (all contents)")) : CopySize(entry.info.size);
				content->Add(new CheckBox(&entry.selected, entry.info.name, detail))->OnClick.Add([this](UI::EventParams &) {
					UpdateSelection();
				});
			}
			parent->Add(new TextView(sy->T(move_ ? "ExperimentalMSMoveHint" : (kind_ == MSCopyKind::State ? "ExperimentalStateCopyHint" : "ExperimentalMSCopyHint")), ALIGN_LEFT | FLAG_WRAP_TEXT, true));
			startChoice_ = parent->Add(new Choice(sy->T(move_ ? "ExperimentalMSMoveStart" : "ExperimentalMSCopyStart")));
			startChoice_->OnClick.Add([this](UI::EventParams &) {
				auto sy = GetI18NCategory(I18NCat::SYSTEM);
				if (listTask_ || task_ || finished_ || PSP_IsInited())
					return;
				std::vector<File::FileInfo> selected;
				for (const auto &entry : entries_) {
					if (entry.selected)
						selected.push_back(entry.info);
				}
				if (selected.empty())
					return;
				if (move_) {
					auto di = GetI18NCategory(I18NCat::DIALOG);
					screenManager()->push(new UI::MessagePopupScreen(sy->T("ExperimentalMSMove"), sy->T("ExperimentalMSMoveConfirm"),
						di->T("OK"), di->T("Cancel"), [this, selected](bool yes) {
							if (yes)
								StartTransfer(selected);
						}));
				} else {
					StartTransfer(selected);
				}
			});
			UpdateSelection();
		}
	}
protected:
	bool FillVertical() const override { return !finished_ && !listTask_ && !task_; }
	bool CanComplete(DialogResult) override { return listTask_ == nullptr && task_ == nullptr; }
	void update() override {
		UI::PopupScreen::update();
		if (listTask_) {
			auto *result = listTask_->Poll();
			if (!result)
				return;
			if (!result->error.empty() || result->entries.empty()) {
				status_ = result->error.empty() ? std::string(T(I18NCat::SYSTEM, "ExperimentalMSCopyEmpty")) : result->error;
				finished_ = true;
			} else {
				entries_ = std::move(result->entries);
			}
			delete result;
			delete listTask_;
			listTask_ = nullptr;
			RecreateViews();
			return;
		}
		if (!task_)
			return;
		MSCopyResult *result = task_->Poll();
		if (!result) {
			const auto now = CopyClock::now();
			if (progressText_ && now - lastRefresh_ >= std::chrono::milliseconds(500)) {
				progressText_->SetText(EnvironmentProgressText(progress_->Read(), true));
				lastRefresh_ = now;
			}
			return;
		}
		status_ = StringFromFormat("%s: %d\n%s: %d\n%s: %d", std::string(T(I18NCat::SYSTEM, "ExperimentalMSCopySelected")).c_str(), selectedCount_,
			std::string(T(I18NCat::SYSTEM, move_ ? "ExperimentalMSMoved" : "ExperimentalMSCopyCopied")).c_str(), result->copied,
			std::string(T(I18NCat::SYSTEM, "ExperimentalMSCopySkipped")).c_str(), result->skipped);
		if (!result->error.empty()) {
			status_ += "\n" + std::string(T(I18NCat::SYSTEM, "ExperimentalMSCopyFailed")) + "\n" + result->error;
			status_ += "\n" + std::string(T(I18NCat::SYSTEM, move_ ? "ExperimentalMSMovePartial" : "ExperimentalMSCopyPartial"));
		}
		delete result;
		delete task_;
		task_ = nullptr;
		finished_ = true;
		RecreateViews();
	}
private:
	void StartTransfer(const std::vector<File::FileInfo> &selected) {
		if (listTask_ || task_ || finished_ || PSP_IsInited() || selected.empty())
			return;
		selectedCount_ = (int)selected.size();
		progress_ = std::make_shared<CopyProgress>();
		task_ = Promise<MSCopyResult *>::Spawn(&g_threadManager,
			[source = source_, target = target_, kind = kind_, selected, progress = progress_, move = move_, direct = direct_]() {
				return RunMSCopy(source, target, kind, selected, progress.get(), move, direct);
			}, TaskType::IO_BLOCKING, TaskPriority::NORMAL);
		RecreateViews();
	}
	void UpdateSelection() {
		const auto count = std::count_if(entries_.begin(), entries_.end(), [](const MSCopySelection &entry) { return entry.selected; });
		if (countText_)
			countText_->SetText(std::string(T(I18NCat::SYSTEM, "ExperimentalMSCopySelected")) + StringFromFormat(": %d / %d", (int)count, (int)entries_.size()));
		if (startChoice_)
			startChoice_->SetEnabled(count > 0);
	}
	Path source_;
	Path target_;
	int sourceId_;
	int targetId_;
	MSCopyKind kind_;
	bool move_;
	bool direct_;
	std::string route_;
	Promise<MSCopyListing *> *listTask_ = nullptr;
	Promise<MSCopyResult *> *task_ = nullptr;
	std::vector<MSCopySelection> entries_;
	std::shared_ptr<CopyProgress> progress_;
	UI::TextView *progressText_ = nullptr;
	UI::TextView *countText_ = nullptr;
	UI::Choice *startChoice_ = nullptr;
	CopyClock::time_point lastRefresh_{};
	int selectedCount_ = 0;
	bool finished_ = false;
	std::string status_;
};

#if defined(__ANDROID__)
// Directory snapshots, deliberately not in-place restore. The bank is excluded
// from snapshots, so a backup cannot recursively copy its own destination.
static constexpr const char *kEnvironmentBackupBank = "EXTEND-BACKUPS";
static constexpr const char *kEnvironmentBackupMarker = "EXTEND-COMPLETE.txt";
enum BackupCategory { BackupNand, BackupGame, BackupSave, BackupState, BackupSharedISO, BackupUserISO, BackupMSISO, BackupCategoryCount };
static constexpr unsigned kBackupAll = (1u << BackupCategoryCount) - 1;
enum class BackupNode { Root, RootPSP, UserBank, UserRoot, PSP, SlotBank, SlotRoot, Other };
static bool BackupNumbered(std::string_view name, std::string_view prefix) {
	return name.size() == prefix.size() + 3 && name.substr(0, prefix.size()) == prefix &&
		ParseExperimentalSlot(name.substr(prefix.size())) > 0;
}
static BackupNode BackupChild(BackupNode parent, std::string_view name) {
	if ((parent == BackupNode::Root || parent == BackupNode::RootPSP) && name == "PSP-USERS")
		return BackupNode::UserBank;
	if (parent == BackupNode::UserBank && BackupNumbered(name, "PSP-"))
		return BackupNode::UserRoot;
	if ((parent == BackupNode::Root || parent == BackupNode::UserRoot || parent == BackupNode::SlotRoot) && name == "PSP")
		return BackupNode::PSP;
	if ((parent == BackupNode::PSP || parent == BackupNode::RootPSP) && name == "MEMSTICK-SLOTS")
		return BackupNode::SlotBank;
	if (parent == BackupNode::SlotBank && BackupNumbered(name, "slot-"))
		return BackupNode::SlotRoot;
	return BackupNode::Other;
}
static bool BackupIncludes(BackupNode parent, std::string_view name, unsigned mask) {
	const bool root = parent == BackupNode::Root || parent == BackupNode::RootPSP;
	const bool user = root || parent == BackupNode::UserRoot;
	const bool psp = parent == BackupNode::PSP || parent == BackupNode::RootPSP;
	if ((user || parent == BackupNode::SlotRoot) && name == kEnvironmentBackupBank)
		return false;
	int category = -1;
	if (root && name == "ISO-SHARED")
		category = BackupSharedISO;
	else if (user && name == "ISO-USER")
		category = BackupUserISO;
	else if ((user || parent == BackupNode::SlotRoot) && name == "ISO")
		category = BackupMSISO;
	else if (psp && (name == "NAND" || name == "NAND-SLOTS"))
		category = BackupNand;
	else if (psp && name == "GAME")
		category = BackupGame;
	else if (psp && name == "SAVEDATA")
		category = BackupSave;
	else if (psp && name == "PPSSPP_STATE")
		category = BackupState;
	return category < 0 || (mask & (1u << category)) != 0;
}
static BackupNode BackupRootNode(const std::string &layout) {
	return layout == "DATA" ? BackupNode::Root : BackupNode::RootPSP;
}
static std::string BackupMarker(const char *kind, const std::string &layout, unsigned mask) {
	if (mask == kBackupAll)
		return std::string("EXTEND-") + kind + "-V1:" + layout + "\n";
	return std::string("EXTEND-") + kind + "-V2:" + layout + ":" + std::to_string(mask) + "\n";
}
static bool ParseBackupMarker(const std::string &value, const char *kind, std::string *layout, unsigned *mask) {
	for (const char *candidate : {"DATA", "PSP"}) {
		if (value == BackupMarker(kind, candidate, kBackupAll)) {
			*layout = candidate;
			*mask = kBackupAll;
			return true;
		}
		const std::string prefix = std::string("EXTEND-") + kind + "-V2:" + candidate + ":";
		if (value.compare(0, prefix.size(), prefix) != 0 || value.size() <= prefix.size() + 1 || value.back() != '\n')
			continue;
		unsigned parsed = 0;
		for (size_t i = prefix.size(); i + 1 < value.size(); ++i) {
			if (value[i] < '0' || value[i] > '9' || parsed > kBackupAll)
				return false;
			parsed = parsed * 10 + (value[i] - '0');
		}
		if (parsed >= kBackupAll || value != BackupMarker(kind, candidate, parsed))
			return false;
		*layout = candidate;
		*mask = parsed;
		return true;
	}
	return false;
}
static const char *const kBackupKeys[] = {"ExperimentalBackupNand", "ExperimentalBackupGame", "ExperimentalBackupSave", "ExperimentalBackupState", "ExperimentalBackupSharedISO", "ExperimentalBackupUserISO", "ExperimentalBackupMSISO"};
static const char *const kBackupLabels[] = {"NAND / firmware", "Homebrew / PSP GAME", "Save data", "Save states", "Shared ISO", "User ISO", "Memory Stick ISO"};
struct EnvironmentBackupResult {
	unsigned mask = kBackupAll;
	Path output;
	std::string error;
	// Actual selected payload and ZIP sizes, independent of cumulative I/O.
	uint64_t dataBytes = 0;
	uint64_t archiveBytes = 0;
	bool archiveSizeKnown = false;
};
static bool EnvironmentBackupName(std::string_view name) {
	if (name.size() != 11 || name.substr(0, 7) != "backup-")
		return false;
	for (char c : name.substr(7))
		if (c < '0' || c > '9')
			return false;
	return true;
}
static bool ReadEnvironmentBackup(const Path &container, std::string *layout, unsigned *mask) {
	const Path marker = container / kEnvironmentBackupMarker;
	File::FileInfo info;
	std::string value;
	if (!MSCopySafeExisting(container, true) || !MSCopySafeExisting(marker, false) ||
		!File::GetFileInfo(marker, &info) || info.size > 64 ||
		!File::ReadBinaryFileToString(marker, &value))
		return false;
	if (!ParseBackupMarker(value, "BACKUP", layout, mask))
		return false;
	const Path data = container / *layout;
	return MSCopySafeExisting(data, true) && MSCopySafeExisting(GetPSPFolderOf(data), true);
}
static bool EnvironmentRootEntry(std::string_view name) {
	return name == "PSP" || name == "PSP-USERS" || name == "ISO-SHARED" || name == "ISO-USER" || name == "ISO";
}
// Compare native and external-storage SAF paths by volume and document ID,
// independently of the granted tree URI. Unknown providers are intentionally
// rejected as output directories: we cannot prove they are outside the source.
static std::string BackupStorageKey(const Path &path) {
	std::string key;
	if (path.Type() == PathType::CONTENT_URI) {
		AndroidContentURI uri(path.ToString());
		if (uri.Provider() != "com.android.externalstorage.documents")
			return {};
		const std::string &id = uri.FilePath().empty() ? uri.RootPath() : uri.FilePath();
		const auto colon = id.find(':');
		if (colon == std::string::npos || colon == 0)
			return {};
		key = "volume:" + id.substr(0, colon) + "/" + id.substr(colon + 1);
	} else if (path.Type() == PathType::NATIVE) {
		char *resolved = realpath(path.c_str(), nullptr);
		if (!resolved)
			return {};
		std::string native(resolved);
		free(resolved);
		const std::string primary = "/storage/emulated/0";
		if (native == primary || startsWith(native, primary + "/"))
			key = "volume:primary/" + (native == primary ? std::string() : native.substr(primary.size() + 1));
		else if (startsWith(native, "/storage/") && !startsWith(native, "/storage/emulated/")) {
			const auto slash = native.find('/', 9);
			key = "volume:" + native.substr(9, slash == std::string::npos ? slash : slash - 9) + "/" +
				(slash == std::string::npos ? std::string() : native.substr(slash + 1));
		} else {
			key = "native:" + native;
		}
	} else {
		return {};
	}
	while (key.size() > 1 && key.back() == '/')
		key.pop_back();
	std::transform(key.begin(), key.end(), key.begin(), [](unsigned char ch) { return (char)std::tolower(ch); });
	return key;
}
static bool BackupKeyContains(const std::string &parent, const std::string &child) {
	return !parent.empty() && !child.empty() && (parent == child || startsWith(child, parent + "/"));
}
static bool BackupDestinationAllowed(const Path &root, const Path &bank) {
	if (bank == root / kEnvironmentBackupBank)
		return true;  // Existing, explicitly excluded legacy bank.
	if (!MSCopySafeExisting(bank, true))
		return false;
	const auto rootKey = BackupStorageKey(root);
	const auto bankKey = BackupStorageKey(bank);
	if (rootKey.empty() || bankKey.empty() || bankKey == rootKey)
		return false;
	if (!BackupKeyContains(rootKey, bankKey))
		return true;
	// A DATA root only copies its managed top-level entries. An independent
	// sibling of those entries is safe even when the root is the volume root.
	if (GetPSPFolderOf(root) == root)
		return false;
	const std::string relative = bankKey.substr(rootKey.size() + 1);
	const std::string top = relative.substr(0, relative.find('/'));
	return top != "psp" && top != "psp-users" && top != "iso-shared" && top != "iso-user" && top != "iso";
}
static bool BackupRestoreDestinationAllowed(const Path &from, const Path &bank) {
	const auto source = BackupStorageKey(from);
	const auto destination = BackupStorageKey(bank);
	return !source.empty() && !destination.empty() && !BackupKeyContains(source, destination);
}
static bool BackupCopyEntry(const Path &from, const Path &to, const File::FileInfo &info, int depth,
	CopyProgress *progress, const std::string &relative, BackupNode node, unsigned mask, bool restore) {
	if (depth > 64 || !MSCopySafeExisting(from, info.isDirectory) || File::Exists(to))
		return false;
	if (!info.isDirectory)
		return MSCopyFile(from, to, info.size, progress, relative);
	progress->Phase(CopyPhase::Directory, relative);
	if (!File::CreateDir(to) || !MSCopySafeExisting(to, true))
		return false;
	std::vector<File::FileInfo> children;
	progress->Phase(CopyPhase::Listing, relative);
	if (!File::GetFilesInDir(from, &children, nullptr, File::GETFILES_GETHIDDEN))
		return false;
	for (const auto &child : children) {
		if (!IsSafePathComponent(child.name))
			return false;
		if (!restore && !BackupIncludes(node, child.name, mask))
			continue;
		if (!BackupCopyEntry(from / child.name, to / child.name, child, depth + 1,
			progress, relative + "/" + child.name, BackupChild(node, child.name), mask, restore))
			return false;
	}
	progress->EntryDone(true);
	return true;
}
static EnvironmentBackupResult *RunEnvironmentBackup(const Path &root, const Path &backup, const Path &bank, bool restore, CopyProgress *progress, unsigned mask) {
	auto *r = new EnvironmentBackupResult();
	progress->Phase(CopyPhase::Prepare);
	if (!MSCopySafeExisting(root, true) || !MSCopySafeExisting(GetPSPFolderOf(root), true)) {
		r->error = "Configured PSP environment root is unavailable.";
		return r;
	}
	if (!BackupDestinationAllowed(root, bank) || (!File::Exists(bank) && !File::CreateDir(bank)) || !MSCopySafeExisting(bank, true)) {
		r->error = "Cannot open backup bank.";
		return r;
	}
	std::vector<File::FileInfo> existing;
	progress->Phase(CopyPhase::Listing, kEnvironmentBackupBank);
	if (!File::GetFilesInDir(bank, &existing, nullptr, File::GETFILES_GETHIDDEN)) {
		r->error = "Cannot list backup bank.";
		return r;
	}
	progress->Phase(CopyPhase::Prepare);
	std::string layout = GetPSPFolderOf(root) == root ? "PSP" : "DATA";
	Path from = root;
	if (restore) {
		if (!ReadEnvironmentBackup(backup, &layout, &mask)) {
			r->error = "Incomplete or invalid backup.";
			return r;
		}
		from = backup / layout;
		if (!BackupRestoreDestinationAllowed(from, bank)) {
			r->error = "Restore destination overlaps source or cannot be verified.";
			return r;
		}
	}
	r->mask = mask;
	const auto node = BackupRootNode(layout);
	Path container;
	for (int i = 1; i <= 9999; ++i) {
		const std::string name = StringFromFormat("%s-%04d", restore ? "restore" : "backup", i);
		const Path candidate = bank / name;
		if (File::Exists(candidate) || std::any_of(existing.begin(), existing.end(), [&](const File::FileInfo &entry) { return entry.name == name; }))
			continue;
		container = candidate;
		break;
	}
	if (container.empty() || !File::CreateDir(container) || !MSCopySafeExisting(container, true)) {
		r->error = "Cannot allocate a new snapshot directory.";
		return r;
	}
	const Path target = container / layout;
	r->output = target;
	if (File::Exists(target) || !File::CreateDir(target) || !MSCopySafeExisting(target, true)) {
		r->error = "Cannot create snapshot data directory.";
		return r;
	}
	std::vector<File::FileInfo> entries;
	progress->Phase(CopyPhase::Listing, layout);
	if (!File::GetFilesInDir(from, &entries, nullptr, File::GETFILES_GETHIDDEN)) {
		r->error = "Cannot list source root.";
		return r;
	}
	// For a storage root not named PSP, copy only managed top-level directories.
	// A root named PSP already contains the PSP directory's contents.
	bool foundPSP = false;
	progress->RootTotal((int)std::count_if(entries.begin(), entries.end(), [&](const File::FileInfo &entry) {
		return entry.name != kEnvironmentBackupBank && (layout != "DATA" || EnvironmentRootEntry(entry.name)) && (restore || BackupIncludes(node, entry.name, mask));
	}));
	for (const auto &entry : entries) {
		if (!IsSafePathComponent(entry.name)) {
			r->error = "Unsafe source entry.";
			return r;
		}
		if (entry.name == kEnvironmentBackupBank)
			continue;
		if (layout == "DATA" && !EnvironmentRootEntry(entry.name))
			continue;
		if (!restore && !BackupIncludes(node, entry.name, mask))
			continue;
		if (entry.name == "PSP" && entry.isDirectory)
			foundPSP = true;
		if (!BackupCopyEntry(from / entry.name, target / entry.name, entry, 0, progress, entry.name, BackupChild(node, entry.name), mask, restore)) {
			r->error = "Copy or size verification failed: " + entry.name;
			return r;
		}
		progress->RootDone();
	}
	if (layout == "DATA" && !foundPSP) {
		r->error = "PSP directory was missing from source listing.";
		return r;
	}
	// Publish only after every listed file has copied and passed the size check.
	// No existing snapshot or active environment is removed or overwritten.
	progress->Phase(CopyPhase::Finalize, kEnvironmentBackupMarker);
	const std::string marker = BackupMarker(restore ? "RESTORE" : "BACKUP", layout, mask);
	const Path complete = container / kEnvironmentBackupMarker;
	std::string readBack;
	if (File::Exists(complete) || !File::WriteDataToFile(false, marker.data(), marker.size(), complete) ||
		!File::ReadBinaryFileToString(complete, &readBack) || readBack != marker)
		r->error = "Cannot write completion marker.";
	return r;
}
// ZIP format: explicit DATA/ or PSP/ tree plus a root completion marker.
// All extraction is into a fresh directory; no archive path is passed to
// the filesystem until every component and the complete tree is validated.
static constexpr uint64_t kZipMaxBytes = 1ULL << 40;
static constexpr size_t kZipMaxEntries = 250000;
static constexpr size_t kZipMaxPath = 4096;
struct ExtendZipEntry {
	std::string name;
	Path source;
	uint64_t size = 0;
	bool directory = false;
	zip_uint64_t index = 0;
};
static bool ExtendZipName(std::string_view name) {
	if (name.size() != 15 || name.substr(0, 7) != "backup-" || name.substr(11) != ".zip")
		return false;
	for (char c : name.substr(7, 4))
		if (c < '0' || c > '9')
			return false;
	return true;
}
static bool ExtendZipCollect(const Path &dir, const std::string &prefix, bool top, bool dataLayout,
	int depth, std::vector<ExtendZipEntry> &items, uint64_t &total, CopyProgress *progress, BackupNode node, unsigned mask) {
	if (depth > 64 || !MSCopySafeExisting(dir, true))
		return false;
	progress->Phase(CopyPhase::Listing, prefix);
	std::vector<File::FileInfo> entries;
	if (!File::GetFilesInDir(dir, &entries, nullptr, File::GETFILES_GETHIDDEN))
		return false;
	std::map<std::string, bool> names;
	for (const auto &entry : entries) {
		if ((top && (entry.name == kEnvironmentBackupBank || (dataLayout && !EnvironmentRootEntry(entry.name)))) || !BackupIncludes(node, entry.name, mask))
			continue;
		if (!IsSafePathComponent(entry.name) || !names.emplace(entry.name, true).second)
			return false;
		const Path path = dir / entry.name;
		const std::string name = prefix + "/" + entry.name;
		if (items.size() >= kZipMaxEntries || name.size() > kZipMaxPath ||
			!MSCopySafeExisting(path, entry.isDirectory) ||
			(top && dataLayout && !entry.isDirectory))
			return false;
		items.push_back({name, path, entry.size, entry.isDirectory, 0});
		if (entry.isDirectory) {
			if (!ExtendZipCollect(path, name, false, dataLayout, depth + 1, items, total, progress, BackupChild(node, entry.name), mask))
				return false;
		} else {
			if (entry.size > kZipMaxBytes - total)
				return false;
			total += entry.size;
		}
	}
	return true;
}
// libzip opens source files lazily, so even a very large NAND does not
// consume one file descriptor per archived file.
struct ExtendZipSource {
	Path path;
	std::string name;
	uint64_t size;
	CopyProgress *progress;
	FILE *file = nullptr;
	uint64_t read = 0;
	bool counted = false;
	zip_error_t error;
	ExtendZipSource(const ExtendZipEntry &entry, CopyProgress *p)
		: path(entry.source), name(entry.name), size(entry.size), progress(p) { zip_error_init(&error); }
	~ExtendZipSource() {
		if (file)
			fclose(file);
		zip_error_fini(&error);
	}
};
static zip_int64_t ExtendZipSourceCallback(void *userdata, void *data, zip_uint64_t len, zip_source_cmd_t cmd) {
	auto *s = static_cast<ExtendZipSource *>(userdata);
	switch (cmd) {
	case ZIP_SOURCE_SUPPORTS:
		return ZIP_SOURCE_SUPPORTS_READABLE | ZIP_SOURCE_MAKE_COMMAND_BITMASK(ZIP_SOURCE_SUPPORTS);
	case ZIP_SOURCE_OPEN:
		s->read = 0;
		s->progress->Phase(CopyPhase::ZipCompress, s->name, s->size);
		if (!MSCopySafeExisting(s->path, false) || !(s->file = File::OpenCFile(s->path, "rb"))) {
			zip_error_set(&s->error, ZIP_ER_OPEN, errno);
			return -1;
		}
		return 0;
	case ZIP_SOURCE_READ: {
		if (!s->file) {
			zip_error_set(&s->error, ZIP_ER_READ, 0);
			return -1;
		}
		const size_t n = fread(data, 1, (size_t)std::min<zip_uint64_t>(len, 256 * 1024), s->file);
		if (ferror(s->file) || n > s->size - s->read || (n == 0 && s->read != s->size)) {
			zip_error_set(&s->error, ZIP_ER_READ, errno);
			return -1;
		}
		s->read += n;
		s->progress->Bytes(n);
		return n;
	}
	case ZIP_SOURCE_CLOSE: {
		const int rc = s->file ? fclose(s->file) : -1;
		s->file = nullptr;
		if (rc || s->read != s->size) {
			zip_error_set(&s->error, ZIP_ER_READ, errno);
			return -1;
		}
		if (!s->counted) {
			s->progress->EntryDone(false);
			s->progress->RootDone();
			s->counted = true;
		}
		return 0;
	}
	case ZIP_SOURCE_STAT: {
		if (len < sizeof(zip_stat_t))
			return -1;
		auto *st = static_cast<zip_stat_t *>(data);
		zip_stat_init(st);
		st->size = s->size;
		st->valid = ZIP_STAT_SIZE;
		return sizeof(zip_stat_t);
	}
	case ZIP_SOURCE_ERROR:
		return zip_error_to_data(&s->error, data, len);
	case ZIP_SOURCE_FREE:
		delete s;
		return 0;
	default:
		zip_error_set(&s->error, ZIP_ER_OPNOTSUPP, 0);
		return -1;
	}
}
struct ExtendZipDeleter {
	void operator()(zip_t *zip) const { if (zip) zip_discard(zip); }
};
using ExtendZip = std::unique_ptr<zip_t, ExtendZipDeleter>;
struct ExtendZipTemp {
	Path directory;
	Path archive;
	~ExtendZipTemp() {
		if (!archive.empty() && File::Exists(archive))
			File::Delete(archive, true);
		if (!directory.empty())
			File::DeleteDir(directory);
	}
	bool Create(const Path &base) {
		if (base.Type() != PathType::NATIVE || !MSCopySafeExisting(base, true))
			return false;
		std::string pattern = (base / "extend-zip-XXXXXX").ToString();
		std::vector<char> buf(pattern.begin(), pattern.end());
		buf.push_back(0);
		if (!mkdtemp(buf.data()))
			return false;
		directory = Path(std::string(buf.data()));
		archive = directory / "backup.zip";
		return true;
	}
};
static bool ExtendZipReadMarker(zip_t *zip, zip_uint64_t index, uint64_t size, std::string *layout, unsigned *mask) {
	if (size > 64)
		return false;
	zip_file_t *f = zip_fopen_index(zip, index, 0);
	if (!f)
		return false;
	char buf[65]{};
	const auto n = zip_fread(f, buf, sizeof(buf));
	char extra;
	const auto end = n >= 0 ? zip_fread(f, &extra, 1) : -1;
	const int close = zip_fclose(f);
	if (n != (zip_int64_t)size || end != 0 || close != 0)
		return false;
	const std::string value(buf, (size_t)n);
	return ParseBackupMarker(value, "ZIP", layout, mask);
}
static bool ExtendZipPreflight(zip_t *zip, std::string *layout, std::map<std::string, ExtendZipEntry> &items, CopyProgress *progress, unsigned *mask) {
	const auto count = zip_get_num_entries(zip, 0);
	if (count <= 1 || (uint64_t)count > kZipMaxEntries + 1)
		return false;
	bool marker = false;
	uint64_t total = 0;
	for (zip_int64_t i = 0; i < count; ++i) {
		zip_stat_t st;
		zip_stat_init(&st);
		if (zip_stat_index(zip, i, ZIP_FL_ENC_STRICT, &st) != 0 ||
			(st.valid & (ZIP_STAT_NAME | ZIP_STAT_SIZE | ZIP_STAT_ENCRYPTION_METHOD)) != (ZIP_STAT_NAME | ZIP_STAT_SIZE | ZIP_STAT_ENCRYPTION_METHOD) ||
			!st.name || st.encryption_method != ZIP_EM_NONE)
			return false;
		std::string name(st.name);
		if (name.empty() || name.size() > kZipMaxPath)
			return false;
		const bool dir = name.back() == '/';
		zip_uint8_t os = 0;
		zip_uint32_t attrs = 0;
		if (zip_file_get_external_attributes(zip, i, 0, &os, &attrs) != 0)
			return false;
		if (os == ZIP_OPSYS_UNIX) {
			const auto type = (attrs >> 16) & S_IFMT;
			if (type && type != (dir ? S_IFDIR : S_IFREG))
				return false;
		}
		if (name == kEnvironmentBackupMarker) {
			if (marker || !ExtendZipReadMarker(zip, i, st.size, layout, mask))
				return false;
			marker = true;
			continue;
		}
		if (dir) {
			name.pop_back();
			if (st.size != 0)
				return false;
		}
		size_t start = 0;
		int depth = 0;
		for (;;) {
			const size_t slash = name.find('/', start);
			if (++depth > 65 || !IsSafePathComponent(std::string_view(name).substr(start, slash == std::string::npos ? slash : slash - start)))
				return false;
			if (slash == std::string::npos)
				break;
			start = slash + 1;
		}
		if (st.size > kZipMaxBytes - total || !items.emplace(name, ExtendZipEntry{name, Path(), st.size, dir, (zip_uint64_t)i}).second)
			return false;
		total += st.size;
		progress->Heartbeat();
	}
	if (!marker || items.find(*layout) == items.end() || !items.at(*layout).directory)
		return false;
	for (const auto &pair : items) {
		const auto &name = pair.first;
		if (name == *layout)
			continue;
		const std::string prefix = *layout + "/";
		if (name.compare(0, prefix.size(), prefix) != 0)
			return false;
		const auto firstEnd = name.find('/', prefix.size());
		const auto top = name.substr(prefix.size(), firstEnd == std::string::npos ? firstEnd : firstEnd - prefix.size());
		if (top == kEnvironmentBackupBank || (*layout == "DATA" && !EnvironmentRootEntry(top)))
			return false;
		if (*layout == "DATA" && firstEnd == std::string::npos && !pair.second.directory)
			return false;
		const auto parent = items.find(name.substr(0, name.rfind('/')));
		if (parent == items.end() || !parent->second.directory)
			return false;
	}
	return *layout != "DATA" || (items.find("DATA/PSP") != items.end() && items.at("DATA/PSP").directory);
}
static ExtendZip OpenExtendZip(const Path &path) {
	if (!MSCopySafeExisting(path, false))
		return ExtendZip();
	FILE *file = File::OpenCFile(path, "rb");
	if (!file)
		return ExtendZip();
	zip_error_t error;
	zip_error_init(&error);
	zip_source_t *source = zip_source_filep_create(file, 0, -1, &error);
	if (!source) {
		fclose(file);
		zip_error_fini(&error);
		return ExtendZip();
	}
	zip_t *zip = zip_open_from_source(source, ZIP_RDONLY | ZIP_CHECKCONS, &error);
	if (!zip)
		zip_source_free(source);
	zip_error_fini(&error);
	return ExtendZip(zip);
}
static bool ExtendZipExtractFile(zip_t *zip, const ExtendZipEntry &entry, const Path &target, CopyProgress *progress) {
	progress->Phase(CopyPhase::ZipExtract, entry.name, entry.size);
	if (File::Exists(target))
		return false;
	zip_file_t *in = zip_fopen_index(zip, entry.index, 0);
	if (!in)
		return false;
	FILE *out = File::OpenCFile(target, "wb");
	if (!out) {
		zip_fclose(in);
		return false;
	}
	std::vector<char> buf(256 * 1024);
	uint64_t total = 0;
	bool ok = true;
	for (;;) {
		const auto n = zip_fread(in, buf.data(), buf.size());
		if (n < 0 || (uint64_t)n > entry.size - total) {
			ok = false;
			break;
		}
		if (!n)
			break;
		if (fwrite(buf.data(), 1, (size_t)n, out) != (size_t)n) {
			ok = false;
			break;
		}
		total += n;
		progress->Bytes(n);
	}
	// Reading through EOF makes libzip check the CRC; size and close must also match.
	if (zip_fclose(in) != 0)
		ok = false;
	if (fclose(out) != 0)
		ok = false;
	if (!ok || total != entry.size || !MSCopySafeExisting(target, false) || File::GetFileSize(target) != total)
		return false;
	progress->EntryDone(false);
	return true;
}
static EnvironmentBackupResult *RunEnvironmentZip(const Path &root, const Path &backup, const Path &bank, bool restore, const Path &tempBase, CopyProgress *progress, unsigned mask) {
	auto *r = new EnvironmentBackupResult();
	progress->Phase(CopyPhase::Prepare);
	if (!MSCopySafeExisting(root, true) || !MSCopySafeExisting(GetPSPFolderOf(root), true)) {
		r->error = "PSP root unavailable.";
		return r;
	}
	if (!BackupDestinationAllowed(root, bank) || (!File::Exists(bank) && !File::CreateDir(bank)) || !MSCopySafeExisting(bank, true)) {
		r->error = "Backup bank unavailable.";
		return r;
	}
	std::vector<File::FileInfo> existing;
	if (!File::GetFilesInDir(bank, &existing, nullptr, File::GETFILES_GETHIDDEN)) {
		r->error = "Cannot list backup bank.";
		return r;
	}
	if (restore) {
		if (!MSCopySafeExisting(backup, false)) {
			r->error = "Invalid ZIP selection.";
			return r;
		}
		auto zip = OpenExtendZip(backup);
		std::string layout;
		std::map<std::string, ExtendZipEntry> items;
		progress->Phase(CopyPhase::Listing, backup.GetFilename());
		if (!zip || !ExtendZipPreflight(zip.get(), &layout, items, progress, &mask)) {
			r->error = "Invalid, unsupported or unsafe Extend ZIP (no files extracted).";
			return r;
		}
		r->mask = mask;
		r->archiveBytes = File::GetFileSize(backup);
		r->archiveSizeKnown = r->archiveBytes > 0;
		Path container;
		for (int i = 1; i <= 9999; ++i) {
			const std::string name = StringFromFormat("restore-%04d", i);
			if (!TransferNameExists(bank, name, existing)) {
				container = bank / name;
				break;
			}
		}
		if (container.empty() || !File::CreateDir(container) || !MSCopySafeExisting(container, true)) {
			r->error = "Cannot allocate restore directory.";
			return r;
		}
		r->output = container / layout;
		progress->RootTotal((int)items.size());
		std::map<std::string, Path> dirs;
		for (const auto &pair : items) {
			const auto &entry = pair.second;
			const auto slash = entry.name.rfind('/');
			const Path parent = slash == std::string::npos ? container : dirs.at(entry.name.substr(0, slash));
			const Path target = parent / entry.name.substr(slash == std::string::npos ? 0 : slash + 1);
			if (entry.directory) {
				progress->Phase(CopyPhase::Directory, entry.name);
				if (File::Exists(target) || !File::CreateDir(target) || !MSCopySafeExisting(target, true)) {
					r->error = "Cannot create directory: " + entry.name;
					return r;
				}
				dirs.emplace(entry.name, target);
				progress->EntryDone(true);
			} else {
				if (!ExtendZipExtractFile(zip.get(), entry, target, progress)) {
					r->error = "Extraction or CRC/size verification failed: " + entry.name;
					return r;
				}
				r->dataBytes += entry.size;  // Verified extracted payload only.
			}
			progress->RootDone();
		}
		progress->Phase(CopyPhase::Finalize, kEnvironmentBackupMarker);
		const std::string marker = BackupMarker("RESTORE", layout, mask);
		const Path complete = container / kEnvironmentBackupMarker;
		std::string readBack;
		if (File::Exists(complete) || !File::WriteDataToFile(false, marker.data(), marker.size(), complete) ||
			!File::ReadBinaryFileToString(complete, &readBack) || readBack != marker)
			r->error = "Cannot write restore completion marker.";
		return r;
	}
	const std::string layout = GetPSPFolderOf(root) == root ? "PSP" : "DATA";
	r->mask = mask;
	const std::string marker = BackupMarker("ZIP", layout, mask);
	std::vector<ExtendZipEntry> items{{layout, root, 0, true, 0}};
	uint64_t total = 0;
	if (!ExtendZipCollect(root, layout, true, layout == "DATA", 0, items, total, progress, BackupRootNode(layout), mask) ||
		(layout == "DATA" && std::none_of(items.begin(), items.end(), [](const ExtendZipEntry &e) { return e.name == "DATA/PSP" && e.directory; }))) {
		r->error = "Cannot enumerate complete managed tree, or ZIP safety limit exceeded.";
		return r;
	}
	std::string name;
	for (int i = 1; i <= 9999; ++i) {
		const auto candidate = StringFromFormat("backup-%04d.zip", i);
		if (!TransferNameExists(bank, candidate, existing)) {
			name = candidate;
			break;
		}
	}
	ExtendZipTemp temp;
	if (name.empty() || !temp.Create(tempBase)) {
		r->error = "Cannot allocate native temporary ZIP directory or backup number.";
		return r;
	}
	int error = 0;
	ExtendZip zip(zip_open(temp.archive.c_str(), ZIP_CREATE | ZIP_EXCL, &error));
	if (!zip) {
		r->error = "Cannot create ZIP.";
		return r;
	}
	progress->RootTotal((int)items.size());
	for (const auto &entry : items) {
		if (entry.directory) {
			if (zip_dir_add(zip.get(), (entry.name + "/").c_str(), ZIP_FL_ENC_UTF_8) < 0) {
				r->error = "Cannot add ZIP directory: " + entry.name;
				return r;
			}
			progress->EntryDone(true);
			progress->RootDone();
		} else {
			auto *ctx = new ExtendZipSource(entry, progress);
			auto *source = zip_source_function(zip.get(), ExtendZipSourceCallback, ctx);
			if (!source) {
				delete ctx;
				r->error = "Cannot create ZIP file source.";
				return r;
			}
			const auto idx = zip_file_add(zip.get(), entry.name.c_str(), source, ZIP_FL_ENC_UTF_8);
			if (idx < 0) {
				zip_source_free(source);
				r->error = "Cannot add ZIP file: " + entry.name;
				return r;
			}
			const auto dot = entry.name.rfind('.');
			const auto ext = dot == std::string::npos ? std::string() : entry.name.substr(dot);
			const bool stored = ext == ".iso" || ext == ".cso" || ext == ".chd" || ext == ".zip" || ext == ".ISO" || ext == ".CSO" || ext == ".CHD";
			if (zip_set_file_compression(zip.get(), idx, stored ? ZIP_CM_STORE : ZIP_CM_DEFLATE, stored ? 0 : 3) != 0) {
				r->error = "Cannot set ZIP compression.";
				return r;
			}
		}
	}
	// Marker storage was declared before zip, so it survives all error paths.
	auto *markerSource = zip_source_buffer(zip.get(), marker.data(), marker.size(), 0);
	if (!markerSource) {
		r->error = "Cannot create ZIP marker.";
		return r;
	}
	if (zip_file_add(zip.get(), kEnvironmentBackupMarker, markerSource, ZIP_FL_ENC_UTF_8) < 0) {
		zip_source_free(markerSource);
		r->error = "Cannot add ZIP marker.";
		return r;
	}
	progress->Phase(CopyPhase::Finalize, name);
	if (zip_close(zip.get()) != 0) {
		r->error = std::string("ZIP write failed: ") + zip_strerror(zip.get());
		return r;
	}
	zip.release();  // zip_close has freed it.
	// Check structure and all declared names before publishing.
	{
		auto check = OpenExtendZip(temp.archive);
		std::string checkedLayout;
		unsigned checkedMask = kBackupAll;
		std::map<std::string, ExtendZipEntry> checked;
		progress->Phase(CopyPhase::Listing, name);
		if (!check || !ExtendZipPreflight(check.get(), &checkedLayout, checked, progress, &checkedMask) ||
			checkedLayout != layout || checkedMask != mask || checked.size() != items.size()) {
			r->error = "Generated ZIP validation failed.";
			return r;
		}
		for (const auto &entry : items) {
			const auto it = checked.find(entry.name);
			if (it == checked.end() || it->second.directory != entry.directory ||
				(!entry.directory && it->second.size != entry.size)) {
				r->error = "Generated ZIP manifest mismatch.";
				return r;
			}
		}
	}
	int serial = 0;
	const Path stage = TransferStage(bank, existing, serial);
	const uint64_t archiveSize = File::GetFileSize(temp.archive);
	if (stage.empty() || !archiveSize || !MSCopyFile(temp.archive, stage, archiveSize, progress, name)) {
		r->error = "Cannot copy ZIP to backup bank.";
		return r;
	}
	progress->Phase(CopyPhase::Compare, name);
	if (!TransferEqualFile(temp.archive, stage, progress, archiveSize)) {
		r->error = "ZIP copy verification failed.";
		return r;
	}
	progress->Phase(CopyPhase::ZipPublish, name);
	const Path finalPath = bank / name;
	std::vector<File::FileInfo> current;
	if (!File::GetFilesInDir(bank, &current, nullptr, File::GETFILES_GETHIDDEN) ||
		TransferNameExists(bank, name, current) || !File::Rename(stage, finalPath) ||
		!MSCopySafeExisting(finalPath, false) || File::GetFileSize(finalPath) != archiveSize) {
		r->error = "Cannot publish ZIP backup.";
		return r;
	}
	r->output = finalPath;
	r->dataBytes = total;
	r->archiveBytes = archiveSize;
	r->archiveSizeKnown = true;  // Final file size was verified above.
	return r;
}
class EnvironmentBackupPopup : public UI::PopupScreen {
public:
	EnvironmentBackupPopup(const Path &root, const Path &backup, const Path &bank, bool restore, bool zip = false)
		: UI::PopupScreen(T(I18NCat::SYSTEM, zip ? (restore ? "ExperimentalZipRestore" : "ExperimentalZipBackup") : (restore ? "ExperimentalEnvironmentRestore" : "ExperimentalEnvironmentBackup")), T(I18NCat::DIALOG, "OK")),
		  root_(root), backup_(backup), bank_(bank), restore_(restore), zip_(zip) { selected_.fill(true); }
	const char *tag() const override { return "ExtendEnvironmentBackup"; }
	~EnvironmentBackupPopup() override {
		if (task_) {
			delete task_->BlockUntilReady();
			delete task_;
		}
	}
	void CreatePopupContents(UI::ViewGroup *parent) override {
		using namespace UI;
		auto sy = GetI18NCategory(I18NCat::SYSTEM);
		progressText_ = nullptr;
		// Only the compact actions stay outside the scroll area. Long localized
		// hints must never consume the space reserved for category selection.
		if (!restore_ && !task_ && !finished_) {
			auto *actions = parent->Add(new LinearLayout(ORIENT_HORIZONTAL, new LinearLayoutParams(FILL_PARENT, WRAP_CONTENT)));
			actions->Add(new Choice(sy->T("ExperimentalMSCopySelectAll", "Select all"), new LinearLayoutParams(1.0f)))->OnClick.Add([this](UI::EventParams &) {
				selected_.fill(true);
			});
			actions->Add(new Choice(sy->T("ExperimentalBackupNoISO", "Exclude all ISO"), new LinearLayoutParams(1.0f)))->OnClick.Add([this](UI::EventParams &) {
				selected_[BackupSharedISO] = selected_[BackupUserISO] = selected_[BackupMSISO] = false;
			});
		}
		auto *scroll = parent->Add(new ScrollView(ORIENT_VERTICAL, new LinearLayoutParams(FILL_PARENT, WRAP_CONTENT, 1.0f)));
		auto *content = scroll->Add(new LinearLayout(ORIENT_VERTICAL));
		if (task_) {
			content->Add(new TextView(sy->T("ExperimentalBackupRunning", "Copying files. Keep the app open."), ALIGN_LEFT | FLAG_WRAP_TEXT, true));
			progressText_ = content->Add(new TextView(EnvironmentProgressText(progress_->Read(), false, zip_), ALIGN_LEFT | FLAG_WRAP_TEXT, true));
		} else if (finished_) {
			content->Add(new TextView(status_, ALIGN_LEFT | FLAG_WRAP_TEXT, false));
		} else {
			if (!restore_) {
				for (int i = 0; i < BackupCategoryCount; ++i)
					content->Add(new CheckBox(&selected_[i], sy->T(kBackupKeys[i], kBackupLabels[i])));
				content->Add(new TextView(sy->T("ExperimentalBackupSelectHint", "Choose categories for all users and slots. Settings and other managed data are always included."), ALIGN_LEFT | FLAG_WRAP_TEXT, false));
				content->Add(new TextView(sy->T("ExperimentalPartialBackupHint", "Excluded data is not restored. Boot and combo compatibility is not guaranteed for partial backups."), ALIGN_LEFT | FLAG_WRAP_TEXT, true));
			}
			content->Add(new TextView(sy->T(zip_ ? (restore_ ? "ExperimentalZipRestoreHint" : "ExperimentalZipBackupHint") : (restore_ ? "ExperimentalRestoreHint" : "ExperimentalBackupHint")), ALIGN_LEFT | FLAG_WRAP_TEXT, false));
			content->Add(new TextView(std::string(sy->T("ExperimentalBackupDestination", "Destination folder")) + ": " + bank_.ToVisualString(), ALIGN_LEFT | FLAG_WRAP_TEXT, false));
			if (restore_) {
				content->Add(new TextView(backup_.ToVisualString(), ALIGN_LEFT | FLAG_WRAP_TEXT, false));
				content->Add(new TextView(sy->T("ExperimentalPartialRestoreHint", "Partial backups restore only included data. Check missing data before switching."), ALIGN_LEFT | FLAG_WRAP_TEXT, false));
			}
			parent->Add(new Choice(sy->T("ExperimentalBackupStart", "Start")))->OnClick.Add([this](UI::EventParams &) {
				if (task_ || finished_ || PSP_IsInited() || GetExperimentalUserPath(1) != root_)
					return;
				if (!restore_ && !g_Config.Save("Extend environment backup")) {
					status_ = "Cannot save current settings; backup not started.";
					finished_ = true;
					RecreateViews();
					return;
				}
				if (!restore_)
					SaveState::WaitForWorker();
				unsigned mask = 0;
				for (int i = 0; i < BackupCategoryCount; ++i)
					if (selected_[i])
						mask |= 1u << i;
				progress_ = std::make_shared<CopyProgress>();
				task_ = Promise<EnvironmentBackupResult *>::Spawn(&g_threadManager,
					[root = root_, backup = backup_, bank = bank_, restore = restore_, zip = zip_, tempBase = g_Config.internalDataDirectory, progress = progress_, mask]() {
						return zip ? RunEnvironmentZip(root, backup, bank, restore, tempBase, progress.get(), mask) : RunEnvironmentBackup(root, backup, bank, restore, progress.get(), mask);
					},
					TaskType::IO_BLOCKING, TaskPriority::NORMAL);
				RecreateViews();
			});
		}
	}
protected:
	bool FillVertical() const override { return true; }
	bool CanComplete(DialogResult) override { return task_ == nullptr; }
	void update() override {
		UI::PopupScreen::update();
		if (!task_)
			return;
		auto *result = task_->Poll();
		if (!result) {
			const auto now = CopyClock::now();
			if (progressText_ && now - lastRefresh_ >= std::chrono::milliseconds(500)) {
				progressText_->SetText(EnvironmentProgressText(progress_->Read(), false, zip_));
				lastRefresh_ = now;
			}
			return;
		}
		auto sy = GetI18NCategory(I18NCat::SYSTEM);
		status_ = std::string(sy->T(result->error.empty() ? (restore_ ? "ExperimentalRestoreDone" : "ExperimentalBackupDone") : "ExperimentalBackupFailed"));
		if (result->error.empty() && result->mask != kBackupAll) {
			status_ += "\n" + std::string(sy->T("ExperimentalPartialBackup", "Partial backup: excluded categories"));
			for (int i = 0; i < BackupCategoryCount; ++i)
				if (!(result->mask & (1u << i)))
					status_ += "\n- " + std::string(sy->T(kBackupKeys[i], kBackupLabels[i]));
		}
		const auto finalProgress = progress_->Read();
		if (zip_) {
			if (result->error.empty()) {
				status_ += "\n" + std::string(sy->T(restore_ ? "ExperimentalZipRestoredSize" : "ExperimentalZipOriginalSize",
					restore_ ? "Extracted data size" : "Uncompressed data size")) + ": " + CopySize(result->dataBytes);
				status_ += "\n" + std::string(sy->T("ExperimentalZipArchiveSize", "ZIP file size")) + ": ";
				if (result->archiveSizeKnown) {
					status_ += CopySize(result->archiveBytes);
					if (result->dataBytes > 0) {
						const double ratio = 100.0 * (double)result->archiveBytes / (double)result->dataBytes;
						status_ += "\n" + std::string(sy->T("ExperimentalZipSizeRatio", "ZIP / original size")) + StringFromFormat(": %.2f%%", ratio);
						status_ += "\n" + std::string(sy->T("ExperimentalZipSavings", "Space saved (negative = larger)")) + StringFromFormat(": %.2f%%", 100.0 - ratio);
					}
				} else {
					status_ += sy->T("ExperimentalZipUnknownSize", "Unavailable");
				}
			}
			status_ += "\n" + std::string(sy->T("ExperimentalZipBytes")) + ": " + CopySize(finalProgress.written);
		} else {
			status_ += "\n" + std::string(sy->T("ExperimentalBackupVerifiedFiles")) + StringFromFormat(": %llu", (unsigned long long)finalProgress.files);
			status_ += " / " + std::string(sy->T("ExperimentalBackupWritten")) + ": " + CopySize(finalProgress.written);
		}
		if (!result->error.empty())
			status_ += "\n" + result->error;
		if (!result->output.empty())
			status_ += "\n" + result->output.ToVisualString();
		delete result;
		delete task_;
		task_ = nullptr;
		finished_ = true;
		RecreateViews();
	}
private:
	Path root_;
	Path backup_;
	Path bank_;
	bool restore_;
	bool zip_;
	std::array<bool, BackupCategoryCount> selected_{};
	bool finished_ = false;
	Promise<EnvironmentBackupResult *> *task_ = nullptr;
	std::shared_ptr<CopyProgress> progress_;
	UI::TextView *progressText_ = nullptr;
	CopyClock::time_point lastRefresh_{};
	std::string status_;
};
#endif
}  // namespace

void FirmwareScreen::ChooseEnvironmentBackup(bool restore, bool zip) {
#if defined(__ANDROID__)
	if (restartPending_ || PSP_IsInited() || scan_ || !ExperimentalUsersAvailable())
		return;
	const Path root = GetExperimentalUserPath(1);
	if (root.empty() || !MSCopySafeExisting(root, true))
		return;
	if (!restore) {
		ChooseEnvironmentBackupDestination(root, Path(), false, zip);
		return;
	}
	auto sy = GetI18NCategory(I18NCat::SYSTEM);
	const Path bank = root / kEnvironmentBackupBank;
	std::vector<File::FileInfo> entries;
	std::vector<Path> backups;
	std::vector<std::string> labels;
	if (MSCopySafeExisting(bank, true) && File::GetFilesInDir(bank, &entries, nullptr, File::GETFILES_GETHIDDEN)) {
		std::sort(entries.begin(), entries.end(), [](const File::FileInfo &a, const File::FileInfo &b) { return a.name > b.name; });
		for (const auto &entry : entries) {
			if (zip ? (entry.isDirectory || !ExtendZipName(entry.name)) : (!entry.isDirectory || !EnvironmentBackupName(entry.name)))
				continue;
			const Path backup = bank / entry.name;
			std::string layout;
			unsigned mask = kBackupAll;
			if (zip ? MSCopySafeExisting(backup, false) : ReadEnvironmentBackup(backup, &layout, &mask)) {
				backups.push_back(backup);
				labels.push_back(entry.name + (mask != kBackupAll ? " - " + std::string(sy->T("ExperimentalPartialLabel", "Partial")) : ""));
			}
		}
	}
	// Always offer the system picker, even if the legacy bank is empty.
	labels.insert(labels.begin(), std::string(sy->T(zip ? "ExperimentalBrowseBackupZIP" : "ExperimentalBrowseBackupFolder", zip ? "Browse for ZIP file" : "Browse for backup folder")));
	ShowExperimentalChoice(screenManager(), sy->T(zip ? "ExperimentalZipRestore" : "ExperimentalEnvironmentRestore"), labels, -1,
		[this, root, backups, zip](int index) {
			if (restartPending_ || PSP_IsInited() || scan_ || GetExperimentalUserPath(1) != root || index < 0 || index > (int)backups.size())
				return;
			if (index != 0) {
				ChooseEnvironmentBackupDestination(root, backups[index - 1], true, zip);
				return;
			}
			auto sy = GetI18NCategory(I18NCat::SYSTEM);
			auto picked = [this, root, zip](std::string_view value, int) {
				if (restartPending_ || PSP_IsInited() || scan_ || GetExperimentalUserPath(1) != root)
					return;
				const Path source(value);
				std::string layout;
				unsigned mask = kBackupAll;
				if (source.empty() || (zip ? !MSCopySafeExisting(source, false) : !ReadEnvironmentBackup(source, &layout, &mask))) {
					g_OSD.Show(OSDType::MESSAGE_ERROR, T(I18NCat::SYSTEM, "ExperimentalInvalidExternalBackup", "Invalid or incomplete Extend backup."), 5.0f);
					return;
				}
				ChooseEnvironmentBackupDestination(root, source, true, zip);
			};
			if (zip)
				System_BrowseForFile(GetRequesterToken(), sy->T("ExperimentalBrowseBackupZIP", "Browse for ZIP file"), BrowseFileType::ZIP, picked);
			else
				System_BrowseForFolder(GetRequesterToken(), sy->T("ExperimentalBrowseBackupFolder", "Browse for backup folder"), root, picked);
		});
#else
	(void)restore;
	(void)zip;
#endif
}

void FirmwareScreen::ChooseEnvironmentBackupDestination(const Path &root, const Path &backup, bool restore, bool zip) {
#if defined(__ANDROID__)
	auto sy = GetI18NCategory(I18NCat::SYSTEM);
	const std::vector<std::string> labels{
		std::string(sy->T("ExperimentalDefaultBackupDestination", "Default EXTEND-BACKUPS folder")),
		std::string(sy->T("ExperimentalBrowseBackupDestination", "Choose another destination folder"))};
	ShowExperimentalChoice(screenManager(), sy->T("ExperimentalBackupDestination", "Destination folder"), labels, -1,
		[this, root, backup, restore, zip](int index) {
			if (restartPending_ || PSP_IsInited() || scan_ || GetExperimentalUserPath(1) != root)
				return;
			if (index == 0) {
				screenManager()->push(new EnvironmentBackupPopup(root, backup, root / kEnvironmentBackupBank, restore, zip));
			} else if (index == 1) {
				auto sy = GetI18NCategory(I18NCat::SYSTEM);
				System_BrowseForFolder(GetRequesterToken(), sy->T("ExperimentalBrowseBackupDestination", "Choose another destination folder"), root,
					[this, root, backup, restore, zip](std::string_view value, int) {
						if (restartPending_ || PSP_IsInited() || scan_ || GetExperimentalUserPath(1) != root)
							return;
						const Path bank(value);
						if (!BackupDestinationAllowed(root, bank)) {
							g_OSD.Show(OSDType::MESSAGE_ERROR, T(I18NCat::SYSTEM, "ExperimentalUnsafeBackupDestination", "Choose a writable local folder outside managed PSP data."), 5.0f);
							return;
						}
						screenManager()->push(new EnvironmentBackupPopup(root, backup, bank, restore, zip));
					});
			}
		});
#else
	(void)root;
	(void)backup;
	(void)restore;
	(void)zip;
#endif
}

void FirmwareScreen::ChooseMemstickCopy(bool move) {
	if (restartPending_ || PSP_IsInited() || scan_ || !ExperimentalUsersAvailable())
		return;
	auto sy = GetI18NCategory(I18NCat::SYSTEM);
	std::vector<int> slots;
	std::vector<std::string> labels;
	for (int id : ListExperimentalSlots(ExperimentalSlotKind::Memstick)) {
		if (!File::IsDirectory(GetExperimentalMemstickSlotPath(id)))
			continue;
		slots.push_back(id);
		labels.push_back(StringFromFormat("%03d - %s", id, GetExperimentalSlotName(ExperimentalSlotKind::Memstick, id).c_str()));
	}
	if (slots.size() < 2) {
		g_OSD.Show(OSDType::MESSAGE_INFO, sy->T("ExperimentalMSCopyNeedSlots", "Create at least two Memory Stick slots first"), 4.0f);
		return;
	}
	const int user = GetExperimentalUser();
	const Path base = GetExperimentalMemstickBase();
	ShowExperimentalChoice(screenManager(), sy->T("ExperimentalMSCopySource", "Select source Memory Stick"), labels, -1,
		[this, slots, labels, user, base, move](int index) {
		if (restartPending_ || PSP_IsInited() || GetExperimentalUser() != user || GetExperimentalMemstickBase() != base ||
			index < 0 || index >= (int)slots.size())
			return;
		const int source = slots[index];
		std::vector<int> targets = slots;
		std::vector<std::string> targetLabels = labels;
		targets.erase(targets.begin() + index);
		targetLabels.erase(targetLabels.begin() + index);
		ShowExperimentalChoice(screenManager(), T(I18NCat::SYSTEM, "ExperimentalMSCopyTarget"), targetLabels, -1,
			[this, targets, source, user, base, move](int targetIndex) {
			if (restartPending_ || PSP_IsInited() || GetExperimentalUser() != user || GetExperimentalMemstickBase() != base ||
				targetIndex < 0 || targetIndex >= (int)targets.size())
				return;
			const int target = targets[targetIndex];
			std::vector<std::string> categories = {
				"PSP/GAME - " + std::string(T(I18NCat::SYSTEM, "ExperimentalMSCopyHomebrew")),
				"PSP/SAVEDATA - " + std::string(T(I18NCat::SYSTEM, "ExperimentalMSCopySavedata")),
				"ISO",
			};
			if (!move)
				categories.push_back("PPSSPP_STATE - " + std::string(T(I18NCat::SYSTEM, "ExperimentalStateCopy")));
			ShowExperimentalChoice(screenManager(), T(I18NCat::SYSTEM, "ExperimentalMSCopyCategory"), categories, -1,
				[this, source, target, user, base, move](int category) {
				if (restartPending_ || PSP_IsInited() || GetExperimentalUser() != user || GetExperimentalMemstickBase() != base ||
					category < 0 || category > (move ? 2 : 3))
					return;
				screenManager()->push(new MSCopyPopup(GetExperimentalMemstickSlotPath(source),
					GetExperimentalMemstickSlotPath(target), source, target, static_cast<MSCopyKind>(category), move));
			});
		});
	});
}

void FirmwareScreen::ChooseISOTransfer(bool move) {
	if (restartPending_ || PSP_IsInited() || scan_ || !ExperimentalUsersAvailable())
		return;
	auto sy = GetI18NCategory(I18NCat::SYSTEM);
	std::vector<Path> paths;
	std::vector<std::string> labels;
	auto add = [&](const Path &path, std::string label) {
		if (!path.empty() && MSCopySafeExisting(path, true) && std::find(paths.begin(), paths.end(), path) == paths.end()) {
			paths.push_back(path);
			labels.push_back(std::move(label));
		}
	};
	add(GetExperimentalISOPath(ExperimentalISOFolder::Shared), std::string(sy->T("ExperimentalISOShared", "Shared ISO")));
	add(GetExperimentalISOPath(ExperimentalISOFolder::User), std::string(sy->T("ExperimentalISOUser", "User ISO")));
	for (int id : ListExperimentalSlots(ExperimentalSlotKind::Memstick))
		add(GetExperimentalMemstickSlotPath(id) / "ISO", StringFromFormat("MS %03d - %s", id, GetExperimentalSlotName(ExperimentalSlotKind::Memstick, id).c_str()));
	if (paths.size() < 2) {
		g_OSD.Show(OSDType::MESSAGE_INFO, sy->T("ExperimentalISONeedFolders", "Create at least two ISO folders first"), 4.0f);
		return;
	}
	const int user = GetExperimentalUser();
	const Path base = GetExperimentalMemstickBase();
	ShowExperimentalChoice(screenManager(), sy->T("ExperimentalISOSource", "Choose source ISO library"), labels, -1,
		[this, paths, labels, user, base, move](int source) {
			if (restartPending_ || PSP_IsInited() || scan_ || user != GetExperimentalUser() || base != GetExperimentalMemstickBase() ||
				source < 0 || source >= (int)paths.size())
				return;
			std::vector<Path> targets = paths;
			std::vector<std::string> names = labels;
			targets.erase(targets.begin() + source);
			names.erase(names.begin() + source);
			ShowExperimentalChoice(screenManager(), T(I18NCat::SYSTEM, "ExperimentalISOTarget"), names, -1,
				[this, targets, names, sourcePath = paths[source], sourceName = labels[source], user, base, move](int target) {
					if (restartPending_ || PSP_IsInited() || scan_ || user != GetExperimentalUser() || base != GetExperimentalMemstickBase() ||
						target < 0 || target >= (int)targets.size())
						return;
					screenManager()->push(new MSCopyPopup(sourcePath, targets[target], 0, 0, MSCopyKind::ISO, move, true, sourceName + " -> " + names[target]));
				});
		});
}

void FirmwareScreen::SwitchMemstickSlot(int slot) {
	if (restartPending_ || PSP_IsInited() || scan_ || slot == GetExperimentalMemstickSlot())
		return;
	auto sy = GetI18NCategory(I18NCat::SYSTEM);
	auto di = GetI18NCategory(I18NCat::DIALOG);
	screenManager()->push(new UI::MessagePopupScreen(sy->T("ExperimentalMemstickSlots", "Memory Stick users"),
		sy->T("ExperimentalRestartUser", "Switch Memory Stick user? The app will restart. Existing data will not be moved."),
		di->T("OK"), di->T("Cancel"), [this, slot](bool yes) {
		if (!yes || restartPending_ || PSP_IsInited() || scan_)
			return;
		std::string error;
		if (!g_Config.Save("Experimental Memory Stick user switch")) {
			g_OSD.Show(OSDType::MESSAGE_ERROR, "Couldn't save current user settings", 5.0f);
			return;
		}
		if (!ScheduleExperimentalMemstickSlot(slot, &error)) {
			g_OSD.Show(OSDType::MESSAGE_ERROR, "Memory Stick switch failed", error);
			return;
		}
		restartPending_ = true;
		System_RestartApp("");
	}));
}

void FirmwareScreen::ChooseCombo() {
	if (restartPending_ || PSP_IsInited() || scan_)
		return;
	auto sy = GetI18NCategory(I18NCat::SYSTEM);
	const auto combos = ListExperimentalCombos();
	if (combos.empty()) {
		g_OSD.Show(OSDType::MESSAGE_INFO, sy->T("ExperimentalNoCombos", "No saved combos"), 4.0f);
		return;
	}
	std::vector<std::string> labels;
	int selected = -1;
	for (const auto &combo : combos) {
		if (combo.id == GetExperimentalActiveCombo())
			selected = (int)labels.size();
		labels.push_back(StringFromFormat("%03d - %s [N:%03d / MS:%03d]", combo.id, combo.name.c_str(), combo.nand, combo.memstick));
	}
	screenManager()->push(new UI::ListPopupScreen(sy->T("ExperimentalChooseCombo", "Select combo (restart)"), labels, selected, [this, combos](int index) {
		if (index >= 0 && index < (int)combos.size())
			ActivateCombo(combos[index].id);
	}));
}

void FirmwareScreen::ActivateCombo(int id) {
	if (restartPending_ || PSP_IsInited() || scan_)
		return;
	if (!g_Config.Save("Experimental combo switch")) {
		g_OSD.Show(OSDType::MESSAGE_ERROR, "Couldn't save current user settings", 5.0f);
		return;
	}
	std::string error;
	if (!ScheduleExperimentalCombo(id, &error)) {
		g_OSD.Show(OSDType::MESSAGE_ERROR, "Combo switch failed", error);
		return;
	}
	restartPending_ = true;
	System_RestartApp("");
}

void FirmwareScreen::EditCombo(bool renameOnly) {
	if (restartPending_ || PSP_IsInited() || scan_)
		return;
	auto sy = GetI18NCategory(I18NCat::SYSTEM);
	const int limit = GetExperimentalSlotLimits().combo;
	int initialId = GetExperimentalActiveCombo();
	if (!renameOnly) {
		initialId = 1;
		for (const auto &combo : ListExperimentalCombos()) {
			if (combo.id == initialId)
				++initialId;
			else if (combo.id > initialId)
				break;
		}
		if (initialId > limit) {
			g_OSD.Show(OSDType::MESSAGE_INFO, sy->T("ExperimentalComboFull", "No free combo numbers within the limit. Select an existing combo to replace, or increase the limit."), 5.0f);
			// At capacity, only existing combos are valid replacement targets.
			const auto combos = ListExperimentalCombos();
			std::vector<std::string> labels;
			for (const auto &combo : combos)
				labels.push_back(StringFromFormat("%03d - %s [N:%03d / MS:%03d]%s", combo.id, combo.name.c_str(), combo.nand, combo.memstick, combo.id > limit ? " *" : ""));
			if (labels.empty())
				return;
			ShowExperimentalChoice(screenManager(), sy->T("ExperimentalComboReplaceSelect", "Choose existing combo to replace"), labels, -1,
				[this, combos](int index) {
					if (index >= 0 && index < (int)combos.size())
						EditComboNumber(combos[index].id, false, true);
				});
			return;
		}
	}
	System_InputBoxGetString(GetRequesterToken(), sy->T("ExperimentalComboNumber", "Combo number (001-999)"),
		StringFromFormat("%03d", initialId > 0 ? initialId : 1), false, [this, renameOnly](std::string_view value, int) {
			if (restartPending_ || PSP_IsInited() || scan_)
				return;
			auto sy = GetI18NCategory(I18NCat::SYSTEM);
			const int id = ParseExperimentalSlot(value);
			if (!id) {
				g_OSD.Show(OSDType::MESSAGE_ERROR, sy->T("ExperimentalComboInvalidNumber", "Enter a number from 1 to 999"), 4.0f);
				return;
			}
			EditComboNumber(id, renameOnly, false);
		});
}

void FirmwareScreen::EditComboNumber(int id, bool renameOnly, bool requireExisting) {
	if (restartPending_ || PSP_IsInited() || scan_)
		return;
	auto sy = GetI18NCategory(I18NCat::SYSTEM);
	ExperimentalCombo combo;
	const bool exists = ReadExperimentalCombo(id, &combo);
	if ((renameOnly || requireExisting) && !exists) {
		g_OSD.Show(OSDType::MESSAGE_ERROR, sy->T("ExperimentalComboNotFound", "Combo not found"), 4.0f);
		return;
	}
	if (!exists && id > GetExperimentalSlotLimits().combo) {
		g_OSD.Show(OSDType::MESSAGE_ERROR, sy->T("ExperimentalComboOverLimit", "New combo exceeds the configured limit. Increase the limit first."), 5.0f);
		return;
	}
	combo.id = id;
	if (!renameOnly) {
		combo.nand = GetExperimentalNandSlot();
		combo.memstick = GetExperimentalMemstickSlot();
	}
	System_InputBoxGetString(GetRequesterToken(), sy->T("ExperimentalComboNameInput", "Combo name"), combo.name, false,
		[this, combo, exists, renameOnly](std::string_view name, int) mutable {
			if (restartPending_ || PSP_IsInited() || scan_)
				return;
			auto sy = GetI18NCategory(I18NCat::SYSTEM);
			auto di = GetI18NCategory(I18NCat::DIALOG);
			combo.name = std::string(name);
			if (name.empty() || name.size() > 180 || name.find_first_of("\r\n") != std::string_view::npos) {
				g_OSD.Show(OSDType::MESSAGE_ERROR, sy->T("ExperimentalComboInvalidName", "Invalid combo name (1-180 UTF-8 bytes)"), 4.0f);
				return;
			}
			auto save = [this, combo]() {
				if (restartPending_ || PSP_IsInited() || scan_)
					return;
				std::string error;
				if (!SaveExperimentalCombo(combo, &error))
					g_OSD.Show(OSDType::MESSAGE_ERROR, "Combo save failed", error);
				else
					RecreateViews();
			};
			if (exists && !renameOnly) {
				screenManager()->push(new UI::MessagePopupScreen(sy->T("ExperimentalCombos", "Combo profiles"),
					sy->T("ExperimentalReplaceCombo", "Replace this combo's saved pair? Slot data will not be changed."),
					di->T("OK"), di->T("Cancel"), [save](bool yes) { if (yes) save(); }));
			} else {
				save();
			}
		});
}

void FirmwareScreen::RemoveCombo() {
	if (restartPending_ || PSP_IsInited() || scan_)
		return;
	auto sy = GetI18NCategory(I18NCat::SYSTEM);
	System_InputBoxGetString(GetRequesterToken(), sy->T("ExperimentalDeleteCombo", "Delete combo"), "", false,
		[this](std::string_view value, int) {
		const int id = ParseExperimentalSlot(value);
		ExperimentalCombo combo;
		if (!ReadExperimentalCombo(id, &combo)) {
			g_OSD.Show(OSDType::MESSAGE_ERROR, "Combo not found", 4.0f);
			return;
		}
		auto sy = GetI18NCategory(I18NCat::SYSTEM);
		auto di = GetI18NCategory(I18NCat::DIALOG);
		const std::string message = combo.name + "\n" + std::string(sy->T("ExperimentalDeleteComboConfirm", "Delete only this combo? NAND and Memory Stick data will be kept."));
		screenManager()->push(new UI::MessagePopupScreen(sy->T("ExperimentalDeleteCombo", "Delete combo"), message,
			di->T("Delete"), di->T("Cancel"), [this, id](bool yes) {
			if (!yes || restartPending_ || PSP_IsInited() || scan_)
				return;
			std::string error;
			if (!DeleteExperimentalCombo(id, &error))
				g_OSD.Show(OSDType::MESSAGE_ERROR, "Combo delete failed", error);
			RecreateViews();
		}));
	});
}

void FirmwareScreen::LaunchVSH() {
	System_PostUIMessage(UIMessage::REQUEST_GAME_BOOT, (nandRoot_ / "flash0/vsh/module/vshmain.prx").ToString());
}

void FirmwareScreen::BrowseForUpdater() {
	auto iz = GetI18NCategory(I18NCat::INSTALLZIP);
	System_BrowseForFile(GetRequesterToken(), iz->T("Install PSP firmware update"), BrowseFileType::BOOTABLE,
		[this](std::string_view value, int) {
		const Path path(value);
		std::shared_ptr<GameInfo> info = g_gameInfoCache->GetInfo(nullptr, path, GameInfoFlags::PARAM_SFO, nullptr, GameInfoFlags::EMPTY, TaskPriority::HIGH);
		info->WaitUntilReady(GameInfoFlags::PARAM_SFO);
		screenManager()->push(new InstallUpdateScreen(path, info->GetTitle()));
	});
}

void FirmwareScreen::AskToErase() {
	auto sy = GetI18NCategory(I18NCat::SYSTEM);
	auto di = GetI18NCategory(I18NCat::DIALOG);

	std::string question(sy->T("EraseFirmwareConfirm", "This deletes everything in the NAND folder, including the fonts."));
	screenManager()->push(new UI::MessagePopupScreen(sy->T("Uninstall firmware"), question, di->T("Delete"), di->T("Cancel"),
		[this](bool erase) {
		if (!erase) {
			return;
		}
		StartScan(true);
	}));
}

// Copyright (c) 2015- PPSSPP Project.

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

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "ppsspp_config.h"
#include "Common/Data/Text/I18n.h"
#include "Common/System/OSD.h"
#include "Common/StringUtils.h"
#include "Core/Config.h"
#include <thread>
#include <cstring>

#include "Common/Thread/ThreadUtil.h"
#include "Common/TimeUtil.h"
#include "Common/Log.h"
#include "Core/FileLoaders/RamCachingFileLoader.h"

// Takes ownership of backend.
RamCachingFileLoader::RamCachingFileLoader(FileLoader *backend)
	: ProxiedFileLoader(backend) {
	filesize_ = backend->FileSize();
	if (filesize_ > 0) {
		InitCache();
	}
}

RamCachingFileLoader::~RamCachingFileLoader() {
	if (filesize_ > 0) {
		ShutdownCache();
	}
}

bool RamCachingFileLoader::Exists() {
	if (exists_ == -1) {
		exists_ = ProxiedFileLoader::Exists() ? 1 : 0;
	}
	return exists_ == 1;
}

bool RamCachingFileLoader::ExistsFast() {
	if (exists_ == -1) {
		return ProxiedFileLoader::ExistsFast();
	}
	return exists_ == 1;
}

bool RamCachingFileLoader::IsDirectory() {
	if (isDirectory_ == -1) {
		isDirectory_ = ProxiedFileLoader::IsDirectory() ? 1 : 0;
	}
	return isDirectory_ == 1;
}

s64 RamCachingFileLoader::FileSize() {
	return filesize_;
}

size_t RamCachingFileLoader::ReadAt(s64 absolutePos, size_t bytes, void *data, Flags flags) {
	size_t readSize = 0;
	if (cache_ == nullptr || (flags & Flags::HINT_UNCACHED) != 0) {
		readSize = backend_->ReadAt(absolutePos, bytes, data, flags);
	} else {
		readSize = ReadFromCache(absolutePos, bytes, data);
		// While in case the cache size is too small for the entire read.
		while (readSize < bytes) {
			SaveIntoCache(absolutePos + readSize, bytes - readSize, flags);
			size_t bytesFromCache = ReadFromCache(absolutePos + readSize, bytes - readSize, (u8 *)data + readSize);
			readSize += bytesFromCache;
			if (bytesFromCache == 0) {
				// We can't read any more.
				break;
			}
		}

		StartReadAhead(absolutePos + readSize);
	}
	return readSize;
}

void RamCachingFileLoader::InitCache() {
	std::lock_guard<std::mutex> guard(blocksMutex_);
	// The whole file has to fit in memory (and a size_t, which may be 32 bits).
	if (filesize_ <= 0 || (u64)filesize_ > (u64)(SIZE_MAX - BLOCK_SIZE) || (u64)filesize_ > (8ULL << 30)) {
		ERROR_LOG(Log::IO, "Can't cache a file of %lld bytes in RAM, will fall back to regular reads.", (long long)filesize_);
		return;
	}
	u32 blockCount = (u32)((filesize_ + BLOCK_SIZE - 1) >> BLOCK_SHIFT);
	// Overallocate for the last block.
	cache_ = (u8 *)malloc((size_t)blockCount << BLOCK_SHIFT);
	if (cache_ == nullptr) {
		ERROR_LOG(Log::IO, "Failed to allocate cache for Cache full ISO in RAM! Will fall back to regular reads.");
		return;
	}
	aheadRemaining_ = blockCount;
	blocks_.resize(blockCount);
}

void RamCachingFileLoader::ShutdownCache() {
	Cancel();

	// We can't delete while the thread is running, so have to wait.
	// This should only happen from the menu.
	if (aheadThread_.joinable())
		aheadThread_.join();

	_dbg_assert_(!aheadThreadRunning_);

	std::lock_guard<std::mutex> guard(blocksMutex_);
	blocks_.clear();
	if (cache_ != nullptr) {
		free(cache_);
		cache_ = nullptr;
	}
}

void RamCachingFileLoader::Cancel() {
	if (aheadThreadRunning_) {
		std::lock_guard<std::mutex> guard(blocksMutex_);
		aheadCancel_ = true;
	}

	ProxiedFileLoader::Cancel();
}

size_t RamCachingFileLoader::ReadFromCache(s64 pos, size_t bytes, void *data) {
	s64 cacheStartPos = pos >> BLOCK_SHIFT;
	s64 cacheEndPos = (pos + bytes - 1) >> BLOCK_SHIFT;
	if ((size_t)cacheEndPos >= blocks_.size()) {
		cacheEndPos = blocks_.size() - 1;
	}

	size_t readSize = 0;
	size_t offset = (size_t)(pos - (cacheStartPos << BLOCK_SHIFT));
	u8 *p = (u8 *)data;

	// Clamp bytes to what's actually available.
	if (pos + (s64)bytes > filesize_) {
		// Should've been caught above, but just in case.
		if (pos >= filesize_) {
			return 0;
		}
		bytes = (size_t)(filesize_ - pos);
	}

	std::lock_guard<std::mutex> guard(blocksMutex_);
	for (s64 i = cacheStartPos; i <= cacheEndPos; ++i) {
		if (blocks_[(size_t)i] == 0) {
			return readSize;
		}

		size_t toRead = std::min(bytes - readSize, (size_t)BLOCK_SIZE - offset);
		s64 cachePos = (i << BLOCK_SHIFT) + offset;
		memcpy(p + readSize, &cache_[cachePos], toRead);
		readSize += toRead;

		// Don't need an offset after the first read.
		offset = 0;
	}
	return readSize;
}

void RamCachingFileLoader::SaveIntoCache(s64 pos, size_t bytes, Flags flags) {
	s64 cacheStartPos = pos >> BLOCK_SHIFT;
	s64 cacheEndPos = (pos + bytes - 1) >> BLOCK_SHIFT;
	if ((size_t)cacheEndPos >= blocks_.size()) {
		cacheEndPos = blocks_.size() - 1;
	}

	size_t blocksToRead = 0;
	{
		std::lock_guard<std::mutex> guard(blocksMutex_);
		for (s64 i = cacheStartPos; i <= cacheEndPos; ++i) {
			if (blocks_[(size_t)i] == 0) {
				++blocksToRead;
				if (blocksToRead >= MAX_BLOCKS_PER_READ) {
					break;
				}

				// TODO: Shouldn't we break as soon as we see a 1?
			}
		}
	}

	s64 cacheFilePos = cacheStartPos << BLOCK_SHIFT;
	size_t bytesRead = backend_->ReadAt(cacheFilePos, blocksToRead << BLOCK_SHIFT, &cache_[cacheFilePos], flags);

	// In case there was an error, let's not mark blocks that failed to read as read.
	// Round up only for a genuine short read exactly at the true end of the file -
	// cache_ is deliberately over-allocated to a full BLOCK_SIZE for the last block,
	// so its unwritten tail past filesize_ is never read back. Any other short read
	// (e.g. a dropped Remote ISO connection mid-file) must not be rounded up, or the
	// unwritten (uninitialized, since cache_ is malloc'd) rest of that block would be
	// served as if it were real file data.
	u32 blocksActuallyRead = (u32)(bytesRead >> BLOCK_SHIFT);
	if ((bytesRead & (BLOCK_SIZE - 1)) != 0 && cacheFilePos + (s64)bytesRead == filesize_) {
		++blocksActuallyRead;
	}
	{
		std::lock_guard<std::mutex> guard(blocksMutex_);

		// In case they were simultaneously read.
		u32 blocksRead = 0;
		for (size_t i = 0; i < blocksActuallyRead; ++i) {
			if (blocks_[(size_t)cacheStartPos + i] == 0) {
				blocks_[(size_t)cacheStartPos + i] = 1;
				++blocksRead;
			}
		}

		if (aheadRemaining_ != 0) {
			aheadRemaining_ -= blocksRead;
		}
	}
}

void RamCachingFileLoader::StartReadAhead(s64 pos) {
	if (cache_ == nullptr) {
		return;
	}

	std::lock_guard<std::mutex> guard(blocksMutex_);
	aheadPos_ = pos;
	if (aheadThreadRunning_) {
		// Already going.
		return;
	}

	aheadThreadRunning_ = true;
	aheadCancel_ = false;
	if (aheadThread_.joinable())
		aheadThread_.join();
	aheadThread_ = std::thread([this] {
		SetCurrentThreadName("FileLoaderReadAhead");

		AndroidJNIThreadContext jniContext;

		while (aheadRemaining_ != 0 && !aheadCancel_) {
			// Where should we look?
			const u32 cacheStartPos = NextAheadBlock();
			if (cacheStartPos == 0xFFFFFFFF) {
				// Must be full.
				break;
			}
			u32 cacheEndPos = cacheStartPos + BLOCK_READAHEAD - 1;
			if (cacheEndPos >= blocks_.size()) {
				cacheEndPos = (u32)blocks_.size() - 1;
			}

			for (u32 i = cacheStartPos; i <= cacheEndPos; ++i) {
				if (blocks_[i] == 0) {
					SaveIntoCache((u64)i << BLOCK_SHIFT, BLOCK_SIZE * BLOCK_READAHEAD, Flags::NONE);
					break;
				}
			}
		}

		aheadThreadRunning_ = false;
	});
}

u32 RamCachingFileLoader::NextAheadBlock() {
	std::lock_guard<std::mutex> guard(blocksMutex_);

	// If we had an aheadPos_ set, start reading from there and go forward.
	u32 startFrom = (u32)(aheadPos_ >> BLOCK_SHIFT);
	// But next time, start from the beginning again.
	aheadPos_ = 0;

	for (u32 i = startFrom; i < blocks_.size(); ++i) {
		if (blocks_[i] == 0) {
			return i;
		}
	}

	return 0xFFFFFFFF;
}

namespace {
std::atomic<int> extendBootProgress{-1};
std::atomic<bool> extendBootCancelled{false};
std::atomic<int> extendBootReadMiB{0};
std::atomic<int> extendBootTotalMiB{0};
std::atomic<int> extendBootSpeedTenths{0};
std::atomic<int> extendBootEtaSeconds{-1};
}

int ExtendIsoCacheBootProgress() {
	return extendBootProgress.load();
}

std::string ExtendIsoCacheBootDetails() {
	const int read = extendBootReadMiB.load();
	const int total = extendBootTotalMiB.load();
	const int speed = extendBootSpeedTenths.load();
	const int eta = extendBootEtaSeconds.load();
	if (eta < 0 || speed <= 0)
		return StringFromFormat("%d / %d MiB", read, total);
	return StringFromFormat("%d / %d MiB  |  %.1f MiB/s  |  ~%d s", read, total, speed / 10.0f, eta);
}

void ExtendIsoCacheResetBoot() {
	extendBootCancelled.store(false);
	extendBootProgress.store(-1);
}

void ExtendIsoCacheCancelBoot() {
	extendBootCancelled.store(true);
}

#if PPSSPP_PLATFORM(ANDROID)
namespace {
constexpr u64 ISO_CACHE_MIB = 1024ULL * 1024;
constexpr u64 ISO_CACHE_RESERVE = 1024 * ISO_CACHE_MIB;
constexpr u64 ISO_CACHE_MAX = 8192 * ISO_CACHE_MIB;

// MemAvailable accounts for reclaimable pages. Do not substitute total RAM or swap.
u64 ExtendAvailableRAM() {
	FILE *f = fopen("/proc/meminfo", "r");
	if (!f)
		return 0;
	char line[256];
	unsigned long long kb = 0;
	while (fgets(line, sizeof(line), f)) {
		if (sscanf(line, "MemAvailable: %llu kB", &kb) == 1)
			break;
	}
	fclose(f);
	return kb * 1024ULL;
}

// One sequential writer; reads either copy an already published prefix or use the
// original loader under the same lock. No partially read chunk is exposed.
class ExtendISOFileLoader final : public ProxiedFileLoader {
public:
	ExtendISOFileLoader(FileLoader *backend, size_t size)
		: ProxiedFileLoader(backend), size_(size), cache_(static_cast<u8 *>(malloc(size))),
		  progressID_("extend_iso_cache_" + std::to_string(reinterpret_cast<uintptr_t>(this))) {}
	~ExtendISOFileLoader() override {
		cancel_.store(true);
		if (worker_.joinable()) {
			// Also interrupt a potentially blocking HTTP read on shutdown.
			backend_->Cancel();
			worker_.join();
		}
		free(cache_);
	}
	bool Allocated() const { return cache_ != nullptr; }
	s64 FileSize() override { return (s64)size_; }
	size_t ReadAt(s64 pos, size_t bytes, size_t count, void *data, Flags flags = Flags::NONE) override {
		if (!bytes || count > SIZE_MAX / bytes)
			return 0;
		return ReadAt(pos, bytes * count, data, flags) / bytes;
	}
	size_t ReadAt(s64 pos, size_t bytes, void *data, Flags flags = Flags::NONE) override {
		if (pos < 0 || (u64)pos >= size_ || !bytes)
			return 0;
		std::lock_guard<std::mutex> lock(io_);
		bytes = std::min(bytes, size_ - (size_t)pos);
		if (cache_ && (size_t)pos <= filled_ && bytes <= filled_ - (size_t)pos) {
			// A fully cached source also serves HINT_UNCACHED: this hint must
			// not force disk reads in the explicitly selected RAM cache mode.
			memcpy(data, cache_ + (size_t)pos, bytes);
			return bytes;
		}
		return backend_->ReadAt(pos, bytes, data, flags);
	}
	void Cancel() override {
		cancel_.store(true);
		backend_->Cancel();
	}
	void StartBackground() {
		worker_ = std::thread([this] {
			SetCurrentThreadName("ExtendISOCache");
			AndroidJNIThreadContext jniContext;
			Fill(false);
		});
	}
	bool Fill(bool boot) {
		auto sy = GetI18NCategory(I18NCat::SYSTEM);
		const std::string title(sy->T("Extend ISO cache loading", "Caching ISO in RAM"));
		constexpr size_t chunk = 1024 * 1024;
		constexpr size_t checkEvery = 16 * chunk;
		bool complete = false;
		const double started = time_now_d();
		if (boot) {
			extendBootReadMiB.store(0);
			extendBootTotalMiB.store((int)((size_ + ISO_CACHE_MIB - 1) / ISO_CACHE_MIB));
			extendBootSpeedTenths.store(0);
			extendBootEtaSeconds.store(-1);
			extendBootProgress.store(0);
		}
		for (size_t pos = 0; pos < size_;) {
			if (cancel_.load() || (boot && extendBootCancelled.load()))
				break;
			if (pos % checkEvery == 0 && ExtendAvailableRAM() < ISO_CACHE_RESERVE + checkEvery)
				break;
			const size_t want = std::min(chunk, size_ - pos);
			size_t read = 0;
			{
				std::lock_guard<std::mutex> lock(io_);
				// A short read is not a valid complete chunk.
				read = backend_->ReadAt((s64)pos, want, cache_ + pos, Flags::HINT_UNCACHED);
				if (read == want)
					filled_ = pos + want;
			}
			if (read != want)
				break;
			pos += want;
			const int progress = (int)((u64)pos * 1000 / size_);
			if (boot)
				extendBootProgress.store(progress);
			if (pos % checkEvery == 0 || pos == size_) {
				const double elapsed = std::max(0.001, time_now_d() - started);
				const double speed = (double)pos / ISO_CACHE_MIB / elapsed;
				const double eta = (double)(size_ - pos) / std::max(1.0, (double)pos / elapsed);
				if (boot) {
					extendBootReadMiB.store((int)((pos == size_ ? pos + ISO_CACHE_MIB - 1 : pos) / ISO_CACHE_MIB));
					extendBootSpeedTenths.store((int)std::min(1000000.0, speed * 10.0));
					extendBootEtaSeconds.store((int)std::min(86400.0, eta + 0.5));
				}
				g_OSD.SetProgressBar(progressID_, title + StringFromFormat(" %.1f%%", progress / 10.0f), 0.0f, 1000.0f, (float)progress, 0.0f);
			}
			complete = pos == size_;
		}
		if (!complete) {
			std::lock_guard<std::mutex> lock(io_);
			free(cache_);
			cache_ = nullptr;
			filled_ = 0;
		}
		if (boot)
			extendBootProgress.store(-1);
		g_OSD.RemoveProgressBar(progressID_, complete, 0.0f);
		if (!cancel_.load()) {
			g_OSD.Show(complete ? OSDType::MESSAGE_SUCCESS : OSDType::MESSAGE_WARNING,
				complete ? sy->T("Extend ISO cache ready", "ISO RAM cache ready") : sy->T("Extend ISO cache fallback", "ISO RAM cache skipped; using normal reads"), 4.0f);
		}
		return complete;
	}
private:
	const size_t size_;
	u8 *cache_ = nullptr;
	size_t filled_ = 0;
	std::mutex io_;
	std::atomic<bool> cancel_{false};
	std::thread worker_;
	std::string progressID_;
};
}
#endif

FileLoader *ExtendCacheISO(FileLoader *loader, IdentifiedFileType type, bool boot) {
#if PPSSPP_PLATFORM(ANDROID)
	const int mode = g_Config.iExtendIsoCacheMode;
	if (!loader || mode < 1 || mode > 3)
		return loader;
	if (type != IdentifiedFileType::PSP_ISO && type != IdentifiedFileType::PSP_ISO_NP && type != IdentifiedFileType::PSP_UMD_VIDEO_ISO)
		return loader;
	if (mode == 3 && !loader->IsRemote() && loader->GetPath().Type() != PathType::HTTP)
		return loader;
	if (loader->IsDirectory())
		return loader;
	const s64 size = loader->FileSize();
	const u64 available = ExtendAvailableRAM();
	static constexpr u64 caps[] = { ISO_CACHE_MAX, 512 * ISO_CACHE_MIB, 1024 * ISO_CACHE_MIB, 2048 * ISO_CACHE_MIB, 4096 * ISO_CACHE_MIB, ISO_CACHE_MAX };
	const int cap = std::clamp(g_Config.iExtendIsoCacheLimit, 0, 5);
	// Even an explicit cap may never override the free-memory safety budget.
	const u64 budget = available > ISO_CACHE_RESERVE ? std::min({caps[cap], available / 2, available - ISO_CACHE_RESERVE}) : 0;
	auto sy = GetI18NCategory(I18NCat::SYSTEM);
	if (size <= 0 || (u64)size > budget || (u64)size > SIZE_MAX || (sizeof(void *) < 8 && (u64)size > 512 * ISO_CACHE_MIB)) {
		g_OSD.Show(OSDType::MESSAGE_WARNING, sy->T("Extend ISO cache fallback", "ISO RAM cache skipped; using normal reads"), 4.0f);
		return loader;
	}
	auto *cached = new ExtendISOFileLoader(loader, (size_t)size);
	if (!cached->Allocated()) {
		// Detach before destroying; the caller still owns the original loader.
		FileLoader *original = cached->Steal();
		delete cached;
		g_OSD.Show(OSDType::MESSAGE_WARNING, sy->T("Extend ISO cache fallback", "ISO RAM cache skipped; using normal reads"), 4.0f);
		return original;
	}
	if (boot && mode != 1) {
		cached->Fill(true);
	} else {
		cached->StartBackground();
	}
	return cached;
#else
	return loader;
#endif
}

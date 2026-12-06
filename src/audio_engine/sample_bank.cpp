#include "audio_engine/sample_bank.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <fstream>
#include <system_error>

namespace audio {
	namespace {

		constexpr uint16_t kWaveFormatPcm = 1u;
		constexpr uint16_t kWaveFormatIeeeFloat = 3u;
		constexpr uint16_t kWaveFormatExtensible = 0xFFFEu;

		constexpr float kOneShotPeakTarget = 0.92f;
		constexpr float kWavetablePeakTarget = 0.95f;
		constexpr float kSilenceTrimThreshold = 1e-4f;
		constexpr size_t kMinWavetableFrames = 16u;
		constexpr size_t kMaxWavetableFrames = 65536u;

		uint16_t ReadU16LE(const uint8_t* p) noexcept {
			return static_cast<uint16_t>(p[0]) |
				   (static_cast<uint16_t>(p[1]) << 8);
		}

		uint32_t ReadU32LE(const uint8_t* p) noexcept {
			return static_cast<uint32_t>(p[0]) |
				   (static_cast<uint32_t>(p[1]) << 8) |
				   (static_cast<uint32_t>(p[2]) << 16) |
				   (static_cast<uint32_t>(p[3]) << 24);
		}

		int32_t ReadI24LE(const uint8_t* p) noexcept {
			uint32_t v = static_cast<uint32_t>(p[0]) |
						 (static_cast<uint32_t>(p[1]) << 8) |
						 (static_cast<uint32_t>(p[2]) << 16);
			if ((v & 0x00800000u) != 0u) {
				v |= 0xFF000000u;
			}
			return static_cast<int32_t>(v);
		}

		int32_t ReadI32LE(const uint8_t* p) noexcept {
			return static_cast<int32_t>(ReadU32LE(p));
		}

		float ReadF32LE(const uint8_t* p) noexcept {
			const uint32_t bits = ReadU32LE(p);
			float out = 0.0f;
			std::memcpy(&out, &bits, sizeof(float));
			return std::isfinite(out) ? out : 0.0f;
		}

		bool FourCCEquals(const uint8_t* p, const char (&tag)[5]) noexcept {
			return p[0] == static_cast<uint8_t>(tag[0]) &&
				   p[1] == static_cast<uint8_t>(tag[1]) &&
				   p[2] == static_cast<uint8_t>(tag[2]) &&
				   p[3] == static_cast<uint8_t>(tag[3]);
		}

		std::string ToLowerAscii(std::string_view input) {
			std::string out;
			out.reserve(input.size());
			for (char ch : input) {
				out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
			}
			return out;
		}

		bool IsTokenBoundaryChar(char ch) noexcept {
			const unsigned char u = static_cast<unsigned char>(ch);
			return !std::isalnum(u);
		}

		bool ContainsToken(std::string_view lowerStr, std::string_view token) noexcept {
			if (token.empty() || lowerStr.size() < token.size()) {
				return false;
			}
			size_t pos = 0u;
			while ((pos = lowerStr.find(token, pos)) != std::string_view::npos) {
				const bool leftOk = (pos == 0u) || IsTokenBoundaryChar(lowerStr[pos - 1u]) ||
									std::isdigit(static_cast<unsigned char>(lowerStr[pos - 1u]));
				const size_t end = pos + token.size();
				const bool rightOk = (end == lowerStr.size()) || IsTokenBoundaryChar(lowerStr[end]) ||
									 std::isdigit(static_cast<unsigned char>(lowerStr[end]));
				if (leftOk && rightOk) {
					return true;
				}
				++pos;
			}
			return false;
		}

		bool ContainsSubstr(std::string_view lowerStr, std::string_view sub) noexcept {
			return lowerStr.find(sub) != std::string_view::npos;
		}

		bool HasWavExtension(const std::filesystem::path& p) {
			const std::string ext = ToLowerAscii(p.extension().string());
			return ext == ".wav";
		}

		bool CaseInsensitiveLess(const LoadedSample& a, const LoadedSample& b) {
			const std::string la = ToLowerAscii(a.displayName);
			const std::string lb = ToLowerAscii(b.displayName);
			if (la != lb) {
				return la < lb;
			}
			return a.displayName < b.displayName;
		}

		float MaxDurationForCategory(SampleCategory cat) noexcept {
			switch (cat) {
			case SampleCategory::Riser:
			case SampleCategory::Impact:
				return 12.0f;
			default:
				return 3.5f;
			}
		}

	} // namespace

	const char* SampleCategoryName(SampleCategory cat) noexcept {
		switch (cat) {
		case SampleCategory::Kick:          return "KICK";
		case SampleCategory::Snare:         return "SNARE";
		case SampleCategory::Clap:          return "CLAP";
		case SampleCategory::HatClosed:     return "HAT CLOSED";
		case SampleCategory::HatOpen:       return "HAT OPEN";
		case SampleCategory::Perc:          return "PERC";
		case SampleCategory::Cymbal:        return "CYMBAL";
		case SampleCategory::SubWavetable:  return "WT SUB";
		case SampleCategory::BassWavetable: return "WT BASS";
		case SampleCategory::LeadWavetable: return "WT LEAD";
		case SampleCategory::PadWavetable:  return "WT PAD";
		case SampleCategory::Riser:         return "RISER";
		case SampleCategory::Impact:        return "IMPACT";
		case SampleCategory::Count:
		default:                            return "UNKNOWN";
		}
	}

	bool IsWavetableCategory(SampleCategory cat) noexcept {
		return cat == SampleCategory::SubWavetable ||
			   cat == SampleCategory::BassWavetable ||
			   cat == SampleCategory::LeadWavetable ||
			   cat == SampleCategory::PadWavetable;
	}

	SampleCategory ClassifyFilenameKeyword(std::string_view stem, LooseScanScope scope) noexcept {
		const std::string lower = ToLowerAscii(stem);

		switch (scope) {
		case LooseScanScope::Drum:
			if (ContainsSubstr(lower, "kick") || ContainsToken(lower, "bd")) {
				return SampleCategory::Kick;
			}
			if (ContainsSubstr(lower, "clap") || ContainsToken(lower, "cp")) {
				return SampleCategory::Clap;
			}
			if (ContainsSubstr(lower, "snare") || ContainsSubstr(lower, "sdr") || ContainsToken(lower, "sd")) {
				return SampleCategory::Snare;
			}
			if (ContainsSubstr(lower, "hat_closed") || ContainsSubstr(lower, "closed") ||
				ContainsSubstr(lower, "hcr") || ContainsToken(lower, "ch")) {
				return SampleCategory::HatClosed;
			}
			if (ContainsSubstr(lower, "hat_open") || ContainsSubstr(lower, "open") ||
				ContainsSubstr(lower, "hor") || ContainsToken(lower, "oh")) {
				return SampleCategory::HatOpen;
			}
			if (ContainsSubstr(lower, "crash") || ContainsSubstr(lower, "ride") || ContainsSubstr(lower, "cym")) {
				return SampleCategory::Cymbal;
			}
			return SampleCategory::Perc;

		case LooseScanScope::Wavetable:
			if (ContainsSubstr(lower, "sin") || ContainsSubstr(lower, "tri") || ContainsSubstr(lower, "sub")) {
				return SampleCategory::SubWavetable;
			}
			// Check bsaw BEFORE saw so AKWF_bsaw_0001 classifies as BassWavetable.
			if (ContainsSubstr(lower, "bsaw") || ContainsSubstr(lower, "squ") ||
				ContainsSubstr(lower, "acid") || ContainsSubstr(lower, "bass")) {
				return SampleCategory::BassWavetable;
			}
			if (ContainsSubstr(lower, "saw") || ContainsSubstr(lower, "lead")) {
				return SampleCategory::LeadWavetable;
			}
			if (ContainsSubstr(lower, "granular") || ContainsSubstr(lower, "pad") ||
				ContainsSubstr(lower, "organ") || ContainsSubstr(lower, "voice")) {
				return SampleCategory::PadWavetable;
			}
			return SampleCategory::LeadWavetable;

		case LooseScanScope::Fx:
			if (ContainsSubstr(lower, "riser") || ContainsSubstr(lower, "rise") ||
				ContainsSubstr(lower, "sweep") || ContainsToken(lower, "up")) {
				return SampleCategory::Riser;
			}
			if (ContainsSubstr(lower, "impact") || ContainsSubstr(lower, "hit") ||
				ContainsSubstr(lower, "down") || ContainsSubstr(lower, "drop")) {
				return SampleCategory::Impact;
			}
			return SampleCategory::Impact;
		}

		return SampleCategory::Perc;
	}

	bool ParseWavFromMemory(const uint8_t* bytes,
							size_t byteSize,
							bool isWavetable,
							LoadedSample& outSample,
							float maxDurationSeconds) {
		if (bytes == nullptr || byteSize < 12u) {
			return false;
		}
		if (!FourCCEquals(bytes, "RIFF") || !FourCCEquals(bytes + 8, "WAVE")) {
			return false;
		}

		bool hasFmt = false;
		uint16_t formatTag = 0u;
		uint16_t channels = 0u;
		uint32_t sampleRate = 0u;
		uint16_t blockAlign = 0u;
		uint16_t bitsPerSample = 0u;

		const uint8_t* dataPtr = nullptr;
		size_t dataBytes = 0u;

		size_t offset = 12u;
		while (offset + 8u <= byteSize) {
			const uint8_t* chunkHeader = bytes + offset;
			const uint32_t chunkSize = ReadU32LE(chunkHeader + 4u);
			const size_t payloadOffset = offset + 8u;
			if (payloadOffset > byteSize || static_cast<size_t>(chunkSize) > (byteSize - payloadOffset)) {
				break;
			}

			if (FourCCEquals(chunkHeader, "fmt ")) {
				if (chunkSize < 16u) {
					return false;
				}
				const uint8_t* fmt = bytes + payloadOffset;
				formatTag = ReadU16LE(fmt + 0u);
				channels = ReadU16LE(fmt + 2u);
				sampleRate = ReadU32LE(fmt + 4u);
				blockAlign = ReadU16LE(fmt + 12u);
				bitsPerSample = ReadU16LE(fmt + 14u);

				if (formatTag == kWaveFormatExtensible) {
					if (chunkSize < 40u) {
						return false;
					}
					const uint16_t validBits = ReadU16LE(fmt + 18u);
					if (validBits != 0u) {
						bitsPerSample = validBits;
					}
					const uint32_t subFormatData1 = ReadU32LE(fmt + 24u);
					static constexpr std::array<uint8_t, 12> kBaseGuidTail = {
						0x00u, 0x00u, 0x10u, 0x00u, 0x80u, 0x00u,
						0x00u, 0xAAu, 0x00u, 0x38u, 0x9Bu, 0x71u
					};
					if (std::memcmp(fmt + 28u, kBaseGuidTail.data(), kBaseGuidTail.size()) != 0) {
						return false;
					}
					if (subFormatData1 == kWaveFormatPcm) {
						formatTag = kWaveFormatPcm;
					} else if (subFormatData1 == kWaveFormatIeeeFloat) {
						formatTag = kWaveFormatIeeeFloat;
					} else {
						return false;
					}
				}
				hasFmt = true;
			} else if (FourCCEquals(chunkHeader, "data")) {
				dataPtr = bytes + payloadOffset;
				dataBytes = static_cast<size_t>(chunkSize);
			}

			// RIFF chunks are word-aligned (even byte boundary).
			const size_t paddedSize = static_cast<size_t>(chunkSize) + (static_cast<size_t>(chunkSize) & 1u);
			if (paddedSize > (byteSize - payloadOffset)) {
				offset = byteSize;
			} else {
				offset = payloadOffset + paddedSize;
			}
		}

		if (!hasFmt || dataPtr == nullptr || dataBytes == 0u) {
			return false;
		}
		if (channels != 1u && channels != 2u) {
			return false;
		}
		if (sampleRate < 8000u || sampleRate > 192000u) {
			return false;
		}

		const bool isPcm = (formatTag == kWaveFormatPcm) &&
						   (bitsPerSample == 16u || bitsPerSample == 24u || bitsPerSample == 32u);
		const bool isFloat = (formatTag == kWaveFormatIeeeFloat) && (bitsPerSample == 32u);
		if (!isPcm && !isFloat) {
			return false;
		}

		const size_t bytesPerSample = static_cast<size_t>(bitsPerSample / 8u);
		const size_t minBlockAlign = bytesPerSample * static_cast<size_t>(channels);
		const size_t stride = (blockAlign >= minBlockAlign) ? static_cast<size_t>(blockAlign) : minBlockAlign;
		if (stride == 0u) {
			return false;
		}

		const size_t sourceFrames = dataBytes / stride;
		if (sourceFrames == 0u) {
			return false;
		}

		if (isWavetable && (sourceFrames < kMinWavetableFrames || sourceFrames > kMaxWavetableFrames)) {
			return false;
		}

		// Decode interleaved float samples at source sample rate.
		std::vector<float> decoded(sourceFrames * static_cast<size_t>(channels), 0.0f);
		for (size_t f = 0u; f < sourceFrames; ++f) {
			const uint8_t* framePtr = dataPtr + f * stride;
			for (uint16_t ch = 0u; ch < channels; ++ch) {
				const uint8_t* sp = framePtr + static_cast<size_t>(ch) * bytesPerSample;
				float sample = 0.0f;
				if (isFloat) {
					sample = ReadF32LE(sp);
				} else if (bitsPerSample == 16u) {
					const int16_t v = static_cast<int16_t>(ReadU16LE(sp));
					sample = static_cast<float>(v) / 32768.0f;
				} else if (bitsPerSample == 24u) {
					const int32_t v = ReadI24LE(sp);
					sample = static_cast<float>(v) / 8388608.0f;
				} else {
					const int32_t v = ReadI32LE(sp);
					sample = static_cast<float>(static_cast<double>(v) / 2147483648.0);
				}
				decoded[f * static_cast<size_t>(channels) + static_cast<size_t>(ch)] =
					std::isfinite(sample) ? std::clamp(sample, -4.0f, 4.0f) : 0.0f;
			}
		}

		if (isWavetable) {
			// Single-cycle wavetable: preserve native cycle length, mix down to mono, remove DC, peak normalize.
			std::vector<float> mono(sourceFrames, 0.0f);
			double sum = 0.0;
			if (channels == 1u) {
				for (size_t f = 0u; f < sourceFrames; ++f) {
					mono[f] = decoded[f];
					sum += static_cast<double>(mono[f]);
				}
			} else {
				for (size_t f = 0u; f < sourceFrames; ++f) {
					const float m = 0.5f * (decoded[f * 2u] + decoded[f * 2u + 1u]);
					mono[f] = m;
					sum += static_cast<double>(m);
				}
			}

			const float mean = static_cast<float>(sum / static_cast<double>(sourceFrames));
			float peak = 0.0f;
			for (size_t f = 0u; f < sourceFrames; ++f) {
				mono[f] -= mean;
				peak = std::max(peak, std::abs(mono[f]));
			}
			if (peak > 1e-6f) {
				const float scale = kWavetablePeakTarget / peak;
				for (float& s : mono) {
					s *= scale;
				}
			}

			outSample.samples = std::move(mono);
			outSample.frameCount = sourceFrames;
			outSample.channels = 1u;
			outSample.sampleRate = sampleRate;
			return true;
		}

		// One-shot (drums / FX): resample linearly to 44100 Hz if needed, trim silence, cap duration, normalize.
		std::vector<float> resampled;
		size_t targetFrames = sourceFrames;
		if (sampleRate != kTargetSampleRate) {
			const double ratio = static_cast<double>(sampleRate) / static_cast<double>(kTargetSampleRate);
			targetFrames = std::max<size_t>(
				1u,
				static_cast<size_t>(std::llround(static_cast<double>(sourceFrames) / ratio)));
			resampled.resize(targetFrames * static_cast<size_t>(channels), 0.0f);

			for (size_t i = 0u; i < targetFrames; ++i) {
				const double srcPos = static_cast<double>(i) * ratio;
				const size_t i0 = std::min<size_t>(static_cast<size_t>(srcPos), sourceFrames - 1u);
				const size_t i1 = std::min<size_t>(i0 + 1u, sourceFrames - 1u);
				const float frac = static_cast<float>(srcPos - static_cast<double>(i0));

				for (uint16_t ch = 0u; ch < channels; ++ch) {
					const float s0 = decoded[i0 * static_cast<size_t>(channels) + static_cast<size_t>(ch)];
					const float s1 = decoded[i1 * static_cast<size_t>(channels) + static_cast<size_t>(ch)];
					resampled[i * static_cast<size_t>(channels) + static_cast<size_t>(ch)] = s0 + (s1 - s0) * frac;
				}
			}
		} else {
			resampled = std::move(decoded);
		}

		// Trim trailing silence safely.
		size_t lastAudibleFrame = 0u;
		bool anyAudible = false;
		for (size_t f = targetFrames; f > 0u; --f) {
			const size_t idx = f - 1u;
			float absMax = 0.0f;
			for (uint16_t ch = 0u; ch < channels; ++ch) {
				absMax = std::max(absMax, std::abs(resampled[idx * static_cast<size_t>(channels) + static_cast<size_t>(ch)]));
			}
			if (absMax > kSilenceTrimThreshold) {
				lastAudibleFrame = idx;
				anyAudible = true;
				break;
			}
		}

		size_t trimmedFrames = anyAudible ? std::min<size_t>(targetFrames, lastAudibleFrame + 64u) : std::min<size_t>(targetFrames, 64u);
		const size_t maxAllowedFrames = static_cast<size_t>(std::max(0.25f, maxDurationSeconds) * static_cast<float>(kTargetSampleRate));
		const bool wasTruncated = (trimmedFrames > maxAllowedFrames);
		if (wasTruncated) {
			trimmedFrames = maxAllowedFrames;
		}
		resampled.resize(trimmedFrames * static_cast<size_t>(channels));

		// Smooth short tail fade to prevent click when truncated or trimmed.
		const size_t fadeFrames = std::min<size_t>(trimmedFrames, wasTruncated ? 1764u : 64u);
		if (fadeFrames > 1u) {
			const size_t fadeStart = trimmedFrames - fadeFrames;
			for (size_t i = 0u; i < fadeFrames; ++i) {
				const float gain = 1.0f - static_cast<float>(i) / static_cast<float>(fadeFrames);
				const size_t frameIdx = fadeStart + i;
				for (uint16_t ch = 0u; ch < channels; ++ch) {
					resampled[frameIdx * static_cast<size_t>(channels) + static_cast<size_t>(ch)] *= gain;
				}
			}
		}

		float peak = 0.0f;
		for (float s : resampled) {
			peak = std::max(peak, std::abs(s));
		}
		if (peak > 1e-6f) {
			const float scale = kOneShotPeakTarget / peak;
			for (float& s : resampled) {
				s *= scale;
			}
		}

		outSample.samples = std::move(resampled);
		outSample.frameCount = trimmedFrames;
		outSample.channels = static_cast<uint8_t>(channels);
		outSample.sampleRate = kTargetSampleRate;
		return true;
	}

	bool ParseWavFromFile(const std::filesystem::path& filePath,
						  bool isWavetable,
						  LoadedSample& outSample,
						  float maxDurationSeconds) {
		std::ifstream file(filePath, std::ios::binary | std::ios::ate);
		if (!file.is_open()) {
			return false;
		}
		const std::ifstream::pos_type endPos = file.tellg();
		if (endPos <= 12) {
			return false;
		}
		const size_t fileSize = static_cast<size_t>(endPos);
		if (fileSize > 64u * 1024u * 1024u) {
			return false;
		}

		std::vector<uint8_t> buffer(fileSize);
		file.seekg(0, std::ios::beg);
		if (!file.read(reinterpret_cast<char*>(buffer.data()), static_cast<std::streamsize>(fileSize))) {
			return false;
		}

		if (!ParseWavFromMemory(buffer.data(), buffer.size(), isWavetable, outSample, maxDurationSeconds)) {
			return false;
		}

		outSample.displayName = filePath.stem().string();
		return true;
	}

	void SampleBank::Clear() noexcept {
		for (auto& vec : storage_) {
			vec.clear();
		}
		for (auto& arr : views_) {
			arr.fill(SampleView{});
		}
		counts_.fill(0u);
		totalLoaded_ = 0u;
		resolvedRoot_.clear();
	}

	bool SampleBank::LoadDefaultDirectories() {
		std::vector<std::filesystem::path> candidates;
		candidates.emplace_back("assets/samples");

		if (const char* basePath = SDL_GetBasePath()) {
			candidates.emplace_back(std::filesystem::path(basePath) / "assets" / "samples");
		}

#ifdef FREEBASS_SAMPLES_DIR
		candidates.emplace_back(std::filesystem::path(FREEBASS_SAMPLES_DIR));
#endif

		std::error_code ec;
		std::filesystem::path firstExisting;
		for (const auto& candidate : candidates) {
			if (!std::filesystem::is_directory(candidate, ec)) {
				continue;
			}
			if (firstExisting.empty()) {
				firstExisting = candidate;
			}
			if (LoadFromDirectory(candidate) && totalLoaded_ > 0u) {
				return true;
			}
		}

		if (!firstExisting.empty()) {
			return LoadFromDirectory(firstExisting);
		}

		Clear();
		return false;
	}

	bool SampleBank::LoadFromDirectory(const std::filesystem::path& rootDir) {
		Clear();

		std::error_code ec;
		if (!std::filesystem::is_directory(rootDir, ec)) {
			return false;
		}
		resolvedRoot_ = rootDir.string();

		const auto scanFolderExact = [&](const std::filesystem::path& dir, SampleCategory cat) {
			if (!std::filesystem::is_directory(dir, ec)) {
				return;
			}
			const bool wt = IsWavetableCategory(cat);
			const float maxDur = MaxDurationForCategory(cat);
			for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
				if (ec || !entry.is_regular_file(ec) || !HasWavExtension(entry.path())) {
					continue;
				}
				LoadedSample loaded{};
				if (ParseWavFromFile(entry.path(), wt, loaded, maxDur)) {
					AddSampleToCategory(cat, std::move(loaded));
				}
			}
		};

		const auto scanLooseFolder = [&](const std::filesystem::path& dir, LooseScanScope scope) {
			if (!std::filesystem::is_directory(dir, ec)) {
				return;
			}
			for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
				if (ec || !entry.is_regular_file(ec) || !HasWavExtension(entry.path())) {
					continue;
				}
				const std::string stem = entry.path().stem().string();
				const SampleCategory cat = ClassifyFilenameKeyword(stem, scope);
				const bool wt = IsWavetableCategory(cat);
				const float maxDur = MaxDurationForCategory(cat);
				LoadedSample loaded{};
				if (ParseWavFromFile(entry.path(), wt, loaded, maxDur)) {
					AddSampleToCategory(cat, std::move(loaded));
				}
			}
		};

		// 1. Role-based subfolders
		scanFolderExact(rootDir / "drums" / "kicks", SampleCategory::Kick);
		scanFolderExact(rootDir / "drums" / "snares", SampleCategory::Snare);
		scanFolderExact(rootDir / "drums" / "claps", SampleCategory::Clap);
		scanFolderExact(rootDir / "drums" / "hats_closed", SampleCategory::HatClosed);
		scanFolderExact(rootDir / "drums" / "hats_open", SampleCategory::HatOpen);
		scanFolderExact(rootDir / "drums" / "perc", SampleCategory::Perc);
		scanFolderExact(rootDir / "drums" / "cymbals", SampleCategory::Cymbal);

		scanFolderExact(rootDir / "wavetables" / "sub", SampleCategory::SubWavetable);
		scanFolderExact(rootDir / "wavetables" / "bass", SampleCategory::BassWavetable);
		scanFolderExact(rootDir / "wavetables" / "lead", SampleCategory::LeadWavetable);
		scanFolderExact(rootDir / "wavetables" / "pad", SampleCategory::PadWavetable);

		scanFolderExact(rootDir / "fx" / "risers", SampleCategory::Riser);
		scanFolderExact(rootDir / "fx" / "impacts", SampleCategory::Impact);

		// 2. Loose files directly inside top-level drum / 909 / 808 / wavetables / fx folders
		scanLooseFolder(rootDir / "drums", LooseScanScope::Drum);
		scanLooseFolder(rootDir / "drums" / "909", LooseScanScope::Drum);
		scanLooseFolder(rootDir / "drums" / "808", LooseScanScope::Drum);
		scanLooseFolder(rootDir / "wavetables", LooseScanScope::Wavetable);
		scanLooseFolder(rootDir / "fx", LooseScanScope::Fx);

		FinalizeAndSort();
		return true;
	}

	void SampleBank::AddSampleToCategory(SampleCategory cat, LoadedSample&& sample) {
		const size_t catIdx = static_cast<size_t>(cat);
		if (catIdx >= kSampleCategoryCount) {
			return;
		}
		storage_[catIdx].push_back(std::move(sample));
	}

	void SampleBank::FinalizeAndSort() {
		totalLoaded_ = 0u;
		for (size_t catIdx = 0u; catIdx < kSampleCategoryCount; ++catIdx) {
			auto& list = storage_[catIdx];
			std::sort(list.begin(), list.end(), CaseInsensitiveLess);
			if (list.size() > kMaxSamplesPerCategory) {
				list.resize(kMaxSamplesPerCategory);
			}
			counts_[catIdx] = list.size();
			views_[catIdx].fill(SampleView{});
			for (size_t i = 0u; i < list.size(); ++i) {
				views_[catIdx][i] = list[i].View();
			}
			totalLoaded_ += list.size();
		}
	}

	size_t SampleBank::Count(SampleCategory cat) const noexcept {
		const size_t idx = static_cast<size_t>(cat);
		if (idx >= kSampleCategoryCount) {
			return 0u;
		}
		return counts_[idx];
	}

	SampleView SampleBank::GetView(SampleCategory cat, size_t index) const noexcept {
		const size_t idx = static_cast<size_t>(cat);
		if (idx >= kSampleCategoryCount || index >= counts_[idx]) {
			return SampleView{};
		}
		return views_[idx][index];
	}

	std::string_view SampleBank::GetDisplayName(SampleCategory cat, size_t index) const noexcept {
		const size_t idx = static_cast<size_t>(cat);
		if (idx >= kSampleCategoryCount || index >= storage_[idx].size()) {
			return {};
		}
		return storage_[idx][index].displayName;
	}

} // namespace audio

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace audio {

	enum class SampleCategory : uint8_t {
		Kick = 0,
		Snare,
		Clap,
		HatClosed,
		HatOpen,
		Perc,
		Cymbal,
		SubWavetable,
		BassWavetable,
		LeadWavetable,
		PadWavetable,
		Riser,
		Impact,
		Count
	};

	inline constexpr size_t kSampleCategoryCount = static_cast<size_t>(SampleCategory::Count);
	inline constexpr size_t kMaxSamplesPerCategory = 32;
	inline constexpr uint32_t kTargetSampleRate = 44100u;

	enum class LooseScanScope : uint8_t {
		Drum = 0,
		Wavetable,
		Fx
	};

	// Immutable read-only view into loaded sample data; safe for audio-thread reads.
	struct SampleView {
		const float* data = nullptr;
		size_t frameCount = 0;
		uint8_t channels = 1u;
		uint32_t sampleRate = kTargetSampleRate;

		bool Valid() const noexcept {
			return data != nullptr && frameCount > 0u && (channels == 1u || channels == 2u);
		}
	};

	struct LoadedSample {
		std::string displayName;
		std::vector<float> samples;
		size_t frameCount = 0;
		uint8_t channels = 1u;
		uint32_t sampleRate = kTargetSampleRate;

		SampleView View() const noexcept {
			return SampleView{
				samples.empty() ? nullptr : samples.data(),
				frameCount,
				channels,
				sampleRate
			};
		}
	};

	const char* SampleCategoryName(SampleCategory cat) noexcept;
	bool IsWavetableCategory(SampleCategory cat) noexcept;
	SampleCategory ClassifyFilenameKeyword(std::string_view stem, LooseScanScope scope) noexcept;

	// Pure C++20 RIFF/WAVE parser (main thread only).
	// Skips arbitrary metadata chunks and supports PCM 16/24/32-bit int, IEEE Float 32-bit,
	// and WAVE_FORMAT_EXTENSIBLE (0xFFFE), mono or stereo.
	bool ParseWavFromMemory(const uint8_t* bytes,
							size_t byteSize,
							bool isWavetable,
							LoadedSample& outSample,
							float maxDurationSeconds = 12.0f);

	bool ParseWavFromFile(const std::filesystem::path& filePath,
						  bool isWavetable,
						  LoadedSample& outSample,
						  float maxDurationSeconds = 12.0f);

	// Role-based .wav sample bank & single-cycle wavetable loader.
	// All scanning, parsing, resampling, and heap allocations occur exclusively at Init()
	// on the main thread. Audio thread only reads immutable SampleView handles.
	class SampleBank {
	public:
		SampleBank() = default;

		void Clear() noexcept;

		// Resolves ./assets/samples, SDL_GetBasePath()/assets/samples, and FREEBASS_SAMPLES_DIR.
		bool LoadDefaultDirectories();

		// Loads role subfolders + auto-classified loose .wav files from rootDir.
		bool LoadFromDirectory(const std::filesystem::path& rootDir);

		size_t Count(SampleCategory cat) const noexcept;
		SampleView GetView(SampleCategory cat, size_t index) const noexcept;
		std::string_view GetDisplayName(SampleCategory cat, size_t index) const noexcept;

		size_t TotalLoadedCount() const noexcept { return totalLoaded_; }
		const std::string& ResolvedRoot() const noexcept { return resolvedRoot_; }

	private:
		void AddSampleToCategory(SampleCategory cat, LoadedSample&& sample);
		void FinalizeAndSort();

		std::array<std::vector<LoadedSample>, kSampleCategoryCount> storage_{};
		std::array<std::array<SampleView, kMaxSamplesPerCategory>, kSampleCategoryCount> views_{};
		std::array<size_t, kSampleCategoryCount> counts_{};
		size_t totalLoaded_ = 0;
		std::string resolvedRoot_;
	};

} // namespace audio

#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <type_traits>

namespace audio {

	inline constexpr uint8_t kMinIntensityLayer = 0;
	inline constexpr uint8_t kMaxIntensityLayer = 4;
	inline constexpr uint8_t kBreakdownPhaseNone = 0u;
	inline constexpr uint8_t kBreakdownPhaseTension = 1u;
	inline constexpr uint8_t kBreakdownPhaseDrop = 2u;
	inline constexpr uint8_t kTrackSectionCount = 4u;

	constexpr uint8_t ClampIntensityLayer(int layer) noexcept {
		if (layer <= static_cast<int>(kMinIntensityLayer)) {
			return kMinIntensityLayer;
		}
		if (layer >= static_cast<int>(kMaxIntensityLayer)) {
			return kMaxIntensityLayer;
		}
		return static_cast<uint8_t>(layer);
	}

	// POD snapshot published from the real-time audio thread to the main/render thread.
	struct AudioTelemetry {
		float rmsEnergy = 0.0f;
		float bassEnergy = 0.0f;
		float midEnergy = 0.0f;
		float highEnergy = 0.0f;
		float kickPulse = 0.0f;
		float beatPhase = 0.0f;
		float sixteenthPhase = 0.0f;
		uint64_t globalStep = 0;
		uint32_t bar = 0;
		uint8_t stepInBar = 0;
		uint8_t intensityLayer = 0;
		uint8_t breakdownPhase = 0;
		float breakdownProgress = 0.0f;
		uint8_t trackSection = 0;
		uint8_t activeGenre = 0;
		uint8_t activeChordProgLength = 4;
		uint8_t activeChordIndex = 0;
		uint8_t activeKeyRoot = 2;  // PitchClass::D
		uint8_t activeKeyScale = 3; // ScaleType::Phrygian
		uint8_t arrangementPhase = 0;     // 0=Verse, 1=PreHook, 2=Hook, 3=StripBack
		uint8_t signatureBreakActive = 0; // 0=None, 1=Pending, 2=Active
		uint8_t signatureBreakIndex = 0;  // 0..3
		uint8_t activeSpotlightMode = 0;  // 0=None, 1=ChordCut, 2=DrumFill, 3=BassFill, 4=GuitarLeadFill
		uint8_t songMode = 1;             // 0=LockInBuild, 1=FreeFlightGroove, 2=Breakdown
		uint8_t buildStage = 0;           // 0..5
		uint8_t evolutionBridgeActive = 0;// 0=InitialBuild/Other, 1=SeamlessEvolutionBridge
		uint8_t buildTargetSteps = 6;     // 6=Initial build, 3=Evolution bridge
		uint32_t unisonHitCounter = 0u;   // Increments on each unison staccato hit
		uint8_t barInPhrase = 0u;         // 0..3 inside 4-bar musical phrase (0..1 in 2-bar bridge)
		uint8_t pendingTransition = 0u;   // music::PendingTransitionType cast to uint8_t
		uint8_t customRiffActive = 0u;    // 1 when player RecordedRiffPattern is locked in
		uint8_t leadFlourishActive = 0u;  // 1 when a LeadFlourishGate solo fill is playing
		uint8_t genreSpecialActive = 0u;  // 0=Inactive, 1=Active, 2=EndingOnNextBar
		uint8_t genreSpecialGenre = 0u;   // music::GenreId cast to uint8_t
		uint8_t genreSpecialBarsRemaining = 0u;
		double bpm = 132.0;
		std::array<float, 256> waveform{};
		std::array<float, 32> spectrum{};
	};

	static_assert(std::is_trivially_copyable_v<AudioTelemetry>,
				  "AudioTelemetry must be trivially copyable");

	// Wait-free SPSC triple buffer ensuring torn-free snapshots without mutexes.
	template <typename T>
	class TripleBuffer {
	public:
		static_assert(std::is_trivially_copyable_v<T>,
					  "TripleBuffer element type must be trivially copyable");

		TripleBuffer() noexcept = default;
		TripleBuffer(const TripleBuffer&) = delete;
		TripleBuffer& operator=(const TripleBuffer&) = delete;

		// Initializes all three slots (only safe before concurrent access begins).
		void Reset(const T& value = T{}) noexcept {
			buffers_[0] = value;
			buffers_[1] = value;
			buffers_[2] = value;
			writeIndex_ = 0;
			readIndex_ = 2;
			sharedState_.store(1u, std::memory_order_release);
		}

		// Writer-only (audio thread): publishes a complete snapshot.
		void Publish(const T& value) noexcept {
			buffers_[writeIndex_] = value;
			const uint8_t prev = sharedState_.exchange(
				static_cast<uint8_t>(writeIndex_ | kDirtyBit),
				std::memory_order_acq_rel);
			writeIndex_ = static_cast<uint8_t>(prev & kIndexMask);
		}

		// Reader-only (main thread): retrieves the latest complete snapshot.
		T Read() const noexcept {
			const uint8_t current = sharedState_.load(std::memory_order_relaxed);
			if ((current & kDirtyBit) != 0u) {
				const uint8_t prev = sharedState_.exchange(readIndex_, std::memory_order_acq_rel);
				readIndex_ = static_cast<uint8_t>(prev & kIndexMask);
			}
			return buffers_[readIndex_];
		}

	private:
		static constexpr uint8_t kIndexMask = 0x03u;
		static constexpr uint8_t kDirtyBit = 0x04u;

		std::array<T, 3> buffers_{};
		uint8_t writeIndex_ = 0;
		mutable uint8_t readIndex_ = 2;
		mutable std::atomic<uint8_t> sharedState_{ 1u };
	};

} // namespace audio

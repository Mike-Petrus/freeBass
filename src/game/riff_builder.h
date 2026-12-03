#pragma once

#include "game/arena_rules.h"
#include "music_core/music_core.h"

#include <array>
#include <cstdint>

namespace game {

	struct RiffSubGateSpec {
		float offsetFrac = 0.5f;
		float beatOffset = 0.0f;
		BuildWallKind kind = BuildWallKind::PartialSimpleSub;
		music::GateGroupRole role = music::GateGroupRole::QuarterAnchor;
		music::BuildLaneStyle style = music::BuildLaneStyle::Straight;
		bool rightSide = false;
		uint8_t subdivisionIndex = 1u;
		uint8_t clusterIndex = 0u;
		uint8_t clusterTotal = 1u;
		uint8_t midiNote = 0u;
		uint8_t velocity = 108u;
		bool palmMute = false;
		bool active = false;
	};

	struct RiffWallPlan {
		int safeSlot = 0;
		int complexSlot = 2;
		int extraSlot = -1;
		BuildGateLaneKind extraKind = BuildGateLaneKind::ChordShift;
		bool hasLeadFlourishLane = false;

		uint8_t safeMidiNote = 0u;
		uint8_t complexMidiNote = 0u;
		uint8_t extraMidiNote = 0u;
		uint8_t safeVelocity = 110u;
		uint8_t complexVelocity = 114u;
		uint8_t extraVelocity = 116u;
		bool safePalmMute = false;
		bool complexPalmMute = false;
		bool extraPalmMute = false;
		music::GateGroupRole safeRole = music::GateGroupRole::QuarterAnchor;
		music::GateGroupRole complexRole = music::GateGroupRole::ChugCluster;
		music::GateGroupRole extraRole = music::GateGroupRole::HeavyChord;

		music::BuildBarPlan barPlan{};
		std::array<RiffSubGateSpec, 8> subGates{};
		int subGateCount = 0;
	};

	// Cross-genre Lock-In / Evolution Bridge riff-building planner and live pattern recorder.
	class RiffBuilder {
	public:
		void BeginBuild(music::GenreId genre, int totalWalls, bool isEvolutionBridge) noexcept;
		void BeginBuild(music::GenreId genre,
						music::Key key,
						const music::ChordProgression& prog,
						int totalWalls,
						bool isEvolutionBridge,
						uint32_t seed = 0x52494646u) noexcept;

		RiffWallPlan PlanWall(int wallNumber) const noexcept;

		void RecordGateChoice(int wallNumber,
							  uint8_t subdivisionIndex,
							  BuildGateLaneKind kind,
							  bool onBeat) noexcept;

		void RecordGateNote(int wallNumber,
							float beatOffset,
							uint8_t midiNote,
							BuildGateLaneKind kind,
							bool palmMute,
							bool onBeat) noexcept;

		const music::RecordedRiffPattern& RecordedRiff() const noexcept { return recordedRiff_; }
		bool HasCustomRiff() const noexcept { return recordedRiff_.HasCustomRhythm(); }
		bool TookLeadFlourish() const noexcept { return recordedRiff_.hasLeadFlourish; }
		int RecordedGateCount() const noexcept { return recordedGateCount_; }
		music::GenreId Genre() const noexcept { return genre_; }
		int TotalWalls() const noexcept { return totalWalls_; }
		bool IsEvolutionBridge() const noexcept { return isEvolutionBridge_; }

	private:
		music::GenreId genre_ = music::GenreId::DarkTechno;
		music::Key key_{ music::PitchClass::D, music::ScaleType::Phrygian };
		music::ChordProgression prog_{};
		uint32_t seed_ = 0x52494646u;
		int totalWalls_ = kLockInInitialWalls;
		bool isEvolutionBridge_ = false;
		int recordedGateCount_ = 0;
		music::RecordedRiffPattern recordedRiff_{};
	};

} // namespace game

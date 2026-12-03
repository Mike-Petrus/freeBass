#pragma once

#include "game/arena_rules.h"
#include "music_core/music_core.h"

#include <array>
#include <cstdint>

namespace game {

	struct RiffSubGateSpec {
		float offsetFrac = 0.5f;
		BuildWallKind kind = BuildWallKind::PartialSimpleSub;
		bool rightSide = false;
		uint8_t subdivisionIndex = 1u;
		uint8_t clusterIndex = 0u;
		uint8_t clusterTotal = 1u;
		bool active = false;
	};

	struct RiffWallPlan {
		int safeSlot = 0;
		int complexSlot = 2;
		int extraSlot = -1;
		BuildGateLaneKind extraKind = BuildGateLaneKind::ChordShift;
		bool hasLeadFlourishLane = false;
		std::array<RiffSubGateSpec, 8> subGates{};
		int subGateCount = 0;
	};

	// Cross-genre Lock-In / Evolution Bridge riff-building planner and live pattern recorder.
	class RiffBuilder {
	public:
		void BeginBuild(music::GenreId genre, int totalWalls, bool isEvolutionBridge) noexcept;

		RiffWallPlan PlanWall(int wallNumber) const noexcept;

		void RecordGateChoice(int wallNumber,
							  uint8_t subdivisionIndex,
							  BuildGateLaneKind kind,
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
		int totalWalls_ = kLockInInitialWalls;
		bool isEvolutionBridge_ = false;
		int recordedGateCount_ = 0;
		music::RecordedRiffPattern recordedRiff_{};
	};

} // namespace game

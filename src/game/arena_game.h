#pragma once

#include "audio_engine/audio_engine.h"
#include "game/arena_rules.h"
#include "game/enemy_system.h"
#include "game/input_state.h"
#include "game/riff_builder.h"
#include "game/special_system.h"
#include "game/vfx_renderer.h"
#include "music_core/music_core.h"

#include <array>
#include <cstdint>

namespace game {

	// Vertical-scrolling music-reactive arcade simulation cleanly separated from rendering.
	class ArenaGame {
	public:
		static constexpr int kMaxShields = 4;

		explicit ArenaGame(audio::AudioEngine& audioEngine) noexcept;

		void Reset(VfxRenderer& vfx) noexcept;
		void Update(float dt,
					const InputState& input,
					const audio::AudioTelemetry& telemetry,
					VfxRenderer& vfx) noexcept;

		void Render(Framebuffer& fb,
					Depthbuffer& db,
					VfxRenderer& vfx,
					const audio::AudioTelemetry& telemetry,
					float elapsedSeconds) const noexcept;

		void SetActiveKey(music::Key key) noexcept { activeKey_ = key; }
		void SetChordDegree(int degree) noexcept { chordDegree_ = degree; }
		int ChordDegree() const noexcept { return chordDegree_; }
		void SetBpm(double bpm) noexcept { bpm_ = bpm; }
		void SetActiveGenre(music::GenreId genre, VfxRenderer& vfx) noexcept;
		void TriggerTestBreakdown(VfxRenderer& vfx) noexcept;
		void TriggerSignatureBreak(VfxRenderer& vfx) noexcept;
		void TriggerUnisonBreak(VfxRenderer& vfx) noexcept;
		void NotifyBuildAudition(VfxRenderer& vfx, bool enteredBuild, uint8_t stageOrUnlock) noexcept;
		void OnPaletteChanged(VfxRenderer& vfx) noexcept;

		// Clean inspection & deterministic simulation helpers
		int Shields() const noexcept { return shields_; }
		ArenaPlayMode PlayMode() const noexcept { return playMode_; }
		int BuildWallsResolved() const noexcept { return buildWallsResolved_; }
		int SwitchBonusStreak() const noexcept { return switchBonusStreak_; }
		int ActiveProjectileCount() const noexcept;
		int ActiveUnisonLaserCount() const noexcept;
		int ActiveUnisonMissileCount() const noexcept;
		int ActiveBarrierCount() const noexcept;
		int ActiveBuildWallCount() const noexcept;
		int ActiveEnemyCount() const noexcept { return enemies_.ActiveEnemyCount(); }
		int ActiveEnemyBoltCount() const noexcept { return enemies_.ActiveBoltCount(); }
		const EnemySystem& Enemies() const noexcept { return enemies_; }
		void SpawnSwarmDroneAt(float x, float y, int hp = 1) noexcept;
		void SpawnFlankSkimmerAt(float x, float y, int hp = 2) noexcept;
		void SpawnBeatTurretAt(float x, float y, int hp = 4, float hoverY = 4.4f) noexcept;
		float FirstActiveUnisonLaserTelegraph() const noexcept;
		float FirstActiveUnisonMissileTelegraph() const noexcept;
		float ComputeMaxUnisonSafeCorridorFraction() const noexcept;
		void SpawnPhaseSweepBarrierImmediate(float startY,
											 float warningSec = 0.0f,
											 float gapCenterX = 2.6f,
											 float gapHalfWidth = 1.48f) noexcept;
		void SpawnBreakdownCoreAt(float x, float y, int hp = 4) noexcept;
		void SpawnUnisonBreakCoreAt(float x, float y, int hp = 5) noexcept;
		void SpawnHeavyJuggernautAt(float x, float y, int hp = 7) noexcept;
		void SpawnSweepingSentinelAt(float anchorX, float y, float sweepAmp = 2.4f, float phaseOffset = 0.0f) noexcept;
		int ActiveSentinelCount() const noexcept;
		float GetFirstSentinelX() const noexcept;
		void SpawnBezierModRailImmediate(BezierPoint2D p0,
										 BezierPoint2D p1,
										 BezierPoint2D p2,
										 BezierPoint2D p3) noexcept;
		void SpawnChainedBezierRailsImmediate(int segmentCount = 2) noexcept;
		int ActiveRailCount() const noexcept;
		bool IsRailLocked() const noexcept { return railLocked_; }
		float LockedRailProgress() const noexcept;
		int LockedRailChainIndex() const noexcept;
		float LockedRailChainProgress() const noexcept;
		void EnterLockInBuildMode(VfxRenderer& vfx, bool evolveNewRiff) noexcept;
		void EnterEvolutionBridgeMode(VfxRenderer& vfx) noexcept;
		void EnterFreeFlightForTest(VfxRenderer& vfx) noexcept;
		void HandleLockInHotkey(VfxRenderer& vfx) noexcept;
		bool HandleSpawnRailHotkey(VfxRenderer& vfx) noexcept;
		bool HandleInstantSpecialChargeHotkey(VfxRenderer& vfx) noexcept;
		int ActiveBreakdownCoreCount() const noexcept;
		void SpawnOrbAt(float x, float y, OrbTier tier) noexcept;
		int ActiveOrbCount(OrbTier tier) const noexcept;
		int ActiveClearingRailEffectCount() const noexcept;
		uint8_t BreakdownPhase() const noexcept { return lastBreakdownPhase_; }
		bool IsHyperCalloutActive() const noexcept { return hyperCalloutTimer_ > 0.0f; }
		void SpawnBuildGateWallImmediate(int wallNumber,
										 float y,
										 int safeSlot,
										 int complexSlot,
										 int chordSlot = -1,
										 BuildGateLaneKind extraKind = BuildGateLaneKind::ChordShift) noexcept;
		void SpawnLeadFlourishWallImmediate(int wallNumber, float y, int safeSlot, int complexSlot, int flourishSlot) noexcept;
		void SpawnPartialSubGateImmediate(int wallNumber,
										  float y,
										  bool isComplex,
										  bool rightSide,
										  uint8_t subdivisionIndex,
										  BuildWallKind overrideKind = BuildWallKind::FullDownbeat,
										  uint8_t clusterIndex = 0u,
										  uint8_t clusterTotal = 1u) noexcept;
		void SpawnReLockEvolutionRingAt(float x, float y) noexcept;
		void SpawnSpecialCoreAt(float x, float y) noexcept;
		void GrantProgressionForTest(int progressPoints, float breakdownChargeBonus, VfxRenderer& vfx) noexcept;
		const RiffBuilder& ActiveRiffBuilder() const noexcept { return riffBuilder_; }
		const SpecialSystem& Special() const noexcept { return specialSystem_; }
		float CurrentScrollSpeedMultiplier() const noexcept { return specialSystem_.ScrollSpeedMultiplier(); }
		float FirstChainSegmentGapDistance() const noexcept;
		bool IsRelockRingActive() const noexcept { return relockRing_.active; }
		float RelockRingX() const noexcept { return relockRing_.x; }
		float RelockRingY() const noexcept { return relockRing_.y; }
		float RelockRingVx() const noexcept { return relockRing_.vx; }
		float RelockRingRadius() const noexcept { return relockRing_.radius; }
		float RelockRingRemainingLife() const noexcept { return relockRing_.active ? std::max(0.0f, relockRing_.lifetime - relockRing_.age) : 0.0f; }
		bool LastUnlockLockedCustomRiff() const noexcept { return lastUnlockLockedCustomRiff_; }
		bool IsEvolutionBridge() const noexcept { return isEvolutionBridge_; }
		int ActiveBuildTargetWalls() const noexcept { return activeBuildTargetWalls_; }
		int BuildRhythmHits() const noexcept { return buildRhythmHits_; }
		int EvolutionCount() const noexcept { return evolutionCount_; }
		void SetEvolutionCountForTest(int count) noexcept { evolutionCount_ = (count > 0) ? count : 0; }
		void SetInvulnerableForTest(float seconds) noexcept { invulnTimer_ = (seconds > 0.0f) ? seconds : 0.0f; }
		bool LastRailChainWasPerfect() const noexcept { return lastRailChainWasPerfect_; }
		bool AllActiveUnisonLasersAreVertical() const noexcept;
		bool AllActiveUnisonMissilesAreVertical() const noexcept;

		float PlayerX() const noexcept { return playerX_; }
		float PlayerY() const noexcept { return playerY_; }
		bool IsGameOver() const noexcept { return gameOver_; }
		int Combo() const noexcept { return combo_; }
		uint8_t IntensityLayer() const noexcept { return activeLayer_; }
		int ActiveMultiplier() const noexcept { return progression_.ActiveMultiplier(); }
		int64_t Score() const noexcept { return progression_.score; }
		bool InBreakdown() const noexcept { return progression_.inBreakdown; }

	private:
		struct Projectile {
			float x = 0.0f;
			float y = 0.0f;
			float vx = 0.0f;
			float vy = 0.0f;
			float life = 0.0f;
			int damage = 1;
			int pierceRemaining = 0;
			bool beatSynced = false;
			bool overclocked = false;
			bool piercing = false;
			bool active = false;
		};

		struct MelodicOrb {
			float x = 0.0f;
			float y = 0.0f;
			float vx = 0.0f;
			float spin = 0.0f;
			int scaleOffset = 0;
			int choiceGroupId = 0;
			OrbTier tier = OrbTier::Standard;
			bool active = false;
		};

		struct RhythmGate {
			float centerX = 0.0f;
			float y = 0.0f;
			float gapHalfW = 1.42f;
			int targetChordDegree = 0;
			int choiceGroupId = 0;
			int seqGroupId = 0;
			int seqStepIndex = 0;
			int seqTotalSteps = 1;
			uint32_t accentColor = 0xFF34B8FFu;
			bool cleared = false;
			bool hitPylon = false;
			bool missedEvaluated = false;
			bool active = false;
		};

		struct DroneTunnel {
			float centerX = 0.0f;
			float topY = 0.0f;
			float bottomY = 0.0f;
			float halfWidth = 1.18f;
			float length = 6.8f;
			float distanceRidden = 0.0f;
			float scoreTickAccum = 0.0f;
			float sparkAccum = 0.0f;
			int chordDegree = 0;
			int choiceGroupId = 0;
			bool playerInside = false;
			bool completed = false;
			bool missedEvaluated = false;
			bool active = false;
		};

		struct ChoiceGroup {
			int id = 0;
			bool isTypeB = false;
			bool gateOrTunnelTaken = false;
			int altOrbsCollected = 0;
			bool active = false;
		};

		struct HazardShard {
			float x = 0.0f;
			float y = 0.0f;
			float vx = 0.0f;
			float rot = 0.0f;
			float rotSpeed = 2.0f;
			float scrollSpeedMul = 1.12f;
			int hp = 2;
			bool grazed = false;
			bool active = false;
		};

		enum class TargetKind : uint8_t {
			HarmonicCore = 0,
			BreakdownCore,
			ArpPrism,
			RiffFillNode,
			HeavyJuggernaut,
			UnisonBreakCore
		};

		struct HarmonicCore {
			float x = 0.0f;
			float y = 0.0f;
			float rotX = 0.0f;
			float rotY = 0.0f;
			int hp = 5;
			int maxHp = 5;
			bool isOctahedron = false;
			TargetKind kind = TargetKind::HarmonicCore;
			float hitFlash = 0.0f;
			bool grazed = false;
			bool dashRammed = false;
			bool active = false;

			bool IsBreakdownCore() const noexcept { return kind == TargetKind::BreakdownCore; }
			bool IsHeavyJuggernaut() const noexcept { return kind == TargetKind::HeavyJuggernaut; }
			bool IsUnisonBreakCore() const noexcept { return kind == TargetKind::UnisonBreakCore; }
		};

		struct PulseMine {
			float x = 0.0f;
			float y = 0.0f;
			float vx = 0.0f;
			float rotX = 0.0f;
			float rotY = 0.0f;
			float hitFlash = 0.0f;
			float scrollSpeedMul = 0.72f;
			int hp = 2;
			bool active = false;
		};

		struct SweepingSentinel {
			float anchorX = 0.0f;
			float x = 0.0f;
			float prevX = 0.0f;
			float y = 0.0f;
			float sweepAmp = 2.4f;
			float phaseOffset = 0.0f;
			float scrollSpeedMul = 0.90f;
			float hitFlash = 0.0f;
			int hp = 2;
			bool grazed = false;
			bool active = false;
		};

		struct BezierModRail {
			BezierPoint2D p0{};
			BezierPoint2D p1{};
			BezierPoint2D p2{};
			BezierPoint2D p3{};
			float riderT = 0.0f;
			float riderSpeedT = 0.85f;
			float scoreTickAccum = 0.0f;
			float sparkAccum = 0.0f;
			int choiceGroupId = 0;
			int chainId = 0;
			int chainIndex = 0;
			int chainTotal = 1;
			int nextRailSlot = -1;
			bool playerLocked = false;
			bool completed = false;
			bool active = false;
		};

		struct ClearingRailEffect {
			BezierPoint2D p0{};
			BezierPoint2D p1{};
			BezierPoint2D p2{};
			BezierPoint2D p3{};
			float timer = 0.0f;
			float duration = 0.45f;
			float cascadeNextT = 0.0f;
			bool perfectChain = false;
			bool active = false;
		};

		struct BuildGateWall {
			float y = 0.0f;
			float halfThickness = 0.36f;
			int wallNumber = 1; // 1..6
			BuildWallKind wallKind = BuildWallKind::FullDownbeat;
			float spanMinX = -kArenaHalfW;
			float spanMaxX = kArenaHalfW;
			uint8_t subdivisionIndex = 0u;
			uint8_t clusterIndex = 0u;
			uint8_t clusterTotal = 1u;
			float noteBeatOffset = 0.0f;
			bool complexSideIsRight = true;
			std::array<BuildWallLane, 3> lanes{};
			std::array<uint8_t, 3> laneMidiNotes{};
			std::array<uint8_t, 3> laneVelocities{ 110u, 110u, 110u };
			std::array<bool, 3> lanePalmMute{};
			std::array<music::GateGroupRole, 3> laneRoles{
				music::GateGroupRole::QuarterAnchor,
				music::GateGroupRole::HeavyChord,
				music::GateGroupRole::ChugCluster
			};
			int laneCount = 0;
			bool resolved = false;
			bool passedCleanly = false;
			int passedLaneIndex = -1;
			bool active = false;
		};

		struct ReLockEvolutionRing {
			float x = 0.0f;
			float y = 0.0f;
			float vx = 0.0f;
			float vy = 0.0f;
			float radius = 1.05f;
			float pulse = 0.0f;
			float age = 0.0f;
			float lifetime = 6.5f;
			bool active = false;
		};

		struct UnisonLaser {
			float x0 = 0.0f;
			float y0 = 0.0f;
			float x1 = 0.0f;
			float y1 = 0.0f;
			float telegraphTimer = 0.85f;
			float telegraphDuration = 0.85f;
			float activeTimer = 0.18f;
			float fadeTimer = 0.14f;
			bool hitPlayer = false;
			bool grazed = false;
			bool active = false;
		};

		struct UnisonMissile {
			float x = 0.0f;
			float y = 0.0f;
			float vx = 0.0f;
			float vy = 0.0f;
			float angle = 0.0f;
			float telegraphTimer = 0.0f;
			float telegraphDuration = 0.45f;
			float life = 3.2f;
			bool grazed = false;
			bool active = false;
		};

		struct PowerUpPickup {
			float x = 0.0f;
			float y = 0.0f;
			float spin = 0.0f;
			PowerUpType type = PowerUpType::Overclock;
			bool active = false;
		};

		struct DashAfterimage {
			float x = 0.0f;
			float y = 0.0f;
			float angle = 0.0f;
			float age = 0.0f;
			float lifetime = 0.25f;
			bool beatSynced = false;
			bool active = false;
		};

		struct PhaseSweepBarrier {
			float y = 0.0f;
			float halfThickness = 0.34f;
			float gapCenterX = 0.0f;
			float gapHalfWidth = 1.48f;
			float gapFlashTimer = 0.0f;
			float warningTimer = 0.0f;
			float warningDuration = 0.45f;
			float speedMul = 1.05f;
			bool weaved = false;
			bool shattered = false;
			bool hitPlayer = false;
			bool active = false;

			bool IsWarning() const noexcept { return warningTimer > 0.0f; }
		};

		void OnBeatStep(uint64_t step, VfxRenderer& vfx) noexcept;
		void AddCombo(int amount) noexcept;
		void ApplyDamage(VfxRenderer& vfx) noexcept;
		void SyncAudioLayer() noexcept;
		void AdvanceProgression(int progressPoints, float breakdownChargeBonus, VfxRenderer& vfx) noexcept;
		void ShowBanner(const char* text, uint32_t color, float duration = 1.8f) noexcept;
		void HandleGateCompleted(VfxRenderer& vfx, int choiceGroupId) noexcept;
		void HandleGateOrTunnelMissed(int choiceGroupId) noexcept;
		int AllocateChoiceGroup(bool isTypeB) noexcept;
		int AllocateGateSequence(int steps) noexcept;
		void MarkChoiceGroupGateTaken(int choiceGroupId) noexcept;
		void MarkChoiceGroupOrbCollected(int choiceGroupId) noexcept;
		void StartBreakdownRound(VfxRenderer& vfx) noexcept;
		void FinishBreakdownRound(VfxRenderer& vfx) noexcept;
		void UpdateDroneAudio(bool insideAnyTunnel, int degree, float swellTarget) noexcept;
		void DetonatePulseMine(PulseMine& mine, VfxRenderer& vfx) noexcept;
		void ShatterTarget(HarmonicCore& target, VfxRenderer& vfx, float beatPhase = 0.25f) noexcept;
		bool AwardOnBeatBonus(float beatPhase, int baseScore, float worldX, float worldY, VfxRenderer& vfx) noexcept;
		void ClearPhaseScopedEntities(bool clearBuildWalls,
									  bool clearCombatEntities,
									  bool clearUnisonHazards,
									  VfxRenderer& vfx,
									  bool spawnParticles) noexcept;
		void ApplyEnemyEvents(const EnemyFrameEvents& ev, VfxRenderer& vfx, float beatPhase) noexcept;
		void TriggerUnlockDrop(VfxRenderer& vfx) noexcept;
		void SpawnBuildGateWallAuto(int wallNumber) noexcept;
		void SpawnUnisonSyncedAttack(VfxRenderer& vfx) noexcept;
		void DissolveInvalidBreakdownCores(VfxRenderer& vfx) noexcept;
		void SpawnClearingRailEffect(const BezierModRail& rail, bool perfectChain, VfxRenderer& vfx) noexcept;
		float NextRand01() noexcept;

		void SpawnProjectile(float x,
							 float y,
							 float dirX,
							 float dirY,
							 int damage,
							 float speed,
							 bool beatSynced,
							 bool overclocked,
							 bool piercing = false) noexcept;
		void SpawnOrb(float x, float y, float vx, int scaleOffset, int choiceGroupId = 0, OrbTier tier = OrbTier::Standard) noexcept;
		void SpawnGate(float centerX, float y, float gapHalfW, int targetChordDegree, int choiceGroupId = 0, int seqGroupId = 0, int seqStepIndex = 0, int seqTotalSteps = 1, uint32_t accentColor = 0xFF34B8FFu) noexcept;
		void SpawnStaggeredChordGates(int choiceGroupId) noexcept;
		void SpawnTunnel(float centerX, float bottomY, float length, float halfWidth, int chordDegree, int choiceGroupId = 0) noexcept;
		void SpawnShard(float x, float y, float vx, float rotSpeed, float scrollSpeedMul = 1.12f) noexcept;
		void SpawnTarget(float x, float y, TargetKind kind, bool octahedron, int hp) noexcept;
		void SpawnPulseMine(float x, float y, float vx, float scrollSpeedMul = 0.72f) noexcept;
		void SpawnSweepingSentinel(float anchorX, float y, float sweepAmp, float phaseOffset, float scrollSpeedMul = 0.90f) noexcept;
		void SpawnBezierModRail(int choiceGroupId) noexcept;
		void SpawnPowerUp(float x, float y, PowerUpType type) noexcept;
		void SpawnPhaseSweepBarrier(float warningDurationSec) noexcept;
		void SpawnAfterimage(float x, float y, float angle, bool beatSynced) noexcept;

		void RenderHud(Framebuffer& fb, const VfxRenderer& vfx, const audio::AudioTelemetry& telemetry, float elapsedSeconds) const noexcept;

		audio::AudioEngine& audio_;
		music::GenreId activeGenre_ = music::GenreId::DarkTechno;
		music::Key activeKey_{ music::PitchClass::D, music::ScaleType::Phrygian };
		int chordDegree_ = 0;
		double bpm_ = 132.0;

		// Player state
		float playerX_ = 0.0f;
		float playerY_ = -4.8f;
		float playerVx_ = 0.0f;
		float playerVy_ = 0.0f;
		float aimX_ = 0.0f;
		float aimY_ = 1.0f;
		float playerAngle_ = 0.0f;

		int shields_ = kMaxShields;
		bool gameOver_ = false;
		float invulnTimer_ = 0.0f;
		float shootCooldown_ = 0.0f;
		float dashCooldown_ = 0.0f;
		float dashTimer_ = 0.0f;
		float dashDirX_ = 0.0f;
		float dashDirY_ = 0.0f;
		bool dashBeatSynced_ = false;
		float afterimageAccum_ = 0.0f;

		int combo_ = 0;
		float comboDecayGrace_ = 0.0f;
		float comboDecayTick_ = 0.0f;
		uint8_t activeLayer_ = 0;
		uint8_t lastSentLayer_ = 255u;

		TrackProgressionState progression_{};
		PowerUpState powerUpState_{};
		bool droneActive_ = false;
		int droneDegree_ = 0;
		float droneSwell_ = 0.0f;
		float droneUpdateAccum_ = 0.0f;

		bool railLocked_ = false;
		int lockedRailIndex_ = -1;
		float railAudioAccum_ = 0.0f;
		double sentinelBeatClock_ = 0.0;

		bool breakdownRoundActive_ = false;
		bool breakdownSeenInTelemetry_ = false;
		uint8_t lastBreakdownPhase_ = 0u;
		uint8_t lastArrangementPhase_ = 0u;
		uint8_t lastSigBreakActive_ = 0u;
		uint8_t lastSongMode_ = 1u;
		double breakdownFallbackBeats_ = 0.0;
		float breakdownProgressDisplay_ = 0.0f;

		std::array<char, 32> bannerText_{};
		uint32_t bannerColor_ = 0xFFFFFFFFu;
		float bannerTimer_ = 0.0f;
		float bannerDuration_ = 1.8f;

		float damageFlash_ = 0.0f;
		float beatDashFlash_ = 0.0f;
		float beatDiamondFlash_ = 0.0f;
		float onBeatCalloutTimer_ = 0.0f;
		float shakeTimer_ = 0.0f;
		float shakeMagnitude_ = 0.0f;

		ArenaPlayMode playMode_ = ArenaPlayMode::LockInBuild;
		bool isEvolutionBridge_ = false;
		int activeBuildTargetWalls_ = kLockInInitialWalls;
		int evolutionCount_ = 0;
		int buildWallsSpawned_ = 0;
		int buildWallsResolved_ = 0;
		int buildRhythmHits_ = 0;
		int lastSubGateSide_ = -1;
		int lastBuildLaneSlot_ = -1;
		int switchBonusStreak_ = 0;
		uint64_t nextBuildWallStep_ = 0;
		uint32_t freeFlightSteps_ = 0;
		uint32_t nextRelockSpawnStep_ = 288u;
		uint32_t nextRailSpawnStep_ = 176u;
		bool relockRingPendingAfterBreakdown_ = false;
		bool unisonBreakActive_ = false;
		float hyperCalloutTimer_ = 0.0f;
		float hyperCalloutX_ = 0.0f;
		float hyperCalloutY_ = 0.0f;
		uint32_t lastUnisonHitCounter_ = 0u;
		bool hasUnisonHitBaseline_ = false;
		uint32_t unisonAttackToggle_ = 0u;
		float unisonTopMuzzleFlash_ = 0.0f;
		int nextRailChainId_ = 1;
		bool lastRailChainWasPerfect_ = false;
		int railChainTargetSlot_ = -1;
		float railChainCaptureTimer_ = 0.0f;
		bool railChainFromDash_ = false;
		bool railChainDashBeatSynced_ = false;

		uint64_t lastGlobalStep_ = 0;
		bool hasStepBaseline_ = false;
		float prevBeatPhase_ = 0.0f;
		bool beatStepPulsePending_ = false;
		double fallbackStepAccum_ = 0.0;
		uint64_t fallbackStepCounter_ = 0;
		uint32_t rngState_ = 0xCAFEBABEu;
		int orbWavePhase_ = 0;
		float phraseCenterX_ = 0.0f;
		float phraseDir_ = 1.0f;
		uint32_t phraseCounter_ = 0;
		int nextChoiceGroupId_ = 1;
		int nextSeqGroupId_ = 1;
		uint64_t nextPhraseStep_ = 0;
		uint32_t phrasesSincePowerUp_ = 0;
		uint32_t phrasesSinceBarrier_ = 0;
		uint32_t phrasesSinceSpecialCore_ = 0;
		uint32_t coreHitMelodyStep_ = 0;
		uint8_t activeArpMotif_ = 0;
		uint32_t powerUpPhraseCooldown_ = 0;

		std::array<Projectile, 64> projectiles_{};
		std::array<MelodicOrb, 64> orbs_{};
		std::array<RhythmGate, 20> gates_{};
		std::array<DroneTunnel, 6> tunnels_{};
		std::array<ChoiceGroup, 8> choiceGroups_{};
		std::array<ChordGateSequenceState, 6> gateSequences_{};
		std::array<HazardShard, 64> shards_{};
		std::array<HarmonicCore, 16> cores_{};
		std::array<PulseMine, 12> mines_{};
		std::array<SweepingSentinel, 12> sentinels_{};
		std::array<BezierModRail, 6> rails_{};
		std::array<ClearingRailEffect, 6> clearingRails_{};
		std::array<PowerUpPickup, 8> powerUps_{};
		std::array<PhaseSweepBarrier, 4> barriers_{};
		std::array<DashAfterimage, 12> afterimages_{};
		std::array<BuildGateWall, 48> buildWalls_{};
		ReLockEvolutionRing relockRing_{};
		std::array<UnisonLaser, 8> unisonLasers_{};
		std::array<UnisonMissile, 16> unisonMissiles_{};
		EnemySystem enemies_{};
		RiffBuilder riffBuilder_{};
		SpecialSystem specialSystem_{};
		bool lastUnlockLockedCustomRiff_ = false;
	};

} // namespace game

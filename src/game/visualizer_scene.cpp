#include "game/visualizer_scene.h"

#include <algorithm>
#include <array>

namespace game {

	namespace {

		constexpr std::array<music::ScaleType, 6> kCycleScales = {
			music::ScaleType::NaturalMinor,
			music::ScaleType::Dorian,
			music::ScaleType::Phrygian,
			music::ScaleType::MinorPentatonic,
			music::ScaleType::HarmonicMinor,
			music::ScaleType::PhrygianDominant
		};

	} // namespace

	VisualizerScene::VisualizerScene(audio::AudioEngine& audioEngine, int screenWidth, int screenHeight)
		: audio_(audioEngine),
		  vfx_(screenWidth, screenHeight),
		  arena_(audioEngine) {
		input_.Init();
	}

	void VisualizerScene::Shutdown() {
		input_.Shutdown();
	}

	const char* VisualizerScene::Name() const {
		return "Visualizer Arena";
	}

	void VisualizerScene::HandleEvent(const SDL_Event& event) {
		input_.HandleEvent(event);

		if (event.type != SDL_EVENT_KEY_DOWN) {
			return;
		}

		const SDL_Keycode key = event.key.key;
		const bool isRepeat = event.key.repeat;

		if (!isRepeat && key >= SDLK_1 && key <= SDLK_6) {
			chordDegree_ = static_cast<int>(key - SDLK_1);
			arena_.SetChordDegree(chordDegree_);
			audio_.SetChordDegree(chordDegree_);
			audio_.TriggerQuantizedChordStab(chordDegree_, music::GridDivision::Eighth);
			return;
		}

		switch (key) {
		case SDLK_TAB:
			if (!isRepeat) {
				drumPresetIndex_ = (drumPresetIndex_ + 1u) % audio::AudioEngine::kDrumPresetCount;
				audio_.SetDrumPreset(drumPresetIndex_);
			}
			break;

		case SDLK_K:
			if (!isRepeat) {
				scaleIndex_ = (scaleIndex_ + 1u) % kCycleScales.size();
				const music::Key newKey{ music::PitchClass::D, kCycleScales[scaleIndex_] };
				arena_.SetActiveKey(newKey);
				audio_.SetKey(newKey);
			}
			break;

		case SDLK_UP:
			bpm_ = std::clamp(bpm_ + 4.0, music::BpmClock::kMinBpm, music::BpmClock::kMaxBpm);
			arena_.SetBpm(bpm_);
			audio_.SetBpm(bpm_);
			break;

		case SDLK_DOWN:
			bpm_ = std::clamp(bpm_ - 4.0, music::BpmClock::kMinBpm, music::BpmClock::kMaxBpm);
			arena_.SetBpm(bpm_);
			audio_.SetBpm(bpm_);
			break;

		case SDLK_P:
			if (!isRepeat) {
				playing_ = !playing_;
				audio_.SetPlaying(playing_);
			}
			break;

		case SDLK_V:
			if (!isRepeat) {
				vfx_.CycleWingMode();
			}
			break;

		case SDLK_C:
			if (!isRepeat) {
				vfx_.CyclePalette();
				arena_.OnPaletteChanged(vfx_);
			}
			break;

		case SDLK_G:
			if (!isRepeat) {
				genreIndex_ = (genreIndex_ + 1u) % music::kGenreCount;
				const music::GenreId nextGenre = music::GenreFromIndex(genreIndex_);
				const music::GenrePack& pack = music::GetGenrePack(nextGenre);
				bpm_ = pack.bpm;
				chordDegree_ = pack.Section(music::SongSection::MainGroove).progression.DegreeAt(0);
				audio_.SetGenre(nextGenre);
				arena_.SetActiveGenre(nextGenre, vfx_);
			}
			break;

		case SDLK_B:
			if (!isRepeat) {
				arena_.TriggerTestBreakdown(vfx_);
			}
			break;

		case SDLK_N:
			if (!isRepeat) {
				arena_.TriggerSignatureBreak(vfx_);
			}
			break;

		case SDLK_U:
			if (!isRepeat) {
				arena_.TriggerUnisonBreak(vfx_);
			}
			break;

		case SDLK_L:
			if (!isRepeat) {
				const audio::AudioTelemetry tel = audio_.ReadTelemetry();
				if (tel.songMode != static_cast<uint8_t>(music::SongMode::LockInBuild)) {
					auditionBuildStep_ = 0u;
					audio_.EnterLockInBuild(true);
					arena_.NotifyBuildAudition(vfx_, true, 0u);
				} else {
					++auditionBuildStep_;
					const music::BuildLaneStyle style = ((auditionBuildStep_ & 1u) != 0u)
						? music::BuildLaneStyle::Complex
						: music::BuildLaneStyle::Straight;
					audio_.CommitBuildGate(style, true);
					const uint8_t nextStage = (tel.buildStage >= 3u)
						? 4u
						: static_cast<uint8_t>(tel.buildStage + 1u);
					arena_.NotifyBuildAudition(vfx_, false, nextStage);
				}
			}
			break;

		default:
			break;
		}
	}

	void VisualizerScene::Update(float deltaTime, const bool* keyState) {
		const audio::AudioTelemetry telemetry = audio_.ReadTelemetry();
		chordDegree_ = arena_.ChordDegree();

		math::Vec3f playerScreen{
			static_cast<float>(vfx_.Camera().ScreenWidth()) * 0.5f,
			static_cast<float>(vfx_.Camera().ScreenHeight()) * 0.7f,
			0.0f
		};
		vfx_.Camera().WorldToScreen(math::Vec3f{ arena_.PlayerX(), arena_.PlayerY(), 0.0f }, playerScreen);

		const InputState input = input_.Poll(keyState, playerScreen.x, playerScreen.y);
		const double activeBpm = (telemetry.bpm >= 40.0) ? telemetry.bpm : bpm_;
		vfx_.UpdateBackdrop(std::clamp(deltaTime, 0.0f, 0.05f), activeBpm, telemetry);
		arena_.Update(deltaTime, input, telemetry, vfx_);
	}

	void VisualizerScene::Render(Framebuffer& fb, Depthbuffer& db, float elapsedSeconds) {
		const audio::AudioTelemetry telemetry = audio_.ReadTelemetry();
		arena_.Render(fb, db, vfx_, telemetry, elapsedSeconds);
	}

} // namespace game

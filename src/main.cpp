#include "audio_engine/audio_engine.h"
#include "audio_engine/dj_audio_engine.h"
#include "game/action_score_scene.h"
#include "game/demo_sandbox_scene.h"
#include "game/dj_audition_scene.h"
#include "game/dj_stage_scene.h"
#include "game/scene_mode.h"
#include "game/visualizer_scene.h"
#include "renderer/depthbuffer.h"
#include "renderer/framebuffer.h"
#include <SDL3/SDL.h>
#include <iostream>
#include <memory>
#include <string>
#include <string_view>

namespace {

	// Window configuration constants
	constexpr int SCREEN_WIDTH = 1280;
	constexpr int SCREEN_HEIGHT = 720;

	constexpr int BYTES_PER_PIXEL = static_cast<int>(sizeof(uint32_t));

	constexpr int TARGET_FPS = 100;
	constexpr float TARGET_FRAME_TIME = 1000.0f / TARGET_FPS;

	enum class LaunchMode {
		ActionScore = 0,
		DjStage,
		DjAudition,
		V1Visualizer,
		DemoSandbox
	};

	std::string MakeWindowTitle(const game::ISceneMode& scene) {
		return std::string("FreeBass - ") + scene.Name();
	}

} // namespace

int main(int argc, char* argv[]) {
	LaunchMode initialMode = LaunchMode::ActionScore;
	for (int i = 1; i < argc; ++i) {
		std::string_view arg(argv[i]);
		if (arg == "--action") {
			initialMode = LaunchMode::ActionScore;
		} else if (arg == "--dj") {
			initialMode = LaunchMode::DjStage;
		} else if (arg == "--audition") {
			initialMode = LaunchMode::DjAudition;
		} else if (arg == "--v1" || arg == "--visualizer") {
			initialMode = LaunchMode::V1Visualizer;
		} else if (arg == "--demo") {
			initialMode = LaunchMode::DemoSandbox;
		}
	}

	if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD)) {
		std::cerr << "SDL initialization failed: " << SDL_GetError() << std::endl;
		return -1;
	}

	SDL_Window* window = SDL_CreateWindow("FreeBass", SCREEN_WIDTH, SCREEN_HEIGHT, 0);

	if (!window) {
		std::cerr << "Failed to create window: " << SDL_GetError() << std::endl;
		SDL_Quit();
		return -1;
	}

	SDL_Renderer* renderer = SDL_CreateRenderer(window, nullptr);

	if (!renderer) {
		std::cerr << "Failed to create renderer: " << SDL_GetError() << std::endl;
		SDL_DestroyWindow(window);
		SDL_Quit();
		return -1;
	}

	SDL_Texture* texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_STREAMING, SCREEN_WIDTH, SCREEN_HEIGHT);

	if (!texture) {
		std::cerr << "Failed to create texture: " << SDL_GetError() << std::endl;
		SDL_DestroyRenderer(renderer);
		SDL_DestroyWindow(window);
		SDL_Quit();
		return -1;
	}

	Framebuffer framebuffer(SCREEN_WIDTH, SCREEN_HEIGHT);
	Depthbuffer depthbuffer(SCREEN_WIDTH, SCREEN_HEIGHT);

	// Initialize audio engines cleanly so v2 DJ Audition never overlaps v1 Visualizer.
	auto djAudioEngine = std::make_unique<audio::DjAudioEngine>();
	auto v1AudioEngine = std::make_unique<audio::AudioEngine>();
	bool djInitialized = false;
	bool v1Initialized = false;

	std::unique_ptr<game::ActionScoreScene> actionScoreScene;
	std::unique_ptr<game::DjStageScene> djStageScene;
	std::unique_ptr<game::DjAuditionScene> djAuditionScene;
	std::unique_ptr<game::VisualizerScene> visualizerScene;
	game::DemoSandboxScene demoScene(SCREEN_WIDTH, SCREEN_HEIGHT);

	const auto ensureDjAudio = [&]() {
		if (!djInitialized) {
			djAudioEngine->Init(1u);
			djInitialized = true;
		}
	};

	const auto ensureActionScoreScene = [&]() {
		ensureDjAudio();
		if (!actionScoreScene) {
			actionScoreScene = std::make_unique<game::ActionScoreScene>(*djAudioEngine, SCREEN_WIDTH, SCREEN_HEIGHT);
		}
	};

	const auto ensureDjStageScene = [&]() {
		ensureDjAudio();
		if (!djStageScene) {
			djStageScene = std::make_unique<game::DjStageScene>(*djAudioEngine, SCREEN_WIDTH, SCREEN_HEIGHT);
		}
	};

	const auto ensureDjAuditionScene = [&]() {
		ensureDjAudio();
		if (!djAuditionScene) {
			djAuditionScene = std::make_unique<game::DjAuditionScene>(*djAudioEngine, SCREEN_WIDTH, SCREEN_HEIGHT);
		}
	};

	const auto ensureV1Scene = [&]() {
		if (!v1Initialized) {
			v1AudioEngine->Init();
			v1Initialized = true;
		}
		if (!visualizerScene) {
			visualizerScene = std::make_unique<game::VisualizerScene>(*v1AudioEngine, SCREEN_WIDTH, SCREEN_HEIGHT);
		}
	};

	LaunchMode currentMode = initialMode;
	game::ISceneMode* activeScene = nullptr;

	const auto activateMode = [&](LaunchMode mode) {
		currentMode = mode;
		const bool wantsDjAudio = (mode == LaunchMode::ActionScore ||
								   mode == LaunchMode::DjStage ||
								   mode == LaunchMode::DjAudition);
		if (djInitialized) {
			djAudioEngine->SetAutoMixEnabled(mode == LaunchMode::ActionScore);
			djAudioEngine->SetPlaying(wantsDjAudio);
		}
		if (v1Initialized) {
			v1AudioEngine->SetPlaying(mode == LaunchMode::V1Visualizer);
		}

		switch (mode) {
		case LaunchMode::ActionScore:
			ensureActionScoreScene();
			actionScoreScene->OnActivated();
			djAudioEngine->SetPlaying(true);
			activeScene = actionScoreScene.get();
			break;
		case LaunchMode::DjStage:
			ensureDjStageScene();
			djAudioEngine->SetAutoMixEnabled(false);
			djAudioEngine->SetPlaying(true);
			activeScene = djStageScene.get();
			break;
		case LaunchMode::DjAudition:
			ensureDjAuditionScene();
			djAudioEngine->SetAutoMixEnabled(false);
			djAudioEngine->SetPlaying(true);
			activeScene = djAuditionScene.get();
			break;
		case LaunchMode::V1Visualizer:
			ensureV1Scene();
			v1AudioEngine->SetPlaying(true);
			activeScene = visualizerScene.get();
			break;
		case LaunchMode::DemoSandbox:
			activeScene = &demoScene;
			break;
		}
		SDL_SetWindowTitle(window, MakeWindowTitle(*activeScene).c_str());
	};

	activateMode(initialMode);

	bool running = true;
	Uint64 lastFrameTime = SDL_GetTicks();

	while (running) {
		Uint64 frameStart = SDL_GetTicks();
		float deltaTime = static_cast<float>(frameStart - lastFrameTime) * 0.001f;
		lastFrameTime = frameStart;

		SDL_Event event;

		while (SDL_PollEvent(&event)) {
			switch (event.type) {
			case SDL_EVENT_QUIT:
			case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
				running = false;
				break;

			case SDL_EVENT_KEY_DOWN:
				if (event.key.key == SDLK_ESCAPE) {
					running = false;
				} else if (event.key.key == SDLK_F1 && !event.key.repeat) {
					LaunchMode nextMode = LaunchMode::ActionScore;
					if (currentMode == LaunchMode::ActionScore) {
						nextMode = LaunchMode::DjStage;
					} else if (currentMode == LaunchMode::DjStage) {
						nextMode = LaunchMode::DjAudition;
					} else if (currentMode == LaunchMode::DjAudition) {
						nextMode = LaunchMode::V1Visualizer;
					} else if (currentMode == LaunchMode::V1Visualizer) {
						nextMode = LaunchMode::DemoSandbox;
					} else {
						nextMode = LaunchMode::ActionScore;
					}
					activateMode(nextMode);
				} else {
					activeScene->HandleEvent(event);
				}
				break;

			default:
				activeScene->HandleEvent(event);
				break;
			}
		}

		// Update active scene with continuously held keyboard state
		const bool* keys = SDL_GetKeyboardState(nullptr);
		activeScene->Update(deltaTime, keys);

		// Render active scene into CPU color & depth buffers
		float time = static_cast<float>(frameStart) * 0.001f;
		activeScene->Render(framebuffer, depthbuffer, time);

		// Upload finished CPU framebuffer to streaming SDL texture and present
		SDL_UpdateTexture(texture, nullptr, framebuffer.Data(), SCREEN_WIDTH * BYTES_PER_PIXEL);
		SDL_RenderClear(renderer);
		SDL_RenderTexture(renderer, texture, nullptr, nullptr);
		SDL_RenderPresent(renderer);

		// Frame limiting
		Uint64 frameEnd = SDL_GetTicks();
		float frameTime = static_cast<float>(frameEnd - frameStart);
		float remaining = TARGET_FRAME_TIME - frameTime;

		if (remaining > 0.0f) {
			SDL_Delay(static_cast<Uint32>(remaining));
		}
	}

	if (actionScoreScene) {
		actionScoreScene->Shutdown();
		actionScoreScene.reset();
	}
	if (djStageScene) {
		djStageScene->Shutdown();
		djStageScene.reset();
	}
	if (djAuditionScene) {
		djAuditionScene->Shutdown();
		djAuditionScene.reset();
	}
	if (visualizerScene) {
		visualizerScene->Shutdown();
		visualizerScene.reset();
	}
	if (djInitialized) {
		djAudioEngine->Shutdown();
	}
	if (v1Initialized) {
		v1AudioEngine->Shutdown();
	}

	SDL_DestroyTexture(texture);
	SDL_DestroyRenderer(renderer);
	SDL_DestroyWindow(window);
	SDL_Quit();

	return 0;
}

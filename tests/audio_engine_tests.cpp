#include "audio_engine/audio_engine.h"
#include "audio_engine/dj_audio_engine.h"
#include "audio_engine/dj_telemetry.h"
#include "audio_engine/dsp_synth.h"
#include "audio_engine/edm_synth.h"
#include "audio_engine/fft.h"
#include "audio_engine/guitar_amp.h"
#include "audio_engine/sample_bank.h"
#include "audio_engine/spsc_queue.h"
#include "audio_engine/telemetry.h"
#include "music_core/music_core.h"
#include "music_core/stage_blueprint.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <memory>
#include <numbers>
#include <thread>
#include <vector>

namespace {

	void CheckImpl(bool cond, const char* expr, const char* file, int line, int& failures) {
		if (!cond) {
			std::cerr << "FAIL: " << expr << " (" << file << ":" << line << ")\n";
			++failures;
		}
	}

} // namespace

#define CHECK(cond) CheckImpl(static_cast<bool>(cond), #cond, __FILE__, __LINE__, failures)

namespace {

	void TestSpscQueueBasicAndFullEmpty(int& failures) {
		audio::SpscQueue<int, 4> q;
		CHECK(q.Empty());
		CHECK(!q.Full());
		CHECK(q.Size() == 0);

		int popped = -1;
		CHECK(!q.Pop(popped));

		// Push exact capacity (4 elements)
		CHECK(q.Push(10));
		CHECK(q.Push(20));
		CHECK(q.Push(30));
		CHECK(q.Push(40));
		CHECK(!q.Empty());
		CHECK(q.Full());
		CHECK(q.Size() == 4);

		// Pushing when full must fail without corrupting existing contents
		CHECK(!q.Push(50));
		CHECK(!q.Push(60));
		CHECK(q.Size() == 4);

		CHECK(q.Pop(popped) && popped == 10);
		CHECK(q.Pop(popped) && popped == 20);
		CHECK(q.Size() == 2);
		CHECK(!q.Full());

		// Wraparound pushes
		CHECK(q.Push(70));
		CHECK(q.Push(80));
		CHECK(q.Full());
		CHECK(!q.Push(90));

		CHECK(q.Pop(popped) && popped == 30);
		CHECK(q.Pop(popped) && popped == 40);
		CHECK(q.Pop(popped) && popped == 70);
		CHECK(q.Pop(popped) && popped == 80);
		CHECK(q.Empty());
		CHECK(!q.Pop(popped));
	}

	void TestSpscQueueWraparoundCycles(int& failures) {
		audio::SpscQueue<uint32_t, 8> q;
		uint32_t nextWrite = 1;
		uint32_t nextRead = 1;

		for (int cycle = 0; cycle < 1500; ++cycle) {
			const int pushCount = (cycle % 5) + 1;
			for (int i = 0; i < pushCount; ++i) {
				if (q.Push(nextWrite)) {
					++nextWrite;
				}
			}

			const int popCount = (cycle % 4) + 1;
			for (int i = 0; i < popCount; ++i) {
				uint32_t val = 0;
				if (q.Pop(val)) {
					CHECK(val == nextRead);
					++nextRead;
				}
			}
		}

		// Drain remaining elements
		uint32_t val = 0;
		while (q.Pop(val)) {
			CHECK(val == nextRead);
			++nextRead;
		}
		CHECK(nextRead == nextWrite);
		CHECK(q.Empty());

		q.Reset();
		CHECK(q.Empty());
	}

	void TestSpscQueueConcurrent(int& failures) {
		constexpr uint32_t kTotalItems = 100000u;
		audio::SpscQueue<uint32_t, 64> q;

		std::thread producer([&]() {
			for (uint32_t i = 0; i < kTotalItems; ++i) {
				while (!q.Push(i)) {
					std::this_thread::yield();
				}
			}
		});

		uint32_t expected = 0;
		std::thread consumer([&]() {
			while (expected < kTotalItems) {
				uint32_t val = 0;
				if (q.Pop(val)) {
					if (val != expected) {
						CHECK(val == expected);
						return;
					}
					++expected;
				} else {
					std::this_thread::yield();
				}
			}
		});

		producer.join();
		consumer.join();
		CHECK(expected == kTotalItems);
		CHECK(q.Empty());
	}

	void TestTripleBufferTelemetry(int& failures) {
		audio::TripleBuffer<audio::AudioTelemetry> tb;
		audio::AudioTelemetry init{};
		init.bpm = 128.0;
		init.globalStep = 0;
		tb.Reset(init);

		const audio::AudioTelemetry t0 = tb.Read();
		CHECK(t0.bpm == 128.0);
		CHECK(t0.globalStep == 0);

		// Multiple publishes before reader reads: reader gets the newest complete snapshot
		for (uint64_t step = 1; step <= 5; ++step) {
			audio::AudioTelemetry snap{};
			snap.globalStep = step;
			snap.bar = static_cast<uint32_t>(step / 16u);
			snap.stepInBar = static_cast<uint8_t>(step % 16u);
			snap.bpm = 128.0 + static_cast<double>(step);
			snap.waveform.fill(static_cast<float>(step) * 0.1f);
			tb.Publish(snap);
		}

		const audio::AudioTelemetry latest = tb.Read();
		CHECK(latest.globalStep == 5);
		CHECK(latest.bpm == 133.0);
		CHECK(latest.waveform[0] > 0.49f && latest.waveform[255] > 0.49f);

		// Concurrent torn-read verification
		audio::AudioTelemetry zeroSnap{};
		zeroSnap.bpm = 0.0;
		tb.Reset(zeroSnap);
		std::atomic<bool> stopWriter{ false };
		std::thread writer([&]() {
			for (uint64_t seq = 1; seq <= 200000u && !stopWriter.load(std::memory_order_relaxed); ++seq) {
				audio::AudioTelemetry snap{};
				snap.globalStep = seq;
				snap.bar = static_cast<uint32_t>(seq & 0xFFFFFFFFu);
				snap.bpm = static_cast<double>(seq);
				snap.waveform[0] = static_cast<float>(seq % 1000u);
				snap.waveform[255] = static_cast<float>(seq % 1000u);
				tb.Publish(snap);
			}
		});

		uint64_t lastSeen = 0;
		for (int reads = 0; reads < 50000; ++reads) {
			const audio::AudioTelemetry snap = tb.Read();
			CHECK(snap.globalStep >= lastSeen);
			CHECK(snap.bar == static_cast<uint32_t>(snap.globalStep & 0xFFFFFFFFu));
			CHECK(snap.bpm == static_cast<double>(snap.globalStep));
			CHECK(snap.waveform[0] == snap.waveform[255]);
			lastSeen = snap.globalStep;
		}

		stopWriter.store(true, std::memory_order_relaxed);
		writer.join();
	}

	void TestIntensityLayerClampingAndTelemetry(int& failures) {
		CHECK(audio::ClampIntensityLayer(-10) == 0u);
		CHECK(audio::ClampIntensityLayer(0) == 0u);
		CHECK(audio::ClampIntensityLayer(1) == 1u);
		CHECK(audio::ClampIntensityLayer(2) == 2u);
		CHECK(audio::ClampIntensityLayer(3) == 3u);
		CHECK(audio::ClampIntensityLayer(4) == 4u);
		CHECK(audio::ClampIntensityLayer(5) == 4u);
		CHECK(audio::ClampIntensityLayer(99) == 4u);

		audio::TripleBuffer<audio::AudioTelemetry> tb;
		audio::AudioTelemetry init{};
		init.intensityLayer = 0;
		tb.Reset(init);

		audio::AudioTelemetry snap{};
		snap.intensityLayer = audio::ClampIntensityLayer(3);
		snap.globalStep = 64;
		tb.Publish(snap);

		const audio::AudioTelemetry readBack = tb.Read();
		CHECK(readBack.intensityLayer == 3u);
		CHECK(readBack.globalStep == 64u);
	}

	void TestFft256SineAccuracy(int& failures) {
		audio::Fft256 fft;
		std::array<float, audio::kFftSize> samples{};
		constexpr size_t kTargetBin = 16;
		constexpr float kTwoPi = 2.0f * std::numbers::pi_v<float>;

		for (size_t i = 0; i < audio::kFftSize; ++i) {
			const float phase = kTwoPi * static_cast<float>(kTargetBin * i) / static_cast<float>(audio::kFftSize);
			samples[i] = std::sin(phase);
		}

		std::array<float, audio::kFftBins> magnitudes{};
		fft.ComputeMagnitudes(samples, magnitudes);

		size_t peakBin = 0;
		float peakVal = -1.0f;
		for (size_t k = 0; k < audio::kFftBins; ++k) {
			CHECK(std::isfinite(magnitudes[k]));
			CHECK(magnitudes[k] >= 0.0f);
			if (magnitudes[k] > peakVal) {
				peakVal = magnitudes[k];
				peakBin = k;
			}
		}

		CHECK(peakBin == kTargetBin);
		CHECK(peakVal > 0.85f);
		CHECK(magnitudes[0] < 0.05f);
		CHECK(magnitudes[40] < 0.05f);

		std::array<float, audio::kSpectrumBands> bands{};
		fft.ComputeLogSpectrumBands(magnitudes, 44100.0f, bands);
		float maxBand = 0.0f;
		for (float b : bands) {
			CHECK(std::isfinite(b));
			CHECK(b >= 0.0f && b <= 1.0f);
			if (b > maxBand) {
				maxBand = b;
			}
		}
		CHECK(maxBand > 0.5f);
	}

	float RenderGrooveAndMeasureHighEnergy(uint8_t intensityLayer, int& failures) {
		constexpr int kSampleRate = 44100;
		constexpr uint32_t kChunkFrames = 256;
		constexpr uint32_t kTotalFrames = 44100;

		const audio::StyleSoundProfile profile = audio::MakeDarkTechnoProfile();
		audio::DspSynth synth(kSampleRate);
		synth.SetProfile(profile);
		synth.SetBpm(profile.defaultBpm);
		synth.SetIntensityLayer(intensityLayer, true);

		music::BpmClock clock(static_cast<double>(kSampleRate), profile.defaultBpm);
		const music::DrumKitPattern drums = music::MakeDrumPreset(profile.defaultDrumPreset);
		const music::Chord chord = music::BuildDiatonicChord(profile.defaultKey, 0, 4, true);
		const music::Chord voiced = music::SpreadVoicing(chord);
		music::Arpeggiator arp;
		arp.SetChord(chord);

		audio::Fft256 fft;
		std::array<float, audio::kFftSize> monoBuf{};
		std::array<float, audio::kFftBins> mags{};
		std::array<float, kChunkFrames * 2u> stereoBuf{};
		std::array<music::StepEvent, 16> stepEvents{};

		double sumSq = 0.0;
		float highBinAccum = 0.0f;
		uint32_t chunkCount = 0;
		float maxKickPulse = 0.0f;

		for (uint32_t rendered = 0; rendered < kTotalFrames; rendered += kChunkFrames) {
			const uint32_t frames = std::min(kChunkFrames, kTotalFrames - rendered);
			const size_t stepCount = clock.Advance(frames, stepEvents);
			for (size_t s = 0; s < stepCount; ++s) {
				const uint8_t step = stepEvents[s].stepInBar;
				if (intensityLayer == 0u) {
					if (step == 0u || step == 4u || step == 8u || step == 12u) {
						synth.TriggerDrum(music::kKick, 110u);
					}
					if (step == 0u || step == 8u) {
						synth.NoteOn(0u, music::DegreeToMidi(profile.defaultKey, 0, 2), 92u);
					}
				} else {
					std::array<music::DrumHit, music::kMaxDrumTracks> hits{};
					const size_t hitCount = drums.CollectStepHits(step, hits);
					for (size_t h = 0; h < hitCount; ++h) {
						synth.TriggerDrum(hits[h].note, hits[h].velocity);
					}
					synth.NoteOn(0u, music::DegreeToMidi(profile.defaultKey, (step % 4u == 2u) ? 7 : 0, 2), 110u);
					if (step == 0u || step == 8u) {
						for (uint8_t c = 0; c < voiced.count; ++c) {
							synth.NoteOn(2u, voiced.notes[c], 96u);
						}
					}
					if ((step % 2u) == 0u) {
						synth.NoteOn(1u, arp.NextNote(), 98u);
					}
				}
			}

			synth.Render(stereoBuf.data(), frames);
			if (synth.KickPulse() > maxKickPulse) {
				maxKickPulse = synth.KickPulse();
			}

			for (uint32_t i = 0; i < frames; ++i) {
				const float l = stereoBuf[i * 2u];
				const float r = stereoBuf[i * 2u + 1u];
				CHECK(std::isfinite(l) && std::isfinite(r));
				CHECK(l >= -1.0f && l <= 1.0f);
				CHECK(r >= -1.0f && r <= 1.0f);
				const float mono = 0.5f * (l + r);
				sumSq += static_cast<double>(mono * mono);
				if (i < audio::kFftSize) {
					monoBuf[i] = mono;
				}
			}

			if (frames == audio::kFftSize) {
				fft.ComputeMagnitudes(monoBuf, mags);
				for (size_t k = 14; k < audio::kFftBins; ++k) {
					highBinAccum += mags[k];
				}
				++chunkCount;
			}
		}

		const float rms = static_cast<float>(std::sqrt(sumSq / static_cast<double>(kTotalFrames)));
		CHECK(rms > 0.05f);
		CHECK(maxKickPulse > 0.5f);
		return (chunkCount > 0u) ? (highBinAccum / static_cast<float>(chunkCount)) : 0.0f;
	}

	void TestDspSynthDarkTechnoSanityAndBrightness(int& failures) {
		const float highLayer0 = RenderGrooveAndMeasureHighEnergy(0u, failures);
		const float highLayer4 = RenderGrooveAndMeasureHighEnergy(4u, failures);
		CHECK(highLayer4 > highLayer0 * 1.5f);
	}

	void TestDspSynthDroneVoice(int& failures) {
		constexpr int kSampleRate = 44100;
		constexpr uint32_t kChunkFrames = 256;
		const audio::StyleSoundProfile profile = audio::MakeDarkTechnoProfile();
		audio::DspSynth synth(kSampleRate);
		synth.SetProfile(profile);
		synth.SetBpm(132.0);
		synth.SetIntensityLayer(2u, true);

		std::array<float, kChunkFrames * 2u> stereoBuf{};

		// Enable continuous stereo drone pad and render 0.6s
		synth.SetDroneChord(true, profile.defaultKey, 0, 0.85f);
		double activeSumSq = 0.0;
		constexpr uint32_t kActiveFrames = 26460; // 0.6s
		for (uint32_t rendered = 0; rendered < kActiveFrames; rendered += kChunkFrames) {
			const uint32_t frames = std::min(kChunkFrames, kActiveFrames - rendered);
			synth.Render(stereoBuf.data(), frames);
			for (uint32_t i = 0; i < frames; ++i) {
				const float l = stereoBuf[i * 2u];
				const float r = stereoBuf[i * 2u + 1u];
				CHECK(std::isfinite(l) && std::isfinite(r));
				CHECK(l >= -1.0f && l <= 1.0f);
				CHECK(r >= -1.0f && r <= 1.0f);
				const float mono = 0.5f * (l + r);
				activeSumSq += static_cast<double>(mono * mono);
			}
		}
		const float activeRms = static_cast<float>(std::sqrt(activeSumSq / static_cast<double>(kActiveFrames)));
		CHECK(activeRms > 0.03f);

		// Disable drone and render 1.4s; final 0.2s must decay cleanly toward zero
		synth.SetDroneChord(false, profile.defaultKey, 0, 0.0f);
		constexpr uint32_t kReleaseFrames = 61740; // 1.4s
		constexpr uint32_t kTailStart = kReleaseFrames - 8820; // last 0.2s
		double tailSumSq = 0.0;
		uint32_t tailSamples = 0;
		for (uint32_t rendered = 0; rendered < kReleaseFrames; rendered += kChunkFrames) {
			const uint32_t frames = std::min(kChunkFrames, kReleaseFrames - rendered);
			synth.Render(stereoBuf.data(), frames);
			for (uint32_t i = 0; i < frames; ++i) {
				const float l = stereoBuf[i * 2u];
				const float r = stereoBuf[i * 2u + 1u];
				CHECK(std::isfinite(l) && std::isfinite(r));
				CHECK(l >= -1.0f && l <= 1.0f);
				CHECK(r >= -1.0f && r <= 1.0f);
				if (rendered + i >= kTailStart) {
					const float mono = 0.5f * (l + r);
					tailSumSq += static_cast<double>(mono * mono);
					++tailSamples;
				}
			}
		}
		const float tailRms = static_cast<float>(std::sqrt(tailSumSq / static_cast<double>(tailSamples)));
		CHECK(tailRms < 0.005f);
	}

	void TestDspSynthBreakdownSequence(int& failures) {
		constexpr int kSampleRate = 44100;
		constexpr double kBpm = 132.0;
		constexpr uint32_t kChunkFrames = 256;
		const audio::StyleSoundProfile profile = audio::MakeDarkTechnoProfile();
		audio::DspSynth synth(kSampleRate);
		synth.SetProfile(profile);
		synth.SetBpm(kBpm);
		synth.SetIntensityLayer(3u, true);

		synth.TriggerBreakdown();
		CHECK(synth.BreakdownPhase() == audio::kBreakdownPhaseTension);

		// 8 bars at 132 BPM = 32 beats = ~14.545s. Render 15.2s to verify full cycle and clean settlement.
		constexpr uint32_t kTotalFrames = static_cast<uint32_t>(kSampleRate * 15.2);
		std::array<float, kChunkFrames * 2u> stereoBuf{};
		uint32_t tensionChunks = 0;
		uint32_t dropChunks = 0;
		bool sawReturnToNone = false;
		double tensionEnergySq = 0.0;
		uint32_t tensionSamples = 0;
		double dropEnergySq = 0.0;
		uint32_t dropSamples = 0;

		for (uint32_t rendered = 0; rendered < kTotalFrames; rendered += kChunkFrames) {
			const uint32_t frames = std::min(kChunkFrames, kTotalFrames - rendered);
			synth.Render(stereoBuf.data(), frames);
			const uint8_t phase = synth.BreakdownPhase();
			const float progress = synth.BreakdownProgress();
			CHECK(std::isfinite(progress) && progress >= 0.0f && progress <= 1.0f);

			if (phase == audio::kBreakdownPhaseTension) {
				++tensionChunks;
			} else if (phase == audio::kBreakdownPhaseDrop) {
				++dropChunks;
			} else if (dropChunks > 0u && phase == audio::kBreakdownPhaseNone) {
				sawReturnToNone = true;
			}

			for (uint32_t i = 0; i < frames; ++i) {
				const float l = stereoBuf[i * 2u];
				const float r = stereoBuf[i * 2u + 1u];
				CHECK(std::isfinite(l) && std::isfinite(r));
				CHECK(l >= -1.0f && l <= 1.0f);
				CHECK(r >= -1.0f && r <= 1.0f);
				const float mono = 0.5f * (l + r);
				if (phase == audio::kBreakdownPhaseTension) {
					tensionEnergySq += static_cast<double>(mono * mono);
					++tensionSamples;
				} else if (phase == audio::kBreakdownPhaseDrop) {
					dropEnergySq += static_cast<double>(mono * mono);
					++dropSamples;
				}
			}
		}

		CHECK(tensionChunks > 200u);
		CHECK(dropChunks > tensionChunks * 2u);
		CHECK(sawReturnToNone);
		CHECK(synth.BreakdownPhase() == audio::kBreakdownPhaseNone);
		CHECK(synth.BreakdownProgress() == 0.0f);
		CHECK(std::sqrt(tensionEnergySq / static_cast<double>(tensionSamples)) > 0.01f);
		CHECK(std::sqrt(dropEnergySq / static_cast<double>(dropSamples)) > 0.05f);
	}

	void TestTelemetryBreakdownAndSectionFields(int& failures) {
		audio::TripleBuffer<audio::AudioTelemetry> tb;
		audio::AudioTelemetry init{};
		tb.Reset(init);

		audio::AudioTelemetry snap{};
		snap.breakdownPhase = audio::kBreakdownPhaseDrop;
		snap.breakdownProgress = 0.625f;
		snap.trackSection = 3u;
		snap.activeGenre = static_cast<uint8_t>(music::GenreId::GrooveMetal);
		snap.activeChordProgLength = 3u;
		snap.activeChordIndex = 2u;
		tb.Publish(snap);

		const audio::AudioTelemetry readBack = tb.Read();
		CHECK(readBack.breakdownPhase == audio::kBreakdownPhaseDrop);
		CHECK(std::abs(readBack.breakdownProgress - 0.625f) < 1e-5f);
		CHECK(readBack.trackSection == 3u);
		CHECK(readBack.activeGenre == static_cast<uint8_t>(music::GenreId::GrooveMetal));
		CHECK(readBack.activeChordProgLength == 3u);
		CHECK(readBack.activeChordIndex == 2u);
	}

	void TestAllGenresRenderSections(int& failures) {
		constexpr int kSampleRate = 44100;
		constexpr uint32_t kChunkFrames = 256;
		constexpr uint32_t kOneSecondFrames = 44100;

		const std::array<music::GenreId, music::kGenreCount> genres = {
			music::GenreId::DarkTechno,
			music::GenreId::MelodicHouse,
			music::GenreId::Dubstep,
			music::GenreId::GrooveMetal,
			music::GenreId::SymphonicMetal
		};

		const std::array<music::SongSection, 3> targetSections = {
			music::SongSection::MainGroove,
			music::SongSection::BreakdownTension,
			music::SongSection::BreakdownDrop
		};

		std::array<float, kChunkFrames * 2u> stereoBuf{};
		std::array<music::StepEvent, 16> stepEvents{};

		for (music::GenreId genre : genres) {
			const music::GenrePack& pack = music::GetGenrePack(genre);

			for (music::SongSection secId : targetSections) {
				const music::SectionArrangement& sec = pack.Section(secId);

				audio::DspSynth synth(kSampleRate);
				synth.ApplyGenreProfile(genre);
				synth.SetIntensityLayer(3u, true);
				synth.SetSectionFilterOpenness(sec.filterOpenness);
				synth.SetDoubleBassKickMode(
					(genre == music::GenreId::GrooveMetal || genre == music::GenreId::SymphonicMetal) &&
					secId == music::SongSection::BreakdownDrop);

				if (secId == music::SongSection::BreakdownTension ||
					secId == music::SongSection::BreakdownDrop) {
					synth.TriggerBreakdown();
					if (secId == music::SongSection::BreakdownDrop) {
						// Advance past tension phase into BreakdownDrop
						while (synth.BreakdownPhase() == audio::kBreakdownPhaseTension) {
							synth.Render(stereoBuf.data(), kChunkFrames);
						}
						CHECK(synth.BreakdownPhase() == audio::kBreakdownPhaseDrop);
					}
				}

				music::BpmClock clock(static_cast<double>(kSampleRate), pack.bpm);
				double sumSq = 0.0;

				for (uint32_t rendered = 0; rendered < kOneSecondFrames; rendered += kChunkFrames) {
					const uint32_t frames = std::min(kChunkFrames, kOneSecondFrames - rendered);
					const size_t stepCount = clock.Advance(frames, stepEvents);

					for (size_t s = 0; s < stepCount; ++s) {
						const uint8_t stepInBar = stepEvents[s].stepInBar;
						const uint32_t patStep = static_cast<uint32_t>((stepEvents[s].bar & 1u) * 16u + stepInBar);
						const int8_t chordDeg = sec.progression.DegreeAt(stepEvents[s].bar);

						std::array<music::DrumHit, music::kMaxDrumTracks> hits{};
						const size_t hitCount = sec.drums.CollectStepHits(stepInBar, hits);
						for (size_t h = 0; h < hitCount; ++h) {
							synth.TriggerDrum(hits[h].note, hits[h].velocity);
						}

						const music::NoteStep& bassStep = sec.bass.StepAt(patStep);
						if (bassStep.velocity > 0u) {
							const uint8_t midi = music::DegreeToMidi(
								pack.defaultKey,
								static_cast<int>(chordDeg) + static_cast<int>(bassStep.scaleDegree),
								2 + static_cast<int>(bassStep.octaveOffset));
							synth.NoteOnBassEx(midi, bassStep.velocity, bassStep.accent, bassStep.palmMute, bassStep.wobbleRate);
						}

						const music::NoteStep& leadStep = sec.lead.StepAt(patStep);
						if (leadStep.velocity > 0u) {
							const uint8_t midi = music::DegreeToMidi(
								pack.defaultKey,
								static_cast<int>(chordDeg) + static_cast<int>(leadStep.scaleDegree),
								4 + static_cast<int>(leadStep.octaveOffset));
							synth.NoteOn(1u, midi, leadStep.velocity);
						}

						if (stepInBar == 0u) {
							const music::Chord chord = music::SpreadVoicing(
								music::BuildDiatonicChord(pack.defaultKey, chordDeg, 3, true));
							for (uint8_t c = 0; c < chord.count; ++c) {
								synth.NoteOn(2u, chord.notes[c], 86u);
							}
						}
					}

					synth.Render(stereoBuf.data(), frames);

					for (uint32_t i = 0; i < frames; ++i) {
						const float l = stereoBuf[i * 2u];
						const float r = stereoBuf[i * 2u + 1u];
						CHECK(std::isfinite(l) && std::isfinite(r));
						CHECK(l >= -1.0f && l <= 1.0f);
						CHECK(r >= -1.0f && r <= 1.0f);
						const float mono = 0.5f * (l + r);
						sumSq += static_cast<double>(mono * mono);
					}
				}

				const float rms = static_cast<float>(std::sqrt(sumSq / static_cast<double>(kOneSecondFrames)));
				CHECK(rms > 0.01f);
			}
		}
	}

	void TestAudioEngineBreakdownProtection(int& failures) {
		auto engine = std::make_unique<audio::AudioEngine>();
		engine->InitOffline(music::GenreId::DarkTechno);

		constexpr uint32_t kChunkFrames = audio::AudioEngine::kRenderChunkFrames;
		std::array<float, kChunkFrames * 2u> stereoBuf{};

		engine->SetIntensityLayer(3u);
		engine->RenderChunk(stereoBuf.data(), kChunkFrames);
		CHECK(engine->ReadTelemetry().intensityLayer == 3u);
		CHECK(engine->ReadTelemetry().breakdownPhase == audio::kBreakdownPhaseNone);

		// Trigger breakdown and verify immediate tension phase
		engine->TriggerBreakdown();
		engine->RenderChunk(stereoBuf.data(), kChunkFrames);
		CHECK(engine->IsBreakdownActive());
		CHECK(engine->ReadTelemetry().breakdownPhase == audio::kBreakdownPhaseTension);

		// Concurrent gameplay commands must NOT cancel or overwrite the active breakdown
		engine->SetIntensityLayer(0u);
		engine->SetChordDegree(4);
		engine->TriggerTrackEvolution(2u);
		engine->SetDroneState(true, 1, 1.0f);
		engine->TriggerGenreFill();

		bool sawDrop = false;
		bool sawComplete = false;
		// DarkTechno 8 bars @ 132 BPM ~ 14.55s (~2510 chunks of 256 frames)
		for (int chunk = 0; chunk < 2800; ++chunk) {
			if (chunk == 1200) {
				// Hammer commands again mid-sequence
				engine->SetIntensityLayer(0u);
				engine->SetChordDegree(2);
				engine->TriggerTrackEvolution(3u);
			}
			engine->RenderChunk(stereoBuf.data(), kChunkFrames);
			const audio::AudioTelemetry t = engine->ReadTelemetry();
			if (t.breakdownPhase == audio::kBreakdownPhaseDrop) {
				sawDrop = true;
			} else if (sawDrop && t.breakdownPhase == audio::kBreakdownPhaseNone) {
				sawComplete = true;
				break;
			}
		}

		CHECK(sawDrop);
		CHECK(sawComplete);
		CHECK(!engine->IsBreakdownActive());
		// Stored layer 0 is cleanly reflected in telemetry once breakdown finishes
		CHECK(engine->ReadTelemetry().intensityLayer == 0u);
	}

	void TestMetalLeadGuitarAndExpressiveHooks(int& failures) {
		constexpr uint32_t kChunkFrames = audio::AudioEngine::kRenderChunkFrames;
		std::array<float, kChunkFrames * 2u> stereoBuf{};

		// 1. GrooveMetal amp-modeled lead guitar voice (bend + delayed vibrato) renders finite non-zero audio
		{
			audio::DspSynth synth(44100);
			synth.ApplyGenreProfile(music::GenreId::GrooveMetal);
			synth.SetIntensityLayer(3u, true);
			synth.NoteOnLeadEx(69u, 118u, true); // A4 accented bend + vibrato

			double sumSq = 0.0;
			constexpr uint32_t kChunks = 80; // ~0.46s (past 120ms vibrato onset)
			for (uint32_t c = 0; c < kChunks; ++c) {
				synth.Render(stereoBuf.data(), kChunkFrames);
				for (uint32_t i = 0; i < kChunkFrames; ++i) {
					const float l = stereoBuf[i * 2u];
					const float r = stereoBuf[i * 2u + 1u];
					CHECK(std::isfinite(l) && std::isfinite(r));
					CHECK(l >= -1.0f && l <= 1.0f);
					CHECK(r >= -1.0f && r <= 1.0f);
					const float mono = 0.5f * (l + r);
					sumSq += static_cast<double>(mono * mono);
				}
			}
			const float rms = static_cast<float>(std::sqrt(sumSq / static_cast<double>(kChunks * kChunkFrames)));
			CHECK(rms > 0.02f);
		}

		// 2. SymphonicMetal offline fallback + Expressive Hooks
		auto engine = std::make_unique<audio::AudioEngine>();
		engine->InitOffline(music::GenreId::SymphonicMetal);
		engine->SetIntensityLayer(3u);

		const uint8_t initialRoot = engine->ReadTelemetry().activeKeyRoot;
		CHECK(initialRoot == static_cast<uint8_t>(music::PitchClass::D));
		CHECK(engine->ReadTelemetry().activeKeyScale == static_cast<uint8_t>(music::ScaleType::HarmonicMinor));

		// Staggered gate sequence steps -> completion triggers Key Shift cleanly
		engine->TriggerStaggeredGateStep(0, 0, 3);
		engine->RenderChunk(stereoBuf.data(), kChunkFrames);
		engine->TriggerStaggeredGateStep(4, 1, 3);
		engine->RenderChunk(stereoBuf.data(), kChunkFrames);
		engine->TriggerStaggeredGateStep(5, 2, 3);
		for (int c = 0; c < 12; ++c) {
			engine->RenderChunk(stereoBuf.data(), kChunkFrames);
			for (float s : stereoBuf) {
				CHECK(std::isfinite(s) && s >= -1.0f && s <= 1.0f);
			}
		}
		CHECK(engine->ReadTelemetry().activeKeyRoot != initialRoot);

		// Rail Modulation sweep + release chime
		engine->SetRailModulation(true, 0.25f);
		for (int c = 0; c < 10; ++c) {
			engine->RenderChunk(stereoBuf.data(), kChunkFrames);
			for (float s : stereoBuf) {
				CHECK(std::isfinite(s) && s >= -1.0f && s <= 1.0f);
			}
		}
		engine->SetRailModulation(true, 0.95f);
		for (int c = 0; c < 10; ++c) {
			engine->RenderChunk(stereoBuf.data(), kChunkFrames);
		}
		engine->SetRailModulation(false, 0.95f);
		for (int c = 0; c < 10; ++c) {
			engine->RenderChunk(stereoBuf.data(), kChunkFrames);
			for (float s : stereoBuf) {
				CHECK(std::isfinite(s) && s >= -1.0f && s <= 1.0f);
			}
		}

		// Barrier Choice (dash & weave) + Heavy Destroy Fill (drum & melodic)
		engine->TriggerBarrierChoice(true);
		engine->TriggerHeavyDestroyFill(false);
		for (int c = 0; c < 20; ++c) {
			engine->RenderChunk(stereoBuf.data(), kChunkFrames);
			for (float s : stereoBuf) {
				CHECK(std::isfinite(s) && s >= -1.0f && s <= 1.0f);
			}
		}

		engine->TriggerBarrierChoice(false);
		engine->TriggerHeavyDestroyFill(true);
		for (int c = 0; c < 40; ++c) {
			engine->RenderChunk(stereoBuf.data(), kChunkFrames);
			for (float s : stereoBuf) {
				CHECK(std::isfinite(s) && s >= -1.0f && s <= 1.0f);
			}
		}
	}

	void TestSignatureBreaksAndGenreVoicedStaggeredGates(int& failures) {
		constexpr uint32_t kChunkFrames = audio::AudioEngine::kRenderChunkFrames;
		std::array<float, kChunkFrames * 2u> stereoBuf{};

		const std::array<music::GenreId, music::kGenreCount> genres = {
			music::GenreId::DarkTechno,
			music::GenreId::MelodicHouse,
			music::GenreId::Dubstep,
			music::GenreId::GrooveMetal,
			music::GenreId::SymphonicMetal
		};

		// 1. TriggerSignatureBreak across all 5 genres + verify telemetry lifecycle & non-zero bounded audio
		for (music::GenreId g : genres) {
			auto engine = std::make_unique<audio::AudioEngine>();
			engine->InitOffline(g);
			engine->SetIntensityLayer(3u);

			engine->TriggerSignatureBreak();
			bool sawActiveBreak = false;
			bool sawBreakReturn = false;
			double sumSq = 0.0;

			// Render ~4.2 seconds (~720 chunks): covers next bar boundary + full 2-bar break + return
			for (int c = 0; c < 720; ++c) {
				engine->RenderChunk(stereoBuf.data(), kChunkFrames);
				for (uint32_t i = 0; i < kChunkFrames; ++i) {
					const float l = stereoBuf[i * 2u];
					const float r = stereoBuf[i * 2u + 1u];
					CHECK(std::isfinite(l) && std::isfinite(r));
					CHECK(l >= -1.0f && l <= 1.0f);
					CHECK(r >= -1.0f && r <= 1.0f);
					const float mono = 0.5f * (l + r);
					sumSq += static_cast<double>(mono * mono);
				}
				const audio::AudioTelemetry t = engine->ReadTelemetry();
				if (t.signatureBreakActive == 2u) {
					sawActiveBreak = true;
				} else if (sawActiveBreak && t.signatureBreakActive == 0u) {
					sawBreakReturn = true;
				}
			}

			const float rms = static_cast<float>(std::sqrt(sumSq / static_cast<double>(720u * kChunkFrames)));
			CHECK(rms > 0.02f);
			CHECK(sawActiveBreak);
			CHECK(sawBreakReturn);
		}

		// 2. Genre-voiced TriggerStaggeredGateStep + alternating payoffs (1st = Key Shift + Hook, 2nd = Signature Break)
		for (music::GenreId g : genres) {
			auto engine = std::make_unique<audio::AudioEngine>();
			engine->InitOffline(g);
			engine->SetIntensityLayer(2u);

			const uint8_t initialRoot = engine->ReadTelemetry().activeKeyRoot;
			double stabSumSq = 0.0;

			// Sequence 1 (3 steps -> Key Shift + Hook Surge)
			for (uint8_t step = 0; step < 3u; ++step) {
				engine->TriggerStaggeredGateStep(static_cast<int>(step), step, 3u);
				for (int c = 0; c < 8; ++c) {
					engine->RenderChunk(stereoBuf.data(), kChunkFrames);
					for (uint32_t i = 0; i < kChunkFrames; ++i) {
						const float l = stereoBuf[i * 2u];
						const float r = stereoBuf[i * 2u + 1u];
						CHECK(std::isfinite(l) && std::isfinite(r));
						CHECK(l >= -1.0f && l <= 1.0f);
						CHECK(r >= -1.0f && r <= 1.0f);
						const float mono = 0.5f * (l + r);
						stabSumSq += static_cast<double>(mono * mono);
					}
				}
			}
			const float stabRms = static_cast<float>(std::sqrt(stabSumSq / static_cast<double>(24u * kChunkFrames)));
			CHECK(stabRms > 0.02f);
			CHECK(engine->ReadTelemetry().activeKeyRoot != initialRoot);
			CHECK(engine->ReadTelemetry().arrangementPhase == static_cast<uint8_t>(music::ArrangementPhase::Hook));

			// Sequence 2 (3 steps -> Genre Signature Break)
			for (uint8_t step = 0; step < 3u; ++step) {
				engine->TriggerStaggeredGateStep(static_cast<int>(step + 2), step, 3u);
				engine->RenderChunk(stereoBuf.data(), kChunkFrames);
			}
			CHECK(engine->ReadTelemetry().signatureBreakActive != 0u);
		}

		// 3. SymphonicMetal offline orchestral bus fallback & DspSynth external guitar/orch DSP bus
		{
			auto symphEngine = std::make_unique<audio::AudioEngine>();
			symphEngine->InitOffline(music::GenreId::SymphonicMetal);
			symphEngine->SetIntensityLayer(3u);

			double symphSumSq = 0.0;
			for (int c = 0; c < 180; ++c) {
				symphEngine->RenderChunk(stereoBuf.data(), kChunkFrames);
				for (uint32_t i = 0; i < kChunkFrames; ++i) {
					const float l = stereoBuf[i * 2u];
					const float r = stereoBuf[i * 2u + 1u];
					CHECK(std::isfinite(l) && std::isfinite(r));
					CHECK(l >= -1.0f && l <= 1.0f);
					CHECK(r >= -1.0f && r <= 1.0f);
					const float mono = 0.5f * (l + r);
					symphSumSq += static_cast<double>(mono * mono);
				}
			}
			const float symphRms = static_cast<float>(std::sqrt(symphSumSq / static_cast<double>(180u * kChunkFrames)));
			CHECK(symphRms > 0.025f);
		}

		{
			audio::DspSynth synth(44100);
			synth.ApplyGenreProfile(music::GenreId::SymphonicMetal);
			synth.SetIntensityLayer(3u, true);
			music::ArrangementMix stripMix{};
			stripMix.drumsGain = 0.72f;
			stripMix.bassGain = 0.54f;
			stripMix.chordGain = 0.86f;
			stripMix.leadGain = 0.40f;
			stripMix.orchestraGain = 0.96f;
			synth.SetArrangementMix(stripMix);

			std::array<float, kChunkFrames * 2u> extOrch{};
			std::array<float, kChunkFrames * 2u> extGuitar{};
			for (uint32_t i = 0; i < kChunkFrames; ++i) {
				const float phase = static_cast<float>(i) / 44100.0f;
				const float sOrch = 0.30f * std::sin(2.0f * std::numbers::pi_v<float> * 293.66f * phase);
				const float sGtr = 0.25f * std::sin(2.0f * std::numbers::pi_v<float> * 440.0f * phase);
				extOrch[i * 2u] = sOrch;
				extOrch[i * 2u + 1u] = sOrch * 0.9f;
				extGuitar[i * 2u] = sGtr;
				extGuitar[i * 2u + 1u] = sGtr;
			}

			double extSumSq = 0.0;
			for (int c = 0; c < 12; ++c) {
				synth.Render(stereoBuf.data(), kChunkFrames, extOrch.data(), 1.8f, extGuitar.data(), 1.1f);
				for (uint32_t i = 0; i < kChunkFrames; ++i) {
					const float l = stereoBuf[i * 2u];
					const float r = stereoBuf[i * 2u + 1u];
					CHECK(std::isfinite(l) && std::isfinite(r));
					CHECK(l >= -1.0f && l <= 1.0f);
					CHECK(r >= -1.0f && r <= 1.0f);
					const float mono = 0.5f * (l + r);
					extSumSq += static_cast<double>(mono * mono);
				}
			}
			const float extRms = static_cast<float>(std::sqrt(extSumSq / static_cast<double>(12u * kChunkFrames)));
			CHECK(extRms > 0.03f);
		}
	}

	void TestSpotlightMixMetalBassAndBreakdownExit(int& failures) {
		constexpr uint32_t kChunkFrames = 512;
		std::array<float, kChunkFrames * 2u> stereoBuf{};

		auto renderAndCheckFinite = [&](audio::DspSynth& synth, int chunks, double& outSumSq) {
			for (int c = 0; c < chunks; ++c) {
				synth.Render(stereoBuf.data(), kChunkFrames);
				for (uint32_t i = 0; i < kChunkFrames; ++i) {
					const float l = stereoBuf[i * 2u];
					const float r = stereoBuf[i * 2u + 1u];
					CHECK(std::isfinite(l) && std::isfinite(r));
					CHECK(l >= -1.0f && l <= 1.0f);
					CHECK(r >= -1.0f && r <= 1.0f);
					const float mono = 0.5f * (l + r);
					outSumSq += static_cast<double>(mono * mono);
				}
			}
		};

		// 1. DspSynth Spotlight Modes (ChordCut, DrumFill, BassFill, GuitarLeadFill) smoothly part the mix
		{
			audio::DspSynth synth(44100);
			synth.ApplyGenreProfile(music::GenreId::GrooveMetal);
			synth.SetIntensityLayer(4, true);

			synth.SetSpotlightMode(audio::SpotlightMode::ChordCut, 0.45f);
			double dummySq = 0.0;
			renderAndCheckFinite(synth, 10, dummySq);
			const audio::SpotlightBusGains chordGains = synth.CurrentSpotlightGains();
			CHECK(synth.ActiveSpotlightMode() == audio::SpotlightMode::ChordCut);
			CHECK(chordGains.drums < 0.35f);
			CHECK(chordGains.rhythmGuitar < 0.25f);
			CHECK(chordGains.fgStab > 1.15f);

			synth.SetSpotlightMode(audio::SpotlightMode::DrumFill, 1.5f);
			renderAndCheckFinite(synth, 10, dummySq);
			const audio::SpotlightBusGains drumGains = synth.CurrentSpotlightGains();
			CHECK(drumGains.drums > 1.25f);
			CHECK(drumGains.bass < 0.35f);
			CHECK(drumGains.rhythmGuitar < 0.25f);

			synth.SetSpotlightMode(audio::SpotlightMode::BassFill, 1.5f);
			renderAndCheckFinite(synth, 10, dummySq);
			const audio::SpotlightBusGains bassGains = synth.CurrentSpotlightGains();
			CHECK(bassGains.bass > 1.30f);
			CHECK(bassGains.drums < 0.50f);
			CHECK(bassGains.lead < 0.25f);

			synth.SetSpotlightMode(audio::SpotlightMode::GuitarLeadFill, 1.5f);
			renderAndCheckFinite(synth, 10, dummySq);
			const audio::SpotlightBusGains leadGains = synth.CurrentSpotlightGains();
			CHECK(leadGains.lead > 1.25f);
			CHECK(leadGains.chords < 0.35f);
			CHECK(leadGains.rhythmGuitar < 0.35f);
		}

		// 2. Metal Bass Guitar + Monitor-Audible Double-Bass Kick + Smooth Breakdown-to-Verse Exit
		for (music::GenreId genre : { music::GenreId::GrooveMetal, music::GenreId::SymphonicMetal }) {
			audio::DspSynth synth(44100);
			synth.ApplyGenreProfile(genre);
			synth.SetIntensityLayer(4, true);
			synth.NoteOnMetalBass(38u, 112u, true, false);
			synth.TriggerDrum(music::kKick, 127u);
			synth.TriggerDrum(music::kLowTom, 118u);
			synth.TriggerDrum(music::kChina, 110u);

			double metalSumSq = 0.0;
			renderAndCheckFinite(synth, 14, metalSumSq);
			const float metalRms = static_cast<float>(std::sqrt(metalSumSq / static_cast<double>(14u * kChunkFrames)));
			CHECK(metalRms > 0.02f);

			synth.TriggerBreakdown();
			renderAndCheckFinite(synth, 8, metalSumSq);
			synth.BeginBreakdownExitRamp();
			renderAndCheckFinite(synth, 20, metalSumSq);
		}

		// 3. AudioEngine end-to-end TriggerSpotlightFill, Staggered Gate ChordCut, Breakdown protection & Exit
		{
			auto engine = std::make_unique<audio::AudioEngine>();
			engine->InitOffline(music::GenreId::GrooveMetal);
			engine->SetBpm(148.0);
			engine->SetIntensityLayer(4);
			engine->SetPlaying(true);

			auto pumpAndVerify = [&](int chunks) {
				double sumSq = 0.0;
				for (int c = 0; c < chunks; ++c) {
					engine->RenderChunk(stereoBuf.data(), kChunkFrames);
					for (uint32_t i = 0; i < kChunkFrames; ++i) {
						const float l = stereoBuf[i * 2u];
						const float r = stereoBuf[i * 2u + 1u];
						CHECK(std::isfinite(l) && std::isfinite(r));
						CHECK(l >= -1.0f && l <= 1.0f);
						CHECK(r >= -1.0f && r <= 1.0f);
						const float mono = 0.5f * (l + r);
						sumSq += static_cast<double>(mono * mono);
					}
				}
				return sumSq;
			};

			auto waitForSpotlight = [&](audio::SpotlightMode expected) {
				for (int c = 0; c < 350; ++c) {
					pumpAndVerify(1);
					const audio::AudioTelemetry tel = engine->ReadTelemetry();
					if (tel.activeSpotlightMode == static_cast<uint8_t>(expected)) {
						CHECK(tel.stepInBar == 0u || tel.stepInBar == 8u);
						return true;
					}
				}
				return false;
			};

			// Bar-aligned Drum / Bass / GuitarLead fills + Staggered Gate ChordCut
			engine->TriggerSpotlightFill(audio::FillSpotlightType::Drum);
			CHECK(waitForSpotlight(audio::SpotlightMode::DrumFill));

			engine->TriggerSpotlightFill(audio::FillSpotlightType::Bass);
			CHECK(waitForSpotlight(audio::SpotlightMode::BassFill));

			engine->TriggerSpotlightFill(audio::FillSpotlightType::GuitarLead);
			CHECK(waitForSpotlight(audio::SpotlightMode::GuitarLeadFill));
			pumpAndVerify(180); // Let the 1-bar GuitarLeadFill finish cleanly

			engine->TriggerStaggeredGateStep(3, 0u, 4u);
			pumpAndVerify(12);
			CHECK(engine->ReadTelemetry().activeSpotlightMode != static_cast<uint8_t>(audio::SpotlightMode::ChordCut));
			CHECK(engine->CurrentDrumSpotlightGain() >= 0.85f);

			// Breakdown protection + smooth bar-locked start & exit back to Verse (ArrangementPhase::Verse == 0)
			engine->TriggerBreakdown();
			bool bdStartedOnDownbeat = false;
			for (int c = 0; c < 600; ++c) {
				pumpAndVerify(1);
				if (engine->IsBreakdownActive()) {
					CHECK(engine->ReadTelemetry().stepInBar <= 1u);
					bdStartedOnDownbeat = true;
					break;
				}
			}
			CHECK(bdStartedOnDownbeat);
			engine->TriggerSpotlightFill(audio::FillSpotlightType::Drum);
			pumpAndVerify(4);
			CHECK(engine->ReadTelemetry().activeSpotlightMode == static_cast<uint8_t>(audio::SpotlightMode::None));

			bool returnedToVerse = false;
			for (int c = 0; c < 2800; ++c) {
				pumpAndVerify(1);
				if (!engine->IsBreakdownActive()) {
					const audio::AudioTelemetry tel = engine->ReadTelemetry();
					returnedToVerse = (tel.arrangementPhase == static_cast<uint8_t>(music::ArrangementPhase::Verse));
					break;
				}
			}
			CHECK(returnedToVerse);
			pumpAndVerify(120); // Smooth ~1.4s exit ramp settles cleanly without clipping
		}
	}

	void TestProgressiveBuildStagesAndUnisonBreaks(int& failures) {
		constexpr uint32_t kChunkFrames = audio::AudioEngine::kRenderChunkFrames;
		std::array<float, kChunkFrames * 2u> stereoBuf{};

		const std::array<music::GenreId, 5> genres = {
			music::GenreId::DarkTechno,
			music::GenreId::MelodicHouse,
			music::GenreId::Dubstep,
			music::GenreId::GrooveMetal,
			music::GenreId::SymphonicMetal
		};

		for (music::GenreId g : genres) {
			auto engine = std::make_unique<audio::AudioEngine>();
			engine->InitOffline(g);
			engine->SetIntensityLayer(3);
			engine->SetPlaying(true);

			auto pumpRms = [&](int chunks) {
				double sumSq = 0.0;
				for (int c = 0; c < chunks; ++c) {
					engine->RenderChunk(stereoBuf.data(), kChunkFrames);
					for (uint32_t i = 0; i < kChunkFrames; ++i) {
						const float l = stereoBuf[i * 2u];
						const float r = stereoBuf[i * 2u + 1u];
						CHECK(std::isfinite(l) && std::isfinite(r));
						CHECK(l >= -1.0f && l <= 1.0f);
						CHECK(r >= -1.0f && r <= 1.0f);
						const float mono = 0.5f * (l + r);
						sumSq += static_cast<double>(mono * mono);
					}
				}
				return static_cast<float>(std::sqrt(sumSq / static_cast<double>(chunks * static_cast<int>(kChunkFrames))));
			};

			engine->EnterLockInBuild(true);
			pumpRms(8);
			CHECK(engine->ReadTelemetry().songMode == static_cast<uint8_t>(music::SongMode::LockInBuild));
			CHECK(engine->ReadTelemetry().buildStage == 0u);
			const float stage0Rms = pumpRms(180);
			CHECK(stage0Rms > 0.005f);

			engine->CommitBuildGate(music::BuildLaneStyle::Straight, false);
			pumpRms(120);
			CHECK(engine->ReadTelemetry().buildStage == 1u);

			engine->CommitBuildGate(music::BuildLaneStyle::Complex, true);
			pumpRms(120);
			CHECK(engine->ReadTelemetry().buildStage == 2u);

			engine->CommitBuildGate(music::BuildLaneStyle::ChordShift, true);
			pumpRms(120);
			CHECK(engine->ReadTelemetry().buildStage == 3u);

			engine->CommitBuildGate(music::BuildLaneStyle::Straight, false);
			pumpRms(120);
			CHECK(engine->ReadTelemetry().buildStage == 4u);

			engine->CommitBuildGate(music::BuildLaneStyle::Complex, true);
			pumpRms(120);
			CHECK(engine->ReadTelemetry().buildStage == 5u);

			// Queue unlock on next bar downbeat and wait up to 2 bars
			engine->CommitBuildGate(music::BuildLaneStyle::Straight, false);
			bool unlocked = false;
			for (int c = 0; c < 600; ++c) {
				pumpRms(1);
				if (engine->ReadTelemetry().songMode == static_cast<uint8_t>(music::SongMode::FreeFlightGroove)) {
					unlocked = true;
					break;
				}
			}
			CHECK(unlocked);
			const float unlockedRms = pumpRms(180);
			CHECK(unlockedRms > stage0Rms);

			// Unison Staccato Break
			engine->TriggerUnisonBreak();
			bool unisonActive = false;
			for (int c = 0; c < 600; ++c) {
				pumpRms(1);
				const audio::AudioTelemetry tel = engine->ReadTelemetry();
				if (tel.signatureBreakActive == 2u) {
					CHECK(tel.signatureBreakIndex == music::kUnisonBreakIndex);
					unisonActive = true;
					break;
				}
			}
			CHECK(unisonActive);
			CHECK(pumpRms(120) > 0.01f);
		}
	}

	void TestMasterDjRailFilterSweepAndDubstepSubIsolation(int& failures) {
		constexpr uint32_t kChunkFrames = audio::AudioEngine::kRenderChunkFrames;
		std::array<float, kChunkFrames * 2u> buf{};

		auto measureSubLowRms = [&](audio::DspSynth& synth, int chunks) {
			float lpf = 0.0f;
			constexpr float kAlpha = 0.025f; // ~180 Hz LPF at 44.1 kHz
			double lowSumSq = 0.0;
			for (int c = 0; c < chunks; ++c) {
				synth.Render(buf.data(), kChunkFrames);
				for (uint32_t i = 0; i < kChunkFrames; ++i) {
					const float l = buf[i * 2u];
					const float r = buf[i * 2u + 1u];
					CHECK(std::isfinite(l) && std::isfinite(r));
					const float mono = 0.5f * (l + r);
					lpf += kAlpha * (mono - lpf);
					lowSumSq += static_cast<double>(lpf * lpf);
				}
			}
			return static_cast<float>(std::sqrt(lowSumSq / static_cast<double>(chunks * static_cast<int>(kChunkFrames))));
		};

		// 1. Dubstep clean sub + FM formant growl isolation vs rail DJ HPF sweep
		{
			audio::DspSynth openSynth(44100);
			openSynth.ApplyGenreProfile(music::GenreId::Dubstep);
			openSynth.SetIntensityLayer(4, true);
			openSynth.NoteOnBassEx(38u, 120u, true, false, music::WobbleRate::Eighth);
			openSynth.TriggerDrum(music::kKick, 120u);
			const float openLowRms = measureSubLowRms(openSynth, 32);

			audio::DspSynth sweptSynth(44100);
			sweptSynth.ApplyGenreProfile(music::GenreId::Dubstep);
			sweptSynth.SetIntensityLayer(4, true);
			sweptSynth.SetRailModulation(true, 0.90f);
			sweptSynth.NoteOnBassEx(38u, 120u, true, false, music::WobbleRate::Eighth);
			sweptSynth.TriggerDrum(music::kKick, 120u);
			const float sweptLowRms = measureSubLowRms(sweptSynth, 32);

			CHECK(openLowRms > 0.04f);
			CHECK(sweptLowRms < openLowRms * 0.45f);
		}

		// 2. End-to-end AudioEngine DJ rail sweep -> quantized release snap stays finite & bounded
		{
			auto engine = std::make_unique<audio::AudioEngine>();
			engine->InitOffline(music::GenreId::DarkTechno);
			engine->SetIntensityLayer(4);
			engine->SetPlaying(true);
			engine->SetRailModulation(true, 0.92f);
			for (int c = 0; c < 40; ++c) {
				engine->RenderChunk(buf.data(), kChunkFrames);
			}
			engine->SetRailModulation(false, 0.92f);
			double postSq = 0.0;
			for (int c = 0; c < 60; ++c) {
				engine->RenderChunk(buf.data(), kChunkFrames);
				for (uint32_t i = 0; i < kChunkFrames; ++i) {
					const float l = buf[i * 2u];
					const float r = buf[i * 2u + 1u];
					CHECK(std::isfinite(l) && std::isfinite(r));
					CHECK(l >= -1.0f && l <= 1.0f);
					CHECK(r >= -1.0f && r <= 1.0f);
					const float mono = 0.5f * (l + r);
					postSq += static_cast<double>(mono * mono);
				}
			}
			CHECK(std::sqrt(postSq / static_cast<double>(60u * kChunkFrames)) > 0.01f);
		}
	}

	void TestPhase6BAudioMixUnisonAndDjFilter(int& failures) {
		constexpr uint32_t kChunkFrames = audio::AudioEngine::kRenderChunkFrames;
		std::array<float, kChunkFrames * 2u> buf{};

		// 1. Sample-locked unisonHitCounter increments during active UnisonBreak and stops after break ends
		for (music::GenreId g : { music::GenreId::DarkTechno, music::GenreId::GrooveMetal, music::GenreId::SymphonicMetal }) {
			auto engine = std::make_unique<audio::AudioEngine>();
			engine->InitOffline(g);
			engine->SetIntensityLayer(3u);
			engine->SetPlaying(true);
			engine->RenderChunk(buf.data(), kChunkFrames);
			const uint32_t startHits = engine->ReadTelemetry().unisonHitCounter;

			engine->TriggerUnisonBreak();
			bool sawActive = false;
			bool sawReturn = false;
			uint32_t hitsDuringBreak = 0u;
			uint32_t hitsAtReturn = 0u;

			for (int c = 0; c < 1300; ++c) {
				engine->RenderChunk(buf.data(), kChunkFrames);
				for (float s : buf) {
					CHECK(std::isfinite(s) && s >= -1.0f && s <= 1.0f);
				}
				const audio::AudioTelemetry tel = engine->ReadTelemetry();
				if (tel.signatureBreakActive == 2u) {
					sawActive = true;
					hitsDuringBreak = tel.unisonHitCounter;
				} else if (sawActive && tel.signatureBreakActive == 0u) {
					sawReturn = true;
					hitsAtReturn = tel.unisonHitCounter;
					break;
				}
			}
			CHECK(sawActive);
			CHECK(sawReturn);
			CHECK(hitsDuringBreak >= startHits + 6u);

			// Confirm counter stops incrementing once back in normal groove
			for (int c = 0; c < 80; ++c) {
				engine->RenderChunk(buf.data(), kChunkFrames);
			}
			CHECK(engine->ReadTelemetry().unisonHitCounter == hitsAtReturn);
		}

		// 2. Integrated chord gates never hard-mute drums below 0.3x
		for (music::GenreId g : { music::GenreId::DarkTechno, music::GenreId::MelodicHouse, music::GenreId::Dubstep, music::GenreId::GrooveMetal, music::GenreId::SymphonicMetal }) {
			auto engine = std::make_unique<audio::AudioEngine>();
			engine->InitOffline(g);
			engine->SetIntensityLayer(3u);
			engine->SetPlaying(true);
			engine->TriggerStaggeredGateStep(4, 1u, 4u);
			for (int c = 0; c < 10; ++c) {
				engine->RenderChunk(buf.data(), kChunkFrames);
			}
			CHECK(engine->ReadTelemetry().activeSpotlightMode != static_cast<uint8_t>(audio::SpotlightMode::ChordCut));
			CHECK(engine->CurrentDrumSpotlightGain() > 0.30f);
			CHECK(engine->CurrentDrumSpotlightGain() >= 0.85f);
		}

		// 3. Cascaded 2-pole DJ High-Pass (55 -> 3400 Hz) strongly attenuates < 250 Hz low-end at 0.9f
		{
			auto measureBelow250Hz = [&](audio::DspSynth& synth, int chunks) {
				float lpf = 0.0f;
				// 1-pole LPF at ~250 Hz @ 44.1 kHz
				constexpr float kAlpha250 = 0.035f;
				double sumSq = 0.0;
				for (int c = 0; c < chunks; ++c) {
					synth.Render(buf.data(), kChunkFrames);
					for (uint32_t i = 0; i < kChunkFrames; ++i) {
						const float l = buf[i * 2u];
						const float r = buf[i * 2u + 1u];
						CHECK(std::isfinite(l) && std::isfinite(r));
						const float mono = 0.5f * (l + r);
						lpf += kAlpha250 * (mono - lpf);
						sumSq += static_cast<double>(lpf * lpf);
					}
				}
				return static_cast<float>(std::sqrt(sumSq / static_cast<double>(chunks * static_cast<int>(kChunkFrames))));
			};

			audio::DspSynth drySynth(44100);
			drySynth.ApplyGenreProfile(music::GenreId::DarkTechno);
			drySynth.SetIntensityLayer(4, true);
			drySynth.NoteOnBassEx(38u, 120u, true, false, music::WobbleRate::None);
			drySynth.TriggerDrum(music::kKick, 124u);
			const float dryLow = measureBelow250Hz(drySynth, 32);

			audio::DspSynth djSynth(44100);
			djSynth.ApplyGenreProfile(music::GenreId::DarkTechno);
			djSynth.SetIntensityLayer(4, true);
			djSynth.SetRailModulation(true, 0.90f);
			djSynth.NoteOnBassEx(38u, 120u, true, false, music::WobbleRate::None);
			djSynth.TriggerDrum(music::kKick, 124u);
			const float djLow = measureBelow250Hz(djSynth, 32);

			CHECK(dryLow > 0.04f);
			CHECK(djLow < dryLow * 0.35f);

			djSynth.SetRailModulation(false, 0.95f);
			for (int c = 0; c < 20; ++c) {
				djSynth.Render(buf.data(), kChunkFrames);
				for (float s : buf) {
					CHECK(std::isfinite(s) && s >= -1.0f && s <= 1.0f);
				}
			}
		}

		// 4. Rapid 16th-note double-bass monitor kick presence & carve stays finite and strong
		{
			audio::DspSynth metalSynth(44100);
			metalSynth.ApplyGenreProfile(music::GenreId::GrooveMetal);
			metalSynth.SetIntensityLayer(4, true);
			metalSynth.SetDoubleBassKickMode(true);
			double kickSumSq = 0.0;
			for (int hit = 0; hit < 8; ++hit) {
				metalSynth.TriggerDrum(music::kKick, 127u);
				metalSynth.NoteOnBassEx(38u, 118u, false, true, music::WobbleRate::None);
				for (int c = 0; c < 18; ++c) {
					metalSynth.Render(buf.data(), kChunkFrames);
					for (uint32_t i = 0; i < kChunkFrames; ++i) {
						const float l = buf[i * 2u];
						const float r = buf[i * 2u + 1u];
						CHECK(std::isfinite(l) && std::isfinite(r));
						CHECK(l >= -1.0f && l <= 1.0f);
						CHECK(r >= -1.0f && r <= 1.0f);
						const float mono = 0.5f * (l + r);
						kickSumSq += static_cast<double>(mono * mono);
					}
				}
			}
			CHECK(std::sqrt(kickSumSq / static_cast<double>(8u * 18u * kChunkFrames)) > 0.05f);
		}

		// 5. Phase 6B.2 Seamless Evolution Bridge, TriggerBuildRhythmHit & Metal Pinch Harmonics render cleanly
		{
			auto engine = std::make_unique<audio::AudioEngine>();
			engine->InitOffline(music::GenreId::DarkTechno);
			engine->SetIntensityLayer(3u);
			engine->SetPlaying(true);
			engine->EnterEvolutionBridge();
			engine->TriggerBuildRhythmHit(music::BuildLaneStyle::Complex, 1u);
			engine->TriggerBuildRhythmHit(music::BuildLaneStyle::Straight, 0u);
			double sumSq = 0.0;
			for (int c = 0; c < 60; ++c) {
				engine->RenderChunk(buf.data(), kChunkFrames);
				for (float s : buf) {
					CHECK(std::isfinite(s) && s >= -1.0f && s <= 1.0f);
					sumSq += static_cast<double>(s * s);
				}
			}
			const audio::AudioTelemetry tel = engine->ReadTelemetry();
			CHECK(tel.songMode == static_cast<uint8_t>(music::SongMode::LockInBuild));
			CHECK(tel.evolutionBridgeActive == 1u);
			CHECK(tel.buildTargetSteps == 3u);
			CHECK(std::sqrt(sumSq / static_cast<double>(60u * kChunkFrames * 2u)) > 0.01f);

			audio::DspSynth pinchSynth(44100);
			pinchSynth.ApplyGenreProfile(music::GenreId::GrooveMetal);
			pinchSynth.SetIntensityLayer(4, true);
			pinchSynth.TriggerPinchHarmonic(62u, 122u, 0.18f);
			double pinchSumSq = 0.0;
			for (int c = 0; c < 30; ++c) {
				pinchSynth.Render(buf.data(), kChunkFrames);
				for (float s : buf) {
					CHECK(std::isfinite(s) && s >= -1.0f && s <= 1.0f);
					pinchSumSq += static_cast<double>(s * s);
				}
			}
			CHECK(std::sqrt(pinchSumSq / static_cast<double>(30u * kChunkFrames * 2u)) > 0.01f);

			for (music::GenreId mg : { music::GenreId::GrooveMetal, music::GenreId::SymphonicMetal }) {
				auto mEngine = std::make_unique<audio::AudioEngine>();
				mEngine->InitOffline(mg);
				mEngine->SetIntensityLayer(4u);
				mEngine->SetPlaying(true);
				mEngine->TriggerBreakdown();
				for (int c = 0; c < 500; ++c) {
					mEngine->RenderChunk(buf.data(), kChunkFrames);
					for (float s : buf) {
						CHECK(std::isfinite(s) && s >= -1.0f && s <= 1.0f);
					}
				}
			}
		}
	}

	void TestPhase6CMetalGuitarAndPowerAccentSanity(int& failures) {
		constexpr uint32_t kChunkFrames = audio::AudioEngine::kRenderChunkFrames;
		std::array<float, kChunkFrames * 2u> buf{};

		// 1. Verify GrooveMetal & SymphonicMetal rhythm chugs, lead guitar, and Heavy Octave/Fifth Power Accent
		//    produce finite, bounded [-1.0, 1.0] stereo output with warm cabinet roll-off above ~3 kHz.
		for (music::GenreId mg : { music::GenreId::GrooveMetal, music::GenreId::SymphonicMetal }) {
			audio::DspSynth synth(44100);
			synth.ApplyGenreProfile(mg);
			synth.SetIntensityLayer(4u, true);

			// Rhythm chug + open chord + lead + power accent
			synth.NoteOnBassEx(38u, 118u, true, true, music::WobbleRate::None);
			synth.NoteOnLeadEx(62u, 112u, true);
			synth.TriggerPinchHarmonic(62u, 120u, 0.20f);

			double totalSumSq = 0.0;
			double highDiffSumSq = 0.0; // Simple 1st-order high-pass proxy emphasizing high-frequency fizz
			float prevMono = 0.0f;

			for (int c = 0; c < 40; ++c) {
				if (c == 16) {
					synth.NoteOnBassEx(38u, 120u, true, false, music::WobbleRate::None);
				}
				synth.Render(buf.data(), kChunkFrames);
				for (uint32_t i = 0; i < kChunkFrames; ++i) {
					const float l = buf[i * 2u];
					const float r = buf[i * 2u + 1u];
					CHECK(std::isfinite(l) && std::isfinite(r));
					CHECK(l >= -1.0f && l <= 1.0f);
					CHECK(r >= -1.0f && r <= 1.0f);
					const float mono = 0.5f * (l + r);
					totalSumSq += static_cast<double>(mono * mono);
					const float diff = mono - prevMono;
					highDiffSumSq += static_cast<double>(diff * diff);
					prevMono = mono;
				}
			}

			const double rms = std::sqrt(totalSumSq / static_cast<double>(40u * kChunkFrames));
			const double diffRms = std::sqrt(highDiffSumSq / static_cast<double>(40u * kChunkFrames));
			CHECK(rms > 0.02);
			CHECK(diffRms < rms * 0.45);
		}

		// 2. External TSF guitar amp/cabinet chain renders bounded and warm
		{
			audio::DspSynth synth(44100);
			synth.ApplyGenreProfile(music::GenreId::GrooveMetal);
			synth.SetIntensityLayer(3u, true);
			std::array<float, kChunkFrames * 2u> extGtr{};
			for (uint32_t i = 0; i < kChunkFrames; ++i) {
				const float phase = static_cast<float>(i) / 44100.0f;
				const float sig = 0.30f * std::sin(2.0f * std::numbers::pi_v<float> * 293.66f * phase);
				extGtr[i * 2u] = sig;
				extGtr[i * 2u + 1u] = sig;
			}
			double sumSq = 0.0;
			for (int c = 0; c < 12; ++c) {
				synth.Render(buf.data(), kChunkFrames, nullptr, 0.0f, extGtr.data(), 1.0f);
				for (float s : buf) {
					CHECK(std::isfinite(s) && s >= -1.0f && s <= 1.0f);
					sumSq += static_cast<double>(s * s);
				}
			}
			CHECK(std::sqrt(sumSq / static_cast<double>(12u * kChunkFrames * 2u)) > 0.015);
		}
	}

	void TestPhase7APhraseBoundaryTransitionsAndCustomRiff(int& failures) {
		constexpr uint32_t kChunkFrames = audio::AudioEngine::kRenderChunkFrames;
		std::array<float, kChunkFrames * 2u> buf{};

		auto pumpChecked = [&](audio::AudioEngine& engine, int chunks) {
			double sumSq = 0.0;
			for (int c = 0; c < chunks; ++c) {
				engine.RenderChunk(buf.data(), kChunkFrames);
				for (uint32_t i = 0; i < kChunkFrames; ++i) {
					const float l = buf[i * 2u];
					const float r = buf[i * 2u + 1u];
					CHECK(std::isfinite(l) && std::isfinite(r));
					CHECK(l >= -1.0f && l <= 1.0f);
					CHECK(r >= -1.0f && r <= 1.0f);
					const float mono = 0.5f * (l + r);
					sumSq += static_cast<double>(mono * mono);
				}
			}
			return static_cast<float>(std::sqrt(sumSq / static_cast<double>(chunks * static_cast<int>(kChunkFrames))));
		};

		// 1. Mid-bar transitions (TrackEvolution, SignatureBreak, Breakdown) NEVER fire mid-bar and execute on stepInBar == 0
		{
			auto engine = std::make_unique<audio::AudioEngine>();
			engine->InitOffline(music::GenreId::GrooveMetal);
			engine->SetIntensityLayer(3u);
			engine->SetPlaying(true);

			// Advance mid-bar (stepInBar around 4..10)
			for (int c = 0; c < 120; ++c) {
				pumpChecked(*engine, 1);
				const audio::AudioTelemetry t = engine->ReadTelemetry();
				if (t.stepInBar >= 4u && t.stepInBar <= 7u) {
					break;
				}
			}
			const audio::AudioTelemetry midTel = engine->ReadTelemetry();
			CHECK(midTel.stepInBar >= 4u);

			// Queue SignatureBreak mid-bar -> must remain pending (1) until stepInBar == 0
			engine->TriggerSignatureBreak();
			pumpChecked(*engine, 2);
			CHECK(engine->ReadTelemetry().pendingTransition != 0u);
			CHECK(engine->ReadTelemetry().signatureBreakActive != 2u);

			bool firedOnDownbeat = false;
			for (int c = 0; c < 600; ++c) {
				pumpChecked(*engine, 1);
				const audio::AudioTelemetry t = engine->ReadTelemetry();
				if (t.signatureBreakActive == 2u) {
					CHECK(t.stepInBar <= 1u); // Executed strictly on bar downbeat
					firedOnDownbeat = true;
					break;
				}
			}
			CHECK(firedOnDownbeat);

			// Wait for break to finish, advance mid-bar, and queue Breakdown -> never starts mid-bar
			for (int c = 0; c < 800; ++c) {
				pumpChecked(*engine, 1);
				const audio::AudioTelemetry t = engine->ReadTelemetry();
				if (t.signatureBreakActive == 0u && t.stepInBar >= 5u && t.stepInBar <= 8u) {
					break;
				}
			}
			engine->TriggerBreakdown();
			pumpChecked(*engine, 2);
			CHECK(!engine->IsBreakdownActive()); // Did NOT cut mid-bar!

			bool bdOnDownbeat = false;
			for (int c = 0; c < 600; ++c) {
				pumpChecked(*engine, 1);
				const audio::AudioTelemetry t = engine->ReadTelemetry();
				if (t.breakdownPhase != audio::kBreakdownPhaseNone) {
					CHECK(t.stepInBar <= 1u);
					bdOnDownbeat = true;
					break;
				}
			}
			CHECK(bdOnDownbeat);
		}

		// 2. CommitRecordedRiff + LeadFlourishGate across all 5 genres produce finite bounded stereo output & telemetry lock
		for (music::GenreId g : {
				music::GenreId::DarkTechno,
				music::GenreId::MelodicHouse,
				music::GenreId::Dubstep,
				music::GenreId::GrooveMetal,
				music::GenreId::SymphonicMetal }) {
			auto engine = std::make_unique<audio::AudioEngine>();
			engine->InitOffline(g);
			engine->SetIntensityLayer(3u);
			engine->SetPlaying(true);
			engine->EnterLockInBuild(true);
			pumpChecked(*engine, 10);

			engine->TriggerBuildRhythmHit(music::BuildLaneStyle::LeadFlourish, 0u);
			const float flourishRms = pumpChecked(*engine, 40);
			CHECK(flourishRms > 0.005f);

			music::RecordedRiffPattern custom{};
			custom.RecordStep(0u, music::BuildLaneStyle::Straight, true);
			custom.RecordStep(4u, music::BuildLaneStyle::Complex, true);
			custom.RecordStep(8u, music::BuildLaneStyle::ChordShift, true);
			custom.RecordStep(12u, music::BuildLaneStyle::LeadFlourish, true);
			engine->CommitRecordedRiff(custom);
			pumpChecked(*engine, 12);
			CHECK(engine->ReadTelemetry().customRiffActive == 1u);
		}
	}

	void TestPhase7BGenreSpecialsAndSoloRibbon(int& failures) {
		constexpr uint32_t kChunkFrames = audio::AudioEngine::kRenderChunkFrames;
		std::array<float, kChunkFrames * 2u> buf{};

		auto pumpChecked = [&](audio::AudioEngine& engine, int chunks) {
			double sumSq = 0.0;
			for (int c = 0; c < chunks; ++c) {
				engine.RenderChunk(buf.data(), kChunkFrames);
				for (uint32_t i = 0; i < kChunkFrames; ++i) {
					const float l = buf[i * 2u];
					const float r = buf[i * 2u + 1u];
					CHECK(std::isfinite(l) && std::isfinite(r));
					CHECK(l >= -1.0f && l <= 1.0f);
					CHECK(r >= -1.0f && r <= 1.0f);
					const float mono = 0.5f * (l + r);
					sumSq += static_cast<double>(mono * mono);
				}
			}
			return static_cast<float>(std::sqrt(sumSq / static_cast<double>(chunks * static_cast<int>(kChunkFrames))));
		};

		// 1. All 5 Genre Specials + Solo Ribbon hit/miss + bar-aligned deactivation render finite bounded stereo audio
		for (music::GenreId g : {
				music::GenreId::DarkTechno,
				music::GenreId::MelodicHouse,
				music::GenreId::Dubstep,
				music::GenreId::GrooveMetal,
				music::GenreId::SymphonicMetal }) {
			auto engine = std::make_unique<audio::AudioEngine>();
			engine->InitOffline(g);
			engine->SetIntensityLayer(3u);
			engine->SetPlaying(true);
			pumpChecked(*engine, 10);

			engine->SetGenreSpecialActive(true, g);
			const float spRms = pumpChecked(*engine, 40);
			CHECK(spRms > 0.005f);
			CHECK(engine->ReadTelemetry().genreSpecialActive == 1u);

			if (g == music::GenreId::GrooveMetal || g == music::GenreId::SymphonicMetal) {
				engine->TriggerSoloRibbonNote(0u, true);
				pumpChecked(*engine, 8);
				engine->TriggerSoloRibbonNote(1u, false); // Mutes/ducks lead cleanly
				pumpChecked(*engine, 8);
				engine->TriggerSoloRibbonNote(2u, true);
				pumpChecked(*engine, 8);
			}

			// Advance mid-bar and request deactivation -> must wait cleanly for bar boundary
			for (int c = 0; c < 120; ++c) {
				pumpChecked(*engine, 1);
				const audio::AudioTelemetry t = engine->ReadTelemetry();
				if (t.stepInBar >= 4u && t.stepInBar <= 8u) {
					break;
				}
			}
			engine->SetGenreSpecialActive(false, g);
			pumpChecked(*engine, 2);
			CHECK(engine->ReadTelemetry().genreSpecialActive != 0u); // Pending until bar boundary

			bool endedOnBar = false;
			for (int c = 0; c < 600; ++c) {
				pumpChecked(*engine, 1);
				const audio::AudioTelemetry t = engine->ReadTelemetry();
				if (t.genreSpecialActive == 0u) {
					CHECK(t.stepInBar <= 1u);
					endedOnBar = true;
					break;
				}
			}
			CHECK(endedOnBar);
		}

		// 2. Breakdown protection: Genre Special activation is safely ignored during Breakdown
		{
			auto engine = std::make_unique<audio::AudioEngine>();
			engine->InitOffline(music::GenreId::DarkTechno);
			engine->SetIntensityLayer(4u);
			engine->SetPlaying(true);
			engine->TriggerBreakdown();
			pumpChecked(*engine, 8);
			CHECK(engine->IsBreakdownActive());
			engine->SetGenreSpecialActive(true, music::GenreId::DarkTechno);
			pumpChecked(*engine, 12);
			CHECK(engine->IsBreakdownActive());
			CHECK(engine->ReadTelemetry().genreSpecialActive == 0u);
		}
	}

	void TestPhase8GuitarAmpCabIrAndBuildNotes(int& failures) {
		// 1. GuitarCabIR 64-tap 4x12 FIR cuts harsh high-frequency fizz above 5 kHz relative to 1.8 kHz passband
		{
			audio::GuitarAmp amp{};
			amp.Init(44100.0f);

			auto measureCabRms = [&](float freqHz) -> double {
				amp.Reset();
				constexpr int kFrames = 2048;
				double sumSq = 0.0;
				for (int i = 0; i < kFrames; ++i) {
					const float x = 0.5f * std::sin(2.0f * std::numbers::pi_v<float> * freqHz * static_cast<float>(i) / 44100.0f);
					float outL = 0.0f;
					float outR = 0.0f;
					amp.ProcessCabOnly(x, x, outL, outR);
					CHECK(std::isfinite(outL) && std::isfinite(outR));
					if (i >= 128) {
						sumSq += static_cast<double>(outL * outL);
					}
				}
				return std::sqrt(sumSq / static_cast<double>(kFrames - 128));
			};

			const double rms1800 = measureCabRms(1800.0f);
			const double rms6500 = measureCabRms(6500.0f);
			CHECK(rms1800 > 0.25);
			CHECK(rms6500 < rms1800 * 0.15);
		}

		// 2. GuitarAmp::ProcessStereo produces finite, bounded [-1.0, 1.0] stereo output with genuine L != R double-tracking width
		{
			audio::GuitarAmp amp{};
			amp.Init(44100.0f);
			amp.TriggerPickTransient(true, 1.0f);

			double diffSq = 0.0;
			double sumSq = 0.0;
			for (int i = 0; i < 2048; ++i) {
				const float t = static_cast<float>(i) / 44100.0f;
				const float sig = 0.45f * std::sin(2.0f * std::numbers::pi_v<float> * 146.83f * t) * std::exp(-t / 0.08f);
				float outL = 0.0f;
				float outR = 0.0f;
				amp.ProcessStereo(sig, sig, 4.4f, true, std::exp(-t / 0.04f), 0.25f, ((i & 1) == 0 ? 0.1f : -0.1f), outL, outR);
				CHECK(std::isfinite(outL) && std::isfinite(outR));
				CHECK(outL >= -1.0f && outL <= 1.0f);
				CHECK(outR >= -1.0f && outR <= 1.0f);
				const float d = outL - outR;
				const float s = outL + outR;
				diffSq += static_cast<double>(d * d);
				sumSq += static_cast<double>(s * s);
			}
			const double diffRms = std::sqrt(diffSq / 2048.0);
			const double sumRms = std::sqrt(sumSq / 2048.0);
			CHECK(sumRms > 0.05);
			CHECK(diffRms > sumRms * 0.15);
		}

		// 3. AudioEngine::TriggerBuildNote across all 5 genres & roles + TriggerSoloRibbonNote with explicit MIDI & climax
		constexpr uint32_t kChunkFrames = audio::AudioEngine::kRenderChunkFrames;
		std::array<float, kChunkFrames * 2u> buf{};
		for (music::GenreId g : {
				music::GenreId::DarkTechno,
				music::GenreId::MelodicHouse,
				music::GenreId::Dubstep,
				music::GenreId::GrooveMetal,
				music::GenreId::SymphonicMetal }) {
			auto engine = std::make_unique<audio::AudioEngine>();
			engine->InitOffline(g);
			engine->SetIntensityLayer(3u);
			engine->SetPlaying(true);
			engine->EnterLockInBuild(false);

			const std::array<music::GateGroupRole, 4> roles = {
				music::GateGroupRole::ChugCluster,
				music::GateGroupRole::HeavyChord,
				music::GateGroupRole::WobbleBurst,
				music::GateGroupRole::LeadFlourish
			};
			double sumSq = 0.0;
			for (size_t rIdx = 0; rIdx < roles.size(); ++rIdx) {
				engine->TriggerBuildNote(static_cast<uint8_t>(45u + rIdx * 5u), roles[rIdx], rIdx == 0u, 116u);
				for (int c = 0; c < 12; ++c) {
					engine->RenderChunk(buf.data(), kChunkFrames);
					for (float s : buf) {
						CHECK(std::isfinite(s) && s >= -1.0f && s <= 1.0f);
						sumSq += static_cast<double>(s * s);
					}
				}
			}
			CHECK(std::sqrt(sumSq / static_cast<double>(4u * 12u * kChunkFrames * 2u)) > 0.01);

			engine->TriggerSoloRibbonNote(0u, true, 74u, true);
			for (int c = 0; c < 12; ++c) {
				engine->RenderChunk(buf.data(), kChunkFrames);
				for (float s : buf) {
					CHECK(std::isfinite(s) && s >= -1.0f && s <= 1.0f);
				}
			}
		}
	}

	void AppendU16LE(std::vector<uint8_t>& out, uint16_t v) {
		out.push_back(static_cast<uint8_t>(v & 0xFFu));
		out.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
	}

	void AppendU32LE(std::vector<uint8_t>& out, uint32_t v) {
		out.push_back(static_cast<uint8_t>(v & 0xFFu));
		out.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
		out.push_back(static_cast<uint8_t>((v >> 16) & 0xFFu));
		out.push_back(static_cast<uint8_t>((v >> 24) & 0xFFu));
	}

	void AppendFourCC(std::vector<uint8_t>& out, const char tag[4]) {
		out.push_back(static_cast<uint8_t>(tag[0]));
		out.push_back(static_cast<uint8_t>(tag[1]));
		out.push_back(static_cast<uint8_t>(tag[2]));
		out.push_back(static_cast<uint8_t>(tag[3]));
	}

	void TestPhase2WavParserAndSampleBank(int& failures) {
		// 1. PCM 16-bit mono 600-sample wavetable with extra JUNK and smpl metadata chunks
		{
			std::vector<uint8_t> wav;
			AppendFourCC(wav, "RIFF");
			AppendU32LE(wav, 0u); // patched below
			AppendFourCC(wav, "WAVE");

			// JUNK chunk (odd size = 5 to also exercise RIFF pad byte handling)
			AppendFourCC(wav, "JUNK");
			AppendU32LE(wav, 5u);
			wav.insert(wav.end(), { 1u, 2u, 3u, 4u, 5u, 0u });

			// fmt chunk
			AppendFourCC(wav, "fmt ");
			AppendU32LE(wav, 16u);
			AppendU16LE(wav, 1u);     // PCM
			AppendU16LE(wav, 1u);     // mono
			AppendU32LE(wav, 44100u); // sample rate
			AppendU32LE(wav, 88200u); // byte rate
			AppendU16LE(wav, 2u);     // block align
			AppendU16LE(wav, 16u);    // bits per sample

			// smpl chunk before data
			AppendFourCC(wav, "smpl");
			AppendU32LE(wav, 36u);
			wav.insert(wav.end(), 36u, 0u);

			// data chunk (600 samples sine)
			constexpr uint32_t kFrames = 600u;
			AppendFourCC(wav, "data");
			AppendU32LE(wav, kFrames * 2u);
			for (uint32_t i = 0u; i < kFrames; ++i) {
				const float s = 0.5f * std::sin(2.0f * std::numbers::pi_v<float> * static_cast<float>(i) / static_cast<float>(kFrames));
				const int16_t pcm = static_cast<int16_t>(std::lround(s * 32767.0f));
				AppendU16LE(wav, static_cast<uint16_t>(pcm));
			}
			const uint32_t riffSize = static_cast<uint32_t>(wav.size() - 8u);
			wav[4] = static_cast<uint8_t>(riffSize & 0xFFu);
			wav[5] = static_cast<uint8_t>((riffSize >> 8) & 0xFFu);
			wav[6] = static_cast<uint8_t>((riffSize >> 16) & 0xFFu);
			wav[7] = static_cast<uint8_t>((riffSize >> 24) & 0xFFu);

			audio::LoadedSample loaded{};
			CHECK(audio::ParseWavFromMemory(wav.data(), wav.size(), true, loaded));
			CHECK(loaded.frameCount == 600u);
			CHECK(loaded.channels == 1u);
			CHECK(loaded.View().Valid());
			float peak = 0.0f;
			for (float x : loaded.samples) {
				CHECK(std::isfinite(x));
				peak = std::max(peak, std::abs(x));
			}
			CHECK(peak > 0.90f && peak <= 0.96f);
		}

		// 2. IEEE Float 32-bit stereo 48 kHz one-shot with LIST chunk -> resampled to 44100 Hz
		{
			std::vector<uint8_t> wav;
			AppendFourCC(wav, "RIFF");
			AppendU32LE(wav, 0u);
			AppendFourCC(wav, "WAVE");

			AppendFourCC(wav, "fmt ");
			AppendU32LE(wav, 16u);
			AppendU16LE(wav, 3u);          // IEEE Float
			AppendU16LE(wav, 2u);          // stereo
			AppendU32LE(wav, 48000u);      // 48 kHz
			AppendU32LE(wav, 48000u * 8u); // byte rate
			AppendU16LE(wav, 8u);          // block align
			AppendU16LE(wav, 32u);         // bits per sample

			AppendFourCC(wav, "LIST");
			AppendU32LE(wav, 12u);
			wav.insert(wav.end(), 12u, 0x20u);

			constexpr uint32_t kFrames48 = 4800u; // 0.10s at 48 kHz -> ~4410 frames at 44.1 kHz
			AppendFourCC(wav, "data");
			AppendU32LE(wav, kFrames48 * 8u);
			for (uint32_t i = 0u; i < kFrames48; ++i) {
				const float t = static_cast<float>(i) / 48000.0f;
				const float l = 0.4f * std::sin(2.0f * std::numbers::pi_v<float> * 220.0f * t);
				const float r = -0.4f * std::sin(2.0f * std::numbers::pi_v<float> * 220.0f * t);
				uint32_t bitsL = 0u, bitsR = 0u;
				std::memcpy(&bitsL, &l, sizeof(float));
				std::memcpy(&bitsR, &r, sizeof(float));
				AppendU32LE(wav, bitsL);
				AppendU32LE(wav, bitsR);
			}
			const uint32_t riffSize = static_cast<uint32_t>(wav.size() - 8u);
			wav[4] = static_cast<uint8_t>(riffSize & 0xFFu);
			wav[5] = static_cast<uint8_t>((riffSize >> 8) & 0xFFu);
			wav[6] = static_cast<uint8_t>((riffSize >> 16) & 0xFFu);
			wav[7] = static_cast<uint8_t>((riffSize >> 24) & 0xFFu);

			audio::LoadedSample loaded{};
			CHECK(audio::ParseWavFromMemory(wav.data(), wav.size(), false, loaded));
			CHECK(loaded.sampleRate == 44100u);
			CHECK(loaded.channels == 2u);
			CHECK(loaded.frameCount >= 4350u && loaded.frameCount <= 4450u);
		}

		// 3. WAVE_FORMAT_EXTENSIBLE (0xFFFE) PCM 24-bit mono
		{
			std::vector<uint8_t> wav;
			AppendFourCC(wav, "RIFF");
			AppendU32LE(wav, 0u);
			AppendFourCC(wav, "WAVE");

			AppendFourCC(wav, "fmt ");
			AppendU32LE(wav, 40u);
			AppendU16LE(wav, 0xFFFEu);
			AppendU16LE(wav, 1u);
			AppendU32LE(wav, 44100u);
			AppendU32LE(wav, 44100u * 3u);
			AppendU16LE(wav, 3u);
			AppendU16LE(wav, 24u);
			AppendU16LE(wav, 22u); // cbSize
			AppendU16LE(wav, 24u); // validBitsPerSample
			AppendU32LE(wav, 4u);  // channelMask
			// KSDATAFORMAT_SUBTYPE_PCM
			AppendU32LE(wav, 1u);
			const std::array<uint8_t, 12> tail = {
				0x00u, 0x00u, 0x10u, 0x00u, 0x80u, 0x00u,
				0x00u, 0xAAu, 0x00u, 0x38u, 0x9Bu, 0x71u
			};
			wav.insert(wav.end(), tail.begin(), tail.end());

			constexpr uint32_t kFrames = 1024u;
			AppendFourCC(wav, "data");
			AppendU32LE(wav, kFrames * 3u);
			for (uint32_t i = 0u; i < kFrames; ++i) {
				const int32_t val = static_cast<int32_t>(4000000.0 * std::sin(2.0 * std::numbers::pi * static_cast<double>(i) / 128.0));
				wav.push_back(static_cast<uint8_t>(val & 0xFF));
				wav.push_back(static_cast<uint8_t>((val >> 8) & 0xFF));
				wav.push_back(static_cast<uint8_t>((val >> 16) & 0xFF));
			}
			const uint32_t riffSize = static_cast<uint32_t>(wav.size() - 8u);
			wav[4] = static_cast<uint8_t>(riffSize & 0xFFu);
			wav[5] = static_cast<uint8_t>((riffSize >> 8) & 0xFFu);
			wav[6] = static_cast<uint8_t>((riffSize >> 16) & 0xFFu);
			wav[7] = static_cast<uint8_t>((riffSize >> 24) & 0xFFu);

			audio::LoadedSample loaded{};
			CHECK(audio::ParseWavFromMemory(wav.data(), wav.size(), false, loaded));
			CHECK(loaded.frameCount > 900u);
		}

		// 4. Keyword auto-classification checks
		CHECK(audio::ClassifyFilenameKeyword("Burial  Style Kick-01", audio::LooseScanScope::Drum) == audio::SampleCategory::Kick);
		CHECK(audio::ClassifyFilenameKeyword("hcr-01", audio::LooseScanScope::Drum) == audio::SampleCategory::HatClosed);
		CHECK(audio::ClassifyFilenameKeyword("hor-01", audio::LooseScanScope::Drum) == audio::SampleCategory::HatOpen);
		CHECK(audio::ClassifyFilenameKeyword("sdr-01", audio::LooseScanScope::Drum) == audio::SampleCategory::Snare);
		CHECK(audio::ClassifyFilenameKeyword("SS_IR - WET - Clap 2", audio::LooseScanScope::Drum) == audio::SampleCategory::Clap);
		CHECK(audio::ClassifyFilenameKeyword("AKWF_bsaw_0001", audio::LooseScanScope::Wavetable) == audio::SampleCategory::BassWavetable);
		CHECK(audio::ClassifyFilenameKeyword("AKWF_saw_0050", audio::LooseScanScope::Wavetable) == audio::SampleCategory::LeadWavetable);
		CHECK(audio::ClassifyFilenameKeyword("AKWF_granular_0044", audio::LooseScanScope::Wavetable) == audio::SampleCategory::PadWavetable);
		CHECK(audio::ClassifyFilenameKeyword("AKWF_sin_0001", audio::LooseScanScope::Wavetable) == audio::SampleCategory::SubWavetable);
		CHECK(audio::ClassifyFilenameKeyword("AKWF_tri_0025", audio::LooseScanScope::Wavetable) == audio::SampleCategory::SubWavetable);
		CHECK(audio::ClassifyFilenameKeyword("28riser_xs_07", audio::LooseScanScope::Fx) == audio::SampleCategory::Riser);

		// 5. Real FREEBASS_SAMPLES_DIR loading verification
#ifdef FREEBASS_SAMPLES_DIR
		{
			audio::SampleBank bank;
			CHECK(bank.LoadFromDirectory(FREEBASS_SAMPLES_DIR));
			CHECK(bank.TotalLoadedCount() >= 13u);
			CHECK(bank.Count(audio::SampleCategory::Kick) >= 1u);
			CHECK(bank.Count(audio::SampleCategory::Snare) >= 2u);
			CHECK(bank.Count(audio::SampleCategory::Clap) >= 1u);
			CHECK(bank.Count(audio::SampleCategory::HatClosed) >= 1u);
			CHECK(bank.Count(audio::SampleCategory::HatOpen) >= 1u);
			CHECK(bank.Count(audio::SampleCategory::SubWavetable) >= 2u);
			CHECK(bank.Count(audio::SampleCategory::BassWavetable) >= 1u);
			CHECK(bank.Count(audio::SampleCategory::LeadWavetable) >= 1u);
			CHECK(bank.Count(audio::SampleCategory::PadWavetable) >= 1u);
			CHECK(bank.Count(audio::SampleCategory::Riser) >= 2u);
			CHECK(bank.GetView(audio::SampleCategory::SubWavetable, 0u).frameCount == 600u);
		}
#endif
	}

	void TestPhase2EdmSynthAndDjAudioEngine(int& failures) {
		constexpr uint32_t kChunkFrames = audio::DjAudioEngine::kRenderChunkFrames;
		std::array<float, kChunkFrames * 2u> buf{};

		// 1. EdmSynth stereo reverb tail & L/R spread check
		{
			auto synth = std::make_unique<audio::EdmSynth>(44100u);
			synth->SetBusStates({ 0.8f, 0.85f, 0.8f, 0.8f }, { true, true, true, true }, { false, false, false, false }, { false, false, false, false }, 3u);
			synth->TriggerSynthNote(62u, 0.95f, 0.08f, true, false, false);

			for (int c = 0; c < 24; ++c) {
				synth->ProcessStereo(buf.data(), kChunkFrames);
			}

			double tailEnergy = 0.0;
			double stereoDiff = 0.0;
			for (int c = 0; c < 40; ++c) {
				synth->ProcessStereo(buf.data(), kChunkFrames);
				for (uint32_t i = 0u; i < kChunkFrames; ++i) {
					const float l = buf[i * 2u];
					const float r = buf[i * 2u + 1u];
					CHECK(std::isfinite(l) && std::isfinite(r));
					CHECK(l >= -1.0f && l <= 1.0f && r >= -1.0f && r <= 1.0f);
					tailEnergy += static_cast<double>(l * l + r * r);
					stereoDiff += static_cast<double>(std::abs(l - r));
				}
			}
			CHECK(tailEnergy > 0.01);
			CHECK(stereoDiff > 0.05);
		}

		// 2. EdmSynth Master Live DJ HPF low-end attenuation check
		{
			auto measureLowEnd = [&](bool filterHeld) -> double {
				auto synth = std::make_unique<audio::EdmSynth>(44100u);
				synth->SetBusStates({ 0.0f, 0.0f, 0.9f, 0.0f }, { false, false, true, false }, { false, false, false, false }, { false, false, false, false }, 2u);
				synth->SetLiveFilterHeld(filterHeld);

				// Warm up HPF sweep when held (~0.9s)
				if (filterHeld) {
					for (int c = 0; c < 155; ++c) {
						synth->ProcessStereo(buf.data(), kChunkFrames);
					}
				}

				synth->TriggerBassNote(38u, 0.95f, 0.50f, false, false, false);
				float lpState = 0.0f;
				double lowEnergy = 0.0;
				for (int c = 0; c < 35; ++c) {
					synth->ProcessStereo(buf.data(), kChunkFrames);
					for (uint32_t i = 0u; i < kChunkFrames; ++i) {
						const float mono = 0.5f * (buf[i * 2u] + buf[i * 2u + 1u]);
						lpState += (mono - lpState) * 0.021f; // ~150 Hz low-end monitor
						lowEnergy += static_cast<double>(lpState * lpState);
					}
				}
				return lowEnergy;
			};

			const double dryBassLow = measureLowEnd(false);
			const double filteredBassLow = measureLowEnd(true);
			CHECK(dryBassLow > 0.5);
			CHECK(filteredBassLow < dryBassLow * 0.20);
		}

		// 3. DjAudioEngine 64-bar Blueprint offline render: BreakdownFallback (kick stripped) vs PeakDrop
		{
			auto dj = std::make_unique<audio::DjAudioEngine>();
			dj->InitOffline(42u, true);

			constexpr int kChunksPerBar = static_cast<int>((44100.0 * 60.0 * 4.0 / 132.0) / kChunkFrames) + 1;
			bool sawGrooveBuild = false;
			bool sawMidBoss = false;
			bool sawBreakdownFallback = false;
			bool sawPeakDrop = false;
			uint32_t hitsBeforeBreakdown = 0u;
			uint32_t hitsEndBreakdown = 0u;
			uint32_t hitsAfterPeakDrop = 0u;

			// Render ~45 bars (~14000 chunks? wait: 1 bar at 132 BPM = 1.818s = 80181 samples = ~313 chunks)
			// 44 bars * 314 = 13816 chunks -> very fast (<150 ms in Release)
			for (int barStep = 0; barStep < 44; ++barStep) {
				for (int c = 0; c < 314; ++c) {
					dj->RenderChunk(buf.data(), kChunkFrames);
					for (float s : buf) {
						CHECK(std::isfinite(s) && s >= -1.0f && s <= 1.0f);
					}
				}
				const audio::DjTelemetry t = dj->ReadTelemetry();
				const auto sec = static_cast<music::StageSectionKind>(t.sectionKind);
				if (sec == music::StageSectionKind::GrooveBuild) sawGrooveBuild = true;
				if (sec == music::StageSectionKind::MidBoss) sawMidBoss = true;
				if (sec == music::StageSectionKind::BreakdownFallback) {
					if (!sawBreakdownFallback) {
						hitsBeforeBreakdown = t.busHitCounter[0];
						sawBreakdownFallback = true;
					}
					CHECK(!t.breakdownMergeActive);
					hitsEndBreakdown = t.busHitCounter[0];
				}
				if (sec == music::StageSectionKind::PeakDrop) {
					sawPeakDrop = true;
					hitsAfterPeakDrop = t.busHitCounter[0];
				}
			}

			(void)kChunksPerBar;
			CHECK(sawGrooveBuild);
			CHECK(sawMidBoss);
			CHECK(sawBreakdownFallback);
			CHECK(sawPeakDrop);
			CHECK(hitsBeforeBreakdown > 80u);
			// During BreakdownFallback (after entering bar 32), kick hits stop incrementing
			CHECK(hitsEndBreakdown <= hitsBeforeBreakdown + 4u);
			CHECK(hitsAfterPeakDrop > hitsEndBreakdown + 8u);
		}

		// 4. DjAudioEngine Drive Zone -> PeakGauge -> Weapon-Only Overheat (uncapped DJ fader) -> Manual Cool-Off (<= 65%)
		{
			auto dj = std::make_unique<audio::DjAudioEngine>();
			dj->InitOffline(7u, true);
			dj->UnlockAllBuses();
			dj->SetBusVolume(2u, 1.0f); // Drive Zone

			bool sawPeakFilling = false;
			bool sawOverheatStart = false;
			bool stayedHotAboveThreshold = false;
			bool sawOverheatCleared = false;

			for (int barStep = 0; barStep < 14; ++barStep) {
				for (int c = 0; c < 314; ++c) {
					dj->RenderChunk(buf.data(), kChunkFrames);
				}
				const audio::DjTelemetry t = dj->ReadTelemetry();
				if (t.busPeakGauge[2] > 0.25f && !t.busWeaponOverheated[2]) {
					sawPeakFilling = true;
				}
				if (t.busWeaponOverheated[2]) {
					if (!sawOverheatStart) {
						sawOverheatStart = true;
						CHECK(t.busVolume[2] > 0.99f); // Never auto-dropped or capped!
					} else if (!stayedHotAboveThreshold) {
						stayedHotAboveThreshold = true;
						CHECK(t.busPeakGauge[2] > 0.98f); // Does not cool while volume > 65%
						dj->SetBusVolume(2u, 0.65f);
					}
				} else if (sawOverheatStart && stayedHotAboveThreshold) {
					sawOverheatCleared = true;
					CHECK(std::abs(t.busVolume[2] - 0.65f) < 0.02f);
					CHECK(t.busPeakGauge[2] < 0.01f);
				}
			}

			CHECK(sawPeakFilling);
			CHECK(sawOverheatStart);
			CHECK(stayedHotAboveThreshold);
			CHECK(sawOverheatCleared);
		}

		// 5. DjAudioEngine BreakdownBonus when MidBoss is defeated before Bar 32:
		//    Bars 32-33 TensionRiser (zero kick hits) -> Bars 34-39 HeavyDrop (heavy kicks return)
		{
			auto dj = std::make_unique<audio::DjAudioEngine>();
			dj->InitOffline(11u, true);
			dj->NotifyMidBossDefeated();

			bool sawTensionRiser = false;
			bool sawHeavyDrop = false;
			uint32_t kickHitsAtRiserStart = 0u;
			uint32_t kickHitsAtRiserEnd = 0u;
			uint32_t kickHitsAtHeavyDropEnd = 0u;
			for (int barStep = 0; barStep < 37; ++barStep) {
				for (int c = 0; c < 314; ++c) {
					dj->RenderChunk(buf.data(), kChunkFrames);
				}
				const audio::DjTelemetry t = dj->ReadTelemetry();
				if (static_cast<music::StageSectionKind>(t.sectionKind) == music::StageSectionKind::BreakdownBonus) {
					CHECK(t.breakdownMergeActive);
					if (t.breakdownSubPhase == audio::BreakdownSubPhase::TensionRiser) {
						if (!sawTensionRiser) {
							sawTensionRiser = true;
							kickHitsAtRiserStart = t.busHitCounter[0];
						}
						kickHitsAtRiserEnd = t.busHitCounter[0];
					} else if (t.breakdownSubPhase == audio::BreakdownSubPhase::HeavyDrop) {
						sawHeavyDrop = true;
						kickHitsAtHeavyDropEnd = t.busHitCounter[0];
					}
				}
			}
			CHECK(sawTensionRiser);
			CHECK(sawHeavyDrop);
			CHECK(kickHitsAtRiserEnd == kickHitsAtRiserStart);
			CHECK(kickHitsAtHeavyDropEnd > kickHitsAtRiserEnd);
		}
	}

	void TestPhase4BreakdownSubPhasesAndFallback(int& failures) {
		constexpr uint32_t kChunkFrames = audio::DjAudioEngine::kRenderChunkFrames;
		std::array<float, kChunkFrames * 2u> buf{};

		// Path A: Mid-Boss defeated -> Bars 32-33 TensionRiser -> Bars 34-39 HeavyDrop -> Bar 40 PeakDrop (None)
		{
			auto dj = std::make_unique<audio::DjAudioEngine>();
			dj->InitOffline(17u, true);
			dj->NotifyMidBossDefeated();

			bool sawRiser = false;
			bool sawHeavyDrop = false;
			bool sawPeakDropExit = false;
			float maxRiserProg = 0.0f;
			float maxDropProg = 0.0f;
			uint32_t kicksBeforeRiser = 0u;
			uint32_t kicksDuringRiserEnd = 0u;
			uint32_t kicksAfterDrop = 0u;
			double dropEnergySq = 0.0;
			uint32_t dropFrames = 0u;

			for (int barStep = 0; barStep < 42; ++barStep) {
				for (int c = 0; c < 314; ++c) {
					dj->RenderChunk(buf.data(), kChunkFrames);
					for (uint32_t i = 0u; i < kChunkFrames; ++i) {
						const float l = buf[i * 2u];
						const float r = buf[i * 2u + 1u];
						CHECK(std::isfinite(l) && std::isfinite(r));
						CHECK(l >= -1.0f && l <= 1.0f && r >= -1.0f && r <= 1.0f);
						if (sawHeavyDrop && !sawPeakDropExit) {
							const float mono = 0.5f * (l + r);
							dropEnergySq += static_cast<double>(mono * mono);
							++dropFrames;
						}
					}
				}
				const audio::DjTelemetry t = dj->ReadTelemetry();
				const auto sec = static_cast<music::StageSectionKind>(t.sectionKind);
				if (sec == music::StageSectionKind::BreakdownBonus) {
					CHECK(t.breakdownMergeActive);
					if (t.breakdownSubPhase == audio::BreakdownSubPhase::TensionRiser) {
						if (!sawRiser) {
							sawRiser = true;
							kicksBeforeRiser = t.busHitCounter[0];
						}
						CHECK(t.currentBar == 32u || t.currentBar == 33u);
						maxRiserProg = std::max(maxRiserProg, t.breakdownProgress01);
						kicksDuringRiserEnd = t.busHitCounter[0];
					} else if (t.breakdownSubPhase == audio::BreakdownSubPhase::HeavyDrop) {
						sawHeavyDrop = true;
						CHECK(t.currentBar >= 34u && t.currentBar <= 39u);
						maxDropProg = std::max(maxDropProg, t.breakdownProgress01);
						kicksAfterDrop = t.busHitCounter[0];
					}
				} else if (sec == music::StageSectionKind::PeakDrop) {
					sawPeakDropExit = true;
					CHECK(t.breakdownSubPhase == audio::BreakdownSubPhase::None);
					CHECK(!t.breakdownMergeActive);
				}
			}

			CHECK(sawRiser);
			CHECK(sawHeavyDrop);
			CHECK(sawPeakDropExit);
			CHECK(maxRiserProg > 0.45f);
			CHECK(maxDropProg > 0.75f);
			CHECK(kicksDuringRiserEnd == kicksBeforeRiser);
			CHECK(kicksAfterDrop > kicksDuringRiserEnd + 10u);
			CHECK(dropFrames > 0u);
			CHECK(std::sqrt(dropEnergySq / static_cast<double>(dropFrames)) > 0.05f);
		}

		// Path B: Mid-Boss escaped -> BreakdownFallback Bars 32-37 (None, no kicks) -> Bars 38-39 (TensionRiser, no kicks) -> Bar 40 PeakDrop
		{
			auto dj = std::make_unique<audio::DjAudioEngine>();
			dj->InitOffline(23u, true);

			bool sawFallbackCalm = false;
			bool sawFallbackRiser = false;
			bool sawPeakDropReturn = false;
			uint32_t kicksAtFallbackStart = 0u;
			uint32_t kicksAtFallbackEnd = 0u;
			uint32_t kicksAfterPeak = 0u;

			for (int barStep = 0; barStep < 42; ++barStep) {
				for (int c = 0; c < 314; ++c) {
					dj->RenderChunk(buf.data(), kChunkFrames);
					for (float s : buf) {
						CHECK(std::isfinite(s) && s >= -1.0f && s <= 1.0f);
					}
				}
				const audio::DjTelemetry t = dj->ReadTelemetry();
				const auto sec = static_cast<music::StageSectionKind>(t.sectionKind);
				if (sec == music::StageSectionKind::BreakdownFallback) {
					CHECK(!t.breakdownMergeActive);
					if (!sawFallbackCalm && !sawFallbackRiser) {
						kicksAtFallbackStart = t.busHitCounter[0];
					}
					if (t.currentBar <= 37u) {
						sawFallbackCalm = true;
						CHECK(t.breakdownSubPhase == audio::BreakdownSubPhase::None);
					} else {
						sawFallbackRiser = true;
						CHECK(t.breakdownSubPhase == audio::BreakdownSubPhase::TensionRiser);
					}
					kicksAtFallbackEnd = t.busHitCounter[0];
				} else if (sec == music::StageSectionKind::PeakDrop) {
					sawPeakDropReturn = true;
					CHECK(t.breakdownSubPhase == audio::BreakdownSubPhase::None);
					kicksAfterPeak = t.busHitCounter[0];
				}
			}

			CHECK(sawFallbackCalm);
			CHECK(sawFallbackRiser);
			CHECK(sawPeakDropReturn);
			CHECK(kicksAtFallbackEnd == kicksAtFallbackStart);
			CHECK(kicksAfterPeak > kicksAtFallbackEnd + 4u);
		}
	}

	void TestPhase5SmoothTransitionsAndMixDeClutter(int& failures) {
		constexpr uint32_t kChunkFrames = audio::DjAudioEngine::kRenderChunkFrames;
		std::array<float, kChunkFrames * 2u> buf{};

		auto dj = std::make_unique<audio::DjAudioEngine>();
		dj->InitOffline(42u, true);
		dj->UnlockAllBuses();
		dj->SetBusVolume(0u, 0.85f);
		dj->SetBusVolume(1u, 0.78f);
		dj->SetBusVolume(2u, 0.82f);
		dj->SetBusVolume(3u, 0.80f);
		dj->NotifyMidBossDefeated();

		// Render Bars 0..29 normally, then monitor Bars 30..41 sample-by-sample across seams
		for (int barStep = 0; barStep < 30; ++barStep) {
			for (int c = 0; c < 314; ++c) {
				dj->RenderChunk(buf.data(), kChunkFrames);
			}
		}

		float prevSampleL = 0.0f;
		float prevSampleR = 0.0f;
		bool hasPrev = false;
		float maxStepDelta31To32 = 0.0f;
		float maxStepDelta33To34 = 0.0f;
		float maxStepDelta39To40 = 0.0f;

		double bar33BuildSq = 0.0;
		uint32_t bar33BuildFrames = 0u;
		double bar33BreathSq = 0.0;
		uint32_t bar33BreathFrames = 0u;

		for (int step = 0; step < 13 * 314; ++step) {
			const audio::DjTelemetry before = dj->ReadTelemetry();
			dj->RenderChunk(buf.data(), kChunkFrames);
			const audio::DjTelemetry after = dj->ReadTelemetry();

			float chunkMaxDelta = 0.0f;
			for (uint32_t i = 0u; i < kChunkFrames; ++i) {
				const float l = buf[i * 2u];
				const float r = buf[i * 2u + 1u];
				CHECK(std::isfinite(l) && std::isfinite(r));
				CHECK(l >= -1.0f && l <= 1.0f && r >= -1.0f && r <= 1.0f);
				if (hasPrev) {
					chunkMaxDelta = std::max(chunkMaxDelta, std::max(std::abs(l - prevSampleL), std::abs(r - prevSampleR)));
				}
				prevSampleL = l;
				prevSampleR = r;
				hasPrev = true;

				if (after.currentBar == 33u) {
					const float mono = 0.5f * (l + r);
					const double e2 = static_cast<double>(mono * mono);
					if (after.beatPhase >= 0.0f && before.currentBar == 33u) {
						// Accumulate energy across early build vs late breath pocket
						// Approximate beat-in-bar via chunk progress inside bar 33
					}
					(void)e2;
				}
			}

			if (before.currentBar == 31u && after.currentBar == 32u) {
				maxStepDelta31To32 = std::max(maxStepDelta31To32, chunkMaxDelta);
			} else if (before.currentBar == 33u && after.currentBar == 34u) {
				maxStepDelta33To34 = std::max(maxStepDelta33To34, chunkMaxDelta);
			} else if (before.currentBar == 39u && after.currentBar == 40u) {
				maxStepDelta39To40 = std::max(maxStepDelta39To40, chunkMaxDelta);
			}

			if (after.currentBar == 33u) {
				// Use beat index approximated from chunks rendered inside bar 33 (~313 chunks/bar)
				// Wait: we can measure directly by counting chunks since entering bar 33
				static_cast<void>(0);
			}
		}

		// Measure Bar 33 breath pocket energy explicitly with a fresh short pass
		{
			auto djB = std::make_unique<audio::DjAudioEngine>();
			djB->InitOffline(42u, true);
			djB->UnlockAllBuses();
			djB->NotifyMidBossDefeated();

			bool enteredBar33 = false;
			int bar33Chunk = 0;
			for (int c = 0; c < 35 * 320; ++c) {
				djB->RenderChunk(buf.data(), kChunkFrames);
				const audio::DjTelemetry t = djB->ReadTelemetry();
				if (t.currentBar == 33u) {
					enteredBar33 = true;
					double sq = 0.0;
					for (uint32_t i = 0u; i < kChunkFrames; ++i) {
						const float m = 0.5f * (buf[i * 2u] + buf[i * 2u + 1u]);
						sq += static_cast<double>(m * m);
					}
					// ~313 chunks per bar at 132 BPM: beats 0..2.25 ~ chunks 0..175, beats 2.75..3.95 ~ chunks 215..308
					if (bar33Chunk >= 15 && bar33Chunk <= 170) {
						bar33BuildSq += sq;
						bar33BuildFrames += kChunkFrames;
					} else if (bar33Chunk >= 220 && bar33Chunk <= 305) {
						bar33BreathSq += sq;
						bar33BreathFrames += kChunkFrames;
					}
					++bar33Chunk;
				} else if (enteredBar33 && t.currentBar > 33u) {
					break;
				}
			}
		}

		CHECK(maxStepDelta31To32 < 0.85f);
		CHECK(maxStepDelta33To34 < 0.85f);
		CHECK(maxStepDelta39To40 < 0.85f);
		CHECK(bar33BuildFrames > 0u && bar33BreathFrames > 0u);
		const double buildRms = std::sqrt(bar33BuildSq / static_cast<double>(bar33BuildFrames));
		const double breathRms = std::sqrt(bar33BreathSq / static_cast<double>(bar33BreathFrames));
		CHECK(breathRms < buildRms * 0.72);
	}

	void TestPhase6ACountInLooperAndTrackFx(int& failures) {
		constexpr uint32_t kChunkFrames = audio::DjAudioEngine::kRenderChunkFrames;
		std::array<float, kChunkFrames * 2u> buf{};

		// 1. Per-bus latching Key 1 Filter/FX and momentary Key 2 Performance Pad
		{
			auto dj = std::make_unique<audio::DjAudioEngine>();
			dj->InitOffline(5u, true);
			dj->UnlockAllBuses();

			dj->SetActiveBus(0u);
			dj->ToggleActiveBusFilter();
			dj->RenderChunk(buf.data(), kChunkFrames);
			CHECK(dj->ReadTelemetry().busFilterLatched[0]);
			CHECK(!dj->ReadTelemetry().busFilterLatched[1]);

			dj->SetActiveBus(2u);
			dj->ToggleActiveBusFilter();
			dj->RenderChunk(buf.data(), kChunkFrames);
			CHECK(dj->ReadTelemetry().busFilterLatched[0]);
			CHECK(dj->ReadTelemetry().busFilterLatched[2]);

			// Toggle Bus 0 back off while Bus 2 remains latched
			dj->SetActiveBus(0u);
			dj->ToggleActiveBusFilter();
			dj->RenderChunk(buf.data(), kChunkFrames);
			CHECK(!dj->ReadTelemetry().busFilterLatched[0]);
			CHECK(dj->ReadTelemetry().busFilterLatched[2]);

			// Momentary Key 2 responds immediately on hold/release
			dj->SetActiveBusPerfPadHeld(true);
			dj->RenderChunk(buf.data(), kChunkFrames);
			CHECK(dj->ReadTelemetry().busAltActive[0]);
			dj->SetActiveBusPerfPadHeld(false);
			dj->RenderChunk(buf.data(), kChunkFrames);
			CHECK(!dj->ReadTelemetry().busAltActive[0]);
		}

		// 2. 4-Beat Count-In 2-Bar Looper state machine:
		//    Idle -> WaitingForBar -> CountIn (beats 1..4) -> Recording (2 bars / 32 steps) -> Playing
		{
			auto dj = std::make_unique<audio::DjAudioEngine>();
			dj->InitOffline(5u, true);
			dj->UnlockAllBuses();
			dj->SetActiveBus(0u);
			dj->RenderChunk(buf.data(), kChunkFrames);
			CHECK(dj->ReadTelemetry().busLoopState[0] == audio::BusLoopState::Idle);

			dj->PressActiveBusLooper();
			dj->RenderChunk(buf.data(), kChunkFrames);
			CHECK(dj->ReadTelemetry().busLoopState[0] == audio::BusLoopState::WaitingForBar);

			bool sawCountIn1 = false;
			bool sawCountIn2 = false;
			bool sawCountIn3 = false;
			bool sawCountIn4 = false;
			bool sawRecording = false;
			bool sawPlaying = false;
			float maxRecProg = 0.0f;

			// Render up to 5 bars (~1600 chunks) to step through WaitingForBar -> CountIn -> Recording -> Playing
			for (int c = 0; c < 1600; ++c) {
				const audio::DjTelemetry tBefore = dj->ReadTelemetry();
				if (tBefore.busLoopState[0] == audio::BusLoopState::Recording) {
					// Perform a rhythmic Key 2 groove: hold on beats 0..1 (progress < 0.25 or 0.5..0.75), release on 2..3
					const bool hold = (tBefore.beatPhase < 0.5f);
					dj->SetActiveBusPerfPadHeld(hold);
				} else if (tBefore.busLoopState[0] == audio::BusLoopState::Playing) {
					dj->SetActiveBusPerfPadHeld(false);
				}

				dj->RenderChunk(buf.data(), kChunkFrames);
				const audio::DjTelemetry t = dj->ReadTelemetry();
				const auto st = t.busLoopState[0];
				if (st == audio::BusLoopState::CountIn) {
					if (t.activeLoopCountInBeat == 1u) sawCountIn1 = true;
					if (t.activeLoopCountInBeat == 2u) sawCountIn2 = true;
					if (t.activeLoopCountInBeat == 3u) sawCountIn3 = true;
					if (t.activeLoopCountInBeat == 4u) sawCountIn4 = true;
				} else if (st == audio::BusLoopState::Recording) {
					sawRecording = true;
					maxRecProg = std::max(maxRecProg, t.activeLoopRecProgress01);
				} else if (st == audio::BusLoopState::Playing) {
					sawPlaying = true;
					break;
				}
			}

			CHECK(sawCountIn1 && sawCountIn2 && sawCountIn3 && sawCountIn4);
			CHECK(sawRecording);
			CHECK(maxRecProg > 0.85f);
			CHECK(sawPlaying);
			CHECK(dj->ReadTelemetry().busLoopLocked[0]);

			// Switch to another active bus and verify looped Bus 0 replays BOTH true & false steps!
			dj->SetActiveBus(3u);
			dj->RenderChunk(buf.data(), kChunkFrames);
			bool sawLoopTrue = false;
			bool sawLoopFalse = false;
			for (int c = 0; c < 650; ++c) {
				dj->RenderChunk(buf.data(), kChunkFrames);
				const audio::DjTelemetry t = dj->ReadTelemetry();
				CHECK(t.activeBus == 3u);
				CHECK(t.busLoopState[0] == audio::BusLoopState::Playing);
				if (t.busAltActive[0]) sawLoopTrue = true;
				else sawLoopFalse = true;
			}
			CHECK(sawLoopTrue && sawLoopFalse);

			// Switch back and press Space/Cross to cancel loop cleanly back to Idle
			dj->SetActiveBus(0u);
			dj->PressActiveBusLooper();
			dj->RenderChunk(buf.data(), kChunkFrames);
			CHECK(dj->ReadTelemetry().busLoopState[0] == audio::BusLoopState::Idle);
			CHECK(!dj->ReadTelemetry().busLoopLocked[0]);
		}
	}

	void TestPhase6ATrackSpecificAudioAndOverheat(int& failures) {
		constexpr uint32_t kChunkFrames = audio::DjAudioEngine::kRenderChunkFrames;
		std::array<float, kChunkFrames * 2u> buf{};

		// 1. Render offline audio across all 4 buses with latched 1, held 2, and armed track-specific 3 fills
		//    (including Bus 3's replaced hypnotic base arp!) asserting finite, bounded [-1.0, 1.0] output.
		for (uint8_t bus = 0u; bus < audio::kDjBusCount; ++bus) {
			auto dj = std::make_unique<audio::DjAudioEngine>();
			dj->InitOffline(11u + bus, true);
			dj->UnlockAllBuses();
			for (uint8_t b = 0u; b < audio::kDjBusCount; ++b) {
				dj->SetBusVolume(b, (b == bus) ? 0.85f : 0.45f);
			}
			dj->SetActiveBus(bus);
			dj->ToggleActiveBusFilter();
			dj->ArmQuantizedFillForActiveBus();

			double sumSq = 0.0;
			uint32_t totalSamples = 0u;
			// Render 4 bars (covering normal groove + perf pad + Bar-4 track-specific fill)
			for (int barStep = 0; barStep < 4; ++barStep) {
				dj->SetActiveBusPerfPadHeld((barStep % 2) == 1);
				for (int c = 0; c < 314; ++c) {
					dj->RenderChunk(buf.data(), kChunkFrames);
					for (float s : buf) {
						CHECK(std::isfinite(s) && s >= -1.0f && s <= 1.0f);
						sumSq += static_cast<double>(s * s);
						++totalSamples;
					}
				}
			}
			const float rms = static_cast<float>(std::sqrt(sumSq / static_cast<double>(totalSamples)));
			CHECK(rms > 0.02f);
		}

		// 2. Verify Weapon-Only Overheat never lowers/caps busVolume and requires <= 0.65f to cool
		{
			auto dj = std::make_unique<audio::DjAudioEngine>();
			dj->InitOffline(19u, true);
			dj->UnlockAllBuses();
			dj->SetBusVolume(3u, 0.96f);

			bool overheated = false;
			for (int c = 0; c < 2500; ++c) {
				dj->RenderChunk(buf.data(), kChunkFrames);
				const audio::DjTelemetry t = dj->ReadTelemetry();
				if (t.busWeaponOverheated[3]) {
					overheated = true;
					CHECK(t.busVolume[3] > 0.94f);
					break;
				}
			}
			CHECK(overheated);

			// Holding at 0.72f (> 0.65f) must NOT cool overheat
			dj->SetBusVolume(3u, 0.72f);
			for (int c = 0; c < 700; ++c) {
				dj->RenderChunk(buf.data(), kChunkFrames);
			}
			CHECK(dj->ReadTelemetry().busWeaponOverheated[3]);
			CHECK(dj->ReadTelemetry().busPeakGauge[3] > 0.98f);

			// Lowering to 0.62f (<= 0.65f) for ~2.2 bars drains gauge and clears overheat
			dj->SetBusVolume(3u, 0.62f);
			for (int c = 0; c < 750; ++c) {
				dj->RenderChunk(buf.data(), kChunkFrames);
			}
			CHECK(!dj->ReadTelemetry().busWeaponOverheated[3]);
			CHECK(dj->ReadTelemetry().busPeakGauge[3] < 0.01f);
		}
	}

	void TestActionScoreAutoMixAndNearMissDip(int& failures) {
		constexpr uint32_t kChunkFrames = audio::DjAudioEngine::kRenderChunkFrames;
		std::array<float, kChunkFrames * 2u> buf{};

		auto dj = std::make_unique<audio::DjAudioEngine>();
		dj->InitOffline(23u, true);

		// 1. SetAutoMixTargets unlocks all 4 buses, smoothly converges volumes (~450ms), and suppresses overheat lockouts
		dj->SetAutoMixTargets(0.84f, 0.90f, 0.78f, 0.88f, 0.85f);
		for (int c = 0; c < 300; ++c) { // ~1.74s
			dj->RenderChunk(buf.data(), kChunkFrames);
			for (float s : buf) {
				CHECK(std::isfinite(s) && s >= -1.0f && s <= 1.0f);
			}
		}
		const audio::DjTelemetry mixTel = dj->ReadTelemetry();
		CHECK(mixTel.autoMixEnabled);
		for (size_t b = 0u; b < audio::kDjBusCount; ++b) {
			CHECK(mixTel.busUnlocked[b]);
			CHECK(!mixTel.busWeaponOverheated[b]);
		}
		CHECK(std::abs(mixTel.busVolume[0] - 0.84f) < 0.05f);
		CHECK(std::abs(mixTel.busVolume[1] - 0.90f) < 0.05f);
		CHECK(std::abs(mixTel.busVolume[2] - 0.78f) < 0.05f);
		CHECK(std::abs(mixTel.busVolume[3] - 0.88f) < 0.05f);

		// 2. TriggerNearMissFilterDip drives nearMissDipEnv up then decays cleanly back to 0 without clicks/NaNs
		dj->TriggerNearMissFilterDip(0.95f);
		float peakDipEnv = 0.0f;
		double sumSq = 0.0;
		uint32_t samples = 0u;
		for (int c = 0; c < 150; ++c) { // ~0.87s
			dj->RenderChunk(buf.data(), kChunkFrames);
			for (float s : buf) {
				CHECK(std::isfinite(s) && s >= -1.0f && s <= 1.0f);
				sumSq += static_cast<double>(s * s);
				++samples;
			}
			peakDipEnv = std::max(peakDipEnv, dj->ReadTelemetry().nearMissDipEnv);
		}
		CHECK(peakDipEnv > 0.45f);
		CHECK(dj->ReadTelemetry().nearMissDipEnv < 0.05f);
		const float rms = static_cast<float>(std::sqrt(sumSq / static_cast<double>(samples)));
		CHECK(rms > 0.02f);

		// 3. Disabling AutoMix restores manual mode cleanly
		dj->SetAutoMixEnabled(false);
		dj->RenderChunk(buf.data(), kChunkFrames);
		CHECK(!dj->ReadTelemetry().autoMixEnabled);
	}

} // namespace

int main() {
	int failures = 0;

	TestSpscQueueBasicAndFullEmpty(failures);
	TestSpscQueueWraparoundCycles(failures);
	TestSpscQueueConcurrent(failures);
	TestTripleBufferTelemetry(failures);
	TestIntensityLayerClampingAndTelemetry(failures);
	TestFft256SineAccuracy(failures);
	TestDspSynthDarkTechnoSanityAndBrightness(failures);
	TestDspSynthDroneVoice(failures);
	TestDspSynthBreakdownSequence(failures);
	TestTelemetryBreakdownAndSectionFields(failures);
	TestAllGenresRenderSections(failures);
	TestAudioEngineBreakdownProtection(failures);
	TestMetalLeadGuitarAndExpressiveHooks(failures);
	TestSignatureBreaksAndGenreVoicedStaggeredGates(failures);
	TestSpotlightMixMetalBassAndBreakdownExit(failures);
	TestProgressiveBuildStagesAndUnisonBreaks(failures);
	TestMasterDjRailFilterSweepAndDubstepSubIsolation(failures);
	TestPhase6BAudioMixUnisonAndDjFilter(failures);
	TestPhase6CMetalGuitarAndPowerAccentSanity(failures);
	TestPhase7APhraseBoundaryTransitionsAndCustomRiff(failures);
	TestPhase7BGenreSpecialsAndSoloRibbon(failures);
	TestPhase8GuitarAmpCabIrAndBuildNotes(failures);
	TestPhase2WavParserAndSampleBank(failures);
	TestPhase2EdmSynthAndDjAudioEngine(failures);
	TestPhase4BreakdownSubPhasesAndFallback(failures);
	TestPhase5SmoothTransitionsAndMixDeClutter(failures);
	TestPhase6ACountInLooperAndTrackFx(failures);
	TestPhase6ATrackSpecificAudioAndOverheat(failures);
	TestActionScoreAutoMixAndNearMissDip(failures);

	if (failures == 0) {
		std::cout << "audio_engine_tests: all checks passed.\n";
		return 0;
	}

	std::cerr << "audio_engine_tests: " << failures << " check(s) failed.\n";
	return 1;
}

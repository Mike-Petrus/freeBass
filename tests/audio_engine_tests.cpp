#include "audio_engine/spsc_queue.h"
#include "audio_engine/telemetry.h"

#include <atomic>
#include <cstdint>
#include <iostream>
#include <thread>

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

} // namespace

int main() {
	int failures = 0;

	TestSpscQueueBasicAndFullEmpty(failures);
	TestSpscQueueWraparoundCycles(failures);
	TestSpscQueueConcurrent(failures);
	TestTripleBufferTelemetry(failures);
	TestIntensityLayerClampingAndTelemetry(failures);

	if (failures == 0) {
		std::cout << "audio_engine_tests: all checks passed.\n";
		return 0;
	}

	std::cerr << "audio_engine_tests: " << failures << " check(s) failed.\n";
	return 1;
}

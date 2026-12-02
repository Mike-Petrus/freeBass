#include "music_core/music_core.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <iostream>

namespace {

	void CheckImpl(bool cond, const char* expr, const char* file, int line, int& failures) {
		if (!cond) {
			std::cerr << "FAIL: " << expr << " (" << file << ":" << line << ")\n";
			++failures;
		}
	}

} // namespace

#define CHECK(cond) CheckImpl(static_cast<bool>(cond), #cond, __FILE__, __LINE__, failures)

#define CHECK_NEAR(a, b, eps) CHECK(std::fabs(static_cast<double>(a) - static_cast<double>(b)) <= (eps))

namespace {

	void TestCoreApi(int& failures) {
		CHECK(music_core::ApiVersion() == music_core::kApiVersion);
		CHECK(music_core::ApiVersion() == 1);
		CHECK(music_core::LibraryName() == "music_core");
		CHECK(music::kDrumChannel == 9);
		CHECK(music::kMinMidiChannel == 0);
		CHECK(music::kMaxMidiChannel == 15);
	}

	void TestPitchAndScales(int& failures) {
		using namespace music;

		// Frequency and note/octave helpers
		CHECK_NEAR(MidiToFreqHz(69), 440.0, 1e-9);
		CHECK_NEAR(MidiToFreqHz(81), 880.0, 1e-9);
		CHECK_NEAR(MidiToFreqHz(57), 220.0, 1e-9);
		CHECK_NEAR(MidiToFreqHz(60), 261.6255653, 1e-5);

		CHECK(MakeMidiNote(PitchClass::C, 4) == 60);
		CHECK(MakeMidiNote(PitchClass::A, 4) == 69);
		CHECK(MakeMidiNote(PitchClass::C, -1) == 0);
		CHECK(MakeMidiNote(PitchClass::G, 9) == 127);
		CHECK(MakeMidiNote(PitchClass::C, -3) == 0);
		CHECK(MakeMidiNote(PitchClass::C, 12) == 127);

		CHECK(NotePitchClass(60) == PitchClass::C);
		CHECK(NoteOctave(60) == 4);
		CHECK(NotePitchClass(69) == PitchClass::A);
		CHECK(NoteOctave(69) == 4);
		CHECK(NoteOctave(0) == -1);
		CHECK(NotePitchClass(127) == PitchClass::G);
		CHECK(NoteOctave(127) == 9);

		// Bitmasks & scale membership across all 9 ScaleTypes
		const Key cMajor{ PitchClass::C, ScaleType::Major };
		CHECK(ScalePitchClassMask(cMajor) == 0b101010110101u); // C D E F G A B
		CHECK(IsInScale(cMajor, 60)); // C4
		CHECK(!IsInScale(cMajor, 61)); // C#4
		CHECK(IsInScale(cMajor, 62)); // D4
		CHECK(IsInScale(cMajor, 64)); // E4
		CHECK(IsInScale(cMajor, 65)); // F4
		CHECK(IsInScale(cMajor, 67)); // G4
		CHECK(IsInScale(cMajor, 69)); // A4
		CHECK(IsInScale(cMajor, 71)); // B4
		CHECK(!IsInScale(cMajor, 128)); // Out of MIDI range

		const Key aMin{ PitchClass::A, ScaleType::NaturalMinor };
		CHECK(IsInScale(aMin, 69)); // A4
		CHECK(IsInScale(aMin, 72)); // C5
		CHECK(!IsInScale(aMin, 70)); // Bb4

		const Key dDorian{ PitchClass::D, ScaleType::Dorian };
		CHECK(IsInScale(dDorian, MakeMidiNote(PitchClass::B, 4)));
		CHECK(!IsInScale(dDorian, MakeMidiNote(PitchClass::Bb, 4)));

		const Key ePhrygian{ PitchClass::E, ScaleType::Phrygian };
		CHECK(IsInScale(ePhrygian, MakeMidiNote(PitchClass::F, 4)));
		CHECK(!IsInScale(ePhrygian, MakeMidiNote(PitchClass::Fs, 4)));

		const Key fLydian{ PitchClass::F, ScaleType::Lydian };
		CHECK(IsInScale(fLydian, MakeMidiNote(PitchClass::B, 4)));
		CHECK(!IsInScale(fLydian, MakeMidiNote(PitchClass::Bb, 4)));

		const Key gMixolydian{ PitchClass::G, ScaleType::Mixolydian };
		CHECK(IsInScale(gMixolydian, MakeMidiNote(PitchClass::F, 4)));
		CHECK(!IsInScale(gMixolydian, MakeMidiNote(PitchClass::Fs, 4)));

		const Key aMinPent{ PitchClass::A, ScaleType::MinorPentatonic };
		CHECK(GetScaleSpec(ScaleType::MinorPentatonic).count == 5);
		CHECK(IsInScale(aMinPent, MakeMidiNote(PitchClass::A, 3)));
		CHECK(IsInScale(aMinPent, MakeMidiNote(PitchClass::C, 4)));
		CHECK(IsInScale(aMinPent, MakeMidiNote(PitchClass::D, 4)));
		CHECK(IsInScale(aMinPent, MakeMidiNote(PitchClass::E, 4)));
		CHECK(IsInScale(aMinPent, MakeMidiNote(PitchClass::G, 4)));
		CHECK(!IsInScale(aMinPent, MakeMidiNote(PitchClass::B, 4)));
		CHECK(!IsInScale(aMinPent, MakeMidiNote(PitchClass::F, 4)));

		const Key cMajPent{ PitchClass::C, ScaleType::MajorPentatonic };
		CHECK(GetScaleSpec(ScaleType::MajorPentatonic).count == 5);
		CHECK(IsInScale(cMajPent, MakeMidiNote(PitchClass::C, 4)));
		CHECK(IsInScale(cMajPent, MakeMidiNote(PitchClass::D, 4)));
		CHECK(IsInScale(cMajPent, MakeMidiNote(PitchClass::E, 4)));
		CHECK(IsInScale(cMajPent, MakeMidiNote(PitchClass::G, 4)));
		CHECK(IsInScale(cMajPent, MakeMidiNote(PitchClass::A, 4)));
		CHECK(!IsInScale(cMajPent, MakeMidiNote(PitchClass::F, 4)));
		CHECK(!IsInScale(cMajPent, MakeMidiNote(PitchClass::B, 4)));

		const Key aHarmMin{ PitchClass::A, ScaleType::HarmonicMinor };
		CHECK(IsInScale(aHarmMin, MakeMidiNote(PitchClass::Gs, 4)));
		CHECK(!IsInScale(aHarmMin, MakeMidiNote(PitchClass::G, 4)));

		// SnapToScale + deterministic tie-breaker (lower note wins on tie)
		CHECK(SnapToScale(cMajor, 60) == 60);
		CHECK(SnapToScale(cMajor, 61) == 60); // C#4 equidistant from C4(60) and D4(62) -> 60
		CHECK(SnapToScale(cMajor, 66) == 65); // F#4 equidistant from F4(65) and G4(67) -> 65
		// In A Minor Pentatonic (A=57, C=60, D=62, E=64, G=67), F4(65) is 1 from E4(64) and 2 from G4(67)
		CHECK(SnapToScale(aMinPent, 65) == 64);
		// Boundary clamping
		CHECK(SnapToScale(Key{ PitchClass::D, ScaleType::Major }, 0) == 1);     // C#-1=1 in D Major
		CHECK(SnapToScale(Key{ PitchClass::C, ScaleType::Major }, 127) == 127); // G9 is in C Major
		CHECK(SnapToScale(Key{ PitchClass::Db, ScaleType::Major }, 127) == 126); // Gb9=126 in Db Major

		// DegreeToMidi: 7-note scale positive, multi-octave, negative
		CHECK(DegreeToMidi(cMajor, 0, 4) == 60);  // C4
		CHECK(DegreeToMidi(cMajor, 2, 4) == 64);  // E4
		CHECK(DegreeToMidi(cMajor, 7, 4) == 72);  // C5 (+1 octave)
		CHECK(DegreeToMidi(cMajor, 14, 4) == 84); // C6 (+2 octaves)
		CHECK(DegreeToMidi(cMajor, -1, 4) == 59); // B3
		CHECK(DegreeToMidi(cMajor, -7, 4) == 48); // C3

		// DegreeToMidi: 5-note pentatonic scale
		CHECK(DegreeToMidi(aMinPent, 0, 4) == 69);  // A4
		CHECK(DegreeToMidi(aMinPent, 1, 4) == 72);  // C5
		CHECK(DegreeToMidi(aMinPent, 5, 4) == 81);  // A5 (+1 octave in 5-note scale)
		CHECK(DegreeToMidi(aMinPent, -1, 4) == 67); // G4
		CHECK(DegreeToMidi(aMinPent, -5, 4) == 57); // A3
	}

	void TestChordsAndArpeggiator(int& failures) {
		using namespace music;

		const Key cMajor{ PitchClass::C, ScaleType::Major };

		// C Major I triad: C4(60), E4(64), G4(67)
		const Chord cMajTriad = BuildDiatonicChord(cMajor, 0, 4, false);
		CHECK(cMajTriad.count == 3);
		CHECK(cMajTriad.notes[0] == 60);
		CHECK(cMajTriad.notes[1] == 64);
		CHECK(cMajTriad.notes[2] == 67);

		// C Major I7 (Cmaj7): C4(60), E4(64), G4(67), B4(71)
		const Chord cMaj7 = BuildDiatonicChord(cMajor, 0, 4, true);
		CHECK(cMaj7.count == 4);
		CHECK(cMaj7.notes[0] == 60);
		CHECK(cMaj7.notes[1] == 64);
		CHECK(cMaj7.notes[2] == 67);
		CHECK(cMaj7.notes[3] == 71);

		// C Major V7 (G7): G4(67), B4(71), D5(74), F5(77)
		const Chord g7 = BuildDiatonicChord(cMajor, 4, 4, true);
		CHECK(g7.count == 4);
		CHECK(g7.notes[0] == 67);
		CHECK(g7.notes[1] == 71);
		CHECK(g7.notes[2] == 74);
		CHECK(g7.notes[3] == 77);

		// A Harmonic Minor V triad (E major): E4(64), G#4(68), B4(71) when baseOctave = 3 (A3=57)
		const Chord eMajHarm = BuildDiatonicChord(Key{ PitchClass::A, ScaleType::HarmonicMinor }, 4, 3, false);
		CHECK(eMajHarm.count == 3);
		CHECK(eMajHarm.notes[0] == 64);
		CHECK(eMajHarm.notes[1] == 68);
		CHECK(eMajHarm.notes[2] == 71);

		// Inversions
		const Chord cMajInv1 = ApplyInversion(cMajTriad, 1);
		CHECK(cMajInv1.notes[0] == 64);
		CHECK(cMajInv1.notes[1] == 67);
		CHECK(cMajInv1.notes[2] == 72);

		const Chord cMajInv2 = ApplyInversion(cMajTriad, 2);
		CHECK(cMajInv2.notes[0] == 67);
		CHECK(cMajInv2.notes[1] == 72);
		CHECK(cMajInv2.notes[2] == 76);

		const Chord cMajInvNeg1 = ApplyInversion(cMajTriad, -1);
		CHECK(cMajInvNeg1.notes[0] == 55); // G3
		CHECK(cMajInvNeg1.notes[1] == 60); // C4
		CHECK(cMajInvNeg1.notes[2] == 64); // E4

		// SpreadVoicing: open triad & drop-2 7th
		const Chord openTriad = SpreadVoicing(cMajTriad);
		CHECK(openTriad.count == 3);
		CHECK(openTriad.notes[0] == 60); // C4
		CHECK(openTriad.notes[1] == 67); // G4
		CHECK(openTriad.notes[2] == 76); // E5

		const Chord drop2 = SpreadVoicing(cMaj7);
		CHECK(drop2.count == 4);
		CHECK(drop2.notes[0] == 55); // G3
		CHECK(drop2.notes[1] == 60); // C4
		CHECK(drop2.notes[2] == 64); // E4
		CHECK(drop2.notes[3] == 71); // B4

		// Arpeggiator: Up (2 octaves)
		Arpeggiator arp(cMajTriad, ArpMode::Up, 2, 42u);
		const std::array<uint8_t, 8> expectedUp = { 60, 64, 67, 72, 76, 79, 60, 64 };
		for (uint8_t n : expectedUp) {
			CHECK(arp.NextNote() == n);
		}
		arp.Reset();
		CHECK(arp.NextNote() == 60);

		// Arpeggiator: Down (1 octave)
		arp.SetOctaveSpan(1);
		arp.SetMode(ArpMode::Down);
		arp.Reset();
		const std::array<uint8_t, 4> expectedDown = { 67, 64, 60, 67 };
		for (uint8_t n : expectedDown) {
			CHECK(arp.NextNote() == n);
		}

		// Arpeggiator: UpDown (1 octave) -> C4 E4 G4 E4 C4 E4 ...
		arp.SetMode(ArpMode::UpDown);
		arp.Reset();
		const std::array<uint8_t, 6> expectedUpDown = { 60, 64, 67, 64, 60, 64 };
		for (uint8_t n : expectedUpDown) {
			CHECK(arp.NextNote() == n);
		}

		// Arpeggiator: OctaveUp (span 1 uses 2 octaves -> C4 C5 E4 E5 G4 G5)
		arp.SetMode(ArpMode::OctaveUp);
		arp.Reset();
		const std::array<uint8_t, 6> expectedOctUp = { 60, 72, 64, 76, 67, 79 };
		for (uint8_t n : expectedOctUp) {
			CHECK(arp.NextNote() == n);
		}

		// Arpeggiator: Random determinism and Reset()
		Arpeggiator rngArp1(cMaj7, ArpMode::Random, 2, 12345u);
		Arpeggiator rngArp2(cMaj7, ArpMode::Random, 2, 12345u);
		std::array<uint8_t, 12> seq1{};
		for (size_t i = 0; i < seq1.size(); ++i) {
			seq1[i] = rngArp1.NextNote();
			CHECK(seq1[i] == rngArp2.NextNote());
			CHECK(IsInScale(cMajor, seq1[i]));
		}
		rngArp1.Reset();
		for (size_t i = 0; i < seq1.size(); ++i) {
			CHECK(rngArp1.NextNote() == seq1[i]);
		}

		// Empty chord safety
		Arpeggiator emptyArp;
		CHECK(emptyArp.NextNote() == 0);
	}

	void CheckEuclideanMaximalEvenness(int& failures, const music::StepPattern& pat, uint8_t pulses, uint8_t steps) {
		CHECK(pat.EffectiveLength() == steps);
		CHECK(pat.ActiveCount() == pulses);
		if (pulses == 0u || pulses == steps) {
			return;
		}
		// Compute inter-onset intervals; for Bjorklund maximally even rhythms,
		// max(IOI) - min(IOI) <= 1.
		std::array<int, 32> onsets{};
		int onsetCount = 0;
		for (uint8_t i = 0; i < steps; ++i) {
			if (pat.IsActive(i)) {
				onsets[static_cast<size_t>(onsetCount++)] = static_cast<int>(i);
			}
		}
		CHECK(onsetCount == static_cast<int>(pulses));
		int minIoi = steps;
		int maxIoi = 0;
		for (int i = 0; i < onsetCount; ++i) {
			const int nextIdx = (i + 1) % onsetCount;
			int ioi = onsets[static_cast<size_t>(nextIdx)] - onsets[static_cast<size_t>(i)];
			if (ioi <= 0) {
				ioi += static_cast<int>(steps);
			}
			if (ioi < minIoi) minIoi = ioi;
			if (ioi > maxIoi) maxIoi = ioi;
		}
		CHECK((maxIoi - minIoi) <= 1);
	}

	void TestRhythmAndPresets(int& failures) {
		using namespace music;

		// GM drum constants
		CHECK(kKick == 36);
		CHECK(kRimshot == 37);
		CHECK(kSnare == 38);
		CHECK(kClap == 39);
		CHECK(kElectricSnare == 40);
		CHECK(kClosedHat == 42);
		CHECK(kOpenHat == 46);
		CHECK(kCrash == 49);
		CHECK(kRide == 51);

		// Euclidean edge cases
		const StepPattern e0 = GenerateEuclidean(0, 16);
		CHECK(e0.ActiveCount() == 0);
		CHECK(e0.Mask() == 0u);

		const StepPattern e16 = GenerateEuclidean(16, 16);
		CHECK(e16.ActiveCount() == 16);
		CHECK(e16.Mask() == 0xFFFFu);

		// E(4, 16) -> 4-on-the-floor at steps 0, 4, 8, 12
		const StepPattern e4_16 = GenerateEuclidean(4, 16);
		CHECK(e4_16.Mask() == 0x1111u);
		CheckEuclideanMaximalEvenness(failures, e4_16, 4, 16);

		// Rotation +1 and -1
		const StepPattern e4_rot1 = GenerateEuclidean(4, 16, 1);
		CHECK(e4_rot1.Mask() == 0x2222u);
		const StepPattern e4_rotNeg1 = GenerateEuclidean(4, 16, -1);
		CHECK(e4_rotNeg1.Mask() == 0x8888u);

		// E(3, 8) Cuban tresillo -> X..X..X. (bits 0, 3, 6 -> 0b01001001 = 0x49)
		const StepPattern tresillo = GenerateEuclidean(3, 8);
		CHECK(tresillo.EffectiveLength() == 8);
		CHECK(tresillo.Mask() == 0x49u);
		CheckEuclideanMaximalEvenness(failures, tresillo, 3, 8);

		// E(5, 8) Cuban cinquillo -> X.XX.XX. (bits 0, 2, 3, 5, 6 -> 0b01101101 = 0x6D)
		const StepPattern cinquillo = GenerateEuclidean(5, 8);
		CHECK(cinquillo.Mask() == 0x6Du);
		CheckEuclideanMaximalEvenness(failures, cinquillo, 5, 8);

		// E(5, 16), E(7, 16), E(11, 32)
		CheckEuclideanMaximalEvenness(failures, GenerateEuclidean(5, 16), 5, 16);
		CheckEuclideanMaximalEvenness(failures, GenerateEuclidean(7, 16), 7, 16);
		CheckEuclideanMaximalEvenness(failures, GenerateEuclidean(11, 32), 11, 32);

		// Presets & CollectStepHits
		const std::array<DrumPreset, 4> presets = {
			DrumPreset::FourOnTheFloor,
			DrumPreset::SynthwaveDrive,
			DrumPreset::Breakbeat,
			DrumPreset::EuclideanTechno
		};

		for (DrumPreset preset : presets) {
			const DrumKitPattern kit = MakeDrumPreset(preset);
			CHECK(kit.trackCount >= 4 && kit.trackCount <= kMaxDrumTracks);

			std::array<DrumHit, kMaxDrumTracks> hits{};
			const size_t step0Hits = kit.CollectStepHits(0, hits);
			CHECK(step0Hits > 0);
			bool hasKickOnZero = false;
			for (size_t i = 0; i < step0Hits; ++i) {
				CHECK(hits[i].velocity > 0 && hits[i].velocity <= 127);
				if (hits[i].note == kKick) {
					hasKickOnZero = true;
				}
			}
			CHECK(hasKickOnZero);

			// Verify velocity variation (grooves are accented, not flat)
			uint8_t minVel = 127;
			uint8_t maxVel = 0;
			for (uint32_t s = 0; s < 16; ++s) {
				const size_t n = kit.CollectStepHits(s, hits);
				for (size_t i = 0; i < n; ++i) {
					if (hits[i].velocity < minVel) minVel = hits[i].velocity;
					if (hits[i].velocity > maxVel) maxVel = hits[i].velocity;
				}
			}
			CHECK(maxVel > minVel);
		}
	}

	void TestBpmClockAndQuantizer(int& failures) {
		using namespace music;

		// 120 BPM @ 44100 Hz -> 0.5 s/beat -> 0.125 s/16th -> 5512.5 samples/16th
		BpmClock clock(44100.0, 120.0);
		CHECK_NEAR(clock.SamplesPerSixteenth(), 5512.5, 1e-9);
		CHECK_NEAR(clock.BeatPhase(), 0.0, 1e-9);
		CHECK_NEAR(clock.SixteenthPhase(), 0.0, 1e-9);

		std::array<StepEvent, 16> events{};

		// First Advance emits step 0 at frameOffset 0
		size_t n = clock.Advance(512, events);
		CHECK(n == 1);
		CHECK(events[0].globalStep == 0);
		CHECK(events[0].bar == 0);
		CHECK(events[0].stepInBar == 0);
		CHECK(events[0].frameOffset == 0);

		// Advance through 1 full minute (44100 * 60 = 2,646,000 samples) -> exactly 480 16th steps
		clock.Reset();
		uint64_t totalSteps = 0;
		uint64_t lastStep = 0;
		bool firstSeen = false;
		const uint64_t oneMinuteSamples = 44100ull * 60ull;
		uint64_t remaining = oneMinuteSamples;
		while (remaining > 0) {
			const uint32_t chunk = (remaining >= 256) ? 256u : static_cast<uint32_t>(remaining);
			const size_t count = clock.Advance(chunk, events);
			for (size_t i = 0; i < count; ++i) {
				CHECK(events[i].frameOffset < chunk);
				CHECK(events[i].bar == static_cast<uint32_t>(events[i].globalStep / 16u));
				CHECK(events[i].stepInBar == static_cast<uint8_t>(events[i].globalStep % 16u));
				if (firstSeen) {
					CHECK(events[i].globalStep == lastStep + 1u);
				}
				lastStep = events[i].globalStep;
				firstSeen = true;
				++totalSteps;
			}
			remaining -= chunk;
		}
		CHECK(totalSteps == 480);
		CHECK(lastStep == 479);
		CHECK(clock.CurrentSample() == oneMinuteSamples);

		// Buffer-size invariance at non-integer step duration (130 BPM @ 48000 Hz)
		auto collectSampleTimes = [&](uint32_t bufferSize, uint64_t totalFrames,
									  std::array<uint64_t, 64>& outSamples, size_t& outCount) {
			BpmClock c(48000.0, 130.0);
			std::array<StepEvent, 16> ev{};
			outCount = 0;
			uint64_t processed = 0;
			while (processed < totalFrames) {
				const uint32_t chunk = static_cast<uint32_t>(
					(totalFrames - processed >= bufferSize) ? bufferSize : (totalFrames - processed));
				const size_t k = c.Advance(chunk, ev);
				for (size_t i = 0; i < k; ++i) {
					if (outCount < outSamples.size()) {
						outSamples[outCount++] = processed + ev[i].frameOffset;
					}
				}
				processed += chunk;
			}
		};

		std::array<uint64_t, 64> times128{};
		std::array<uint64_t, 64> times512{};
		std::array<uint64_t, 64> times1000{};
		size_t c128 = 0, c512 = 0, c1000 = 0;
		collectSampleTimes(128, 96000, times128, c128);
		collectSampleTimes(512, 96000, times512, c512);
		collectSampleTimes(1000, 96000, times1000, c1000);
		CHECK(c128 == 18);
		CHECK(c128 == c512);
		CHECK(c128 == c1000);
		for (size_t i = 0; i < c128; ++i) {
			CHECK(times128[i] == times512[i]);
			CHECK(times128[i] == times1000[i]);
		}

		// BeatPhase & SixteenthPhase monotonicity & bounds
		BpmClock phaseClock(44100.0, 120.0);
		double prevBeatPhase = -1.0;
		for (int i = 0; i < 40; ++i) {
			const double bp = phaseClock.BeatPhase();
			const double sp = phaseClock.SixteenthPhase();
			CHECK(bp >= 0.0 && bp < 1.0);
			CHECK(sp >= 0.0 && sp < 1.0);
			if (i > 0 && bp >= prevBeatPhase) {
				CHECK(bp >= prevBeatPhase);
			}
			prevBeatPhase = bp;
			phaseClock.Advance(551, events);
		}

		// SetBpm smooth phase preservation (no negative phase jump, no duplicate/skipped steps)
		BpmClock bpmChangeClock(44100.0, 120.0);
		uint64_t expectedNextStep = 0;
		for (int b = 0; b < 50; ++b) {
			const double beatBefore = bpmChangeClock.BeatPhase();
			const double sixBefore = bpmChangeClock.SixteenthPhase();
			if (b == 17) {
				bpmChangeClock.SetBpm(148.0);
				CHECK_NEAR(bpmChangeClock.BeatPhase(), beatBefore, 1e-9);
				CHECK_NEAR(bpmChangeClock.SixteenthPhase(), sixBefore, 1e-9);
			} else if (b == 33) {
				bpmChangeClock.SetBpm(95.0);
				CHECK_NEAR(bpmChangeClock.BeatPhase(), beatBefore, 1e-9);
				CHECK_NEAR(bpmChangeClock.SixteenthPhase(), sixBefore, 1e-9);
			}
			const size_t emitted = bpmChangeClock.Advance(512, events);
			for (size_t i = 0; i < emitted; ++i) {
				CHECK(events[i].globalStep == expectedNextStep);
				++expectedNextStep;
			}
		}
		CHECK(expectedNextStep > 4);

		// Quantizer verification (120 BPM @ 44100 Hz -> sps = 5512.5, quarter = 22050)
		BpmClock qClock(44100.0, 120.0);
		qClock.SetQuantizeThresholdSamples(64);
		// At sample 0 -> on grid, delay is 0
		CHECK(qClock.QuantizeNext(GridDivision::Quarter) == 0);
		CHECK(qClock.QuantizeNext(GridDivision::Eighth) == 0);
		CHECK(qClock.QuantizeNext(GridDivision::Sixteenth) == 0);

		// Advance 32 samples (within 64-sample tight threshold) -> still 0
		qClock.Advance(32, events);
		CHECK(qClock.QuantizeNext(GridDivision::Quarter) == 0);
		CHECK(qClock.QuantizeNext(GridDivision::Sixteenth) == 0);

		// Advance to sample 1000 (past threshold)
		qClock.Advance(968, events);
		CHECK(qClock.CurrentSample() == 1000);
		const uint64_t delay16 = qClock.QuantizeNext(GridDivision::Sixteenth);
		const uint64_t delay8 = qClock.QuantizeNext(GridDivision::Eighth);
		const uint64_t delay4 = qClock.QuantizeNext(GridDivision::Quarter);
		CHECK(delay16 == 4513);  // 5513 - 1000
		CHECK(delay8 == 10025);  // 11025 - 1000
		CHECK(delay4 == 21050);  // 22050 - 1000

		// Advancing by delay16 lands exactly on step 1 (emitted on next 1-frame advance at offset 0)
		const size_t crossedBefore = qClock.Advance(static_cast<uint32_t>(delay16), events);
		CHECK(crossedBefore == 0);
		const size_t crossedAt = qClock.Advance(1, events);
		CHECK(crossedAt == 1);
		CHECK(events[0].globalStep == 1);
		CHECK(events[0].frameOffset == 0);

		// Tight threshold just BEFORE next quarter beat (sample 22020 -> 30 samples early)
		BpmClock qEarly(44100.0, 120.0);
		qEarly.SetQuantizeThresholdSamples(64);
		qEarly.Advance(22020, events);
		CHECK(qEarly.QuantizeNext(GridDivision::Quarter) == 0);
		CHECK(qEarly.QuantizeNext(GridDivision::Quarter, 10) == 30);
	}

	bool DrumKitsEqual(const music::DrumKitPattern& a, const music::DrumKitPattern& b) noexcept {
		if (a.trackCount != b.trackCount) {
			return false;
		}
		for (uint8_t t = 0; t < a.trackCount; ++t) {
			if (a.tracks[t].note != b.tracks[t].note ||
				a.tracks[t].pattern.EffectiveLength() != b.tracks[t].pattern.EffectiveLength()) {
				return false;
			}
			for (uint8_t s = 0; s < a.tracks[t].pattern.EffectiveLength(); ++s) {
				if (a.tracks[t].pattern.VelocityAt(s) != b.tracks[t].pattern.VelocityAt(s)) {
					return false;
				}
			}
		}
		return true;
	}

	bool MelodicPatternsEqual(const music::MelodicPattern& a, const music::MelodicPattern& b) noexcept {
		if (a.EffectiveLength() != b.EffectiveLength()) {
			return false;
		}
		for (uint8_t i = 0; i < a.EffectiveLength(); ++i) {
			const music::NoteStep& sa = a.steps[i];
			const music::NoteStep& sb = b.steps[i];
			if (sa.scaleDegree != sb.scaleDegree ||
				sa.octaveOffset != sb.octaveOffset ||
				sa.velocity != sb.velocity ||
				sa.gateSixteenths != sb.gateSixteenths ||
				sa.accent != sb.accent ||
				sa.palmMute != sb.palmMute ||
				sa.wobbleRate != sb.wobbleRate) {
				return false;
			}
		}
		return true;
	}

	uint8_t CountDrumNoteHits(const music::DrumKitPattern& kit, uint8_t targetNote) noexcept {
		uint8_t count = 0u;
		std::array<music::DrumHit, music::kMaxDrumTracks> hits{};
		for (uint32_t s = 0; s < 16; ++s) {
			const size_t n = kit.CollectStepHits(s, hits);
			for (size_t i = 0; i < n; ++i) {
				if (hits[i].note == targetNote && hits[i].velocity > 0u) {
					++count;
				}
			}
		}
		return count;
	}

	void TestGenreLibrary(int& failures) {
		using namespace music;

		CHECK(kGenreCount == 4u);
		CHECK(kSectionCount == 5u);
		CHECK(kArpMotifCount == 4u);
		CHECK(kGenreFillCount == 2u);

		const std::array<GenreId, kGenreCount> genres = {
			GenreId::DarkTechno,
			GenreId::MelodicHouse,
			GenreId::Dubstep,
			GenreId::GrooveMetal
		};

		const std::array<SongSection, kSectionCount> allSections = {
			SongSection::MainGroove,
			SongSection::EvolutionA,
			SongSection::EvolutionB,
			SongSection::BreakdownTension,
			SongSection::BreakdownDrop
		};

		for (size_t gIdx = 0; gIdx < genres.size(); ++gIdx) {
			const GenreId g = genres[gIdx];
			CHECK(GenreFromIndex(gIdx) == g);

			const GenrePack& pack = GetGenrePack(g);
			CHECK(pack.id == g);
			CHECK(pack.name != nullptr && pack.name[0] != '\0');
			CHECK(GenreName(g) == pack.name);
			CHECK(pack.bpm >= 80.0 && pack.bpm <= 180.0);
			CHECK(pack.breakdownTensionBars >= 2u && pack.breakdownTensionBars <= 4u);
			CHECK(pack.breakdownDropBars == 6u);

			// Verify all 5 sections are valid and non-empty
			for (SongSection secId : allSections) {
				const SectionArrangement& sec = pack.Section(secId);
				CHECK(sec.progression.length >= 2u && sec.progression.length <= 8u);
				CHECK(sec.progression.barsPerChord >= 1u);
				CHECK(sec.filterOpenness >= 0.0f && sec.filterOpenness <= 1.0f);

				CHECK(sec.drums.trackCount > 0u && sec.drums.trackCount <= kMaxDrumTracks);
				uint32_t totalDrumHits = 0u;
				std::array<DrumHit, kMaxDrumTracks> hits{};
				for (uint32_t s = 0; s < 16u; ++s) {
					const size_t n = sec.drums.CollectStepHits(s, hits);
					for (size_t i = 0; i < n; ++i) {
						CHECK(hits[i].velocity >= 1u && hits[i].velocity <= 127u);
						++totalDrumHits;
					}
				}
				CHECK(totalDrumHits > 0u);

				auto checkMelodic = [&](const MelodicPattern& pat) {
					CHECK(pat.length == 16u || pat.length == 32u);
					CHECK(pat.EffectiveLength() == pat.length);
					CHECK(pat.ActiveNoteCount() > 0u);
					for (uint8_t i = 0; i < pat.length; ++i) {
						const NoteStep& ns = pat.steps[i];
						if (ns.velocity > 0u) {
							CHECK(ns.velocity <= 127u);
							CHECK(ns.gateSixteenths >= 1u && ns.gateSixteenths <= 16u);
						}
					}
				};

				checkMelodic(sec.bass);
				checkMelodic(sec.lead);
			}

			// Verify MainGroove, BreakdownTension, and BreakdownDrop have distinct patterns
			const SectionArrangement& mainSec = pack.Section(SongSection::MainGroove);
			const SectionArrangement& tensSec = pack.Section(SongSection::BreakdownTension);
			const SectionArrangement& dropSec = pack.Section(SongSection::BreakdownDrop);
			CHECK(!DrumKitsEqual(mainSec.drums, tensSec.drums));
			CHECK(!DrumKitsEqual(tensSec.drums, dropSec.drums));
			CHECK(!MelodicPatternsEqual(mainSec.bass, tensSec.bass));
			CHECK(!MelodicPatternsEqual(tensSec.bass, dropSec.bass));

			// Verify 4 distinct valid arp motifs
			for (size_t a = 0; a < kArpMotifCount; ++a) {
				CHECK(pack.arpMotifs[a].length == 16u || pack.arpMotifs[a].length == 32u);
				CHECK(pack.arpMotifs[a].ActiveNoteCount() >= 4u);
				for (size_t b = a + 1; b < kArpMotifCount; ++b) {
					CHECK(!MelodicPatternsEqual(pack.arpMotifs[a], pack.arpMotifs[b]));
				}
			}

			// Verify 2 distinct valid 1-bar genre fills
			for (size_t f = 0; f < kGenreFillCount; ++f) {
				CHECK(pack.fills[f].drums.trackCount > 0u);
				CHECK(pack.fills[f].riff.ActiveNoteCount() > 0u);
			}
			CHECK(!DrumKitsEqual(pack.fills[0].drums, pack.fills[1].drums));
		}

		// Genre-specific musical trait checks
		const GenrePack& techno = GetGenrePack(GenreId::DarkTechno);
		CHECK(CountDrumNoteHits(techno.Section(SongSection::BreakdownTension).drums, kKick) == 0u);
		CHECK(CountDrumNoteHits(techno.Section(SongSection::BreakdownDrop).drums, kKick) >= 4u);

		const GenrePack& house = GetGenrePack(GenreId::MelodicHouse);
		CHECK(house.Section(SongSection::MainGroove).progression.length == 4u);
		CHECK(CountDrumNoteHits(house.Section(SongSection::BreakdownTension).drums, kKick) == 0u);

		const GenrePack& dubstep = GetGenrePack(GenreId::Dubstep);
		CHECK(dubstep.Section(SongSection::MainGroove).halfTimeFeel);
		CHECK(dubstep.Section(SongSection::BreakdownDrop).halfTimeFeel);
		bool hasWobbleRate = false;
		const MelodicPattern& dubDropBass = dubstep.Section(SongSection::BreakdownDrop).bass;
		for (uint8_t i = 0; i < dubDropBass.EffectiveLength(); ++i) {
			if (dubDropBass.steps[i].velocity > 0u && dubDropBass.steps[i].wobbleRate != WobbleRate::None) {
				hasWobbleRate = true;
			}
		}
		CHECK(hasWobbleRate);

		const GenrePack& metal = GetGenrePack(GenreId::GrooveMetal);
		CHECK(metal.Section(SongSection::BreakdownTension).halfTimeFeel);
		CHECK(CountDrumNoteHits(metal.Section(SongSection::BreakdownTension).drums, kKick) >= 4u);
		CHECK(CountDrumNoteHits(metal.Section(SongSection::BreakdownDrop).drums, kKick) == 16u);
		bool hasPalmMute = false;
		const MelodicPattern& metalMainRiff = metal.Section(SongSection::MainGroove).bass;
		for (uint8_t i = 0; i < metalMainRiff.EffectiveLength(); ++i) {
			if (metalMainRiff.steps[i].velocity > 0u && metalMainRiff.steps[i].palmMute) {
				hasPalmMute = true;
			}
		}
		CHECK(hasPalmMute);
	}

} // namespace

int main() {
	int failures = 0;

	TestCoreApi(failures);
	TestPitchAndScales(failures);
	TestChordsAndArpeggiator(failures);
	TestRhythmAndPresets(failures);
	TestBpmClockAndQuantizer(failures);
	TestGenreLibrary(failures);

	if (failures == 0) {
		std::cout << "music_core_tests: all checks passed.\n";
		return 0;
	}

	std::cerr << "music_core_tests: " << failures << " check(s) failed.\n";
	return 1;
}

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

		const Key dPhrygDom{ PitchClass::D, ScaleType::PhrygianDominant };
		CHECK(IsInScale(dPhrygDom, MakeMidiNote(PitchClass::D, 4)));
		CHECK(IsInScale(dPhrygDom, MakeMidiNote(PitchClass::Eb, 4)));
		CHECK(IsInScale(dPhrygDom, MakeMidiNote(PitchClass::Fs, 4)));
		CHECK(!IsInScale(dPhrygDom, MakeMidiNote(PitchClass::F, 4)));

		std::array<char, 32> keyNameBuf{};
		FormatKeyName(Key{ PitchClass::D, ScaleType::HarmonicMinor }, keyNameBuf.data(), keyNameBuf.size());
		CHECK(std::string_view(keyNameBuf.data()) == "D HARMONIC MIN");
		FormatKeyName(Key{ PitchClass::Fs, ScaleType::PhrygianDominant }, keyNameBuf.data(), keyNameBuf.size());
		CHECK(std::string_view(keyNameBuf.data()) == "F# PHRYG DOM");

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

	bool ChordProgressionsEqual(const music::ChordProgression& a, const music::ChordProgression& b) noexcept {
		if (a.length != b.length || a.barsPerChord != b.barsPerChord) {
			return false;
		}
		for (uint8_t i = 0; i < a.length && i < 8u; ++i) {
			if (a.degrees[i] != b.degrees[i]) {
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

		CHECK(kGenreCount == 5u);
		CHECK(kSectionCount == 5u);
		CHECK(kArpMotifCount == 4u);
		CHECK(kGenreFillCount == 3u);
		CHECK(kPoolSize == 10u);
		CHECK(kDrumPoolCount == 10u);
		CHECK(kBassPoolCount == 10u);
		CHECK(kLeadPoolCount == 10u);
		CHECK(kProgPoolCount == 10u);
		CHECK(kBreakdownTemplateCount == 3u);
		CHECK(kSignatureBreakCount == 4u);
		CHECK(kUnisonBreakIndex == 3u);
		CHECK(kBuildStageCount == 6u);

		const std::array<GenreId, kGenreCount> genres = {
			GenreId::DarkTechno,
			GenreId::MelodicHouse,
			GenreId::Dubstep,
			GenreId::GrooveMetal,
			GenreId::SymphonicMetal
		};

		const std::array<SongSection, kSectionCount> allSections = {
			SongSection::MainGroove,
			SongSection::EvolutionA,
			SongSection::EvolutionB,
			SongSection::BreakdownTension,
			SongSection::BreakdownDrop
		};

		auto checkMelodic = [&](const MelodicPattern& pat) {
			CHECK(pat.length == 16u || pat.length == 32u || pat.length == 64u);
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

		auto checkDrumKit = [&](const DrumKitPattern& kit) {
			CHECK(kit.trackCount > 0u && kit.trackCount <= kMaxDrumTracks);
			uint32_t totalDrumHits = 0u;
			std::array<DrumHit, kMaxDrumTracks> hits{};
			for (uint32_t s = 0; s < 32u; ++s) {
				const size_t n = kit.CollectStepHits(s, hits);
				for (size_t i = 0; i < n; ++i) {
					CHECK(hits[i].velocity >= 1u && hits[i].velocity <= 127u);
					++totalDrumHits;
				}
			}
			CHECK(totalDrumHits > 0u);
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
				checkDrumKit(sec.drums);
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

			// Verify 3 distinct valid 1-bar genre fills + 3 distinct 1-bar bassFills + 3 distinct 1-bar leadFills
			for (size_t f = 0; f < kGenreFillCount; ++f) {
				checkDrumKit(pack.fills[f].drums);
				checkMelodic(pack.fills[f].riff);
				checkMelodic(pack.BassFill(f));
				checkMelodic(pack.LeadFill(f));
				CHECK(pack.BassFill(f).length == 16u);
				CHECK(pack.LeadFill(f).length == 16u);
				CHECK(pack.BassFill(f).ActiveNoteCount() >= 3u);
				CHECK(pack.LeadFill(f).ActiveNoteCount() >= 3u);
				for (size_t f2 = f + 1; f2 < kGenreFillCount; ++f2) {
					CHECK(!DrumKitsEqual(pack.fills[f].drums, pack.fills[f2].drums) ||
						  !MelodicPatternsEqual(pack.fills[f].riff, pack.fills[f2].riff));
					CHECK(!MelodicPatternsEqual(pack.BassFill(f), pack.BassFill(f2)));
					CHECK(!MelodicPatternsEqual(pack.LeadFill(f), pack.LeadFill(f2)));
				}
			}

			// Verify combinatorial pools: 6 drums, 6 bass, 6 leads (with multi-bar rests), 6 progressions, 3 breakdowns, 3 breaks
			for (size_t i = 0; i < kDrumPoolCount; ++i) {
				checkDrumKit(pack.drumPool[i]);
				for (size_t j = i + 1; j < kDrumPoolCount; ++j) {
					CHECK(!DrumKitsEqual(pack.drumPool[i], pack.drumPool[j]));
				}
			}
			for (size_t i = 0; i < kBassPoolCount; ++i) {
				checkMelodic(pack.bassPool[i]);
				for (size_t j = i + 1; j < kBassPoolCount; ++j) {
					CHECK(!MelodicPatternsEqual(pack.bassPool[i], pack.bassPool[j]));
				}
			}
			for (size_t i = 0; i < kLeadPoolCount; ++i) {
				checkMelodic(pack.leadPool[i]);
				CHECK(pack.leadPool[i].length >= 32u);
				CHECK(pack.leadPool[i].ActiveNoteCount() < pack.leadPool[i].length);
				for (size_t j = i + 1; j < kLeadPoolCount; ++j) {
					CHECK(!MelodicPatternsEqual(pack.leadPool[i], pack.leadPool[j]));
				}
			}
			for (size_t i = 0; i < kProgPoolCount; ++i) {
				CHECK(pack.progPool[i].length >= 3u && pack.progPool[i].length <= 4u);
				CHECK(pack.progPool[i].barsPerChord >= 1u);
				for (size_t j = i + 1; j < kProgPoolCount; ++j) {
					CHECK(!ChordProgressionsEqual(pack.progPool[i], pack.progPool[j]));
				}
			}
			for (size_t i = 0; i < kBreakdownTemplateCount; ++i) {
				const BreakdownTemplate& bd = pack.Breakdown(i);
				checkDrumKit(bd.tension.drums);
				checkMelodic(bd.tension.bass);
				checkMelodic(bd.tension.lead);
				checkDrumKit(bd.drop.drums);
				checkMelodic(bd.drop.bass);
				checkMelodic(bd.drop.lead);
			}
			for (size_t i = 0; i < kSignatureBreakCount; ++i) {
				const SignatureBreak& sb = pack.Break(i);
				CHECK(sb.name != nullptr && sb.name[0] != '\0');
				checkDrumKit(sb.drums);
				CHECK(sb.riff.length == 32u);
				CHECK(sb.lead.length == 32u);
				checkMelodic(sb.riff);
				if (sb.unisonStaccato) {
					CHECK(sb.lead.ActiveNoteCount() == 0u);
				} else {
					checkMelodic(sb.lead);
				}
				for (size_t j = i + 1; j < kSignatureBreakCount; ++j) {
					const SignatureBreak& sb2 = pack.Break(j);
					CHECK(!DrumKitsEqual(sb.drums, sb2.drums) || !MelodicPatternsEqual(sb.riff, sb2.riff));
				}
			}
			CHECK(pack.UnisonBreak().unisonStaccato);

			// Verify 4 progressive BuildStageProfiles (Stage 0 -> Stage 3)
			for (size_t s = 0; s < kBuildStageCount; ++s) {
				const BuildStageProfile& bp = pack.BuildStage(s);
				CHECK(bp.filterOpenness >= 0.0f && bp.filterOpenness <= 1.0f);
				if (!bp.usePoolDrums) {
					checkDrumKit(bp.drums);
				}
				if (bp.enableBass && !bp.usePoolBass) {
					checkMelodic(bp.bass);
				}
			}
			CHECK(pack.BuildStage(3).drumsGain >= pack.BuildStage(0).drumsGain);
			CHECK(pack.BuildStage(3).filterOpenness > pack.BuildStage(0).filterOpenness);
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
		CHECK(metal.Section(SongSection::BreakdownDrop).halfTimeFeel);
		CHECK(metal.Section(SongSection::BreakdownDrop).drums.trackCount > 0u);
		CHECK(metal.Section(SongSection::BreakdownDrop).drums.tracks[0].pattern.length == 32u);
		CHECK(CountDrumNoteHits(metal.Section(SongSection::BreakdownDrop).drums, kKick) >= 4u);
		CHECK(!metal.breakdowns[0].doubleBassDrop);
		CHECK(metal.Section(SongSection::BreakdownDrop).lead.ActiveNoteCount() >= 1u);
		CHECK(metal.Section(SongSection::BreakdownDrop).lead.ActiveNoteCount() <= 4u);
		bool hasPalmMute = false;
		const MelodicPattern& metalMainRiff = metal.Section(SongSection::MainGroove).bass;
		for (uint8_t i = 0; i < metalMainRiff.EffectiveLength(); ++i) {
			if (metalMainRiff.steps[i].velocity > 0u && metalMainRiff.steps[i].palmMute) {
				hasPalmMute = true;
			}
		}
		CHECK(hasPalmMute);

		// Pattern string builders & deterministic mutation helpers
		const DrumTrack parsedTrack = ParseDrumTrack(kKick, "X...x...X..gX...");
		CHECK(parsedTrack.note == kKick);
		CHECK((parsedTrack.pattern.Mask() & 1u) != 0u);
		CHECK(parsedTrack.pattern.velocity[0] > parsedTrack.pattern.velocity[4]);
		CHECK(parsedTrack.pattern.velocity[11] > 0u && parsedTrack.pattern.velocity[11] < parsedTrack.pattern.velocity[4]);

		const std::array<int8_t, 4> scaleDegs = { 0, 2, 4, 6 };
		const MelodicPattern parsedMel = ParseMelodicPattern("X.-x-X.g--------", scaleDegs.data(), scaleDegs.size());
		CHECK(parsedMel.length == 16u);
		CHECK(parsedMel.ActiveNoteCount() == 4u);
		CHECK(!MelodicPatternsEqual(parsedMel, MutateOctaveLeap(parsedMel, 1)));
		CHECK(!MelodicPatternsEqual(parsedMel, MutateSyncopationShift(parsedMel, 2)));
		CHECK(MutateDensity(parsedMel, true).ActiveNoteCount() >= parsedMel.ActiveNoteCount());
		CHECK(MutateDensity(parsedMel, false).ActiveNoteCount() <= parsedMel.ActiveNoteCount());
		CHECK(!MelodicPatternsEqual(parsedMel, MutateCallAndResponseInversion(parsedMel)));

		const GenrePack& symph = GetGenrePack(GenreId::SymphonicMetal);
		CHECK(symph.bpm == 136.0);
		CHECK(symph.defaultKey.root == PitchClass::D);
		CHECK(symph.defaultKey.scale == ScaleType::HarmonicMinor);
		CHECK(symph.breakdowns[0].orchestralFocus);
		CHECK(!symph.breakdowns[0].doubleBassDrop);
		CHECK(symph.breakdowns[0].drop.halfTimeFeel);
		CHECK(symph.breakdowns[0].drop.drums.trackCount > 0u);
		CHECK(symph.breakdowns[0].drop.drums.tracks[0].pattern.length == 32u);
		CHECK(CountDrumNoteHits(symph.breakdowns[0].drop.drums, kKick) >= 4u);
		CHECK(symph.breakdowns[0].drop.lead.ActiveNoteCount() >= 1u);
		CHECK(symph.breakdowns[0].drop.lead.ActiveNoteCount() <= 4u);
		CHECK(kBuildStageCount == 6u);
		for (GenreId gid : { GenreId::DarkTechno, GenreId::MelodicHouse, GenreId::Dubstep, GenreId::GrooveMetal, GenreId::SymphonicMetal }) {
			const GenrePack& gp = GetGenrePack(gid);
			CHECK(gp.buildStages[5].drumsGain >= 0.90f);
		}

		// SymphonicMetal must have ZERO shared lead melodies with GrooveMetal
		for (size_t i = 0; i < kLeadPoolCount; ++i) {
			for (size_t j = 0; j < kLeadPoolCount; ++j) {
				CHECK(!MelodicPatternsEqual(symph.leadPool[i], metal.leadPool[j]));
			}
		}

		// GrooveMetal Break 0 Bar 2 must have stop-time hits with silent gaps between them
		CHECK(metal.Break(0).stopTimeHits);
		CHECK(metal.Break(0).doubleBassBar1);
		CHECK(metal.Break(0).riff.StepAt(17).velocity == 0u);
		CHECK(metal.Break(0).riff.StepAt(16).velocity > 0u);
	}

	void TestSongDirector(int& failures) {
		using namespace music;

		// 1. Determinism for identical seeds
		SongDirector dirA(0x1234ABCDu);
		SongDirector dirB(0x1234ABCDu);
		dirA.Reset(GenreId::SymphonicMetal, 0x1234ABCDu);
		dirB.Reset(GenreId::SymphonicMetal, 0x1234ABCDu);

		for (int i = 0; i < 16; ++i) {
			const uint8_t prevD = dirA.DrumIndex();
			const uint8_t prevB = dirA.BassIndex();
			const uint8_t prevL = dirA.LeadIndex();
			const uint8_t prevP = dirA.ProgIndex();

			dirA.EvolveTrack(static_cast<uint8_t>(i % 5));
			dirB.EvolveTrack(static_cast<uint8_t>(i % 5));

			CHECK(dirA.DrumIndex() == dirB.DrumIndex());
			CHECK(dirA.BassIndex() == dirB.BassIndex());
			CHECK(dirA.LeadIndex() == dirB.LeadIndex());
			CHECK(dirA.ProgIndex() == dirB.ProgIndex());
			CHECK(dirA.FillIndex() == dirB.FillIndex());

			// Never repeat exact same 4-tuple twice in a row
			const bool sameCombo = (dirA.DrumIndex() == prevD &&
									dirA.BassIndex() == prevB &&
									dirA.LeadIndex() == prevL &&
									dirA.ProgIndex() == prevP);
			CHECK(!sameCombo);
			CHECK(dirA.HasPendingFill());

			uint8_t fIdx = 0u;
			bool mHint = false;
			CHECK(dirA.ConsumeTurnaroundFill(fIdx, mHint));
			CHECK(!dirA.HasPendingFill());
			uint8_t fIdxB = 0u;
			bool mHintB = false;
			CHECK(dirB.ConsumeTurnaroundFill(fIdxB, mHintB));
			CHECK(fIdx == fIdxB);
		}

		// 2. Non-repeating breakdown template selection
		dirA.Reset(GenreId::GrooveMetal, 0xBEEF1234u);
		uint8_t prevBd = dirA.SelectNextBreakdown();
		for (int i = 0; i < 12; ++i) {
			const uint8_t nextBd = dirA.SelectNextBreakdown();
			CHECK(nextBd < kBreakdownTemplateCount);
			CHECK(nextBd != prevBd);
			prevBd = nextBd;
		}

		// 3. Automatic 4-bar octave shift and 8-bar turnaround fill
		dirA.Reset(GenreId::DarkTechno, 0xCAFEBABEu);
		CHECK(dirA.AutoOctaveShift() == 0);
		for (uint32_t bar = 1u; bar <= 8u; ++bar) {
			dirA.OnBarStart(bar, false);
			if (bar == 4u) {
				CHECK(dirA.AutoOctaveShift() == 1);
			}
		}
		CHECK(dirA.HasPendingFill());

		// 4. Clean Key Shift modulation (positive, negative, wrapping mod 12)
		dirA.Reset(GenreId::SymphonicMetal);
		CHECK(dirA.ActiveKey().root == PitchClass::D);
		dirA.ShiftKey(2);
		CHECK(dirA.ActiveKey().root == PitchClass::E);
		dirA.ShiftKey(5);
		CHECK(dirA.ActiveKey().root == PitchClass::A);
		dirA.ShiftKey(5);
		CHECK(dirA.ActiveKey().root == PitchClass::D);
		dirA.ShiftKey(-3);
		CHECK(dirA.ActiveKey().root == PitchClass::B);

		// 5. Organic FreeFlightGroove ArrangementPhase breathing & varying ArrangementMix (no rigid 12-bar timer)
		dirA.Reset(GenreId::MelodicHouse, 0x11223344u);
		CHECK(dirA.CurrentSongMode() == SongMode::FreeFlightGroove);
		CHECK(dirA.CurrentPhase() == ArrangementPhase::Verse);
		const ArrangementMix verseMix = dirA.CurrentMix();
		bool sawPreHook = false;
		bool sawHook = false;
		bool sawStripBack = false;
		ArrangementMix hookMix{};
		ArrangementMix stripMix{};
		for (uint32_t bar = 1u; bar <= 28u; ++bar) {
			dirA.OnBarStart(bar, false, 2u);
			if (dirA.CurrentPhase() == ArrangementPhase::PreHook) {
				sawPreHook = true;
			} else if (dirA.CurrentPhase() == ArrangementPhase::Hook) {
				sawHook = true;
				hookMix = dirA.CurrentMix();
			} else if (dirA.CurrentPhase() == ArrangementPhase::StripBack) {
				sawStripBack = true;
				stripMix = dirA.CurrentMix();
			}
		}
		CHECK(sawPreHook);
		CHECK(sawHook);
		CHECK(sawStripBack);
		CHECK(hookMix.leadGain > verseMix.leadGain);
		CHECK(stripMix.bassGain < hookMix.bassGain);
		CHECK(stripMix.leadGain < hookMix.leadGain);

		// 6. Non-repeating SignatureBreak selection & dedicated UnisonBreak
		dirA.Reset(GenreId::GrooveMetal, 0x55667788u);
		uint8_t prevSb = dirA.TriggerSignatureBreak();
		CHECK(dirA.HasPendingSignatureBreak());
		uint8_t consumedSb = 255u;
		CHECK(dirA.ConsumeSignatureBreak(consumedSb));
		CHECK(consumedSb == prevSb);
		CHECK(!dirA.HasPendingSignatureBreak());
		for (int i = 0; i < 8; ++i) {
			const uint8_t nextSb = dirA.TriggerSignatureBreak();
			CHECK(nextSb < kUnisonBreakIndex);
			CHECK(nextSb != prevSb);
			CHECK(dirA.ConsumeSignatureBreak(consumedSb));
			CHECK(consumedSb == nextSb);
			prevSb = nextSb;
		}
		const uint8_t unisonIdx = dirA.TriggerUnisonBreak();
		CHECK(unisonIdx == kUnisonBreakIndex);
		CHECK(dirA.ConsumeSignatureBreak(consumedSb));
		CHECK(consumedSb == kUnisonBreakIndex);
		CHECK(dirA.ActiveSignatureBreak().unisonStaccato);

		// 7. State-driven 6-stage Progressive LockInBuild (0..5 -> FreeFlightGroove) & 3-step Seamless Evolution Bridge
		dirA.Reset(GenreId::DarkTechno, 0xCAFEBABEu);
		dirA.EnterLockInBuild(true);
		CHECK(dirA.CurrentSongMode() == SongMode::LockInBuild);
		CHECK(!dirA.IsEvolutionBridgeActive());
		CHECK(dirA.BuildTargetSteps() == SongDirector::kInitialBuildSteps);
		CHECK(dirA.BuildStage() == 0u);
		CHECK(!dirA.IsBuildUnlockPending());
		CHECK(dirA.ActiveBuildStageProfile().leadGain == 0.0f);

		dirA.CommitBuildGate(BuildLaneStyle::Straight, false);
		CHECK(dirA.BuildStage() == 1u);
		CHECK(!dirA.BuildCallResponseActive());

		dirA.CommitBuildGate(BuildLaneStyle::Complex, true);
		CHECK(dirA.BuildStage() == 2u);
		CHECK(dirA.BuildCallResponseActive());

		const Key keyBeforeShift = dirA.ActiveKey();
		dirA.CommitBuildGate(BuildLaneStyle::ChordShift, true);
		CHECK(dirA.BuildStage() == 3u);
		CHECK(dirA.ActiveKey().root != keyBeforeShift.root || dirA.ActiveKey().scale != keyBeforeShift.scale);
		CHECK(!dirA.IsBuildUnlockPending());

		dirA.CommitBuildGate(BuildLaneStyle::Straight, false);
		CHECK(dirA.BuildStage() == 4u);
		CHECK(!dirA.IsBuildUnlockPending());

		dirA.CommitBuildGate(BuildLaneStyle::Complex, true);
		CHECK(dirA.BuildStage() == 5u);
		CHECK(!dirA.IsBuildUnlockPending());

		dirA.CommitBuildGate(BuildLaneStyle::Straight, false);
		CHECK(dirA.IsBuildUnlockPending());
		dirA.OnBarStart(6u, false, 3u);
		CHECK(dirA.CurrentSongMode() == SongMode::FreeFlightGroove);
		CHECK(!dirA.IsEvolutionBridgeActive());
		CHECK(dirA.ConsumeBuildDropImpact());
		CHECK(!dirA.ConsumeBuildDropImpact());

		// Seamless Evolution Bridge: 3 steps, drums >= 0.90 and bass >= 0.85 throughout (never empties to Stage 0)
		dirA.EnterEvolutionBridge();
		CHECK(dirA.CurrentSongMode() == SongMode::LockInBuild);
		CHECK(dirA.IsEvolutionBridgeActive());
		CHECK(dirA.BuildTargetSteps() == SongDirector::kEvolutionBridgeSteps);
		CHECK(dirA.CurrentMix().drumsGain >= 0.90f);
		CHECK(dirA.CurrentMix().bassGain >= 0.85f);
		dirA.CommitBuildGate(BuildLaneStyle::Complex, true);
		CHECK(dirA.CurrentMix().drumsGain >= 0.90f);
		CHECK(dirA.CurrentMix().bassGain >= 0.85f);
		CHECK(!dirA.IsBuildUnlockPending());
		dirA.CommitBuildGate(BuildLaneStyle::Straight, false);
		CHECK(!dirA.IsBuildUnlockPending());
		dirA.CommitBuildGate(BuildLaneStyle::Complex, true);
		CHECK(dirA.IsBuildUnlockPending());
		dirA.OnBarStart(10u, false, 3u);
		CHECK(dirA.CurrentSongMode() == SongMode::FreeFlightGroove);
		CHECK(!dirA.IsEvolutionBridgeActive());
		CHECK(dirA.ConsumeBuildDropImpact());

		// 8. Dedicated Drum/Bass/Lead fill selection & Breakdown exit to Verse
		uint8_t prevDrumF = dirA.SelectNextDrumFill();
		uint8_t prevBassF = dirA.SelectNextBassFill();
		uint8_t prevLeadF = dirA.SelectNextLeadFill();
		for (int i = 0; i < 6; ++i) {
			const uint8_t nextDrumF = dirA.SelectNextDrumFill();
			const uint8_t nextBassF = dirA.SelectNextBassFill();
			const uint8_t nextLeadF = dirA.SelectNextLeadFill();
			CHECK(nextDrumF < kGenreFillCount && nextDrumF != prevDrumF);
			CHECK(nextBassF < kGenreFillCount && nextBassF != prevBassF);
			CHECK(nextLeadF < kGenreFillCount && nextLeadF != prevLeadF);
			CHECK(dirA.ActiveBassFill().length == 16u);
			CHECK(dirA.ActiveLeadFill().length == 16u);
			prevDrumF = nextDrumF;
			prevBassF = nextBassF;
			prevLeadF = nextLeadF;
		}
		dirA.ReturnToVerseAfterBreakdown(3u);
		CHECK(dirA.CurrentPhase() == ArrangementPhase::Verse);
	}

	void TestTheoryComposerAndPhraseTransitions(int& failures) {
		using namespace music;

		const std::array<GenreId, kGenreCount> genres = {
			GenreId::DarkTechno,
			GenreId::MelodicHouse,
			GenreId::Dubstep,
			GenreId::GrooveMetal,
			GenreId::SymphonicMetal
		};

		// 1. All 5 genres produce valid kick-locked bass, chord-tone-anchored strong-beat leads, and 16-step flourishes
		for (GenreId g : genres) {
			const GenrePack& pack = GetGenrePack(g);
			const GenreTheoryRules& rules = TheoryComposer::RulesFor(g);
			CHECK(rules.genre == g);
			CHECK(rules.kickToBassLockProb > 0.5f);

			const ComposedArrangement comp = TheoryComposer::ComposeVariation(
				g, pack.defaultKey, pack.progPool[0], 0x7A123456u, 3u, nullptr);
			CHECK(!comp.usedCustomRiff);
			CHECK(comp.bass.length == 32u);
			CHECK(comp.lead.length == 32u);
			CHECK(comp.leadFlourish.length == 16u);
			CHECK(comp.turnaroundFillRiff.length == 16u);
			CHECK(comp.bass.ActiveNoteCount() >= 4u);
			CHECK(comp.lead.ActiveNoteCount() >= 4u);
			CHECK(comp.leadFlourish.ActiveNoteCount() >= 8u);

			// Verify strong beats (0, 4, 8, 12, 16, 20, 24, 28) on lead & leadFlourish are strictly chord tones
			for (uint8_t s = 0u; s < 32u; s = static_cast<uint8_t>(s + 4u)) {
				const NoteStep& ls = comp.lead.StepAt(s);
				if (ls.velocity > 0u) {
					CHECK(TheoryComposer::IsChordToneOffset(ls.scaleDegree, g));
				}
			}
			for (uint8_t s = 0u; s < 16u; s = static_cast<uint8_t>(s + 4u)) {
				const NoteStep& fs = comp.leadFlourish.StepAt(s);
				if (fs.velocity > 0u) {
					CHECK(TheoryComposer::IsChordToneOffset(fs.scaleDegree, g));
				}
			}

			// Verify kick-to-bass lock on Beat 1 and majority of kick hits
			uint32_t kickMask = 0u;
			for (uint8_t t = 0u; t < comp.drums.trackCount; ++t) {
				if (comp.drums.tracks[t].note == kKick) {
					kickMask = comp.drums.tracks[t].pattern.Mask();
					break;
				}
			}
			CHECK((kickMask & 1u) != 0u);
			CHECK(comp.bass.StepAt(0u).velocity > 0u);
		}

		// 2. Two distinct RecordedRiffPatterns produce measurably different composed bass & drum patterns
		RecordedRiffPattern sparseStraight{};
		sparseStraight.RecordStep(0u, BuildLaneStyle::Straight, true);
		sparseStraight.RecordStep(8u, BuildLaneStyle::Straight, false);

		RecordedRiffPattern denseComplex{};
		denseComplex.RecordStep(0u, BuildLaneStyle::Complex, true);
		denseComplex.RecordStep(3u, BuildLaneStyle::Complex, true);
		denseComplex.RecordStep(6u, BuildLaneStyle::Complex, false);
		denseComplex.RecordStep(10u, BuildLaneStyle::LeadFlourish, true);
		denseComplex.RecordStep(14u, BuildLaneStyle::Complex, true);

		const GenrePack& metalPack = GetGenrePack(GenreId::GrooveMetal);
		const ComposedArrangement compSparse = TheoryComposer::ComposeVariation(
			GenreId::GrooveMetal, metalPack.defaultKey, metalPack.progPool[0], 0x55551111u, 3u, &sparseStraight);
		const ComposedArrangement compDense = TheoryComposer::ComposeVariation(
			GenreId::GrooveMetal, metalPack.defaultKey, metalPack.progPool[0], 0x55551111u, 3u, &denseComplex);
		CHECK(compSparse.usedCustomRiff);
		CHECK(compDense.usedCustomRiff);
		CHECK(compDense.bass.ActiveNoteCount() > compSparse.bass.ActiveNoteCount());
		CHECK(compDense.bass.StepAt(3u).velocity > 0u);
		CHECK(compSparse.bass.StepAt(3u).velocity == 0u);

		// 3. Phrase-locked transition queue inside SongDirector executes strictly on phrase/bar boundaries
		SongDirector dir(0x98765432u);
		dir.Reset(GenreId::DarkTechno, 0x98765432u);
		CHECK(dir.BarInPhrase() == 0u);
		dir.OnBarStart(1u, false, 2u);
		CHECK(dir.BarInPhrase() == 1u);

		// Queue TrackEvolution mid-phrase (barInPhrase=1, stepInBar=6 -> waits 3 bars to finish 4-bar phrase cleanly)
		dir.QueueTransition(PendingTransitionType::TrackEvolution, 6u, 1u);
		CHECK(dir.PendingTransition() == PendingTransitionType::TrackEvolution);
		CHECK(!dir.IsTransitionCueActive());

		const uint8_t prevD = dir.DrumIndex();
		const uint8_t prevB = dir.BassIndex();
		const uint8_t prevL = dir.LeadIndex();
		const uint8_t prevP = dir.ProgIndex();

		dir.OnBarStart(2u, false, 2u); // barInPhrase -> 2, remaining 2
		CHECK(dir.PendingTransition() == PendingTransitionType::TrackEvolution);
		CHECK(!dir.IsTransitionCueActive());
		dir.OnBarStart(3u, false, 2u); // barInPhrase -> 3 (final bar of phrase), remaining 1 -> cue active!
		CHECK(dir.PendingTransition() == PendingTransitionType::TrackEvolution);
		CHECK(dir.IsTransitionCueActive());

		dir.OnBarStart(4u, false, 2u); // Beat 1 of Bar 4->0 transition executes cleanly!
		uint8_t execParam = 255u;
		CHECK(dir.ConsumeExecutedTransition(execParam) == PendingTransitionType::TrackEvolution);
		CHECK(execParam == 1u);
		CHECK(dir.BarInPhrase() == 0u);
		CHECK(!dir.IsTransitionCueActive());
		CHECK(dir.DrumIndex() != prevD || dir.BassIndex() != prevB || dir.LeadIndex() != prevL || dir.ProgIndex() != prevP);

		// SetRecordedRiff locks custom riff into SongDirector
		dir.SetRecordedRiff(denseComplex);
		CHECK(dir.IsUsingCustomRiff());
		CHECK(dir.IsUsingComposedVariation());
		CHECK(dir.ActiveBass().StepAt(3u).velocity > 0u);
	}

	void TestPhase8TheoryBuildBarsAndSoloPhrases(int& failures) {
		using namespace music;

		const std::array<GenreId, kGenreCount> genres = {
			GenreId::DarkTechno,
			GenreId::MelodicHouse,
			GenreId::Dubstep,
			GenreId::GrooveMetal,
			GenreId::SymphonicMetal
		};

		// 1. GenerateBuildBar across all 5 genres & 6 bars: key-locked notes, role coverage,
		//    LeadFlourish on final bar, and higher note density in Metal than MelodicHouse.
		std::array<int, kGenreCount> totalNotesPerGenre{};
		for (size_t gi = 0; gi < genres.size(); ++gi) {
			const GenreId g = genres[gi];
			const GenrePack& pack = GetGenrePack(g);
			const ChordProgression& prog = pack.Section(SongSection::MainGroove).progression;
			bool sawFlourishOnFinal = false;

			for (uint8_t bar = 0u; bar < 6u; ++bar) {
				const BuildBarPlan plan = TheoryComposer::GenerateBuildBar(g, pack.defaultKey, prog, bar, 6u, 0x12345678u);
				CHECK(plan.laneCount == 2u);

				for (uint8_t lane = 0u; lane < plan.laneCount; ++lane) {
					const BuildGateOption& opt = plan.lanes[lane];
					CHECK(opt.noteCount >= 1u && opt.noteCount <= 4u);
					CHECK(TheoryComposer::GateRoleLabel(opt.role)[0] != '\0');
					totalNotesPerGenre[gi] += static_cast<int>(opt.noteCount);

					float prevBeat = -1.0f;
					for (uint8_t n = 0u; n < opt.noteCount; ++n) {
						const BuildGateNote& gn = opt.notes[n];
						CHECK(gn.beatOffset >= 0.0f && gn.beatOffset < 4.0f);
						CHECK(gn.beatOffset >= prevBeat);
						CHECK(IsInScale(pack.defaultKey, gn.midiNote));
						CHECK(gn.velocity >= 40u && gn.velocity <= 127u);
						prevBeat = gn.beatOffset;
					}

					if (bar == 5u && opt.role == GateGroupRole::LeadFlourish) {
						sawFlourishOnFinal = true;
						CHECK(opt.noteCount == 1u);
						CHECK(opt.style == BuildLaneStyle::LeadFlourish);
					}
				}
			}
			CHECK(sawFlourishOnFinal);
		}

		// Metal has denser rhythm clusters than dreamy MelodicHouse across a 6-bar build
		const int houseNotes = totalNotesPerGenre[static_cast<size_t>(GenreId::MelodicHouse)];
		const int grooveNotes = totalNotesPerGenre[static_cast<size_t>(GenreId::GrooveMetal)];
		const int symphNotes = totalNotesPerGenre[static_cast<size_t>(GenreId::SymphonicMetal)];
		CHECK(grooveNotes > houseNotes);
		CHECK(symphNotes > houseNotes);

		// 2. GenerateSoloPhrase produces non-uniform expressive phrasing (rapid bursts + breathing rests + sustained climaxes)
		for (GenreId g : { GenreId::GrooveMetal, GenreId::SymphonicMetal }) {
			const GenrePack& pack = GetGenrePack(g);
			const ChordProgression& prog = pack.Section(SongSection::MainGroove).progression;
			const SoloPhrase phrase = TheoryComposer::GenerateSoloPhrase(g, pack.defaultKey, prog, 0x99887766u);
			CHECK(phrase.count >= 16u && phrase.count <= 28u);
			CHECK(phrase.totalBeats >= 28.0f);

			float minDelta = 999.0f;
			float maxDelta = 0.0f;
			int climaxCount = 0;
			for (uint8_t i = 0u; i < phrase.count; ++i) {
				const SoloNoteEvent& ev = phrase.notes[i];
				CHECK(IsInScale(pack.defaultKey, ev.midiNote));
				CHECK(ev.beatOffset >= 0.0f && ev.beatOffset < phrase.totalBeats);
				CHECK(ev.durationBeats > 0.1f);
				if (ev.isSustainedClimax) {
					++climaxCount;
					CHECK(ev.durationBeats >= 1.5f);
				}
				if (i > 0u) {
					const float dt = ev.beatOffset - phrase.notes[i - 1u].beatOffset;
					CHECK(dt > 0.15f);
					minDelta = std::min(minDelta, dt);
					maxDelta = std::max(maxDelta, dt);
				}
			}
			CHECK(minDelta <= 0.55f);
			CHECK(maxDelta >= 1.40f);
			CHECK(maxDelta >= minDelta * 3.0f);
			CHECK(climaxCount >= 2);
		}
	}

	void TestTimingTheoryAndMeters(int& failures) {
		using namespace music;

		// 1. TimeSignature helper math across 4/4, 3/4, 6/8
		const TimeSignature sig44{ 4u, 4u };
		const TimeSignature sig34{ 3u, 4u };
		const TimeSignature sig68{ 6u, 8u };
		CHECK(sig44.IsValid());
		CHECK(sig44.StepsPerBar() == 16u);
		CHECK_NEAR(sig44.BeatsPerBar(), 4.0, 1e-9);
		CHECK(sig34.IsValid());
		CHECK(sig34.StepsPerBar() == 12u);
		CHECK_NEAR(sig34.BeatsPerBar(), 3.0, 1e-9);
		CHECK(sig68.IsValid());
		CHECK(sig68.StepsPerBar() == 12u);
		CHECK_NEAR(sig68.BeatsPerBar(), 3.0, 1e-9);
		CHECK(!(TimeSignature{ 0u, 4u }).IsValid());
		CHECK(!(TimeSignature{ 4u, 3u }).IsValid());

		// 2. BpmClock bar & step rollover accuracy for 4/4 (default), 3/4, and 6/8
		BpmClock clock(44100.0, 120.0);
		CHECK(clock.GetTimeSignature() == sig44);
		CHECK(clock.StepsPerBar() == 16u);

		auto verifyClockRollover = [&](TimeSignature sig, uint8_t expectedStepsPerBar) {
			clock.Reset();
			clock.SetTimeSignature(sig);
			CHECK(clock.StepsPerBar() == expectedStepsPerBar);

			std::array<StepEvent, 16> events{};
			uint32_t totalSteps = 0u;
			uint32_t maxBarSeen = 0u;
			// Advance 4 seconds at 120 BPM (= 8 beats = 32 sixteenth steps)
			for (int chunk = 0; chunk < 1764; ++chunk) {
				const size_t n = clock.Advance(100u, events);
				for (size_t i = 0u; i < n; ++i) {
					CHECK(events[i].globalStep == totalSteps);
					CHECK(events[i].bar == (totalSteps / expectedStepsPerBar));
					CHECK(events[i].stepInBar == (totalSteps % expectedStepsPerBar));
					CHECK(events[i].stepInBar < expectedStepsPerBar);
					maxBarSeen = events[i].bar;
					++totalSteps;
				}
			}
			CHECK(totalSteps == 32u);
			CHECK(maxBarSeen == (31u / expectedStepsPerBar));
			CHECK(clock.CurrentGlobalStep() == 32u);
			CHECK(clock.CurrentBar() == (32u / expectedStepsPerBar));
			CHECK(clock.CurrentStepInBar() == (32u % expectedStepsPerBar));
		};

		verifyClockRollover(sig44, 16u);
		verifyClockRollover(sig34, 12u);
		verifyClockRollover(sig68, 12u);

		// 3. NoteDivision + RhythmModifier durations in beats and samples
		CHECK_NEAR(DivisionDurationBeats(NoteDivision::Whole, RhythmModifier::Normal), 4.0, 1e-9);
		CHECK_NEAR(DivisionDurationBeats(NoteDivision::Half, RhythmModifier::Normal), 2.0, 1e-9);
		CHECK_NEAR(DivisionDurationBeats(NoteDivision::Quarter, RhythmModifier::Normal), 1.0, 1e-9);
		CHECK_NEAR(DivisionDurationBeats(NoteDivision::Quarter, RhythmModifier::Dotted), 1.5, 1e-9);
		CHECK_NEAR(DivisionDurationBeats(NoteDivision::Eighth, RhythmModifier::Normal), 0.5, 1e-9);
		CHECK_NEAR(DivisionDurationBeats(NoteDivision::Eighth, RhythmModifier::Dotted), 0.75, 1e-9);
		CHECK_NEAR(DivisionDurationBeats(NoteDivision::Eighth, RhythmModifier::Triplet), 1.0 / 3.0, 1e-9);
		CHECK_NEAR(DivisionDurationBeats(NoteDivision::Sixteenth, RhythmModifier::Normal), 0.25, 1e-9);
		CHECK_NEAR(DivisionDurationBeats(NoteDivision::Sixteenth, RhythmModifier::Triplet), 1.0 / 6.0, 1e-9);
		CHECK_NEAR(DivisionDurationBeats(NoteDivision::ThirtySecond, RhythmModifier::Normal), 0.125, 1e-9);

		// At 120 BPM & 48000 Hz: 1 quarter beat = 0.5 s = 24000 samples
		CHECK_NEAR(DivisionDurationSamples(NoteDivision::Quarter, RhythmModifier::Normal, 120.0, 48000.0), 24000.0, 1e-6);
		CHECK_NEAR(DivisionDurationSamples(NoteDivision::Quarter, RhythmModifier::Dotted, 120.0, 48000.0), 36000.0, 1e-6);
		CHECK_NEAR(DivisionDurationSamples(NoteDivision::Eighth, RhythmModifier::Triplet, 120.0, 48000.0), 8000.0, 1e-6);
		CHECK_NEAR(DivisionDurationSamples(NoteDivision::Quarter, RhythmModifier::Normal, 0.0, 48000.0), 0.0, 1e-9);

		// 4. Micro-swing bounds: even steps unshifted, odd steps bounded in [0, sps/3]
		const double sps = 5512.5;
		for (uint8_t step = 0u; step < 16u; ++step) {
			const double swing0 = ComputeSwingOffsetSamples(step, 0.0f, sps);
			const double swingMid = ComputeSwingOffsetSamples(step, 0.5f, sps);
			const double swingMax = ComputeSwingOffsetSamples(step, 1.0f, sps);
			const double swingOver = ComputeSwingOffsetSamples(step, 2.5f, sps);
			CHECK_NEAR(swing0, 0.0, 1e-9);
			if ((step & 1u) == 0u) {
				CHECK_NEAR(swingMid, 0.0, 1e-9);
				CHECK_NEAR(swingMax, 0.0, 1e-9);
			} else {
				CHECK(swingMid > 0.0 && swingMid < swingMax);
				CHECK_NEAR(swingMax, sps / 3.0, 1e-6);
				CHECK(swingMax < 0.5 * sps);
				CHECK_NEAR(swingOver, swingMax, 1e-6);
			}
		}
	}

	void TestHarmonyTheoryAndVoiceLeading(int& failures) {
		using namespace music;

		// 1. HarmonicFunction classification & smooth resolution checks
		CHECK(ClassifyDegreeFunction(ScaleType::Major, 0) == HarmonicFunction::Tonic);
		CHECK(ClassifyDegreeFunction(ScaleType::Major, 3) == HarmonicFunction::Subdominant);
		CHECK(ClassifyDegreeFunction(ScaleType::Major, 4) == HarmonicFunction::Dominant);
		CHECK(ClassifyDegreeFunction(ScaleType::Phrygian, 0) == HarmonicFunction::Tonic);
		CHECK(ClassifyDegreeFunction(ScaleType::Phrygian, 1) == HarmonicFunction::Dominant); // bII
		CHECK(ClassifyDegreeFunction(ScaleType::Phrygian, 3) == HarmonicFunction::Subdominant); // iv
		CHECK(ClassifyDegreeFunction(ScaleType::Phrygian, -1) == HarmonicFunction::Dominant);

		CHECK(IsSmoothResolution(HarmonicFunction::Tonic, HarmonicFunction::Subdominant));
		CHECK(IsSmoothResolution(HarmonicFunction::Subdominant, HarmonicFunction::Dominant));
		CHECK(IsSmoothResolution(HarmonicFunction::Dominant, HarmonicFunction::Tonic));
		CHECK(!IsSmoothResolution(HarmonicFunction::Dominant, HarmonicFunction::Subdominant));

		// 2. VoiceLeadChord measurably reduces semitone movement compared to raw root-position chords
		const Key cMajor{ PitchClass::C, ScaleType::Major };
		const Chord rawI = BuildDiatonicChord(cMajor, 0, 4, false); // C4(60) E4(64) G4(67)
		const Chord rawV = BuildDiatonicChord(cMajor, 4, 4, false); // G4(67) B4(71) D5(74) -> dist 7+7+7 = 21
		const Chord ledV = VoiceLeadChord(rawI, rawV, 48u, 71u);     // B3(59) D4(62) G4(67) -> dist 1+2+0 = 3
		const int rawDistIV = ChordVoiceDistance(rawI, rawV);
		const int ledDistIV = ChordVoiceDistance(rawI, ledV);
		CHECK(rawDistIV == 21);
		CHECK(ledDistIV < rawDistIV);
		CHECK(ledDistIV <= 4);
		for (uint8_t i = 0u; i < ledV.count; ++i) {
			CHECK(ledV.notes[i] >= 48u && ledV.notes[i] <= 71u);
			CHECK(IsInScale(cMajor, ledV.notes[i]));
		}

		// Also verify Dark Techno Phrygian progression i -> bII -> bVI -> i
		const Key dPhryg{ PitchClass::D, ScaleType::Phrygian };
		const Chord phrygI = FitChordToLane(BuildDiatonicChord(dPhryg, 0, 3, true), RegisterLane::Chords);
		const Chord phrygBII = BuildDiatonicChord(dPhryg, 1, 3, true);
		const Chord ledBII = VoiceLeadChord(phrygI, phrygBII, 48u, 71u);
		CHECK(ChordVoiceDistance(phrygI, ledBII) <= ChordVoiceDistance(phrygI, FitChordToLane(phrygBII, RegisterLane::Chords)));

		// 3. RegisterLane octave boundaries & FitNoteToLane / FitChordToLane
		const RegisterRange subR = GetRegisterRange(RegisterLane::Sub);
		const RegisterRange bassR = GetRegisterRange(RegisterLane::Bass);
		const RegisterRange chordsR = GetRegisterRange(RegisterLane::Chords);
		const RegisterRange leadR = GetRegisterRange(RegisterLane::Lead);
		CHECK(subR.minMidi == 24u && subR.maxMidi == 35u);
		CHECK(bassR.minMidi == 36u && bassR.maxMidi == 47u);
		CHECK(chordsR.minMidi == 48u && chordsR.maxMidi == 71u);
		CHECK(leadR.minMidi == 60u && leadR.maxMidi == 84u);
		CHECK(subR.maxMidi < bassR.minMidi);
		CHECK(bassR.maxMidi < chordsR.minMidi);

		for (uint8_t midi = 0u; midi <= 127u; ++midi) {
			const uint8_t fittedSub = FitNoteToLane(midi, RegisterLane::Sub);
			const uint8_t fittedBass = FitNoteToLane(midi, RegisterLane::Bass);
			const uint8_t fittedChords = FitNoteToLane(midi, RegisterLane::Chords);
			const uint8_t fittedLead = FitNoteToLane(midi, RegisterLane::Lead);
			CHECK(fittedSub >= subR.minMidi && fittedSub <= subR.maxMidi);
			CHECK(fittedBass >= bassR.minMidi && fittedBass <= bassR.maxMidi);
			CHECK(fittedChords >= chordsR.minMidi && fittedChords <= chordsR.maxMidi);
			CHECK(fittedLead >= leadR.minMidi && fittedLead <= leadR.maxMidi);
			CHECK(NotePitchClass(fittedSub) == NotePitchClass(midi));
			CHECK(NotePitchClass(fittedBass) == NotePitchClass(midi));
			CHECK(NotePitchClass(fittedChords) == NotePitchClass(midi));
			CHECK(NotePitchClass(fittedLead) == NotePitchClass(midi));
		}

		const Chord fittedWide = FitChordToLane(BuildDiatonicChord(dPhryg, 0, 5, true), RegisterLane::Bass);
		for (uint8_t i = 0u; i < fittedWide.count; ++i) {
			CHECK(fittedWide.notes[i] >= bassR.minMidi && fittedWide.notes[i] <= bassR.maxMidi);
		}
	}

	void TestMotifComposer(int& failures) {
		using namespace music;

		const Key dPhryg{ PitchClass::D, ScaleType::Phrygian };
		const std::array<Chord, 4> prog = {
			BuildDiatonicChord(dPhryg, 0, 3, true),
			BuildDiatonicChord(dPhryg, 1, 3, true),
			BuildDiatonicChord(dPhryg, 5, 3, true),
			BuildDiatonicChord(dPhryg, 0, 3, true)
		};

		const FourBarPhrase phraseA = ComposeCallAndResponsePhrase(dPhryg, prog, RegisterLane::Lead, 0x1234ABCDu, 0.35f);
		const FourBarPhrase phraseB = ComposeCallAndResponsePhrase(dPhryg, prog, RegisterLane::Lead, 0x1234ABCDu, 0.35f);
		const FourBarPhrase phraseC = ComposeCallAndResponsePhrase(dPhryg, prog, RegisterLane::Lead, 0x99887766u, 0.35f);

		const RegisterRange leadRange = GetRegisterRange(RegisterLane::Lead);
		uint32_t restCount = 0u;
		uint32_t accentCount = 0u;
		bool differsFromSeedC = false;

		for (size_t b = 0u; b < 4u; ++b) {
			const BarPattern& barA = phraseA.bars[b];
			const BarPattern& barB = phraseB.bars[b];
			const BarPattern& barC = phraseC.bars[b];
			CHECK(barA.count > 0u && barA.count <= 32u);
			CHECK(barA.count == barB.count);
			CHECK(barA.lane == RegisterLane::Lead);
			CHECK(barA.ActiveNoteCount() >= 1u);

			if (barA.count != barC.count) {
				differsFromSeedC = true;
			}

			float prevBeat = -1.0f;
			for (uint8_t i = 0u; i < barA.count; ++i) {
				const ScoredNote& ev = barA.events[i];
				CHECK(ev.midiNote == barB.events[i].midiNote);
				CHECK(ev.velocity == barB.events[i].velocity);
				CHECK(ev.isRest == barB.events[i].isRest);
				CHECK(ev.startBeat >= 0.0f && ev.startBeat < 4.0f);
				CHECK(ev.startBeat > prevBeat);
				CHECK(ev.durationBeats > 0.0f);
				CHECK(ev.midiNote >= leadRange.minMidi && ev.midiNote <= leadRange.maxMidi);
				CHECK(IsInScale(dPhryg, ev.midiNote));
				if (ev.isRest) {
					CHECK(ev.velocity == 0u);
					++restCount;
				} else {
					CHECK(ev.velocity > 0u && ev.velocity <= 127u);
					if (ev.accent) {
						++accentCount;
					}
				}
				if (i < barC.count && (ev.midiNote != barC.events[i].midiNote || ev.isRest != barC.events[i].isRest)) {
					differsFromSeedC = true;
				}
				prevBeat = ev.startBeat;
			}
		}

		CHECK(restCount >= 3u);
		CHECK(accentCount >= 4u);
		CHECK(differsFromSeedC);
	}

	void TestDarkTechnoStageBlueprint(int& failures) {
		using namespace music;

		auto verifyBarPattern = [&](const BarPattern& bar, Key key, RegisterLane expectedLane) {
			CHECK(bar.count > 0u && bar.count <= 32u);
			CHECK(bar.lane == expectedLane);
			const RegisterRange range = GetRegisterRange(expectedLane);
			float prevBeat = -1.0f;
			for (uint8_t i = 0u; i < bar.count; ++i) {
				const ScoredNote& n = bar.events[i];
				CHECK(n.startBeat >= 0.0f && n.startBeat < 4.0f);
				CHECK(n.startBeat > prevBeat);
				CHECK(n.durationBeats > 0.0f);
				CHECK(n.midiNote >= range.minMidi && n.midiNote <= range.maxMidi);
				CHECK(IsInScale(key, n.midiNote));
				if (n.isRest) {
					CHECK(n.velocity == 0u);
				} else {
					CHECK(n.velocity > 0u && n.velocity <= 127u);
				}
				prevBeat = n.startBeat;
			}
		};

		auto verifyPhrase = [&](const FourBarPhrase& phrase, Key key, RegisterLane expectedLane) {
			for (const BarPattern& bar : phrase.bars) {
				verifyBarPattern(bar, key, expectedLane);
			}
		};

		// 1. Locked Stage DNA, 64-bar continuity, Boss & Breakdown fallback spans
		const StageBlueprint bp1 = ComposeDarkTechnoStage(42u);
		const StageBlueprint bp1Repeat = ComposeDarkTechnoStage(42u);

		CHECK_NEAR(bp1.bpm, 132.0, 1e-9);
		CHECK(bp1.meter == (TimeSignature{ 4u, 4u }));
		CHECK(bp1.totalBars == 64u);
		CHECK(bp1.ValidateTimelineContinuity());

		// 4-Bus Mixer metadata & unlock bars
		CHECK(bp1.mixer.buses[0].weapon == WeaponArchetype::AoEPulseRing);
		CHECK(bp1.mixer.buses[0].unlockBar == 0u);
		CHECK(bp1.mixer.buses[1].weapon == WeaponArchetype::RapidPinpointStream);
		CHECK(bp1.mixer.buses[1].unlockBar == 8u);
		CHECK(bp1.mixer.buses[2].weapon == WeaponArchetype::PiercingBassBeam);
		CHECK(bp1.mixer.buses[2].unlockBar == 16u);
		CHECK(bp1.mixer.buses[3].weapon == WeaponArchetype::WaveformZigZag);
		CHECK(bp1.mixer.buses[3].unlockBar == 20u);
		CHECK(bp1.IsBusUnlockedAtBar(MixerBusId::Bus0, 0u));
		CHECK(!bp1.IsBusUnlockedAtBar(MixerBusId::Bus1, 7u));
		CHECK(bp1.IsBusUnlockedAtBar(MixerBusId::Bus1, 8u));
		CHECK(bp1.mixer.defaultDeckSlots[0] == FxCardId::LiveFilter);
		CHECK(bp1.mixer.defaultDeckSlots[1] == FxCardId::ArpMutator);
		CHECK(bp1.mixer.defaultDeckSlots[2] == FxCardId::QuantizedFill);

		// Section lookup: Mid-Boss, BreakdownBonus vs BreakdownFallback, PeakDrop, ApexBoss, Outro
		const StageSectionSpan* midBoss = bp1.FindSectionAtBar(24u, true);
		const StageSectionSpan* apexBoss = bp1.FindSectionAtBar(48u, true);
		const StageSectionSpan* bdBonus = bp1.FindSectionAtBar(32u, true);
		const StageSectionSpan* bdFallback = bp1.FindSectionAtBar(32u, false);
		CHECK(midBoss != nullptr && midBoss->kind == StageSectionKind::MidBoss && midBoss->triggersBoss);
		CHECK(apexBoss != nullptr && apexBoss->kind == StageSectionKind::ApexBoss && apexBoss->triggersBoss);
		CHECK(bdBonus != nullptr && bdBonus->kind == StageSectionKind::BreakdownBonus &&
			  bdBonus->unlocksVisualizerMerge && !bdBonus->busActiveMask[0]);
		CHECK(bdFallback != nullptr && bdFallback->kind == StageSectionKind::BreakdownFallback &&
			  !bdFallback->unlocksVisualizerMerge && !bdFallback->busActiveMask[0]);
		CHECK(bp1.FindSectionAtBar(63u, true)->kind == StageSectionKind::Outro);
		CHECK(bp1.FindSectionAtBar(64u, true) == nullptr);

		// Deterministic repeatability for same seed
		CHECK(bp1.key.root == bp1Repeat.key.root && bp1.key.scale == bp1Repeat.key.scale);
		for (size_t c = 0u; c < 4u; ++c) {
			CHECK(bp1.mainProgression[c].count == bp1Repeat.mainProgression[c].count);
			for (uint8_t n = 0u; n < bp1.mainProgression[c].count; ++n) {
				CHECK(bp1.mainProgression[c].notes[n] == bp1Repeat.mainProgression[c].notes[n]);
			}
		}

		// Anti-mud density balance: dense 16th arp vs sparse stabs & sparse breakdown pad
		CHECK(bp1.leadArpAltPattern.TotalActiveNotes() > bp1.leadStabPattern.TotalActiveNotes());
		CHECK(bp1.breakdownPadPattern.ActiveNoteCount() <= 4u);

		// 2. Across 32 seeds, verify strict key/lane invariants + seeded key & pattern variety
		bool sawDPhryg = false;
		bool sawFMin = false;
		bool sawGPhryg = false;
		bool sawCPhryg = false;
		bool sawBassDiff = false;
		bool sawHatsDiff = false;

		for (uint32_t s = 1u; s <= 32u; ++s) {
			const StageBlueprint bp = ComposeDarkTechnoStage(s);
			CHECK(bp.ValidateTimelineContinuity());

			if (bp.key.root == PitchClass::D && bp.key.scale == ScaleType::Phrygian) sawDPhryg = true;
			if (bp.key.root == PitchClass::F && bp.key.scale == ScaleType::NaturalMinor) sawFMin = true;
			if (bp.key.root == PitchClass::G && bp.key.scale == ScaleType::Phrygian) sawGPhryg = true;
			if (bp.key.root == PitchClass::C && bp.key.scale == ScaleType::Phrygian) sawCPhryg = true;

			const RegisterRange chordsR = GetRegisterRange(RegisterLane::Chords);
			for (const Chord& ch : bp.mainProgression) {
				CHECK(ch.count >= 3u);
				for (uint8_t i = 0u; i < ch.count; ++i) {
					CHECK(ch.notes[i] >= chordsR.minMidi && ch.notes[i] <= chordsR.maxMidi);
					CHECK(IsInScale(bp.key, ch.notes[i]));
				}
			}
			for (const Chord& ch : bp.breakdownProgression) {
				CHECK(ch.count >= 3u);
				for (uint8_t i = 0u; i < ch.count; ++i) {
					CHECK(ch.notes[i] >= chordsR.minMidi && ch.notes[i] <= chordsR.maxMidi);
					CHECK(IsInScale(bp.key, ch.notes[i]));
				}
			}

			verifyPhrase(bp.kickRumblePattern, bp.key, RegisterLane::Sub);
			verifyPhrase(bp.hatsPercPattern, bp.key, RegisterLane::Lead);
			verifyPhrase(bp.hatsPercAltPattern, bp.key, RegisterLane::Lead);
			verifyPhrase(bp.bassMainPattern, bp.key, RegisterLane::Bass);
			verifyPhrase(bp.bassAcidAltPattern, bp.key, RegisterLane::Bass);
			verifyPhrase(bp.leadStabPattern, bp.key, RegisterLane::Chords);
			verifyPhrase(bp.leadArpAltPattern, bp.key, RegisterLane::Lead);
			verifyBarPattern(bp.bar4TransitionFill, bp.key, RegisterLane::Chords);
			verifyBarPattern(bp.breakdownPadPattern, bp.key, RegisterLane::Chords);

			if (bp.bassMainPattern.bars[0].events[0].midiNote != bp1.bassMainPattern.bars[0].events[0].midiNote ||
				bp.bassAcidAltPattern.bars[0].events[1].slide != bp1.bassAcidAltPattern.bars[0].events[1].slide) {
				sawBassDiff = true;
			}
			if (bp.hatsPercPattern.TotalActiveNotes() != bp1.hatsPercPattern.TotalActiveNotes() ||
				bp.hatsPercAltPattern.bars[0].events[0].midiNote != bp1.hatsPercAltPattern.bars[0].events[0].midiNote) {
				sawHatsDiff = true;
			}
		}

		CHECK(sawDPhryg);
		CHECK(sawFMin);
		CHECK(sawGPhryg);
		CHECK(sawCPhryg);
		CHECK(sawBassDiff);
		CHECK(sawHatsDiff);
	}

	void TestPhase5TransitionContours(int& failures) {
		using namespace music;

		static_assert(std::is_trivially_copyable_v<TransitionContour>,
					  "TransitionContour must remain trivially copyable");

		const StageBlueprint bp = ComposeDarkTechnoStage(42u);
		CHECK(bp.transitionContourCount == 4u);

		// Bar 31: PreBreakdownTaper applies to both BreakdownBonus and BreakdownFallback
		const TransitionContour* bar31Bonus = bp.FindTransitionContourAtBar(31u, true);
		const TransitionContour* bar31Fallback = bp.FindTransitionContourAtBar(31u, false);
		CHECK(bar31Bonus != nullptr && bar31Bonus == bar31Fallback);
		CHECK(bar31Bonus->kind == TransitionContourKind::PreBreakdownTaper);
		CHECK(bar31Bonus->triggerTurnaroundFill);
		CHECK(bar31Bonus->densityTaperStartBeat <= 2.5f);
		CHECK(bar31Bonus->cadenceChord.count >= 3u);

		// Bar 33: TensionCadenceBreath for BreakdownBonus only
		const TransitionContour* bar33Bonus = bp.FindTransitionContourAtBar(33u, true);
		const TransitionContour* bar33Fallback = bp.FindTransitionContourAtBar(33u, false);
		CHECK(bar33Bonus != nullptr);
		CHECK(bar33Fallback == nullptr);
		CHECK(bar33Bonus->kind == TransitionContourKind::TensionCadenceBreath);
		CHECK(bar33Bonus->breathStartBeat >= 2.0f && bar33Bonus->breathStartBeat < bar33Bonus->breathEndBeat);
		CHECK(bar33Bonus->triggerDownbeatImpactNextBar);

		// Bar 39: PostBreakdownBridge for Bonus (~1.1s exit smooth), TensionCadenceBreath for Fallback
		const TransitionContour* bar39Bonus = bp.FindTransitionContourAtBar(39u, true);
		const TransitionContour* bar39Fallback = bp.FindTransitionContourAtBar(39u, false);
		CHECK(bar39Bonus != nullptr && bar39Fallback != nullptr);
		CHECK(bar39Bonus != bar39Fallback);
		CHECK(bar39Bonus->kind == TransitionContourKind::PostBreakdownBridge);
		CHECK(bar39Bonus->exitSmoothSeconds >= 1.0f);
		CHECK(bar39Bonus->triggerTurnaroundFill);
		CHECK(bar39Bonus->triggerDownbeatImpactNextBar);
		CHECK(bar39Fallback->kind == TransitionContourKind::TensionCadenceBreath);
		CHECK(bar39Fallback->breathStartBeat < bar39Fallback->breathEndBeat);

		// Across 16 seeds, verify all cadence chords stay strictly in-scale & in Chords lane
		const RegisterRange chordsR = GetRegisterRange(RegisterLane::Chords);
		for (uint32_t s = 1u; s <= 16u; ++s) {
			const StageBlueprint seeded = ComposeDarkTechnoStage(s);
			CHECK(seeded.transitionContourCount >= 4u);
			for (uint8_t i = 0u; i < seeded.transitionContourCount; ++i) {
				const TransitionContour& c = seeded.transitionContours[i];
				CHECK(c.cadenceChord.count >= 3u);
				for (uint8_t n = 0u; n < c.cadenceChord.count; ++n) {
					CHECK(c.cadenceChord.notes[n] >= chordsR.minMidi && c.cadenceChord.notes[n] <= chordsR.maxMidi);
					CHECK(IsInScale(seeded.key, c.cadenceChord.notes[n]));
				}
			}
		}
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
	TestSongDirector(failures);
	TestTheoryComposerAndPhraseTransitions(failures);
	TestPhase8TheoryBuildBarsAndSoloPhrases(failures);
	TestTimingTheoryAndMeters(failures);
	TestHarmonyTheoryAndVoiceLeading(failures);
	TestMotifComposer(failures);
	TestDarkTechnoStageBlueprint(failures);
	TestPhase5TransitionContours(failures);

	if (failures == 0) {
		std::cout << "music_core_tests: all checks passed.\n";
		return 0;
	}

	std::cerr << "music_core_tests: " << failures << " check(s) failed.\n";
	return 1;
}

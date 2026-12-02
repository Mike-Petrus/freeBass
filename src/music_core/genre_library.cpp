#include "music_core/genre_library.h"

#include <algorithm>

namespace music {

	namespace {

		constexpr uint8_t ClampVel(int v) noexcept {
			return (v <= 0) ? 0u : ((v >= 127) ? 127u : static_cast<uint8_t>(v));
		}

		constexpr DrumTrack MakeDrumTrack16(uint8_t note, const std::array<uint8_t, 16>& vels) noexcept {
			DrumTrack t{};
			t.note = note;
			t.pattern.length = 16;
			for (size_t i = 0; i < 16; ++i) {
				t.pattern.velocity[i] = ClampVel(vels[i]);
			}
			return t;
		}

		constexpr DrumTrack MakeDrumTrack32(uint8_t note,
											const std::array<uint8_t, 16>& bar0,
											const std::array<uint8_t, 16>& bar1) noexcept {
			DrumTrack t{};
			t.note = note;
			t.pattern.length = 32;
			for (size_t i = 0; i < 16; ++i) {
				t.pattern.velocity[i] = ClampVel(bar0[i]);
				t.pattern.velocity[16u + i] = ClampVel(bar1[i]);
			}
			return t;
		}

		constexpr DrumKitPattern MakeKit2(const DrumTrack& t0,
										  const DrumTrack& t1) noexcept {
			DrumKitPattern kit{};
			kit.trackCount = 2;
			kit.tracks[0] = t0;
			kit.tracks[1] = t1;
			return kit;
		}

		constexpr DrumKitPattern MakeKit3(const DrumTrack& t0,
										  const DrumTrack& t1,
										  const DrumTrack& t2) noexcept {
			DrumKitPattern kit{};
			kit.trackCount = 3;
			kit.tracks[0] = t0;
			kit.tracks[1] = t1;
			kit.tracks[2] = t2;
			return kit;
		}

		constexpr DrumKitPattern MakeKit4(const DrumTrack& t0,
										  const DrumTrack& t1,
										  const DrumTrack& t2,
										  const DrumTrack& t3) noexcept {
			DrumKitPattern kit{};
			kit.trackCount = 4;
			kit.tracks[0] = t0;
			kit.tracks[1] = t1;
			kit.tracks[2] = t2;
			kit.tracks[3] = t3;
			return kit;
		}

		constexpr DrumKitPattern MakeKit5(const DrumTrack& t0,
										  const DrumTrack& t1,
										  const DrumTrack& t2,
										  const DrumTrack& t3,
										  const DrumTrack& t4) noexcept {
			DrumKitPattern kit{};
			kit.trackCount = 5;
			kit.tracks[0] = t0;
			kit.tracks[1] = t1;
			kit.tracks[2] = t2;
			kit.tracks[3] = t3;
			kit.tracks[4] = t4;
			return kit;
		}

		constexpr NoteStep MakeStep(int8_t deg,
									  int8_t oct,
									  uint8_t vel,
									  uint8_t gate = 1,
									  bool accent = false,
									  bool palmMute = false,
									  WobbleRate wobble = WobbleRate::None) noexcept {
			return NoteStep{ deg, oct, vel, gate, accent, palmMute, wobble };
		}

		constexpr NoteStep Rest() noexcept {
			return NoteStep{};
		}

		constexpr MelodicPattern MakeMelodic16(const std::array<NoteStep, 16>& s) noexcept {
			MelodicPattern p{};
			p.length = 16;
			for (size_t i = 0; i < 16; ++i) {
				p.steps[i] = s[i];
			}
			return p;
		}

		constexpr MelodicPattern MakeMelodic32(const std::array<NoteStep, 32>& s) noexcept {
			MelodicPattern p{};
			p.length = 32;
			for (size_t i = 0; i < 32; ++i) {
				p.steps[i] = s[i];
			}
			return p;
		}

		constexpr MelodicPattern MakeMelodic32Bars(const std::array<NoteStep, 16>& b0,
												   const std::array<NoteStep, 16>& b1) noexcept {
			MelodicPattern p{};
			p.length = 32;
			for (size_t i = 0; i < 16; ++i) {
				p.steps[i] = b0[i];
				p.steps[16u + i] = b1[i];
			}
			return p;
		}

		constexpr MelodicPattern MakeMelodic64Bars(const std::array<NoteStep, 16>& b0,
												   const std::array<NoteStep, 16>& b1,
												   const std::array<NoteStep, 16>& b2,
												   const std::array<NoteStep, 16>& b3) noexcept {
			MelodicPattern p{};
			p.length = 64;
			for (size_t i = 0; i < 16; ++i) {
				p.steps[i] = b0[i];
				p.steps[16u + i] = b1[i];
				p.steps[32u + i] = b2[i];
				p.steps[48u + i] = b3[i];
			}
			return p;
		}

		constexpr ChordProgression MakeProg(const std::array<int8_t, 8>& degs,
											uint8_t len,
											uint8_t barsPerChord) noexcept {
			ChordProgression cp{};
			cp.degrees = degs;
			cp.length = len;
			cp.barsPerChord = barsPerChord;
			return cp;
		}

		void InitDarkTechnoPack(GenrePack& pack) noexcept {
			pack.id = GenreId::DarkTechno;
			pack.name = "DARK TECHNO";
			pack.bpm = 132.0;
			pack.defaultKey = Key{ PitchClass::D, ScaleType::Phrygian };
			pack.breakdownTensionBars = 2;
			pack.breakdownDropBars = 6;
			pack.defaultHalfTimeFeel = false;

			// 6 Drum Grooves
			pack.drumPool[0] = MakeKit5(
				MakeDrumTrack16(kKick,      { 126, 0, 0, 0, 118, 0, 0, 0, 124, 0, 0, 0, 118, 0, 0, 0 }),
				MakeDrumTrack16(kClap,      { 0, 0, 0, 0, 112, 0, 0, 0, 0, 0, 0, 0, 116, 0, 0, 48 }),
				MakeDrumTrack16(kClosedHat, { 64, 48, 86, 54, 64, 48, 88, 54, 64, 48, 86, 54, 64, 48, 92, 62 }),
				MakeDrumTrack16(kOpenHat,   { 0, 0, 92, 0, 0, 0, 88, 0, 0, 0, 92, 0, 0, 0, 96, 0 }),
				MakeDrumTrack16(kRimshot,   { 0, 0, 0, 74, 0, 0, 78, 0, 0, 0, 0, 74, 0, 0, 84, 0 })
			);
			pack.drumPool[1] = MakeKit5(
				MakeDrumTrack16(kKick,      { 127, 0, 0, 0, 120, 0, 0, 0, 124, 0, 0, 0, 120, 0, 72, 0 }),
				MakeDrumTrack16(kClap,      { 0, 0, 0, 0, 116, 0, 0, 0, 0, 0, 0, 0, 120, 0, 0, 56 }),
				MakeDrumTrack16(kSnare,     { 0, 0, 0, 0, 90, 0, 0, 44, 0, 0, 0, 0, 96, 0, 52, 0 }),
				MakeDrumTrack16(kClosedHat, { 72, 56, 98, 60, 72, 56, 98, 60, 72, 56, 98, 60, 72, 56, 104, 68 }),
				MakeDrumTrack16(kOpenHat,   { 0, 0, 96, 0, 0, 0, 96, 0, 0, 0, 96, 0, 0, 0, 102, 0 })
			);
			pack.drumPool[2] = MakeKit5(
				MakeDrumTrack16(kKick,      { 127, 0, 0, 0, 122, 0, 0, 0, 125, 0, 0, 64, 122, 0, 0, 0 }),
				MakeDrumTrack16(kClap,      { 0, 0, 0, 0, 118, 0, 0, 0, 0, 0, 0, 0, 122, 0, 0, 62 }),
				MakeDrumTrack16(kClosedHat, { 76, 60, 102, 64, 76, 60, 102, 64, 76, 60, 102, 64, 76, 60, 106, 72 }),
				MakeDrumTrack16(kRide,      { 82, 0, 96, 0, 82, 0, 96, 0, 82, 0, 96, 0, 82, 0, 96, 0 }),
				MakeDrumTrack16(kRimshot,   { 0, 80, 0, 0, 84, 0, 0, 88, 0, 0, 82, 0, 0, 90, 0, 78 })
			);
			pack.drumPool[3] = MakeKit5(
				MakeDrumTrack16(kKick,      { 127, 0, 0, 0, 120, 0, 74, 0, 124, 0, 0, 0, 120, 0, 0, 78 }),
				MakeDrumTrack16(kClap,      { 0, 0, 0, 0, 116, 0, 0, 0, 0, 0, 0, 0, 120, 0, 54, 0 }),
				MakeDrumTrack16(kClosedHat, { 68, 52, 92, 58, 68, 52, 92, 58, 68, 52, 92, 58, 68, 52, 96, 66 }),
				MakeDrumTrack16(kOpenHat,   { 0, 0, 90, 0, 0, 0, 0, 0, 0, 0, 90, 0, 0, 0, 98, 0 }),
				MakeDrumTrack16(kRide,      { 0, 0, 74, 0, 0, 0, 82, 0, 0, 0, 74, 0, 0, 0, 86, 0 })
			);
			pack.drumPool[4] = MakeKit5(
				MakeDrumTrack16(kKick,      { 127, 0, 0, 68, 122, 0, 0, 0, 126, 0, 0, 0, 122, 0, 76, 0 }),
				MakeDrumTrack16(kSnare,     { 0, 0, 0, 0, 116, 0, 0, 0, 0, 0, 62, 0, 120, 0, 0, 64 }),
				MakeDrumTrack16(kClosedHat, { 84, 62, 98, 66, 84, 62, 98, 66, 84, 62, 98, 66, 84, 62, 102, 74 }),
				MakeDrumTrack16(kRimshot,   { 0, 76, 0, 84, 0, 0, 82, 0, 0, 78, 0, 86, 0, 80, 0, 90 }),
				MakeDrumTrack16(kOpenHat,   { 0, 0, 94, 0, 0, 0, 94, 0, 0, 0, 94, 0, 0, 0, 100, 0 })
			);
			pack.drumPool[5] = MakeKit4(
				MakeDrumTrack16(kKick,      { 127, 0, 0, 0, 120, 0, 0, 0, 124, 0, 70, 0, 120, 0, 0, 0 }),
				MakeDrumTrack16(kClap,      { 0, 0, 0, 0, 114, 0, 0, 52, 0, 0, 0, 0, 118, 0, 0, 0 }),
				MakeDrumTrack16(kRide,      { 86, 0, 100, 0, 86, 0, 100, 0, 86, 0, 100, 0, 86, 0, 104, 0 }),
				MakeDrumTrack16(kRimshot,   { 0, 0, 82, 0, 0, 78, 0, 0, 0, 84, 0, 0, 80, 0, 88, 0 })
			);

			// 6 Bass Patterns
			pack.bassPool[0] = MakeMelodic16({
				MakeStep(0, 0, 112, 1, true), Rest(), MakeStep(0, 1, 102, 1), MakeStep(0, 0, 86, 1),
				MakeStep(0, 0, 108, 1), Rest(), MakeStep(1, 0, 104, 1, true), Rest(),
				MakeStep(0, 0, 112, 1, true), Rest(), MakeStep(0, 1, 104, 1), MakeStep(0, 0, 88, 1),
				MakeStep(0, 0, 108, 1), Rest(), MakeStep(1, 0, 106, 1, true), MakeStep(4, 0, 96, 1)
			});
			pack.bassPool[1] = MakeMelodic16({
				MakeStep(0, 0, 116, 1, true), Rest(), Rest(), MakeStep(0, 1, 108, 1, true),
				Rest(), MakeStep(1, 0, 98, 1), MakeStep(0, 0, 112, 1), MakeStep(4, 0, 96, 1),
				Rest(), MakeStep(0, 1, 110, 1, true), Rest(), MakeStep(1, 0, 102, 1),
				MakeStep(0, 0, 114, 1), Rest(), MakeStep(0, 1, 108, 1, true), MakeStep(6, 0, 98, 1)
			});
			pack.bassPool[2] = MakeMelodic32({
				MakeStep(0, 0, 116, 1, true), Rest(), MakeStep(0, 1, 112, 1), Rest(),
				MakeStep(0, 0, 110, 1), MakeStep(1, 0, 96, 1), MakeStep(0, 1, 110, 1, true), Rest(),
				MakeStep(0, 0, 116, 1, true), Rest(), MakeStep(0, 1, 112, 1), Rest(),
				MakeStep(0, 0, 108, 1), MakeStep(4, 0, 98, 1), MakeStep(0, 1, 112, 1), MakeStep(1, 0, 104, 1, true),
				MakeStep(0, 0, 116, 1, true), Rest(), MakeStep(0, 1, 112, 1), Rest(),
				MakeStep(0, 0, 110, 1), MakeStep(6, 0, 96, 1), MakeStep(0, 1, 114, 1, true), Rest(),
				MakeStep(0, 0, 116, 1), Rest(), MakeStep(1, 0, 106, 1), MakeStep(0, 0, 92, 1),
				MakeStep(4, 0, 108, 1), MakeStep(1, 0, 102, 1), MakeStep(0, 1, 116, 1, true), MakeStep(4, 0, 98, 1)
			});
			pack.bassPool[3] = MakeMelodic16({
				MakeStep(0, 0, 118, 1, true), MakeStep(0, 0, 92, 1), MakeStep(1, 0, 112, 1, true), MakeStep(0, 1, 108, 1),
				Rest(), MakeStep(0, 0, 106, 1), MakeStep(4, 0, 112, 1, true), MakeStep(1, 0, 96, 1),
				MakeStep(0, 0, 118, 1, true), MakeStep(0, 0, 94, 1), MakeStep(0, 1, 114, 1, true), MakeStep(6, 0, 102, 1),
				Rest(), MakeStep(1, 0, 110, 1), MakeStep(4, 0, 108, 1), MakeStep(0, 1, 116, 1, true)
			});
			pack.bassPool[4] = MakeMelodic16({
				MakeStep(0, 0, 116, 2, true), Rest(), MakeStep(0, 1, 106, 1), Rest(),
				MakeStep(0, 0, 112, 1), MakeStep(1, 0, 104, 1, true), MakeStep(0, 0, 108, 1), Rest(),
				MakeStep(0, 0, 116, 2, true), Rest(), MakeStep(4, 0, 110, 1, true), Rest(),
				MakeStep(1, 0, 108, 1), MakeStep(0, 0, 102, 1), MakeStep(6, 0, 112, 1, true), Rest()
			});
			pack.bassPool[5] = MakeMelodic16({
				MakeStep(0, 0, 118, 1, true), MakeStep(0, 0, 94, 1), MakeStep(0, 1, 110, 1), MakeStep(1, 0, 100, 1),
				MakeStep(0, 0, 114, 1), Rest(), MakeStep(4, 0, 108, 1, true), MakeStep(0, 1, 104, 1),
				MakeStep(0, 0, 118, 1, true), MakeStep(0, 0, 96, 1), MakeStep(1, 0, 112, 1, true), Rest(),
				MakeStep(0, 0, 114, 1), MakeStep(6, 0, 102, 1), MakeStep(4, 0, 108, 1), MakeStep(1, 0, 112, 1, true)
			});

			// 6 4-Bar Call-and-Response Storytelling Lead Phrases (64 steps)
			pack.leadPool[0] = MakeMelodic64Bars(
				{ MakeStep(0, 0, 90, 2, true), Rest(), Rest(), MakeStep(1, 0, 94, 1, true), Rest(), Rest(), MakeStep(4, 0, 90, 2), Rest(), MakeStep(0, 1, 92, 2), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ Rest(), Rest(), MakeStep(1, 0, 86, 2), Rest(), MakeStep(4, 0, 88, 2), Rest(), MakeStep(0, 0, 86, 3), Rest(), Rest(), Rest(), Rest(), Rest(), MakeStep(6, 0, 84, 2), Rest(), Rest(), Rest() },
				{ MakeStep(0, 1, 96, 2, true), Rest(), Rest(), MakeStep(1, 1, 98, 2, true), Rest(), Rest(), MakeStep(4, 1, 96, 2, true), Rest(), MakeStep(1, 1, 92, 2), Rest(), MakeStep(0, 1, 90, 2), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ MakeStep(4, 0, 90, 2), Rest(), MakeStep(1, 0, 92, 2, true), Rest(), MakeStep(0, 0, 94, 3, true), Rest(), Rest(), Rest(), Rest(), Rest(), MakeStep(6, 0, 86, 2), Rest(), MakeStep(1, 0, 90, 2), Rest(), Rest(), Rest() }
			);
			pack.leadPool[1] = MakeMelodic64Bars(
				{ MakeStep(0, 0, 92, 1), MakeStep(1, 0, 84, 1), Rest(), MakeStep(4, 0, 96, 2, true), Rest(), Rest(), MakeStep(0, 1, 94, 2), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ Rest(), MakeStep(4, 0, 88, 1), MakeStep(1, 0, 86, 1), Rest(), MakeStep(0, 0, 90, 3), Rest(), Rest(), Rest(), MakeStep(6, 0, 84, 2), Rest(), MakeStep(4, 0, 88, 2), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ MakeStep(0, 1, 98, 2, true), Rest(), MakeStep(1, 1, 94, 1), MakeStep(4, 1, 100, 2, true), Rest(), Rest(), MakeStep(3, 1, 94, 2), Rest(), MakeStep(1, 1, 92, 2), Rest(), MakeStep(0, 1, 94, 2), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ MakeStep(6, 0, 90, 2), Rest(), MakeStep(4, 0, 92, 2), Rest(), MakeStep(1, 0, 94, 2, true), Rest(), Rest(), MakeStep(0, 0, 96, 4, true), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() }
			);
			pack.leadPool[2] = MakeMelodic64Bars(
				{ MakeStep(0, 1, 96, 1, true), MakeStep(1, 0, 84, 1), MakeStep(4, 0, 92, 2), Rest(), MakeStep(0, 1, 94, 2), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ Rest(), Rest(), MakeStep(6, 0, 88, 2), Rest(), MakeStep(4, 0, 92, 2, true), Rest(), MakeStep(1, 0, 86, 2), Rest(), MakeStep(0, 0, 90, 3), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ MakeStep(0, 1, 98, 1, true), MakeStep(1, 1, 92, 1), MakeStep(4, 1, 98, 2, true), Rest(), MakeStep(6, 1, 96, 2), Rest(), MakeStep(4, 1, 94, 2), Rest(), Rest(), MakeStep(1, 1, 92, 2), Rest(), MakeStep(0, 1, 94, 2), Rest(), Rest(), Rest(), Rest() },
				{ MakeStep(4, 0, 94, 2, true), Rest(), MakeStep(1, 0, 90, 2), Rest(), MakeStep(6, 0, 88, 2), Rest(), MakeStep(1, 0, 92, 2, true), Rest(), MakeStep(0, 0, 96, 4), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() }
			);
			pack.leadPool[3] = MakeMelodic64Bars(
				{ MakeStep(0, 1, 94, 2, true), Rest(), MakeStep(4, 0, 88, 2), Rest(), MakeStep(1, 0, 92, 2, true), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ Rest(), Rest(), MakeStep(0, 1, 92, 2), Rest(), MakeStep(6, 0, 86, 2), Rest(), MakeStep(4, 0, 90, 3), Rest(), Rest(), Rest(), Rest(), Rest(), MakeStep(1, 0, 86, 2), Rest(), Rest(), Rest() },
				{ MakeStep(1, 1, 98, 2, true), Rest(), MakeStep(0, 1, 94, 2), Rest(), MakeStep(4, 1, 100, 2, true), Rest(), MakeStep(3, 1, 92, 2), Rest(), MakeStep(1, 1, 94, 2), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ MakeStep(3, 0, 92, 2), Rest(), MakeStep(1, 0, 94, 2, true), Rest(), MakeStep(0, 0, 96, 3, true), Rest(), Rest(), Rest(), Rest(), Rest(), MakeStep(4, 0, 90, 2), Rest(), MakeStep(1, 0, 88, 2), Rest(), Rest(), Rest() }
			);
			pack.leadPool[4] = MakeMelodic64Bars(
				{ MakeStep(4, 0, 92, 2, true), Rest(), Rest(), MakeStep(5, 0, 90, 1), MakeStep(4, 0, 88, 2), Rest(), MakeStep(1, 0, 92, 2), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ Rest(), Rest(), MakeStep(0, 0, 90, 2), Rest(), MakeStep(1, 0, 94, 2, true), Rest(), MakeStep(0, 0, 88, 3), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ MakeStep(4, 1, 98, 2, true), Rest(), MakeStep(5, 1, 96, 1), MakeStep(4, 1, 92, 1), MakeStep(1, 1, 98, 2, true), Rest(), MakeStep(0, 1, 94, 2), Rest(), Rest(), Rest(), MakeStep(6, 0, 90, 2), Rest(), MakeStep(4, 0, 92, 2), Rest(), Rest(), Rest() },
				{ MakeStep(1, 0, 94, 2, true), Rest(), MakeStep(4, 0, 90, 2), Rest(), MakeStep(6, 0, 88, 2), Rest(), MakeStep(0, 0, 96, 4, true), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() }
			);
			pack.leadPool[5] = MakeMelodic64Bars(
				{ MakeStep(0, 0, 90, 2), Rest(), MakeStep(3, 0, 94, 2, true), Rest(), MakeStep(4, 0, 96, 2), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ Rest(), Rest(), MakeStep(3, 0, 90, 2), Rest(), MakeStep(1, 0, 92, 2, true), Rest(), MakeStep(0, 0, 90, 3), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ MakeStep(0, 1, 96, 2, true), Rest(), MakeStep(3, 1, 98, 2), Rest(), MakeStep(4, 1, 102, 2, true), Rest(), MakeStep(5, 1, 98, 2), Rest(), MakeStep(4, 1, 94, 2), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ MakeStep(3, 1, 94, 2), Rest(), MakeStep(1, 1, 96, 2, true), Rest(), MakeStep(0, 1, 98, 3, true), Rest(), Rest(), Rest(), Rest(), Rest(), MakeStep(6, 0, 90, 2), Rest(), MakeStep(1, 0, 92, 2), Rest(), Rest(), Rest() }
			);

			// 6 Progressions
			pack.progPool[0] = MakeProg({ 0, 1, 0, 6, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[1] = MakeProg({ 0, 5, 6, 0, 0, 0, 0, 0 }, 3, 2);
			pack.progPool[2] = MakeProg({ 0, 3, 4, 5, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[3] = MakeProg({ 0, 6, 5, 1, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[4] = MakeProg({ 0, 1, 3, 4, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[5] = MakeProg({ 0, 4, 1, 6, 0, 0, 0, 0 }, 4, 2);

			// Sections 0..2 mirror pools 0..2
			for (size_t i = 0; i < 3; ++i) {
				SectionArrangement& s = pack.sections[i];
				s.drums = pack.drumPool[i];
				s.bass = pack.bassPool[i];
				s.lead = pack.leadPool[i];
				s.progression = pack.progPool[i];
				s.halfTimeFeel = false;
				s.drumFillMode = 0;
				s.filterOpenness = (i == 0) ? 0.48f : ((i == 1) ? 0.66f : 0.78f);
			}

			// Section 3: BreakdownTension - NO KICK
			{
				SectionArrangement& s = pack.sections[static_cast<size_t>(SongSection::BreakdownTension)];
				s.drums = MakeKit2(
					MakeDrumTrack16(kClosedHat, { 62, 0, 0, 0, 70, 0, 0, 0, 78, 0, 84, 0, 90, 94, 102, 110 }),
					MakeDrumTrack16(kRimshot,   { 82, 0, 0, 0, 0, 0, 74, 0, 86, 0, 0, 0, 94, 0, 100, 0 })
				);
				s.bass = MakeMelodic16({
					MakeStep(0, 0, 86, 2), Rest(), Rest(), Rest(),
					Rest(), Rest(), MakeStep(1, 0, 78, 1), Rest(),
					MakeStep(0, 0, 84, 2), Rest(), Rest(), Rest(),
					MakeStep(1, 0, 82, 1), Rest(), MakeStep(4, 0, 88, 1), Rest()
				});
				s.lead = MakeMelodic16({
					MakeStep(0, 0, 84, 2), Rest(), MakeStep(1, 0, 78, 1), Rest(),
					MakeStep(4, 0, 86, 2), Rest(), MakeStep(0, 1, 90, 1), Rest(),
					MakeStep(1, 0, 84, 1), Rest(), MakeStep(4, 0, 88, 1), Rest(),
					MakeStep(0, 1, 94, 1, true), Rest(), MakeStep(1, 1, 98, 1, true), Rest()
				});
				s.progression = MakeProg({ 0, 1, 0, 0, 0, 0, 0, 0 }, 2, 1);
				s.halfTimeFeel = false;
				s.drumFillMode = 1;
				s.filterOpenness = 0.24f;
			}

			// Section 4: BreakdownDrop
			{
				SectionArrangement& s = pack.sections[static_cast<size_t>(SongSection::BreakdownDrop)];
				s.drums = MakeKit5(
					MakeDrumTrack16(kKick,      { 127, 0, 0, 0, 127, 0, 0, 0, 127, 0, 0, 0, 127, 0, 0, 0 }),
					MakeDrumTrack16(kClap,      { 0, 0, 0, 0, 122, 0, 0, 0, 0, 0, 0, 0, 125, 0, 0, 76 }),
					MakeDrumTrack16(kClosedHat, { 88, 72, 108, 76, 88, 72, 108, 76, 88, 72, 108, 76, 88, 72, 112, 84 }),
					MakeDrumTrack16(kOpenHat,   { 0, 0, 106, 0, 0, 0, 106, 0, 0, 0, 106, 0, 0, 0, 112, 0 }),
					MakeDrumTrack16(kRimshot,   { 0, 0, 0, 92, 0, 0, 0, 96, 0, 0, 0, 94, 0, 90, 0, 104 })
				);
				s.bass = MakeMelodic16({
					MakeStep(0, 0, 124, 1, true), MakeStep(0, 0, 96, 1), MakeStep(0, 1, 120, 1, true), MakeStep(1, 0, 106, 1),
					MakeStep(0, 0, 120, 1), MakeStep(0, 0, 98, 1), MakeStep(0, 1, 122, 1, true), MakeStep(4, 0, 110, 1),
					MakeStep(0, 0, 124, 1, true), MakeStep(1, 0, 104, 1), MakeStep(0, 1, 120, 1, true), MakeStep(0, 0, 98, 1),
					MakeStep(0, 0, 122, 1), MakeStep(1, 0, 114, 1, true), MakeStep(0, 1, 124, 1, true), MakeStep(4, 0, 112, 1)
				});
				s.lead = MakeMelodic16({
					MakeStep(0, 1, 108, 1, true), MakeStep(1, 0, 94, 1), MakeStep(0, 1, 104, 1), MakeStep(4, 0, 98, 1),
					MakeStep(0, 1, 110, 1, true), MakeStep(6, 0, 96, 1), MakeStep(4, 0, 104, 1), MakeStep(1, 0, 96, 1),
					MakeStep(0, 1, 108, 1, true), MakeStep(1, 0, 96, 1), MakeStep(0, 1, 106, 1), MakeStep(4, 0, 100, 1),
					MakeStep(1, 1, 114, 1, true), MakeStep(0, 1, 104, 1), MakeStep(4, 0, 102, 1), MakeStep(6, 0, 98, 1)
				});
				s.progression = MakeProg({ 0, 1, 6, 0, 0, 0, 0, 0 }, 4, 2);
				s.halfTimeFeel = false;
				s.drumFillMode = 0;
				s.filterOpenness = 0.96f;
			}

			// 4 Arp Motifs
			pack.arpMotifs[0] = MakeMelodic16({
				MakeStep(0, 0, 102, 1, true), MakeStep(1, 0, 92, 1), MakeStep(4, 0, 98, 1), MakeStep(0, 1, 104, 1, true),
				MakeStep(1, 0, 90, 1), MakeStep(4, 0, 96, 1), MakeStep(0, 0, 100, 1), MakeStep(1, 0, 92, 1),
				MakeStep(4, 0, 98, 1), MakeStep(0, 1, 106, 1, true), MakeStep(4, 0, 94, 1), MakeStep(1, 0, 90, 1),
				MakeStep(0, 0, 102, 1), MakeStep(6, 0, 94, 1), MakeStep(4, 0, 98, 1), MakeStep(1, 0, 96, 1)
			});
			pack.arpMotifs[1] = MakeMelodic16({
				MakeStep(0, 0, 104, 1, true), Rest(), MakeStep(0, 1, 108, 1, true), Rest(),
				MakeStep(1, 0, 96, 1), Rest(), MakeStep(1, 1, 102, 1), Rest(),
				MakeStep(4, 0, 100, 1), Rest(), MakeStep(4, 1, 106, 1, true), Rest(),
				MakeStep(6, 0, 98, 1), MakeStep(4, 0, 94, 1), MakeStep(1, 0, 98, 1), Rest()
			});
			pack.arpMotifs[2] = MakeMelodic16({
				MakeStep(0, 0, 98, 1), MakeStep(1, 0, 104, 1, true), MakeStep(2, 0, 92, 1), MakeStep(1, 0, 96, 1),
				MakeStep(0, 0, 98, 1), MakeStep(4, 0, 104, 1, true), MakeStep(5, 0, 94, 1), MakeStep(4, 0, 96, 1),
				MakeStep(0, 1, 106, 1, true), MakeStep(6, 0, 96, 1), MakeStep(4, 0, 98, 1), MakeStep(1, 0, 100, 1),
				MakeStep(0, 0, 98, 1), MakeStep(1, 0, 102, 1), MakeStep(4, 0, 96, 1), MakeStep(0, 1, 108, 1, true)
			});
			pack.arpMotifs[3] = MakeMelodic16({
				MakeStep(4, 1, 100, 1), MakeStep(0, 1, 94, 1), MakeStep(1, 1, 104, 1, true), MakeStep(0, 1, 92, 1),
				MakeStep(6, 0, 96, 1), MakeStep(4, 0, 90, 1), MakeStep(1, 0, 98, 1), MakeStep(0, 0, 92, 1),
				MakeStep(4, 1, 102, 1), MakeStep(1, 1, 96, 1), MakeStep(0, 1, 106, 1, true), MakeStep(4, 0, 94, 1),
				MakeStep(1, 0, 98, 1), MakeStep(4, 0, 100, 1), MakeStep(0, 1, 104, 1), MakeStep(1, 1, 108, 1, true)
			});

			// 3 1-Bar Fills
			pack.fills[0].drums = MakeKit4(
				MakeDrumTrack16(kKick,    { 126, 0, 0, 0, 120, 0, 0, 0, 124, 0, 0, 0, 0, 0, 0, 0 }),
				MakeDrumTrack16(kRimshot, { 0, 0, 0, 0, 0, 0, 0, 0, 92, 0, 96, 0, 0, 0, 0, 0 }),
				MakeDrumTrack16(kSnare,   { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 98, 104, 112, 122 }),
				MakeDrumTrack16(kClap,    { 0, 0, 0, 0, 114, 0, 0, 0, 0, 0, 0, 0, 0, 0, 116, 124 })
			);
			pack.fills[0].riff = MakeMelodic16({
				MakeStep(0, 0, 116, 1, true), Rest(), MakeStep(0, 1, 110, 1), Rest(),
				MakeStep(0, 0, 112, 1), Rest(), MakeStep(1, 0, 106, 1), Rest(),
				MakeStep(0, 0, 114, 1), MakeStep(1, 0, 108, 1), MakeStep(4, 0, 114, 1, true), MakeStep(6, 0, 112, 1),
				MakeStep(0, 1, 118, 1, true), MakeStep(1, 1, 116, 1), MakeStep(4, 1, 120, 1, true), MakeStep(0, 2, 124, 1, true)
			});
			pack.fills[1].drums = MakeKit4(
				MakeDrumTrack16(kKick,    { 126, 0, 0, 0, 120, 0, 0, 0, 122, 0, 112, 0, 118, 0, 124, 126 }),
				MakeDrumTrack16(kClap,    { 0, 0, 0, 0, 116, 0, 0, 0, 0, 0, 0, 0, 118, 110, 120, 124 }),
				MakeDrumTrack16(kOpenHat, { 0, 0, 94, 0, 0, 0, 94, 0, 0, 0, 0, 98, 0, 0, 108, 0 }),
				MakeDrumTrack16(kCrash,   { 106, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 })
			);
			pack.fills[1].riff = MakeMelodic16({
				MakeStep(0, 0, 118, 1, true), Rest(), MakeStep(1, 0, 108, 1), Rest(),
				MakeStep(0, 1, 114, 1), Rest(), MakeStep(4, 0, 106, 1), Rest(),
				MakeStep(0, 0, 116, 1), MakeStep(0, 1, 116, 1), MakeStep(1, 0, 112, 1), MakeStep(1, 1, 112, 1),
				MakeStep(4, 0, 118, 1, true), MakeStep(4, 1, 118, 1), MakeStep(6, 0, 120, 1), MakeStep(0, 1, 124, 1, true)
			});
			pack.fills[2].drums = MakeKit4(
				MakeDrumTrack16(kKick,      { 126, 0, 0, 88, 120, 0, 0, 88, 0, 0, 0, 0, 124, 0, 126, 0 }),
				MakeDrumTrack16(kRimshot,   { 0, 82, 0, 0, 0, 86, 0, 0, 94, 98, 104, 110, 0, 0, 0, 0 }),
				MakeDrumTrack16(kSnare,     { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 112, 118, 122, 126 }),
				MakeDrumTrack16(kClosedHat, { 72, 0, 88, 0, 72, 0, 88, 0, 92, 96, 100, 104, 0, 0, 0, 0 })
			);
			pack.fills[2].riff = MakeMelodic16({
				MakeStep(0, 0, 116, 1, true), MakeStep(1, 0, 106, 1), Rest(), MakeStep(0, 1, 114, 1),
				MakeStep(4, 0, 110, 1), Rest(), MakeStep(6, 0, 108, 1), MakeStep(1, 0, 104, 1),
				MakeStep(0, 0, 118, 1, true), MakeStep(4, 0, 112, 1), MakeStep(0, 1, 118, 1), MakeStep(1, 1, 116, 1),
				MakeStep(4, 1, 120, 1, true), MakeStep(6, 1, 118, 1), MakeStep(1, 1, 122, 1), MakeStep(0, 2, 125, 1, true)
			});

			// 3 1-Bar Bass Spotlight Fills (acid 303 slide/accent runs)
			pack.bassFills[0] = MakeMelodic16({
				MakeStep(0, 0, 122, 1, true), MakeStep(0, 1, 116, 1), MakeStep(1, 0, 114, 1), MakeStep(0, 0, 104, 1),
				MakeStep(4, 0, 120, 1, true), MakeStep(0, 1, 118, 1), MakeStep(1, 1, 122, 1, true), Rest(),
				MakeStep(0, 0, 120, 1), MakeStep(1, 0, 114, 1), MakeStep(4, 0, 122, 1, true), MakeStep(6, 0, 118, 1),
				MakeStep(0, 1, 124, 1, true), MakeStep(1, 1, 122, 1), MakeStep(4, 1, 125, 1, true), MakeStep(0, 2, 126, 1, true)
			});
			pack.bassFills[1] = MakeMelodic16({
				MakeStep(0, 0, 124, 1, true), Rest(), MakeStep(1, 0, 116, 1, true), MakeStep(0, 1, 118, 1),
				MakeStep(4, 0, 120, 1), MakeStep(6, 0, 114, 1), MakeStep(0, 1, 122, 1, true), Rest(),
				MakeStep(1, 1, 122, 1, true), MakeStep(0, 1, 114, 1), MakeStep(6, 0, 118, 1), MakeStep(4, 0, 120, 1, true),
				MakeStep(3, 0, 116, 1), MakeStep(1, 0, 120, 1, true), MakeStep(0, 0, 124, 1, true), MakeStep(0, 1, 126, 1, true)
			});
			pack.bassFills[2] = MakeMelodic16({
				MakeStep(0, 0, 122, 2, true), Rest(), MakeStep(0, 1, 118, 1), MakeStep(1, 1, 120, 1, true),
				MakeStep(4, 0, 118, 1), MakeStep(4, 1, 122, 1, true), MakeStep(1, 0, 114, 1), MakeStep(0, 0, 112, 1),
				MakeStep(0, 0, 120, 1, true), MakeStep(1, 0, 116, 1), MakeStep(3, 0, 118, 1), MakeStep(4, 0, 122, 1, true),
				MakeStep(6, 0, 120, 1), MakeStep(0, 1, 124, 1, true), MakeStep(1, 1, 125, 1, true), MakeStep(4, 1, 127, 1, true)
			});

			// 3 1-Bar Lead Spotlight Fills (hypnotic warehouse Phrygian climbs)
			pack.leadFills[0] = MakeMelodic16({
				MakeStep(0, 1, 116, 1, true), MakeStep(1, 1, 110, 1), MakeStep(4, 1, 118, 1, true), Rest(),
				MakeStep(1, 1, 112, 1), MakeStep(4, 1, 116, 1), MakeStep(6, 1, 120, 1, true), MakeStep(0, 2, 122, 1),
				MakeStep(1, 2, 124, 1, true), MakeStep(0, 2, 116, 1), MakeStep(6, 1, 114, 1), MakeStep(4, 1, 118, 1, true),
				MakeStep(1, 1, 120, 1), MakeStep(4, 1, 122, 1), MakeStep(6, 1, 124, 1), MakeStep(0, 2, 126, 1, true)
			});
			pack.leadFills[1] = MakeMelodic16({
				MakeStep(4, 1, 118, 1, true), MakeStep(5, 1, 114, 1), MakeStep(4, 1, 112, 1), MakeStep(1, 1, 118, 1, true),
				MakeStep(0, 1, 114, 1), Rest(), MakeStep(1, 1, 116, 1), MakeStep(4, 1, 120, 1, true),
				MakeStep(0, 2, 122, 1, true), MakeStep(1, 2, 124, 1, true), MakeStep(4, 2, 125, 1, true), MakeStep(1, 2, 118, 1),
				MakeStep(0, 2, 122, 1), MakeStep(6, 1, 118, 1), MakeStep(1, 1, 122, 1, true), MakeStep(0, 2, 126, 2, true)
			});
			pack.leadFills[2] = MakeMelodic16({
				MakeStep(0, 0, 112, 1, true), MakeStep(1, 0, 110, 1), MakeStep(4, 0, 114, 1), MakeStep(0, 1, 118, 1, true),
				MakeStep(1, 1, 116, 1), MakeStep(4, 1, 120, 1, true), MakeStep(6, 1, 118, 1), MakeStep(0, 2, 122, 1),
				MakeStep(1, 2, 124, 1, true), MakeStep(4, 2, 126, 1, true), MakeStep(1, 2, 120, 1), MakeStep(0, 2, 118, 1),
				MakeStep(6, 1, 118, 1), MakeStep(4, 1, 122, 1, true), MakeStep(1, 2, 124, 1), MakeStep(0, 2, 126, 1, true)
			});

			// 3 Breakdowns
			pack.breakdowns[0].tension = pack.sections[static_cast<size_t>(SongSection::BreakdownTension)];
			pack.breakdowns[0].drop = pack.sections[static_cast<size_t>(SongSection::BreakdownDrop)];
			pack.breakdowns[0].orchestralFocus = false;
			pack.breakdowns[0].doubleBassDrop = false;

			pack.breakdowns[1].tension = pack.breakdowns[0].tension;
			pack.breakdowns[1].tension.drums = MakeKit3(
				MakeDrumTrack16(kClap,    { 0, 0, 0, 0, 0, 0, 0, 0, 112, 0, 0, 0, 0, 0, 96, 108 }),
				MakeDrumTrack16(kRimshot, { 88, 0, 0, 76, 0, 0, 84, 0, 0, 0, 90, 0, 98, 0, 106, 0 }),
				MakeDrumTrack16(kOpenHat, { 0, 0, 80, 0, 0, 0, 0, 0, 0, 0, 88, 0, 0, 0, 100, 0 })
			);
			pack.breakdowns[1].tension.bass = pack.bassPool[3];
			pack.breakdowns[1].tension.halfTimeFeel = true;
			pack.breakdowns[1].tension.filterOpenness = 0.30f;
			pack.breakdowns[1].drop = pack.breakdowns[0].drop;
			pack.breakdowns[1].drop.drums = MakeKit5(
				MakeDrumTrack16(kKick,      { 127, 0, 0, 0, 127, 0, 0, 76, 127, 0, 0, 0, 127, 0, 82, 0 }),
				MakeDrumTrack16(kSnare,     { 0, 0, 0, 0, 122, 0, 0, 0, 0, 0, 0, 0, 125, 0, 92, 108 }),
				MakeDrumTrack16(kClosedHat, { 90, 76, 108, 80, 90, 76, 108, 80, 90, 76, 108, 80, 90, 76, 112, 86 }),
				MakeDrumTrack16(kRide,      { 88, 0, 104, 0, 88, 0, 104, 0, 88, 0, 104, 0, 88, 0, 108, 0 }),
				MakeDrumTrack16(kCrash,     { 114, 0, 0, 0, 0, 0, 0, 0, 106, 0, 0, 0, 0, 0, 0, 0 })
			);
			pack.breakdowns[1].drop.bass = pack.bassPool[2];
			pack.breakdowns[1].drop.progression = pack.progPool[3];

			pack.breakdowns[2].tension = pack.breakdowns[0].tension;
			pack.breakdowns[2].tension.drums = MakeKit2(
				MakeDrumTrack16(kSnare,     { 0, 0, 0, 0, 0, 0, 0, 0, 76, 0, 0, 0, 88, 94, 102, 114 }),
				MakeDrumTrack16(kClosedHat, { 72, 0, 76, 0, 80, 0, 84, 0, 88, 92, 96, 100, 104, 108, 112, 118 })
			);
			pack.breakdowns[2].tension.lead = pack.leadPool[3];
			pack.breakdowns[2].tension.filterOpenness = 0.20f;
			pack.breakdowns[2].drop = pack.breakdowns[0].drop;
			pack.breakdowns[2].drop.drums = MakeKit5(
				MakeDrumTrack16(kKick,    { 127, 0, 0, 84, 126, 0, 0, 0, 127, 0, 0, 84, 126, 0, 96, 0 }),
				MakeDrumTrack16(kClap,    { 0, 0, 0, 0, 124, 0, 0, 0, 0, 0, 0, 0, 126, 0, 0, 92 }),
				MakeDrumTrack16(kOpenHat, { 0, 0, 108, 0, 0, 0, 108, 0, 0, 0, 108, 0, 0, 0, 114, 0 }),
				MakeDrumTrack16(kRimshot, { 0, 94, 0, 98, 0, 94, 0, 98, 0, 94, 0, 98, 0, 96, 0, 108 }),
				MakeDrumTrack16(kCrash,   { 118, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 })
			);
			pack.breakdowns[2].drop.lead = pack.leadPool[2];
			pack.breakdowns[2].drop.progression = pack.progPool[4];
			pack.breakdowns[2].doubleBassDrop = true;

			// 3 Signature Breaks (2 bars = 32 steps)
			pack.signatureBreaks[0].name = "ACID SCREAM";
			pack.signatureBreaks[0].filterSweepStart = 0.20f;
			pack.signatureBreaks[0].filterSweepEnd = 1.0f;
			pack.signatureBreaks[0].drums = MakeKit5(
				MakeDrumTrack32(kKick,      { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
											{ 127, 0, 0, 0, 124, 0, 0, 0, 126, 0, 0, 0, 124, 0, 86, 0 }),
				MakeDrumTrack32(kClap,      { 0, 0, 0, 0, 0, 0, 0, 0, 96, 0, 102, 0, 108, 112, 118, 124 },
											{ 0, 0, 0, 0, 122, 0, 0, 0, 0, 0, 0, 0, 124, 0, 0, 76 }),
				MakeDrumTrack32(kClosedHat, { 68, 0, 76, 0, 82, 0, 88, 0, 94, 98, 102, 106, 110, 114, 118, 122 },
											{ 84, 68, 106, 74, 84, 68, 106, 74, 84, 68, 106, 74, 84, 68, 110, 82 }),
				MakeDrumTrack32(kRimshot,   { 84, 0, 0, 78, 0, 0, 84, 0, 92, 0, 96, 0, 102, 0, 108, 0 },
											{ 0, 0, 0, 88, 0, 0, 92, 0, 0, 0, 0, 90, 0, 0, 96, 0 }),
				MakeDrumTrack32(kCrash,     { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
											{ 120, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 })
			);
			pack.signatureBreaks[0].riff = MakeMelodic32Bars(
				{ MakeStep(0, 0, 100, 1, true), MakeStep(1, 0, 94, 1), MakeStep(0, 1, 104, 1, true), Rest(),
				  MakeStep(1, 0, 98, 1), MakeStep(4, 0, 106, 1, true), MakeStep(0, 1, 108, 1), MakeStep(1, 1, 110, 1, true),
				  MakeStep(0, 1, 112, 1, true), MakeStep(1, 1, 114, 1), MakeStep(4, 1, 118, 1, true), MakeStep(5, 1, 116, 1),
				  MakeStep(4, 1, 120, 1, true), MakeStep(6, 1, 122, 1), MakeStep(0, 2, 124, 1, true), MakeStep(1, 2, 126, 1, true) },
				{ MakeStep(0, 0, 126, 1, true), Rest(), MakeStep(0, 1, 118, 1, true), MakeStep(1, 0, 108, 1),
				  MakeStep(0, 0, 120, 1), Rest(), MakeStep(4, 0, 116, 1, true), Rest(),
				  MakeStep(0, 0, 124, 1, true), Rest(), MakeStep(0, 1, 120, 1, true), MakeStep(1, 0, 110, 1),
				  MakeStep(4, 0, 116, 1), MakeStep(1, 0, 114, 1, true), MakeStep(0, 1, 122, 1, true), MakeStep(6, 0, 112, 1) }
			);
			pack.signatureBreaks[0].lead = MakeMelodic32Bars(
				{ MakeStep(0, 1, 90, 2), Rest(), MakeStep(1, 1, 94, 2, true), Rest(),
				  MakeStep(4, 1, 98, 2), Rest(), MakeStep(5, 1, 102, 2, true), Rest(),
				  MakeStep(6, 1, 106, 2, true), Rest(), MakeStep(0, 2, 112, 2, true), Rest(),
				  MakeStep(1, 2, 116, 4, true), Rest(), Rest(), Rest() },
				{ MakeStep(0, 1, 114, 2, true), Rest(), Rest(), MakeStep(1, 0, 98, 1),
				  MakeStep(4, 0, 104, 2, true), Rest(), Rest(), Rest(),
				  MakeStep(0, 1, 108, 2, true), Rest(), MakeStep(1, 0, 96, 1), Rest(),
				  MakeStep(4, 0, 100, 2), Rest(), MakeStep(6, 0, 98, 2), Rest() }
			);

			pack.signatureBreaks[1].name = "INDUSTRIAL BREAK";
			pack.signatureBreaks[1].filterSweepStart = 0.50f;
			pack.signatureBreaks[1].filterSweepEnd = 0.92f;
			pack.signatureBreaks[1].drums = MakeKit5(
				MakeDrumTrack32(kKick,      { 126, 0, 0, 98, 0, 0, 114, 0, 0, 0, 120, 0, 124, 0, 0, 104 },
											{ 127, 0, 0, 0, 122, 0, 0, 96, 126, 0, 0, 98, 124, 0, 122, 0 }),
				MakeDrumTrack32(kRimshot,   { 0, 96, 0, 0, 104, 0, 0, 98, 0, 102, 0, 0, 108, 0, 112, 0 },
											{ 0, 94, 0, 102, 0, 96, 0, 0, 104, 0, 108, 0, 114, 118, 0, 116 }),
				MakeDrumTrack32(kClap,      { 0, 0, 0, 0, 118, 0, 0, 0, 0, 0, 0, 0, 122, 0, 0, 82 },
											{ 0, 0, 0, 0, 120, 0, 0, 0, 0, 0, 0, 0, 124, 114, 120, 126 }),
				MakeDrumTrack32(kClosedHat, { 84, 70, 102, 74, 84, 70, 102, 74, 84, 70, 102, 74, 84, 70, 108, 82 },
											{ 88, 74, 106, 78, 88, 74, 106, 78, 88, 74, 106, 78, 92, 80, 112, 88 }),
				MakeDrumTrack32(kCrash,     { 112, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
											{ 116, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 })
			);
			pack.signatureBreaks[1].riff = MakeMelodic32Bars(
				{ MakeStep(0, 0, 120, 1, true), Rest(), Rest(), MakeStep(1, 0, 112, 1, true),
				  Rest(), Rest(), MakeStep(0, 1, 116, 1, true), Rest(),
				  MakeStep(4, 0, 114, 1), Rest(), MakeStep(1, 0, 112, 1, true), Rest(),
				  MakeStep(0, 0, 118, 1, true), Rest(), MakeStep(6, 0, 112, 1), MakeStep(1, 0, 114, 1) },
				{ MakeStep(0, 0, 122, 1, true), MakeStep(0, 0, 98, 1), MakeStep(0, 1, 118, 1, true), Rest(),
				  MakeStep(1, 0, 114, 1, true), Rest(), MakeStep(4, 0, 116, 1), MakeStep(0, 0, 104, 1),
				  MakeStep(0, 0, 122, 1, true), Rest(), MakeStep(0, 1, 118, 1, true), MakeStep(1, 0, 112, 1),
				  MakeStep(4, 0, 118, 1, true), MakeStep(6, 0, 116, 1), MakeStep(0, 1, 122, 1, true), MakeStep(1, 1, 120, 1) }
			);
			pack.signatureBreaks[1].lead = MakeMelodic32Bars(
				{ MakeStep(0, 1, 98, 1, true), Rest(), Rest(), MakeStep(4, 0, 94, 1),
				  Rest(), Rest(), MakeStep(1, 1, 100, 1, true), Rest(),
				  Rest(), MakeStep(0, 1, 96, 1), Rest(), Rest(),
				  MakeStep(6, 0, 92, 2), Rest(), MakeStep(1, 0, 94, 2), Rest() },
				{ MakeStep(0, 1, 104, 2, true), Rest(), MakeStep(1, 1, 102, 1), Rest(),
				  MakeStep(4, 1, 106, 2, true), Rest(), Rest(), Rest(),
				  MakeStep(1, 1, 100, 2), Rest(), MakeStep(0, 1, 98, 2), Rest(),
				  MakeStep(4, 0, 102, 2, true), Rest(), MakeStep(1, 0, 104, 2), Rest() }
			);

			pack.signatureBreaks[2].name = "WAREHOUSE SLAM";
			pack.signatureBreaks[2].stopTimeHits = true;
			pack.signatureBreaks[2].filterSweepStart = 0.25f;
			pack.signatureBreaks[2].filterSweepEnd = 1.0f;
			pack.signatureBreaks[2].drums = MakeKit5(
				MakeDrumTrack32(kKick,      { 127, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
											{ 127, 0, 0, 0, 124, 0, 0, 0, 127, 0, 0, 0, 124, 0, 0, 0 }),
				MakeDrumTrack32(kRimshot,   { 0, 0, 0, 0, 96, 0, 0, 0, 104, 0, 0, 0, 112, 0, 118, 0 },
											{ 0, 0, 0, 0, 0, 0, 0, 88, 0, 0, 0, 0, 0, 0, 94, 0 }),
				MakeDrumTrack32(kClap,      { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 120, 126 },
											{ 0, 0, 0, 0, 124, 0, 0, 0, 0, 0, 0, 0, 126, 0, 0, 72 }),
				MakeDrumTrack32(kOpenHat,   { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
											{ 0, 0, 108, 0, 0, 0, 108, 0, 0, 0, 108, 0, 0, 0, 114, 0 }),
				MakeDrumTrack32(kCrash,     { 120, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
											{ 122, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 })
			);
			pack.signatureBreaks[2].riff = MakeMelodic32Bars(
				{ MakeStep(0, 0, 126, 4, true), Rest(), Rest(), Rest(),
				  Rest(), Rest(), Rest(), Rest(),
				  MakeStep(1, 0, 110, 1, true), Rest(), Rest(), Rest(),
				  MakeStep(0, 0, 116, 1, true), Rest(), MakeStep(4, 0, 120, 1, true), Rest() },
				{ MakeStep(0, 0, 126, 1, true), Rest(), MakeStep(0, 1, 120, 1, true), MakeStep(0, 0, 102, 1),
				  MakeStep(0, 0, 122, 1), Rest(), MakeStep(1, 0, 118, 1, true), Rest(),
				  MakeStep(0, 0, 126, 1, true), Rest(), MakeStep(0, 1, 122, 1, true), MakeStep(4, 0, 110, 1),
				  MakeStep(0, 0, 122, 1), Rest(), MakeStep(1, 0, 120, 1, true), MakeStep(4, 0, 114, 1) }
			);
			pack.signatureBreaks[2].lead = MakeMelodic32Bars(
				{ MakeStep(0, 1, 110, 4, true), Rest(), Rest(), Rest(),
				  Rest(), Rest(), Rest(), Rest(),
				  Rest(), Rest(), Rest(), Rest(),
				  Rest(), Rest(), MakeStep(1, 1, 114, 2, true), Rest() },
				{ MakeStep(0, 1, 114, 2, true), Rest(), MakeStep(1, 1, 104, 1), Rest(),
				  MakeStep(4, 1, 108, 2, true), Rest(), Rest(), Rest(),
				  MakeStep(0, 1, 106, 2), Rest(), MakeStep(4, 0, 100, 1), Rest(),
				  MakeStep(1, 0, 102, 2, true), Rest(), MakeStep(0, 1, 106, 2), Rest() }
			);
		}

		void InitMelodicHousePack(GenrePack& pack) noexcept {
			pack.id = GenreId::MelodicHouse;
			pack.name = "MELODIC HOUSE";
			pack.bpm = 124.0;
			pack.defaultKey = Key{ PitchClass::A, ScaleType::NaturalMinor };
			pack.breakdownTensionBars = 4;
			pack.breakdownDropBars = 6;
			pack.defaultHalfTimeFeel = false;

			// 6 Drum Grooves
			pack.drumPool[0] = MakeKit4(
				MakeDrumTrack16(kKick,      { 122, 0, 0, 0, 116, 0, 0, 0, 120, 0, 0, 0, 116, 0, 0, 0 }),
				MakeDrumTrack16(kClap,      { 0, 0, 0, 0, 104, 0, 0, 0, 0, 0, 0, 0, 108, 0, 0, 0 }),
				MakeDrumTrack16(kClosedHat, { 48, 36, 74, 42, 48, 36, 74, 42, 48, 36, 74, 42, 48, 36, 78, 48 }),
				MakeDrumTrack16(kOpenHat,   { 0, 0, 84, 0, 0, 0, 80, 0, 0, 0, 84, 0, 0, 0, 88, 0 })
			);
			pack.drumPool[1] = MakeKit5(
				MakeDrumTrack16(kKick,      { 124, 0, 0, 0, 118, 0, 0, 0, 122, 0, 0, 0, 118, 0, 0, 0 }),
				MakeDrumTrack16(kClap,      { 0, 0, 0, 0, 108, 0, 0, 0, 0, 0, 0, 0, 112, 0, 0, 44 }),
				MakeDrumTrack16(kClosedHat, { 54, 42, 80, 48, 54, 42, 80, 48, 54, 42, 80, 48, 54, 42, 84, 52 }),
				MakeDrumTrack16(kOpenHat,   { 0, 0, 88, 0, 0, 0, 86, 0, 0, 0, 88, 0, 0, 0, 92, 0 }),
				MakeDrumTrack16(kRimshot,   { 0, 0, 0, 68, 0, 0, 0, 72, 0, 0, 0, 68, 0, 0, 76, 0 })
			);
			pack.drumPool[2] = MakeKit5(
				MakeDrumTrack16(kKick,      { 125, 0, 0, 0, 118, 0, 0, 0, 122, 0, 0, 0, 118, 0, 68, 0 }),
				MakeDrumTrack16(kClap,      { 0, 0, 0, 0, 110, 0, 0, 0, 0, 0, 0, 0, 114, 0, 0, 48 }),
				MakeDrumTrack16(kClosedHat, { 58, 46, 84, 50, 58, 46, 84, 50, 58, 46, 84, 50, 58, 46, 88, 56 }),
				MakeDrumTrack16(kOpenHat,   { 0, 0, 90, 0, 0, 0, 90, 0, 0, 0, 90, 0, 0, 0, 96, 0 }),
				MakeDrumTrack16(kRide,      { 0, 0, 74, 0, 0, 0, 74, 0, 0, 0, 74, 0, 0, 0, 78, 0 })
			);
			pack.drumPool[3] = MakeKit5(
				MakeDrumTrack16(kKick,      { 125, 0, 0, 0, 118, 0, 0, 0, 122, 0, 0, 62, 118, 0, 0, 0 }),
				MakeDrumTrack16(kClap,      { 0, 0, 0, 0, 112, 0, 0, 46, 0, 0, 0, 0, 114, 0, 0, 52 }),
				MakeDrumTrack16(kClosedHat, { 62, 48, 86, 54, 62, 48, 86, 54, 62, 48, 86, 54, 62, 48, 92, 60 }),
				MakeDrumTrack16(kOpenHat,   { 0, 0, 90, 0, 0, 0, 88, 0, 0, 0, 90, 0, 0, 0, 94, 0 }),
				MakeDrumTrack16(kRimshot,   { 0, 70, 0, 0, 0, 0, 76, 0, 0, 72, 0, 0, 0, 76, 0, 68 })
			);
			pack.drumPool[4] = MakeKit5(
				MakeDrumTrack16(kKick,      { 124, 0, 0, 0, 118, 0, 0, 0, 122, 0, 0, 0, 118, 0, 0, 0 }),
				MakeDrumTrack16(kSnare,     { 0, 0, 0, 0, 102, 0, 0, 48, 0, 0, 0, 0, 108, 0, 54, 0 }),
				MakeDrumTrack16(kClosedHat, { 64, 50, 88, 56, 64, 50, 88, 56, 64, 50, 88, 56, 64, 50, 92, 62 }),
				MakeDrumTrack16(kRide,      { 76, 0, 86, 0, 76, 0, 86, 0, 76, 0, 86, 0, 76, 0, 90, 0 }),
				MakeDrumTrack16(kRimshot,   { 0, 0, 0, 74, 0, 68, 0, 0, 0, 0, 0, 74, 0, 70, 0, 0 })
			);
			pack.drumPool[5] = MakeKit4(
				MakeDrumTrack16(kKick,      { 124, 0, 0, 0, 118, 0, 58, 0, 122, 0, 0, 0, 118, 0, 0, 62 }),
				MakeDrumTrack16(kClap,      { 0, 0, 0, 0, 110, 0, 0, 0, 0, 0, 0, 0, 114, 0, 48, 0 }),
				MakeDrumTrack16(kOpenHat,   { 0, 0, 88, 0, 0, 0, 88, 0, 0, 0, 88, 0, 0, 0, 96, 0 }),
				MakeDrumTrack16(kClosedHat, { 52, 42, 78, 48, 52, 42, 78, 48, 52, 42, 78, 48, 52, 42, 82, 54 })
			);

			// 6 Bass Patterns
			pack.bassPool[0] = MakeMelodic16({
				MakeStep(0, 0, 104, 2), Rest(), Rest(), MakeStep(0, 0, 92, 1),
				Rest(), Rest(), MakeStep(4, 0, 96, 2), Rest(),
				MakeStep(0, 0, 102, 2), Rest(), MakeStep(0, 1, 94, 1), Rest(),
				Rest(), Rest(), MakeStep(2, 0, 92, 2), Rest()
			});
			pack.bassPool[1] = MakeMelodic16({
				MakeStep(0, 0, 108, 2), Rest(), MakeStep(0, 1, 94, 1), MakeStep(0, 0, 96, 1),
				Rest(), Rest(), MakeStep(4, 0, 98, 1), MakeStep(2, 0, 92, 1),
				MakeStep(0, 0, 106, 2), Rest(), MakeStep(0, 1, 96, 1), Rest(),
				MakeStep(4, 0, 96, 1), Rest(), MakeStep(6, 0, 94, 2), Rest()
			});
			pack.bassPool[2] = MakeMelodic16({
				MakeStep(0, 0, 110, 1), Rest(), MakeStep(0, 1, 98, 1), Rest(),
				MakeStep(0, 0, 102, 1), MakeStep(4, 0, 96, 1), MakeStep(0, 1, 100, 1), Rest(),
				MakeStep(0, 0, 108, 1), Rest(), MakeStep(0, 1, 98, 1), MakeStep(2, 0, 94, 1),
				Rest(), MakeStep(4, 0, 96, 1), MakeStep(6, 0, 98, 1), Rest()
			});
			pack.bassPool[3] = MakeMelodic16({
				MakeStep(0, 0, 110, 2, true), Rest(), MakeStep(4, 0, 96, 1), MakeStep(0, 1, 102, 1),
				Rest(), MakeStep(2, 0, 94, 1), MakeStep(4, 0, 100, 2), Rest(),
				MakeStep(0, 0, 108, 2), Rest(), MakeStep(5, 0, 98, 1), MakeStep(4, 0, 94, 1),
				MakeStep(2, 0, 96, 1), Rest(), MakeStep(0, 1, 104, 2, true), Rest()
			});
			pack.bassPool[4] = MakeMelodic16({
				MakeStep(0, 0, 106, 3, true), Rest(), Rest(), MakeStep(2, 0, 96, 1),
				Rest(), MakeStep(4, 0, 98, 2), Rest(), Rest(),
				MakeStep(5, 0, 102, 2), Rest(), Rest(), MakeStep(4, 0, 96, 1),
				Rest(), MakeStep(2, 0, 94, 2), MakeStep(0, 0, 98, 1), Rest()
			});
			pack.bassPool[5] = MakeMelodic16({
				MakeStep(0, 0, 110, 1, true), MakeStep(0, 0, 88, 1), MakeStep(0, 1, 100, 1), Rest(),
				MakeStep(0, 0, 104, 1), MakeStep(2, 0, 92, 1), MakeStep(4, 0, 100, 1, true), Rest(),
				MakeStep(0, 0, 108, 1), MakeStep(0, 0, 90, 1), MakeStep(0, 1, 102, 1), Rest(),
				MakeStep(5, 0, 98, 1), MakeStep(4, 0, 94, 1), MakeStep(2, 0, 96, 2), Rest()
			});

			// 6 4-Bar Call-and-Response Storytelling Melodic House Leads (64 steps)
			pack.leadPool[0] = MakeMelodic64Bars(
				{ MakeStep(2, 0, 86, 2), Rest(), MakeStep(4, 0, 92, 2, true), Rest(), Rest(), MakeStep(6, 0, 94, 3), Rest(), Rest(), MakeStep(4, 0, 88, 2), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ Rest(), Rest(), MakeStep(2, 0, 86, 2), Rest(), MakeStep(4, 0, 90, 2), Rest(), MakeStep(0, 1, 96, 3, true), Rest(), Rest(), Rest(), MakeStep(6, 0, 86, 2), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ MakeStep(2, 1, 94, 2, true), Rest(), MakeStep(4, 1, 98, 2, true), Rest(), Rest(), MakeStep(2, 1, 92, 2), Rest(), MakeStep(0, 1, 94, 2), Rest(), MakeStep(6, 0, 88, 2), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ MakeStep(4, 0, 90, 2), Rest(), MakeStep(2, 0, 88, 2), Rest(), MakeStep(4, 0, 94, 3, true), Rest(), Rest(), Rest(), Rest(), Rest(), MakeStep(0, 1, 96, 4), Rest(), Rest(), Rest(), Rest(), Rest() }
			);
			pack.leadPool[1] = MakeMelodic64Bars(
				{ MakeStep(0, 1, 92, 2, true), Rest(), MakeStep(4, 0, 88, 1), MakeStep(2, 0, 86, 1), Rest(), MakeStep(4, 0, 94, 3), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ Rest(), Rest(), MakeStep(6, 0, 90, 2), Rest(), MakeStep(0, 1, 94, 2), Rest(), MakeStep(2, 1, 96, 3, true), Rest(), Rest(), Rest(), MakeStep(4, 0, 88, 2), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ MakeStep(4, 1, 96, 2, true), Rest(), MakeStep(2, 1, 94, 1), MakeStep(0, 1, 92, 1), Rest(), MakeStep(2, 1, 98, 2, true), Rest(), MakeStep(0, 1, 94, 2), Rest(), MakeStep(6, 0, 90, 2), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ MakeStep(4, 0, 92, 2), Rest(), MakeStep(2, 0, 88, 2), Rest(), MakeStep(0, 1, 96, 4, true), Rest(), Rest(), Rest(), Rest(), Rest(), MakeStep(4, 0, 88, 2), Rest(), Rest(), Rest(), Rest(), Rest() }
			);
			pack.leadPool[2] = MakeMelodic64Bars(
				{ MakeStep(4, 0, 92, 2), Rest(), Rest(), MakeStep(2, 0, 88, 2), Rest(), Rest(), MakeStep(0, 1, 96, 3, true), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ Rest(), MakeStep(6, 0, 90, 2), Rest(), Rest(), MakeStep(4, 0, 88, 2), Rest(), MakeStep(2, 0, 90, 2), Rest(), MakeStep(4, 0, 94, 3), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ MakeStep(4, 1, 98, 2, true), Rest(), MakeStep(2, 1, 94, 2), Rest(), MakeStep(0, 1, 96, 2), Rest(), MakeStep(6, 0, 92, 2), Rest(), MakeStep(4, 0, 94, 2), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ MakeStep(2, 1, 96, 2, true), Rest(), MakeStep(0, 1, 92, 2), Rest(), MakeStep(6, 0, 90, 2), Rest(), MakeStep(4, 0, 94, 4, true), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() }
			);
			pack.leadPool[3] = MakeMelodic64Bars(
				{ MakeStep(0, 1, 94, 2, true), MakeStep(2, 1, 90, 1), MakeStep(4, 1, 96, 2), Rest(), Rest(), MakeStep(2, 1, 90, 2), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ Rest(), Rest(), MakeStep(0, 1, 90, 2), Rest(), MakeStep(6, 0, 88, 2), Rest(), MakeStep(4, 0, 92, 3), Rest(), Rest(), Rest(), Rest(), Rest(), MakeStep(2, 0, 88, 2), Rest(), Rest(), Rest() },
				{ MakeStep(4, 0, 92, 2), MakeStep(6, 0, 90, 1), MakeStep(0, 1, 96, 2, true), Rest(), MakeStep(4, 1, 100, 2, true), Rest(), MakeStep(2, 1, 94, 2), Rest(), Rest(), Rest(), MakeStep(0, 1, 92, 2), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ MakeStep(6, 0, 90, 2), Rest(), MakeStep(4, 0, 92, 2), Rest(), MakeStep(2, 0, 90, 2), Rest(), MakeStep(0, 1, 98, 4, true), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() }
			);
			pack.leadPool[4] = MakeMelodic64Bars(
				{ MakeStep(6, 0, 90, 2), Rest(), MakeStep(0, 1, 96, 2, true), Rest(), MakeStep(2, 1, 94, 2), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ Rest(), Rest(), MakeStep(4, 1, 96, 2, true), Rest(), MakeStep(2, 1, 92, 2), Rest(), MakeStep(0, 1, 94, 3), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ MakeStep(5, 0, 92, 2), Rest(), MakeStep(0, 1, 96, 2, true), Rest(), MakeStep(4, 1, 100, 2, true), Rest(), MakeStep(2, 1, 94, 2), Rest(), MakeStep(0, 1, 92, 2), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ MakeStep(4, 0, 92, 2), Rest(), MakeStep(6, 0, 94, 2), Rest(), MakeStep(0, 1, 98, 4, true), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() }
			);
			pack.leadPool[5] = MakeMelodic64Bars(
				{ MakeStep(4, 0, 90, 2), MakeStep(5, 0, 92, 1), MakeStep(6, 0, 94, 2, true), Rest(), MakeStep(4, 0, 90, 2), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ Rest(), MakeStep(2, 0, 88, 2), Rest(), MakeStep(4, 0, 92, 2), Rest(), MakeStep(0, 1, 96, 3, true), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), MakeStep(6, 0, 88, 2), Rest(), Rest(), Rest() },
				{ MakeStep(2, 1, 96, 2, true), Rest(), MakeStep(4, 1, 100, 2, true), Rest(), MakeStep(5, 1, 98, 2), Rest(), MakeStep(4, 1, 94, 2), Rest(), MakeStep(2, 1, 92, 2), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ MakeStep(0, 1, 96, 2, true), Rest(), MakeStep(6, 0, 92, 2), Rest(), MakeStep(4, 0, 94, 3, true), Rest(), Rest(), Rest(), Rest(), Rest(), MakeStep(2, 0, 90, 2), Rest(), Rest(), Rest(), Rest(), Rest() }
			);

			// 6 Progressions
			pack.progPool[0] = MakeProg({ 0, 5, 2, 6, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[1] = MakeProg({ 0, 3, 5, 4, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[2] = MakeProg({ 0, 5, 6, 0, 0, 0, 0, 0 }, 3, 2);
			pack.progPool[3] = MakeProg({ 5, 2, 6, 0, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[4] = MakeProg({ 0, 2, 5, 4, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[5] = MakeProg({ 3, 5, 0, 6, 0, 0, 0, 0 }, 4, 2);

			for (size_t i = 0; i < 3; ++i) {
				SectionArrangement& s = pack.sections[i];
				s.drums = pack.drumPool[i];
				s.bass = pack.bassPool[i];
				s.lead = pack.leadPool[i];
				s.progression = pack.progPool[i];
				s.halfTimeFeel = false;
				s.drumFillMode = 0;
				s.filterOpenness = (i == 0) ? 0.54f : ((i == 1) ? 0.70f : 0.80f);
			}

			// BreakdownTension
			{
				SectionArrangement& s = pack.sections[static_cast<size_t>(SongSection::BreakdownTension)];
				s.drums = MakeKit2(
					MakeDrumTrack16(kSnare,   { 0, 0, 0, 0, 0, 0, 0, 0, 56, 0, 0, 0, 72, 0, 84, 96 }),
					MakeDrumTrack16(kRimshot, { 0, 0, 0, 0, 58, 0, 0, 0, 0, 0, 0, 0, 68, 0, 0, 0 })
				);
				s.bass = MakeMelodic16({
					MakeStep(0, 0, 82, 8), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(),
					MakeStep(0, 0, 76, 6), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest()
				});
				s.lead = MakeMelodic16({
					MakeStep(0, 0, 84, 2), MakeStep(2, 0, 86, 2), MakeStep(4, 0, 90, 2), MakeStep(6, 0, 88, 2),
					MakeStep(0, 1, 94, 2), MakeStep(4, 0, 88, 2), MakeStep(2, 0, 86, 2), MakeStep(4, 0, 90, 2),
					MakeStep(0, 0, 86, 2), MakeStep(2, 0, 88, 2), MakeStep(4, 0, 92, 2), MakeStep(0, 1, 96, 2),
					MakeStep(2, 1, 98, 2, true), MakeStep(0, 1, 94, 2), MakeStep(4, 0, 90, 2), MakeStep(6, 0, 92, 2)
				});
				s.progression = MakeProg({ 0, 5, 2, 6, 0, 0, 0, 0 }, 4, 1);
				s.halfTimeFeel = false;
				s.drumFillMode = 1;
				s.filterOpenness = 0.36f;
			}

			// BreakdownDrop
			{
				SectionArrangement& s = pack.sections[static_cast<size_t>(SongSection::BreakdownDrop)];
				s.drums = MakeKit5(
					MakeDrumTrack16(kKick,      { 127, 0, 0, 0, 122, 0, 0, 0, 126, 0, 0, 0, 122, 0, 0, 0 }),
					MakeDrumTrack16(kClap,      { 0, 0, 0, 0, 116, 0, 0, 0, 0, 0, 0, 0, 120, 0, 0, 60 }),
					MakeDrumTrack16(kClosedHat, { 70, 56, 94, 62, 70, 56, 94, 62, 70, 56, 94, 62, 70, 56, 98, 70 }),
					MakeDrumTrack16(kOpenHat,   { 0, 0, 102, 0, 0, 0, 98, 0, 0, 0, 102, 0, 0, 0, 106, 0 }),
					MakeDrumTrack16(kRide,      { 82, 0, 90, 0, 82, 0, 90, 0, 82, 0, 90, 0, 82, 0, 94, 0 })
				);
				s.bass = MakeMelodic16({
					MakeStep(0, 0, 118, 2, true), Rest(), MakeStep(0, 1, 104, 1), MakeStep(0, 0, 106, 1),
					Rest(), Rest(), MakeStep(4, 0, 108, 2), Rest(),
					MakeStep(0, 0, 116, 2, true), Rest(), MakeStep(0, 1, 106, 1), MakeStep(2, 0, 102, 1),
					Rest(), Rest(), MakeStep(4, 0, 108, 2), Rest()
				});
				s.lead = MakeMelodic16({
					MakeStep(0, 1, 104, 2, true), Rest(), Rest(), MakeStep(4, 0, 96, 2),
					Rest(), Rest(), MakeStep(2, 1, 102, 2, true), Rest(),
					MakeStep(0, 1, 100, 2), Rest(), MakeStep(6, 0, 96, 2), Rest(),
					MakeStep(4, 0, 98, 2), Rest(), MakeStep(2, 1, 106, 2, true), Rest()
				});
				s.progression = MakeProg({ 0, 5, 2, 6, 0, 0, 0, 0 }, 4, 2);
				s.halfTimeFeel = false;
				s.drumFillMode = 0;
				s.filterOpenness = 0.94f;
			}

			// 4 Arp Motifs
			pack.arpMotifs[0] = MakeMelodic16({
				MakeStep(0, 0, 92, 2), MakeStep(2, 0, 94, 2), MakeStep(4, 0, 98, 2), MakeStep(0, 1, 102, 2, true),
				MakeStep(4, 0, 96, 2), MakeStep(2, 0, 92, 2), MakeStep(4, 0, 96, 2), MakeStep(6, 0, 94, 2),
				MakeStep(0, 0, 94, 2), MakeStep(2, 0, 96, 2), MakeStep(4, 0, 100, 2), MakeStep(2, 1, 104, 2, true),
				MakeStep(0, 1, 100, 2), MakeStep(4, 0, 96, 2), MakeStep(2, 0, 92, 2), MakeStep(4, 0, 98, 2)
			});
			pack.arpMotifs[1] = MakeMelodic16({
				MakeStep(0, 1, 100, 2, true), MakeStep(4, 0, 92, 1), MakeStep(2, 0, 90, 1), MakeStep(0, 0, 94, 2),
				MakeStep(2, 0, 92, 1), MakeStep(4, 0, 98, 2), MakeStep(6, 0, 96, 1), MakeStep(0, 1, 102, 2, true),
				MakeStep(2, 1, 98, 2), MakeStep(0, 1, 94, 1), MakeStep(4, 0, 92, 1), MakeStep(2, 0, 90, 2),
				MakeStep(4, 0, 96, 1), MakeStep(6, 0, 98, 1), MakeStep(0, 1, 104, 2, true), MakeStep(4, 0, 94, 1)
			});
			pack.arpMotifs[2] = MakeMelodic16({
				MakeStep(0, 0, 96, 2), Rest(), MakeStep(4, 0, 98, 2), MakeStep(2, 1, 104, 2, true),
				Rest(), MakeStep(0, 1, 98, 2), MakeStep(6, 0, 94, 2), Rest(),
				MakeStep(4, 0, 96, 2), MakeStep(0, 1, 100, 2), Rest(), MakeStep(2, 1, 104, 2, true),
				MakeStep(4, 1, 106, 2), Rest(), MakeStep(0, 1, 98, 2), MakeStep(6, 0, 94, 2)
			});
			pack.arpMotifs[3] = MakeMelodic16({
				MakeStep(4, 1, 102, 1), MakeStep(2, 1, 98, 1), MakeStep(0, 1, 96, 1), MakeStep(6, 0, 92, 1),
				MakeStep(4, 0, 94, 1), MakeStep(2, 0, 90, 1), MakeStep(4, 0, 94, 1), MakeStep(6, 0, 96, 1),
				MakeStep(0, 1, 100, 1), MakeStep(2, 1, 104, 1, true), MakeStep(0, 1, 98, 1), MakeStep(4, 0, 94, 1),
				MakeStep(2, 0, 92, 1), MakeStep(4, 0, 96, 1), MakeStep(0, 1, 102, 1), MakeStep(2, 1, 106, 1, true)
			});

			// 3 Fills
			pack.fills[0].drums = MakeKit4(
				MakeDrumTrack16(kKick,  { 122, 0, 0, 0, 118, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 }),
				MakeDrumTrack16(kClap,  { 0, 0, 0, 0, 110, 0, 0, 0, 106, 0, 108, 0, 112, 0, 118, 122 }),
				MakeDrumTrack16(kSnare, { 0, 0, 0, 0, 0, 0, 0, 0, 80, 0, 88, 0, 96, 102, 110, 120 }),
				MakeDrumTrack16(kCrash, { 98, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 })
			);
			pack.fills[0].riff = MakeMelodic16({
				MakeStep(0, 0, 110, 2), Rest(), MakeStep(4, 0, 104, 2), Rest(),
				MakeStep(0, 1, 108, 2), Rest(), MakeStep(2, 1, 106, 2), Rest(),
				MakeStep(0, 0, 108, 1), MakeStep(2, 0, 108, 1), MakeStep(4, 0, 112, 1), MakeStep(6, 0, 112, 1),
				MakeStep(0, 1, 116, 1, true), MakeStep(2, 1, 118, 1), MakeStep(4, 1, 120, 1, true), MakeStep(0, 2, 122, 1, true)
			});
			pack.fills[1].drums = MakeKit4(
				MakeDrumTrack16(kKick,    { 122, 0, 0, 0, 118, 0, 0, 0, 120, 0, 0, 0, 0, 0, 114, 0 }),
				MakeDrumTrack16(kRimshot, { 0, 0, 0, 80, 0, 0, 84, 0, 0, 0, 88, 0, 96, 104, 0, 0 }),
				MakeDrumTrack16(kSnare,   { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 98, 104, 114, 122 }),
				MakeDrumTrack16(kOpenHat, { 0, 0, 88, 0, 0, 0, 88, 0, 0, 0, 92, 0, 0, 0, 104, 0 })
			);
			pack.fills[1].riff = MakeMelodic16({
				MakeStep(0, 0, 112, 2), Rest(), MakeStep(0, 1, 104, 1), Rest(),
				MakeStep(4, 0, 108, 2), Rest(), MakeStep(2, 0, 102, 1), Rest(),
				MakeStep(0, 0, 108, 1), MakeStep(0, 1, 108, 1), MakeStep(4, 0, 110, 1), MakeStep(4, 1, 112, 1),
				MakeStep(6, 0, 114, 1), MakeStep(0, 1, 116, 1), MakeStep(2, 1, 118, 1, true), MakeStep(4, 1, 120, 1, true)
			});
			pack.fills[2].drums = MakeKit4(
				MakeDrumTrack16(kKick,  { 122, 0, 0, 0, 118, 0, 0, 0, 120, 0, 110, 0, 118, 0, 0, 0 }),
				MakeDrumTrack16(kClap,  { 0, 0, 0, 0, 110, 0, 0, 0, 0, 0, 0, 0, 116, 108, 116, 122 }),
				MakeDrumTrack16(kRide,  { 82, 0, 92, 0, 82, 0, 92, 0, 84, 0, 94, 0, 96, 100, 104, 108 }),
				MakeDrumTrack16(kCrash, { 104, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 })
			);
			pack.fills[2].riff = MakeMelodic16({
				MakeStep(0, 0, 112, 2), Rest(), MakeStep(2, 0, 104, 1), Rest(),
				MakeStep(4, 0, 108, 2), Rest(), MakeStep(6, 0, 104, 1), Rest(),
				MakeStep(0, 1, 112, 1, true), MakeStep(2, 1, 110, 1), MakeStep(4, 1, 114, 1), MakeStep(0, 1, 110, 1),
				MakeStep(5, 0, 112, 1), MakeStep(6, 0, 114, 1), MakeStep(0, 1, 118, 1, true), MakeStep(4, 1, 120, 1, true)
			});

			// 3 1-Bar Bass Spotlight Fills (groovy octave-skipping fills)
			pack.bassFills[0] = MakeMelodic16({
				MakeStep(0, 0, 116, 1, true), MakeStep(0, 1, 114, 1), Rest(), MakeStep(2, 0, 108, 1),
				MakeStep(4, 0, 116, 1, true), MakeStep(4, 1, 114, 1), MakeStep(2, 1, 110, 1), Rest(),
				MakeStep(5, 0, 114, 1), MakeStep(6, 0, 116, 1, true), MakeStep(0, 1, 118, 1), MakeStep(2, 1, 120, 1, true),
				MakeStep(4, 1, 122, 1, true), MakeStep(2, 1, 116, 1), MakeStep(0, 1, 120, 1), MakeStep(4, 0, 122, 1, true)
			});
			pack.bassFills[1] = MakeMelodic16({
				MakeStep(0, 0, 118, 2, true), Rest(), MakeStep(0, 1, 114, 1), MakeStep(2, 0, 110, 1),
				MakeStep(4, 0, 116, 1, true), MakeStep(5, 0, 114, 1), MakeStep(6, 0, 118, 1, true), Rest(),
				MakeStep(0, 1, 120, 1, true), MakeStep(6, 0, 112, 1), MakeStep(4, 0, 114, 1), MakeStep(2, 0, 112, 1),
				MakeStep(4, 0, 118, 1, true), MakeStep(5, 0, 120, 1), MakeStep(6, 0, 122, 1, true), MakeStep(0, 1, 124, 1, true)
			});
			pack.bassFills[2] = MakeMelodic16({
				MakeStep(0, 0, 116, 1, true), MakeStep(2, 0, 110, 1), MakeStep(4, 0, 114, 1), MakeStep(0, 1, 118, 1, true),
				Rest(), MakeStep(6, 0, 112, 1), MakeStep(4, 0, 114, 1), MakeStep(2, 0, 110, 1),
				MakeStep(0, 0, 118, 1, true), MakeStep(2, 0, 114, 1), MakeStep(4, 0, 118, 1), MakeStep(5, 0, 120, 1, true),
				MakeStep(6, 0, 120, 1), MakeStep(0, 1, 122, 1, true), MakeStep(2, 1, 122, 1), MakeStep(4, 1, 124, 1, true)
			});

			// 3 1-Bar Lead Spotlight Fills (soaring euphoric synth lead cascades)
			pack.leadFills[0] = MakeMelodic16({
				MakeStep(0, 1, 112, 1, true), MakeStep(2, 1, 110, 1), MakeStep(4, 1, 116, 1, true), MakeStep(6, 1, 114, 1),
				MakeStep(0, 2, 120, 2, true), Rest(), MakeStep(4, 1, 114, 1), MakeStep(2, 1, 112, 1),
				MakeStep(4, 1, 116, 1, true), MakeStep(6, 1, 118, 1), MakeStep(0, 2, 122, 1, true), MakeStep(2, 2, 124, 1, true),
				MakeStep(4, 2, 124, 1, true), MakeStep(2, 2, 118, 1), MakeStep(0, 2, 122, 1), MakeStep(4, 1, 124, 2, true)
			});
			pack.leadFills[1] = MakeMelodic16({
				MakeStep(4, 1, 114, 1, true), MakeStep(2, 1, 110, 1), MakeStep(0, 1, 112, 1), MakeStep(4, 1, 118, 1, true),
				MakeStep(6, 1, 116, 1), MakeStep(0, 2, 120, 1, true), Rest(), MakeStep(6, 1, 114, 1),
				MakeStep(4, 1, 116, 1), MakeStep(5, 1, 118, 1, true), MakeStep(6, 1, 120, 1), MakeStep(0, 2, 122, 1, true),
				MakeStep(2, 2, 124, 1, true), MakeStep(0, 2, 120, 1), MakeStep(6, 1, 118, 1), MakeStep(0, 2, 124, 2, true)
			});
			pack.leadFills[2] = MakeMelodic16({
				MakeStep(0, 1, 114, 1, true), MakeStep(4, 1, 116, 1), MakeStep(2, 1, 112, 1), MakeStep(6, 1, 118, 1, true),
				MakeStep(4, 1, 114, 1), MakeStep(0, 2, 120, 1, true), MakeStep(6, 1, 114, 1), MakeStep(2, 2, 122, 1, true),
				MakeStep(0, 2, 118, 1), MakeStep(4, 1, 116, 1), MakeStep(6, 1, 120, 1, true), MakeStep(0, 2, 122, 1),
				MakeStep(2, 2, 124, 1, true), MakeStep(4, 2, 125, 1, true), MakeStep(2, 2, 120, 1), MakeStep(0, 2, 124, 2, true)
			});

			// 3 Breakdowns
			pack.breakdowns[0].tension = pack.sections[static_cast<size_t>(SongSection::BreakdownTension)];
			pack.breakdowns[0].drop = pack.sections[static_cast<size_t>(SongSection::BreakdownDrop)];
			pack.breakdowns[0].orchestralFocus = true;

			pack.breakdowns[1].tension = pack.breakdowns[0].tension;
			pack.breakdowns[1].tension.drums = MakeKit2(
				MakeDrumTrack16(kRimshot,   { 70, 0, 0, 0, 78, 0, 0, 0, 86, 0, 92, 0, 98, 102, 108, 114 }),
				MakeDrumTrack16(kClosedHat, { 0, 0, 60, 0, 0, 0, 66, 0, 0, 0, 74, 0, 82, 88, 94, 102 })
			);
			pack.breakdowns[1].tension.bass = pack.bassPool[3];
			pack.breakdowns[1].tension.filterOpenness = 0.42f;
			pack.breakdowns[1].drop = pack.breakdowns[0].drop;
			pack.breakdowns[1].drop.drums = pack.drumPool[3];
			pack.breakdowns[1].drop.bass = pack.bassPool[2];
			pack.breakdowns[1].drop.progression = pack.progPool[1];

			pack.breakdowns[2].tension = pack.breakdowns[0].tension;
			pack.breakdowns[2].tension.drums = MakeKit2(
				MakeDrumTrack16(kClap,    { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 92, 0, 106, 116 }),
				MakeDrumTrack16(kOpenHat, { 0, 0, 72, 0, 0, 0, 78, 0, 0, 0, 84, 0, 0, 0, 96, 0 })
			);
			pack.breakdowns[2].tension.lead = pack.leadPool[3];
			pack.breakdowns[2].tension.progression = pack.progPool[3];
			pack.breakdowns[2].drop = pack.breakdowns[0].drop;
			pack.breakdowns[2].drop.lead = pack.leadPool[3];
			pack.breakdowns[2].drop.progression = pack.progPool[3];
			pack.breakdowns[2].orchestralFocus = true;

			// 3 Signature Breaks (2 bars = 32 steps)
			pack.signatureBreaks[0].name = "CHORD BLOOM";
			pack.signatureBreaks[0].orchestralSurge = true;
			pack.signatureBreaks[0].filterSweepStart = 0.22f;
			pack.signatureBreaks[0].filterSweepEnd = 0.96f;
			pack.signatureBreaks[0].drums = MakeKit5(
				MakeDrumTrack32(kKick,      { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
											{ 126, 0, 0, 0, 120, 0, 0, 0, 124, 0, 0, 0, 120, 0, 0, 0 }),
				MakeDrumTrack32(kClap,      { 0, 0, 0, 0, 94, 0, 0, 0, 102, 0, 104, 0, 110, 114, 118, 124 },
											{ 0, 0, 0, 0, 114, 0, 0, 0, 0, 0, 0, 0, 116, 0, 0, 56 }),
				MakeDrumTrack32(kOpenHat,   { 0, 0, 74, 0, 0, 0, 78, 0, 0, 0, 86, 0, 0, 0, 98, 0 },
											{ 0, 0, 96, 0, 0, 0, 94, 0, 0, 0, 96, 0, 0, 0, 102, 0 }),
				MakeDrumTrack32(kClosedHat, { 54, 0, 0, 48, 60, 0, 0, 54, 68, 0, 72, 0, 80, 86, 92, 98 },
											{ 66, 52, 90, 56, 66, 52, 90, 56, 66, 52, 90, 56, 66, 52, 94, 64 }),
				MakeDrumTrack32(kCrash,     { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
											{ 118, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 })
			);
			pack.signatureBreaks[0].riff = MakeMelodic32Bars(
				{ MakeStep(0, 0, 88, 6), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(),
				  MakeStep(4, 0, 92, 4), Rest(), Rest(), Rest(), MakeStep(5, 0, 96, 4), Rest(), Rest(), Rest() },
				{ MakeStep(0, 0, 116, 2, true), Rest(), MakeStep(0, 1, 104, 1), MakeStep(0, 0, 102, 1),
				  Rest(), Rest(), MakeStep(4, 0, 106, 2), Rest(),
				  MakeStep(0, 0, 114, 2, true), Rest(), MakeStep(0, 1, 106, 1), MakeStep(2, 0, 100, 1),
				  Rest(), Rest(), MakeStep(4, 0, 108, 2), Rest() }
			);
			pack.signatureBreaks[0].lead = MakeMelodic32Bars(
				{ MakeStep(0, 1, 90, 2), MakeStep(2, 1, 94, 2), MakeStep(4, 1, 98, 2, true), Rest(),
				  MakeStep(2, 1, 94, 2), MakeStep(0, 1, 92, 2), MakeStep(4, 0, 96, 2), Rest(),
				  MakeStep(2, 1, 98, 2), MakeStep(4, 1, 104, 2, true), MakeStep(0, 2, 108, 2, true), Rest(),
				  MakeStep(4, 1, 102, 2), MakeStep(2, 1, 100, 2), MakeStep(0, 1, 104, 2, true), Rest() },
				{ MakeStep(0, 1, 112, 4, true), Rest(), Rest(), Rest(),
				  MakeStep(4, 0, 100, 2), Rest(), MakeStep(2, 1, 106, 2, true), Rest(),
				  MakeStep(0, 1, 102, 2), Rest(), MakeStep(6, 0, 98, 2), Rest(),
				  MakeStep(4, 0, 102, 2), Rest(), MakeStep(2, 1, 108, 2, true), Rest() }
			);

			pack.signatureBreaks[1].name = "PLUCK CALL";
			pack.signatureBreaks[1].filterSweepStart = 0.56f;
			pack.signatureBreaks[1].filterSweepEnd = 0.94f;
			pack.signatureBreaks[1].drums = MakeKit4(
				MakeDrumTrack32(kKick,      { 122, 0, 0, 0, 0, 0, 108, 0, 120, 0, 0, 0, 0, 0, 110, 0 },
											{ 124, 0, 0, 0, 118, 0, 0, 0, 122, 0, 0, 0, 118, 0, 0, 0 }),
				MakeDrumTrack32(kRimshot,   { 0, 0, 82, 0, 0, 86, 0, 0, 0, 0, 84, 0, 0, 88, 0, 92 },
											{ 0, 0, 0, 78, 0, 0, 82, 0, 0, 0, 0, 78, 0, 0, 86, 0 }),
				MakeDrumTrack32(kClap,      { 0, 0, 0, 0, 110, 0, 0, 0, 0, 0, 0, 0, 114, 0, 0, 56 },
											{ 0, 0, 0, 0, 114, 0, 0, 0, 0, 0, 0, 0, 116, 0, 0, 62 }),
				MakeDrumTrack32(kOpenHat,   { 0, 0, 84, 0, 0, 0, 0, 0, 0, 0, 86, 0, 0, 0, 92, 0 },
											{ 0, 0, 92, 0, 0, 0, 92, 0, 0, 0, 92, 0, 0, 0, 98, 0 })
			);
			pack.signatureBreaks[1].riff = MakeMelodic32Bars(
				{ MakeStep(0, 0, 108, 2, true), Rest(), Rest(), MakeStep(4, 0, 100, 2),
				  Rest(), Rest(), MakeStep(2, 0, 98, 2), Rest(),
				  MakeStep(5, 0, 106, 2, true), Rest(), Rest(), MakeStep(4, 0, 98, 2),
				  Rest(), MakeStep(2, 0, 96, 2), Rest(), Rest() },
				{ MakeStep(0, 0, 114, 2, true), Rest(), MakeStep(0, 1, 104, 1), Rest(),
				  MakeStep(0, 0, 108, 1), MakeStep(4, 0, 102, 2), Rest(), Rest(),
				  MakeStep(5, 0, 110, 2, true), Rest(), MakeStep(4, 0, 100, 1), Rest(),
				  MakeStep(2, 0, 102, 2), Rest(), MakeStep(0, 1, 106, 2, true), Rest() }
			);
			pack.signatureBreaks[1].lead = MakeMelodic32Bars(
				{ MakeStep(2, 1, 98, 2, true), Rest(), MakeStep(4, 1, 102, 2), Rest(),
				  MakeStep(0, 1, 94, 2), Rest(), Rest(), Rest(),
				  MakeStep(6, 0, 92, 2), Rest(), MakeStep(2, 1, 98, 2, true), Rest(),
				  MakeStep(4, 1, 104, 2), Rest(), Rest(), Rest() },
				{ MakeStep(0, 1, 100, 2), MakeStep(2, 1, 96, 1), MakeStep(4, 1, 104, 2, true), Rest(),
				  MakeStep(2, 1, 96, 2), Rest(), MakeStep(0, 1, 98, 2), Rest(),
				  MakeStep(4, 0, 94, 2), Rest(), MakeStep(6, 0, 92, 2), Rest(),
				  MakeStep(0, 1, 106, 4, true), Rest(), Rest(), Rest() }
			);

			pack.signatureBreaks[2].name = "SWELL RE-ENTRY";
			pack.signatureBreaks[2].orchestralSurge = true;
			pack.signatureBreaks[2].filterSweepStart = 0.30f;
			pack.signatureBreaks[2].filterSweepEnd = 0.95f;
			pack.signatureBreaks[2].drums = MakeKit4(
				MakeDrumTrack32(kKick,      { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
											{ 126, 0, 0, 0, 120, 0, 0, 0, 124, 0, 0, 0, 120, 0, 68, 0 }),
				MakeDrumTrack32(kOpenHat,   { 0, 0, 70, 0, 0, 0, 74, 0, 0, 0, 80, 0, 0, 0, 96, 0 },
											{ 0, 0, 96, 0, 0, 0, 96, 0, 0, 0, 96, 0, 0, 0, 102, 0 }),
				MakeDrumTrack32(kSnare,     { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 90, 98, 108, 118 },
											{ 0, 0, 0, 0, 112, 0, 0, 0, 0, 0, 0, 0, 116, 0, 0, 56 }),
				MakeDrumTrack32(kCrash,     { 104, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
											{ 118, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 })
			);
			pack.signatureBreaks[2].riff = MakeMelodic32Bars(
				{ MakeStep(0, 0, 84, 8), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(),
				  MakeStep(4, 0, 88, 6), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ MakeStep(0, 0, 118, 2, true), Rest(), MakeStep(0, 1, 106, 1), Rest(),
				  MakeStep(0, 0, 108, 1), MakeStep(4, 0, 104, 2), Rest(), Rest(),
				  MakeStep(0, 0, 114, 2, true), Rest(), MakeStep(2, 0, 102, 1), Rest(),
				  MakeStep(4, 0, 106, 2), Rest(), MakeStep(6, 0, 104, 2), Rest() }
			);
			pack.signatureBreaks[2].lead = MakeMelodic32Bars(
				{ MakeStep(0, 1, 92, 4), Rest(), Rest(), Rest(), MakeStep(2, 1, 96, 4), Rest(), Rest(), Rest(),
				  MakeStep(4, 1, 100, 4, true), Rest(), Rest(), Rest(), MakeStep(6, 1, 104, 4, true), Rest(), Rest(), Rest() },
				{ MakeStep(0, 2, 108, 4, true), Rest(), Rest(), Rest(), MakeStep(4, 1, 102, 2), Rest(), MakeStep(2, 1, 98, 2), Rest(),
				  MakeStep(0, 1, 100, 2), Rest(), MakeStep(4, 0, 96, 2), Rest(), MakeStep(2, 1, 104, 2, true), Rest(), Rest(), Rest() }
			);
		}

		void InitDubstepPack(GenrePack& pack) noexcept {
			pack.id = GenreId::Dubstep;
			pack.name = "DUBSTEP";
			pack.bpm = 140.0;
			pack.defaultKey = Key{ PitchClass::E, ScaleType::Phrygian };
			pack.breakdownTensionBars = 2;
			pack.breakdownDropBars = 6;
			pack.defaultHalfTimeFeel = true;

			// 6 Half-Time Drum Grooves
			pack.drumPool[0] = MakeKit4(
				MakeDrumTrack16(kKick,      { 127, 0, 0, 0, 0, 0, 0, 0, 0, 0, 118, 0, 0, 0, 0, 0 }),
				MakeDrumTrack16(kSnare,     { 0, 0, 0, 0, 0, 0, 0, 0, 126, 0, 0, 0, 0, 0, 0, 56 }),
				MakeDrumTrack16(kClosedHat, { 84, 0, 62, 54, 82, 0, 0, 58, 86, 0, 62, 54, 82, 0, 68, 62 }),
				MakeDrumTrack16(kOpenHat,   { 0, 0, 0, 0, 0, 0, 88, 0, 0, 0, 0, 0, 0, 0, 92, 0 })
			);
			pack.drumPool[1] = MakeKit5(
				MakeDrumTrack16(kKick,      { 127, 0, 0, 108, 0, 0, 0, 0, 0, 0, 120, 0, 0, 0, 0, 0 }),
				MakeDrumTrack16(kSnare,     { 0, 0, 0, 0, 0, 0, 0, 0, 127, 0, 0, 0, 0, 0, 64, 72 }),
				MakeDrumTrack16(kClosedHat, { 88, 56, 72, 58, 86, 56, 72, 58, 88, 56, 72, 58, 86, 56, 80, 68 }),
				MakeDrumTrack16(kOpenHat,   { 0, 0, 0, 0, 0, 0, 94, 0, 0, 0, 0, 0, 0, 0, 98, 0 }),
				MakeDrumTrack16(kCrash,     { 104, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 })
			);
			pack.drumPool[2] = MakeKit5(
				MakeDrumTrack16(kKick,      { 127, 0, 0, 0, 0, 0, 112, 0, 0, 0, 0, 118, 0, 0, 0, 0 }),
				MakeDrumTrack16(kSnare,     { 0, 0, 0, 0, 0, 0, 0, 0, 127, 0, 0, 0, 0, 74, 0, 82 }),
				MakeDrumTrack16(kClosedHat, { 90, 60, 76, 62, 90, 60, 76, 62, 90, 60, 76, 62, 90, 60, 84, 72 }),
				MakeDrumTrack16(kRide,      { 82, 0, 0, 0, 82, 0, 0, 0, 82, 0, 0, 0, 82, 0, 86, 0 }),
				MakeDrumTrack16(kCrash,     { 108, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 })
			);
			pack.drumPool[3] = MakeKit5(
				MakeDrumTrack16(kKick,      { 127, 0, 0, 110, 0, 0, 0, 0, 0, 0, 122, 0, 0, 112, 0, 0 }),
				MakeDrumTrack16(kSnare,     { 0, 0, 0, 0, 0, 0, 0, 0, 127, 0, 0, 0, 0, 0, 76, 88 }),
				MakeDrumTrack16(kClosedHat, { 92, 62, 82, 66, 92, 62, 82, 66, 92, 62, 82, 66, 92, 68, 88, 74 }),
				MakeDrumTrack16(kOpenHat,   { 0, 0, 0, 0, 0, 0, 96, 0, 0, 0, 0, 0, 0, 0, 102, 0 }),
				MakeDrumTrack16(kRide,      { 86, 0, 0, 0, 86, 0, 0, 0, 86, 0, 0, 0, 86, 0, 0, 0 })
			);
			pack.drumPool[4] = MakeKit4(
				MakeDrumTrack16(kKick,      { 127, 0, 110, 0, 0, 0, 0, 0, 0, 0, 0, 116, 0, 0, 108, 0 }),
				MakeDrumTrack16(kSnare,     { 0, 0, 0, 0, 0, 0, 0, 0, 127, 0, 0, 0, 0, 0, 0, 92 }),
				MakeDrumTrack16(kRimshot,   { 0, 0, 0, 82, 0, 0, 88, 0, 0, 0, 86, 0, 0, 90, 0, 0 }),
				MakeDrumTrack16(kClosedHat, { 88, 60, 78, 64, 88, 60, 78, 64, 88, 60, 78, 64, 88, 60, 86, 72 })
			);
			pack.drumPool[5] = MakeKit5(
				MakeDrumTrack16(kKick,    { 127, 0, 0, 0, 0, 0, 114, 0, 0, 0, 120, 0, 0, 0, 0, 106 }),
				MakeDrumTrack16(kSnare,   { 0, 0, 0, 0, 0, 0, 0, 0, 127, 0, 0, 68, 0, 78, 0, 86 }),
				MakeDrumTrack16(kClap,    { 0, 0, 0, 0, 0, 0, 0, 0, 114, 0, 0, 0, 0, 0, 0, 0 }),
				MakeDrumTrack16(kOpenHat, { 0, 0, 0, 92, 0, 0, 0, 0, 0, 0, 0, 94, 0, 0, 0, 0 }),
				MakeDrumTrack16(kCrash,   { 114, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 })
			);

			// 6 Wobble Bass Patterns
			pack.bassPool[0] = MakeMelodic16({
				MakeStep(0, 0, 120, 4, true, false, WobbleRate::Quarter), Rest(), Rest(), Rest(),
				MakeStep(0, 0, 116, 4, false, false, WobbleRate::Eighth), Rest(), Rest(), Rest(),
				MakeStep(1, 0, 118, 4, true, false, WobbleRate::Quarter), Rest(), Rest(), Rest(),
				MakeStep(0, 0, 120, 2, true, false, WobbleRate::EighthTriplet), Rest(), MakeStep(4, 0, 114, 2, true, false, WobbleRate::Sixteenth), Rest()
			});
			pack.bassPool[1] = MakeMelodic16({
				MakeStep(0, 0, 122, 3, true, false, WobbleRate::Eighth), Rest(), Rest(),
				MakeStep(1, 0, 116, 3, false, false, WobbleRate::EighthTriplet), Rest(), Rest(),
				MakeStep(0, 0, 118, 2, true, false, WobbleRate::Sixteenth), Rest(),
				MakeStep(0, 0, 120, 4, true, false, WobbleRate::Quarter), Rest(), Rest(), Rest(),
				MakeStep(4, 0, 118, 2, false, false, WobbleRate::EighthTriplet), Rest(),
				MakeStep(1, 0, 122, 2, true, false, WobbleRate::Sixteenth), Rest()
			});
			pack.bassPool[2] = MakeMelodic16({
				MakeStep(0, 0, 122, 4, true, false, WobbleRate::EighthTriplet), Rest(), Rest(), Rest(),
				MakeStep(1, 0, 118, 2, true, false, WobbleRate::Sixteenth), Rest(),
				MakeStep(0, 0, 116, 2, false, false, WobbleRate::Eighth), Rest(),
				MakeStep(0, 0, 120, 4, true, false, WobbleRate::Eighth), Rest(), Rest(), Rest(),
				MakeStep(4, 0, 118, 2, true, false, WobbleRate::Sixteenth), Rest(),
				MakeStep(1, 0, 122, 2, true, false, WobbleRate::EighthTriplet), Rest()
			});
			pack.bassPool[3] = MakeMelodic16({
				MakeStep(0, 0, 124, 2, true, false, WobbleRate::Sixteenth), Rest(),
				MakeStep(1, 0, 120, 2, true, false, WobbleRate::EighthTriplet), Rest(),
				MakeStep(0, 0, 122, 4, true, false, WobbleRate::Eighth), Rest(), Rest(), Rest(),
				MakeStep(4, 0, 124, 3, true, false, WobbleRate::Sixteenth), Rest(), Rest(),
				MakeStep(1, 0, 122, 3, false, false, WobbleRate::EighthTriplet), Rest(), Rest(),
				MakeStep(6, 0, 120, 2, true, false, WobbleRate::Quarter), Rest()
			});
			pack.bassPool[4] = MakeMelodic16({
				MakeStep(0, 0, 124, 4, true, false, WobbleRate::Sixteenth), Rest(), Rest(), Rest(),
				MakeStep(0, 0, 118, 2, false, false, WobbleRate::Quarter), Rest(),
				MakeStep(1, 0, 122, 2, true, false, WobbleRate::Eighth), Rest(),
				MakeStep(3, 0, 120, 4, true, false, WobbleRate::EighthTriplet), Rest(), Rest(), Rest(),
				MakeStep(1, 0, 124, 4, true, false, WobbleRate::Sixteenth), Rest(), Rest(), Rest()
			});
			pack.bassPool[5] = MakeMelodic16({
				MakeStep(0, 0, 124, 6, true, false, WobbleRate::Eighth), Rest(), Rest(), Rest(), Rest(), Rest(),
				MakeStep(1, 0, 122, 2, true, false, WobbleRate::Sixteenth), Rest(),
				MakeStep(0, 0, 122, 4, true, false, WobbleRate::EighthTriplet), Rest(), Rest(), Rest(),
				MakeStep(4, 0, 120, 2, false, false, WobbleRate::Quarter), Rest(),
				MakeStep(1, 0, 124, 2, true, false, WobbleRate::Sixteenth), Rest()
			});

			// 6 4-Bar Call-and-Response Dubstep Storytelling Leads (64 steps)
			pack.leadPool[0] = MakeMelodic64Bars(
				{ MakeStep(0, 1, 92, 3, true), Rest(), Rest(), Rest(), MakeStep(1, 1, 90, 2), Rest(), MakeStep(4, 0, 88, 2), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ Rest(), Rest(), MakeStep(0, 1, 90, 2), Rest(), MakeStep(6, 0, 86, 2), Rest(), MakeStep(1, 0, 90, 3, true), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ MakeStep(0, 1, 96, 2, true), Rest(), MakeStep(1, 1, 98, 2, true), Rest(), MakeStep(4, 1, 96, 3), Rest(), Rest(), Rest(), MakeStep(1, 1, 92, 2), Rest(), MakeStep(0, 1, 90, 2), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ MakeStep(4, 0, 92, 2), Rest(), MakeStep(1, 0, 94, 2, true), Rest(), MakeStep(0, 1, 96, 4, true), Rest(), Rest(), Rest(), Rest(), Rest(), MakeStep(6, 0, 88, 2), Rest(), Rest(), Rest(), Rest(), Rest() }
			);
			pack.leadPool[1] = MakeMelodic64Bars(
				{ MakeStep(0, 1, 94, 2, true), Rest(), MakeStep(1, 1, 90, 1), Rest(), MakeStep(4, 1, 98, 3, true), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ Rest(), Rest(), MakeStep(0, 1, 92, 2), Rest(), MakeStep(6, 0, 88, 2), Rest(), MakeStep(4, 0, 90, 2), Rest(), MakeStep(1, 0, 92, 3), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ MakeStep(1, 1, 98, 2, true), Rest(), MakeStep(4, 1, 100, 2, true), Rest(), MakeStep(5, 1, 96, 2), Rest(), MakeStep(4, 1, 94, 2), Rest(), Rest(), Rest(), MakeStep(1, 1, 92, 2), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ MakeStep(0, 1, 96, 2, true), Rest(), MakeStep(6, 0, 90, 2), Rest(), MakeStep(1, 0, 94, 2, true), Rest(), MakeStep(0, 1, 98, 4, true), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() }
			);
			pack.leadPool[2] = MakeMelodic64Bars(
				{ MakeStep(1, 1, 96, 2, true), Rest(), MakeStep(0, 1, 90, 2), Rest(), MakeStep(4, 0, 88, 3), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ Rest(), Rest(), MakeStep(6, 0, 92, 2), Rest(), MakeStep(0, 1, 96, 2, true), Rest(), Rest(), MakeStep(1, 0, 90, 2), MakeStep(4, 0, 92, 3), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ MakeStep(4, 1, 100, 2, true), Rest(), MakeStep(1, 1, 96, 2), Rest(), MakeStep(0, 1, 94, 2), Rest(), MakeStep(6, 0, 90, 2), Rest(), MakeStep(1, 1, 98, 3, true), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ MakeStep(0, 1, 96, 2), Rest(), MakeStep(4, 0, 92, 2), Rest(), MakeStep(1, 0, 94, 2, true), Rest(), MakeStep(0, 0, 96, 4), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() }
			);
			pack.leadPool[3] = MakeMelodic64Bars(
				{ MakeStep(0, 1, 96, 2, true), MakeStep(4, 1, 94, 1), MakeStep(1, 1, 98, 2), Rest(), MakeStep(6, 0, 92, 2), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ Rest(), Rest(), MakeStep(4, 0, 90, 2), Rest(), MakeStep(1, 1, 96, 2, true), Rest(), MakeStep(0, 1, 94, 3), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ MakeStep(0, 1, 98, 2, true), Rest(), MakeStep(1, 1, 96, 1), MakeStep(4, 1, 100, 2, true), Rest(), MakeStep(5, 1, 98, 2), Rest(), MakeStep(4, 1, 94, 2), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ MakeStep(1, 1, 96, 2, true), Rest(), MakeStep(0, 1, 94, 2), Rest(), MakeStep(4, 0, 92, 2), Rest(), MakeStep(1, 0, 94, 2, true), Rest(), MakeStep(0, 1, 98, 4), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() }
			);
			pack.leadPool[4] = MakeMelodic64Bars(
				{ MakeStep(4, 1, 96, 3, true), Rest(), Rest(), Rest(), MakeStep(1, 1, 94, 2), Rest(), MakeStep(0, 1, 92, 2), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ Rest(), Rest(), MakeStep(3, 1, 94, 2), Rest(), MakeStep(1, 1, 96, 2, true), Rest(), MakeStep(0, 1, 92, 3), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ MakeStep(5, 1, 100, 2, true), Rest(), MakeStep(4, 1, 96, 2), Rest(), MakeStep(1, 1, 98, 2, true), Rest(), MakeStep(0, 1, 94, 2), Rest(), Rest(), MakeStep(6, 0, 90, 2), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ MakeStep(1, 1, 96, 2, true), Rest(), MakeStep(4, 0, 92, 2), Rest(), MakeStep(1, 0, 94, 2), Rest(), MakeStep(0, 1, 98, 4, true), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() }
			);
			pack.leadPool[5] = MakeMelodic64Bars(
				{ MakeStep(0, 1, 94, 2, true), Rest(), MakeStep(3, 1, 96, 2), Rest(), MakeStep(1, 1, 94, 2), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ Rest(), Rest(), MakeStep(4, 0, 92, 2), Rest(), MakeStep(6, 0, 90, 2), Rest(), MakeStep(1, 0, 94, 3, true), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ MakeStep(0, 1, 98, 2, true), Rest(), MakeStep(4, 1, 102, 2, true), Rest(), MakeStep(1, 1, 98, 2), Rest(), MakeStep(3, 1, 96, 2), Rest(), MakeStep(0, 1, 94, 2), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ MakeStep(6, 0, 92, 2), Rest(), MakeStep(4, 0, 94, 2), Rest(), MakeStep(1, 0, 96, 2, true), Rest(), MakeStep(0, 1, 98, 4, true), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() }
			);

			// 6 Progressions
			pack.progPool[0] = MakeProg({ 0, 5, 1, 0, 0, 0, 0, 0 }, 3, 2);
			pack.progPool[1] = MakeProg({ 0, 1, 5, 6, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[2] = MakeProg({ 0, 6, 1, 0, 0, 0, 0, 0 }, 3, 2);
			pack.progPool[3] = MakeProg({ 0, 3, 5, 1, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[4] = MakeProg({ 0, 1, 3, 6, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[5] = MakeProg({ 0, 5, 6, 1, 0, 0, 0, 0 }, 4, 2);

			for (size_t i = 0; i < 3; ++i) {
				SectionArrangement& s = pack.sections[i];
				s.drums = pack.drumPool[i];
				s.bass = pack.bassPool[i];
				s.lead = pack.leadPool[i];
				s.progression = pack.progPool[i];
				s.halfTimeFeel = true;
				s.drumFillMode = 3;
				s.filterOpenness = (i == 0) ? 0.56f : ((i == 1) ? 0.72f : 0.80f);
			}

			// BreakdownTension
			{
				SectionArrangement& s = pack.sections[static_cast<size_t>(SongSection::BreakdownTension)];
				s.drums = MakeKit2(
					MakeDrumTrack16(kRimshot,   { 78, 0, 0, 0, 0, 0, 0, 0, 82, 0, 0, 0, 0, 0, 88, 0 }),
					MakeDrumTrack16(kClosedHat, { 0, 0, 0, 0, 56, 0, 0, 0, 0, 0, 0, 0, 64, 0, 74, 82 })
				);
				s.bass = MakeMelodic16({
					MakeStep(0, 0, 84, 12, false, false, WobbleRate::Quarter), Rest(), Rest(), Rest(),
					Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest()
				});
				s.lead = MakeMelodic16({
					MakeStep(0, 1, 88, 3), Rest(), Rest(), Rest(), Rest(), Rest(), MakeStep(1, 1, 84, 3), Rest(),
					Rest(), Rest(), MakeStep(4, 0, 82, 3), Rest(), Rest(), Rest(), MakeStep(1, 1, 90, 2, true), Rest()
				});
				s.progression = MakeProg({ 0, 1, 0, 0, 0, 0, 0, 0 }, 2, 1);
				s.halfTimeFeel = true;
				s.drumFillMode = 1;
				s.filterOpenness = 0.22f;
			}

			// BreakdownDrop
			{
				SectionArrangement& s = pack.sections[static_cast<size_t>(SongSection::BreakdownDrop)];
				s.drums = MakeKit5(
					MakeDrumTrack16(kKick,      { 127, 0, 0, 114, 0, 0, 0, 0, 0, 0, 124, 0, 0, 0, 110, 0 }),
					MakeDrumTrack16(kSnare,     { 0, 0, 0, 0, 0, 0, 0, 0, 127, 0, 0, 0, 0, 0, 72, 86 }),
					MakeDrumTrack16(kClosedHat, { 98, 72, 92, 74, 98, 72, 92, 74, 98, 72, 92, 74, 98, 76, 98, 86 }),
					MakeDrumTrack16(kOpenHat,   { 0, 0, 0, 0, 0, 0, 104, 0, 0, 0, 0, 0, 0, 0, 108, 0 }),
					MakeDrumTrack16(kCrash,     { 118, 0, 0, 0, 0, 0, 0, 0, 108, 0, 0, 0, 0, 0, 0, 0 })
				);
				s.bass = MakeMelodic16({
					MakeStep(0, 0, 126, 4, true, false, WobbleRate::Quarter), Rest(), Rest(), Rest(),
					MakeStep(0, 0, 124, 4, true, false, WobbleRate::Eighth), Rest(), Rest(), Rest(),
					MakeStep(1, 0, 126, 4, true, false, WobbleRate::EighthTriplet), Rest(), Rest(), Rest(),
					MakeStep(0, 0, 126, 2, true, false, WobbleRate::Sixteenth), Rest(),
					MakeStep(4, 0, 124, 2, true, false, WobbleRate::Sixteenth), Rest()
				});
				s.lead = MakeMelodic16({
					MakeStep(0, 1, 106, 2, true), Rest(), MakeStep(1, 1, 98, 1), Rest(),
					MakeStep(0, 1, 102, 2), Rest(), MakeStep(4, 0, 96, 1), Rest(),
					MakeStep(1, 1, 108, 2, true), Rest(), MakeStep(0, 1, 98, 1), Rest(),
					MakeStep(4, 0, 100, 1), MakeStep(1, 0, 98, 1), MakeStep(0, 1, 108, 2, true), Rest()
				});
				s.progression = MakeProg({ 0, 5, 1, 0, 0, 0, 0, 0 }, 3, 2);
				s.halfTimeFeel = true;
				s.drumFillMode = 3;
				s.filterOpenness = 0.98f;
			}

			// 4 Arp Motifs
			pack.arpMotifs[0] = MakeMelodic16({
				MakeStep(0, 1, 102, 1, true), MakeStep(1, 1, 94, 1), MakeStep(4, 0, 98, 1), MakeStep(0, 1, 92, 1),
				MakeStep(0, 1, 104, 1, true), MakeStep(4, 0, 94, 1), MakeStep(1, 0, 96, 1), MakeStep(0, 0, 92, 1),
				MakeStep(0, 1, 102, 1, true), MakeStep(1, 1, 96, 1), MakeStep(6, 0, 94, 1), MakeStep(4, 0, 92, 1),
				MakeStep(1, 1, 104, 1, true), MakeStep(0, 1, 96, 1), MakeStep(4, 0, 98, 1), MakeStep(1, 0, 94, 1)
			});
			pack.arpMotifs[1] = MakeMelodic16({
				MakeStep(0, 0, 100, 2), Rest(), MakeStep(0, 1, 104, 1, true), MakeStep(1, 1, 98, 1),
				Rest(), MakeStep(4, 0, 96, 2), MakeStep(0, 1, 100, 1), Rest(),
				MakeStep(1, 0, 98, 2), Rest(), MakeStep(1, 1, 106, 1, true), MakeStep(0, 1, 96, 1),
				Rest(), MakeStep(6, 0, 94, 2), MakeStep(4, 0, 98, 2), Rest()
			});
			pack.arpMotifs[2] = MakeMelodic16({
				MakeStep(4, 1, 102, 1, true), MakeStep(1, 1, 96, 1), MakeStep(0, 1, 94, 1), MakeStep(4, 1, 102, 1, true),
				MakeStep(1, 1, 96, 1), MakeStep(0, 1, 94, 1), MakeStep(6, 0, 98, 1), MakeStep(4, 0, 92, 1),
				MakeStep(1, 0, 96, 1), MakeStep(4, 1, 104, 1, true), MakeStep(1, 1, 98, 1), MakeStep(0, 1, 96, 1),
				MakeStep(1, 1, 102, 1), MakeStep(0, 1, 96, 1), MakeStep(4, 0, 98, 1), MakeStep(1, 0, 100, 1)
			});
			pack.arpMotifs[3] = MakeMelodic16({
				MakeStep(0, 1, 104, 1, true), Rest(), MakeStep(4, 1, 100, 1), MakeStep(1, 1, 96, 1),
				Rest(), MakeStep(0, 1, 98, 1), MakeStep(6, 0, 94, 1), Rest(),
				MakeStep(1, 1, 106, 1, true), Rest(), MakeStep(4, 0, 96, 1), MakeStep(1, 0, 94, 1),
				MakeStep(0, 0, 98, 1), MakeStep(1, 0, 100, 1), MakeStep(4, 0, 102, 1), MakeStep(0, 1, 108, 1, true)
			});

			// 3 Fills
			pack.fills[0].drums = MakeKit4(
				MakeDrumTrack16(kKick,      { 127, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 }),
				MakeDrumTrack16(kSnare,     { 0, 0, 0, 0, 0, 0, 0, 0, 124, 0, 96, 0, 106, 112, 118, 126 }),
				MakeDrumTrack16(kCrash,     { 116, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 }),
				MakeDrumTrack16(kClosedHat, { 88, 0, 72, 0, 88, 0, 72, 0, 0, 0, 0, 0, 0, 0, 0, 0 })
			);
			pack.fills[0].riff = MakeMelodic16({
				MakeStep(0, 0, 124, 4, true, false, WobbleRate::Eighth), Rest(), Rest(), Rest(),
				MakeStep(1, 0, 120, 4, true, false, WobbleRate::EighthTriplet), Rest(), Rest(), Rest(),
				MakeStep(0, 0, 122, 2, true, false, WobbleRate::Sixteenth), Rest(), MakeStep(1, 0, 122, 2, true, false, WobbleRate::Sixteenth), Rest(),
				MakeStep(4, 0, 124, 2, true, false, WobbleRate::Sixteenth), Rest(), MakeStep(1, 0, 126, 2, true, false, WobbleRate::Sixteenth), Rest()
			});
			pack.fills[1].drums = MakeKit4(
				MakeDrumTrack16(kKick,    { 127, 0, 0, 112, 0, 0, 114, 0, 0, 0, 0, 0, 118, 0, 122, 0 }),
				MakeDrumTrack16(kSnare,   { 0, 0, 0, 0, 0, 0, 0, 0, 126, 0, 104, 0, 0, 114, 0, 126 }),
				MakeDrumTrack16(kRimshot, { 0, 0, 0, 0, 0, 0, 0, 0, 0, 92, 0, 98, 0, 0, 0, 0 }),
				MakeDrumTrack16(kCrash,   { 114, 0, 0, 0, 0, 0, 0, 0, 108, 0, 0, 0, 0, 0, 0, 0 })
			);
			pack.fills[1].riff = MakeMelodic16({
				MakeStep(0, 0, 122, 3, true, false, WobbleRate::Quarter), Rest(), Rest(),
				MakeStep(1, 0, 118, 3, false, false, WobbleRate::Eighth), Rest(), Rest(),
				MakeStep(4, 0, 120, 2, true, false, WobbleRate::EighthTriplet), Rest(),
				MakeStep(0, 0, 124, 4, true, false, WobbleRate::Sixteenth), Rest(), Rest(), Rest(),
				MakeStep(1, 0, 124, 2, true, false, WobbleRate::Sixteenth), Rest(), MakeStep(4, 0, 126, 2, true, false, WobbleRate::Sixteenth), Rest()
			});
			pack.fills[2].drums = MakeKit4(
				MakeDrumTrack16(kKick,    { 127, 0, 0, 0, 0, 0, 116, 0, 0, 0, 118, 0, 0, 0, 124, 0 }),
				MakeDrumTrack16(kSnare,   { 0, 0, 0, 0, 0, 0, 0, 0, 126, 110, 0, 114, 120, 122, 125, 127 }),
				MakeDrumTrack16(kOpenHat, { 0, 0, 96, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 }),
				MakeDrumTrack16(kCrash,   { 116, 0, 0, 0, 0, 0, 0, 0, 112, 0, 0, 0, 0, 0, 0, 0 })
			);
			pack.fills[2].riff = MakeMelodic16({
				MakeStep(0, 0, 124, 2, true, false, WobbleRate::Sixteenth), Rest(), MakeStep(4, 0, 120, 2, true, false, WobbleRate::Eighth), Rest(),
				MakeStep(1, 0, 122, 4, true, false, WobbleRate::EighthTriplet), Rest(), Rest(), Rest(),
				MakeStep(0, 0, 126, 4, true, false, WobbleRate::Sixteenth), Rest(), Rest(), Rest(),
				MakeStep(6, 0, 124, 2, true, false, WobbleRate::Eighth), Rest(), MakeStep(1, 0, 126, 2, true, false, WobbleRate::Sixteenth), Rest()
			});

			// 3 1-Bar Bass Spotlight Fills (wobble chop & LFO rate switch runs)
			pack.bassFills[0] = MakeMelodic16({
				MakeStep(0, 0, 125, 2, true, false, WobbleRate::Eighth), Rest(), MakeStep(1, 0, 122, 2, true, false, WobbleRate::EighthTriplet), Rest(),
				MakeStep(4, 0, 124, 2, true, false, WobbleRate::Sixteenth), Rest(), MakeStep(0, 1, 122, 2, true, false, WobbleRate::Sixteenth), Rest(),
				MakeStep(1, 0, 124, 2, true, false, WobbleRate::EighthTriplet), Rest(), MakeStep(6, 0, 120, 2, true, false, WobbleRate::Eighth), Rest(),
				MakeStep(0, 0, 126, 2, true, false, WobbleRate::Sixteenth), Rest(), MakeStep(1, 0, 127, 2, true, false, WobbleRate::Sixteenth), Rest()
			});
			pack.bassFills[1] = MakeMelodic16({
				MakeStep(0, 0, 124, 3, true, false, WobbleRate::Quarter), Rest(), Rest(), MakeStep(4, 0, 122, 1, true, false, WobbleRate::Sixteenth),
				MakeStep(1, 0, 124, 2, true, false, WobbleRate::Eighth), Rest(), MakeStep(0, 1, 124, 2, true, false, WobbleRate::EighthTriplet), Rest(),
				MakeStep(6, 0, 122, 2, true, false, WobbleRate::Sixteenth), Rest(), MakeStep(4, 0, 124, 2, true, false, WobbleRate::Sixteenth), Rest(),
				MakeStep(1, 0, 126, 2, true, false, WobbleRate::EighthTriplet), Rest(), MakeStep(0, 0, 127, 2, true, false, WobbleRate::Sixteenth), Rest()
			});
			pack.bassFills[2] = MakeMelodic16({
				MakeStep(0, 0, 126, 2, true, false, WobbleRate::Sixteenth), Rest(), MakeStep(0, 1, 122, 1, true, false, WobbleRate::Sixteenth), MakeStep(1, 0, 120, 1, false, false, WobbleRate::Eighth),
				MakeStep(4, 0, 124, 2, true, false, WobbleRate::EighthTriplet), Rest(), MakeStep(6, 0, 122, 2, true, false, WobbleRate::Eighth), Rest(),
				MakeStep(0, 0, 125, 2, true, false, WobbleRate::Sixteenth), Rest(), MakeStep(1, 0, 124, 2, true, false, WobbleRate::Sixteenth), Rest(),
				MakeStep(4, 0, 126, 2, true, false, WobbleRate::EighthTriplet), Rest(), MakeStep(0, 1, 127, 2, true, false, WobbleRate::Sixteenth), Rest()
			});

			// 3 1-Bar Lead Spotlight Fills (screeching metallic synth runs)
			pack.leadFills[0] = MakeMelodic16({
				MakeStep(0, 1, 118, 1, true), MakeStep(1, 1, 116, 1), MakeStep(4, 1, 122, 1, true), Rest(),
				MakeStep(0, 2, 124, 2, true), Rest(), MakeStep(6, 1, 118, 1), MakeStep(4, 1, 116, 1),
				MakeStep(1, 1, 120, 1, true), MakeStep(4, 1, 122, 1), MakeStep(0, 2, 124, 1, true), MakeStep(1, 2, 126, 1, true),
				MakeStep(4, 2, 126, 1, true), MakeStep(1, 2, 120, 1), MakeStep(0, 2, 124, 1), MakeStep(1, 2, 127, 2, true)
			});
			pack.leadFills[1] = MakeMelodic16({
				MakeStep(1, 2, 122, 1, true), MakeStep(0, 2, 116, 1), MakeStep(6, 1, 114, 1), MakeStep(4, 1, 120, 1, true),
				MakeStep(1, 1, 116, 1), Rest(), MakeStep(4, 1, 118, 1), MakeStep(6, 1, 122, 1, true),
				MakeStep(0, 2, 124, 1, true), MakeStep(1, 2, 122, 1), MakeStep(4, 2, 126, 1, true), MakeStep(1, 2, 120, 1),
				MakeStep(0, 2, 124, 1, true), MakeStep(6, 1, 120, 1), MakeStep(1, 2, 125, 1), MakeStep(0, 2, 127, 2, true)
			});
			pack.leadFills[2] = MakeMelodic16({
				MakeStep(0, 1, 118, 1, true), MakeStep(4, 1, 120, 1), MakeStep(1, 1, 116, 1), MakeStep(6, 1, 122, 1, true),
				MakeStep(4, 1, 118, 1), MakeStep(0, 2, 124, 1, true), MakeStep(1, 2, 122, 1), Rest(),
				MakeStep(4, 1, 120, 1, true), MakeStep(6, 1, 122, 1), MakeStep(0, 2, 124, 1, true), MakeStep(1, 2, 126, 1, true),
				MakeStep(0, 2, 122, 1), MakeStep(4, 2, 126, 1, true), MakeStep(1, 2, 125, 1), MakeStep(0, 2, 127, 2, true)
			});

			// 3 Breakdowns
			pack.breakdowns[0].tension = pack.sections[static_cast<size_t>(SongSection::BreakdownTension)];
			pack.breakdowns[0].drop = pack.sections[static_cast<size_t>(SongSection::BreakdownDrop)];

			pack.breakdowns[1].tension = pack.breakdowns[0].tension;
			pack.breakdowns[1].tension.drums = MakeKit2(
				MakeDrumTrack16(kSnare,   { 0, 0, 0, 0, 0, 0, 0, 0, 92, 0, 0, 0, 104, 108, 114, 122 }),
				MakeDrumTrack16(kRimshot, { 82, 0, 0, 0, 86, 0, 0, 0, 0, 0, 96, 0, 0, 0, 0, 0 })
			);
			pack.breakdowns[1].tension.lead = pack.leadPool[3];
			pack.breakdowns[1].drop = pack.breakdowns[0].drop;
			pack.breakdowns[1].drop.drums = pack.drumPool[2];
			pack.breakdowns[1].drop.bass = pack.bassPool[2];
			pack.breakdowns[1].drop.progression = pack.progPool[1];

			pack.breakdowns[2].tension = pack.breakdowns[0].tension;
			pack.breakdowns[2].tension.drums = MakeKit2(
				MakeDrumTrack16(kOpenHat,   { 0, 0, 0, 0, 84, 0, 0, 0, 0, 0, 0, 0, 96, 0, 108, 0 }),
				MakeDrumTrack16(kClosedHat, { 68, 0, 72, 0, 0, 0, 78, 0, 84, 0, 90, 0, 0, 98, 0, 112 })
			);
			pack.breakdowns[2].tension.progression = pack.progPool[3];
			pack.breakdowns[2].drop = pack.breakdowns[0].drop;
			pack.breakdowns[2].drop.drums = pack.drumPool[3];
			pack.breakdowns[2].drop.bass = pack.bassPool[3];
			pack.breakdowns[2].drop.lead = pack.leadPool[3];
			pack.breakdowns[2].drop.progression = pack.progPool[3];

			// 3 Signature Breaks (2 bars = 32 steps)
			pack.signatureBreaks[0].name = "GROWL CHOP";
			pack.signatureBreaks[0].stopTimeHits = true;
			pack.signatureBreaks[0].filterSweepStart = 0.65f;
			pack.signatureBreaks[0].filterSweepEnd = 1.0f;
			pack.signatureBreaks[0].drums = MakeKit5(
				MakeDrumTrack32(kKick,      { 0, 0, 0, 0, 127, 0, 0, 0, 0, 0, 122, 0, 0, 0, 114, 0 },
											{ 127, 0, 0, 114, 0, 0, 0, 0, 0, 0, 124, 0, 0, 0, 0, 0 }),
				MakeDrumTrack32(kSnare,     { 0, 0, 0, 0, 0, 0, 0, 0, 127, 0, 0, 0, 0, 0, 86, 104 },
											{ 0, 0, 0, 0, 0, 0, 0, 0, 127, 0, 0, 0, 112, 0, 118, 126 }),
				MakeDrumTrack32(kCrash,     { 0, 0, 0, 0, 120, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
											{ 120, 0, 0, 0, 0, 0, 0, 0, 112, 0, 0, 0, 0, 0, 0, 0 }),
				MakeDrumTrack32(kClosedHat, { 0, 0, 0, 0, 92, 0, 74, 0, 92, 0, 74, 0, 92, 0, 80, 0 },
											{ 94, 70, 90, 72, 94, 70, 90, 72, 94, 70, 0, 0, 0, 0, 0, 0 }),
				MakeDrumTrack32(kOpenHat,   { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 102, 0, 0 },
											{ 0, 0, 0, 0, 0, 0, 104, 0, 0, 0, 0, 0, 0, 0, 0, 0 })
			);
			pack.signatureBreaks[0].riff = MakeMelodic32Bars(
				{ Rest(), Rest(), Rest(), Rest(),
				  MakeStep(0, 0, 127, 4, true, false, WobbleRate::EighthTriplet), Rest(), Rest(), Rest(),
				  MakeStep(1, 0, 124, 2, true, false, WobbleRate::Sixteenth), Rest(), MakeStep(4, 0, 122, 2, true, false, WobbleRate::Sixteenth), Rest(),
				  MakeStep(0, 0, 126, 2, true, false, WobbleRate::Eighth), Rest(), MakeStep(1, 0, 126, 2, true, false, WobbleRate::Sixteenth), Rest() },
				{ MakeStep(0, 0, 127, 4, true, false, WobbleRate::Quarter), Rest(), Rest(), Rest(),
				  MakeStep(1, 0, 124, 4, true, false, WobbleRate::EighthTriplet), Rest(), Rest(), Rest(),
				  MakeStep(0, 0, 126, 2, true, false, WobbleRate::Sixteenth), Rest(), MakeStep(4, 0, 124, 2, true, false, WobbleRate::Sixteenth), Rest(),
				  MakeStep(1, 0, 127, 2, true, false, WobbleRate::Sixteenth), Rest(), MakeStep(0, 0, 126, 2, true, false, WobbleRate::Sixteenth), Rest() }
			);
			pack.signatureBreaks[0].lead = MakeMelodic32Bars(
				{ Rest(), Rest(), Rest(), Rest(), MakeStep(0, 1, 108, 2, true), Rest(), MakeStep(1, 1, 104, 2), Rest(),
				  Rest(), Rest(), MakeStep(4, 0, 100, 2), Rest(), MakeStep(1, 1, 106, 2, true), Rest(), Rest(), Rest() },
				{ MakeStep(0, 1, 108, 2, true), Rest(), MakeStep(1, 1, 102, 2), Rest(),
				  MakeStep(4, 1, 106, 2, true), Rest(), Rest(), Rest(),
				  MakeStep(0, 1, 102, 2), Rest(), MakeStep(1, 0, 100, 2), Rest(),
				  MakeStep(4, 0, 104, 2), Rest(), MakeStep(0, 1, 108, 2, true), Rest() }
			);

			pack.signatureBreaks[1].name = "WOBBLE SWITCH";
			pack.signatureBreaks[1].filterSweepStart = 0.62f;
			pack.signatureBreaks[1].filterSweepEnd = 1.0f;
			pack.signatureBreaks[1].drums = MakeKit5(
				MakeDrumTrack32(kKick,      { 127, 0, 0, 114, 0, 0, 118, 0, 0, 0, 124, 0, 0, 0, 0, 0 },
											{ 127, 0, 0, 0, 0, 0, 118, 0, 0, 0, 0, 0, 0, 0, 0, 0 }),
				MakeDrumTrack32(kSnare,     { 0, 0, 0, 0, 0, 0, 0, 0, 127, 0, 0, 0, 0, 96, 0, 106 },
											{ 0, 0, 0, 0, 0, 0, 0, 0, 127, 0, 114, 118, 122, 124, 126, 127 }),
				MakeDrumTrack32(kClosedHat, { 92, 68, 88, 70, 92, 68, 88, 70, 92, 68, 88, 70, 92, 70, 96, 78 },
											{ 94, 72, 92, 74, 94, 72, 92, 74, 0, 0, 0, 0, 0, 0, 0, 0 }),
				MakeDrumTrack32(kOpenHat,   { 0, 0, 0, 0, 0, 0, 98, 0, 0, 0, 0, 0, 0, 0, 104, 0 },
											{ 0, 0, 0, 0, 0, 0, 102, 0, 0, 0, 0, 0, 0, 0, 0, 0 }),
				MakeDrumTrack32(kCrash,     { 118, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
											{ 118, 0, 0, 0, 0, 0, 0, 0, 114, 0, 0, 0, 0, 0, 0, 0 })
			);
			pack.signatureBreaks[1].riff = MakeMelodic32Bars(
				{ MakeStep(0, 0, 124, 3, true, false, WobbleRate::EighthTriplet), Rest(), Rest(),
				  MakeStep(1, 0, 122, 3, true, false, WobbleRate::EighthTriplet), Rest(), Rest(),
				  MakeStep(0, 0, 124, 2, true, false, WobbleRate::Sixteenth), Rest(),
				  MakeStep(4, 0, 122, 4, true, false, WobbleRate::Sixteenth), Rest(), Rest(), Rest(),
				  MakeStep(1, 0, 126, 4, true, false, WobbleRate::EighthTriplet), Rest(), Rest(), Rest() },
				{ MakeStep(0, 0, 126, 4, true, false, WobbleRate::Sixteenth), Rest(), Rest(), Rest(),
				  MakeStep(1, 0, 124, 2, true, false, WobbleRate::EighthTriplet), Rest(), MakeStep(4, 0, 122, 2, true, false, WobbleRate::EighthTriplet), Rest(),
				  MakeStep(0, 0, 126, 2, true, false, WobbleRate::Sixteenth), Rest(), MakeStep(1, 0, 124, 2, true, false, WobbleRate::Sixteenth), Rest(),
				  MakeStep(4, 0, 126, 2, true, false, WobbleRate::Sixteenth), Rest(), MakeStep(1, 0, 127, 2, true, false, WobbleRate::Sixteenth), Rest() }
			);
			pack.signatureBreaks[1].lead = MakeMelodic32Bars(
				{ MakeStep(0, 1, 102, 2, true), Rest(), MakeStep(1, 1, 98, 2), Rest(),
				  MakeStep(4, 0, 96, 2), Rest(), MakeStep(6, 0, 94, 2), Rest(),
				  MakeStep(0, 1, 104, 2, true), Rest(), Rest(), Rest(),
				  MakeStep(1, 1, 102, 2), Rest(), MakeStep(4, 1, 106, 2, true), Rest() },
				{ MakeStep(0, 1, 104, 2, true), Rest(), MakeStep(1, 1, 102, 2), Rest(),
				  MakeStep(4, 1, 106, 2, true), Rest(), MakeStep(1, 1, 100, 2), Rest(),
				  MakeStep(0, 1, 108, 2, true), Rest(), MakeStep(4, 0, 104, 2), Rest(),
				  MakeStep(1, 1, 110, 2, true), Rest(), MakeStep(0, 2, 114, 2, true), Rest() }
			);

			pack.signatureBreaks[2].name = "GHOST DROP";
			pack.signatureBreaks[2].filterSweepStart = 0.24f;
			pack.signatureBreaks[2].filterSweepEnd = 1.0f;
			pack.signatureBreaks[2].drums = MakeKit5(
				MakeDrumTrack32(kKick,      { 118, 0, 0, 0, 0, 0, 0, 0, 0, 0, 104, 0, 0, 0, 0, 0 },
											{ 127, 0, 0, 116, 0, 0, 0, 0, 0, 0, 124, 0, 0, 114, 0, 0 }),
				MakeDrumTrack32(kRimshot,   { 84, 0, 0, 0, 0, 0, 78, 0, 0, 0, 0, 0, 96, 0, 104, 0 },
											{ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 }),
				MakeDrumTrack32(kSnare,     { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 114, 124 },
											{ 0, 0, 0, 0, 0, 0, 0, 0, 127, 0, 0, 0, 0, 0, 84, 96 }),
				MakeDrumTrack32(kOpenHat,   { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
											{ 0, 0, 0, 0, 0, 0, 106, 0, 0, 0, 0, 0, 0, 0, 110, 0 }),
				MakeDrumTrack32(kCrash,     { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
											{ 122, 0, 0, 0, 0, 0, 0, 0, 112, 0, 0, 0, 0, 0, 0, 0 })
			);
			pack.signatureBreaks[2].riff = MakeMelodic32Bars(
				{ MakeStep(0, 0, 96, 8, false, false, WobbleRate::Quarter), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(),
				  MakeStep(1, 0, 98, 6, false, false, WobbleRate::Eighth), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ MakeStep(0, 0, 127, 4, true, false, WobbleRate::Sixteenth), Rest(), Rest(), Rest(),
				  MakeStep(1, 0, 124, 4, true, false, WobbleRate::EighthTriplet), Rest(), Rest(), Rest(),
				  MakeStep(0, 0, 126, 2, true, false, WobbleRate::Sixteenth), Rest(), MakeStep(4, 0, 124, 2, true, false, WobbleRate::Eighth), Rest(),
				  MakeStep(1, 0, 126, 2, true, false, WobbleRate::Sixteenth), Rest(), MakeStep(6, 0, 122, 2, true, false, WobbleRate::EighthTriplet), Rest() }
			);
			pack.signatureBreaks[2].lead = MakeMelodic32Bars(
				{ MakeStep(0, 1, 90, 4), Rest(), Rest(), Rest(), Rest(), Rest(), MakeStep(1, 1, 88, 2), Rest(),
				  MakeStep(4, 0, 92, 4), Rest(), Rest(), Rest(), MakeStep(1, 1, 98, 2, true), Rest(), Rest(), Rest() },
				{ MakeStep(0, 1, 110, 2, true), Rest(), MakeStep(4, 1, 108, 2, true), Rest(),
				  MakeStep(1, 1, 102, 2), Rest(), MakeStep(0, 1, 100, 2), Rest(),
				  MakeStep(4, 0, 98, 2), Rest(), MakeStep(1, 0, 100, 2), Rest(),
				  MakeStep(0, 1, 108, 2, true), Rest(), Rest(), Rest() }
			);
		}

		void InitGrooveMetalPack(GenrePack& pack) noexcept {
			pack.id = GenreId::GrooveMetal;
			pack.name = "GROOVE METAL";
			pack.bpm = 126.0;
			pack.defaultKey = Key{ PitchClass::D, ScaleType::Phrygian };
			pack.breakdownTensionBars = 2;
			pack.breakdownDropBars = 6;
			pack.defaultHalfTimeFeel = false;

			// 6 Drum Grooves
			pack.drumPool[0] = MakeKit5(
				MakeDrumTrack16(kKick,      { 126, 0, 114, 118, 0, 0, 116, 0, 124, 0, 114, 118, 0, 0, 120, 108 }),
				MakeDrumTrack16(kSnare,     { 0, 0, 0, 0, 124, 0, 0, 0, 0, 0, 0, 0, 126, 0, 0, 58 }),
				MakeDrumTrack16(kRide,      { 94, 0, 82, 0, 96, 0, 82, 0, 94, 0, 82, 0, 96, 0, 84, 0 }),
				MakeDrumTrack16(kCrash,     { 114, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 }),
				MakeDrumTrack16(kClosedHat, { 0, 56, 0, 62, 0, 56, 0, 62, 0, 56, 0, 62, 0, 56, 0, 68 })
			);
			pack.drumPool[1] = MakeKit5(
				MakeDrumTrack16(kKick,    { 126, 110, 118, 0, 0, 0, 122, 108, 124, 0, 116, 112, 0, 0, 120, 110 }),
				MakeDrumTrack16(kSnare,   { 0, 0, 0, 0, 126, 0, 0, 0, 0, 0, 0, 0, 127, 0, 62, 0 }),
				MakeDrumTrack16(kCrash,   { 116, 0, 0, 0, 0, 0, 0, 0, 108, 0, 0, 0, 0, 0, 0, 0 }),
				MakeDrumTrack16(kRide,    { 0, 0, 88, 0, 94, 0, 88, 0, 0, 0, 88, 0, 94, 0, 88, 0 }),
				MakeDrumTrack16(kOpenHat, { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 92, 0 })
			);
			pack.drumPool[2] = MakeKit4(
				MakeDrumTrack16(kKick,  { 127, 0, 114, 0, 118, 0, 116, 112, 0, 118, 0, 0, 122, 110, 0, 116 }),
				MakeDrumTrack16(kSnare, { 0, 0, 0, 0, 124, 0, 0, 0, 0, 0, 122, 0, 127, 0, 0, 68 }),
				MakeDrumTrack16(kCrash, { 116, 0, 0, 0, 0, 0, 0, 0, 0, 0, 112, 0, 0, 0, 0, 0 }),
				MakeDrumTrack16(kRide,  { 92, 0, 88, 0, 92, 0, 88, 0, 92, 0, 0, 0, 94, 0, 90, 0 })
			);
			pack.drumPool[3] = MakeKit5(
				MakeDrumTrack16(kKick,    { 127, 0, 118, 0, 0, 116, 122, 0, 126, 0, 116, 118, 0, 0, 124, 114 }),
				MakeDrumTrack16(kSnare,   { 0, 0, 0, 0, 126, 0, 0, 62, 0, 0, 0, 0, 127, 0, 112, 0 }),
				MakeDrumTrack16(kRide,    { 96, 0, 86, 0, 96, 0, 86, 0, 96, 0, 86, 0, 96, 0, 90, 0 }),
				MakeDrumTrack16(kCrash,   { 118, 0, 0, 0, 0, 0, 0, 0, 112, 0, 0, 0, 0, 0, 0, 0 }),
				MakeDrumTrack16(kOpenHat, { 0, 0, 0, 0, 0, 0, 94, 0, 0, 0, 0, 0, 0, 0, 96, 0 })
			);
			pack.drumPool[4] = MakeKit4(
				MakeDrumTrack16(kKick,  { 127, 112, 0, 120, 0, 0, 124, 0, 0, 116, 122, 0, 126, 112, 0, 118 }),
				MakeDrumTrack16(kSnare, { 0, 0, 0, 0, 126, 0, 0, 0, 124, 0, 0, 0, 0, 0, 126, 0 }),
				MakeDrumTrack16(kCrash, { 118, 0, 0, 0, 0, 0, 114, 0, 0, 0, 116, 0, 0, 0, 0, 0 }),
				MakeDrumTrack16(kRide,  { 94, 0, 86, 0, 94, 0, 86, 0, 94, 0, 86, 0, 94, 0, 90, 0 })
			);
			pack.drumPool[5] = MakeKit4(
				MakeDrumTrack16(kKick,  { 127, 0, 0, 118, 124, 112, 0, 120, 0, 0, 122, 0, 126, 114, 120, 0 }),
				MakeDrumTrack16(kSnare, { 0, 0, 0, 0, 126, 0, 0, 0, 0, 0, 0, 0, 127, 0, 92, 114 }),
				MakeDrumTrack16(kCrash, { 120, 0, 0, 0, 112, 0, 0, 0, 116, 0, 0, 0, 0, 0, 0, 0 }),
				MakeDrumTrack16(kClosedHat, { 84, 0, 88, 0, 84, 0, 88, 0, 84, 0, 88, 0, 84, 0, 92, 0 })
			);

			// 6 Rhythm Guitar Riffs
			pack.bassPool[0] = MakeMelodic16({
				MakeStep(0, 0, 118, 1, true,  true), Rest(), MakeStep(0, 0, 108, 1, false, true), MakeStep(0, 0, 114, 1, true,  true),
				MakeStep(1, 0, 124, 2, true,  false), Rest(), MakeStep(0, 0, 112, 1, false, true), Rest(),
				MakeStep(3, 0, 124, 2, true,  false), Rest(), MakeStep(0, 0, 110, 1, false, true), MakeStep(0, 0, 114, 1, true,  true),
				MakeStep(6, 0, 122, 2, true,  false), Rest(), MakeStep(0, 0, 114, 1, true,  true), MakeStep(1, 0, 112, 1, false, true)
			});
			pack.bassPool[1] = MakeMelodic16({
				MakeStep(0, 0, 120, 1, true,  true), MakeStep(0, 0, 104, 1, false, true), MakeStep(0, 0, 114, 1, true,  true), Rest(),
				MakeStep(1, 0, 124, 2, true,  false), Rest(), MakeStep(0, 0, 114, 1, false, true), MakeStep(0, 0, 104, 1, false, true),
				MakeStep(0, 0, 120, 1, true,  true), Rest(), MakeStep(5, 0, 122, 2, true,  false), Rest(),
				MakeStep(4, 0, 124, 2, true,  false), Rest(), MakeStep(0, 0, 116, 1, true,  true), MakeStep(1, 0, 118, 1, true,  true)
			});
			pack.bassPool[2] = MakeMelodic16({
				MakeStep(0, 0, 122, 1, true,  true), Rest(), MakeStep(0, 0, 112, 1, false, true), MakeStep(1, 0, 122, 1, true,  false),
				MakeStep(0, 0, 114, 1, false, true), Rest(), MakeStep(0, 0, 116, 1, true,  true), MakeStep(0, 0, 108, 1, false, true),
				MakeStep(3, 0, 124, 2, true,  false), Rest(), MakeStep(1, 0, 124, 2, true,  false), Rest(),
				MakeStep(0, 0, 118, 1, true,  true), MakeStep(0, 0, 108, 1, false, true), MakeStep(6, 0, 122, 1, true,  false), MakeStep(0, 0, 114, 1, true,  true)
			});
			pack.bassPool[3] = MakeMelodic16({
				MakeStep(0, 0, 124, 1, true,  true), MakeStep(0, 0, 110, 1, false, true), MakeStep(1, 0, 124, 2, true,  false), Rest(),
				MakeStep(0, 0, 118, 1, true,  true), MakeStep(0, 0, 110, 1, false, true), MakeStep(4, 0, 124, 2, true,  false), Rest(),
				MakeStep(0, 0, 122, 1, true,  true), MakeStep(3, 0, 122, 1, true,  false), MakeStep(1, 0, 124, 2, true,  false), Rest(),
				MakeStep(6, 0, 122, 1, true,  false), MakeStep(0, 0, 116, 1, true,  true), MakeStep(1, 0, 124, 2, true,  false), Rest()
			});
			pack.bassPool[4] = MakeMelodic16({
				MakeStep(0, 0, 124, 1, true, true), MakeStep(0, 0, 108, 1, false, true), Rest(), MakeStep(0, 0, 118, 1, true, true),
				MakeStep(0, 0, 112, 1, false, true), Rest(), MakeStep(3, 0, 124, 2, true, false), Rest(),
				MakeStep(0, 0, 122, 1, true, true), MakeStep(1, 0, 124, 2, true, false), Rest(), MakeStep(0, 0, 116, 1, true, true),
				MakeStep(4, 0, 124, 1, true, false), MakeStep(3, 0, 120, 1, false, false), MakeStep(1, 0, 124, 2, true, false), Rest()
			});
			pack.bassPool[5] = MakeMelodic16({
				MakeStep(0, 0, 124, 1, true, true), MakeStep(0, 0, 110, 1, false, true), MakeStep(0, 0, 114, 1, false, true), MakeStep(0, 0, 120, 1, true, true),
				MakeStep(4, 0, 124, 2, true, false), Rest(), MakeStep(0, 0, 114, 1, false, true), MakeStep(0, 0, 110, 1, false, true),
				MakeStep(3, 0, 122, 2, true, false), Rest(), MakeStep(1, 0, 124, 2, true, false), Rest(),
				MakeStep(0, 0, 118, 1, true, true), MakeStep(0, 0, 112, 1, false, true), MakeStep(6, 0, 124, 1, true, false), MakeStep(1, 0, 120, 1, true, false)
			});

			// 6 4-Bar Call-and-Response Groove Metal Lead Guitar Themes (64 steps)
			pack.leadPool[0] = MakeMelodic64Bars(
				{ MakeStep(0, 1, 106, 3, true), Rest(), Rest(), MakeStep(1, 1, 98, 1), MakeStep(4, 1, 110, 3, true), Rest(), Rest(), Rest(), MakeStep(3, 1, 102, 2), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ Rest(), Rest(), MakeStep(1, 1, 98, 2), Rest(), MakeStep(0, 1, 104, 3, true), Rest(), Rest(), Rest(), MakeStep(4, 0, 96, 2), Rest(), MakeStep(1, 0, 98, 2), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ MakeStep(0, 1, 108, 2, true), Rest(), MakeStep(1, 1, 102, 1), MakeStep(3, 1, 106, 1), MakeStep(4, 1, 114, 3, true), Rest(), Rest(), Rest(), MakeStep(5, 1, 108, 2, true), Rest(), MakeStep(4, 1, 104, 2), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ MakeStep(3, 1, 102, 2), Rest(), MakeStep(1, 1, 106, 2, true), Rest(), MakeStep(0, 1, 110, 4, true), Rest(), Rest(), Rest(), Rest(), Rest(), MakeStep(6, 0, 98, 2), Rest(), Rest(), Rest(), Rest(), Rest() }
			);
			pack.leadPool[1] = MakeMelodic64Bars(
				{ MakeStep(0, 1, 104, 1, true), MakeStep(1, 1, 98, 1), MakeStep(4, 1, 108, 3, true), Rest(), Rest(), Rest(), MakeStep(5, 1, 104, 2), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ Rest(), Rest(), MakeStep(4, 1, 100, 2), Rest(), MakeStep(1, 1, 104, 2, true), Rest(), MakeStep(0, 1, 102, 3), Rest(), Rest(), Rest(), Rest(), Rest(), MakeStep(6, 0, 96, 2), Rest(), Rest(), Rest() },
				{ MakeStep(0, 1, 108, 1, true), MakeStep(4, 0, 98, 1), MakeStep(5, 0, 104, 2, true), Rest(), MakeStep(1, 1, 108, 2, true), Rest(), MakeStep(4, 1, 112, 3, true), Rest(), Rest(), Rest(), MakeStep(3, 1, 104, 2), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ MakeStep(1, 1, 106, 2, true), Rest(), MakeStep(4, 0, 100, 2), Rest(), MakeStep(1, 0, 102, 2), Rest(), MakeStep(0, 1, 110, 4, true), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() }
			);
			pack.leadPool[2] = MakeMelodic64Bars(
				{ MakeStep(0, 1, 106, 1), MakeStep(4, 1, 110, 2, true), Rest(), MakeStep(1, 1, 100, 1), MakeStep(0, 1, 102, 2), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ Rest(), Rest(), MakeStep(3, 1, 104, 2, true), Rest(), MakeStep(1, 1, 100, 2), Rest(), MakeStep(0, 1, 102, 2), Rest(), MakeStep(6, 0, 96, 3), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ MakeStep(4, 1, 112, 2, true), Rest(), MakeStep(5, 1, 108, 1), MakeStep(4, 1, 102, 1), MakeStep(1, 1, 108, 2, true), Rest(), MakeStep(3, 1, 104, 2), Rest(), MakeStep(0, 1, 106, 2), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ MakeStep(6, 0, 100, 2), Rest(), MakeStep(1, 1, 106, 2, true), Rest(), MakeStep(4, 1, 110, 3, true), Rest(), Rest(), Rest(), Rest(), Rest(), MakeStep(0, 1, 106, 3), Rest(), Rest(), Rest(), Rest(), Rest() }
			);
			pack.leadPool[3] = MakeMelodic64Bars(
				{ MakeStep(0, 1, 108, 3, true), Rest(), Rest(), MakeStep(1, 1, 100, 1), MakeStep(4, 1, 112, 4, true), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ Rest(), Rest(), MakeStep(5, 1, 106, 2, true), Rest(), MakeStep(4, 1, 102, 2), Rest(), MakeStep(1, 1, 108, 3, true), Rest(), Rest(), Rest(), MakeStep(0, 1, 104, 2), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ MakeStep(0, 1, 110, 2, true), Rest(), MakeStep(3, 1, 108, 2), Rest(), MakeStep(4, 1, 114, 3, true), Rest(), Rest(), MakeStep(5, 1, 108, 1), MakeStep(4, 1, 104, 2), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ MakeStep(1, 1, 108, 2, true), Rest(), MakeStep(0, 1, 104, 2), Rest(), MakeStep(6, 0, 102, 2), Rest(), MakeStep(1, 0, 106, 2, true), Rest(), MakeStep(0, 1, 112, 4, true), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() }
			);
			pack.leadPool[4] = MakeMelodic64Bars(
				{ MakeStep(3, 1, 108, 2, true), Rest(), MakeStep(4, 1, 112, 2, true), Rest(), MakeStep(1, 1, 104, 3), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ Rest(), Rest(), MakeStep(0, 1, 104, 2), Rest(), MakeStep(6, 0, 100, 2), Rest(), MakeStep(1, 0, 106, 3, true), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ MakeStep(4, 1, 112, 2, true), MakeStep(3, 1, 104, 1), MakeStep(1, 1, 108, 2, true), Rest(), MakeStep(0, 2, 114, 3, true), Rest(), Rest(), Rest(), MakeStep(6, 1, 106, 2), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ MakeStep(4, 1, 108, 2), Rest(), MakeStep(3, 1, 104, 2), Rest(), MakeStep(1, 1, 108, 2, true), Rest(), MakeStep(0, 1, 112, 4, true), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() }
			);
			pack.leadPool[5] = MakeMelodic64Bars(
				{ MakeStep(0, 1, 108, 2, true), MakeStep(1, 1, 102, 1), MakeStep(0, 1, 100, 1), MakeStep(6, 0, 104, 2, true), Rest(), MakeStep(4, 0, 102, 2), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ Rest(), Rest(), MakeStep(1, 0, 102, 2), Rest(), MakeStep(3, 0, 106, 2, true), Rest(), MakeStep(4, 0, 108, 3), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ MakeStep(0, 1, 110, 2, true), MakeStep(1, 1, 104, 1), MakeStep(3, 1, 108, 1), MakeStep(4, 1, 114, 3, true), Rest(), Rest(), MakeStep(5, 1, 108, 2, true), Rest(), MakeStep(4, 1, 104, 2), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ MakeStep(3, 1, 106, 2), Rest(), MakeStep(1, 1, 108, 2, true), Rest(), MakeStep(4, 0, 104, 2), Rest(), MakeStep(1, 0, 106, 2, true), Rest(), MakeStep(0, 1, 112, 4, true), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() }
			);

			// 6 Progressions
			pack.progPool[0] = MakeProg({ 0, 1, 6, 0, 0, 0, 0, 0 }, 3, 2);
			pack.progPool[1] = MakeProg({ 0, 5, 1, 6, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[2] = MakeProg({ 0, 3, 1, 0, 0, 0, 0, 0 }, 3, 2);
			pack.progPool[3] = MakeProg({ 0, 6, 3, 1, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[4] = MakeProg({ 0, 1, 5, 3, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[5] = MakeProg({ 0, 4, 1, 6, 0, 0, 0, 0 }, 4, 2);

			for (size_t i = 0; i < 3; ++i) {
				SectionArrangement& s = pack.sections[i];
				s.drums = pack.drumPool[i];
				s.bass = pack.bassPool[i];
				s.lead = pack.leadPool[i];
				s.progression = pack.progPool[i];
				s.halfTimeFeel = false;
				s.drumFillMode = 2;
				s.filterOpenness = (i == 0) ? 0.74f : ((i == 1) ? 0.82f : 0.88f);
			}

			// BreakdownTension
			{
				SectionArrangement& s = pack.sections[static_cast<size_t>(SongSection::BreakdownTension)];
				s.drums = MakeKit4(
					MakeDrumTrack16(kKick,  { 127, 116, 0, 122, 0, 0, 124, 0, 0, 0, 126, 116, 0, 0, 124, 0 }),
					MakeDrumTrack16(kSnare, { 0, 0, 0, 0, 0, 0, 0, 0, 127, 0, 0, 0, 0, 0, 0, 0 }),
					MakeDrumTrack16(kCrash, { 120, 0, 0, 0, 112, 0, 0, 0, 122, 0, 0, 0, 114, 0, 0, 0 }),
					MakeDrumTrack16(kRide,  { 0, 0, 82, 0, 0, 0, 84, 0, 0, 0, 84, 0, 0, 0, 88, 0 })
				);
				s.bass = MakeMelodic16({
					MakeStep(0, 0, 126, 1, true,  true), MakeStep(0, 0, 114, 1, false, true), Rest(), MakeStep(0, 0, 124, 1, true,  true),
					Rest(), Rest(), MakeStep(0, 0, 124, 1, true,  true), Rest(),
					MakeStep(1, 0, 126, 2, true,  false), Rest(), MakeStep(0, 0, 126, 1, true,  true), MakeStep(0, 0, 114, 1, false, true),
					Rest(), Rest(), MakeStep(0, 0, 124, 2, true,  true), Rest()
				});
				s.lead = MakeMelodic16({
					MakeStep(0, 1, 98, 2, true), Rest(), Rest(), MakeStep(0, 1, 92, 1), Rest(), Rest(), Rest(), Rest(),
					MakeStep(1, 1, 102, 2, true), Rest(), Rest(), Rest(), Rest(), Rest(), MakeStep(0, 1, 94, 2), Rest()
				});
				s.progression = MakeProg({ 0, 1, 0, 0, 0, 0, 0, 0 }, 2, 1);
				s.halfTimeFeel = true;
				s.drumFillMode = 2;
				s.filterOpenness = 0.66f;
			}

			// BreakdownDrop
			{
				SectionArrangement& s = pack.sections[static_cast<size_t>(SongSection::BreakdownDrop)];
				s.drums = MakeKit4(
					MakeDrumTrack16(kKick,  { 126, 110, 120, 108, 124, 110, 120, 108, 126, 110, 120, 108, 124, 112, 122, 114 }),
					MakeDrumTrack16(kSnare, { 0, 0, 0, 0, 127, 0, 0, 0, 0, 0, 0, 0, 127, 0, 96, 118 }),
					MakeDrumTrack16(kCrash, { 120, 0, 0, 0, 112, 0, 0, 0, 118, 0, 0, 0, 112, 0, 0, 0 }),
					MakeDrumTrack16(kRide,  { 0, 0, 94, 0, 0, 0, 94, 0, 0, 0, 94, 0, 0, 0, 98, 0 })
				);
				s.bass = MakeMelodic16({
					MakeStep(0, 0, 124, 1, true,  true), MakeStep(0, 0, 108, 1, false, true), MakeStep(0, 0, 116, 1, false, true), MakeStep(1, 0, 124, 1, true,  false),
					MakeStep(0, 0, 120, 1, true,  true), MakeStep(0, 0, 108, 1, false, true), MakeStep(3, 0, 124, 1, true,  false), MakeStep(0, 0, 112, 1, false, true),
					MakeStep(0, 0, 124, 1, true,  true), MakeStep(0, 0, 110, 1, false, true), MakeStep(4, 0, 124, 1, true,  false), MakeStep(1, 0, 122, 1, false, false),
					MakeStep(0, 0, 122, 1, true,  true), MakeStep(0, 0, 110, 1, false, true), MakeStep(6, 0, 126, 2, true,  false), Rest()
				});
				s.lead = MakeMelodic16({
					MakeStep(0, 1, 106, 1, true), MakeStep(1, 1, 98, 1), MakeStep(4, 1, 108, 1, true), MakeStep(1, 1, 96, 1),
					MakeStep(5, 1, 106, 1, true), MakeStep(4, 1, 98, 1), MakeStep(1, 1, 102, 1), MakeStep(0, 1, 96, 1),
					MakeStep(0, 1, 106, 1, true), MakeStep(4, 0, 98, 1), MakeStep(5, 0, 104, 1, true), MakeStep(4, 0, 96, 1),
					MakeStep(1, 1, 108, 1, true), MakeStep(4, 1, 106, 1), MakeStep(6, 1, 110, 1, true), MakeStep(0, 2, 112, 1, true)
				});
				s.progression = MakeProg({ 0, 1, 5, 6, 0, 0, 0, 0 }, 4, 2);
				s.halfTimeFeel = false;
				s.drumFillMode = 2;
				s.filterOpenness = 0.98f;
			}

			// 4 Arp Motifs
			pack.arpMotifs[0] = MakeMelodic16({
				MakeStep(0, 1, 104, 1, true), MakeStep(1, 1, 98, 1), MakeStep(4, 1, 106, 1, true), MakeStep(0, 2, 110, 1),
				MakeStep(4, 1, 102, 1), MakeStep(1, 1, 96, 1), MakeStep(0, 1, 100, 1), MakeStep(6, 0, 94, 1),
				MakeStep(0, 1, 104, 1, true), MakeStep(3, 1, 100, 1), MakeStep(4, 1, 106, 1, true), MakeStep(5, 1, 108, 1),
				MakeStep(4, 1, 102, 1), MakeStep(1, 1, 98, 1), MakeStep(0, 1, 104, 1), MakeStep(1, 1, 106, 1, true)
			});
			pack.arpMotifs[1] = MakeMelodic16({
				MakeStep(0, 1, 106, 1, true), MakeStep(4, 1, 100, 1), MakeStep(0, 1, 96, 1), MakeStep(5, 1, 104, 1, true),
				MakeStep(0, 1, 96, 1), MakeStep(4, 1, 102, 1), MakeStep(0, 1, 94, 1), MakeStep(1, 1, 102, 1),
				MakeStep(0, 1, 106, 1, true), MakeStep(6, 1, 104, 1), MakeStep(0, 1, 96, 1), MakeStep(5, 1, 104, 1),
				MakeStep(0, 1, 96, 1), MakeStep(4, 1, 102, 1), MakeStep(1, 1, 104, 1, true), MakeStep(0, 1, 100, 1)
			});
			pack.arpMotifs[2] = MakeMelodic16({
				MakeStep(0, 1, 102, 2, true), Rest(), MakeStep(1, 1, 100, 1), MakeStep(4, 1, 106, 2, true),
				Rest(), MakeStep(3, 1, 98, 1), MakeStep(1, 1, 102, 2), Rest(),
				MakeStep(5, 1, 106, 1, true), MakeStep(4, 1, 100, 1), MakeStep(3, 1, 98, 1), MakeStep(1, 1, 102, 1),
				MakeStep(0, 1, 104, 2, true), Rest(), MakeStep(6, 0, 96, 1), MakeStep(1, 1, 104, 1)
			});
			pack.arpMotifs[3] = MakeMelodic16({
				MakeStep(0, 2, 108, 1, true), MakeStep(6, 1, 100, 1), MakeStep(5, 1, 102, 1), MakeStep(4, 1, 98, 1),
				MakeStep(3, 1, 100, 1), MakeStep(1, 1, 102, 1, true), MakeStep(0, 1, 96, 1), MakeStep(6, 0, 94, 1),
				MakeStep(0, 1, 102, 1, true), MakeStep(1, 1, 98, 1), MakeStep(3, 1, 100, 1), MakeStep(4, 1, 104, 1),
				MakeStep(5, 1, 106, 1, true), MakeStep(4, 1, 100, 1), MakeStep(1, 1, 102, 1), MakeStep(0, 1, 106, 1)
			});

			// 3 Fills (with tom cascades, rapid 16th double-bass runs, & china punctuation)
			pack.fills[0].drums = MakeKit5(
				MakeDrumTrack16(kKick,    { 126, 114, 122, 114, 124, 112, 122, 114, 126, 116, 124, 116, 127, 118, 127, 120 }),
				MakeDrumTrack16(kSnare,   { 0, 0, 0, 0, 126, 0, 0, 0, 122, 0, 116, 0, 120, 124, 126, 127 }),
				MakeDrumTrack16(kHighTom, { 0, 0, 0, 0, 0, 0, 114, 118, 0, 0, 0, 0, 0, 0, 0, 0 }),
				MakeDrumTrack16(kMidTom,  { 0, 0, 0, 0, 0, 0, 0, 0, 0, 116, 0, 120, 0, 0, 0, 0 }),
				MakeDrumTrack16(kChina,   { 120, 0, 0, 0, 0, 0, 0, 0, 118, 0, 0, 0, 0, 0, 0, 0 })
			);
			pack.fills[0].riff = MakeMelodic16({
				MakeStep(0, 0, 124, 1, true,  true), MakeStep(0, 0, 112, 1, false, true), MakeStep(0, 0, 118, 1, true,  true), MakeStep(1, 0, 124, 1, true,  false),
				MakeStep(0, 0, 118, 1, true,  true), MakeStep(0, 0, 112, 1, false, true), MakeStep(3, 0, 124, 1, true,  false), MakeStep(4, 0, 122, 1, false, false),
				MakeStep(0, 0, 120, 1, true,  true), MakeStep(1, 0, 122, 1, true,  false), MakeStep(3, 0, 124, 1, true,  false), MakeStep(4, 0, 124, 1, true,  false),
				MakeStep(5, 0, 125, 1, true,  false), MakeStep(6, 0, 125, 1, true,  false), MakeStep(0, 1, 126, 1, true,  false), MakeStep(1, 1, 127, 1, true,  false)
			});
			pack.fills[1].drums = MakeKit5(
				MakeDrumTrack16(kKick,    { 126, 112, 120, 114, 124, 0, 122, 114, 126, 116, 124, 116, 127, 118, 127, 120 }),
				MakeDrumTrack16(kSnare,   { 0, 0, 0, 0, 126, 0, 0, 112, 0, 0, 0, 0, 124, 0, 126, 127 }),
				MakeDrumTrack16(kHighTom, { 0, 0, 0, 0, 0, 0, 0, 0, 118, 114, 0, 0, 0, 0, 0, 0 }),
				MakeDrumTrack16(kLowTom,  { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 120, 118, 0, 122, 0, 0 }),
				MakeDrumTrack16(kCrash,   { 120, 0, 0, 0, 0, 0, 0, 0, 116, 0, 0, 0, 118, 0, 0, 0 })
			);
			pack.fills[1].riff = MakeMelodic16({
				MakeStep(0, 0, 124, 1, true, true), Rest(), MakeStep(0, 0, 118, 1, true, true), MakeStep(0, 0, 112, 1, false, true),
				MakeStep(6, 0, 124, 2, true, false), Rest(), MakeStep(4, 0, 122, 1, true, false), Rest(),
				MakeStep(3, 0, 124, 1, true, false), MakeStep(1, 0, 124, 1, true, false), MakeStep(0, 0, 122, 1, true, true), MakeStep(0, 0, 114, 1, false, true),
				MakeStep(1, 0, 126, 2, true, false), Rest(), MakeStep(0, 0, 127, 2, true, false), Rest()
			});
			pack.fills[2].drums = MakeKit5(
				MakeDrumTrack16(kKick,    { 127, 114, 120, 116, 126, 112, 122, 114, 126, 116, 124, 118, 127, 118, 127, 120 }),
				MakeDrumTrack16(kSnare,   { 0, 0, 114, 0, 126, 0, 0, 0, 122, 0, 0, 0, 126, 0, 126, 127 }),
				MakeDrumTrack16(kMidTom,  { 0, 0, 0, 0, 0, 0, 116, 114, 0, 118, 0, 0, 0, 0, 0, 0 }),
				MakeDrumTrack16(kLowTom,  { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 120, 122, 0, 124, 0, 0 }),
				MakeDrumTrack16(kChina,   { 122, 0, 0, 0, 0, 0, 0, 0, 118, 0, 0, 0, 0, 0, 0, 0 })
			);
			pack.fills[2].riff = MakeMelodic16({
				MakeStep(0, 0, 124, 1, true, true), MakeStep(0, 0, 114, 1, false, true), MakeStep(1, 0, 124, 2, true, false), Rest(),
				MakeStep(0, 0, 120, 1, true, true), MakeStep(3, 0, 124, 1, true, false), MakeStep(4, 0, 124, 2, true, false), Rest(),
				MakeStep(0, 0, 122, 1, true, true), MakeStep(1, 0, 122, 1, false, false), MakeStep(4, 0, 124, 1, true, false), MakeStep(5, 0, 124, 1, true, false),
				MakeStep(6, 0, 126, 2, true, false), Rest(), MakeStep(0, 1, 127, 2, true, false), Rest()
			});

			// 3 1-Bar Bass Spotlight Fills (gritty growl electric bass solo runs)
			pack.bassFills[0] = MakeMelodic16({
				MakeStep(0, 0, 124, 1, true, false), MakeStep(0, 0, 114, 1, false, true), MakeStep(1, 0, 122, 1, true, false), MakeStep(3, 0, 120, 1, false, false),
				MakeStep(4, 0, 124, 1, true, false), MakeStep(0, 0, 116, 1, false, true), MakeStep(6, 0, 122, 1, true, false), MakeStep(4, 0, 118, 1, false, false),
				MakeStep(0, 1, 126, 1, true, false), MakeStep(6, 0, 120, 1, false, false), MakeStep(4, 0, 122, 1, true, false), MakeStep(3, 0, 120, 1, false, false),
				MakeStep(1, 0, 124, 1, true, false), MakeStep(0, 0, 120, 1, false, true), MakeStep(1, 0, 126, 1, true, false), MakeStep(0, 0, 127, 2, true, false)
			});
			pack.bassFills[1] = MakeMelodic16({
				MakeStep(0, 0, 126, 1, true, false), MakeStep(4, 0, 120, 1, false, false), MakeStep(0, 1, 124, 1, true, false), Rest(),
				MakeStep(6, 0, 122, 1, true, false), MakeStep(4, 0, 118, 1, false, false), MakeStep(1, 0, 124, 1, true, false), MakeStep(0, 0, 116, 1, false, true),
				MakeStep(0, 0, 122, 1, true, true), MakeStep(1, 0, 122, 1, false, false), MakeStep(3, 0, 124, 1, true, false), MakeStep(4, 0, 124, 1, false, false),
				MakeStep(6, 0, 126, 1, true, false), MakeStep(0, 1, 126, 1, true, false), MakeStep(1, 1, 127, 1, true, false), MakeStep(0, 1, 127, 2, true, false)
			});
			pack.bassFills[2] = MakeMelodic16({
				MakeStep(0, 0, 124, 1, true, true), MakeStep(0, 0, 114, 1, false, true), MakeStep(0, 1, 124, 1, true, false), MakeStep(1, 1, 122, 1, false, false),
				MakeStep(0, 1, 120, 1, false, false), MakeStep(6, 0, 122, 1, true, false), MakeStep(4, 0, 124, 1, true, false), Rest(),
				MakeStep(3, 0, 122, 1, true, false), MakeStep(4, 0, 124, 1, false, false), MakeStep(5, 0, 124, 1, true, false), MakeStep(6, 0, 126, 1, true, false),
				MakeStep(4, 0, 122, 1, false, false), MakeStep(1, 0, 124, 1, true, false), MakeStep(0, 0, 126, 1, true, false), MakeStep(0, 1, 127, 2, true, false)
			});

			// 3 1-Bar Guitar/Lead Spotlight Fills (blazing Phrygian metal shred runs)
			pack.leadFills[0] = MakeMelodic16({
				MakeStep(0, 1, 120, 1, true), MakeStep(1, 1, 116, 1), MakeStep(3, 1, 118, 1), MakeStep(4, 1, 122, 1, true),
				MakeStep(6, 1, 120, 1), MakeStep(0, 2, 124, 1, true), MakeStep(1, 2, 126, 1, true), MakeStep(0, 2, 120, 1),
				MakeStep(6, 1, 118, 1), MakeStep(4, 1, 122, 1, true), MakeStep(3, 1, 118, 1), MakeStep(1, 1, 120, 1),
				MakeStep(4, 1, 124, 1, true), MakeStep(6, 1, 124, 1), MakeStep(1, 2, 126, 1, true), MakeStep(0, 2, 127, 2, true)
			});
			pack.leadFills[1] = MakeMelodic16({
				MakeStep(0, 2, 124, 1, true), MakeStep(6, 1, 118, 1), MakeStep(4, 1, 120, 1), MakeStep(3, 1, 116, 1),
				MakeStep(1, 1, 120, 1, true), MakeStep(0, 1, 116, 1), MakeStep(1, 1, 120, 1), MakeStep(4, 1, 122, 1, true),
				MakeStep(5, 1, 120, 1), MakeStep(4, 1, 118, 1), MakeStep(6, 1, 124, 1, true), MakeStep(0, 2, 124, 1),
				MakeStep(1, 2, 126, 1, true), MakeStep(4, 2, 127, 1, true), MakeStep(1, 2, 122, 1), MakeStep(0, 2, 127, 2, true)
			});
			pack.leadFills[2] = MakeMelodic16({
				MakeStep(4, 1, 122, 1, true), MakeStep(5, 1, 118, 1), MakeStep(4, 1, 116, 1), MakeStep(1, 1, 120, 1, true),
				MakeStep(3, 1, 120, 1), MakeStep(4, 1, 122, 1, true), MakeStep(6, 1, 124, 1), MakeStep(4, 1, 118, 1),
				MakeStep(0, 2, 124, 1, true), MakeStep(1, 2, 124, 1), MakeStep(3, 2, 126, 1, true), MakeStep(1, 2, 120, 1),
				MakeStep(0, 2, 124, 1, true), MakeStep(6, 1, 122, 1), MakeStep(1, 2, 126, 1, true), MakeStep(0, 2, 127, 2, true)
			});

			// 3 Breakdowns
			pack.breakdowns[0].tension = pack.sections[static_cast<size_t>(SongSection::BreakdownTension)];
			pack.breakdowns[0].drop = pack.sections[static_cast<size_t>(SongSection::BreakdownDrop)];
			pack.breakdowns[0].doubleBassDrop = true;

			pack.breakdowns[1].tension = pack.breakdowns[0].tension;
			pack.breakdowns[1].tension.drums = MakeKit3(
				MakeDrumTrack16(kKick,  { 126, 0, 0, 0, 0, 0, 122, 0, 0, 0, 124, 0, 0, 0, 0, 0 }),
				MakeDrumTrack16(kSnare, { 0, 0, 0, 0, 0, 0, 0, 0, 126, 0, 0, 0, 0, 0, 104, 116 }),
				MakeDrumTrack16(kCrash, { 120, 0, 0, 0, 0, 0, 114, 0, 0, 0, 116, 0, 0, 0, 0, 0 })
			);
			pack.breakdowns[1].tension.lead = pack.leadPool[3];
			pack.breakdowns[1].tension.filterOpenness = 0.56f;
			pack.breakdowns[1].drop = pack.breakdowns[0].drop;
			pack.breakdowns[1].drop.drums = pack.drumPool[3];
			pack.breakdowns[1].drop.bass = pack.bassPool[3];
			pack.breakdowns[1].drop.progression = pack.progPool[1];
			pack.breakdowns[1].orchestralFocus = true;

			pack.breakdowns[2].tension = pack.breakdowns[0].tension;
			pack.breakdowns[2].tension.drums = MakeKit3(
				MakeDrumTrack16(kKick,  { 127, 114, 120, 0, 124, 0, 122, 114, 126, 0, 0, 0, 124, 0, 124, 0 }),
				MakeDrumTrack16(kSnare, { 0, 0, 0, 0, 0, 0, 0, 0, 127, 0, 108, 0, 118, 120, 124, 127 }),
				MakeDrumTrack16(kRide,  { 94, 0, 88, 0, 94, 0, 88, 0, 96, 0, 0, 0, 0, 0, 0, 0 })
			);
			pack.breakdowns[2].tension.bass = pack.bassPool[1];
			pack.breakdowns[2].drop = pack.breakdowns[0].drop;
			pack.breakdowns[2].drop.lead = pack.leadPool[3];
			pack.breakdowns[2].drop.progression = pack.progPool[3];
			pack.breakdowns[2].doubleBassDrop = true;

			// 3 Signature Breaks (2 bars = 32 steps)
			// Break 0: Double-Bass into Staccato Cymbal/Guitar Chugs (dead silence between Bar 2 stop-time stabs!)
			pack.signatureBreaks[0].name = "DOUBLE-BASS CHUGS";
			pack.signatureBreaks[0].stopTimeHits = true;
			pack.signatureBreaks[0].doubleBassBar1 = true;
			pack.signatureBreaks[0].filterSweepStart = 0.85f;
			pack.signatureBreaks[0].filterSweepEnd = 1.0f;
			pack.signatureBreaks[0].drums = MakeKit4(
				MakeDrumTrack32(kKick,  { 127, 112, 122, 112, 126, 112, 122, 112, 127, 112, 122, 112, 126, 114, 124, 116 },
										{ 127, 0, 0, 126, 0, 0, 127, 0, 126, 0, 0, 126, 0, 0, 127, 0 }),
				MakeDrumTrack32(kSnare, { 0, 0, 0, 0, 127, 0, 0, 0, 0, 0, 0, 0, 127, 0, 114, 122 },
										{ 0, 0, 0, 0, 0, 0, 0, 0, 127, 0, 0, 0, 0, 0, 126, 0 }),
				MakeDrumTrack32(kCrash, { 120, 0, 0, 0, 0, 0, 0, 0, 118, 0, 0, 0, 0, 0, 0, 0 },
										{ 124, 0, 0, 122, 0, 0, 124, 0, 122, 0, 0, 122, 0, 0, 126, 0 }),
				MakeDrumTrack32(kRide,  { 0, 0, 96, 0, 0, 0, 96, 0, 0, 0, 96, 0, 0, 0, 98, 0 },
										{ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 })
			);
			pack.signatureBreaks[0].riff = MakeMelodic32Bars(
				{ MakeStep(0, 0, 124, 1, true, true), MakeStep(0, 0, 110, 1, false, true), MakeStep(0, 0, 118, 1, true, true), MakeStep(1, 0, 124, 1, true, false),
				  MakeStep(0, 0, 120, 1, true, true), MakeStep(0, 0, 110, 1, false, true), MakeStep(3, 0, 124, 1, true, false), MakeStep(0, 0, 114, 1, false, true),
				  MakeStep(0, 0, 124, 1, true, true), MakeStep(0, 0, 112, 1, false, true), MakeStep(4, 0, 124, 1, true, false), MakeStep(1, 0, 122, 1, false, false),
				  MakeStep(0, 0, 124, 1, true, true), MakeStep(1, 0, 124, 1, true, false), MakeStep(3, 0, 126, 1, true, false), MakeStep(4, 0, 126, 1, true, false) },
				{ MakeStep(0, 0, 127, 1, true, true), Rest(), Rest(), MakeStep(0, 0, 126, 1, true, true),
				  Rest(), Rest(), MakeStep(1, 0, 127, 1, true, true), Rest(),
				  MakeStep(0, 0, 127, 1, true, true), Rest(), Rest(), MakeStep(3, 0, 126, 1, true, true),
				  Rest(), Rest(), MakeStep(1, 0, 127, 1, true, false), Rest() }
			);
			pack.signatureBreaks[0].lead = MakeMelodic32Bars(
				{ MakeStep(0, 1, 104, 2, true), Rest(), MakeStep(1, 1, 100, 1), MakeStep(4, 1, 108, 2, true),
				  Rest(), Rest(), MakeStep(3, 1, 104, 2), Rest(),
				  MakeStep(1, 1, 102, 2), Rest(), MakeStep(4, 1, 108, 2, true), Rest(),
				  MakeStep(5, 1, 110, 2, true), Rest(), MakeStep(4, 1, 108, 2), Rest() },
				{ MakeStep(0, 1, 114, 1, true), Rest(), Rest(), MakeStep(0, 1, 112, 1, true),
				  Rest(), Rest(), MakeStep(1, 1, 114, 1, true), Rest(),
				  MakeStep(0, 1, 114, 1, true), Rest(), Rest(), MakeStep(3, 1, 112, 1, true),
				  Rest(), Rest(), MakeStep(4, 1, 116, 1, true), Rest() }
			);

			pack.signatureBreaks[1].name = "HALF-TIME CHUG";
			pack.signatureBreaks[1].filterSweepStart = 0.70f;
			pack.signatureBreaks[1].filterSweepEnd = 0.96f;
			pack.signatureBreaks[1].drums = MakeKit4(
				MakeDrumTrack32(kKick,  { 127, 116, 0, 124, 0, 0, 122, 0, 0, 0, 126, 114, 0, 0, 122, 0 },
										{ 127, 0, 120, 0, 0, 0, 124, 116, 0, 0, 126, 0, 122, 114, 124, 0 }),
				MakeDrumTrack32(kSnare, { 0, 0, 0, 0, 0, 0, 0, 0, 127, 0, 0, 0, 0, 0, 0, 0 },
										{ 0, 0, 0, 0, 0, 0, 0, 0, 127, 0, 0, 0, 0, 112, 120, 127 }),
				MakeDrumTrack32(kCrash, { 122, 0, 0, 0, 114, 0, 0, 0, 122, 0, 0, 0, 116, 0, 0, 0 },
										{ 122, 0, 0, 0, 0, 0, 116, 0, 122, 0, 0, 0, 0, 0, 0, 0 }),
				MakeDrumTrack32(kRide,  { 0, 0, 88, 0, 0, 0, 90, 0, 0, 0, 90, 0, 0, 0, 94, 0 },
										{ 0, 0, 90, 0, 0, 0, 90, 0, 0, 0, 92, 0, 0, 0, 0, 0 })
			);
			pack.signatureBreaks[1].riff = MakeMelodic32Bars(
				{ MakeStep(0, 0, 127, 1, true, true), MakeStep(0, 0, 114, 1, false, true), Rest(), MakeStep(0, 0, 126, 2, true, false),
				  Rest(), Rest(), MakeStep(1, 0, 126, 2, true, false), Rest(),
				  MakeStep(0, 0, 126, 1, true, true), MakeStep(0, 0, 114, 1, false, true), MakeStep(3, 0, 126, 2, true, false), Rest(),
				  Rest(), Rest(), MakeStep(0, 0, 124, 2, true, true), Rest() },
				{ MakeStep(0, 0, 127, 1, true, true), Rest(), MakeStep(1, 0, 126, 2, true, false), Rest(),
				  Rest(), Rest(), MakeStep(0, 0, 124, 1, true, true), MakeStep(0, 0, 114, 1, false, true),
				  MakeStep(4, 0, 126, 2, true, false), Rest(), MakeStep(1, 0, 124, 2, true, false), Rest(),
				  MakeStep(0, 0, 126, 1, true, true), MakeStep(1, 0, 124, 1, true, false), MakeStep(3, 0, 127, 2, true, false), Rest() }
			);
			pack.signatureBreaks[1].lead = MakeMelodic32Bars(
				{ MakeStep(0, 1, 108, 3, true), Rest(), Rest(), Rest(), MakeStep(1, 1, 106, 2, true), Rest(), Rest(), Rest(),
				  MakeStep(3, 1, 106, 2), Rest(), Rest(), Rest(), MakeStep(0, 1, 102, 2), Rest(), Rest(), Rest() },
				{ MakeStep(1, 1, 108, 2, true), Rest(), MakeStep(4, 1, 112, 3, true), Rest(),
				  Rest(), Rest(), MakeStep(3, 1, 106, 2), Rest(),
				  MakeStep(1, 1, 108, 2, true), Rest(), MakeStep(0, 1, 104, 2), Rest(),
				  MakeStep(6, 0, 106, 2), Rest(), MakeStep(0, 1, 110, 2, true), Rest() }
			);

			pack.signatureBreaks[2].name = "GALLOP SCREAM";
			pack.signatureBreaks[2].filterSweepStart = 0.78f;
			pack.signatureBreaks[2].filterSweepEnd = 1.0f;
			pack.signatureBreaks[2].drums = MakeKit4(
				MakeDrumTrack32(kKick,  { 127, 112, 120, 0, 124, 112, 120, 0, 127, 112, 120, 0, 124, 114, 122, 0 },
										{ 127, 114, 122, 0, 126, 0, 120, 114, 126, 0, 0, 0, 124, 0, 126, 0 }),
				MakeDrumTrack32(kSnare, { 0, 0, 0, 0, 126, 0, 0, 0, 0, 0, 0, 0, 127, 0, 0, 110 },
										{ 0, 0, 0, 0, 127, 0, 0, 0, 124, 0, 114, 0, 122, 124, 126, 127 }),
				MakeDrumTrack32(kCrash, { 120, 0, 0, 0, 0, 0, 0, 0, 116, 0, 0, 0, 0, 0, 0, 0 },
										{ 122, 0, 0, 0, 0, 0, 0, 0, 120, 0, 0, 0, 0, 0, 0, 0 }),
				MakeDrumTrack32(kRide,  { 94, 0, 88, 0, 94, 0, 88, 0, 94, 0, 88, 0, 94, 0, 92, 0 },
										{ 96, 0, 90, 0, 96, 0, 90, 0, 0, 0, 0, 0, 0, 0, 0, 0 })
			);
			pack.signatureBreaks[2].riff = MakeMelodic32Bars(
				{ MakeStep(0, 0, 124, 1, true, true), MakeStep(0, 0, 110, 1, false, true), MakeStep(0, 0, 118, 1, true, true), Rest(),
				  MakeStep(1, 0, 124, 1, true, false), MakeStep(0, 0, 110, 1, false, true), MakeStep(0, 0, 118, 1, true, true), Rest(),
				  MakeStep(3, 0, 124, 1, true, false), MakeStep(0, 0, 110, 1, false, true), MakeStep(0, 0, 118, 1, true, true), Rest(),
				  MakeStep(4, 0, 124, 1, true, false), MakeStep(1, 0, 122, 1, true, false), MakeStep(0, 0, 120, 1, true, true), Rest() },
				{ MakeStep(0, 0, 126, 2, true, false), Rest(), MakeStep(1, 0, 124, 2, true, false), Rest(),
				  MakeStep(3, 0, 124, 2, true, false), Rest(), MakeStep(4, 0, 126, 2, true, false), Rest(),
				  MakeStep(0, 0, 126, 2, true, false), Rest(), MakeStep(1, 0, 124, 2, true, false), Rest(),
				  MakeStep(3, 0, 126, 2, true, false), Rest(), MakeStep(4, 0, 127, 2, true, false), Rest() }
			);
			pack.signatureBreaks[2].lead = MakeMelodic32Bars(
				{ MakeStep(0, 1, 108, 2, true), Rest(), MakeStep(1, 1, 102, 1), MakeStep(4, 1, 110, 2, true),
				  Rest(), MakeStep(3, 1, 104, 1), MakeStep(1, 1, 106, 2), Rest(),
				  MakeStep(4, 1, 112, 2, true), Rest(), MakeStep(5, 1, 110, 2), Rest(),
				  MakeStep(6, 1, 114, 2, true), Rest(), MakeStep(0, 2, 118, 2, true), Rest() },
				{ MakeStep(1, 2, 124, 6, true), Rest(), Rest(), Rest(), Rest(), Rest(),
				  MakeStep(0, 2, 120, 2, true), Rest(),
				  MakeStep(4, 1, 114, 2, true), Rest(), MakeStep(3, 1, 110, 2), Rest(),
				  MakeStep(1, 1, 114, 2, true), Rest(), MakeStep(0, 2, 120, 2, true), Rest() }
			);
		}

		void InitSymphonicMetalPack(GenrePack& pack) noexcept {
			pack.id = GenreId::SymphonicMetal;
			pack.name = "SYMPHONIC METAL";
			pack.bpm = 136.0;
			pack.defaultKey = Key{ PitchClass::D, ScaleType::HarmonicMinor };
			pack.breakdownTensionBars = 2;
			pack.breakdownDropBars = 6;
			pack.defaultHalfTimeFeel = false;

			// 6 Drum Grooves (Advent Children / One-Winged Angel inspired metal + war drums)
			pack.drumPool[0] = MakeKit5(
				MakeDrumTrack16(kKick,      { 127, 0, 116, 120, 0, 0, 118, 114, 126, 0, 116, 120, 0, 0, 122, 114 }),
				MakeDrumTrack16(kSnare,     { 0, 0, 0, 0, 126, 0, 0, 0, 0, 0, 0, 0, 127, 0, 0, 68 }),
				MakeDrumTrack16(kRide,      { 96, 0, 86, 0, 98, 0, 86, 0, 96, 0, 86, 0, 98, 0, 90, 0 }),
				MakeDrumTrack16(kCrash,     { 118, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 }),
				MakeDrumTrack16(kClosedHat, { 0, 62, 0, 66, 0, 62, 0, 66, 0, 62, 0, 66, 0, 62, 0, 72 })
			);
			pack.drumPool[1] = MakeKit5(
				MakeDrumTrack16(kKick,    { 127, 112, 120, 110, 124, 110, 120, 110, 126, 112, 120, 112, 124, 112, 122, 114 }),
				MakeDrumTrack16(kSnare,   { 0, 0, 0, 0, 127, 0, 0, 0, 0, 0, 0, 0, 127, 0, 96, 112 }),
				MakeDrumTrack16(kCrash,   { 120, 0, 0, 0, 0, 0, 0, 0, 114, 0, 0, 0, 0, 0, 0, 0 }),
				MakeDrumTrack16(kRide,    { 0, 0, 92, 0, 0, 0, 92, 0, 0, 0, 92, 0, 0, 0, 96, 0 }),
				MakeDrumTrack16(kOpenHat, { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 94, 0 })
			);
			pack.drumPool[2] = MakeKit4(
				MakeDrumTrack16(kKick,  { 127, 0, 0, 120, 0, 0, 122, 0, 126, 0, 118, 0, 122, 114, 124, 0 }),
				MakeDrumTrack16(kSnare, { 0, 0, 0, 0, 124, 0, 0, 0, 0, 0, 0, 0, 127, 0, 0, 84 }),
				MakeDrumTrack16(kCrash, { 118, 0, 0, 0, 110, 0, 0, 0, 116, 0, 0, 0, 0, 0, 0, 0 }),
				MakeDrumTrack16(kRide,  { 90, 0, 84, 0, 92, 0, 84, 0, 90, 0, 84, 0, 94, 0, 92, 0 })
			);
			pack.drumPool[3] = MakeKit5(
				MakeDrumTrack16(kKick,      { 127, 114, 122, 0, 124, 0, 120, 114, 127, 114, 122, 0, 124, 0, 122, 116 }),
				MakeDrumTrack16(kSnare,     { 0, 0, 0, 0, 127, 0, 0, 74, 0, 0, 0, 0, 127, 0, 108, 0 }),
				MakeDrumTrack16(kClosedHat, { 84, 68, 92, 70, 84, 68, 92, 70, 84, 68, 92, 70, 84, 68, 96, 76 }),
				MakeDrumTrack16(kCrash,     { 120, 0, 0, 0, 0, 0, 0, 0, 116, 0, 0, 0, 0, 0, 0, 0 }),
				MakeDrumTrack16(kOpenHat,   { 0, 0, 0, 0, 0, 0, 96, 0, 0, 0, 0, 0, 0, 0, 100, 0 })
			);
			pack.drumPool[4] = MakeKit4(
				MakeDrumTrack16(kKick,  { 127, 0, 120, 0, 124, 0, 120, 0, 127, 0, 120, 114, 124, 0, 124, 116 }),
				MakeDrumTrack16(kSnare, { 0, 0, 0, 0, 126, 0, 0, 68, 0, 0, 0, 0, 127, 0, 102, 116 }),
				MakeDrumTrack16(kCrash, { 122, 0, 0, 0, 0, 0, 114, 0, 118, 0, 0, 0, 0, 0, 0, 0 }),
				MakeDrumTrack16(kRide,  { 94, 0, 90, 0, 94, 0, 90, 0, 94, 0, 90, 0, 96, 0, 94, 0 })
			);
			pack.drumPool[5] = MakeKit4(
				MakeDrumTrack16(kKick,  { 127, 114, 122, 114, 0, 0, 124, 0, 127, 114, 122, 114, 0, 0, 126, 118 }),
				MakeDrumTrack16(kSnare, { 0, 0, 0, 0, 127, 0, 0, 0, 0, 0, 0, 0, 127, 0, 0, 0 }),
				MakeDrumTrack16(kCrash, { 122, 0, 0, 0, 116, 0, 0, 0, 120, 0, 0, 0, 116, 0, 0, 0 }),
				MakeDrumTrack16(kClosedHat, { 0, 64, 0, 68, 0, 64, 0, 68, 0, 64, 0, 68, 0, 64, 0, 74 })
			);

			// 6 Bass / Rhythm Guitar Riffs (Harmonic minor chugs + neoclassical pedal leaps)
			pack.bassPool[0] = MakeMelodic16({
				MakeStep(0, 0, 122, 1, true,  true), MakeStep(0, 0, 108, 1, false, true), MakeStep(0, 0, 116, 1, true,  true), MakeStep(5, 0, 124, 2, true,  false),
				Rest(), MakeStep(0, 0, 114, 1, false, true), MakeStep(4, 0, 124, 2, true,  false), Rest(),
				MakeStep(0, 0, 122, 1, true,  true), MakeStep(0, 0, 110, 1, false, true), MakeStep(6, 0, 124, 2, true,  false), Rest(),
				MakeStep(5, 0, 122, 1, true,  false), MakeStep(4, 0, 122, 1, true,  false), MakeStep(0, 0, 118, 1, true,  true), MakeStep(6, 0, 116, 1, false, true)
			});
			pack.bassPool[1] = MakeMelodic16({
				MakeStep(0, 0, 124, 1, true,  true), MakeStep(0, 0, 112, 1, false, true), MakeStep(0, 0, 118, 1, true,  true), MakeStep(0, 0, 112, 1, false, true),
				MakeStep(4, 0, 124, 2, true,  false), Rest(), MakeStep(0, 0, 116, 1, false, true), MakeStep(0, 0, 112, 1, false, true),
				MakeStep(5, 0, 124, 2, true,  false), Rest(), MakeStep(6, 0, 126, 2, true,  false), Rest(),
				MakeStep(4, 0, 124, 1, true,  false), MakeStep(2, 0, 120, 1, false, false), MakeStep(0, 0, 122, 1, true,  true), MakeStep(6, 0, 120, 1, true,  true)
			});
			pack.bassPool[2] = MakeMelodic16({
				MakeStep(0, 0, 124, 2, true,  false), Rest(), MakeStep(0, 0, 116, 1, false, true), MakeStep(0, 0, 120, 1, true,  true),
				MakeStep(6, 0, 124, 2, true,  false), Rest(), MakeStep(5, 0, 122, 2, true,  false), Rest(),
				MakeStep(4, 0, 124, 2, true,  false), Rest(), MakeStep(0, 0, 118, 1, true,  true), MakeStep(0, 0, 112, 1, false, true),
				MakeStep(2, 0, 122, 1, true,  false), MakeStep(4, 0, 122, 1, true,  false), MakeStep(5, 0, 124, 1, true,  false), MakeStep(6, 0, 126, 1, true,  false)
			});
			pack.bassPool[3] = MakeMelodic16({
				MakeStep(0, 0, 122, 1, true,  true), MakeStep(0, 1, 120, 1, true, false), MakeStep(0, 0, 114, 1, false, true), MakeStep(5, 0, 124, 1, true, false),
				MakeStep(0, 0, 118, 1, true,  true), MakeStep(4, 0, 124, 1, true, false), MakeStep(0, 0, 114, 1, false, true), MakeStep(6, 0, 124, 1, true, false),
				MakeStep(0, 0, 122, 1, true,  true), MakeStep(0, 1, 120, 1, true, false), MakeStep(5, 0, 122, 1, true,  false), MakeStep(4, 0, 122, 1, true, false),
				MakeStep(2, 0, 120, 1, false, false), MakeStep(4, 0, 122, 1, true, false), MakeStep(6, 0, 126, 2, true,  false), Rest()
			});
			pack.bassPool[4] = MakeMelodic16({
				MakeStep(0, 0, 124, 1, true, true), MakeStep(0, 0, 112, 1, false, true), MakeStep(6, 0, 124, 2, true, false), Rest(),
				MakeStep(0, 0, 120, 1, true, true), MakeStep(0, 0, 112, 1, false, true), MakeStep(5, 0, 124, 2, true, false), Rest(),
				MakeStep(0, 0, 122, 1, true, true), MakeStep(0, 0, 114, 1, false, true), MakeStep(4, 0, 126, 2, true, false), Rest(),
				MakeStep(2, 0, 120, 1, false, false), MakeStep(4, 0, 122, 1, true, false), MakeStep(5, 0, 124, 1, true, false), MakeStep(6, 0, 126, 1, true, false)
			});
			pack.bassPool[5] = MakeMelodic16({
				MakeStep(0, 0, 126, 2, true, false), Rest(), MakeStep(4, 0, 122, 1, true, false), MakeStep(5, 0, 124, 1, true, false),
				MakeStep(6, 0, 126, 2, true, false), Rest(), MakeStep(4, 0, 122, 1, true, false), MakeStep(0, 0, 118, 1, true, true),
				MakeStep(0, 0, 122, 1, true, true), MakeStep(0, 0, 114, 1, false, true), MakeStep(2, 0, 122, 2, true, false), Rest(),
				MakeStep(4, 0, 124, 2, true, false), Rest(), MakeStep(6, 0, 126, 2, true, false), Rest()
			});

			// 6 Completely Distinct 4-Bar Neoclassical / Operatic Themes (Advent Children / One-Winged Angel style)
			// ZERO overlap with GrooveMetal! Uses harmonic-minor leading tones (#7 = deg 6), minor-2nd/tritone leaps, and soaring violin/choir arcs.
			pack.leadPool[0] = MakeMelodic64Bars(
				// Bar 1: One-Winged ominous minor-2nd / b6->5 statement
				{ MakeStep(0, 1, 112, 3, true), Rest(), Rest(), MakeStep(6, 0, 106, 1), MakeStep(0, 1, 110, 2, true), Rest(), MakeStep(5, 1, 114, 3, true), Rest(), Rest(), Rest(), MakeStep(4, 1, 108, 2), Rest(), Rest(), Rest(), Rest(), Rest() },
				// Bar 2: Dramatic breathing space + tritone/diminished answer
				{ Rest(), Rest(), MakeStep(3, 1, 106, 2, true), Rest(), MakeStep(4, 1, 108, 2), Rest(), MakeStep(2, 1, 104, 3), Rest(), Rest(), Rest(), Rest(), Rest(), MakeStep(6, 0, 106, 2, true), Rest(), Rest(), Rest() },
				// Bar 3: Soaring high octave harmonic-minor climax
				{ MakeStep(0, 2, 116, 2, true), Rest(), MakeStep(6, 1, 110, 1), MakeStep(5, 1, 112, 1), MakeStep(4, 1, 114, 3, true), Rest(), Rest(), MakeStep(5, 1, 108, 1), MakeStep(6, 1, 114, 2, true), Rest(), MakeStep(0, 2, 116, 2, true), Rest(), Rest(), Rest(), Rest(), Rest() },
				// Bar 4: Operatic dominant-7 turnaround resolution
				{ MakeStep(5, 1, 108, 2), Rest(), MakeStep(4, 1, 110, 2, true), Rest(), MakeStep(2, 1, 106, 2), Rest(), MakeStep(6, 0, 112, 3, true), Rest(), Rest(), Rest(), MakeStep(0, 1, 112, 4, true), Rest(), Rest(), Rest(), Rest(), Rest() }
			);
			pack.leadPool[1] = MakeMelodic64Bars(
				// Advent Children style frantic ascending arpeggio statement -> held choir crown
				{ MakeStep(0, 1, 110, 1, true), MakeStep(2, 1, 104, 1), MakeStep(4, 1, 108, 1), MakeStep(5, 1, 114, 3, true), Rest(), Rest(), MakeStep(6, 1, 116, 2, true), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ Rest(), Rest(), MakeStep(5, 1, 108, 2), Rest(), MakeStep(4, 1, 106, 2), Rest(), MakeStep(2, 1, 104, 2), Rest(), MakeStep(0, 1, 108, 3, true), Rest(), Rest(), Rest(), MakeStep(6, 0, 106, 2), Rest(), Rest(), Rest() },
				{ MakeStep(4, 1, 112, 1, true), MakeStep(5, 1, 108, 1), MakeStep(6, 1, 114, 1), MakeStep(0, 2, 118, 3, true), Rest(), Rest(), MakeStep(6, 1, 112, 2), Rest(), MakeStep(5, 1, 110, 2), Rest(), MakeStep(4, 1, 108, 2), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ MakeStep(2, 1, 106, 2), Rest(), MakeStep(4, 1, 110, 2, true), Rest(), MakeStep(6, 0, 112, 2, true), Rest(), MakeStep(4, 0, 108, 2), Rest(), MakeStep(0, 1, 114, 4, true), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() }
			);
			pack.leadPool[2] = MakeMelodic64Bars(
				// Sweeping tragic violin theme: 5 -> b6 -> 5 -> 3 -> 1 -> #7
				{ MakeStep(4, 1, 114, 3, true), Rest(), Rest(), MakeStep(5, 1, 112, 1, true), MakeStep(4, 1, 108, 2), Rest(), MakeStep(2, 1, 106, 3), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ Rest(), Rest(), MakeStep(0, 1, 108, 2, true), Rest(), MakeStep(6, 0, 110, 3, true), Rest(), Rest(), MakeStep(0, 1, 106, 1), MakeStep(2, 1, 108, 3), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ MakeStep(4, 1, 114, 2, true), Rest(), MakeStep(6, 1, 116, 2, true), Rest(), MakeStep(0, 2, 118, 3, true), Rest(), Rest(), MakeStep(6, 1, 112, 1), MakeStep(5, 1, 112, 2), Rest(), MakeStep(4, 1, 110, 2), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ MakeStep(3, 1, 108, 2), Rest(), MakeStep(2, 1, 106, 2), Rest(), MakeStep(6, 0, 112, 2, true), Rest(), MakeStep(4, 1, 114, 4, true), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() }
			);
			pack.leadPool[3] = MakeMelodic64Bars(
				// Aggressive neoclassical ostinato fanfare with dramatic space
				{ MakeStep(0, 1, 112, 1, true), MakeStep(4, 1, 104, 1), MakeStep(5, 1, 110, 1), MakeStep(4, 1, 102, 1), MakeStep(6, 1, 114, 2, true), Rest(), MakeStep(5, 1, 108, 2), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ Rest(), Rest(), MakeStep(4, 1, 108, 2), Rest(), MakeStep(2, 1, 106, 2), Rest(), MakeStep(0, 1, 110, 2, true), Rest(), MakeStep(6, 0, 108, 3, true), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ MakeStep(0, 2, 116, 1, true), MakeStep(6, 1, 108, 1), MakeStep(5, 1, 112, 1), MakeStep(4, 1, 106, 1), MakeStep(5, 1, 114, 2, true), Rest(), MakeStep(6, 1, 116, 2, true), Rest(), MakeStep(0, 2, 118, 3, true), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ MakeStep(5, 1, 110, 2), Rest(), MakeStep(4, 1, 108, 2), Rest(), MakeStep(2, 1, 106, 2), Rest(), MakeStep(6, 0, 112, 2, true), Rest(), MakeStep(0, 1, 114, 4, true), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() }
			);
			pack.leadPool[4] = MakeMelodic64Bars(
				// Choir & Brass tragic cadence: 1 -> 2 -> b3 -> #7 -> 1
				{ MakeStep(0, 1, 112, 2, true), Rest(), MakeStep(1, 1, 106, 2), Rest(), MakeStep(2, 1, 114, 3, true), Rest(), Rest(), Rest(), MakeStep(6, 0, 110, 3, true), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ Rest(), Rest(), MakeStep(0, 1, 108, 2), Rest(), MakeStep(4, 1, 112, 3, true), Rest(), Rest(), Rest(), MakeStep(5, 1, 110, 2), Rest(), MakeStep(4, 1, 106, 2), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ MakeStep(2, 1, 110, 2), Rest(), MakeStep(4, 1, 114, 2, true), Rest(), MakeStep(5, 1, 116, 2, true), Rest(), MakeStep(6, 1, 118, 2, true), Rest(), MakeStep(0, 2, 120, 4, true), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ MakeStep(6, 1, 112, 2), Rest(), MakeStep(5, 1, 110, 2), Rest(), MakeStep(4, 1, 112, 2, true), Rest(), MakeStep(6, 0, 110, 2, true), Rest(), MakeStep(0, 1, 116, 4, true), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() }
			);
			pack.leadPool[5] = MakeMelodic64Bars(
				// Sephiroth-style angular baroque sequence with rests
				{ MakeStep(4, 1, 112, 2, true), MakeStep(0, 1, 104, 1), MakeStep(6, 0, 108, 1), MakeStep(0, 1, 110, 2), Rest(), MakeStep(5, 1, 114, 2, true), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ Rest(), Rest(), MakeStep(4, 1, 110, 2), MakeStep(2, 1, 104, 1), MakeStep(1, 1, 106, 1), MakeStep(2, 1, 108, 2), Rest(), MakeStep(6, 0, 112, 3, true), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ MakeStep(0, 2, 116, 2, true), MakeStep(5, 1, 110, 1), MakeStep(4, 1, 108, 1), MakeStep(5, 1, 114, 2, true), Rest(), MakeStep(6, 1, 118, 2, true), Rest(), MakeStep(0, 2, 120, 3, true), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() },
				{ MakeStep(4, 1, 112, 2), Rest(), MakeStep(3, 1, 108, 2), Rest(), MakeStep(2, 1, 106, 2), Rest(), MakeStep(6, 0, 114, 2, true), Rest(), MakeStep(0, 1, 116, 4, true), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest() }
			);

			// 6 Progressions
			pack.progPool[0] = MakeProg({ 0, 5, 4, 6, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[1] = MakeProg({ 0, 3, 5, 4, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[2] = MakeProg({ 0, 6, 5, 4, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[3] = MakeProg({ 0, 5, 3, 4, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[4] = MakeProg({ 0, 4, 5, 6, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[5] = MakeProg({ 0, 2, 5, 4, 0, 0, 0, 0 }, 4, 2);

			// 4 Arp Motifs
			pack.arpMotifs[0] = MakeMelodic16({
				MakeStep(0, 1, 106, 1, true), MakeStep(4, 1, 100, 1), MakeStep(5, 1, 104, 1), MakeStep(4, 1, 98, 1),
				MakeStep(0, 2, 110, 1, true), MakeStep(6, 1, 104, 1), MakeStep(5, 1, 102, 1), MakeStep(4, 1, 98, 1),
				MakeStep(2, 1, 104, 1, true), MakeStep(4, 1, 100, 1), MakeStep(5, 1, 106, 1), MakeStep(6, 1, 108, 1, true),
				MakeStep(5, 1, 102, 1), MakeStep(4, 1, 100, 1), MakeStep(2, 1, 98, 1), MakeStep(6, 0, 104, 1)
			});
			pack.arpMotifs[1] = MakeMelodic16({
				MakeStep(0, 1, 108, 1, true), MakeStep(2, 1, 98, 1), MakeStep(4, 1, 102, 1), MakeStep(0, 2, 110, 1, true),
				MakeStep(4, 1, 100, 1), MakeStep(2, 1, 96, 1), MakeStep(0, 1, 104, 1), MakeStep(6, 0, 100, 1),
				MakeStep(5, 1, 108, 1, true), MakeStep(4, 1, 100, 1), MakeStep(2, 1, 98, 1), MakeStep(0, 1, 102, 1),
				MakeStep(4, 1, 106, 1, true), MakeStep(5, 1, 108, 1), MakeStep(6, 1, 110, 1), MakeStep(0, 2, 114, 1, true)
			});
			pack.arpMotifs[2] = MakeMelodic16({
				MakeStep(4, 1, 108, 2, true), Rest(), MakeStep(5, 1, 104, 1), MakeStep(6, 1, 110, 2, true),
				Rest(), MakeStep(5, 1, 102, 1), MakeStep(4, 1, 106, 2), Rest(),
				MakeStep(2, 1, 104, 1, true), MakeStep(4, 1, 100, 1), MakeStep(5, 1, 106, 1), MakeStep(4, 1, 100, 1),
				MakeStep(0, 1, 108, 2, true), Rest(), MakeStep(6, 0, 104, 2), Rest()
			});
			pack.arpMotifs[3] = MakeMelodic16({
				MakeStep(0, 2, 112, 1, true), MakeStep(6, 1, 104, 1), MakeStep(5, 1, 106, 1), MakeStep(4, 1, 100, 1),
				MakeStep(2, 1, 102, 1), MakeStep(4, 1, 100, 1), MakeStep(5, 1, 104, 1), MakeStep(6, 1, 108, 1, true),
				MakeStep(0, 2, 112, 1, true), MakeStep(4, 1, 102, 1), MakeStep(5, 1, 104, 1), MakeStep(2, 1, 100, 1),
				MakeStep(4, 1, 106, 1, true), MakeStep(6, 0, 102, 1), MakeStep(0, 1, 106, 1), MakeStep(4, 1, 110, 1, true)
			});

			// 3 Fills (symphonic double-bass runs, tom cascades & china accents)
			pack.fills[0].drums = MakeKit5(
				MakeDrumTrack16(kKick,    { 127, 116, 122, 116, 126, 114, 122, 116, 126, 116, 124, 118, 127, 118, 127, 120 }),
				MakeDrumTrack16(kSnare,   { 0, 0, 0, 0, 126, 0, 0, 0, 122, 0, 0, 0, 122, 124, 126, 127 }),
				MakeDrumTrack16(kHighTom, { 0, 0, 0, 0, 0, 0, 116, 118, 0, 0, 0, 0, 0, 0, 0, 0 }),
				MakeDrumTrack16(kMidTom,  { 0, 0, 0, 0, 0, 0, 0, 0, 0, 118, 120, 0, 0, 0, 0, 0 }),
				MakeDrumTrack16(kChina,   { 122, 0, 0, 0, 0, 0, 0, 0, 118, 0, 0, 0, 0, 0, 0, 0 })
			);
			pack.fills[0].riff = MakeMelodic16({
				MakeStep(0, 0, 124, 1, true, true), MakeStep(0, 0, 114, 1, false, true), MakeStep(4, 0, 122, 1, true, false), MakeStep(5, 0, 124, 1, true, false),
				MakeStep(0, 0, 120, 1, true, true), MakeStep(2, 0, 120, 1, false, false), MakeStep(4, 0, 124, 1, true, false), MakeStep(6, 0, 124, 1, true, false),
				MakeStep(0, 1, 124, 1, true, false), MakeStep(2, 1, 124, 1, false, false), MakeStep(4, 1, 126, 1, true, false), MakeStep(5, 1, 126, 1, true, false),
				MakeStep(6, 1, 127, 1, true, false), MakeStep(5, 1, 125, 1, false, false), MakeStep(6, 1, 127, 1, true, false), MakeStep(0, 2, 127, 1, true, false)
			});
			pack.fills[1].drums = MakeKit5(
				MakeDrumTrack16(kKick,    { 127, 114, 120, 114, 126, 114, 122, 116, 126, 116, 124, 116, 127, 118, 127, 120 }),
				MakeDrumTrack16(kSnare,   { 0, 0, 0, 0, 126, 0, 114, 0, 0, 0, 0, 118, 124, 0, 126, 127 }),
				MakeDrumTrack16(kHighTom, { 0, 0, 0, 0, 0, 0, 0, 0, 118, 120, 0, 0, 0, 0, 0, 0 }),
				MakeDrumTrack16(kLowTom,  { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 122, 0, 0, 124, 0, 0 }),
				MakeDrumTrack16(kCrash,   { 120, 0, 0, 0, 0, 0, 0, 0, 118, 0, 0, 0, 118, 0, 0, 0 })
			);
			pack.fills[1].riff = MakeMelodic16({
				MakeStep(0, 0, 124, 2, true, false), Rest(), MakeStep(6, 0, 122, 1, true, false), MakeStep(5, 0, 120, 1, false, false),
				MakeStep(4, 0, 124, 2, true, false), Rest(), MakeStep(2, 0, 120, 1, false, false), MakeStep(0, 0, 118, 1, true, true),
				MakeStep(0, 0, 122, 1, true, true), MakeStep(4, 0, 124, 1, true, false), MakeStep(5, 0, 124, 1, true, false), MakeStep(6, 0, 126, 1, true, false),
				MakeStep(0, 1, 126, 2, true, false), Rest(), MakeStep(6, 0, 127, 2, true, false), Rest()
			});
			pack.fills[2].drums = MakeKit5(
				MakeDrumTrack16(kKick,    { 127, 114, 120, 122, 126, 114, 124, 116, 126, 118, 124, 118, 126, 118, 127, 120 }),
				MakeDrumTrack16(kSnare,   { 0, 0, 0, 0, 126, 0, 0, 0, 124, 0, 124, 0, 126, 0, 126, 127 }),
				MakeDrumTrack16(kMidTom,  { 0, 0, 0, 0, 0, 0, 118, 116, 0, 120, 0, 0, 0, 0, 0, 0 }),
				MakeDrumTrack16(kLowTom,  { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 122, 0, 124, 0, 0 }),
				MakeDrumTrack16(kChina,   { 122, 0, 0, 0, 114, 0, 0, 0, 118, 0, 0, 0, 0, 0, 0, 0 })
			);
			pack.fills[2].riff = MakeMelodic16({
				MakeStep(0, 0, 124, 1, true, true), MakeStep(4, 0, 124, 1, true, false), MakeStep(5, 0, 122, 1, false, false), MakeStep(6, 0, 126, 1, true, false),
				MakeStep(0, 1, 124, 2, true, false), Rest(), MakeStep(5, 0, 122, 1, true, false), MakeStep(4, 0, 120, 1, false, false),
				MakeStep(2, 0, 122, 1, true, false), MakeStep(4, 0, 124, 1, true, false), MakeStep(5, 0, 124, 1, true, false), MakeStep(6, 0, 126, 1, true, false),
				MakeStep(4, 1, 126, 1, true, false), MakeStep(5, 1, 126, 1, true, false), MakeStep(6, 1, 127, 1, true, false), MakeStep(0, 2, 127, 1, true, false)
			});

			// 3 1-Bar Bass Spotlight Fills (neoclassical Harmonic Minor galloping bass solos)
			pack.bassFills[0] = MakeMelodic16({
				MakeStep(0, 0, 124, 1, true, false), MakeStep(2, 0, 118, 1, false, false), MakeStep(4, 0, 122, 1, true, false), MakeStep(5, 0, 120, 1, false, false),
				MakeStep(6, 0, 124, 1, true, false), MakeStep(0, 1, 122, 1, false, false), MakeStep(5, 0, 120, 1, true, false), MakeStep(4, 0, 118, 1, false, false),
				MakeStep(2, 0, 120, 1, true, false), MakeStep(4, 0, 122, 1, false, false), MakeStep(5, 0, 124, 1, true, false), MakeStep(6, 0, 125, 1, false, false),
				MakeStep(0, 1, 126, 1, true, false), MakeStep(6, 0, 122, 1, false, false), MakeStep(5, 0, 124, 1, true, false), MakeStep(4, 0, 127, 2, true, false)
			});
			pack.bassFills[1] = MakeMelodic16({
				MakeStep(0, 0, 126, 1, true, false), MakeStep(0, 0, 116, 1, false, true), MakeStep(4, 0, 122, 1, true, false), MakeStep(0, 1, 124, 1, true, false),
				MakeStep(6, 0, 122, 1, true, false), MakeStep(5, 0, 120, 1, false, false), MakeStep(4, 0, 124, 1, true, false), MakeStep(2, 0, 118, 1, false, false),
				MakeStep(0, 0, 122, 1, true, true), MakeStep(2, 0, 120, 1, false, false), MakeStep(4, 0, 124, 1, true, false), MakeStep(6, 0, 125, 1, true, false),
				MakeStep(0, 1, 126, 1, true, false), MakeStep(2, 1, 126, 1, true, false), MakeStep(4, 1, 127, 1, true, false), MakeStep(0, 1, 127, 2, true, false)
			});
			pack.bassFills[2] = MakeMelodic16({
				MakeStep(4, 0, 124, 1, true, false), MakeStep(5, 0, 120, 1, false, false), MakeStep(6, 0, 124, 1, true, false), MakeStep(0, 1, 124, 1, true, false),
				MakeStep(2, 1, 122, 1, false, false), MakeStep(0, 1, 120, 1, false, false), MakeStep(6, 0, 124, 1, true, false), MakeStep(4, 0, 118, 1, false, false),
				MakeStep(5, 0, 122, 1, true, false), MakeStep(6, 0, 124, 1, false, false), MakeStep(4, 0, 122, 1, true, false), MakeStep(2, 0, 120, 1, false, false),
				MakeStep(0, 0, 124, 1, true, false), MakeStep(4, 0, 124, 1, true, false), MakeStep(6, 0, 126, 1, true, false), MakeStep(0, 1, 127, 2, true, false)
			});

			// 3 1-Bar Guitar/Lead Spotlight Fills (virtuosic Harmonic Minor sweep-arpeggio fills)
			pack.leadFills[0] = MakeMelodic16({
				MakeStep(0, 1, 120, 1, true), MakeStep(2, 1, 118, 1), MakeStep(4, 1, 122, 1, true), MakeStep(6, 1, 120, 1),
				MakeStep(0, 2, 124, 1, true), MakeStep(2, 2, 126, 1, true), MakeStep(0, 2, 120, 1), MakeStep(6, 1, 118, 1),
				MakeStep(4, 1, 122, 1, true), MakeStep(5, 1, 120, 1), MakeStep(6, 1, 124, 1, true), MakeStep(0, 2, 124, 1),
				MakeStep(2, 2, 126, 1, true), MakeStep(4, 2, 127, 1, true), MakeStep(6, 1, 124, 1), MakeStep(0, 2, 127, 2, true)
			});
			pack.leadFills[1] = MakeMelodic16({
				MakeStep(4, 1, 122, 1, true), MakeStep(6, 1, 120, 1), MakeStep(0, 2, 124, 1, true), MakeStep(2, 2, 124, 1),
				MakeStep(4, 2, 126, 1, true), MakeStep(2, 2, 120, 1), MakeStep(0, 2, 122, 1), MakeStep(6, 1, 120, 1),
				MakeStep(5, 1, 122, 1, true), MakeStep(4, 1, 120, 1), MakeStep(2, 1, 118, 1), MakeStep(4, 1, 122, 1, true),
				MakeStep(5, 1, 124, 1), MakeStep(6, 1, 126, 1, true), MakeStep(0, 2, 126, 1, true), MakeStep(4, 2, 127, 2, true)
			});
			pack.leadFills[2] = MakeMelodic16({
				MakeStep(0, 2, 124, 1, true), MakeStep(6, 1, 118, 1), MakeStep(5, 1, 120, 1), MakeStep(4, 1, 122, 1, true),
				MakeStep(2, 1, 118, 1), MakeStep(0, 1, 118, 1), MakeStep(2, 1, 120, 1), MakeStep(4, 1, 122, 1, true),
				MakeStep(5, 1, 122, 1), MakeStep(6, 1, 124, 1, true), MakeStep(0, 2, 124, 1), MakeStep(2, 2, 126, 1, true),
				MakeStep(4, 2, 126, 1, true), MakeStep(5, 2, 127, 1, true), MakeStep(6, 1, 124, 1), MakeStep(0, 2, 127, 2, true)
			});

			// 3 Breakdowns
			pack.breakdowns[0].tension.drums = MakeKit4(
				MakeDrumTrack16(kKick,  { 126, 0, 0, 0, 0, 0, 118, 0, 0, 0, 124, 0, 0, 0, 0, 0 }),
				MakeDrumTrack16(kSnare, { 0, 0, 0, 0, 0, 0, 0, 0, 126, 0, 0, 0, 0, 0, 108, 118 }),
				MakeDrumTrack16(kCrash, { 120, 0, 0, 0, 0, 0, 114, 0, 122, 0, 0, 0, 0, 0, 0, 0 }),
				MakeDrumTrack16(kRide,  { 0, 0, 88, 0, 0, 0, 88, 0, 0, 0, 88, 0, 0, 0, 92, 0 })
			);
			pack.breakdowns[0].tension.bass = MakeMelodic16({
				MakeStep(0, 0, 124, 2, true, false), Rest(), MakeStep(0, 0, 114, 1, false, true), MakeStep(0, 0, 118, 1, true, true),
				Rest(), Rest(), MakeStep(5, 0, 122, 2, true, false), Rest(),
				MakeStep(4, 0, 124, 2, true, false), Rest(), MakeStep(0, 0, 118, 1, true, true), MakeStep(0, 0, 112, 1, false, true),
				Rest(), Rest(), MakeStep(6, 0, 124, 2, true, false), Rest()
			});
			pack.breakdowns[0].tension.lead = pack.leadPool[0];
			pack.breakdowns[0].tension.progression = MakeProg({ 0, 5, 4, 6, 0, 0, 0, 0 }, 4, 1);
			pack.breakdowns[0].tension.halfTimeFeel = true;
			pack.breakdowns[0].tension.drumFillMode = 2;
			pack.breakdowns[0].tension.filterOpenness = 0.64f;

			pack.breakdowns[0].drop.drums = MakeKit4(
				MakeDrumTrack16(kKick,  { 127, 112, 122, 112, 126, 112, 122, 112, 127, 112, 122, 112, 126, 114, 124, 116 }),
				MakeDrumTrack16(kSnare, { 0, 0, 0, 0, 127, 0, 0, 0, 0, 0, 0, 0, 127, 0, 106, 120 }),
				MakeDrumTrack16(kCrash, { 122, 0, 0, 0, 114, 0, 0, 0, 120, 0, 0, 0, 114, 0, 0, 0 }),
				MakeDrumTrack16(kRide,  { 0, 0, 96, 0, 0, 0, 96, 0, 0, 0, 96, 0, 0, 0, 100, 0 })
			);
			pack.breakdowns[0].drop.bass = pack.bassPool[1];
			pack.breakdowns[0].drop.lead = pack.leadPool[3];
			pack.breakdowns[0].drop.progression = pack.progPool[0];
			pack.breakdowns[0].drop.halfTimeFeel = false;
			pack.breakdowns[0].drop.drumFillMode = 2;
			pack.breakdowns[0].drop.filterOpenness = 0.98f;
			pack.breakdowns[0].orchestralFocus = true;
			pack.breakdowns[0].doubleBassDrop = true;

			pack.breakdowns[1].tension = pack.breakdowns[0].tension;
			pack.breakdowns[1].tension.drums = MakeKit4(
				MakeDrumTrack16(kKick,  { 127, 116, 0, 122, 0, 0, 124, 0, 0, 0, 126, 116, 0, 0, 124, 0 }),
				MakeDrumTrack16(kSnare, { 0, 0, 0, 0, 0, 0, 0, 0, 127, 0, 0, 0, 0, 0, 0, 0 }),
				MakeDrumTrack16(kCrash, { 120, 0, 0, 0, 112, 0, 0, 0, 122, 0, 0, 0, 114, 0, 0, 0 }),
				MakeDrumTrack16(kRide,  { 0, 0, 86, 0, 0, 0, 86, 0, 0, 0, 86, 0, 0, 0, 90, 0 })
			);
			pack.breakdowns[1].tension.bass = pack.bassPool[2];
			pack.breakdowns[1].tension.lead = pack.leadPool[2];
			pack.breakdowns[1].drop = pack.breakdowns[0].drop;
			pack.breakdowns[1].drop.drums = pack.drumPool[2];
			pack.breakdowns[1].drop.bass = pack.bassPool[0];
			pack.breakdowns[1].drop.lead = pack.leadPool[0];
			pack.breakdowns[1].drop.progression = pack.progPool[1];

			pack.breakdowns[2].tension = pack.breakdowns[0].tension;
			pack.breakdowns[2].tension.drums = MakeKit3(
				MakeDrumTrack16(kKick,  { 126, 0, 118, 0, 124, 0, 118, 0, 126, 0, 120, 0, 124, 0, 126, 0 }),
				MakeDrumTrack16(kSnare, { 0, 0, 0, 0, 0, 0, 0, 0, 124, 0, 110, 0, 118, 120, 124, 127 }),
				MakeDrumTrack16(kCrash, { 118, 0, 0, 0, 0, 0, 0, 0, 120, 0, 0, 0, 0, 0, 0, 0 })
			);
			pack.breakdowns[2].tension.bass = pack.bassPool[3];
			pack.breakdowns[2].tension.lead = pack.leadPool[1];
			pack.breakdowns[2].tension.halfTimeFeel = false;
			pack.breakdowns[2].drop = pack.breakdowns[0].drop;
			pack.breakdowns[2].drop.bass = pack.bassPool[3];
			pack.breakdowns[2].drop.lead = pack.leadPool[1];
			pack.breakdowns[2].drop.progression = pack.progPool[2];
			pack.breakdowns[2].orchestralFocus = true;
			pack.breakdowns[2].doubleBassDrop = true;

			for (size_t i = 0; i < 3; ++i) {
				SectionArrangement& s = pack.sections[i];
				s.drums = pack.drumPool[i];
				s.bass = pack.bassPool[i];
				s.lead = pack.leadPool[i];
				s.progression = pack.progPool[i];
				s.halfTimeFeel = false;
				s.drumFillMode = 2;
				s.filterOpenness = (i == 0) ? 0.76f : ((i == 1) ? 0.84f : 0.90f);
			}
			pack.sections[static_cast<size_t>(SongSection::BreakdownTension)] = pack.breakdowns[0].tension;
			pack.sections[static_cast<size_t>(SongSection::BreakdownDrop)] = pack.breakdowns[0].drop;

			// 3 Signature Breaks (2 bars = 32 steps)
			pack.signatureBreaks[0].name = "CHOIR FANFARE";
			pack.signatureBreaks[0].stopTimeHits = true;
			pack.signatureBreaks[0].orchestralSurge = true;
			pack.signatureBreaks[0].filterSweepStart = 0.74f;
			pack.signatureBreaks[0].filterSweepEnd = 1.0f;
			pack.signatureBreaks[0].drums = MakeKit4(
				MakeDrumTrack32(kKick,  { 127, 0, 0, 0, 126, 0, 0, 0, 127, 0, 0, 124, 0, 0, 126, 0 },
										{ 127, 114, 124, 114, 126, 114, 124, 114, 127, 114, 124, 114, 126, 116, 126, 118 }),
				MakeDrumTrack32(kSnare, { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 126, 0 },
										{ 0, 0, 0, 0, 127, 0, 0, 0, 0, 0, 0, 0, 127, 0, 116, 124 }),
				MakeDrumTrack32(kCrash, { 124, 0, 0, 0, 122, 0, 0, 0, 124, 0, 0, 120, 0, 0, 124, 0 },
										{ 124, 0, 0, 0, 0, 0, 0, 0, 118, 0, 0, 0, 0, 0, 0, 0 }),
				MakeDrumTrack32(kRide,  { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
										{ 0, 0, 96, 0, 0, 0, 96, 0, 0, 0, 96, 0, 0, 0, 100, 0 })
			);
			pack.signatureBreaks[0].riff = MakeMelodic32Bars(
				{ MakeStep(0, 0, 127, 2, true, false), Rest(), Rest(), Rest(),
				  MakeStep(5, 0, 126, 2, true, false), Rest(), Rest(), Rest(),
				  MakeStep(4, 0, 127, 2, true, false), Rest(), Rest(), MakeStep(6, 0, 126, 1, true, false),
				  Rest(), Rest(), MakeStep(0, 1, 127, 1, true, false), Rest() },
				{ MakeStep(0, 0, 126, 1, true, true), MakeStep(0, 0, 114, 1, false, true), MakeStep(4, 0, 124, 1, true, false), MakeStep(5, 0, 124, 1, true, false),
				  MakeStep(0, 0, 122, 1, true, true), MakeStep(6, 0, 124, 1, true, false), MakeStep(5, 0, 122, 1, false, false), MakeStep(4, 0, 122, 1, true, false),
				  MakeStep(0, 0, 124, 1, true, true), MakeStep(2, 0, 122, 1, false, false), MakeStep(4, 0, 124, 1, true, false), MakeStep(5, 0, 126, 1, true, false),
				  MakeStep(6, 0, 127, 2, true, false), Rest(), MakeStep(0, 1, 127, 2, true, false), Rest() }
			);
			pack.signatureBreaks[0].lead = MakeMelodic32Bars(
				{ MakeStep(0, 1, 116, 2, true), Rest(), Rest(), Rest(),
				  MakeStep(5, 1, 116, 2, true), Rest(), Rest(), Rest(),
				  MakeStep(4, 1, 118, 2, true), Rest(), Rest(), MakeStep(6, 1, 118, 1, true),
				  Rest(), Rest(), MakeStep(0, 2, 120, 1, true), Rest() },
				{ MakeStep(0, 1, 114, 1, true), MakeStep(2, 1, 108, 1), MakeStep(4, 1, 112, 1), MakeStep(5, 1, 114, 1, true),
				  MakeStep(6, 1, 116, 1, true), MakeStep(5, 1, 110, 1), MakeStep(4, 1, 112, 1), MakeStep(2, 1, 108, 1),
				  MakeStep(0, 2, 118, 1, true), MakeStep(6, 1, 112, 1), MakeStep(5, 1, 114, 1), MakeStep(4, 1, 112, 1),
				  MakeStep(5, 1, 116, 1, true), MakeStep(6, 1, 118, 1, true), MakeStep(0, 2, 120, 2, true), Rest() }
			);

			pack.signatureBreaks[1].name = "TREMOLO SURGE";
			pack.signatureBreaks[1].doubleBassBar1 = true;
			pack.signatureBreaks[1].orchestralSurge = true;
			pack.signatureBreaks[1].filterSweepStart = 0.78f;
			pack.signatureBreaks[1].filterSweepEnd = 1.0f;
			pack.signatureBreaks[1].drums = MakeKit4(
				MakeDrumTrack32(kKick,  { 127, 114, 124, 114, 126, 114, 124, 114, 127, 114, 124, 114, 126, 116, 124, 116 },
										{ 127, 116, 124, 116, 127, 116, 124, 116, 127, 0, 122, 0, 126, 118, 126, 0 }),
				MakeDrumTrack32(kSnare, { 0, 0, 0, 0, 126, 0, 0, 0, 0, 0, 0, 0, 127, 0, 0, 110 },
										{ 0, 0, 0, 0, 127, 0, 0, 0, 124, 0, 116, 0, 122, 124, 126, 127 }),
				MakeDrumTrack32(kCrash, { 122, 0, 0, 0, 0, 0, 0, 0, 116, 0, 0, 0, 0, 0, 0, 0 },
										{ 122, 0, 0, 0, 0, 0, 0, 0, 118, 0, 0, 0, 0, 0, 0, 0 }),
				MakeDrumTrack32(kRide,  { 96, 0, 92, 0, 96, 0, 92, 0, 96, 0, 92, 0, 96, 0, 94, 0 },
										{ 98, 0, 94, 0, 98, 0, 94, 0, 0, 0, 0, 0, 0, 0, 0, 0 })
			);
			pack.signatureBreaks[1].riff = MakeMelodic32Bars(
				{ MakeStep(0, 0, 124, 1, true, true), MakeStep(0, 0, 112, 1, false, true), MakeStep(0, 0, 118, 1, true, true), MakeStep(5, 0, 124, 1, true, false),
				  MakeStep(0, 0, 120, 1, true, true), MakeStep(0, 0, 112, 1, false, true), MakeStep(4, 0, 124, 1, true, false), MakeStep(5, 0, 122, 1, false, false),
				  MakeStep(0, 0, 124, 1, true, true), MakeStep(0, 0, 112, 1, false, true), MakeStep(6, 0, 126, 1, true, false), MakeStep(5, 0, 124, 1, false, false),
				  MakeStep(4, 0, 124, 1, true, false), MakeStep(2, 0, 122, 1, false, false), MakeStep(0, 0, 120, 1, true, true), MakeStep(6, 0, 124, 1, true, false) },
				{ MakeStep(0, 0, 126, 1, true, true), MakeStep(4, 0, 124, 1, true, false), MakeStep(5, 0, 124, 1, true, false), MakeStep(6, 0, 126, 1, true, false),
				  MakeStep(0, 1, 126, 2, true, false), Rest(), MakeStep(6, 0, 124, 1, true, false), MakeStep(5, 0, 122, 1, false, false),
				  MakeStep(4, 0, 124, 1, true, false), MakeStep(5, 0, 124, 1, true, false), MakeStep(6, 0, 126, 1, true, false), MakeStep(0, 1, 126, 1, true, false),
				  MakeStep(2, 1, 126, 2, true, false), Rest(), MakeStep(4, 1, 127, 2, true, false), Rest() }
			);
			pack.signatureBreaks[1].lead = MakeMelodic32Bars(
				{ MakeStep(0, 1, 112, 1, true), MakeStep(4, 1, 108, 1), MakeStep(5, 1, 112, 1), MakeStep(4, 1, 106, 1),
				  MakeStep(2, 1, 110, 1), MakeStep(4, 1, 108, 1), MakeStep(5, 1, 114, 1, true), MakeStep(6, 1, 114, 1),
				  MakeStep(0, 2, 116, 1, true), MakeStep(6, 1, 112, 1), MakeStep(5, 1, 114, 1), MakeStep(4, 1, 110, 1),
				  MakeStep(5, 1, 114, 1), MakeStep(6, 1, 116, 1, true), MakeStep(0, 2, 118, 2, true), Rest() },
				{ MakeStep(0, 2, 118, 1, true), MakeStep(2, 2, 114, 1), MakeStep(4, 2, 118, 1, true), MakeStep(5, 2, 120, 1, true),
				  MakeStep(4, 2, 116, 2), Rest(), MakeStep(2, 2, 114, 2), Rest(),
				  MakeStep(0, 2, 118, 2, true), Rest(), MakeStep(6, 1, 116, 2, true), Rest(),
				  MakeStep(5, 1, 116, 2), Rest(), MakeStep(4, 1, 118, 2, true), Rest() }
			);

			pack.signatureBreaks[2].name = "OPERATIC DUET";
			pack.signatureBreaks[2].orchestralSurge = true;
			pack.signatureBreaks[2].filterSweepStart = 0.72f;
			pack.signatureBreaks[2].filterSweepEnd = 0.98f;
			pack.signatureBreaks[2].drums = MakeKit4(
				MakeDrumTrack32(kKick,  { 127, 0, 118, 120, 0, 0, 122, 0, 126, 0, 118, 120, 0, 0, 122, 114 },
										{ 127, 114, 122, 0, 124, 0, 120, 114, 126, 0, 120, 114, 124, 116, 126, 0 }),
				MakeDrumTrack32(kSnare, { 0, 0, 0, 0, 126, 0, 0, 0, 0, 0, 0, 0, 127, 0, 0, 88 },
										{ 0, 0, 0, 0, 127, 0, 0, 0, 0, 0, 0, 0, 127, 0, 112, 124 }),
				MakeDrumTrack32(kCrash, { 120, 0, 0, 0, 0, 0, 0, 0, 116, 0, 0, 0, 0, 0, 0, 0 },
										{ 122, 0, 0, 0, 0, 0, 0, 0, 118, 0, 0, 0, 0, 0, 0, 0 }),
				MakeDrumTrack32(kRide,  { 94, 0, 88, 0, 94, 0, 88, 0, 94, 0, 88, 0, 94, 0, 92, 0 },
										{ 96, 0, 92, 0, 96, 0, 92, 0, 96, 0, 92, 0, 98, 0, 0, 0 })
			);
			pack.signatureBreaks[2].riff = MakeMelodic32Bars(
				{ MakeStep(0, 0, 124, 2, true, false), Rest(), MakeStep(5, 0, 122, 2, true, false), Rest(),
				  MakeStep(4, 0, 124, 2, true, false), Rest(), MakeStep(6, 0, 122, 2, true, false), Rest(),
				  MakeStep(0, 0, 122, 1, true, true), MakeStep(0, 0, 112, 1, false, true), MakeStep(2, 0, 120, 2, false, false), Rest(),
				  MakeStep(4, 0, 124, 2, true, false), Rest(), MakeStep(6, 0, 124, 2, true, false), Rest() },
				{ MakeStep(0, 0, 124, 1, true, true), MakeStep(0, 0, 114, 1, false, true), MakeStep(5, 0, 124, 2, true, false), Rest(),
				  MakeStep(6, 0, 126, 2, true, false), Rest(), MakeStep(4, 0, 122, 2, true, false), Rest(),
				  MakeStep(2, 0, 122, 1, false, false), MakeStep(4, 0, 124, 1, true, false), MakeStep(5, 0, 124, 1, true, false), MakeStep(6, 0, 126, 1, true, false),
				  MakeStep(0, 1, 127, 2, true, false), Rest(), MakeStep(6, 0, 126, 2, true, false), Rest() }
			);
			pack.signatureBreaks[2].lead = MakeMelodic32Bars(
				{ MakeStep(0, 1, 114, 3, true), Rest(), Rest(), MakeStep(2, 1, 108, 1),
				  MakeStep(4, 1, 116, 3, true), Rest(), Rest(), Rest(),
				  MakeStep(5, 1, 114, 2, true), Rest(), MakeStep(4, 1, 110, 2), Rest(),
				  MakeStep(6, 0, 112, 3, true), Rest(), Rest(), Rest() },
				{ MakeStep(0, 2, 118, 2, true), Rest(), MakeStep(6, 1, 112, 1), MakeStep(5, 1, 114, 1),
				  MakeStep(4, 1, 116, 2, true), Rest(), MakeStep(2, 1, 110, 2), Rest(),
				  MakeStep(4, 1, 114, 1, true), MakeStep(5, 1, 114, 1), MakeStep(6, 1, 118, 2, true), Rest(),
				  MakeStep(0, 2, 120, 4, true), Rest(), Rest(), Rest() }
			);
		}

	} // namespace

	uint8_t MelodicPattern::EffectiveLength() const noexcept {
		if (length < 1u) {
			return 1u;
		}
		if (length > kMaxMelodicSteps) {
			return kMaxMelodicSteps;
		}
		return length;
	}

	const NoteStep& MelodicPattern::StepAt(uint32_t stepIndex) const noexcept {
		const uint32_t len = static_cast<uint32_t>(EffectiveLength());
		return steps[static_cast<size_t>(stepIndex % len)];
	}

	uint8_t MelodicPattern::ActiveNoteCount() const noexcept {
		const uint8_t len = EffectiveLength();
		uint8_t count = 0u;
		for (uint8_t i = 0; i < len; ++i) {
			if (steps[i].velocity > 0u) {
				++count;
			}
		}
		return count;
	}

	const SectionArrangement& GenrePack::Section(SongSection s) const noexcept {
		const size_t idx = static_cast<size_t>(s);
		return sections[(idx < kSectionCount) ? idx : 0u];
	}

	const BreakdownTemplate& GenrePack::Breakdown(size_t index) const noexcept {
		return breakdowns[index % kBreakdownTemplateCount];
	}

	const SignatureBreak& GenrePack::Break(size_t index) const noexcept {
		return signatureBreaks[index % kSignatureBreakCount];
	}

	const MelodicPattern& GenrePack::BassFill(size_t index) const noexcept {
		return bassFills[index % kGenreFillCount];
	}

	const MelodicPattern& GenrePack::LeadFill(size_t index) const noexcept {
		return leadFills[index % kGenreFillCount];
	}

	const GenrePack& GetGenrePack(GenreId genre) noexcept {
		static const struct PackTable {
			std::array<GenrePack, kGenreCount> packs{};
			PackTable() noexcept {
				InitDarkTechnoPack(packs[0]);
				InitMelodicHousePack(packs[1]);
				InitDubstepPack(packs[2]);
				InitGrooveMetalPack(packs[3]);
				InitSymphonicMetalPack(packs[4]);
			}
		} table;

		const size_t idx = static_cast<size_t>(genre);
		return table.packs[(idx < kGenreCount) ? idx : 0u];
	}

	const char* GenreName(GenreId genre) noexcept {
		return GetGenrePack(genre).name;
	}

} // namespace music

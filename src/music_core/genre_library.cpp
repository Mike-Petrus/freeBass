#include "music_core/genre_library.h"

#include <algorithm>

#if defined(_MSC_VER)
#define FB_NOINLINE __declspec(noinline)
#else
#define FB_NOINLINE
#endif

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

		constexpr DrumKitPattern MakeKit1(const DrumTrack& t0) noexcept {
			DrumKitPattern kit{};
			kit.trackCount = 1;
			kit.tracks[0] = t0;
			return kit;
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

#if defined(_MSC_VER)
#pragma optimize("g", off)
#endif

		FB_NOINLINE void InitDarkTechnoPack(GenrePack& pack) noexcept {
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
			pack.drumPool[6] = MakeKit5(
				ParseDrumTrack(kKick,      "X... X..g X... X.x.", 127u, 118u, 72u),
				ParseDrumTrack(kClap,      ".... X... .... X..g", 120u, 108u, 60u),
				ParseDrumTrack(kClosedHat, "x.X. x.X. x.X. x.X.", 104u, 72u, 52u),
				ParseDrumTrack(kOpenHat,   "..X. .... ..X. ....", 98u, 88u, 64u),
				ParseDrumTrack(kRimshot,   ".g.. .x.. .g.. .X..", 92u, 78u, 62u)
			);
			pack.drumPool[7] = MakeKit5(
				ParseDrumTrack(kKick,      "X... X... X..g X..g", 127u, 120u, 74u),
				ParseDrumTrack(kSnare,     ".... X... ..g. X..g", 120u, 106u, 64u),
				ParseDrumTrack(kClosedHat, "xgXg xgXg xgXg xgXX", 104u, 76u, 56u),
				ParseDrumTrack(kRide,      "x.x. x.x. x.x. x.X.", 96u, 80u, 60u),
				ParseDrumTrack(kCrash,     "X... .... .... ....", 110u, 96u, 70u)
			);
			pack.drumPool[8] = MakeKit4(
				ParseDrumTrack(kKick,      "X..g X... X... X.g.", 127u, 120u, 76u),
				ParseDrumTrack(kClap,      ".... X..g .... X...", 122u, 112u, 58u),
				ParseDrumTrack(kClosedHat, "gXxg gXxg gXxg gXXX", 106u, 78u, 54u),
				ParseDrumTrack(kOpenHat,   "..x. ..x. ..x. ..X.", 102u, 90u, 68u)
			);
			pack.drumPool[9] = MakeKit5(
				ParseDrumTrack(kKick,      "X... X.g. X.g. X..g", 127u, 120u, 78u),
				ParseDrumTrack(kSnare,     ".... X... .... X.g.", 122u, 110u, 66u),
				ParseDrumTrack(kClap,      ".... X... .... X..x", 118u, 84u, 58u),
				ParseDrumTrack(kRide,      "X.X. X.X. X.X. X.X.", 102u, 88u, 66u),
				ParseDrumTrack(kRimshot,   "..x. .g.. ..x. .X.g", 94u, 80u, 64u)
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
			{
				const std::array<int8_t, 6> d6 = { 0, 0, 1, 0, 4, 6 };
				pack.bassPool[6] = ParseMelodicPattern("X.x^ x.X. X.x^ xX.x", d6.data(), d6.size(), 112u);
				const std::array<int8_t, 5> d7 = { 0, 1, 3, 4, 1 };
				pack.bassPool[7] = ParseMelodicPattern("X-x. ^.x. X.xX .x^.", d7.data(), d7.size(), 114u);
				pack.bassPool[8] = MutateOctaveLeap(pack.bassPool[0], 3u, 1);
				pack.bassPool[9] = MutateCallAndResponseInversion(pack.bassPool[3]);
			}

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
			pack.leadPool[6] = MutateOctaveLeap(pack.leadPool[0], 2u, 1);
			pack.leadPool[7] = MutateCallAndResponseInversion(pack.leadPool[1]);
			pack.leadPool[8] = MutateDensity(pack.leadPool[2], true);
			pack.leadPool[9] = MutateSyncopationShift(pack.leadPool[4], 2);

			// 10 Progressions
			pack.progPool[0] = MakeProg({ 0, 1, 0, 6, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[1] = MakeProg({ 0, 5, 6, 0, 0, 0, 0, 0 }, 3, 2);
			pack.progPool[2] = MakeProg({ 0, 3, 4, 5, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[3] = MakeProg({ 0, 6, 5, 1, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[4] = MakeProg({ 0, 1, 3, 4, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[5] = MakeProg({ 0, 4, 1, 6, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[6] = MakeProg({ 0, 3, 1, 6, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[7] = MakeProg({ 0, 5, 4, 1, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[8] = MakeProg({ 0, 6, 1, 0, 0, 0, 0, 0 }, 3, 2);
			pack.progPool[9] = MakeProg({ 0, 1, 4, 6, 0, 0, 0, 0 }, 4, 2);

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

			// Break 3: Dedicated Unison Staccato Break (zero melody, locked drums + bass staccato hits)
			pack.signatureBreaks[3].name = "UNISON STACCATO";
			pack.signatureBreaks[3].stopTimeHits = true;
			pack.signatureBreaks[3].unisonStaccato = true;
			pack.signatureBreaks[3].filterSweepStart = 0.70f;
			pack.signatureBreaks[3].filterSweepEnd = 1.0f;
			pack.signatureBreaks[3].drums = MakeKit4(
				ParseDrumTrack(kKick,  "X..X ..X. X..X ..X. | X.X. ..X. X.X. X...", 127u, 122u, 110u),
				ParseDrumTrack(kClap,  "X..X ..X. X..X ..X. | X.X. ..X. X.X. X...", 124u, 118u, 104u),
				ParseDrumTrack(kSnare, ".... .... X..X ..X. | ..X. ..X. X.X. X...", 124u, 116u, 100u),
				ParseDrumTrack(kCrash, "X... .... X... .... | X... .... X... X...", 122u, 114u, 100u)
			);
			{
				const std::array<int8_t, 14> uDegs = { 0, 0, 1, 0, 0, 4, 0, 1, 0, 4, 1, 0, 6, 0 };
				pack.signatureBreaks[3].riff = ParseMelodicPattern(
					"X..X ..X. X..X ..X. | X.X. ..X. X.X. X...",
					uDegs.data(), uDegs.size(), 126u);
			}
			pack.signatureBreaks[3].lead.length = 32u;

			// 6 Progressive Build Stages (Sandstorm-style gradual warehouse ramp)
			// Stage 0: Sparse pounding kick + muffled sub pulse
			pack.buildStages[0].drums = MakeKit1(
				ParseDrumTrack(kKick, "X... X... X... X...", 118u, 112u, 92u)
			);
			{
				const std::array<int8_t, 4> d0 = { 0, 0, 0, 1 };
				pack.buildStages[0].bass = ParseMelodicPattern("x... .... x... ....", d0.data(), d0.size(), 84u);
			}
			pack.buildStages[0].enableBass = true;
			pack.buildStages[0].drumsGain = 0.62f;
			pack.buildStages[0].bassGain = 0.36f;
			pack.buildStages[0].filterOpenness = 0.14f;
			pack.buildStages[0].filterBias = -0.30f;

			// Stage 1: Crisp offbeat claps + light closed hats enter
			pack.buildStages[1].drums = MakeKit3(
				ParseDrumTrack(kKick,      "X... X... X... X...", 120u, 114u, 94u),
				ParseDrumTrack(kClap,      ".... X... .... X...", 104u, 96u, 72u),
				ParseDrumTrack(kClosedHat, "..x. ..x. ..x. ..x.", 82u, 62u, 48u)
			);
			{
				const std::array<int8_t, 4> d0 = { 0, 0, 0, 1 };
				pack.buildStages[1].bass = ParseMelodicPattern("x... .... x... ..x.", d0.data(), d0.size(), 92u);
			}
			pack.buildStages[1].enableBass = true;
			pack.buildStages[1].drumsGain = 0.74f;
			pack.buildStages[1].bassGain = 0.50f;
			pack.buildStages[1].filterOpenness = 0.24f;
			pack.buildStages[1].filterBias = -0.20f;

			// Stage 2: Rolling 16th hi-hats + offbeat open hats + rhythmic acid bass enter
			pack.buildStages[2].drums = MakeKit4(
				ParseDrumTrack(kKick,      "X... X... X... X...", 124u, 118u, 100u),
				ParseDrumTrack(kClap,      ".... X... .... X...", 110u, 102u, 80u),
				ParseDrumTrack(kClosedHat, "gXgX gXgX gXgX gXgX", 90u, 68u, 52u),
				ParseDrumTrack(kOpenHat,   "..X. ..X. ..X. ..X.", 88u, 78u, 62u)
			);
			{
				const std::array<int8_t, 6> d1 = { 0, 0, 1, 0, 0, 4 };
				pack.buildStages[2].bass = ParseMelodicPattern("X.x. x... X.x. ..x.", d1.data(), d1.size(), 102u);
			}
			pack.buildStages[2].enableBass = true;
			pack.buildStages[2].enableChords = true;
			pack.buildStages[2].drumsGain = 0.84f;
			pack.buildStages[2].bassGain = 0.66f;
			pack.buildStages[2].chordGain = 0.40f;
			pack.buildStages[2].filterOpenness = 0.38f;
			pack.buildStages[2].filterBias = -0.08f;

			// Stage 3: Full pool drums & bassline riff open up + dark harmonic chords
			pack.buildStages[3].drums = pack.drumPool[1];
			pack.buildStages[3].usePoolDrums = true;
			pack.buildStages[3].usePoolBass = true;
			pack.buildStages[3].enableBass = true;
			pack.buildStages[3].enableChords = true;
			pack.buildStages[3].drumsGain = 0.92f;
			pack.buildStages[3].bassGain = 0.82f;
			pack.buildStages[3].chordGain = 0.64f;
			pack.buildStages[3].filterOpenness = 0.56f;
			pack.buildStages[3].filterBias = 0.02f;

			// Stage 4: Hypnotic lead teases enter over driving warehouse groove
			pack.buildStages[4].drums = pack.drumPool[1];
			pack.buildStages[4].usePoolDrums = true;
			pack.buildStages[4].usePoolBass = true;
			pack.buildStages[4].enableBass = true;
			pack.buildStages[4].enableChords = true;
			pack.buildStages[4].enableLead = true;
			pack.buildStages[4].drumsGain = 0.96f;
			pack.buildStages[4].bassGain = 0.90f;
			pack.buildStages[4].chordGain = 0.78f;
			pack.buildStages[4].leadGain = 0.52f;
			pack.buildStages[4].filterOpenness = 0.72f;
			pack.buildStages[4].filterBias = 0.10f;

			// Stage 5: Rising rhythmic intensity + tension chord/arp pre-drop surge
			pack.buildStages[5].drums = MakeKit5(
				ParseDrumTrack(kKick,      "X... X... X... X.X.", 127u, 122u, 108u),
				ParseDrumTrack(kSnare,     ".... X... ..x. xxxx", 122u, 104u, 88u),
				ParseDrumTrack(kClap,      ".... X... .... X.XX", 118u, 108u, 92u),
				ParseDrumTrack(kClosedHat, "xXxX xXxX xXxX XXXX", 104u, 78u, 62u),
				ParseDrumTrack(kOpenHat,   "..X. ..X. ..X. ..X.", 100u, 92u, 72u)
			);
			pack.buildStages[5].usePoolBass = true;
			pack.buildStages[5].enableBass = true;
			pack.buildStages[5].enableChords = true;
			pack.buildStages[5].enableLead = true;
			pack.buildStages[5].enableArp = true;
			pack.buildStages[5].drumsGain = 1.0f;
			pack.buildStages[5].bassGain = 0.96f;
			pack.buildStages[5].chordGain = 0.88f;
			pack.buildStages[5].leadGain = 0.74f;
			pack.buildStages[5].filterOpenness = 0.88f;
			pack.buildStages[5].filterBias = 0.18f;
		}

		FB_NOINLINE void InitMelodicHousePack(GenrePack& pack) noexcept {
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
			pack.drumPool[6] = MakeKit5(
				ParseDrumTrack(kKick,      "X... X... X... X.g.", 125u, 118u, 64u),
				ParseDrumTrack(kClap,      ".... X... .... X..g", 114u, 104u, 52u),
				ParseDrumTrack(kClosedHat, "gXgX gXgX gXgX gXgX", 88u, 62u, 44u),
				ParseDrumTrack(kOpenHat,   "..X. .... ..X. ..X.", 92u, 84u, 60u),
				ParseDrumTrack(kRimshot,   "...x ..g. ...x ..X.", 82u, 70u, 54u)
			);
			pack.drumPool[7] = MakeKit4(
				ParseDrumTrack(kKick,      "X... X..g X... X...", 125u, 118u, 60u),
				ParseDrumTrack(kSnare,     ".... X... .... X.g.", 110u, 102u, 54u),
				ParseDrumTrack(kRide,      "x.X. x.X. x.X. x.X.", 94u, 76u, 58u),
				ParseDrumTrack(kClosedHat, "gx.g gx.g gx.g gx.x", 82u, 58u, 42u)
			);
			pack.drumPool[8] = MakeKit5(
				ParseDrumTrack(kKick,      "X... X... X.g. X...", 125u, 118u, 62u),
				ParseDrumTrack(kClap,      ".... X..g .... X...", 114u, 106u, 50u),
				ParseDrumTrack(kClosedHat, "xxXx xxXx xxXx xxXX", 92u, 60u, 46u),
				ParseDrumTrack(kOpenHat,   "..X. ..X. ..X. ..X.", 94u, 86u, 64u),
				ParseDrumTrack(kCrash,     "X... .... .... ....", 104u, 90u, 64u)
			);
			pack.drumPool[9] = MutateDrumSyncopation(pack.drumPool[2], 3u, true, true);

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
			{
				const std::array<int8_t, 6> h6 = { 0, 0, 2, 4, 5, 4 };
				pack.bassPool[6] = ParseMelodicPattern("X-x. ..x. X-^. x.x.", h6.data(), h6.size(), 104u);
				const std::array<int8_t, 5> h7 = { 0, 2, 4, 6, 4 };
				pack.bassPool[7] = ParseMelodicPattern("X..x ..X- ..x. x.X.", h7.data(), h7.size(), 106u);
				pack.bassPool[8] = MutateOctaveLeap(pack.bassPool[1], 3u, 1);
				pack.bassPool[9] = MutateDensity(pack.bassPool[3], false);
			}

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
			pack.leadPool[6] = MutateOctaveLeap(pack.leadPool[0], 2u, 1);
			pack.leadPool[7] = MutateCallAndResponseInversion(pack.leadPool[2]);
			pack.leadPool[8] = MutateDensity(pack.leadPool[3], true);
			pack.leadPool[9] = MutateSyncopationShift(pack.leadPool[4], 2);

			// 10 Progressions
			pack.progPool[0] = MakeProg({ 0, 5, 2, 6, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[1] = MakeProg({ 0, 3, 5, 4, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[2] = MakeProg({ 0, 5, 6, 0, 0, 0, 0, 0 }, 3, 2);
			pack.progPool[3] = MakeProg({ 5, 2, 6, 0, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[4] = MakeProg({ 0, 2, 5, 4, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[5] = MakeProg({ 3, 5, 0, 6, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[6] = MakeProg({ 5, 3, 0, 4, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[7] = MakeProg({ 0, 4, 5, 2, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[8] = MakeProg({ 2, 6, 0, 5, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[9] = MakeProg({ 0, 6, 3, 0, 0, 0, 0, 0 }, 3, 2);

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

			// Break 3: Dedicated Unison Staccato Break
			pack.signatureBreaks[3].name = "UNISON STAB";
			pack.signatureBreaks[3].stopTimeHits = true;
			pack.signatureBreaks[3].unisonStaccato = true;
			pack.signatureBreaks[3].filterSweepStart = 0.65f;
			pack.signatureBreaks[3].filterSweepEnd = 1.0f;
			pack.signatureBreaks[3].drums = MakeKit4(
				ParseDrumTrack(kKick,  "X..X ..X. X..X .... | X..X ..X. X.X. X...", 126u, 118u, 100u),
				ParseDrumTrack(kClap,  "X..X ..X. X..X .... | X..X ..X. X.X. X...", 120u, 112u, 96u),
				ParseDrumTrack(kSnare, ".... .... X..X .... | ..X. ..X. X.X. X...", 118u, 110u, 92u),
				ParseDrumTrack(kCrash, "X... .... X... .... | X... .... X... X...", 116u, 108u, 92u)
			);
			{
				const std::array<int8_t, 12> hUDegs = { 0, 0, 2, 4, 0, 5, 4, 2, 0, 5, 4, 0 };
				pack.signatureBreaks[3].riff = ParseMelodicPattern(
					"X..X ..X. X..X .... | X..X ..X. X.X. X...",
					hUDegs.data(), hUDegs.size(), 120u);
			}
			pack.signatureBreaks[3].lead.length = 32u;

			// 6 Progressive Build Stages (MelodicHouse: warm sub pulse -> clap/hats -> pads -> progressive groove -> lead -> pre-drop)
			// Stage 0: Soft kick + gentle warm sub pulse
			pack.buildStages[0].drums = MakeKit1(
				ParseDrumTrack(kKick, "X... X... X... X...", 116u, 110u, 88u)
			);
			{
				const std::array<int8_t, 2> d0 = { 0, 4 };
				pack.buildStages[0].bass = ParseMelodicPattern("x--- .... x--- ....", d0.data(), d0.size(), 84u);
			}
			pack.buildStages[0].enableBass = true;
			pack.buildStages[0].drumsGain = 0.60f;
			pack.buildStages[0].bassGain = 0.36f;
			pack.buildStages[0].filterOpenness = 0.16f;
			pack.buildStages[0].filterBias = -0.26f;

			// Stage 1: Crisp clap + light rim/hats
			pack.buildStages[1].drums = MakeKit3(
				ParseDrumTrack(kKick,      "X... X... X... X...", 120u, 114u, 92u),
				ParseDrumTrack(kClap,      ".... X... .... X...", 100u, 92u, 70u),
				ParseDrumTrack(kClosedHat, "..x. ..x. ..x. ..x.", 72u, 56u, 42u)
			);
			{
				const std::array<int8_t, 4> d1 = { 0, 0, 4, 0 };
				pack.buildStages[1].bass = ParseMelodicPattern("x... ..x. x... ..x.", d1.data(), d1.size(), 92u);
			}
			pack.buildStages[1].enableBass = true;
			pack.buildStages[1].drumsGain = 0.72f;
			pack.buildStages[1].bassGain = 0.50f;
			pack.buildStages[1].filterOpenness = 0.28f;
			pack.buildStages[1].filterBias = -0.16f;

			// Stage 2: Rolling 16th hats + open hats + warm chord pad swell
			pack.buildStages[2].drums = MakeKit4(
				ParseDrumTrack(kKick,      "X... X... X... X...", 122u, 116u, 94u),
				ParseDrumTrack(kClap,      ".... X... .... X...", 106u, 98u, 76u),
				ParseDrumTrack(kClosedHat, "gXgX gXgX gXgX gXgX", 84u, 60u, 46u),
				ParseDrumTrack(kOpenHat,   "..X. ..X. ..X. ..X.", 88u, 78u, 60u)
			);
			{
				const std::array<int8_t, 5> d2 = { 0, 0, 4, 2, 0 };
				pack.buildStages[2].bass = ParseMelodicPattern("X-.. ..x. X-.. ..x.", d2.data(), d2.size(), 98u);
			}
			pack.buildStages[2].enableBass = true;
			pack.buildStages[2].enableChords = true;
			pack.buildStages[2].drumsGain = 0.84f;
			pack.buildStages[2].bassGain = 0.66f;
			pack.buildStages[2].chordGain = 0.50f;
			pack.buildStages[2].filterOpenness = 0.42f;
			pack.buildStages[2].filterBias = -0.06f;

			// Stage 3: Pool drums + melodic bassline + lush strings
			pack.buildStages[3].drums = pack.drumPool[1];
			pack.buildStages[3].usePoolDrums = true;
			pack.buildStages[3].usePoolBass = true;
			pack.buildStages[3].enableBass = true;
			pack.buildStages[3].enableChords = true;
			pack.buildStages[3].drumsGain = 0.90f;
			pack.buildStages[3].bassGain = 0.80f;
			pack.buildStages[3].chordGain = 0.70f;
			pack.buildStages[3].orchestraGain = 0.48f;
			pack.buildStages[3].filterOpenness = 0.56f;
			pack.buildStages[3].filterBias = 0.02f;

			// Stage 4: Soaring melodic lead enters
			pack.buildStages[4].drums = pack.drumPool[1];
			pack.buildStages[4].usePoolDrums = true;
			pack.buildStages[4].usePoolBass = true;
			pack.buildStages[4].enableBass = true;
			pack.buildStages[4].enableChords = true;
			pack.buildStages[4].enableLead = true;
			pack.buildStages[4].drumsGain = 0.95f;
			pack.buildStages[4].bassGain = 0.90f;
			pack.buildStages[4].chordGain = 0.82f;
			pack.buildStages[4].leadGain = 0.56f;
			pack.buildStages[4].orchestraGain = 0.66f;
			pack.buildStages[4].filterOpenness = 0.70f;
			pack.buildStages[4].filterBias = 0.08f;

			// Stage 5: Pre-drop euphoric build + arp surge
			pack.buildStages[5].drums = MakeKit5(
				ParseDrumTrack(kKick,      "X... X... X... X.X.", 126u, 120u, 102u),
				ParseDrumTrack(kClap,      ".... X... ..x. X.XX", 118u, 104u, 86u),
				ParseDrumTrack(kSnare,     ".... .... .... xxxx", 118u, 100u, 88u),
				ParseDrumTrack(kClosedHat, "xXxX xXxX xXxX XXXX", 96u, 70u, 54u),
				ParseDrumTrack(kOpenHat,   "..X. ..X. ..X. ..X.", 98u, 88u, 68u)
			);
			pack.buildStages[5].usePoolBass = true;
			pack.buildStages[5].enableBass = true;
			pack.buildStages[5].enableChords = true;
			pack.buildStages[5].enableLead = true;
			pack.buildStages[5].enableArp = true;
			pack.buildStages[5].drumsGain = 1.0f;
			pack.buildStages[5].bassGain = 0.96f;
			pack.buildStages[5].chordGain = 0.92f;
			pack.buildStages[5].leadGain = 0.78f;
			pack.buildStages[5].orchestraGain = 0.78f;
			pack.buildStages[5].filterOpenness = 0.86f;
			pack.buildStages[5].filterBias = 0.16f;
		}

		FB_NOINLINE void InitDubstepPack(GenrePack& pack) noexcept {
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
			pack.drumPool[6] = MakeKit4(
				ParseDrumTrack(kKick,      "X... ..X. .... X...", 127u, 114u, 96u),
				ParseDrumTrack(kSnare,     ".... .... X... ..g.", 127u, 116u, 70u),
				ParseDrumTrack(kClosedHat, "x.x. x.x. x.x. x.XX", 96u, 74u, 54u),
				ParseDrumTrack(kRide,      "X... X... X... X...", 92u, 80u, 64u)
			);
			pack.drumPool[7] = MakeKit5(
				ParseDrumTrack(kKick,      "X..X .... ..X. ....", 127u, 118u, 98u),
				ParseDrumTrack(kSnare,     ".... .... X... .g.X", 127u, 112u, 74u),
				ParseDrumTrack(kClosedHat, "xgx. xgx. xgx. xgxx", 94u, 72u, 56u),
				ParseDrumTrack(kOpenHat,   ".... ..X. .... ..X.", 98u, 86u, 68u),
				ParseDrumTrack(kChina,     "X... .... .... ....", 112u, 96u, 72u)
			);
			pack.drumPool[8] = MakeKit4(
				ParseDrumTrack(kKick,      "X... .... .X.. ..X.", 127u, 116u, 96u),
				ParseDrumTrack(kSnare,     ".... .... X..g ..g.", 127u, 112u, 68u),
				ParseDrumTrack(kClosedHat, "x.X. x.X. x.X. x.X.", 96u, 72u, 54u),
				ParseDrumTrack(kRimshot,   "...x ..x. .... .x..", 90u, 78u, 60u)
			);
			pack.drumPool[9] = MakeKit5(
				ParseDrumTrack(kKick,      "X.X. .... ..X. ....", 127u, 118u, 98u),
				ParseDrumTrack(kSnare,     ".... .... X... .x.x", 127u, 96u, 66u),
				ParseDrumTrack(kClap,      ".... .... X... ....", 116u, 102u, 72u),
				ParseDrumTrack(kOpenHat,   ".... ..X. .... ....", 102u, 90u, 70u),
				ParseDrumTrack(kCrash,     "X... .... .... ....", 116u, 100u, 76u)
			);

			// 10 Space-vs-Violence Wobble & Clean Sub Bass Patterns
			pack.bassPool[0] = MakeMelodic16({
				MakeStep(0, 0, 122, 3, true, false, WobbleRate::Quarter), Rest(), Rest(), Rest(),
				MakeStep(0, 0, 118, 2, true, false, WobbleRate::Eighth), Rest(), Rest(), Rest(),
				MakeStep(1, 0, 122, 3, true, false, WobbleRate::EighthTriplet), Rest(), Rest(), Rest(),
				MakeStep(0, 0, 124, 2, true, false, WobbleRate::Sixteenth), Rest(), MakeStep(4, 0, 116, 1, true, false, WobbleRate::None), Rest()
			});
			pack.bassPool[1] = MakeMelodic16({
				MakeStep(0, 0, 122, 2, true, false, WobbleRate::Eighth), Rest(), Rest(),
				MakeStep(1, 0, 118, 2, false, false, WobbleRate::EighthTriplet), Rest(), Rest(),
				MakeStep(0, 0, 120, 2, true, false, WobbleRate::Sixteenth), Rest(),
				MakeStep(0, 0, 122, 3, true, false, WobbleRate::Quarter), Rest(), Rest(), Rest(),
				MakeStep(4, 0, 120, 2, false, false, WobbleRate::EighthTriplet), Rest(),
				MakeStep(1, 0, 124, 1, true, false, WobbleRate::Sixteenth), Rest()
			});
			pack.bassPool[2] = MakeMelodic16({
				MakeStep(0, 0, 124, 3, true, false, WobbleRate::EighthTriplet), Rest(), Rest(), Rest(),
				MakeStep(1, 0, 120, 2, true, false, WobbleRate::Sixteenth), Rest(),
				MakeStep(0, 0, 116, 2, false, false, WobbleRate::None), Rest(),
				MakeStep(0, 0, 122, 3, true, false, WobbleRate::Eighth), Rest(), Rest(), Rest(),
				MakeStep(4, 0, 120, 2, true, false, WobbleRate::Sixteenth), Rest(),
				MakeStep(1, 0, 124, 1, true, false, WobbleRate::EighthTriplet), Rest()
			});
			pack.bassPool[3] = MakeMelodic16({
				MakeStep(0, 0, 124, 2, true, false, WobbleRate::Sixteenth), Rest(),
				MakeStep(1, 0, 120, 2, true, false, WobbleRate::EighthTriplet), Rest(),
				MakeStep(0, 0, 122, 3, true, false, WobbleRate::Eighth), Rest(), Rest(), Rest(),
				MakeStep(4, 0, 124, 2, true, false, WobbleRate::Sixteenth), Rest(), Rest(),
				MakeStep(1, 0, 122, 2, false, false, WobbleRate::EighthTriplet), Rest(), Rest(),
				MakeStep(6, 0, 120, 1, true, false, WobbleRate::None), Rest()
			});
			pack.bassPool[4] = MakeMelodic16({
				MakeStep(0, 0, 124, 3, true, false, WobbleRate::Sixteenth), Rest(), Rest(), Rest(),
				MakeStep(0, 0, 118, 2, false, false, WobbleRate::None), Rest(),
				MakeStep(1, 0, 122, 2, true, false, WobbleRate::Eighth), Rest(),
				MakeStep(3, 0, 120, 3, true, false, WobbleRate::EighthTriplet), Rest(), Rest(), Rest(),
				MakeStep(1, 0, 124, 2, true, false, WobbleRate::Sixteenth), Rest(), Rest(), Rest()
			});
			pack.bassPool[5] = MakeMelodic16({
				MakeStep(0, 0, 124, 4, true, false, WobbleRate::Eighth), Rest(), Rest(), Rest(), Rest(), Rest(),
				MakeStep(1, 0, 122, 2, true, false, WobbleRate::Sixteenth), Rest(),
				MakeStep(0, 0, 122, 3, true, false, WobbleRate::EighthTriplet), Rest(), Rest(), Rest(),
				MakeStep(4, 0, 120, 2, false, false, WobbleRate::None), Rest(),
				MakeStep(1, 0, 124, 1, true, false, WobbleRate::Sixteenth), Rest()
			});
			{
				const std::array<int8_t, 5> w6 = { 0, 1, 0, 4, 1 };
				pack.bassPool[6] = ParseMelodicPattern("X-.. X.X. ..X- .x..", w6.data(), w6.size(), 120u, false, WobbleRate::EighthTriplet);
				const std::array<int8_t, 6> w7 = { 0, 0, 1, 3, 1, 0 };
				pack.bassPool[7] = ParseMelodicPattern("X.x. ..X- X.X. ....", w7.data(), w7.size(), 122u, false, WobbleRate::Sixteenth);
				pack.bassPool[8] = MutateCallAndResponseInversion(pack.bassPool[0]);
				pack.bassPool[9] = MutateSyncopationShift(pack.bassPool[4], 2);
			}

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
			pack.leadPool[6] = MutateOctaveLeap(pack.leadPool[0], 2u, 1);
			pack.leadPool[7] = MutateCallAndResponseInversion(pack.leadPool[1]);
			pack.leadPool[8] = MutateDensity(pack.leadPool[2], true);
			pack.leadPool[9] = MutateSyncopationShift(pack.leadPool[4], 2);

			// 10 Progressions
			pack.progPool[0] = MakeProg({ 0, 5, 1, 0, 0, 0, 0, 0 }, 3, 2);
			pack.progPool[1] = MakeProg({ 0, 1, 5, 6, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[2] = MakeProg({ 0, 6, 1, 0, 0, 0, 0, 0 }, 3, 2);
			pack.progPool[3] = MakeProg({ 0, 3, 5, 1, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[4] = MakeProg({ 0, 1, 3, 6, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[5] = MakeProg({ 0, 5, 6, 1, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[6] = MakeProg({ 0, 1, 4, 5, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[7] = MakeProg({ 0, 6, 5, 1, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[8] = MakeProg({ 0, 4, 1, 0, 0, 0, 0, 0 }, 3, 2);
			pack.progPool[9] = MakeProg({ 0, 3, 1, 6, 0, 0, 0, 0 }, 4, 2);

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

			// Break 3: Dedicated Unison Staccato Break (zero melody, violent sub/growl + kick/snare staccato hits)
			pack.signatureBreaks[3].name = "SUB UNISON SLAM";
			pack.signatureBreaks[3].stopTimeHits = true;
			pack.signatureBreaks[3].unisonStaccato = true;
			pack.signatureBreaks[3].filterSweepStart = 0.72f;
			pack.signatureBreaks[3].filterSweepEnd = 1.0f;
			pack.signatureBreaks[3].drums = MakeKit4(
				ParseDrumTrack(kKick,  "X..X .... X.X. .... | X..X .... X.X. X...", 127u, 124u, 110u),
				ParseDrumTrack(kSnare, ".... ..X. .... X... | .... ..X. X.X. X...", 127u, 122u, 104u),
				ParseDrumTrack(kClap,  ".... ..X. .... X... | .... ..X. .... X...", 118u, 110u, 96u),
				ParseDrumTrack(kCrash, "X... .... X... .... | X... .... X... X...", 124u, 116u, 100u)
			);
			{
				const std::array<int8_t, 12> dUDegs = { 0, 1, 0, 4, 0, 1, 0, 4, 1, 6, 1, 0 };
				pack.signatureBreaks[3].riff = ParseMelodicPattern(
					"X..X ..X. X.X. X... | X..X ..X. X.X. X...",
					dUDegs.data(), dUDegs.size(), 127u, false, WobbleRate::Sixteenth);
			}
			pack.signatureBreaks[3].lead.length = 32u;

			// 6 Progressive Build Stages (Dubstep: eerie pad/clean sub -> half-time pulse -> hats/tease -> wobble tease -> snare accel -> stop-pocket drop)
			// Stage 0: Eerie dark pad + sparse half-time snare echo & deep clean sub pulse
			pack.buildStages[0].drums = MakeKit2(
				ParseDrumTrack(kSnare,     ".... .... X... ....", 92u, 84u, 62u),
				ParseDrumTrack(kClosedHat, "g... .... .... ..g.", 58u, 48u, 40u)
			);
			{
				const std::array<int8_t, 2> d0 = { 0, 1 };
				pack.buildStages[0].bass = ParseMelodicPattern("x--- .... .... ....", d0.data(), d0.size(), 86u, false, WobbleRate::None);
			}
			pack.buildStages[0].enableBass = true;
			pack.buildStages[0].enableChords = true;
			pack.buildStages[0].cleanSubOnly = true;
			pack.buildStages[0].drumsGain = 0.50f;
			pack.buildStages[0].bassGain = 0.42f;
			pack.buildStages[0].chordGain = 0.48f;
			pack.buildStages[0].filterOpenness = 0.14f;
			pack.buildStages[0].filterBias = -0.26f;

			// Stage 1: Half-time kick + ghost hats + deep clean sub
			pack.buildStages[1].drums = MakeKit3(
				ParseDrumTrack(kKick,      "X... .... ..x. ....", 114u, 98u, 82u),
				ParseDrumTrack(kSnare,     ".... .... X... ....", 106u, 96u, 68u),
				ParseDrumTrack(kClosedHat, "x.g. x.g. x.g. x.g.", 76u, 58u, 44u)
			);
			{
				const std::array<int8_t, 3> d1 = { 0, 1, 0 };
				pack.buildStages[1].bass = ParseMelodicPattern("X--- .... x-.. ....", d1.data(), d1.size(), 96u, false, WobbleRate::None);
			}
			pack.buildStages[1].enableBass = true;
			pack.buildStages[1].enableChords = true;
			pack.buildStages[1].cleanSubOnly = true;
			pack.buildStages[1].drumsGain = 0.66f;
			pack.buildStages[1].bassGain = 0.56f;
			pack.buildStages[1].chordGain = 0.58f;
			pack.buildStages[1].filterOpenness = 0.26f;
			pack.buildStages[1].filterBias = -0.16f;

			// Stage 2: Syncopated rimshot/hats + eerie lead tease
			pack.buildStages[2].drums = MakeKit4(
				ParseDrumTrack(kKick,      "X... .... ..x. ....", 118u, 102u, 86u),
				ParseDrumTrack(kSnare,     ".... .... X... ..g.", 114u, 104u, 68u),
				ParseDrumTrack(kClosedHat, "x.g. x.g. x.g. x.gg", 84u, 64u, 48u),
				ParseDrumTrack(kRimshot,   "...g .... .... .g..", 78u, 68u, 56u)
			);
			{
				const std::array<int8_t, 4> d2 = { 0, 1, 0, 4 };
				pack.buildStages[2].bass = ParseMelodicPattern("X--- .... x-.. ..x.", d2.data(), d2.size(), 104u, false, WobbleRate::None);
			}
			pack.buildStages[2].enableBass = true;
			pack.buildStages[2].enableChords = true;
			pack.buildStages[2].enableLead = true;
			pack.buildStages[2].cleanSubOnly = true;
			pack.buildStages[2].drumsGain = 0.78f;
			pack.buildStages[2].bassGain = 0.70f;
			pack.buildStages[2].chordGain = 0.64f;
			pack.buildStages[2].leadGain = 0.26f;
			pack.buildStages[2].filterOpenness = 0.38f;
			pack.buildStages[2].filterBias = -0.08f;

			// Stage 3: Triplet wobble teases enter
			pack.buildStages[3].drums = MakeKit4(
				ParseDrumTrack(kKick,      "X... ..x. .... ..x.", 122u, 108u, 90u),
				ParseDrumTrack(kSnare,     ".... .... X... x...", 120u, 104u, 78u),
				ParseDrumTrack(kClosedHat, "x.X. x.X. x.X. x.XX", 90u, 68u, 52u),
				ParseDrumTrack(kOpenHat,   ".... ..X. .... ....", 94u, 84u, 66u)
			);
			{
				const std::array<int8_t, 4> d3 = { 0, 1, 4, 1 };
				pack.buildStages[3].bass = ParseMelodicPattern("X-.. .... X-.. .x..", d3.data(), d3.size(), 114u, false, WobbleRate::EighthTriplet);
			}
			pack.buildStages[3].enableBass = true;
			pack.buildStages[3].enableChords = true;
			pack.buildStages[3].enableLead = true;
			pack.buildStages[3].cleanSubOnly = false;
			pack.buildStages[3].drumsGain = 0.88f;
			pack.buildStages[3].bassGain = 0.82f;
			pack.buildStages[3].chordGain = 0.70f;
			pack.buildStages[3].leadGain = 0.42f;
			pack.buildStages[3].filterOpenness = 0.54f;
			pack.buildStages[3].filterBias = 0.02f;

			// Stage 4: Accelerating snare + 16th wobble teases
			pack.buildStages[4].drums = MakeKit4(
				ParseDrumTrack(kKick,      "X... ..x. .... ..x.", 125u, 112u, 94u),
				ParseDrumTrack(kSnare,     ".... .... X... x.x.", 124u, 108u, 82u),
				ParseDrumTrack(kClosedHat, "x.X. x.X. x.X. XXXX", 96u, 74u, 58u),
				ParseDrumTrack(kOpenHat,   ".... ..X. .... ..X.", 98u, 88u, 68u)
			);
			pack.buildStages[4].usePoolBass = true;
			pack.buildStages[4].enableBass = true;
			pack.buildStages[4].enableChords = true;
			pack.buildStages[4].enableLead = true;
			pack.buildStages[4].cleanSubOnly = false;
			pack.buildStages[4].drumsGain = 0.95f;
			pack.buildStages[4].bassGain = 0.90f;
			pack.buildStages[4].chordGain = 0.76f;
			pack.buildStages[4].leadGain = 0.54f;
			pack.buildStages[4].filterOpenness = 0.68f;
			pack.buildStages[4].filterBias = 0.08f;

			// Stage 5: Crisp riser into brief dead-silence pocket before brutal FM growl drop
			pack.buildStages[5].drums = MakeKit4(
				ParseDrumTrack(kKick,      "X... ..X. .... ....", 127u, 118u, 96u),
				ParseDrumTrack(kSnare,     ".... .... X.xx XX..", 126u, 110u, 94u),
				ParseDrumTrack(kClosedHat, "xXxX xXxX xxxx ....", 98u, 76u, 60u),
				ParseDrumTrack(kCrash,     "X... .... .... ....", 118u, 102u, 78u)
			);
			{
				const std::array<int8_t, 4> d5 = { 0, 1, 4, 1 };
				pack.buildStages[5].bass = ParseMelodicPattern("X-.. X-.. X.X. ....", d5.data(), d5.size(), 124u, false, WobbleRate::Sixteenth);
			}
			pack.buildStages[5].enableBass = true;
			pack.buildStages[5].enableChords = true;
			pack.buildStages[5].enableLead = true;
			pack.buildStages[5].enableArp = true;
			pack.buildStages[5].cleanSubOnly = false;
			pack.buildStages[5].stopTimeEndPocket = true;
			pack.buildStages[5].drumsGain = 1.0f;
			pack.buildStages[5].bassGain = 0.96f;
			pack.buildStages[5].chordGain = 0.80f;
			pack.buildStages[5].leadGain = 0.64f;
			pack.buildStages[5].filterOpenness = 0.84f;
			pack.buildStages[5].filterBias = 0.14f;
		}

		FB_NOINLINE void InitGrooveMetalPack(GenrePack& pack) noexcept {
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
			pack.drumPool[6] = MakeKit4(
				ParseDrumTrack(kKick,  "X.xX ..x. X.x. Xx.x", 127u, 116u, 108u),
				ParseDrumTrack(kSnare, ".... X... .... X.g.", 127u, 118u, 72u),
				ParseDrumTrack(kRide,  "X.x. X.x. X.x. X.X.", 98u, 86u, 70u),
				ParseDrumTrack(kChina, "X... .... X... ....", 118u, 110u, 86u)
			);
			pack.drumPool[7] = MakeKit5(
				ParseDrumTrack(kKick,    "XxXx ..x. XxXx x.x.", 127u, 116u, 110u),
				ParseDrumTrack(kSnare,   ".... X..g .... X..x", 127u, 112u, 70u),
				ParseDrumTrack(kCrash,   "X... .... X... ....", 120u, 112u, 88u),
				ParseDrumTrack(kRide,    "..x. ..x. ..x. ..x.", 94u, 84u, 72u),
				ParseDrumTrack(kOpenHat, ".... .... .... ..X.", 98u, 88u, 72u)
			);
			pack.drumPool[8] = MakeKit4(
				ParseDrumTrack(kKick,  "X..X .x.. X.X. ..Xx", 127u, 118u, 110u),
				ParseDrumTrack(kSnare, ".... X... ..X. X...", 127u, 120u, 76u),
				ParseDrumTrack(kCrash, "X... ..X. ..X. ....", 120u, 114u, 88u),
				ParseDrumTrack(kRide,  "x.x. x.x. .... x.x.", 96u, 86u, 72u)
			);
			pack.drumPool[9] = MakeKit4(
				ParseDrumTrack(kKick,      "XxX. XxX. XxX. XxXx", 127u, 116u, 112u),
				ParseDrumTrack(kSnare,     ".... X... .... X...", 127u, 120u, 80u),
				ParseDrumTrack(kChina,     "X... .... X... ....", 122u, 114u, 90u),
				ParseDrumTrack(kClosedHat, "..x. ..x. ..x. ..x.", 90u, 82u, 68u)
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
			{
				const std::array<int8_t, 8> m6 = { 0, 0, 1, 0, 3, 4, 0, 1 };
				pack.bassPool[6] = ParseMelodicPattern("Xmmo .mXo Xmo. mmo.", m6.data(), m6.size(), 120u, true);
				const std::array<int8_t, 8> m7 = { 0, 0, 0, 4, 3, 1, 0, 6 };
				pack.bassPool[7] = ParseMelodicPattern("XmmX -m.o Xm.o X-..", m7.data(), m7.size(), 122u, true);
				pack.bassPool[8] = MutateSyncopationShift(pack.bassPool[0], 2);
				pack.bassPool[9] = MutateDensity(pack.bassPool[4], false);
			}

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
			pack.leadPool[6] = MutateOctaveLeap(pack.leadPool[0], 2u, 1);
			pack.leadPool[7] = MutateCallAndResponseInversion(pack.leadPool[1]);
			pack.leadPool[8] = MutateDensity(pack.leadPool[2], true);
			pack.leadPool[9] = MutateSyncopationShift(pack.leadPool[3], 2);

			// 10 Progressions
			pack.progPool[0] = MakeProg({ 0, 1, 6, 0, 0, 0, 0, 0 }, 3, 2);
			pack.progPool[1] = MakeProg({ 0, 5, 1, 6, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[2] = MakeProg({ 0, 3, 1, 0, 0, 0, 0, 0 }, 3, 2);
			pack.progPool[3] = MakeProg({ 0, 6, 3, 1, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[4] = MakeProg({ 0, 1, 5, 3, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[5] = MakeProg({ 0, 4, 1, 6, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[6] = MakeProg({ 0, 3, 4, 1, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[7] = MakeProg({ 0, 1, 3, 6, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[8] = MakeProg({ 0, 6, 5, 1, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[9] = MakeProg({ 0, 5, 3, 0, 0, 0, 0, 0 }, 3, 2);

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

			// BreakdownDrop: Crushing half-time syncopated palm-muted chug breakdown + deliberate dead-space + pinch-harmonic punctuation
			{
				SectionArrangement& s = pack.sections[static_cast<size_t>(SongSection::BreakdownDrop)];
				s.drums = MakeKit5(
					ParseDrumTrack(kKick,    "Xmm. Xmm. ..X. ..X. | Xm.. Xm.X ..X. ....", 127u, 122u, 114u),
					ParseDrumTrack(kSnare,   ".... .... X... .... | .... .... X... .xXX", 127u, 118u, 102u),
					ParseDrumTrack(kChina,   "X..X ..X. X... .... | X..X ..X. X... ....", 124u, 116u, 100u),
					ParseDrumTrack(kCrash,   "X... .... .... .... | X... .... X... ....", 122u, 114u, 98u),
					ParseDrumTrack(kLowTom,  ".... .... .... .... | .... .... .... X.x.", 120u, 112u, 96u)
				);
				{
					const std::array<int8_t, 15> bdChug = { 0, 0, 0, 0, 0, 1, 0, 1, 0, 0, 0, 0, 3, 1, 0 };
					s.bass = ParseMelodicPattern("Xmm. Xmm. X.o. ..o. | Xm.. Xm.X ..o. ....", bdChug.data(), bdChug.size(), 124u, true);
				}
				s.lead = MakeMelodic32Bars(
					{ Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(),
					  Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), MakeStep(1, 1, 126, 2, true), Rest() },
					{ Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(),
					  Rest(), Rest(), MakeStep(4, 1, 124, 2, true), Rest(), Rest(), Rest(), MakeStep(1, 1, 127, 2, true), Rest() }
				);
				s.progression = MakeProg({ 0, 1, 0, 6, 0, 0, 0, 0 }, 4, 2);
				s.halfTimeFeel = true;
				s.drumFillMode = 2;
				s.filterOpenness = 0.96f;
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

			// 3 Breakdowns (crushing half-time chugs + china/snare slams + pocket fills + sparse pinch-harmonic accents)
			pack.breakdowns[0].tension = pack.sections[static_cast<size_t>(SongSection::BreakdownTension)];
			pack.breakdowns[0].drop = pack.sections[static_cast<size_t>(SongSection::BreakdownDrop)];
			pack.breakdowns[0].doubleBassDrop = false;

			pack.breakdowns[1].tension = pack.breakdowns[0].tension;
			pack.breakdowns[1].tension.drums = MakeKit3(
				MakeDrumTrack16(kKick,  { 126, 0, 0, 0, 0, 0, 122, 0, 0, 0, 124, 0, 0, 0, 0, 0 }),
				MakeDrumTrack16(kSnare, { 0, 0, 0, 0, 0, 0, 0, 0, 126, 0, 0, 0, 0, 0, 104, 116 }),
				MakeDrumTrack16(kCrash, { 120, 0, 0, 0, 0, 0, 114, 0, 0, 0, 116, 0, 0, 0, 0, 0 })
			);
			pack.breakdowns[1].tension.lead = pack.leadPool[3];
			pack.breakdowns[1].tension.filterOpenness = 0.56f;
			pack.breakdowns[1].drop = pack.breakdowns[0].drop;
			pack.breakdowns[1].drop.drums = MakeKit5(
				ParseDrumTrack(kKick,    "X..X ..X. X... ..X. | Xmm. ..X. X..X ....", 127u, 122u, 114u),
				ParseDrumTrack(kSnare,   ".... .... X... .... | .... .... X... .XX.", 127u, 120u, 104u),
				ParseDrumTrack(kChina,   "X..X ..X. X... .... | X... ..X. X..X ....", 124u, 116u, 100u),
				ParseDrumTrack(kCrash,   "X... .... .... .... | X... .... .... ....", 122u, 114u, 98u),
				ParseDrumTrack(kMidTom,  ".... .... .... .... | .... .... .... X..x", 118u, 110u, 96u)
			);
			{
				const std::array<int8_t, 13> bdChug1 = { 0, 0, 1, 0, 0, 3, 0, 0, 1, 0, 4, 3, 1 };
				pack.breakdowns[1].drop.bass = ParseMelodicPattern("X..X ..X. X... ..o. | Xmm. ..X. X..o ....", bdChug1.data(), bdChug1.size(), 125u, true);
			}
			pack.breakdowns[1].drop.lead = MakeMelodic32Bars(
				{ Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(),
				  Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), MakeStep(3, 1, 126, 2, true), Rest() },
				{ Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(),
				  Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), MakeStep(1, 1, 127, 2, true), Rest() }
			);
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
			pack.breakdowns[2].drop.drums = MakeKit5(
				ParseDrumTrack(kKick,    "Xmm. ..X. ..X. Xm.. | Xmm. X..X .... .XX.", 127u, 122u, 114u),
				ParseDrumTrack(kSnare,   ".... .... X... .... | .... .... X... x...", 127u, 120u, 106u),
				ParseDrumTrack(kChina,   "X... ..X. .... X... | X... X..X .... ....", 124u, 118u, 102u),
				ParseDrumTrack(kCrash,   "X... .... X... .... | X... .... X... ....", 122u, 114u, 98u),
				ParseDrumTrack(kHighTom, ".... .... .... .... | .... .... .... ..Xx", 118u, 112u, 98u)
			);
			{
				const std::array<int8_t, 14> bdChug2 = { 0, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0, 4, 3, 1 };
				pack.breakdowns[2].drop.bass = ParseMelodicPattern("Xmm. ..o. ..X. Xm.. | Xmm. X..o .... ....", bdChug2.data(), bdChug2.size(), 125u, true);
			}
			pack.breakdowns[2].drop.lead = MakeMelodic32Bars(
				{ Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), MakeStep(4, 1, 124, 2, true), Rest(),
				  Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), MakeStep(1, 1, 126, 2, true), Rest() },
				{ Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(),
				  Rest(), Rest(), Rest(), Rest(), MakeStep(6, 0, 124, 1, true), Rest(), MakeStep(1, 1, 127, 2, true), Rest() }
			);
			pack.breakdowns[2].drop.progression = pack.progPool[3];
			pack.breakdowns[2].doubleBassDrop = false;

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

			// Break 3: Dedicated Unison Staccato Break (zero melody, razor-sharp unison guitar + bass + drum chug slams)
			pack.signatureBreaks[3].name = "UNISON CHUGS";
			pack.signatureBreaks[3].stopTimeHits = true;
			pack.signatureBreaks[3].unisonStaccato = true;
			pack.signatureBreaks[3].filterSweepStart = 0.80f;
			pack.signatureBreaks[3].filterSweepEnd = 1.0f;
			pack.signatureBreaks[3].drums = MakeKit4(
				ParseDrumTrack(kKick,  "X..X ..X. X..X ..X. | X.X. ..X. X.X. X...", 127u, 124u, 116u),
				ParseDrumTrack(kSnare, ".... .... X..X .... | ..X. ..X. X.X. X...", 127u, 122u, 110u),
				ParseDrumTrack(kChina, "X..X ..X. X..X ..X. | X.X. ..X. X.X. X...", 124u, 118u, 108u),
				ParseDrumTrack(kCrash, "X... .... X... .... | X... .... X... X...", 122u, 116u, 104u)
			);
			{
				const std::array<int8_t, 14> gUDegs = { 0, 0, 1, 0, 0, 3, 1, 0, 0, 4, 3, 1, 0, 1 };
				pack.signatureBreaks[3].riff = ParseMelodicPattern(
					"X..X ..X. X..X ..X. | X.X. ..X. X.X. X...",
					gUDegs.data(), gUDegs.size(), 126u, true);
			}
			pack.signatureBreaks[3].lead.length = 32u;

			// 6 Progressive Build Stages (GrooveMetal: sparse chugs -> doubled chugs -> metal bass -> pool groove -> lead -> double-bass surge)
			// Stage 0: Pounding drums + spaced palm-muted triplets separated by tense silence
			pack.buildStages[0].drums = MakeKit3(
				ParseDrumTrack(kKick,  "X.x. .... X.x. ....", 118u, 104u, 88u),
				ParseDrumTrack(kSnare, ".... X... .... X...", 110u, 100u, 76u),
				ParseDrumTrack(kCrash, "X... .... .... ....", 100u, 88u, 70u)
			);
			{
				const std::array<int8_t, 6> m0 = { 0, 0, 0, 1, 0, 0 };
				pack.buildStages[0].bass = ParseMelodicPattern("mmm. .... omm. ....", m0.data(), m0.size(), 104u, true);
			}
			pack.buildStages[0].enableBass = true;
			pack.buildStages[0].enableMetalBass = false;
			pack.buildStages[0].drumsGain = 0.64f;
			pack.buildStages[0].bassGain = 0.46f;
			pack.buildStages[0].filterOpenness = 0.36f;
			pack.buildStages[0].filterBias = -0.20f;

			// Stage 1: Tighter ride + doubled palm-muted chugs
			pack.buildStages[1].drums = MakeKit4(
				ParseDrumTrack(kKick,  "X.xx ..x. X.xx ..x.", 122u, 110u, 94u),
				ParseDrumTrack(kSnare, ".... X... .... X..g", 118u, 108u, 70u),
				ParseDrumTrack(kRide,  "x.x. x.x. x.x. x.x.", 84u, 72u, 60u),
				ParseDrumTrack(kCrash, "X... .... .... ....", 106u, 94u, 74u)
			);
			{
				const std::array<int8_t, 8> m1 = { 0, 0, 0, 1, 0, 0, 3, 1 };
				pack.buildStages[1].bass = ParseMelodicPattern("Xmm. mmX. Xmm. o.o.", m1.data(), m1.size(), 112u, true);
			}
			pack.buildStages[1].enableBass = true;
			pack.buildStages[1].enableMetalBass = false;
			pack.buildStages[1].drumsGain = 0.76f;
			pack.buildStages[1].bassGain = 0.62f;
			pack.buildStages[1].filterOpenness = 0.48f;
			pack.buildStages[1].filterBias = -0.12f;

			// Stage 2: Gritty Metal Bass Guitar locks in tightly underneath chugs
			pack.buildStages[2] = pack.buildStages[1];
			pack.buildStages[2].enableMetalBass = true;
			pack.buildStages[2].drumsGain = 0.85f;
			pack.buildStages[2].bassGain = 0.78f;
			pack.buildStages[2].filterOpenness = 0.60f;
			pack.buildStages[2].filterBias = -0.04f;

			// Stage 3: Full pool drums/riffs + power chord sustain layer
			pack.buildStages[3].drums = pack.drumPool[0];
			pack.buildStages[3].usePoolDrums = true;
			pack.buildStages[3].usePoolBass = true;
			pack.buildStages[3].enableBass = true;
			pack.buildStages[3].enableMetalBass = true;
			pack.buildStages[3].enableChords = true;
			pack.buildStages[3].drumsGain = 0.92f;
			pack.buildStages[3].bassGain = 0.88f;
			pack.buildStages[3].chordGain = 0.48f;
			pack.buildStages[3].filterOpenness = 0.72f;
			pack.buildStages[3].filterBias = 0.04f;

			// Stage 4: Lead guitar phrasing enters over driving syncopated chugs
			pack.buildStages[4].drums = pack.drumPool[0];
			pack.buildStages[4].usePoolDrums = true;
			pack.buildStages[4].usePoolBass = true;
			pack.buildStages[4].enableBass = true;
			pack.buildStages[4].enableMetalBass = true;
			pack.buildStages[4].enableChords = true;
			pack.buildStages[4].enableLead = true;
			pack.buildStages[4].drumsGain = 0.96f;
			pack.buildStages[4].bassGain = 0.94f;
			pack.buildStages[4].chordGain = 0.62f;
			pack.buildStages[4].leadGain = 0.46f;
			pack.buildStages[4].filterOpenness = 0.80f;
			pack.buildStages[4].filterBias = 0.08f;

			// Stage 5: Relentless pre-drop double-bass / china surge -> explodes into full riff + soaring lead
			pack.buildStages[5].drums = MakeKit4(
				ParseDrumTrack(kKick,  "XxXx XxXx XxXx XxXx", 127u, 118u, 112u),
				ParseDrumTrack(kSnare, ".... X... ..X. XXXX", 127u, 120u, 108u),
				ParseDrumTrack(kChina, "X... .... X... ....", 122u, 114u, 92u),
				ParseDrumTrack(kCrash, "X... X... X... ....", 118u, 110u, 88u)
			);
			pack.buildStages[5].usePoolBass = true;
			pack.buildStages[5].enableBass = true;
			pack.buildStages[5].enableMetalBass = true;
			pack.buildStages[5].enableChords = true;
			pack.buildStages[5].enableLead = true;
			pack.buildStages[5].doubleBassKick = true;
			pack.buildStages[5].drumsGain = 1.0f;
			pack.buildStages[5].bassGain = 1.0f;
			pack.buildStages[5].chordGain = 0.76f;
			pack.buildStages[5].leadGain = 0.72f;
			pack.buildStages[5].filterOpenness = 0.90f;
			pack.buildStages[5].filterBias = 0.14f;
		}

		FB_NOINLINE void InitSymphonicMetalPack(GenrePack& pack) noexcept {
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
			pack.drumPool[6] = MakeKit4(
				ParseDrumTrack(kKick,  "XxXx .xXx XxXx .xXx", 127u, 116u, 108u),
				ParseDrumTrack(kSnare, ".... X... .... X..g", 127u, 118u, 76u),
				ParseDrumTrack(kCrash, "X... .... X... ....", 122u, 114u, 90u),
				ParseDrumTrack(kRide,  "..x. ..x. ..x. ..x.", 96u, 86u, 70u)
			);
			pack.drumPool[7] = MakeKit5(
				ParseDrumTrack(kKick,    "X.xx X.xx XxXx XxXx", 127u, 118u, 110u),
				ParseDrumTrack(kSnare,   ".... X... ..X. X..x", 127u, 114u, 78u),
				ParseDrumTrack(kChina,   "X... .... .... ....", 122u, 114u, 92u),
				ParseDrumTrack(kRide,    "x.x. x.x. x.x. x.x.", 94u, 86u, 70u),
				ParseDrumTrack(kOpenHat, ".... .... .... ..X.", 98u, 88u, 72u)
			);
			pack.drumPool[8] = MakeKit4(
				ParseDrumTrack(kKick,  "X.xX ..xX X.xX x.x.", 127u, 118u, 112u),
				ParseDrumTrack(kSnare, ".... X... .... X.xx", 127u, 116u, 82u),
				ParseDrumTrack(kCrash, "X... ..X. X... ....", 122u, 116u, 90u),
				ParseDrumTrack(kRide,  "x.X. x.X. x.X. x.X.", 98u, 88u, 72u)
			);
			pack.drumPool[9] = MakeKit4(
				ParseDrumTrack(kKick,  "XxXx XxXx XxXx X..x", 127u, 118u, 112u),
				ParseDrumTrack(kSnare, ".... X..g .... X...", 127u, 118u, 74u),
				ParseDrumTrack(kChina, "X... .... X... ..X.", 122u, 114u, 92u),
				ParseDrumTrack(kCrash, ".... X... .... ....", 118u, 110u, 88u)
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
			{
				const std::array<int8_t, 8> s6 = { 0, 0, 5, 4, 0, 6, 5, 4 };
				pack.bassPool[6] = ParseMelodicPattern("XmmX -m.o XmmX -o..", s6.data(), s6.size(), 122u, true);
				const std::array<int8_t, 8> s7 = { 0, 2, 4, 5, 6, 5, 4, 2 };
				pack.bassPool[7] = ParseMelodicPattern("Xo.o Xmm. Xo.o Xm.o", s7.data(), s7.size(), 122u, true);
				pack.bassPool[8] = MutateSyncopationShift(pack.bassPool[0], 2);
				pack.bassPool[9] = MutateOctaveLeap(pack.bassPool[3], 4u, 1);
			}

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
			pack.leadPool[6] = MutateOctaveLeap(pack.leadPool[0], 2u, 1);
			pack.leadPool[7] = MutateCallAndResponseInversion(pack.leadPool[1]);
			pack.leadPool[8] = MutateDensity(pack.leadPool[2], true);
			pack.leadPool[9] = MutateSyncopationShift(pack.leadPool[4], 2);

			// 10 Progressions
			pack.progPool[0] = MakeProg({ 0, 5, 4, 6, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[1] = MakeProg({ 0, 3, 5, 4, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[2] = MakeProg({ 0, 6, 5, 4, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[3] = MakeProg({ 0, 5, 3, 4, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[4] = MakeProg({ 0, 4, 5, 6, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[5] = MakeProg({ 0, 2, 5, 4, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[6] = MakeProg({ 0, 5, 6, 4, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[7] = MakeProg({ 0, 3, 6, 4, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[8] = MakeProg({ 0, 4, 2, 6, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[9] = MakeProg({ 0, 6, 4, 0, 0, 0, 0, 0 }, 3, 2);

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

			// Crushing half-time SymphonicMetal BreakdownDrop: heavy syncopated chugs + china/snare slams + pocket fills + sparse pinch harmonics
			pack.breakdowns[0].drop.drums = MakeKit5(
				ParseDrumTrack(kKick,   "Xmm. Xmm. ..X. ..X. | Xm.. Xm.X ..X. ....", 127u, 122u, 114u),
				ParseDrumTrack(kSnare,  ".... .... X... .... | .... .... X... .xXX", 127u, 120u, 104u),
				ParseDrumTrack(kChina,  "X..X ..X. X... .... | X..X ..X. X... ....", 124u, 118u, 102u),
				ParseDrumTrack(kCrash,  "X... .... .... .... | X... .... X... ....", 122u, 116u, 100u),
				ParseDrumTrack(kLowTom, ".... .... .... .... | .... .... .... X.x.", 120u, 112u, 98u)
			);
			{
				const std::array<int8_t, 15> symBd0 = { 0, 0, 0, 5, 0, 4, 0, 6, 0, 0, 0, 5, 4, 6, 0 };
				pack.breakdowns[0].drop.bass = ParseMelodicPattern("Xmm. Xmm. X.o. ..o. | Xm.. Xm.X ..o. ....", symBd0.data(), symBd0.size(), 125u, true);
			}
			pack.breakdowns[0].drop.lead = MakeMelodic32Bars(
				{ Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(),
				  Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), MakeStep(6, 1, 126, 2, true), Rest() },
				{ Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(),
				  Rest(), Rest(), MakeStep(5, 1, 124, 2, true), Rest(), Rest(), Rest(), MakeStep(6, 1, 127, 2, true), Rest() }
			);
			pack.breakdowns[0].drop.progression = pack.progPool[0];
			pack.breakdowns[0].drop.halfTimeFeel = true;
			pack.breakdowns[0].drop.drumFillMode = 2;
			pack.breakdowns[0].drop.filterOpenness = 0.98f;
			pack.breakdowns[0].orchestralFocus = true;
			pack.breakdowns[0].doubleBassDrop = false;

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
			pack.breakdowns[1].drop.drums = MakeKit5(
				ParseDrumTrack(kKick,   "X..X ..X. X... ..X. | Xmm. ..X. X..X ....", 127u, 122u, 114u),
				ParseDrumTrack(kSnare,  ".... .... X... .... | .... .... X... .XX.", 127u, 120u, 104u),
				ParseDrumTrack(kChina,  "X..X ..X. X... .... | X... ..X. X..X ....", 124u, 118u, 102u),
				ParseDrumTrack(kCrash,  "X... .... .... .... | X... .... .... ....", 122u, 114u, 98u),
				ParseDrumTrack(kMidTom, ".... .... .... .... | .... .... .... X..x", 118u, 112u, 96u)
			);
			{
				const std::array<int8_t, 13> symBd1 = { 0, 0, 5, 0, 4, 6, 0, 0, 5, 0, 4, 6, 0 };
				pack.breakdowns[1].drop.bass = ParseMelodicPattern("X..X ..X. X... ..o. | Xmm. ..X. X..o ....", symBd1.data(), symBd1.size(), 125u, true);
			}
			pack.breakdowns[1].drop.lead = MakeMelodic32Bars(
				{ Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(),
				  Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), MakeStep(4, 1, 126, 2, true), Rest() },
				{ Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(),
				  Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), MakeStep(6, 1, 127, 2, true), Rest() }
			);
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
			pack.breakdowns[2].drop.drums = MakeKit5(
				ParseDrumTrack(kKick,    "Xmm. ..X. ..X. Xm.. | Xmm. X..X .... .XX.", 127u, 122u, 114u),
				ParseDrumTrack(kSnare,   ".... .... X... .... | .... .... X... x...", 127u, 120u, 106u),
				ParseDrumTrack(kChina,   "X... ..X. .... X... | X... X..X .... ....", 124u, 118u, 102u),
				ParseDrumTrack(kCrash,   "X... .... X... .... | X... .... X... ....", 122u, 114u, 98u),
				ParseDrumTrack(kHighTom, ".... .... .... .... | .... .... .... ..Xx", 118u, 112u, 98u)
			);
			{
				const std::array<int8_t, 14> symBd2 = { 0, 0, 0, 5, 0, 0, 0, 0, 0, 6, 0, 5, 4, 6 };
				pack.breakdowns[2].drop.bass = ParseMelodicPattern("Xmm. ..o. ..X. Xm.. | Xmm. X..o .... ....", symBd2.data(), symBd2.size(), 125u, true);
			}
			pack.breakdowns[2].drop.lead = MakeMelodic32Bars(
				{ Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), MakeStep(5, 1, 124, 2, true), Rest(),
				  Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), MakeStep(6, 1, 126, 2, true), Rest() },
				{ Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(), Rest(),
				  Rest(), Rest(), Rest(), Rest(), MakeStep(4, 1, 124, 1, true), Rest(), MakeStep(6, 1, 127, 2, true), Rest() }
			);
			pack.breakdowns[2].drop.progression = pack.progPool[2];
			pack.breakdowns[2].orchestralFocus = true;
			pack.breakdowns[2].doubleBassDrop = false;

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

			// Break 3: Dedicated Unison Staccato Break (zero melody; locked orchestral timpani/marcato + guitar + bass + drums)
			pack.signatureBreaks[3].name = "ORCHESTRAL UNISON";
			pack.signatureBreaks[3].stopTimeHits = true;
			pack.signatureBreaks[3].unisonStaccato = true;
			pack.signatureBreaks[3].orchestralSurge = true;
			pack.signatureBreaks[3].filterSweepStart = 0.78f;
			pack.signatureBreaks[3].filterSweepEnd = 1.0f;
			pack.signatureBreaks[3].drums = MakeKit4(
				ParseDrumTrack(kKick,  "X..X ..X. X..X ..X. | X.X. ..X. X.X. X...", 127u, 124u, 116u),
				ParseDrumTrack(kSnare, ".... .... X..X .... | ..X. ..X. X.X. X...", 127u, 122u, 110u),
				ParseDrumTrack(kChina, "X..X ..X. X..X ..X. | X.X. ..X. X.X. X...", 124u, 118u, 108u),
				ParseDrumTrack(kCrash, "X... .... X... .... | X... .... X... X...", 122u, 116u, 104u)
			);
			{
				const std::array<int8_t, 14> sUDegs = { 0, 5, 4, 6, 0, 5, 4, 2, 0, 6, 5, 4, 6, 0 };
				pack.signatureBreaks[3].riff = ParseMelodicPattern(
					"X..X ..X. X..X ..X. | X.X. ..X. X.X. X...",
					sUDegs.data(), sUDegs.size(), 126u, true);
			}
			pack.signatureBreaks[3].lead.length = 32u;

			// 6 Progressive Build Stages (SymphonicMetal: tremolo ostinato -> choir -> drums+marcato -> metal chugs -> brass+lead -> double-bass surge)
			// Stage 0: Lone aggressive tremolo string ostinato + distant timpani hits
			pack.buildStages[0].drums = MakeKit1(
				ParseDrumTrack(kCrash, "X... .... .... ....", 78u, 70u, 60u)
			);
			{
				const std::array<int8_t, 4> s0 = { 0, 4, 5, 4 };
				pack.buildStages[0].bass = ParseMelodicPattern("x... .... .... ....", s0.data(), s0.size(), 64u, true);
			}
			pack.buildStages[0].enableBass = false;
			pack.buildStages[0].enableMetalBass = false;
			pack.buildStages[0].enableTremoloStrings = true;
			pack.buildStages[0].enableTimpani = true;
			pack.buildStages[0].drumsGain = 0.36f;
			pack.buildStages[0].bassGain = 0.0f;
			pack.buildStages[0].chordGain = 0.0f;
			pack.buildStages[0].leadGain = 0.34f;
			pack.buildStages[0].orchestraGain = 0.46f;
			pack.buildStages[0].filterOpenness = 0.32f;
			pack.buildStages[0].filterBias = -0.18f;

			// Stage 1: Choir swells & building war drums
			pack.buildStages[1].drums = MakeKit3(
				ParseDrumTrack(kKick,  "X... .... X... ....", 116u, 104u, 88u),
				ParseDrumTrack(kSnare, ".... X... .... X...", 112u, 102u, 70u),
				ParseDrumTrack(kCrash, "X... .... .... ....", 104u, 90u, 72u)
			);
			{
				const std::array<int8_t, 4> s1 = { 0, 5, 4, 6 };
				pack.buildStages[1].bass = ParseMelodicPattern("x... .... x... ....", s1.data(), s1.size(), 82u, true);
			}
			pack.buildStages[1].enableBass = false;
			pack.buildStages[1].enableMetalBass = false;
			pack.buildStages[1].enableChords = true;
			pack.buildStages[1].enableTremoloStrings = true;
			pack.buildStages[1].enableTimpani = true;
			pack.buildStages[1].enableChoir = true;
			pack.buildStages[1].drumsGain = 0.62f;
			pack.buildStages[1].bassGain = 0.18f;
			pack.buildStages[1].chordGain = 0.42f;
			pack.buildStages[1].leadGain = 0.42f;
			pack.buildStages[1].orchestraGain = 0.66f;
			pack.buildStages[1].filterOpenness = 0.46f;
			pack.buildStages[1].filterBias = -0.10f;

			// Stage 2: Tight metal drums + marcato strings + choir swell
			pack.buildStages[2].drums = MakeKit4(
				ParseDrumTrack(kKick,  "X.x. ..x. X.x. ..x.", 122u, 110u, 96u),
				ParseDrumTrack(kSnare, ".... X... .... X..g", 118u, 108u, 72u),
				ParseDrumTrack(kRide,  "x.x. x.x. x.x. x.x.", 86u, 76u, 64u),
				ParseDrumTrack(kCrash, "X... .... .... ....", 110u, 96u, 76u)
			);
			{
				const std::array<int8_t, 6> s2 = { 0, 0, 5, 4, 0, 6 };
				pack.buildStages[2].bass = ParseMelodicPattern("Xmm. .... Xmm. o...", s2.data(), s2.size(), 98u, true);
			}
			pack.buildStages[2].enableBass = false;
			pack.buildStages[2].enableMetalBass = false;
			pack.buildStages[2].enableChords = true;
			pack.buildStages[2].enableTremoloStrings = true;
			pack.buildStages[2].enableTimpani = true;
			pack.buildStages[2].enableChoir = true;
			pack.buildStages[2].drumsGain = 0.80f;
			pack.buildStages[2].bassGain = 0.38f;
			pack.buildStages[2].chordGain = 0.58f;
			pack.buildStages[2].leadGain = 0.50f;
			pack.buildStages[2].orchestraGain = 0.78f;
			pack.buildStages[2].filterOpenness = 0.58f;
			pack.buildStages[2].filterBias = -0.02f;

			// Stage 3: Rhythm guitars & metal bass slam in
			pack.buildStages[3].drums = pack.drumPool[0];
			pack.buildStages[3].usePoolDrums = true;
			pack.buildStages[3].usePoolBass = true;
			pack.buildStages[3].enableBass = true;
			pack.buildStages[3].enableMetalBass = true;
			pack.buildStages[3].enableChords = true;
			pack.buildStages[3].enableTremoloStrings = true;
			pack.buildStages[3].enableTimpani = true;
			pack.buildStages[3].enableChoir = true;
			pack.buildStages[3].drumsGain = 0.90f;
			pack.buildStages[3].bassGain = 0.78f;
			pack.buildStages[3].chordGain = 0.72f;
			pack.buildStages[3].leadGain = 0.56f;
			pack.buildStages[3].orchestraGain = 0.86f;
			pack.buildStages[3].filterOpenness = 0.68f;
			pack.buildStages[3].filterBias = 0.04f;

			// Stage 4: Brass fanfare stabs + dramatic lead theme
			pack.buildStages[4].drums = pack.drumPool[0];
			pack.buildStages[4].usePoolDrums = true;
			pack.buildStages[4].usePoolBass = true;
			pack.buildStages[4].enableBass = true;
			pack.buildStages[4].enableMetalBass = true;
			pack.buildStages[4].enableChords = true;
			pack.buildStages[4].enableLead = true;
			pack.buildStages[4].enableTremoloStrings = true;
			pack.buildStages[4].enableTimpani = true;
			pack.buildStages[4].enableChoir = true;
			pack.buildStages[4].enableBrass = true;
			pack.buildStages[4].drumsGain = 0.95f;
			pack.buildStages[4].bassGain = 0.90f;
			pack.buildStages[4].chordGain = 0.82f;
			pack.buildStages[4].leadGain = 0.68f;
			pack.buildStages[4].orchestraGain = 0.94f;
			pack.buildStages[4].filterOpenness = 0.78f;
			pack.buildStages[4].filterBias = 0.10f;

			// Stage 5: Accelerating double-bass & rising harmonic-minor string run -> unleashes full neoclassical assault
			pack.buildStages[5].drums = MakeKit4(
				ParseDrumTrack(kKick,  "XxXx XxXx XxXx XxXx", 127u, 118u, 112u),
				ParseDrumTrack(kSnare, ".... X... ..X. XXXX", 127u, 120u, 110u),
				ParseDrumTrack(kChina, "X... .... X... ....", 122u, 114u, 92u),
				ParseDrumTrack(kCrash, "X... X... X... ....", 120u, 112u, 90u)
			);
			pack.buildStages[5].usePoolBass = true;
			pack.buildStages[5].enableBass = true;
			pack.buildStages[5].enableMetalBass = true;
			pack.buildStages[5].enableChords = true;
			pack.buildStages[5].enableLead = true;
			pack.buildStages[5].enableArp = true;
			pack.buildStages[5].enableTremoloStrings = true;
			pack.buildStages[5].enableTimpani = true;
			pack.buildStages[5].enableChoir = true;
			pack.buildStages[5].enableBrass = true;
			pack.buildStages[5].doubleBassKick = true;
			pack.buildStages[5].drumsGain = 1.0f;
			pack.buildStages[5].bassGain = 0.96f;
			pack.buildStages[5].chordGain = 0.92f;
			pack.buildStages[5].leadGain = 0.84f;
			pack.buildStages[5].orchestraGain = 1.0f;
			pack.buildStages[5].filterOpenness = 0.90f;
			pack.buildStages[5].filterBias = 0.16f;
		}

#if defined(_MSC_VER)
#pragma optimize("", on)
#endif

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

	const SignatureBreak& GenrePack::UnisonBreak() const noexcept {
		return signatureBreaks[kUnisonBreakIndex % kSignatureBreakCount];
	}

	const BuildStageProfile& GenrePack::BuildStage(size_t stage) const noexcept {
		const size_t idx = (stage < kBuildStageCount) ? stage : (kBuildStageCount - 1u);
		return buildStages[idx];
	}

	const MelodicPattern& GenrePack::BassFill(size_t index) const noexcept {
		return bassFills[index % kGenreFillCount];
	}

	const MelodicPattern& GenrePack::LeadFill(size_t index) const noexcept {
		return leadFills[index % kGenreFillCount];
	}

	DrumTrack ParseDrumTrack(uint8_t gmNote,
							 const char* stepStr,
							 uint8_t accentVel,
							 uint8_t normalVel,
							 uint8_t ghostVel) noexcept {
		DrumTrack t{};
		t.note = gmNote;
		t.pattern.length = 16u;
		if (stepStr == nullptr) {
			return t;
		}
		uint8_t stepIdx = 0u;
		for (size_t i = 0; stepStr[i] != '\0' && stepIdx < kMaxPatternSteps; ++i) {
			const char ch = stepStr[i];
			if (ch == ' ' || ch == '|' || ch == '\t') {
				continue;
			}
			uint8_t vel = 0u;
			if (ch == 'X') {
				vel = ClampVel(static_cast<int>(accentVel));
			} else if (ch == 'x') {
				vel = ClampVel(static_cast<int>(normalVel));
			} else if (ch == 'g' || ch == 'o') {
				vel = ClampVel(static_cast<int>(ghostVel));
			}
			t.pattern.velocity[stepIdx++] = vel;
		}
		t.pattern.length = (stepIdx > 16u) ? 32u : 16u;
		return t;
	}

	MelodicPattern ParseMelodicPattern(const char* rhythmStr,
									   const int8_t* degrees,
									   size_t degreeCount,
									   uint8_t defaultVel,
									   bool defaultPalmMute,
									   WobbleRate defaultWobble) noexcept {
		MelodicPattern pat{};
		pat.length = 16u;
		if (rhythmStr == nullptr) {
			return pat;
		}
		uint8_t stepIdx = 0u;
		int lastNoteIdx = -1;
		size_t degCursor = 0u;
		const uint8_t baseVel = ClampVel(static_cast<int>(defaultVel));

		for (size_t i = 0; rhythmStr[i] != '\0' && stepIdx < kMaxMelodicSteps; ++i) {
			const char ch = rhythmStr[i];
			if (ch == ' ' || ch == '|' || ch == '\t') {
				continue;
			}
			if (ch == '-') {
				if (lastNoteIdx >= 0 && pat.steps[static_cast<size_t>(lastNoteIdx)].gateSixteenths < 16u) {
					++pat.steps[static_cast<size_t>(lastNoteIdx)].gateSixteenths;
				}
				++stepIdx;
				continue;
			}
			if (ch == '.') {
				lastNoteIdx = -1;
				++stepIdx;
				continue;
			}

			NoteStep ns{};
			ns.scaleDegree = (degrees != nullptr && degreeCount > 0u)
				? degrees[degCursor % degreeCount]
				: static_cast<int8_t>(0);
			++degCursor;
			ns.gateSixteenths = 1u;
			ns.wobbleRate = defaultWobble;
			ns.palmMute = defaultPalmMute;

			if (ch == 'X') {
				ns.accent = true;
				ns.velocity = ClampVel(static_cast<int>(baseVel) + 10);
			} else if (ch == 'o') {
				ns.accent = true;
				ns.palmMute = false;
				ns.velocity = ClampVel(static_cast<int>(baseVel) + 8);
			} else if (ch == 'm') {
				ns.accent = false;
				ns.palmMute = true;
				ns.velocity = ClampVel(std::max(70, static_cast<int>(baseVel) - 10));
			} else if (ch == '^') {
				ns.accent = true;
				ns.octaveOffset = 1;
				ns.velocity = baseVel;
			} else {
				ns.accent = false;
				ns.velocity = baseVel;
			}

			pat.steps[stepIdx] = ns;
			lastNoteIdx = static_cast<int>(stepIdx);
			++stepIdx;
		}

		if (stepIdx > 32u) {
			pat.length = 64u;
		} else if (stepIdx > 16u) {
			pat.length = 32u;
		} else {
			pat.length = 16u;
		}
		return pat;
	}

	MelodicPattern MutateOctaveLeap(const MelodicPattern& src, uint8_t period, int8_t octaveDelta) noexcept {
		MelodicPattern out = src;
		const uint8_t len = out.EffectiveLength();
		out.length = len;
		const uint8_t safePeriod = (period < 1u) ? 1u : period;
		uint8_t noteCounter = 0u;
		for (uint8_t i = 0u; i < len; ++i) {
			NoteStep& s = out.steps[i];
			if (s.velocity > 0u) {
				if (static_cast<unsigned>(noteCounter % safePeriod) == static_cast<unsigned>(safePeriod - 1u)) {
					const int shifted = std::clamp(static_cast<int>(s.octaveOffset) + static_cast<int>(octaveDelta), -2, 2);
					s.octaveOffset = static_cast<int8_t>(shifted);
					s.accent = true;
				}
				++noteCounter;
			}
		}
		return out;
	}

	MelodicPattern MutateSyncopationShift(const MelodicPattern& src, int8_t stepShift) noexcept {
		MelodicPattern out{};
		const uint8_t len = src.EffectiveLength();
		out.length = len;
		const int lenInt = static_cast<int>(len);
		for (uint8_t i = 0u; i < len; ++i) {
			int dst = (static_cast<int>(i) + static_cast<int>(stepShift)) % lenInt;
			if (dst < 0) {
				dst += lenInt;
			}
			out.steps[static_cast<size_t>(dst)] = src.steps[i];
		}
		return out;
	}

	MelodicPattern MutateDensity(const MelodicPattern& src, bool doubleDensity) noexcept {
		MelodicPattern out = src;
		const uint8_t len = out.EffectiveLength();
		out.length = len;
		if (doubleDensity) {
			for (uint8_t i = 1u; i < len; i = static_cast<uint8_t>(i + 2u)) {
				if (out.steps[i].velocity == 0u && out.steps[i - 1u].velocity > 0u) {
					NoteStep echo = out.steps[i - 1u];
					echo.velocity = ClampVel(static_cast<int>(echo.velocity) - 18);
					echo.accent = false;
					echo.gateSixteenths = 1u;
					out.steps[i] = echo;
				}
			}
		} else {
			uint8_t activeKept = 0u;
			for (uint8_t i = 0u; i < len; ++i) {
				if (out.steps[i].velocity > 0u) {
					if ((i & 1u) != 0u && !out.steps[i].accent && activeKept > 0u) {
						out.steps[i] = NoteStep{};
					} else {
						++activeKept;
					}
				}
			}
		}
		return out;
	}

	MelodicPattern MutateCallAndResponseInversion(const MelodicPattern& src) noexcept {
		MelodicPattern out = src;
		const uint8_t len = out.EffectiveLength();
		out.length = len;
		const uint8_t half = static_cast<uint8_t>(len / 2u);
		for (uint8_t i = 0u; i < half; ++i) {
			const NoteStep call = src.steps[i];
			const NoteStep resp = src.steps[half + i];
			out.steps[i] = resp;
			out.steps[half + i] = call;
			if (out.steps[half + i].velocity > 0u) {
				const int invDeg = (7 - (static_cast<int>(out.steps[half + i].scaleDegree) % 7)) % 7;
				out.steps[half + i].scaleDegree = static_cast<int8_t>(invDeg);
			}
		}
		return out;
	}

	DrumKitPattern MutateDrumSyncopation(const DrumKitPattern& src,
										 uint8_t kickShift,
										 bool addGhostSnare,
										 bool addAccentHat) noexcept {
		DrumKitPattern out = src;
		const uint8_t shift = static_cast<uint8_t>(kickShift % 16u);
		for (uint8_t t = 0u; t < out.trackCount && t < kMaxDrumTracks; ++t) {
			DrumTrack& tr = out.tracks[t];
			const uint8_t len = tr.pattern.EffectiveLength();
			if (tr.note == kKick && shift > 0u) {
				for (uint8_t s = 0u; s < len; ++s) {
					if ((s % 8u) == 4u && tr.pattern.velocity[s] == 0u && (s + shift) < len) {
						tr.pattern.velocity[s + shift] = 104u;
					}
				}
			} else if ((tr.note == kSnare || tr.note == kClap) && addGhostSnare) {
				if (len >= 16u && tr.pattern.velocity[15] == 0u) {
					tr.pattern.velocity[15] = 68u;
				}
				if (len >= 16u && tr.pattern.velocity[7] == 0u) {
					tr.pattern.velocity[7] = 58u;
				}
			} else if ((tr.note == kClosedHat || tr.note == kRide) && addAccentHat) {
				for (uint8_t s = 2u; s < len; s = static_cast<uint8_t>(s + 4u)) {
					if (tr.pattern.velocity[s] > 0u) {
						tr.pattern.velocity[s] = ClampVel(static_cast<int>(tr.pattern.velocity[s]) + 10);
					}
				}
			}
		}
		return out;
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

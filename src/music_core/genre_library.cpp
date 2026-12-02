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
			p.steps = s;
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

		GenrePack BuildDarkTechnoPack() noexcept {
			GenrePack pack{};
			pack.id = GenreId::DarkTechno;
			pack.name = "DARK TECHNO";
			pack.bpm = 132.0;
			pack.defaultKey = Key{ PitchClass::D, ScaleType::Phrygian };
			pack.breakdownTensionBars = 2;
			pack.breakdownDropBars = 6;

			// 0: MainGroove - driving 4x4 kick, 909 hats/claps, rolling offbeat acid bass
			{
				SectionArrangement& s = pack.sections[static_cast<size_t>(SongSection::MainGroove)];
				s.drums = MakeKit5(
					MakeDrumTrack16(kKick,      { 126, 0, 0, 0, 118, 0, 0, 0, 124, 0, 0, 0, 118, 0, 0, 0 }),
					MakeDrumTrack16(kClap,      { 0, 0, 0, 0, 112, 0, 0, 0, 0, 0, 0, 0, 116, 0, 0, 48 }),
					MakeDrumTrack16(kClosedHat, { 64, 48, 86, 54, 64, 48, 88, 54, 64, 48, 86, 54, 64, 48, 92, 62 }),
					MakeDrumTrack16(kOpenHat,   { 0, 0, 92, 0, 0, 0, 88, 0, 0, 0, 92, 0, 0, 0, 96, 0 }),
					MakeDrumTrack16(kRimshot,   { 0, 0, 0, 74, 0, 0, 78, 0, 0, 0, 0, 74, 0, 0, 84, 0 })
				);
				s.bass = MakeMelodic16({
					MakeStep(0, 0, 112, 1, true),
					Rest(),
					MakeStep(0, 1, 102, 1),
					MakeStep(0, 0, 86,  1),
					MakeStep(0, 0, 108, 1),
					Rest(),
					MakeStep(1, 0, 104, 1, true),
					Rest(),
					MakeStep(0, 0, 112, 1, true),
					Rest(),
					MakeStep(0, 1, 104, 1),
					MakeStep(0, 0, 88,  1),
					MakeStep(0, 0, 108, 1),
					Rest(),
					MakeStep(1, 0, 106, 1, true),
					MakeStep(4, 0, 96,  1)
				});
				s.lead = MakeMelodic16({
					MakeStep(0, 0, 86, 1), Rest(), Rest(), MakeStep(1, 0, 92, 1, true),
					Rest(), Rest(), MakeStep(4, 0, 88, 1), Rest(),
					MakeStep(0, 1, 90, 1), Rest(), Rest(), MakeStep(1, 0, 84, 1),
					Rest(), MakeStep(4, 0, 86, 1), Rest(), MakeStep(6, 0, 82, 1)
				});
				s.progression = MakeProg({ 0, 1, 0, 6, 0, 0, 0, 0 }, 4, 2);
				s.halfTimeFeel = false;
				s.drumFillMode = 0;
				s.filterOpenness = 0.48f;
			}

			// 1: EvolutionA - syncopated acid gallop, 3-chord Phrygian shift
			{
				SectionArrangement& s = pack.sections[static_cast<size_t>(SongSection::EvolutionA)];
				s.drums = MakeKit5(
					MakeDrumTrack16(kKick,      { 127, 0, 0, 0, 120, 0, 0, 0, 124, 0, 0, 0, 120, 0, 72, 0 }),
					MakeDrumTrack16(kClap,      { 0, 0, 0, 0, 116, 0, 0, 0, 0, 0, 0, 0, 120, 0, 0, 56 }),
					MakeDrumTrack16(kSnare,     { 0, 0, 0, 0, 90, 0, 0, 44, 0, 0, 0, 0, 96, 0, 52, 0 }),
					MakeDrumTrack16(kClosedHat, { 72, 56, 98, 60, 72, 56, 98, 60, 72, 56, 98, 60, 72, 56, 104, 68 }),
					MakeDrumTrack16(kOpenHat,   { 0, 0, 96, 0, 0, 0, 96, 0, 0, 0, 96, 0, 0, 0, 102, 0 })
				);
				s.bass = MakeMelodic16({
					MakeStep(0, 0, 116, 1, true),
					Rest(),
					Rest(),
					MakeStep(0, 1, 108, 1, true),
					Rest(),
					MakeStep(1, 0, 98,  1),
					MakeStep(0, 0, 112, 1),
					MakeStep(4, 0, 96,  1),
					Rest(),
					MakeStep(0, 1, 110, 1, true),
					Rest(),
					MakeStep(1, 0, 102, 1),
					MakeStep(0, 0, 114, 1),
					Rest(),
					MakeStep(0, 1, 108, 1, true),
					MakeStep(6, 0, 98,  1)
				});
				s.lead = MakeMelodic16({
					MakeStep(0, 0, 90, 1), MakeStep(1, 0, 82, 1), Rest(), MakeStep(4, 0, 96, 1, true),
					Rest(), MakeStep(1, 0, 84, 1), MakeStep(0, 1, 92, 1), Rest(),
					MakeStep(0, 0, 88, 1), Rest(), MakeStep(4, 0, 94, 1, true), MakeStep(1, 0, 86, 1),
					Rest(), MakeStep(6, 0, 88, 1), MakeStep(4, 0, 90, 1), Rest()
				});
				s.progression = MakeProg({ 0, 5, 6, 0, 0, 0, 0, 0 }, 3, 2);
				s.halfTimeFeel = false;
				s.drumFillMode = 0;
				s.filterOpenness = 0.66f;
			}

			// 2: EvolutionB - warehouse 16th octave surge + ride/rim polyrhythm
			{
				SectionArrangement& s = pack.sections[static_cast<size_t>(SongSection::EvolutionB)];
				s.drums = MakeKit5(
					MakeDrumTrack16(kKick,      { 127, 0, 0, 0, 122, 0, 0, 0, 125, 0, 0, 64, 122, 0, 0, 0 }),
					MakeDrumTrack16(kClap,      { 0, 0, 0, 0, 118, 0, 0, 0, 0, 0, 0, 0, 122, 0, 0, 62 }),
					MakeDrumTrack16(kClosedHat, { 76, 60, 102, 64, 76, 60, 102, 64, 76, 60, 102, 64, 76, 60, 106, 72 }),
					MakeDrumTrack16(kRide,      { 82, 0, 96, 0, 82, 0, 96, 0, 82, 0, 96, 0, 82, 0, 96, 0 }),
					MakeDrumTrack16(kRimshot,   { 0, 80, 0, 0, 84, 0, 0, 88, 0, 0, 82, 0, 0, 90, 0, 78 })
				);
				s.bass = MakeMelodic32({
					MakeStep(0, 0, 116, 1, true), Rest(), MakeStep(0, 1, 112, 1), Rest(),
					MakeStep(0, 0, 110, 1), MakeStep(1, 0, 96, 1), MakeStep(0, 1, 110, 1, true), Rest(),
					MakeStep(0, 0, 116, 1, true), Rest(), MakeStep(0, 1, 112, 1), Rest(),
					MakeStep(0, 0, 108, 1), MakeStep(4, 0, 98, 1), MakeStep(0, 1, 112, 1), MakeStep(1, 0, 104, 1, true),
					MakeStep(0, 0, 116, 1, true), Rest(), MakeStep(0, 1, 112, 1), Rest(),
					MakeStep(0, 0, 110, 1), MakeStep(6, 0, 96, 1), MakeStep(0, 1, 114, 1, true), Rest(),
					MakeStep(0, 0, 116, 1), Rest(), MakeStep(1, 0, 106, 1), MakeStep(0, 0, 92, 1),
					MakeStep(4, 0, 108, 1), MakeStep(1, 0, 102, 1), MakeStep(0, 1, 116, 1, true), MakeStep(4, 0, 98, 1)
				});
				s.lead = MakeMelodic16({
					MakeStep(0, 1, 96, 1, true), MakeStep(1, 0, 84, 1), MakeStep(4, 0, 90, 1), Rest(),
					MakeStep(0, 1, 94, 1), MakeStep(6, 0, 86, 1), MakeStep(4, 0, 92, 1, true), Rest(),
					MakeStep(0, 1, 96, 1, true), MakeStep(1, 0, 88, 1), MakeStep(3, 0, 90, 1), Rest(),
					MakeStep(4, 0, 96, 1, true), MakeStep(1, 0, 88, 1), MakeStep(0, 1, 98, 1), MakeStep(6, 0, 86, 1)
				});
				s.progression = MakeProg({ 0, 3, 4, 5, 0, 0, 0, 0 }, 4, 2);
				s.halfTimeFeel = false;
				s.drumFillMode = 0;
				s.filterOpenness = 0.78f;
			}

			// 3: BreakdownTension - NO KICK; hypnotic filtered acid pulse + rising tension hats/rims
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

			// 4: BreakdownDrop - massive kick return + aggressive 16th-note high-res acid sequence + busy percussion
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
					MakeStep(0, 0, 124, 1, true),
					MakeStep(0, 0, 96,  1),
					MakeStep(0, 1, 120, 1, true),
					MakeStep(1, 0, 106, 1),
					MakeStep(0, 0, 120, 1),
					MakeStep(0, 0, 98,  1),
					MakeStep(0, 1, 122, 1, true),
					MakeStep(4, 0, 110, 1),
					MakeStep(0, 0, 124, 1, true),
					MakeStep(1, 0, 104, 1),
					MakeStep(0, 1, 120, 1, true),
					MakeStep(0, 0, 98,  1),
					MakeStep(0, 0, 122, 1),
					MakeStep(1, 0, 114, 1, true),
					MakeStep(0, 1, 124, 1, true),
					MakeStep(4, 0, 112, 1)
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

			// 4 selectable arp motifs
			pack.arpMotifs[0] = MakeMelodic16({
				MakeStep(0, 0, 102, 1, true), MakeStep(1, 0, 92, 1), MakeStep(4, 0, 98, 1),
				MakeStep(0, 1, 104, 1, true), MakeStep(1, 0, 90, 1), MakeStep(4, 0, 96, 1),
				MakeStep(0, 0, 100, 1), MakeStep(1, 0, 92, 1), MakeStep(4, 0, 98, 1),
				MakeStep(0, 1, 106, 1, true), MakeStep(4, 0, 94, 1), MakeStep(1, 0, 90, 1),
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

			// 2 1-bar genre fills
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
				MakeDrumTrack16(kKick,    { 126, 0, 0, 88, 120, 0, 0, 88, 0, 0, 0, 0, 124, 0, 126, 0 }),
				MakeDrumTrack16(kRimshot, { 0, 82, 0, 0, 0, 86, 0, 0, 94, 98, 104, 110, 0, 0, 0, 0 }),
				MakeDrumTrack16(kSnare,   { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 112, 118, 122, 126 }),
				MakeDrumTrack16(kClosedHat, { 72, 0, 88, 0, 72, 0, 88, 0, 92, 96, 100, 104, 0, 0, 0, 0 })
			);
			pack.fills[2].riff = MakeMelodic16({
				MakeStep(0, 0, 116, 1, true), MakeStep(1, 0, 106, 1), Rest(), MakeStep(0, 1, 114, 1),
				MakeStep(4, 0, 110, 1), Rest(), MakeStep(6, 0, 108, 1), MakeStep(1, 0, 104, 1),
				MakeStep(0, 0, 118, 1, true), MakeStep(4, 0, 112, 1), MakeStep(0, 1, 118, 1), MakeStep(1, 1, 116, 1),
				MakeStep(4, 1, 120, 1, true), MakeStep(6, 1, 118, 1), MakeStep(1, 1, 122, 1), MakeStep(0, 2, 125, 1, true)
			});

			// Combinatorial pools (4 drums, 4 bass, 4 leads, 4 progressions, 3 breakdown templates)
			pack.defaultHalfTimeFeel = false;
			pack.drumPool[0] = pack.sections[static_cast<size_t>(SongSection::MainGroove)].drums;
			pack.drumPool[1] = pack.sections[static_cast<size_t>(SongSection::EvolutionA)].drums;
			pack.drumPool[2] = pack.sections[static_cast<size_t>(SongSection::EvolutionB)].drums;
			pack.drumPool[3] = MakeKit5(
				MakeDrumTrack16(kKick,      { 127, 0, 0, 0, 120, 0, 74, 0, 124, 0, 0, 0, 120, 0, 0, 78 }),
				MakeDrumTrack16(kClap,      { 0, 0, 0, 0, 116, 0, 0, 0, 0, 0, 0, 0, 120, 0, 54, 0 }),
				MakeDrumTrack16(kClosedHat, { 68, 52, 92, 58, 68, 52, 92, 58, 68, 52, 92, 58, 68, 52, 96, 66 }),
				MakeDrumTrack16(kOpenHat,   { 0, 0, 90, 0, 0, 0, 0, 0, 0, 0, 90, 0, 0, 0, 98, 0 }),
				MakeDrumTrack16(kRide,      { 0, 0, 74, 0, 0, 0, 82, 0, 0, 0, 74, 0, 0, 0, 86, 0 })
			);

			pack.bassPool[0] = pack.sections[static_cast<size_t>(SongSection::MainGroove)].bass;
			pack.bassPool[1] = pack.sections[static_cast<size_t>(SongSection::EvolutionA)].bass;
			pack.bassPool[2] = pack.sections[static_cast<size_t>(SongSection::EvolutionB)].bass;
			pack.bassPool[3] = MakeMelodic16({
				MakeStep(0, 0, 118, 1, true), MakeStep(0, 0, 92, 1), MakeStep(1, 0, 112, 1, true), MakeStep(0, 1, 108, 1),
				Rest(), MakeStep(0, 0, 106, 1), MakeStep(4, 0, 112, 1, true), MakeStep(1, 0, 96, 1),
				MakeStep(0, 0, 118, 1, true), MakeStep(0, 0, 94, 1), MakeStep(0, 1, 114, 1, true), MakeStep(6, 0, 102, 1),
				Rest(), MakeStep(1, 0, 110, 1), MakeStep(4, 0, 108, 1), MakeStep(0, 1, 116, 1, true)
			});

			pack.leadPool[0] = pack.sections[static_cast<size_t>(SongSection::MainGroove)].lead;
			pack.leadPool[1] = pack.sections[static_cast<size_t>(SongSection::EvolutionA)].lead;
			pack.leadPool[2] = pack.sections[static_cast<size_t>(SongSection::EvolutionB)].lead;
			pack.leadPool[3] = MakeMelodic16({
				MakeStep(0, 1, 94, 2, true), Rest(), MakeStep(4, 0, 88, 1), MakeStep(1, 0, 90, 1),
				MakeStep(0, 1, 96, 2, true), Rest(), MakeStep(6, 0, 86, 1), MakeStep(4, 0, 90, 1),
				MakeStep(1, 1, 96, 2, true), Rest(), MakeStep(0, 1, 90, 1), MakeStep(4, 0, 88, 1),
				MakeStep(3, 0, 92, 2), Rest(), MakeStep(1, 0, 94, 1, true), Rest()
			});

			pack.progPool[0] = pack.sections[static_cast<size_t>(SongSection::MainGroove)].progression;
			pack.progPool[1] = pack.sections[static_cast<size_t>(SongSection::EvolutionA)].progression;
			pack.progPool[2] = pack.sections[static_cast<size_t>(SongSection::EvolutionB)].progression;
			pack.progPool[3] = MakeProg({ 0, 6, 5, 1, 0, 0, 0, 0 }, 4, 2);

			// Breakdown 0: Classic hypnotic tension -> warehouse acid drop
			pack.breakdowns[0].tension = pack.sections[static_cast<size_t>(SongSection::BreakdownTension)];
			pack.breakdowns[0].drop = pack.sections[static_cast<size_t>(SongSection::BreakdownDrop)];
			pack.breakdowns[0].orchestralFocus = false;
			pack.breakdowns[0].doubleBassDrop = false;

			// Breakdown 1: Half-time industrial stomp tension -> polyrhythmic ride & rim storm
			pack.breakdowns[1].tension = pack.breakdowns[0].tension;
			pack.breakdowns[1].tension.drums = MakeKit3(
				MakeDrumTrack16(kClap,      { 0, 0, 0, 0, 0, 0, 0, 0, 112, 0, 0, 0, 0, 0, 96, 108 }),
				MakeDrumTrack16(kRimshot,   { 88, 0, 0, 76, 0, 0, 84, 0, 0, 0, 90, 0, 98, 0, 106, 0 }),
				MakeDrumTrack16(kOpenHat,   { 0, 0, 80, 0, 0, 0, 0, 0, 0, 0, 88, 0, 0, 0, 100, 0 })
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
			pack.breakdowns[1].drop.progression = MakeProg({ 0, 5, 1, 6, 0, 0, 0, 0 }, 4, 2);
			pack.breakdowns[1].orchestralFocus = false;
			pack.breakdowns[1].doubleBassDrop = false;

			// Breakdown 2: Eerie floating pulse tension -> relentless acid storm drop
			pack.breakdowns[2].tension = pack.breakdowns[0].tension;
			pack.breakdowns[2].tension.drums = MakeKit2(
				MakeDrumTrack16(kSnare,     { 0, 0, 0, 0, 0, 0, 0, 0, 76, 0, 0, 0, 88, 94, 102, 114 }),
				MakeDrumTrack16(kClosedHat, { 72, 0, 76, 0, 80, 0, 84, 0, 88, 92, 96, 100, 104, 108, 112, 118 })
			);
			pack.breakdowns[2].tension.lead = pack.leadPool[3];
			pack.breakdowns[2].tension.filterOpenness = 0.20f;

			pack.breakdowns[2].drop = pack.breakdowns[0].drop;
			pack.breakdowns[2].drop.drums = MakeKit5(
				MakeDrumTrack16(kKick,      { 127, 0, 0, 84, 126, 0, 0, 0, 127, 0, 0, 84, 126, 0, 96, 0 }),
				MakeDrumTrack16(kClap,      { 0, 0, 0, 0, 124, 0, 0, 0, 0, 0, 0, 0, 126, 0, 0, 92 }),
				MakeDrumTrack16(kOpenHat,   { 0, 0, 108, 0, 0, 0, 108, 0, 0, 0, 108, 0, 0, 0, 114, 0 }),
				MakeDrumTrack16(kRimshot,   { 0, 94, 0, 98, 0, 94, 0, 98, 0, 94, 0, 98, 0, 96, 0, 108 }),
				MakeDrumTrack16(kCrash,     { 118, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 })
			);
			pack.breakdowns[2].drop.lead = pack.leadPool[2];
			pack.breakdowns[2].drop.progression = MakeProg({ 0, 3, 1, 6, 0, 0, 0, 0 }, 4, 2);
			pack.breakdowns[2].orchestralFocus = false;
			pack.breakdowns[2].doubleBassDrop = true;

			return pack;
		}

		GenrePack BuildMelodicHousePack() noexcept {
			GenrePack pack{};
			pack.id = GenreId::MelodicHouse;
			pack.name = "MELODIC HOUSE";
			pack.bpm = 124.0;
			pack.defaultKey = Key{ PitchClass::A, ScaleType::NaturalMinor };
			pack.breakdownTensionBars = 4;
			pack.breakdownDropBars = 6;

			// 0: MainGroove - warm 4-on-the-floor kick, clap 2&4, offbeat open hats, rolling syncopated bass
			{
				SectionArrangement& s = pack.sections[static_cast<size_t>(SongSection::MainGroove)];
				s.drums = MakeKit4(
					MakeDrumTrack16(kKick,      { 122, 0, 0, 0, 116, 0, 0, 0, 120, 0, 0, 0, 116, 0, 0, 0 }),
					MakeDrumTrack16(kClap,      { 0, 0, 0, 0, 104, 0, 0, 0, 0, 0, 0, 0, 108, 0, 0, 0 }),
					MakeDrumTrack16(kClosedHat, { 48, 36, 74, 42, 48, 36, 74, 42, 48, 36, 74, 42, 48, 36, 78, 48 }),
					MakeDrumTrack16(kOpenHat,   { 0, 0, 84, 0, 0, 0, 80, 0, 0, 0, 84, 0, 0, 0, 88, 0 })
				);
				s.bass = MakeMelodic16({
					MakeStep(0, 0, 104, 2), Rest(), Rest(), MakeStep(0, 0, 92, 1),
					Rest(), Rest(), MakeStep(4, 0, 96, 2), Rest(),
					MakeStep(0, 0, 102, 2), Rest(), MakeStep(0, 1, 94, 1), Rest(),
					Rest(), Rest(), MakeStep(2, 0, 92, 2), Rest()
				});
				s.lead = MakeMelodic16({
					MakeStep(2, 0, 84, 2), Rest(), MakeStep(4, 0, 88, 2), Rest(),
					Rest(), MakeStep(6, 0, 90, 2), Rest(), Rest(),
					MakeStep(4, 0, 86, 2), Rest(), MakeStep(2, 0, 82, 2), Rest(),
					MakeStep(0, 1, 92, 2), Rest(), MakeStep(4, 0, 84, 2), Rest()
				});
				s.progression = MakeProg({ 0, 5, 2, 6, 0, 0, 0, 0 }, 4, 2);
				s.halfTimeFeel = false;
				s.drumFillMode = 0;
				s.filterOpenness = 0.54f;
			}

			// 1: EvolutionA - flowing syncopated house bass, ride/rim accents
			{
				SectionArrangement& s = pack.sections[static_cast<size_t>(SongSection::EvolutionA)];
				s.drums = MakeKit5(
					MakeDrumTrack16(kKick,      { 124, 0, 0, 0, 118, 0, 0, 0, 122, 0, 0, 0, 118, 0, 0, 0 }),
					MakeDrumTrack16(kClap,      { 0, 0, 0, 0, 108, 0, 0, 0, 0, 0, 0, 0, 112, 0, 0, 44 }),
					MakeDrumTrack16(kClosedHat, { 54, 42, 80, 48, 54, 42, 80, 48, 54, 42, 80, 48, 54, 42, 84, 52 }),
					MakeDrumTrack16(kOpenHat,   { 0, 0, 88, 0, 0, 0, 86, 0, 0, 0, 88, 0, 0, 0, 92, 0 }),
					MakeDrumTrack16(kRimshot,   { 0, 0, 0, 68, 0, 0, 0, 72, 0, 0, 0, 68, 0, 0, 76, 0 })
				);
				s.bass = MakeMelodic16({
					MakeStep(0, 0, 108, 2), Rest(), MakeStep(0, 1, 94, 1), MakeStep(0, 0, 96, 1),
					Rest(), Rest(), MakeStep(4, 0, 98, 1), MakeStep(2, 0, 92, 1),
					MakeStep(0, 0, 106, 2), Rest(), MakeStep(0, 1, 96, 1), Rest(),
					MakeStep(4, 0, 96, 1), Rest(), MakeStep(6, 0, 94, 2), Rest()
				});
				s.lead = MakeMelodic16({
					MakeStep(0, 1, 90, 2), Rest(), MakeStep(4, 0, 86, 1), MakeStep(2, 0, 84, 1),
					Rest(), MakeStep(4, 0, 92, 2), Rest(), MakeStep(6, 0, 88, 1),
					MakeStep(0, 1, 94, 2), Rest(), MakeStep(2, 1, 90, 1), Rest(),
					MakeStep(4, 0, 88, 2), Rest(), MakeStep(2, 0, 86, 2), Rest()
				});
				s.progression = MakeProg({ 0, 3, 5, 4, 0, 0, 0, 0 }, 4, 2);
				s.halfTimeFeel = false;
				s.drumFillMode = 0;
				s.filterOpenness = 0.70f;
			}

			// 2: EvolutionB - uplifting ride groove + bouncy octave bass + 3-chord turnaround
			{
				SectionArrangement& s = pack.sections[static_cast<size_t>(SongSection::EvolutionB)];
				s.drums = MakeKit5(
					MakeDrumTrack16(kKick,      { 125, 0, 0, 0, 118, 0, 0, 0, 122, 0, 0, 0, 118, 0, 68, 0 }),
					MakeDrumTrack16(kClap,      { 0, 0, 0, 0, 110, 0, 0, 0, 0, 0, 0, 0, 114, 0, 0, 48 }),
					MakeDrumTrack16(kClosedHat, { 58, 46, 84, 50, 58, 46, 84, 50, 58, 46, 84, 50, 58, 46, 88, 56 }),
					MakeDrumTrack16(kOpenHat,   { 0, 0, 90, 0, 0, 0, 90, 0, 0, 0, 90, 0, 0, 0, 96, 0 }),
					MakeDrumTrack16(kRide,      { 0, 0, 74, 0, 0, 0, 74, 0, 0, 0, 74, 0, 0, 0, 78, 0 })
				);
				s.bass = MakeMelodic16({
					MakeStep(0, 0, 110, 1), Rest(), MakeStep(0, 1, 98, 1), Rest(),
					MakeStep(0, 0, 102, 1), MakeStep(4, 0, 96, 1), MakeStep(0, 1, 100, 1), Rest(),
					MakeStep(0, 0, 108, 1), Rest(), MakeStep(0, 1, 98, 1), MakeStep(2, 0, 94, 1),
					Rest(), MakeStep(4, 0, 96, 1), MakeStep(6, 0, 98, 1), Rest()
				});
				s.lead = MakeMelodic16({
					MakeStep(4, 0, 92, 2), Rest(), Rest(), MakeStep(2, 0, 88, 2),
					Rest(), Rest(), MakeStep(0, 1, 96, 2), Rest(),
					MakeStep(6, 0, 90, 2), Rest(), Rest(), MakeStep(4, 0, 86, 2),
					Rest(), MakeStep(2, 0, 88, 1), MakeStep(4, 0, 92, 2), Rest()
				});
				s.progression = MakeProg({ 0, 5, 6, 0, 0, 0, 0, 0 }, 3, 2);
				s.halfTimeFeel = false;
				s.drumFillMode = 0;
				s.filterOpenness = 0.80f;
			}

			// 3: BreakdownTension - drums strip away for lush sustained chords + cascading melodic arpeggio
			{
				SectionArrangement& s = pack.sections[static_cast<size_t>(SongSection::BreakdownTension)];
				s.drums = MakeKit2(
					MakeDrumTrack16(kSnare,   { 0, 0, 0, 0, 0, 0, 0, 0, 56, 0, 0, 0, 72, 0, 84, 96 }),
					MakeDrumTrack16(kRimshot, { 0, 0, 0, 0, 58, 0, 0, 0, 0, 0, 0, 0, 68, 0, 0, 0 })
				);
				s.bass = MakeMelodic16({
					MakeStep(0, 0, 82, 8), Rest(), Rest(), Rest(),
					Rest(), Rest(), Rest(), Rest(),
					MakeStep(0, 0, 76, 6), Rest(), Rest(), Rest(),
					Rest(), Rest(), Rest(), Rest()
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

			// 4: BreakdownDrop - deep sidechained sub-bass + soaring syncopated supersaw stabs + bright house drums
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

			// 4 selectable arp motifs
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

			// 2 1-bar genre fills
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
				MakeDrumTrack16(kKick,    { 122, 0, 0, 0, 118, 0, 0, 0, 120, 0, 110, 0, 118, 0, 0, 0 }),
				MakeDrumTrack16(kClap,    { 0, 0, 0, 0, 110, 0, 0, 0, 0, 0, 0, 0, 116, 108, 116, 122 }),
				MakeDrumTrack16(kRide,    { 82, 0, 92, 0, 82, 0, 92, 0, 84, 0, 94, 0, 96, 100, 104, 108 }),
				MakeDrumTrack16(kCrash,   { 104, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 })
			);
			pack.fills[2].riff = MakeMelodic16({
				MakeStep(0, 0, 112, 2), Rest(), MakeStep(2, 0, 104, 1), Rest(),
				MakeStep(4, 0, 108, 2), Rest(), MakeStep(6, 0, 104, 1), Rest(),
				MakeStep(0, 1, 112, 1, true), MakeStep(2, 1, 110, 1), MakeStep(4, 1, 114, 1), MakeStep(0, 1, 110, 1),
				MakeStep(5, 0, 112, 1), MakeStep(6, 0, 114, 1), MakeStep(0, 1, 118, 1, true), MakeStep(4, 1, 120, 1, true)
			});

			// Combinatorial pools
			pack.defaultHalfTimeFeel = false;
			pack.drumPool[0] = pack.sections[static_cast<size_t>(SongSection::MainGroove)].drums;
			pack.drumPool[1] = pack.sections[static_cast<size_t>(SongSection::EvolutionA)].drums;
			pack.drumPool[2] = pack.sections[static_cast<size_t>(SongSection::EvolutionB)].drums;
			pack.drumPool[3] = MakeKit5(
				MakeDrumTrack16(kKick,      { 125, 0, 0, 0, 118, 0, 0, 0, 122, 0, 0, 62, 118, 0, 0, 0 }),
				MakeDrumTrack16(kClap,      { 0, 0, 0, 0, 112, 0, 0, 46, 0, 0, 0, 0, 114, 0, 0, 52 }),
				MakeDrumTrack16(kClosedHat, { 62, 48, 86, 54, 62, 48, 86, 54, 62, 48, 86, 54, 62, 48, 92, 60 }),
				MakeDrumTrack16(kOpenHat,   { 0, 0, 90, 0, 0, 0, 88, 0, 0, 0, 90, 0, 0, 0, 94, 0 }),
				MakeDrumTrack16(kRimshot,   { 0, 70, 0, 0, 0, 0, 76, 0, 0, 72, 0, 0, 0, 76, 0, 68 })
			);

			pack.bassPool[0] = pack.sections[static_cast<size_t>(SongSection::MainGroove)].bass;
			pack.bassPool[1] = pack.sections[static_cast<size_t>(SongSection::EvolutionA)].bass;
			pack.bassPool[2] = pack.sections[static_cast<size_t>(SongSection::EvolutionB)].bass;
			pack.bassPool[3] = MakeMelodic16({
				MakeStep(0, 0, 110, 2, true), Rest(), MakeStep(4, 0, 96, 1), MakeStep(0, 1, 102, 1),
				Rest(), MakeStep(2, 0, 94, 1), MakeStep(4, 0, 100, 2), Rest(),
				MakeStep(0, 0, 108, 2), Rest(), MakeStep(5, 0, 98, 1), MakeStep(4, 0, 94, 1),
				MakeStep(2, 0, 96, 1), Rest(), MakeStep(0, 1, 104, 2, true), Rest()
			});

			pack.leadPool[0] = pack.sections[static_cast<size_t>(SongSection::MainGroove)].lead;
			pack.leadPool[1] = pack.sections[static_cast<size_t>(SongSection::EvolutionA)].lead;
			pack.leadPool[2] = pack.sections[static_cast<size_t>(SongSection::EvolutionB)].lead;
			pack.leadPool[3] = MakeMelodic16({
				MakeStep(0, 1, 92, 2, true), MakeStep(2, 1, 88, 1), MakeStep(4, 1, 94, 2), Rest(),
				MakeStep(2, 1, 88, 1), MakeStep(0, 1, 86, 2), MakeStep(6, 0, 84, 1), Rest(),
				MakeStep(4, 0, 90, 2), MakeStep(6, 0, 88, 1), MakeStep(0, 1, 94, 2, true), Rest(),
				MakeStep(4, 1, 96, 2, true), Rest(), MakeStep(2, 1, 90, 2), Rest()
			});

			pack.progPool[0] = pack.sections[static_cast<size_t>(SongSection::MainGroove)].progression;
			pack.progPool[1] = pack.sections[static_cast<size_t>(SongSection::EvolutionA)].progression;
			pack.progPool[2] = pack.sections[static_cast<size_t>(SongSection::EvolutionB)].progression;
			pack.progPool[3] = MakeProg({ 5, 2, 6, 0, 0, 0, 0, 0 }, 4, 2);

			// Breakdown 0: Lush melodic tension + orchestral string swell -> euphoric drop
			pack.breakdowns[0].tension = pack.sections[static_cast<size_t>(SongSection::BreakdownTension)];
			pack.breakdowns[0].drop = pack.sections[static_cast<size_t>(SongSection::BreakdownDrop)];
			pack.breakdowns[0].orchestralFocus = true;
			pack.breakdowns[0].doubleBassDrop = false;

			// Breakdown 1: Percussive rim/hat buildup -> driving progressive trance-house drop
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
			pack.breakdowns[1].orchestralFocus = false;
			pack.breakdowns[1].doubleBassDrop = false;

			// Breakdown 2: Floating atmospheric tension -> soaring anthem drop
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
			pack.breakdowns[2].doubleBassDrop = false;

			return pack;
		}

		GenrePack BuildDubstepPack() noexcept {
			GenrePack pack{};
			pack.id = GenreId::Dubstep;
			pack.name = "DUBSTEP";
			pack.bpm = 140.0;
			pack.defaultKey = Key{ PitchClass::E, ScaleType::Phrygian };
			pack.breakdownTensionBars = 2;
			pack.breakdownDropBars = 6;

			// 0: MainGroove - heavy half-time (kick 0/10, snare 8) + syncopated wobble bass stabs
			{
				SectionArrangement& s = pack.sections[static_cast<size_t>(SongSection::MainGroove)];
				s.drums = MakeKit4(
					MakeDrumTrack16(kKick,      { 127, 0, 0, 0, 0, 0, 0, 0, 0, 0, 118, 0, 0, 0, 0, 0 }),
					MakeDrumTrack16(kSnare,     { 0, 0, 0, 0, 0, 0, 0, 0, 126, 0, 0, 0, 0, 0, 0, 56 }),
					MakeDrumTrack16(kClosedHat, { 84, 0, 62, 54, 82, 0, 0, 58, 86, 0, 62, 54, 82, 0, 68, 62 }),
					MakeDrumTrack16(kOpenHat,   { 0, 0, 0, 0, 0, 0, 88, 0, 0, 0, 0, 0, 0, 0, 92, 0 })
				);
				s.bass = MakeMelodic16({
					MakeStep(0, 0, 120, 4, true, false, WobbleRate::Quarter),
					Rest(), Rest(), Rest(),
					MakeStep(0, 0, 116, 4, false, false, WobbleRate::Eighth),
					Rest(), Rest(), Rest(),
					MakeStep(1, 0, 118, 4, true, false, WobbleRate::Quarter),
					Rest(), Rest(), Rest(),
					MakeStep(0, 0, 120, 2, true, false, WobbleRate::EighthTriplet),
					Rest(),
					MakeStep(4, 0, 114, 2, true, false, WobbleRate::Sixteenth),
					Rest()
				});
				s.lead = MakeMelodic16({
					MakeStep(0, 1, 90, 2), Rest(), Rest(), MakeStep(1, 1, 86, 2),
					Rest(), Rest(), MakeStep(4, 0, 84, 2), Rest(),
					MakeStep(0, 1, 88, 2), Rest(), Rest(), Rest(),
					MakeStep(1, 0, 86, 2), Rest(), MakeStep(6, 0, 82, 2), Rest()
				});
				s.progression = MakeProg({ 0, 5, 1, 0, 0, 0, 0, 0 }, 3, 2);
				s.halfTimeFeel = true;
				s.drumFillMode = 3;
				s.filterOpenness = 0.56f;
			}

			// 1: EvolutionA - call-and-response wobble chops
			{
				SectionArrangement& s = pack.sections[static_cast<size_t>(SongSection::EvolutionA)];
				s.drums = MakeKit5(
					MakeDrumTrack16(kKick,      { 127, 0, 0, 108, 0, 0, 0, 0, 0, 0, 120, 0, 0, 0, 0, 0 }),
					MakeDrumTrack16(kSnare,     { 0, 0, 0, 0, 0, 0, 0, 0, 127, 0, 0, 0, 0, 0, 64, 72 }),
					MakeDrumTrack16(kClosedHat, { 88, 56, 72, 58, 86, 56, 72, 58, 88, 56, 72, 58, 86, 56, 80, 68 }),
					MakeDrumTrack16(kOpenHat,   { 0, 0, 0, 0, 0, 0, 94, 0, 0, 0, 0, 0, 0, 0, 98, 0 }),
					MakeDrumTrack16(kCrash,     { 104, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 })
				);
				s.bass = MakeMelodic16({
					MakeStep(0, 0, 122, 3, true, false, WobbleRate::Eighth),
					Rest(), Rest(),
					MakeStep(1, 0, 116, 3, false, false, WobbleRate::EighthTriplet),
					Rest(), Rest(),
					MakeStep(0, 0, 118, 2, true, false, WobbleRate::Sixteenth),
					Rest(),
					MakeStep(0, 0, 120, 4, true, false, WobbleRate::Quarter),
					Rest(), Rest(), Rest(),
					MakeStep(4, 0, 118, 2, false, false, WobbleRate::EighthTriplet),
					Rest(),
					MakeStep(1, 0, 122, 2, true, false, WobbleRate::Sixteenth),
					Rest()
				});
				s.lead = MakeMelodic16({
					MakeStep(0, 1, 94, 1), Rest(), MakeStep(1, 1, 90, 1), Rest(),
					MakeStep(4, 1, 96, 2, true), Rest(), Rest(), Rest(),
					MakeStep(0, 1, 92, 1), Rest(), MakeStep(6, 0, 88, 1), Rest(),
					MakeStep(1, 1, 94, 2, true), Rest(), MakeStep(4, 0, 88, 2), Rest()
				});
				s.progression = MakeProg({ 0, 1, 5, 6, 0, 0, 0, 0 }, 4, 2);
				s.halfTimeFeel = true;
				s.drumFillMode = 3;
				s.filterOpenness = 0.72f;
			}

			// 2: EvolutionB - triplet growl groove
			{
				SectionArrangement& s = pack.sections[static_cast<size_t>(SongSection::EvolutionB)];
				s.drums = MakeKit5(
					MakeDrumTrack16(kKick,      { 127, 0, 0, 0, 0, 0, 112, 0, 0, 0, 0, 118, 0, 0, 0, 0 }),
					MakeDrumTrack16(kSnare,     { 0, 0, 0, 0, 0, 0, 0, 0, 127, 0, 0, 0, 0, 74, 0, 82 }),
					MakeDrumTrack16(kClosedHat, { 90, 60, 76, 62, 90, 60, 76, 62, 90, 60, 76, 62, 90, 60, 84, 72 }),
					MakeDrumTrack16(kRide,      { 82, 0, 0, 0, 82, 0, 0, 0, 82, 0, 0, 0, 82, 0, 86, 0 }),
					MakeDrumTrack16(kCrash,     { 108, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 })
				);
				s.bass = MakeMelodic16({
					MakeStep(0, 0, 122, 4, true, false, WobbleRate::EighthTriplet),
					Rest(), Rest(), Rest(),
					MakeStep(1, 0, 118, 2, true, false, WobbleRate::Sixteenth),
					Rest(),
					MakeStep(0, 0, 116, 2, false, false, WobbleRate::Eighth),
					Rest(),
					MakeStep(0, 0, 120, 4, true, false, WobbleRate::Eighth),
					Rest(), Rest(), Rest(),
					MakeStep(4, 0, 118, 2, true, false, WobbleRate::Sixteenth),
					Rest(),
					MakeStep(1, 0, 122, 2, true, false, WobbleRate::EighthTriplet),
					Rest()
				});
				s.lead = MakeMelodic16({
					MakeStep(1, 1, 96, 1, true), Rest(), MakeStep(0, 1, 90, 1), Rest(),
					MakeStep(4, 0, 88, 2), Rest(), MakeStep(6, 0, 92, 1), Rest(),
					MakeStep(0, 1, 96, 2, true), Rest(), Rest(), MakeStep(1, 0, 90, 1),
					MakeStep(4, 0, 92, 2), Rest(), MakeStep(1, 1, 96, 2, true), Rest()
				});
				s.progression = MakeProg({ 0, 6, 1, 0, 0, 0, 0, 0 }, 3, 2);
				s.halfTimeFeel = true;
				s.drumFillMode = 3;
				s.filterOpenness = 0.80f;
			}

			// 3: BreakdownTension - sparse atmospheric half-time ticks + eerie dark pad & echoing lead
			{
				SectionArrangement& s = pack.sections[static_cast<size_t>(SongSection::BreakdownTension)];
				s.drums = MakeKit2(
					MakeDrumTrack16(kRimshot,   { 78, 0, 0, 0, 0, 0, 0, 0, 82, 0, 0, 0, 0, 0, 88, 0 }),
					MakeDrumTrack16(kClosedHat, { 0, 0, 0, 0, 56, 0, 0, 0, 0, 0, 0, 0, 64, 0, 74, 82 })
				);
				s.bass = MakeMelodic16({
					MakeStep(0, 0, 84, 12, false, false, WobbleRate::Quarter),
					Rest(), Rest(), Rest(),
					Rest(), Rest(), Rest(), Rest(),
					Rest(), Rest(), Rest(), Rest(),
					Rest(), Rest(), Rest(), Rest()
				});
				s.lead = MakeMelodic16({
					MakeStep(0, 1, 88, 3), Rest(), Rest(), Rest(),
					Rest(), Rest(), MakeStep(1, 1, 84, 3), Rest(),
					Rest(), Rest(), MakeStep(4, 0, 82, 3), Rest(),
					Rest(), Rest(), MakeStep(1, 1, 90, 2, true), Rest()
				});
				s.progression = MakeProg({ 0, 1, 0, 0, 0, 0, 0, 0 }, 2, 1);
				s.halfTimeFeel = true;
				s.drumFillMode = 1;
				s.filterOpenness = 0.22f;
			}

			// 4: BreakdownDrop - brutal half-time kick+snare slam + 1/4, 1/8, 1/8T, 1/16 wobble bass patterns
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
					MakeStep(0, 0, 126, 4, true, false, WobbleRate::Quarter),
					Rest(), Rest(), Rest(),
					MakeStep(0, 0, 124, 4, true, false, WobbleRate::Eighth),
					Rest(), Rest(), Rest(),
					MakeStep(1, 0, 126, 4, true, false, WobbleRate::EighthTriplet),
					Rest(), Rest(), Rest(),
					MakeStep(0, 0, 126, 2, true, false, WobbleRate::Sixteenth),
					Rest(),
					MakeStep(4, 0, 124, 2, true, false, WobbleRate::Sixteenth),
					Rest()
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

			// 4 selectable arp motifs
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
				MakeStep(4, 1, 102, 1, true), MakeStep(1, 1, 96, 1), MakeStep(0, 1, 94, 1),
				MakeStep(4, 1, 102, 1, true), MakeStep(1, 1, 96, 1), MakeStep(0, 1, 94, 1),
				MakeStep(6, 0, 98, 1), MakeStep(4, 0, 92, 1), MakeStep(1, 0, 96, 1),
				MakeStep(4, 1, 104, 1, true), MakeStep(1, 1, 98, 1), MakeStep(0, 1, 96, 1),
				MakeStep(1, 1, 102, 1), MakeStep(0, 1, 96, 1), MakeStep(4, 0, 98, 1), MakeStep(1, 0, 100, 1)
			});
			pack.arpMotifs[3] = MakeMelodic16({
				MakeStep(0, 1, 104, 1, true), Rest(), MakeStep(4, 1, 100, 1), MakeStep(1, 1, 96, 1),
				Rest(), MakeStep(0, 1, 98, 1), MakeStep(6, 0, 94, 1), Rest(),
				MakeStep(1, 1, 106, 1, true), Rest(), MakeStep(4, 0, 96, 1), MakeStep(1, 0, 94, 1),
				MakeStep(0, 0, 98, 1), MakeStep(1, 0, 100, 1), MakeStep(4, 0, 102, 1), MakeStep(0, 1, 108, 1, true)
			});

			// 2 1-bar genre fills
			pack.fills[0].drums = MakeKit4(
				MakeDrumTrack16(kKick,  { 127, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 }),
				MakeDrumTrack16(kSnare, { 0, 0, 0, 0, 0, 0, 0, 0, 124, 0, 96, 0, 106, 112, 118, 126 }),
				MakeDrumTrack16(kCrash, { 116, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 }),
				MakeDrumTrack16(kClosedHat, { 88, 0, 72, 0, 88, 0, 72, 0, 0, 0, 0, 0, 0, 0, 0, 0 })
			);
			pack.fills[0].riff = MakeMelodic16({
				MakeStep(0, 0, 124, 4, true, false, WobbleRate::Eighth), Rest(), Rest(), Rest(),
				MakeStep(1, 0, 120, 4, true, false, WobbleRate::EighthTriplet), Rest(), Rest(), Rest(),
				MakeStep(0, 0, 122, 2, true, false, WobbleRate::Sixteenth), Rest(),
				MakeStep(1, 0, 122, 2, true, false, WobbleRate::Sixteenth), Rest(),
				MakeStep(4, 0, 124, 2, true, false, WobbleRate::Sixteenth), Rest(),
				MakeStep(1, 0, 126, 2, true, false, WobbleRate::Sixteenth), Rest()
			});

			pack.fills[1].drums = MakeKit4(
				MakeDrumTrack16(kKick,  { 127, 0, 0, 112, 0, 0, 114, 0, 0, 0, 0, 0, 118, 0, 122, 0 }),
				MakeDrumTrack16(kSnare, { 0, 0, 0, 0, 0, 0, 0, 0, 126, 0, 104, 0, 0, 114, 0, 126 }),
				MakeDrumTrack16(kRimshot, { 0, 0, 0, 0, 0, 0, 0, 0, 0, 92, 0, 98, 0, 0, 0, 0 }),
				MakeDrumTrack16(kCrash, { 114, 0, 0, 0, 0, 0, 0, 0, 108, 0, 0, 0, 0, 0, 0, 0 })
			);
			pack.fills[1].riff = MakeMelodic16({
				MakeStep(0, 0, 122, 3, true, false, WobbleRate::Quarter), Rest(), Rest(),
				MakeStep(1, 0, 118, 3, false, false, WobbleRate::Eighth), Rest(), Rest(),
				MakeStep(4, 0, 120, 2, true, false, WobbleRate::EighthTriplet), Rest(),
				MakeStep(0, 0, 124, 4, true, false, WobbleRate::Sixteenth), Rest(), Rest(), Rest(),
				MakeStep(1, 0, 124, 2, true, false, WobbleRate::Sixteenth), Rest(),
				MakeStep(4, 0, 126, 2, true, false, WobbleRate::Sixteenth), Rest()
			});

			pack.fills[2].drums = MakeKit4(
				MakeDrumTrack16(kKick,  { 127, 0, 0, 0, 0, 0, 116, 0, 0, 0, 118, 0, 0, 0, 124, 0 }),
				MakeDrumTrack16(kSnare, { 0, 0, 0, 0, 0, 0, 0, 0, 126, 110, 0, 114, 120, 122, 125, 127 }),
				MakeDrumTrack16(kOpenHat, { 0, 0, 96, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 }),
				MakeDrumTrack16(kCrash, { 116, 0, 0, 0, 0, 0, 0, 0, 112, 0, 0, 0, 0, 0, 0, 0 })
			);
			pack.fills[2].riff = MakeMelodic16({
				MakeStep(0, 0, 124, 2, true, false, WobbleRate::Sixteenth), Rest(),
				MakeStep(4, 0, 120, 2, true, false, WobbleRate::Eighth), Rest(),
				MakeStep(1, 0, 122, 4, true, false, WobbleRate::EighthTriplet), Rest(), Rest(), Rest(),
				MakeStep(0, 0, 126, 4, true, false, WobbleRate::Sixteenth), Rest(), Rest(), Rest(),
				MakeStep(6, 0, 124, 2, true, false, WobbleRate::Eighth), Rest(),
				MakeStep(1, 0, 126, 2, true, false, WobbleRate::Sixteenth), Rest()
			});

			// Combinatorial pools
			pack.defaultHalfTimeFeel = true;
			pack.drumPool[0] = pack.sections[static_cast<size_t>(SongSection::MainGroove)].drums;
			pack.drumPool[1] = pack.sections[static_cast<size_t>(SongSection::EvolutionA)].drums;
			pack.drumPool[2] = pack.sections[static_cast<size_t>(SongSection::EvolutionB)].drums;
			pack.drumPool[3] = MakeKit5(
				MakeDrumTrack16(kKick,      { 127, 0, 0, 110, 0, 0, 0, 0, 0, 0, 122, 0, 0, 112, 0, 0 }),
				MakeDrumTrack16(kSnare,     { 0, 0, 0, 0, 0, 0, 0, 0, 127, 0, 0, 0, 0, 0, 76, 88 }),
				MakeDrumTrack16(kClosedHat, { 92, 62, 82, 66, 92, 62, 82, 66, 92, 62, 82, 66, 92, 68, 88, 74 }),
				MakeDrumTrack16(kOpenHat,   { 0, 0, 0, 0, 0, 0, 96, 0, 0, 0, 0, 0, 0, 0, 102, 0 }),
				MakeDrumTrack16(kRide,      { 86, 0, 0, 0, 86, 0, 0, 0, 86, 0, 0, 0, 86, 0, 0, 0 })
			);

			pack.bassPool[0] = pack.sections[static_cast<size_t>(SongSection::MainGroove)].bass;
			pack.bassPool[1] = pack.sections[static_cast<size_t>(SongSection::EvolutionA)].bass;
			pack.bassPool[2] = pack.sections[static_cast<size_t>(SongSection::EvolutionB)].bass;
			pack.bassPool[3] = MakeMelodic16({
				MakeStep(0, 0, 124, 2, true, false, WobbleRate::Sixteenth), Rest(),
				MakeStep(1, 0, 120, 2, true, false, WobbleRate::EighthTriplet), Rest(),
				MakeStep(0, 0, 122, 4, true, false, WobbleRate::Eighth), Rest(), Rest(), Rest(),
				MakeStep(4, 0, 124, 3, true, false, WobbleRate::Sixteenth), Rest(), Rest(),
				MakeStep(1, 0, 122, 3, false, false, WobbleRate::EighthTriplet), Rest(), Rest(),
				MakeStep(6, 0, 120, 2, true, false, WobbleRate::Quarter), Rest()
			});

			pack.leadPool[0] = pack.sections[static_cast<size_t>(SongSection::MainGroove)].lead;
			pack.leadPool[1] = pack.sections[static_cast<size_t>(SongSection::EvolutionA)].lead;
			pack.leadPool[2] = pack.sections[static_cast<size_t>(SongSection::EvolutionB)].lead;
			pack.leadPool[3] = MakeMelodic16({
				MakeStep(0, 1, 96, 2, true), MakeStep(4, 1, 94, 1), MakeStep(1, 1, 98, 2), Rest(),
				Rest(), MakeStep(6, 0, 92, 2), MakeStep(4, 0, 90, 2), Rest(),
				MakeStep(0, 1, 98, 2, true), Rest(), MakeStep(1, 1, 96, 1), MakeStep(4, 1, 100, 2, true),
				Rest(), MakeStep(1, 1, 94, 1), MakeStep(0, 1, 96, 2), Rest()
			});

			pack.progPool[0] = pack.sections[static_cast<size_t>(SongSection::MainGroove)].progression;
			pack.progPool[1] = pack.sections[static_cast<size_t>(SongSection::EvolutionA)].progression;
			pack.progPool[2] = pack.sections[static_cast<size_t>(SongSection::EvolutionB)].progression;
			pack.progPool[3] = MakeProg({ 0, 3, 5, 1, 0, 0, 0, 0 }, 4, 2);

			// Breakdown 0: Eerie half-time tension -> classic brutal wobble drop
			pack.breakdowns[0].tension = pack.sections[static_cast<size_t>(SongSection::BreakdownTension)];
			pack.breakdowns[0].drop = pack.sections[static_cast<size_t>(SongSection::BreakdownDrop)];
			pack.breakdowns[0].orchestralFocus = false;
			pack.breakdowns[0].doubleBassDrop = false;

			// Breakdown 1: Snare-roll tension -> triplet growl storm drop
			pack.breakdowns[1].tension = pack.breakdowns[0].tension;
			pack.breakdowns[1].tension.drums = MakeKit2(
				MakeDrumTrack16(kSnare,     { 0, 0, 0, 0, 0, 0, 0, 0, 92, 0, 0, 0, 104, 108, 114, 122 }),
				MakeDrumTrack16(kRimshot,   { 82, 0, 0, 0, 86, 0, 0, 0, 0, 0, 96, 0, 0, 0, 0, 0 })
			);
			pack.breakdowns[1].tension.lead = pack.leadPool[3];

			pack.breakdowns[1].drop = pack.breakdowns[0].drop;
			pack.breakdowns[1].drop.drums = pack.drumPool[2];
			pack.breakdowns[1].drop.bass = pack.bassPool[2];
			pack.breakdowns[1].drop.progression = pack.progPool[1];
			pack.breakdowns[1].orchestralFocus = false;
			pack.breakdowns[1].doubleBassDrop = false;

			// Breakdown 2: Dark cinematic tension -> relentless 16th-wobble double-kick drop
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
			pack.breakdowns[2].orchestralFocus = false;
			pack.breakdowns[2].doubleBassDrop = false;

			return pack;
		}

		GenrePack BuildGrooveMetalPack() noexcept {
			GenrePack pack{};
			pack.id = GenreId::GrooveMetal;
			pack.name = "GROOVE METAL";
			pack.bpm = 126.0;
			pack.defaultKey = Key{ PitchClass::D, ScaleType::Phrygian };
			pack.breakdownTensionBars = 2;
			pack.breakdownDropBars = 6;

			// 0: MainGroove - Lamb of God inspired syncopated palm-mute chugs + open accented power chords
			{
				SectionArrangement& s = pack.sections[static_cast<size_t>(SongSection::MainGroove)];
				s.drums = MakeKit5(
					MakeDrumTrack16(kKick,  { 126, 0, 114, 118, 0, 0, 116, 0, 124, 0, 114, 118, 0, 0, 120, 108 }),
					MakeDrumTrack16(kSnare, { 0, 0, 0, 0, 124, 0, 0, 0, 0, 0, 0, 0, 126, 0, 0, 58 }),
					MakeDrumTrack16(kRide,  { 94, 0, 82, 0, 96, 0, 82, 0, 94, 0, 82, 0, 96, 0, 84, 0 }),
					MakeDrumTrack16(kCrash, { 114, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 }),
					MakeDrumTrack16(kClosedHat, { 0, 56, 0, 62, 0, 56, 0, 62, 0, 56, 0, 62, 0, 56, 0, 68 })
				);
				// 0-0-0-1-0-3-0-0 chug feel: tight palm-mutes + open power chord accents
				s.bass = MakeMelodic16({
					MakeStep(0, 0, 118, 1, true,  true),
					Rest(),
					MakeStep(0, 0, 108, 1, false, true),
					MakeStep(0, 0, 114, 1, true,  true),
					MakeStep(1, 0, 124, 2, true,  false),
					Rest(),
					MakeStep(0, 0, 112, 1, false, true),
					Rest(),
					MakeStep(3, 0, 124, 2, true,  false),
					Rest(),
					MakeStep(0, 0, 110, 1, false, true),
					MakeStep(0, 0, 114, 1, true,  true),
					MakeStep(6, 0, 122, 2, true,  false),
					Rest(),
					MakeStep(0, 0, 114, 1, true,  true),
					MakeStep(1, 0, 112, 1, false, true)
				});
				s.lead = MakeMelodic16({
					MakeStep(0, 1, 98, 2, true), Rest(), Rest(), MakeStep(1, 1, 94, 1),
					MakeStep(4, 1, 102, 2, true), Rest(), Rest(), Rest(),
					MakeStep(3, 1, 96, 2), Rest(), Rest(), MakeStep(1, 1, 92, 1),
					MakeStep(0, 1, 98, 2, true), Rest(), MakeStep(4, 0, 94, 2), Rest()
				});
				s.progression = MakeProg({ 0, 1, 6, 0, 0, 0, 0, 0 }, 3, 2);
				s.halfTimeFeel = false;
				s.drumFillMode = 2;
				s.filterOpenness = 0.74f;
			}

			// 1: EvolutionA - galloping triple-kick bursts + Phrygian chug/ring contrast
			{
				SectionArrangement& s = pack.sections[static_cast<size_t>(SongSection::EvolutionA)];
				s.drums = MakeKit5(
					MakeDrumTrack16(kKick,  { 126, 110, 118, 0, 0, 0, 122, 108, 124, 0, 116, 112, 0, 0, 120, 110 }),
					MakeDrumTrack16(kSnare, { 0, 0, 0, 0, 126, 0, 0, 0, 0, 0, 0, 0, 127, 0, 62, 0 }),
					MakeDrumTrack16(kCrash, { 116, 0, 0, 0, 0, 0, 0, 0, 108, 0, 0, 0, 0, 0, 0, 0 }),
					MakeDrumTrack16(kRide,  { 0, 0, 88, 0, 94, 0, 88, 0, 0, 0, 88, 0, 94, 0, 88, 0 }),
					MakeDrumTrack16(kOpenHat, { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 92, 0 })
				);
				s.bass = MakeMelodic16({
					MakeStep(0, 0, 120, 1, true,  true),
					MakeStep(0, 0, 104, 1, false, true),
					MakeStep(0, 0, 114, 1, true,  true),
					Rest(),
					MakeStep(1, 0, 124, 2, true,  false),
					Rest(),
					MakeStep(0, 0, 114, 1, false, true),
					MakeStep(0, 0, 104, 1, false, true),
					MakeStep(0, 0, 120, 1, true,  true),
					Rest(),
					MakeStep(5, 0, 122, 2, true,  false),
					Rest(),
					MakeStep(4, 0, 124, 2, true,  false),
					Rest(),
					MakeStep(0, 0, 116, 1, true,  true),
					MakeStep(1, 0, 118, 1, true,  true)
				});
				s.lead = MakeMelodic16({
					MakeStep(0, 1, 102, 1, true), MakeStep(1, 1, 96, 1), MakeStep(4, 1, 104, 2, true), Rest(),
					MakeStep(5, 1, 100, 1), MakeStep(4, 1, 96, 1), MakeStep(1, 1, 98, 2), Rest(),
					MakeStep(0, 1, 100, 1), MakeStep(4, 0, 94, 1), MakeStep(5, 0, 98, 2, true), Rest(),
					MakeStep(4, 0, 96, 1), MakeStep(1, 0, 98, 1), MakeStep(0, 1, 104, 2, true), Rest()
				});
				s.progression = MakeProg({ 0, 5, 1, 6, 0, 0, 0, 0 }, 4, 2);
				s.halfTimeFeel = false;
				s.drumFillMode = 2;
				s.filterOpenness = 0.82f;
			}

			// 2: EvolutionB - angular syncopated groove riff + displaced snare
			{
				SectionArrangement& s = pack.sections[static_cast<size_t>(SongSection::EvolutionB)];
				s.drums = MakeKit4(
					MakeDrumTrack16(kKick,  { 127, 0, 114, 0, 118, 0, 116, 112, 0, 118, 0, 0, 122, 110, 0, 116 }),
					MakeDrumTrack16(kSnare, { 0, 0, 0, 0, 124, 0, 0, 0, 0, 0, 122, 0, 127, 0, 0, 68 }),
					MakeDrumTrack16(kCrash, { 116, 0, 0, 0, 0, 0, 0, 0, 0, 0, 112, 0, 0, 0, 0, 0 }),
					MakeDrumTrack16(kRide,  { 92, 0, 88, 0, 92, 0, 88, 0, 92, 0, 0, 0, 94, 0, 90, 0 })
				);
				s.bass = MakeMelodic16({
					MakeStep(0, 0, 122, 1, true,  true),
					Rest(),
					MakeStep(0, 0, 112, 1, false, true),
					MakeStep(1, 0, 122, 1, true,  false),
					MakeStep(0, 0, 114, 1, false, true),
					Rest(),
					MakeStep(0, 0, 116, 1, true,  true),
					MakeStep(0, 0, 108, 1, false, true),
					MakeStep(3, 0, 124, 2, true,  false),
					Rest(),
					MakeStep(1, 0, 124, 2, true,  false),
					Rest(),
					MakeStep(0, 0, 118, 1, true,  true),
					MakeStep(0, 0, 108, 1, false, true),
					MakeStep(6, 0, 122, 1, true,  false),
					MakeStep(0, 0, 114, 1, true,  true)
				});
				s.lead = MakeMelodic16({
					MakeStep(0, 1, 102, 1), MakeStep(4, 1, 106, 1, true), MakeStep(1, 1, 96, 1), MakeStep(0, 1, 94, 1),
					MakeStep(3, 1, 102, 1), MakeStep(1, 1, 96, 1), MakeStep(0, 1, 98, 1), MakeStep(6, 0, 92, 1),
					MakeStep(4, 1, 106, 2, true), Rest(), MakeStep(1, 1, 100, 2, true), Rest(),
					MakeStep(0, 1, 100, 1), MakeStep(1, 1, 98, 1), MakeStep(4, 1, 104, 1), MakeStep(6, 0, 96, 1)
				});
				s.progression = MakeProg({ 0, 3, 1, 0, 0, 0, 0, 0 }, 3, 2);
				s.halfTimeFeel = false;
				s.drumFillMode = 2;
				s.filterOpenness = 0.88f;
			}

			// 3: BreakdownTension - CRUSHING HALF-TIME CHUG BREAKDOWN (heavy syncopated kick + crash/china locked to palm-mutes)
			{
				SectionArrangement& s = pack.sections[static_cast<size_t>(SongSection::BreakdownTension)];
				s.drums = MakeKit4(
					MakeDrumTrack16(kKick,  { 127, 116, 0, 122, 0, 0, 124, 0, 0, 0, 126, 116, 0, 0, 124, 0 }),
					MakeDrumTrack16(kSnare, { 0, 0, 0, 0, 0, 0, 0, 0, 127, 0, 0, 0, 0, 0, 0, 0 }),
					MakeDrumTrack16(kCrash, { 120, 0, 0, 0, 112, 0, 0, 0, 122, 0, 0, 0, 114, 0, 0, 0 }),
					MakeDrumTrack16(kRide,  { 0, 0, 82, 0, 0, 0, 84, 0, 0, 0, 84, 0, 0, 0, 88, 0 })
				);
				s.bass = MakeMelodic16({
					MakeStep(0, 0, 126, 1, true,  true),
					MakeStep(0, 0, 114, 1, false, true),
					Rest(),
					MakeStep(0, 0, 124, 1, true,  true),
					Rest(),
					Rest(),
					MakeStep(0, 0, 124, 1, true,  true),
					Rest(),
					MakeStep(1, 0, 126, 2, true,  false),
					Rest(),
					MakeStep(0, 0, 126, 1, true,  true),
					MakeStep(0, 0, 114, 1, false, true),
					Rest(),
					Rest(),
					MakeStep(0, 0, 124, 2, true,  true),
					Rest()
				});
				s.lead = MakeMelodic16({
					MakeStep(0, 1, 98, 2, true), Rest(), Rest(), MakeStep(0, 1, 92, 1),
					Rest(), Rest(), Rest(), Rest(),
					MakeStep(1, 1, 102, 2, true), Rest(), Rest(), Rest(),
					Rest(), Rest(), MakeStep(0, 1, 94, 2), Rest()
				});
				s.progression = MakeProg({ 0, 1, 0, 0, 0, 0, 0, 0 }, 2, 1);
				s.halfTimeFeel = true;
				s.drumFillMode = 2;
				s.filterOpenness = 0.66f;
			}

			// 4: BreakdownDrop - relentless double-bass 16th-note kick run + driving snare + fast thrash/groove riff
			{
				SectionArrangement& s = pack.sections[static_cast<size_t>(SongSection::BreakdownDrop)];
				s.drums = MakeKit4(
					MakeDrumTrack16(kKick,  { 126, 110, 120, 108, 124, 110, 120, 108, 126, 110, 120, 108, 124, 112, 122, 114 }),
					MakeDrumTrack16(kSnare, { 0, 0, 0, 0, 127, 0, 0, 0, 0, 0, 0, 0, 127, 0, 96, 118 }),
					MakeDrumTrack16(kCrash, { 120, 0, 0, 0, 112, 0, 0, 0, 118, 0, 0, 0, 112, 0, 0, 0 }),
					MakeDrumTrack16(kRide,  { 0, 0, 94, 0, 0, 0, 94, 0, 0, 0, 94, 0, 0, 0, 98, 0 })
				);
				s.bass = MakeMelodic16({
					MakeStep(0, 0, 124, 1, true,  true),
					MakeStep(0, 0, 108, 1, false, true),
					MakeStep(0, 0, 116, 1, false, true),
					MakeStep(1, 0, 124, 1, true,  false),
					MakeStep(0, 0, 120, 1, true,  true),
					MakeStep(0, 0, 108, 1, false, true),
					MakeStep(3, 0, 124, 1, true,  false),
					MakeStep(0, 0, 112, 1, false, true),
					MakeStep(0, 0, 124, 1, true,  true),
					MakeStep(0, 0, 110, 1, false, true),
					MakeStep(4, 0, 124, 1, true,  false),
					MakeStep(1, 0, 122, 1, false, false),
					MakeStep(0, 0, 122, 1, true,  true),
					MakeStep(0, 0, 110, 1, false, true),
					MakeStep(6, 0, 126, 2, true,  false),
					Rest()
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

			// 4 selectable arp motifs (twin-guitar Phrygian shred / pedal-tone runs)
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

			// 2 1-bar genre fills
			pack.fills[0].drums = MakeKit3(
				MakeDrumTrack16(kKick,  { 126, 112, 122, 112, 124, 0, 120, 112, 124, 114, 122, 114, 126, 116, 126, 118 }),
				MakeDrumTrack16(kSnare, { 0, 0, 0, 0, 124, 0, 0, 0, 0, 0, 108, 0, 114, 118, 124, 127 }),
				MakeDrumTrack16(kCrash, { 118, 0, 0, 0, 0, 0, 0, 0, 114, 0, 0, 0, 0, 0, 0, 0 })
			);
			pack.fills[0].riff = MakeMelodic16({
				MakeStep(0, 0, 124, 1, true,  true),
				MakeStep(0, 0, 112, 1, false, true),
				MakeStep(0, 0, 118, 1, true,  true),
				MakeStep(1, 0, 124, 1, true,  false),
				MakeStep(0, 0, 118, 1, true,  true),
				MakeStep(0, 0, 112, 1, false, true),
				MakeStep(3, 0, 124, 1, true,  false),
				MakeStep(4, 0, 122, 1, false, false),
				MakeStep(0, 0, 120, 1, true,  true),
				MakeStep(1, 0, 122, 1, true,  false),
				MakeStep(3, 0, 124, 1, true,  false),
				MakeStep(4, 0, 124, 1, true,  false),
				MakeStep(5, 0, 125, 1, true,  false),
				MakeStep(6, 0, 125, 1, true,  false),
				MakeStep(0, 1, 126, 1, true,  false),
				MakeStep(1, 1, 127, 1, true,  false)
			});

			pack.fills[1].drums = MakeKit3(
				MakeDrumTrack16(kKick,  { 126, 0, 118, 112, 0, 0, 120, 0, 124, 114, 0, 120, 0, 0, 124, 0 }),
				MakeDrumTrack16(kSnare, { 0, 0, 0, 0, 126, 0, 0, 108, 0, 0, 122, 0, 124, 120, 124, 127 }),
				MakeDrumTrack16(kCrash, { 120, 0, 0, 0, 0, 0, 0, 0, 116, 0, 0, 0, 118, 0, 0, 0 })
			);
			pack.fills[1].riff = MakeMelodic16({
				MakeStep(0, 0, 124, 1, true, true), Rest(), MakeStep(0, 0, 118, 1, true, true), MakeStep(0, 0, 112, 1, false, true),
				MakeStep(6, 0, 124, 2, true, false), Rest(), MakeStep(4, 0, 122, 1, true, false), Rest(),
				MakeStep(3, 0, 124, 1, true, false), MakeStep(1, 0, 124, 1, true, false), MakeStep(0, 0, 122, 1, true, true), MakeStep(0, 0, 114, 1, false, true),
				MakeStep(1, 0, 126, 2, true, false), Rest(), MakeStep(0, 0, 127, 2, true, false), Rest()
			});

			pack.fills[2].drums = MakeKit3(
				MakeDrumTrack16(kKick,  { 127, 112, 0, 120, 124, 0, 116, 110, 126, 0, 118, 112, 0, 0, 126, 118 }),
				MakeDrumTrack16(kSnare, { 0, 0, 110, 0, 126, 0, 0, 0, 0, 116, 0, 0, 124, 118, 124, 127 }),
				MakeDrumTrack16(kCrash, { 120, 0, 0, 0, 0, 0, 0, 0, 116, 0, 0, 0, 0, 0, 0, 0 })
			);
			pack.fills[2].riff = MakeMelodic16({
				MakeStep(0, 0, 124, 1, true, true), MakeStep(0, 0, 114, 1, false, true), MakeStep(1, 0, 124, 2, true, false), Rest(),
				MakeStep(0, 0, 120, 1, true, true), MakeStep(3, 0, 124, 1, true, false), MakeStep(4, 0, 124, 2, true, false), Rest(),
				MakeStep(0, 0, 122, 1, true, true), MakeStep(1, 0, 122, 1, false, false), MakeStep(4, 0, 124, 1, true, false), MakeStep(5, 0, 124, 1, true, false),
				MakeStep(6, 0, 126, 2, true, false), Rest(), MakeStep(0, 1, 127, 2, true, false), Rest()
			});

			// Combinatorial pools
			pack.defaultHalfTimeFeel = false;
			pack.drumPool[0] = pack.sections[static_cast<size_t>(SongSection::MainGroove)].drums;
			pack.drumPool[1] = pack.sections[static_cast<size_t>(SongSection::EvolutionA)].drums;
			pack.drumPool[2] = pack.sections[static_cast<size_t>(SongSection::EvolutionB)].drums;
			pack.drumPool[3] = MakeKit5(
				MakeDrumTrack16(kKick,  { 127, 0, 118, 0, 0, 116, 122, 0, 126, 0, 116, 118, 0, 0, 124, 114 }),
				MakeDrumTrack16(kSnare, { 0, 0, 0, 0, 126, 0, 0, 62, 0, 0, 0, 0, 127, 0, 112, 0 }),
				MakeDrumTrack16(kRide,  { 96, 0, 86, 0, 96, 0, 86, 0, 96, 0, 86, 0, 96, 0, 90, 0 }),
				MakeDrumTrack16(kCrash, { 118, 0, 0, 0, 0, 0, 0, 0, 112, 0, 0, 0, 0, 0, 0, 0 }),
				MakeDrumTrack16(kOpenHat, { 0, 0, 0, 0, 0, 0, 94, 0, 0, 0, 0, 0, 0, 0, 96, 0 })
			);

			pack.bassPool[0] = pack.sections[static_cast<size_t>(SongSection::MainGroove)].bass;
			pack.bassPool[1] = pack.sections[static_cast<size_t>(SongSection::EvolutionA)].bass;
			pack.bassPool[2] = pack.sections[static_cast<size_t>(SongSection::EvolutionB)].bass;
			pack.bassPool[3] = MakeMelodic16({
				MakeStep(0, 0, 124, 1, true,  true),
				MakeStep(0, 0, 110, 1, false, true),
				MakeStep(1, 0, 124, 2, true,  false),
				Rest(),
				MakeStep(0, 0, 118, 1, true,  true),
				MakeStep(0, 0, 110, 1, false, true),
				MakeStep(4, 0, 124, 2, true,  false),
				Rest(),
				MakeStep(0, 0, 122, 1, true,  true),
				MakeStep(3, 0, 122, 1, true,  false),
				MakeStep(1, 0, 124, 2, true,  false),
				Rest(),
				MakeStep(6, 0, 122, 1, true,  false),
				MakeStep(0, 0, 116, 1, true,  true),
				MakeStep(1, 0, 124, 2, true,  false),
				Rest()
			});

			pack.leadPool[0] = pack.sections[static_cast<size_t>(SongSection::MainGroove)].lead;
			pack.leadPool[1] = pack.sections[static_cast<size_t>(SongSection::EvolutionA)].lead;
			pack.leadPool[2] = pack.sections[static_cast<size_t>(SongSection::EvolutionB)].lead;
			// Singing sustained lead-guitar motif for amp-modeled bend + vibrato
			pack.leadPool[3] = MakeMelodic16({
				MakeStep(0, 1, 108, 3, true), Rest(), Rest(), MakeStep(1, 1, 100, 1),
				MakeStep(4, 1, 112, 4, true), Rest(), Rest(), Rest(),
				MakeStep(5, 1, 106, 2, true), Rest(), MakeStep(4, 1, 102, 2), Rest(),
				MakeStep(1, 1, 108, 3, true), Rest(), Rest(), MakeStep(0, 1, 104, 1)
			});

			pack.progPool[0] = pack.sections[static_cast<size_t>(SongSection::MainGroove)].progression;
			pack.progPool[1] = pack.sections[static_cast<size_t>(SongSection::EvolutionA)].progression;
			pack.progPool[2] = pack.sections[static_cast<size_t>(SongSection::EvolutionB)].progression;
			pack.progPool[3] = MakeProg({ 0, 6, 3, 1, 0, 0, 0, 0 }, 4, 2);

			// Breakdown 0: Half-time crushing chug -> relentless 16th double-bass drop
			pack.breakdowns[0].tension = pack.sections[static_cast<size_t>(SongSection::BreakdownTension)];
			pack.breakdowns[0].drop = pack.sections[static_cast<size_t>(SongSection::BreakdownDrop)];
			pack.breakdowns[0].orchestralFocus = false;
			pack.breakdowns[0].doubleBassDrop = true;

			// Breakdown 1: Dark orchestral choir/timpani tension -> syncopated djent-groove drop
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
			pack.breakdowns[1].doubleBassDrop = false;

			// Breakdown 2: Gallop snare-build tension -> soaring melodic shred + double-bass drop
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
			pack.breakdowns[2].orchestralFocus = false;
			pack.breakdowns[2].doubleBassDrop = true;

			return pack;
		}

		GenrePack BuildSymphonicMetalPack() noexcept {
			GenrePack pack{};
			pack.id = GenreId::SymphonicMetal;
			pack.name = "SYMPHONIC METAL";
			pack.bpm = 136.0;
			pack.defaultKey = Key{ PitchClass::D, ScaleType::HarmonicMinor };
			pack.breakdownTensionBars = 2;
			pack.breakdownDropBars = 6;
			pack.defaultHalfTimeFeel = false;

			// Drum Pool 0..3 (Advent Children / One-Winged Angel inspired metal + war drums)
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

			// Bass / Rhythm Guitar Pool 0..3 (Harmonic minor chugs + neo-classical pedal leaps)
			pack.bassPool[0] = MakeMelodic16({
				MakeStep(0, 0, 122, 1, true,  true),
				MakeStep(0, 0, 108, 1, false, true),
				MakeStep(0, 0, 116, 1, true,  true),
				MakeStep(5, 0, 124, 2, true,  false),
				Rest(),
				MakeStep(0, 0, 114, 1, false, true),
				MakeStep(4, 0, 124, 2, true,  false),
				Rest(),
				MakeStep(0, 0, 122, 1, true,  true),
				MakeStep(0, 0, 110, 1, false, true),
				MakeStep(6, 0, 124, 2, true,  false),
				Rest(),
				MakeStep(5, 0, 122, 1, true,  false),
				MakeStep(4, 0, 122, 1, true,  false),
				MakeStep(0, 0, 118, 1, true,  true),
				MakeStep(6, 0, 116, 1, false, true)
			});
			pack.bassPool[1] = MakeMelodic16({
				MakeStep(0, 0, 124, 1, true,  true),
				MakeStep(0, 0, 112, 1, false, true),
				MakeStep(0, 0, 118, 1, true,  true),
				MakeStep(0, 0, 112, 1, false, true),
				MakeStep(4, 0, 124, 2, true,  false),
				Rest(),
				MakeStep(0, 0, 116, 1, false, true),
				MakeStep(0, 0, 112, 1, false, true),
				MakeStep(5, 0, 124, 2, true,  false),
				Rest(),
				MakeStep(6, 0, 126, 2, true,  false),
				Rest(),
				MakeStep(4, 0, 124, 1, true,  false),
				MakeStep(2, 0, 120, 1, false, false),
				MakeStep(0, 0, 122, 1, true,  true),
				MakeStep(6, 0, 120, 1, true,  true)
			});
			pack.bassPool[2] = MakeMelodic16({
				MakeStep(0, 0, 124, 2, true,  false), Rest(),
				MakeStep(0, 0, 116, 1, false, true), MakeStep(0, 0, 120, 1, true,  true),
				MakeStep(6, 0, 124, 2, true,  false), Rest(),
				MakeStep(5, 0, 122, 2, true,  false), Rest(),
				MakeStep(4, 0, 124, 2, true,  false), Rest(),
				MakeStep(0, 0, 118, 1, true,  true), MakeStep(0, 0, 112, 1, false, true),
				MakeStep(2, 0, 122, 1, true,  false), MakeStep(4, 0, 122, 1, true,  false),
				MakeStep(5, 0, 124, 1, true,  false), MakeStep(6, 0, 126, 1, true,  false)
			});
			pack.bassPool[3] = MakeMelodic16({
				MakeStep(0, 0, 122, 1, true,  true), MakeStep(0, 1, 120, 1, true, false),
				MakeStep(0, 0, 114, 1, false, true), MakeStep(5, 0, 124, 1, true, false),
				MakeStep(0, 0, 118, 1, true,  true), MakeStep(4, 0, 124, 1, true, false),
				MakeStep(0, 0, 114, 1, false, true), MakeStep(6, 0, 124, 1, true, false),
				MakeStep(0, 0, 122, 1, true,  true), MakeStep(0, 1, 120, 1, true, false),
				MakeStep(5, 0, 122, 1, true,  false), MakeStep(4, 0, 122, 1, true, false),
				MakeStep(2, 0, 120, 1, false, false), MakeStep(4, 0, 122, 1, true, false),
				MakeStep(6, 0, 126, 2, true,  false), Rest()
			});

			// Lead Pool 0..3 (Singing neo-classical guitar + string ostinato themes)
			pack.leadPool[0] = MakeMelodic16({
				MakeStep(0, 1, 108, 3, true), Rest(), Rest(), MakeStep(4, 1, 104, 1),
				MakeStep(5, 1, 112, 3, true), Rest(), Rest(), MakeStep(4, 1, 102, 1),
				MakeStep(2, 1, 106, 2, true), Rest(), MakeStep(4, 1, 104, 2), Rest(),
				MakeStep(6, 0, 110, 3, true), Rest(), Rest(), MakeStep(0, 1, 106, 1)
			});
			pack.leadPool[1] = MakeMelodic16({
				MakeStep(0, 1, 106, 1, true), MakeStep(4, 1, 102, 1), MakeStep(5, 1, 110, 2, true), Rest(),
				MakeStep(6, 1, 112, 2, true), Rest(), MakeStep(5, 1, 104, 1), MakeStep(4, 1, 102, 1),
				MakeStep(2, 1, 106, 2, true), Rest(), MakeStep(0, 1, 102, 1), MakeStep(6, 0, 104, 1),
				MakeStep(4, 0, 108, 3, true), Rest(), Rest(), MakeStep(6, 0, 104, 1)
			});
			pack.leadPool[2] = MakeMelodic16({
				MakeStep(4, 1, 110, 2, true), Rest(), MakeStep(5, 1, 108, 1), MakeStep(4, 1, 102, 1),
				MakeStep(2, 1, 106, 2, true), Rest(), MakeStep(0, 1, 104, 2), Rest(),
				MakeStep(6, 0, 108, 2, true), Rest(), MakeStep(0, 1, 104, 1), MakeStep(2, 1, 106, 1),
				MakeStep(4, 1, 114, 4, true), Rest(), Rest(), Rest()
			});
			pack.leadPool[3] = MakeMelodic16({
				MakeStep(0, 1, 108, 1, true), MakeStep(2, 1, 100, 1), MakeStep(4, 1, 106, 1), MakeStep(5, 1, 110, 1, true),
				MakeStep(6, 1, 112, 2, true), Rest(), MakeStep(5, 1, 104, 1), MakeStep(4, 1, 102, 1),
				MakeStep(5, 1, 108, 2, true), Rest(), MakeStep(4, 1, 104, 1), MakeStep(2, 1, 100, 1),
				MakeStep(0, 1, 110, 3, true), Rest(), Rest(), MakeStep(6, 0, 106, 1)
			});

			// Chord Progression Pool 0..3 (Harmonic Minor dramatic cadences)
			pack.progPool[0] = MakeProg({ 0, 5, 4, 6, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[1] = MakeProg({ 0, 3, 5, 4, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[2] = MakeProg({ 0, 6, 5, 4, 0, 0, 0, 0 }, 4, 2);
			pack.progPool[3] = MakeProg({ 0, 5, 3, 4, 0, 0, 0, 0 }, 4, 2);

			// 4 selectable arp motifs (relentless neo-classical / string ostinato shred)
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

			// 3 distinct 1-bar turnaround fills
			pack.fills[0].drums = MakeKit3(
				MakeDrumTrack16(kKick,  { 127, 114, 122, 114, 126, 0, 122, 114, 126, 116, 124, 116, 127, 118, 127, 120 }),
				MakeDrumTrack16(kSnare, { 0, 0, 0, 0, 126, 0, 0, 0, 0, 0, 112, 0, 118, 122, 125, 127 }),
				MakeDrumTrack16(kCrash, { 120, 0, 0, 0, 0, 0, 0, 0, 116, 0, 0, 0, 0, 0, 0, 0 })
			);
			pack.fills[0].riff = MakeMelodic16({
				MakeStep(0, 0, 124, 1, true, true), MakeStep(0, 0, 114, 1, false, true), MakeStep(4, 0, 122, 1, true, false), MakeStep(5, 0, 124, 1, true, false),
				MakeStep(0, 0, 120, 1, true, true), MakeStep(2, 0, 120, 1, false, false), MakeStep(4, 0, 124, 1, true, false), MakeStep(6, 0, 124, 1, true, false),
				MakeStep(0, 1, 124, 1, true, false), MakeStep(2, 1, 124, 1, false, false), MakeStep(4, 1, 126, 1, true, false), MakeStep(5, 1, 126, 1, true, false),
				MakeStep(6, 1, 127, 1, true, false), MakeStep(5, 1, 125, 1, false, false), MakeStep(6, 1, 127, 1, true, false), MakeStep(0, 2, 127, 1, true, false)
			});

			pack.fills[1].drums = MakeKit3(
				MakeDrumTrack16(kKick,  { 127, 0, 118, 0, 124, 0, 0, 0, 126, 114, 122, 114, 126, 116, 126, 0 }),
				MakeDrumTrack16(kSnare, { 0, 0, 0, 0, 126, 0, 110, 0, 0, 0, 0, 114, 120, 122, 125, 127 }),
				MakeDrumTrack16(kCrash, { 120, 0, 0, 0, 0, 0, 0, 0, 118, 0, 0, 0, 118, 0, 0, 0 })
			);
			pack.fills[1].riff = MakeMelodic16({
				MakeStep(0, 0, 124, 2, true, false), Rest(), MakeStep(6, 0, 122, 1, true, false), MakeStep(5, 0, 120, 1, false, false),
				MakeStep(4, 0, 124, 2, true, false), Rest(), MakeStep(2, 0, 120, 1, false, false), MakeStep(0, 0, 118, 1, true, true),
				MakeStep(0, 0, 122, 1, true, true), MakeStep(4, 0, 124, 1, true, false), MakeStep(5, 0, 124, 1, true, false), MakeStep(6, 0, 126, 1, true, false),
				MakeStep(0, 1, 126, 2, true, false), Rest(), MakeStep(6, 0, 127, 2, true, false), Rest()
			});

			pack.fills[2].drums = MakeKit3(
				MakeDrumTrack16(kKick,  { 127, 114, 0, 122, 0, 0, 124, 114, 0, 120, 0, 122, 126, 0, 126, 118 }),
				MakeDrumTrack16(kSnare, { 0, 0, 0, 0, 126, 0, 0, 0, 124, 0, 124, 0, 126, 120, 126, 127 }),
				MakeDrumTrack16(kCrash, { 120, 0, 0, 0, 114, 0, 0, 0, 116, 0, 0, 0, 0, 0, 0, 0 })
			);
			pack.fills[2].riff = MakeMelodic16({
				MakeStep(0, 0, 124, 1, true, true), MakeStep(4, 0, 124, 1, true, false), MakeStep(5, 0, 122, 1, false, false), MakeStep(6, 0, 126, 1, true, false),
				MakeStep(0, 1, 124, 2, true, false), Rest(), MakeStep(5, 0, 122, 1, true, false), MakeStep(4, 0, 120, 1, false, false),
				MakeStep(2, 0, 122, 1, true, false), MakeStep(4, 0, 124, 1, true, false), MakeStep(5, 0, 124, 1, true, false), MakeStep(6, 0, 126, 1, true, false),
				MakeStep(4, 1, 126, 1, true, false), MakeStep(5, 1, 126, 1, true, false), MakeStep(6, 1, 127, 1, true, false), MakeStep(0, 2, 127, 1, true, false)
			});

			// Breakdown 0: Ominous Choir & Strings Tension -> One-Winged Double-Bass Climax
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

			// Breakdown 1: Crushing Half-Time Chug Tension -> Heroic Gallop Drop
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
			pack.breakdowns[1].orchestralFocus = false;
			pack.breakdowns[1].doubleBassDrop = false;

			// Breakdown 2: Relentless Ostinato Storm Tension -> Cataclysmic Double-Bass & Choir Drop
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

			// Mirror pools into legacy sections[0..4]
			auto fillSection = [&](SongSection secId, size_t idx, float openness) {
				SectionArrangement& s = pack.sections[static_cast<size_t>(secId)];
				s.drums = pack.drumPool[idx];
				s.bass = pack.bassPool[idx];
				s.lead = pack.leadPool[idx];
				s.progression = pack.progPool[idx];
				s.halfTimeFeel = false;
				s.drumFillMode = 2;
				s.filterOpenness = openness;
			};
			fillSection(SongSection::MainGroove, 0u, 0.76f);
			fillSection(SongSection::EvolutionA, 1u, 0.84f);
			fillSection(SongSection::EvolutionB, 2u, 0.90f);
			pack.sections[static_cast<size_t>(SongSection::BreakdownTension)] = pack.breakdowns[0].tension;
			pack.sections[static_cast<size_t>(SongSection::BreakdownDrop)] = pack.breakdowns[0].drop;

			return pack;
		}

	} // namespace

	uint8_t MelodicPattern::EffectiveLength() const noexcept {
		if (length < 1u) {
			return 1u;
		}
		if (length > 32u) {
			return 32u;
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

	const GenrePack& GetGenrePack(GenreId genre) noexcept {
		static const std::array<GenrePack, kGenreCount> kPacks = {
			BuildDarkTechnoPack(),
			BuildMelodicHousePack(),
			BuildDubstepPack(),
			BuildGrooveMetalPack(),
			BuildSymphonicMetalPack()
		};
		const size_t idx = static_cast<size_t>(genre);
		return kPacks[(idx < kGenreCount) ? idx : 0u];
	}

	const char* GenreName(GenreId genre) noexcept {
		return GetGenrePack(genre).name;
	}

} // namespace music

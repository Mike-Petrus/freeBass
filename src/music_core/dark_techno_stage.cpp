#include "music_core/dark_techno_stage.h"

#include <algorithm>
#include <array>

namespace music {
	namespace {

		uint32_t MixSeed(uint32_t s) noexcept {
			uint32_t h = (s == 0u) ? 0x6D2B79F5u : s;
			h ^= h >> 16;
			h *= 0x85EBCA6Bu;
			h ^= h >> 13;
			h *= 0xC2B2AE35u;
			h ^= h >> 16;
			return (h == 0u) ? 0x9E3779B9u : h;
		}

		uint32_t NextRng(uint32_t& state) noexcept {
			if (state == 0u) {
				state = 0x9E3779B9u;
			}
			state ^= state << 13;
			state ^= state >> 17;
			state ^= state << 5;
			return state;
		}

		uint8_t ClampScaleAndLane(Key key, uint8_t rawMidi, RegisterLane lane) noexcept {
			const RegisterRange range = GetRegisterRange(lane);
			const uint8_t snapped = SnapToScale(key, rawMidi);
			const uint8_t fitted = FitNoteToLane(snapped, lane);
			if (IsInScale(key, fitted)) {
				return fitted;
			}
			for (int d = 0; d <= 12; ++d) {
				const int up = static_cast<int>(fitted) + d;
				if (up <= static_cast<int>(range.maxMidi) && IsInScale(key, static_cast<uint8_t>(up))) {
					return static_cast<uint8_t>(up);
				}
				const int down = static_cast<int>(fitted) - d;
				if (down >= static_cast<int>(range.minMidi) && IsInScale(key, static_cast<uint8_t>(down))) {
					return static_cast<uint8_t>(down);
				}
			}
			return fitted;
		}

		void EnforcePatternScaleAndLane(Key key, BarPattern& bar) noexcept {
			const RegisterRange range = GetRegisterRange(bar.lane);
			for (uint8_t i = 0u; i < bar.count && i < 32u; ++i) {
				bar.events[i].midiNote = ClampScaleAndLane(key, bar.events[i].midiNote, bar.lane);
				bar.events[i].midiNote = std::clamp(bar.events[i].midiNote, range.minMidi, range.maxMidi);
			}
		}

		void EnforcePhraseScaleAndLane(Key key, FourBarPhrase& phrase) noexcept {
			for (BarPattern& bar : phrase.bars) {
				EnforcePatternScaleAndLane(key, bar);
			}
		}

		std::array<Chord, 4> BuildVoiceLedProgression(Key key,
													  const std::array<int, 4>& degrees,
													  bool useSeventh) noexcept {
			const RegisterRange chordsRange = GetRegisterRange(RegisterLane::Chords);
			std::array<Chord, 4> prog{};
			prog[0] = FitChordToLane(BuildDiatonicChord(key, degrees[0], 3, useSeventh), RegisterLane::Chords);
			for (size_t i = 1; i < 4; ++i) {
				const Chord raw = BuildDiatonicChord(key, degrees[i], 3, useSeventh);
				prog[i] = VoiceLeadChord(prog[i - 1], raw, chordsRange.minMidi, chordsRange.maxMidi);
			}
			for (Chord& c : prog) {
				c = FitChordToLane(c, RegisterLane::Chords);
				for (uint8_t n = 0u; n < c.count && n < 8u; ++n) {
					c.notes[n] = ClampScaleAndLane(key, c.notes[n], RegisterLane::Chords);
				}
			}
			return prog;
		}

		FourBarPhrase BuildKickRumblePhrase(Key key, uint32_t& rng) noexcept {
			FourBarPhrase phrase{};
			const uint8_t rootSub = ClampScaleAndLane(key, MakeMidiNote(key.root, 1), RegisterLane::Sub);
			const uint8_t fifthSub = ClampScaleAndLane(key, DegreeToMidi(key, 4, 1), RegisterLane::Sub);
			const uint8_t rumbleVariant = static_cast<uint8_t>(NextRng(rng) % 3u);

			for (uint8_t barIdx = 0u; barIdx < 4u; ++barIdx) {
				BarPattern& bar = phrase.bars[barIdx];
				bar.meter = TimeSignature{ 4u, 4u };
				bar.lane = RegisterLane::Sub;

				for (uint8_t step = 0u; step < 16u; ++step) {
					const float beat = static_cast<float>(step) * 0.25f;
					const bool isBeatDown = ((step % 4u) == 0u);
					const bool isOffEighth = ((step % 4u) == 2u);
					const bool isLate16th = ((step % 4u) == 3u);

					if (isBeatDown) {
						bar.AddEvent(ScoredNote{
							rootSub,
							124u,
							beat,
							0.25f,
							NoteDivision::Sixteenth,
							RhythmModifier::Normal,
							false,
							true,
							false
						});
					} else if (isOffEighth ||
							   (isLate16th && (rumbleVariant != 0u || barIdx == 3u)) ||
							   (barIdx == 3u && step == 13u && rumbleVariant == 2u)) {
						const bool useFifth = (barIdx == 3u && step >= 14u && rumbleVariant == 1u);
						const uint8_t vel = static_cast<uint8_t>(52u + (NextRng(rng) % 16u));
						bar.AddEvent(ScoredNote{
							useFifth ? fifthSub : rootSub,
							vel,
							beat,
							0.25f,
							NoteDivision::Sixteenth,
							RhythmModifier::Normal,
							false,
							false,
							false
						});
					}
				}
			}

			EnforcePhraseScaleAndLane(key, phrase);
			return phrase;
		}

		FourBarPhrase BuildHatsPercPhrase(Key key, bool altPerfLayer, uint32_t& rng) noexcept {
			FourBarPhrase phrase{};
			const uint8_t hatPitch = ClampScaleAndLane(key, DegreeToMidi(key, 4, 5), RegisterLane::Lead);
			const uint8_t openPitch = ClampScaleAndLane(key, DegreeToMidi(key, 0, 5), RegisterLane::Lead);
			const uint8_t ridePitch = ClampScaleAndLane(key, DegreeToMidi(key, 2, 5), RegisterLane::Lead);
			const uint8_t grooveStyle = static_cast<uint8_t>(NextRng(rng) % 3u);

			for (uint8_t barIdx = 0u; barIdx < 4u; ++barIdx) {
				BarPattern& bar = phrase.bars[barIdx];
				bar.meter = TimeSignature{ 4u, 4u };
				bar.lane = RegisterLane::Lead;

				for (uint8_t step = 0u; step < 16u; ++step) {
					const float beat = static_cast<float>(step) * 0.25f;
					const bool isOffEighth = ((step % 4u) == 2u);
					const bool isOddSixteenth = ((step % 2u) == 1u);

					if (isOffEighth) {
						bar.AddEvent(ScoredNote{
							openPitch,
							altPerfLayer ? uint8_t{ 112u } : uint8_t{ 104u },
							beat,
							0.25f,
							NoteDivision::Sixteenth,
							RhythmModifier::Normal,
							false,
							true,
							false
						});
					} else if (altPerfLayer) {
						// Clean club-authentic Open-Hat Lift + Crisp Offbeat 16th Ride/Shaker Accent (zero harsh perc)
						const bool rideAccent = isOddSixteenth || (barIdx == 3u && step >= 12u && step != 14u);
						if (rideAccent) {
							const bool useRide = (step == 3u || step == 7u || step == 11u || step == 15u);
							const uint8_t vel = useRide
								? static_cast<uint8_t>(76u + (NextRng(rng) % 16u))
								: static_cast<uint8_t>(64u + (NextRng(rng) % 14u));
							bar.AddEvent(ScoredNote{
								useRide ? ridePitch : hatPitch,
								vel,
								beat,
								0.25f,
								NoteDivision::Sixteenth,
								RhythmModifier::Normal,
								false,
								false,
								false
							});
						}
					} else {
						const bool ghostHit = (step == 3u || step == 7u || step == 11u ||
											   (grooveStyle != 0u && step == 15u) ||
											   (barIdx == 3u && step == 13u));
						if (ghostHit) {
							bar.AddEvent(ScoredNote{
								hatPitch,
								static_cast<uint8_t>(64u + (NextRng(rng) % 20u)),
								beat,
								0.25f,
								NoteDivision::Sixteenth,
								RhythmModifier::Normal,
								false,
								false,
								false
							});
						}
					}
				}
			}

			EnforcePhraseScaleAndLane(key, phrase);
			return phrase;
		}

		FourBarPhrase BuildBassPhrase(Key key,
									  const std::array<Chord, 4>& prog,
									  bool acidAlt,
									  uint32_t& rng) noexcept {
			FourBarPhrase phrase{};
			const uint8_t acidPatternVariant = static_cast<uint8_t>(NextRng(rng) % 3u);

			for (uint8_t barIdx = 0u; barIdx < 4u; ++barIdx) {
				BarPattern& bar = phrase.bars[barIdx];
				bar.meter = TimeSignature{ 4u, 4u };
				bar.lane = RegisterLane::Bass;

				const Chord bassChord = FitChordToLane(prog[barIdx], RegisterLane::Bass);
				const uint8_t root = ClampScaleAndLane(key, bassChord.notes[0], RegisterLane::Bass);
				const uint8_t third = ClampScaleAndLane(
					key,
					(bassChord.count >= 2u) ? bassChord.notes[1] : DegreeToMidi(key, 2, 2),
					RegisterLane::Bass);
				const uint8_t fifth = ClampScaleAndLane(
					key,
					(bassChord.count >= 3u) ? bassChord.notes[2] : DegreeToMidi(key, 4, 2),
					RegisterLane::Bass);
				const uint8_t flatTwo = ClampScaleAndLane(key, DegreeToMidi(key, 1, 2), RegisterLane::Bass);

				for (uint8_t step = 0u; step < 16u; ++step) {
					const float beat = static_cast<float>(step) * 0.25f;
					const uint8_t sub = static_cast<uint8_t>(step % 4u);

					if (acidAlt) {
						const bool active = (sub != 0u) || (step == 0u) || (acidPatternVariant == 2u && step == 8u);
						if (!active) {
							continue;
						}
						uint8_t pitch = root;
						if (sub == 2u && (step >= 8u || acidPatternVariant == 1u)) {
							pitch = fifth;
						} else if (sub == 3u) {
							pitch = (barIdx == 3u && step >= 12u) ? flatTwo : third;
						}
						const bool isAccent = (step == 0u || step == 6u || step == 14u);
						const bool isSlide = (sub == 3u && (NextRng(rng) % 2u == 0u || step == 11u));
						bar.AddEvent(ScoredNote{
							pitch,
							isAccent ? uint8_t{ 120u } : uint8_t{ 90u },
							beat,
							0.25f,
							NoteDivision::Sixteenth,
							RhythmModifier::Normal,
							false,
							isAccent,
							isSlide
						});
					} else {
						// Rolling dark techno sub-bass: pumps around the kick (steps 1, 2, 3 of each beat).
						if (sub == 0u) {
							continue;
						}
						const bool useFifth = (sub == 2u && (step == 10u || (barIdx == 3u && step == 14u)));
						const uint8_t vel = (sub == 2u) ? uint8_t{ 104u } : uint8_t{ 84u };
						bar.AddEvent(ScoredNote{
							useFifth ? fifth : root,
							vel,
							beat,
							0.25f,
							NoteDivision::Sixteenth,
							RhythmModifier::Normal,
							false,
							(sub == 2u),
							false
						});
					}
				}
			}

			EnforcePhraseScaleAndLane(key, phrase);
			return phrase;
		}

		FourBarPhrase BuildHypnoticBaseArpPhrase(Key key,
												 const std::array<Chord, 4>& prog,
												 uint32_t& rng) noexcept {
			FourBarPhrase phrase{};
			const std::array<ArpMode, 3> modes = { ArpMode::Up, ArpMode::UpDown, ArpMode::Down };
			const ArpMode mode = modes[NextRng(rng) % modes.size()];
			const uint32_t arpSeed = NextRng(rng);
			const uint8_t grooveVariant = static_cast<uint8_t>(NextRng(rng) % 3u);

			// Clean hypnotic dark-techno rhythmic pluck/arp groove (~8-9 active notes per bar, 32-36 total)
			for (uint8_t barIdx = 0u; barIdx < 4u; ++barIdx) {
				BarPattern& bar = phrase.bars[barIdx];
				bar.meter = TimeSignature{ 4u, 4u };
				bar.lane = RegisterLane::Chords;

				const Chord chord = FitChordToLane(prog[barIdx], RegisterLane::Chords);
				Arpeggiator arp(chord, mode, 1u, arpSeed + static_cast<uint32_t>(barIdx));

				for (uint8_t step = 0u; step < 16u; ++step) {
					bool active = false;
					if (grooveVariant == 0u) {
						// Rolling dotted-8th + 8th hypnotic pulse
						active = (step == 0u || step == 3u || step == 6u || step == 8u ||
								  step == 10u || step == 12u || step == 14u || (barIdx == 3u && step == 15u));
					} else if (grooveVariant == 1u) {
						// Offbeat dark techno pluck weave
						active = (step == 0u || step == 2u || step == 5u || step == 6u ||
								  step == 8u || step == 11u || step == 14u || (barIdx >= 2u && step == 13u));
					} else {
						// Driving 8th-note foundation with tasteful 16th pickup
						active = ((step % 2u) == 0u && step != 4u) || step == 3u || (barIdx == 3u && step == 11u);
					}
					if (!active) {
						continue;
					}

					const float beat = static_cast<float>(step) * 0.25f;
					const uint8_t rawNote = arp.NextNote();
					const uint8_t pitch = ClampScaleAndLane(key, rawNote, RegisterLane::Chords);
					const bool isAccent = (step == 0u || step == 6u || step == 12u);

					bar.AddEvent(ScoredNote{
						pitch,
						isAccent ? uint8_t{ 106u } : uint8_t{ 82u },
						beat,
						0.25f,
						NoteDivision::Sixteenth,
						RhythmModifier::Normal,
						false,
						isAccent,
						false
					});
				}
			}

			EnforcePhraseScaleAndLane(key, phrase);
			return phrase;
		}

		FourBarPhrase BuildLeadArpPhrase(Key key,
										 const std::array<Chord, 4>& prog,
										 uint32_t& rng) noexcept {
			FourBarPhrase phrase{};
			const std::array<ArpMode, 3> modes = { ArpMode::Up, ArpMode::UpDown, ArpMode::OctaveUp };
			const ArpMode mode = modes[NextRng(rng) % modes.size()];
			const uint32_t arpSeed = NextRng(rng);
			const uint8_t restStepA = static_cast<uint8_t>(7u + (NextRng(rng) % 2u) * 4u);
			const uint8_t restStepB = static_cast<uint8_t>(15u);

			for (uint8_t barIdx = 0u; barIdx < 4u; ++barIdx) {
				BarPattern& bar = phrase.bars[barIdx];
				bar.meter = TimeSignature{ 4u, 4u };
				bar.lane = RegisterLane::Lead;

				const Chord leadChord = FitChordToLane(prog[barIdx], RegisterLane::Lead);
				Arpeggiator arp(leadChord, mode, 2u, arpSeed + static_cast<uint32_t>(barIdx));

				for (uint8_t step = 0u; step < 16u; ++step) {
					const float beat = static_cast<float>(step) * 0.25f;
					const uint8_t rawNote = arp.NextNote();
					const uint8_t pitch = ClampScaleAndLane(key, rawNote, RegisterLane::Lead);
					const bool isRest = (step == restStepA || (barIdx == 1u && step == restStepB));
					const bool isAccent = (!isRest && ((step % 4u) == 0u || (step % 6u) == 0u));

					bar.AddEvent(ScoredNote{
						pitch,
						isRest ? uint8_t{ 0u } : (isAccent ? uint8_t{ 112u } : uint8_t{ 86u }),
						beat,
						0.25f,
						NoteDivision::Sixteenth,
						RhythmModifier::Normal,
						isRest,
						isAccent,
						false
					});
				}
			}

			EnforcePhraseScaleAndLane(key, phrase);
			return phrase;
		}

		BarPattern BuildBar4TransitionFill(Key key, const Chord& targetChord, uint32_t& rng) noexcept {
			BarPattern fill{};
			fill.meter = TimeSignature{ 4u, 4u };
			fill.lane = RegisterLane::Chords;

			const Chord chord = FitChordToLane(targetChord, RegisterLane::Chords);
			const uint8_t root = ClampScaleAndLane(key, chord.notes[0], RegisterLane::Chords);
			const uint8_t third = ClampScaleAndLane(
				key,
				(chord.count >= 2u) ? chord.notes[1] : DegreeToMidi(key, 2, 3),
				RegisterLane::Chords);
			const uint8_t fifth = ClampScaleAndLane(
				key,
				(chord.count >= 3u) ? chord.notes[2] : DegreeToMidi(key, 4, 3),
				RegisterLane::Chords);
			const bool tripletEnd = (NextRng(rng) % 2u == 0u);

			// Beats 0..2: tension stab build; Beat 2..4: accelerating fill to turnaround
			fill.AddEvent(ScoredNote{
				root, 96u, 0.0f, 1.0f, NoteDivision::Quarter, RhythmModifier::Normal, false, true, false
			});
			fill.AddEvent(ScoredNote{
				fifth, 102u, 1.0f, 0.5f, NoteDivision::Eighth, RhythmModifier::Normal, false, false, false
			});
			fill.AddEvent(ScoredNote{
				third, 108u, 1.5f, 0.5f, NoteDivision::Eighth, RhythmModifier::Normal, false, false, false
			});

			if (tripletEnd) {
				const float tripDur = static_cast<float>(DivisionDurationBeats(NoteDivision::Eighth, RhythmModifier::Triplet));
				for (uint8_t i = 0u; i < 6u; ++i) {
					const uint8_t p = (i % 3u == 0u) ? root : ((i % 3u == 1u) ? third : fifth);
					const uint8_t vel = static_cast<uint8_t>(92u + i * 6u);
					fill.AddEvent(ScoredNote{
						p,
						vel,
						2.0f + static_cast<float>(i) * tripDur,
						tripDur,
						NoteDivision::Eighth,
						RhythmModifier::Triplet,
						false,
						(i == 5u),
						false
					});
				}
			} else {
				for (uint8_t i = 0u; i < 8u; ++i) {
					const uint8_t p = (i % 2u == 0u) ? root : fifth;
					const uint8_t vel = static_cast<uint8_t>(84u + i * 5u);
					fill.AddEvent(ScoredNote{
						p,
						vel,
						2.0f + static_cast<float>(i) * 0.25f,
						0.25f,
						NoteDivision::Sixteenth,
						RhythmModifier::Normal,
						false,
						(i >= 6u),
						false
					});
				}
			}

			EnforcePatternScaleAndLane(key, fill);
			return fill;
		}

		BarPattern BuildBreakdownPadPattern(Key key,
											const Chord& breakdownChord,
											bool keepSparseForArp) noexcept {
			BarPattern pad{};
			pad.meter = TimeSignature{ 4u, 4u };
			pad.lane = RegisterLane::Chords;

			const Chord chord = FitChordToLane(breakdownChord, RegisterLane::Chords);
			const uint8_t root = ClampScaleAndLane(key, chord.notes[0], RegisterLane::Chords);
			const uint8_t upper = ClampScaleAndLane(
				key,
				(chord.count >= 3u) ? chord.notes[2] : DegreeToMidi(key, 4, 3),
				RegisterLane::Chords);

			if (keepSparseForArp) {
				// Anti-mud density guard: sparse sustained pad leaving headroom for 16th Saw Arp.
				pad.AddEvent(ScoredNote{
					root,
					74u,
					0.0f,
					4.0f,
					NoteDivision::Whole,
					RhythmModifier::Normal,
					false,
					false,
					false
				});
			} else {
				pad.AddEvent(ScoredNote{
					root,
					78u,
					0.0f,
					2.0f,
					NoteDivision::Half,
					RhythmModifier::Normal,
					false,
					false,
					false
				});
				pad.AddEvent(ScoredNote{
					upper,
					72u,
					2.0f,
					2.0f,
					NoteDivision::Half,
					RhythmModifier::Normal,
					false,
					false,
					false
				});
			}

			EnforcePatternScaleAndLane(key, pad);
			return pad;
		}

		Chord BuildVoiceLedCadenceChord(Key key, const Chord& anchor, int degree, bool useSeventh) noexcept {
			const RegisterRange chordsRange = GetRegisterRange(RegisterLane::Chords);
			const Chord raw = BuildDiatonicChord(key, degree, 3, useSeventh);
			Chord led = VoiceLeadChord(anchor, raw, chordsRange.minMidi, chordsRange.maxMidi);
			led = FitChordToLane(led, RegisterLane::Chords);
			for (uint8_t n = 0u; n < led.count && n < 8u; ++n) {
				led.notes[n] = ClampScaleAndLane(key, led.notes[n], RegisterLane::Chords);
			}
			return led;
		}

	} // namespace

	StageBlueprint ComposeDarkTechnoStage(uint32_t seed) noexcept {
		StageBlueprint bp{};
		uint32_t rng = MixSeed(seed);

		// Locked Stage DNA: World 1 / Stage 1 Dark Techno
		bp.worldName = "WORLD 1: DARK TECHNO";
		bp.stageName = "STAGE 1: WAREHOUSE PULSE";
		bp.bpm = 132.0;
		bp.meter = TimeSignature{ 4u, 4u };
		bp.totalBars = 64u;
		bp.seed = seed;

		// 4-Bus Mixer Contract
		bp.mixer.buses[0] = BusConfig{
			"Kick & Rumble",
			RegisterLane::Sub,
			InstrumentId::Kit909,
			InstrumentId::RumbleSub,
			WeaponArchetype::AoEPulseRing,
			0u
		};
		bp.mixer.buses[1] = BusConfig{
			"Hats & Perc",
			RegisterLane::Lead,
			InstrumentId::Kit909,
			InstrumentId::Kit808,
			WeaponArchetype::RapidPinpointStream,
			8u
		};
		bp.mixer.buses[2] = BusConfig{
			"Acid / Sub Bass",
			RegisterLane::Bass,
			InstrumentId::RollingSubBass,
			InstrumentId::Acid303,
			WeaponArchetype::PiercingBassBeam,
			16u
		};
		bp.mixer.buses[3] = BusConfig{
			"Warehouse Synth",
			RegisterLane::Chords,
			InstrumentId::WarehouseStab,
			InstrumentId::SawArp,
			WeaponArchetype::WaveformZigZag,
			20u
		};
		bp.mixer.defaultDeckSlots = {
			FxCardId::LiveFilter,
			FxCardId::ArpMutator,
			FxCardId::QuantizedFill
		};

		// 64-Bar Macro Song Architecture (with Mid-Boss Breakdown bonus + musical fallback)
		bp.sectionCount = 8u;
		bp.sections[0] = StageSectionSpan{
			StageSectionKind::Intro, 0u, 16u, { true, true, false, false }, 0.35f, false, false
		};
		bp.sections[1] = StageSectionSpan{
			StageSectionKind::GrooveBuild, 16u, 8u, { true, true, true, true }, 0.65f, false, false
		};
		bp.sections[2] = StageSectionSpan{
			StageSectionKind::MidBoss, 24u, 8u, { true, true, true, true }, 0.85f, true, false
		};
		bp.sections[3] = StageSectionSpan{
			StageSectionKind::BreakdownBonus, 32u, 8u, { false, true, false, true }, 0.30f, false, true
		};
		bp.sections[4] = StageSectionSpan{
			StageSectionKind::BreakdownFallback, 32u, 8u, { false, true, true, true }, 0.40f, false, false
		};
		bp.sections[5] = StageSectionSpan{
			StageSectionKind::PeakDrop, 40u, 8u, { true, true, true, true }, 0.95f, false, false
		};
		bp.sections[6] = StageSectionSpan{
			StageSectionKind::ApexBoss, 48u, 8u, { true, true, true, true }, 1.00f, true, false
		};
		bp.sections[7] = StageSectionSpan{
			StageSectionKind::Outro, 56u, 8u, { true, true, false, false }, 0.25f, false, false
		};

		// Seeded Key Selection (strictly Dark Techno legal keys)
		static constexpr std::array<Key, 4> kLegalKeys = {
			Key{ PitchClass::D, ScaleType::Phrygian },
			Key{ PitchClass::F, ScaleType::NaturalMinor },
			Key{ PitchClass::G, ScaleType::Phrygian },
			Key{ PitchClass::C, ScaleType::Phrygian }
		};
		bp.key = kLegalKeys[NextRng(rng) % kLegalKeys.size()];

		// Seeded Voice-Led Main & Breakdown Progressions
		static constexpr std::array<std::array<int, 4>, 3> kPhrygianMainProgs = {
			std::array<int, 4>{ 0, 0, 1, 0 },
			std::array<int, 4>{ 0, 5, 6, 1 },
			std::array<int, 4>{ 0, 3, 5, 6 }
		};
		static constexpr std::array<std::array<int, 4>, 3> kMinorMainProgs = {
			std::array<int, 4>{ 0, 5, 6, 0 },
			std::array<int, 4>{ 0, 3, 5, 4 },
			std::array<int, 4>{ 0, 6, 5, 3 }
		};

		const size_t progIdx = NextRng(rng) % 3u;
		const std::array<int, 4>& mainDegrees = (bp.key.scale == ScaleType::Phrygian)
			? kPhrygianMainProgs[progIdx]
			: kMinorMainProgs[progIdx];
		const std::array<int, 4> breakdownDegrees = (bp.key.scale == ScaleType::Phrygian)
			? std::array<int, 4>{ 5, 6, 1, 0 }
			: std::array<int, 4>{ 5, 3, 6, 0 };

		bp.mainProgression = BuildVoiceLedProgression(bp.key, mainDegrees, true);
		bp.breakdownProgression = BuildVoiceLedProgression(bp.key, breakdownDegrees, true);

		// Seeded 4-Bus Patterns & Alts
		bp.kickRumblePattern = BuildKickRumblePhrase(bp.key, rng);
		bp.hatsPercPattern = BuildHatsPercPhrase(bp.key, false, rng);
		bp.hatsPercAltPattern = BuildHatsPercPhrase(bp.key, true, rng);
		bp.bassMainPattern = BuildBassPhrase(bp.key, bp.mainProgression, false, rng);
		bp.bassAcidAltPattern = BuildBassPhrase(bp.key, bp.mainProgression, true, rng);

		// Hypnotic filtered rhythmic Arpeggiator / Pluck base track in Chords lane vs Octave-up Arp Lift in Lead lane
		bp.leadStabPattern = BuildHypnoticBaseArpPhrase(bp.key, bp.mainProgression, rng);
		bp.leadArpAltPattern = BuildLeadArpPhrase(bp.key, bp.mainProgression, rng);

		bp.bar4TransitionFill = BuildBar4TransitionFill(bp.key, bp.mainProgression[3], rng);

		// Anti-mud density guard: when dense 16th Saw Arp alt exists, keep breakdown pad ultra-sparse
		const bool denseArp = (bp.leadArpAltPattern.TotalActiveNotes() >= 32u);
		bp.breakdownPadPattern = BuildBreakdownPadPattern(bp.key, bp.breakdownProgression[0], denseArp);

		// Phase 5: Music-Theory Transition Contours (Pre-Breakdown Taper, Tension Cadence Breath, Post-Breakdown Bridge)
		const int tensionCadenceDegree = (bp.key.scale == ScaleType::Phrygian) ? 1 : 4;
		const Chord preBreakdownChord = BuildVoiceLedCadenceChord(
			bp.key, bp.mainProgression[3], (bp.key.scale == ScaleType::Phrygian) ? 5 : 5, true);
		const Chord tensionCadenceChord = BuildVoiceLedCadenceChord(
			bp.key, bp.breakdownProgression[0], tensionCadenceDegree, true);
		const Chord postBreakdownChord = BuildVoiceLedCadenceChord(
			bp.key, bp.mainProgression[0], tensionCadenceDegree, true);

		bp.transitionContourCount = 4u;
		bp.transitionContours[0] = TransitionContour{
			31u,
			TransitionContourKind::PreBreakdownTaper,
			true,
			true,
			2.0f,
			3.75f,
			4.0f,
			0.88f,
			0.24f,
			0.52f,
			true,
			false,
			preBreakdownChord
		};
		bp.transitionContours[1] = TransitionContour{
			33u,
			TransitionContourKind::TensionCadenceBreath,
			true,
			false,
			2.0f,
			2.5f,
			4.0f,
			0.90f,
			0.28f,
			0.35f,
			false,
			true,
			tensionCadenceChord
		};
		bp.transitionContours[2] = TransitionContour{
			39u,
			TransitionContourKind::PostBreakdownBridge,
			true,
			false,
			2.0f,
			3.75f,
			4.0f,
			0.88f,
			0.30f,
			1.10f,
			true,
			true,
			postBreakdownChord
		};
		bp.transitionContours[3] = TransitionContour{
			39u,
			TransitionContourKind::TensionCadenceBreath,
			false,
			true,
			2.0f,
			2.5f,
			4.0f,
			0.90f,
			0.26f,
			0.55f,
			false,
			true,
			postBreakdownChord
		};

		return bp;
	}

} // namespace music

#include "music_core/theory_composer.h"

#include <algorithm>

namespace music {

	namespace {

		uint32_t XorShift32(uint32_t& state) noexcept {
			if (state == 0u) {
				state = 0x9E3779B9u;
			}
			uint32_t x = state;
			x ^= x << 13;
			x ^= x >> 17;
			x ^= x << 5;
			state = x;
			return x;
		}

		float RandFloat01(uint32_t& state) noexcept {
			return static_cast<float>(XorShift32(state) & 0xFFFFu) / 65535.0f;
		}

		GenreTheoryRules BuildDarkTechnoRules() noexcept {
			GenreTheoryRules r{};
			r.genre = GenreId::DarkTechno;
			r.primaryMode = ScaleType::Phrygian;
			r.secondaryMode = ScaleType::MinorPentatonic;
			r.tensionDegrees = { 0, 7, 1, 4 }; // Root, octave lock, b2, 5th
			r.strongBeatChordDegrees = { 0, 4, 7, 0 };
			r.strongBeatChordDegreeCount = 3u;
			r.kickToBassLockProb = 0.82f;
			r.preferOffbeatBass = false;
			r.palmMutePedal = false;
			r.halfTimeDrums = false;
			r.allowSeventhChordTone = false;
			r.defaultWobble = WobbleRate::None;
			r.sectionRoles = {
				SectionRoleRules{ 0.35f, 0.55f, true, 100u },  // IntroBuild
				SectionRoleRules{ 0.52f, 0.38f, true, 100u },  // FreeFlightGroove
				SectionRoleRules{ 0.78f, 0.15f, false, 100u }, // LeadFlourish
				SectionRoleRules{ 0.72f, 0.20f, false, 100u }, // TurnaroundFill
				SectionRoleRules{ 0.42f, 0.48f, true, 100u }   // Breakdown
			};
			return r;
		}

		GenreTheoryRules BuildMelodicHouseRules() noexcept {
			GenreTheoryRules r{};
			r.genre = GenreId::MelodicHouse;
			r.primaryMode = ScaleType::NaturalMinor;
			r.secondaryMode = ScaleType::Dorian;
			r.tensionDegrees = { 6, 1, 2, 4 }; // b7, 9th(2nd), b3, 5th
			r.strongBeatChordDegrees = { 0, 2, 4, 6 };
			r.strongBeatChordDegreeCount = 4u;
			r.kickToBassLockProb = 0.68f;
			r.preferOffbeatBass = true;
			r.palmMutePedal = false;
			r.halfTimeDrums = false;
			r.allowSeventhChordTone = true;
			r.defaultWobble = WobbleRate::None;
			r.sectionRoles = {
				SectionRoleRules{ 0.36f, 0.52f, true, 100u },
				SectionRoleRules{ 0.54f, 0.38f, true, 100u },
				SectionRoleRules{ 0.82f, 0.12f, false, 100u },
				SectionRoleRules{ 0.68f, 0.24f, false, 100u },
				SectionRoleRules{ 0.38f, 0.50f, true, 100u }
			};
			return r;
		}

		GenreTheoryRules BuildDubstepRules() noexcept {
			GenreTheoryRules r{};
			r.genre = GenreId::Dubstep;
			r.primaryMode = ScaleType::Phrygian;
			r.secondaryMode = ScaleType::MinorPentatonic;
			r.tensionDegrees = { 0, 1, 3, 6 }; // Root, b2, tritone/4th, b7
			r.strongBeatChordDegrees = { 0, 4, 6, 0 };
			r.strongBeatChordDegreeCount = 3u;
			r.kickToBassLockProb = 0.86f;
			r.preferOffbeatBass = false;
			r.palmMutePedal = false;
			r.halfTimeDrums = true;
			r.allowSeventhChordTone = true;
			r.defaultWobble = WobbleRate::Eighth;
			r.sectionRoles = {
				SectionRoleRules{ 0.30f, 0.60f, true, 100u },
				SectionRoleRules{ 0.44f, 0.48f, true, 100u },
				SectionRoleRules{ 0.72f, 0.22f, false, 100u },
				SectionRoleRules{ 0.64f, 0.28f, false, 100u },
				SectionRoleRules{ 0.36f, 0.56f, true, 100u }
			};
			return r;
		}

		GenreTheoryRules BuildGrooveMetalRules() noexcept {
			GenreTheoryRules r{};
			r.genre = GenreId::GrooveMetal;
			r.primaryMode = ScaleType::Phrygian;
			r.secondaryMode = ScaleType::NaturalMinor;
			r.tensionDegrees = { 1, 3, 4, 6 }; // b2, b5/4th, 5th, b7
			r.strongBeatChordDegrees = { 0, 4, 7, 0 };
			r.strongBeatChordDegreeCount = 3u;
			r.kickToBassLockProb = 0.88f;
			r.preferOffbeatBass = false;
			r.palmMutePedal = true;
			r.halfTimeDrums = false;
			r.allowSeventhChordTone = false;
			r.defaultWobble = WobbleRate::None;
			r.sectionRoles = {
				SectionRoleRules{ 0.40f, 0.48f, true, 100u },
				SectionRoleRules{ 0.56f, 0.36f, true, 100u },
				SectionRoleRules{ 0.84f, 0.12f, false, 100u },
				SectionRoleRules{ 0.76f, 0.18f, false, 100u },
				SectionRoleRules{ 0.46f, 0.46f, true, 100u }
			};
			return r;
		}

		GenreTheoryRules BuildSymphonicMetalRules() noexcept {
			GenreTheoryRules r{};
			r.genre = GenreId::SymphonicMetal;
			r.primaryMode = ScaleType::HarmonicMinor;
			r.secondaryMode = ScaleType::PhrygianDominant;
			r.tensionDegrees = { 6, 1, 4, 5 }; // #7 leading tone, b2/2nd, 5th, b6
			r.strongBeatChordDegrees = { 0, 2, 4, 7 };
			r.strongBeatChordDegreeCount = 4u;
			r.kickToBassLockProb = 0.84f;
			r.preferOffbeatBass = false;
			r.palmMutePedal = true;
			r.halfTimeDrums = false;
			r.allowSeventhChordTone = true;
			r.defaultWobble = WobbleRate::None;
			r.sectionRoles = {
				SectionRoleRules{ 0.42f, 0.44f, true, 100u },
				SectionRoleRules{ 0.60f, 0.32f, true, 100u },
				SectionRoleRules{ 0.88f, 0.10f, false, 100u },
				SectionRoleRules{ 0.78f, 0.16f, false, 100u },
				SectionRoleRules{ 0.50f, 0.42f, true, 100u }
			};
			return r;
		}

		DrumTrack& EnsureTrack(DrumKitPattern& kit, uint8_t gmNote) noexcept {
			for (uint8_t i = 0u; i < kit.trackCount; ++i) {
				if (kit.tracks[i].note == gmNote) {
					return kit.tracks[i];
				}
			}
			const uint8_t idx = (kit.trackCount < kMaxDrumTracks) ? kit.trackCount++ : static_cast<uint8_t>(kMaxDrumTracks - 1u);
			kit.tracks[idx] = DrumTrack{};
			kit.tracks[idx].note = gmNote;
			kit.tracks[idx].pattern.length = 16u;
			return kit.tracks[idx];
		}

		bool StepHasKick(const DrumKitPattern& kit, uint8_t step16, uint8_t& outVel) noexcept {
			outVel = 0u;
			for (uint8_t i = 0u; i < kit.trackCount; ++i) {
				if (kit.tracks[i].note == kKick) {
					outVel = kit.tracks[i].pattern.VelocityAt(step16);
					return outVel > 0u;
				}
			}
			return false;
		}

		int8_t PickStrongBeatChordTone(const GenreTheoryRules& rules,
									   uint8_t step32,
									   int8_t prevDegree,
									   uint32_t& rng) noexcept {
			const uint8_t count = std::clamp<uint8_t>(rules.strongBeatChordDegreeCount, 1u, 4u);
			if (step32 == 0u) {
				return 0; // Anchor phrase Beat 1 cleanly on root
			}
			int8_t best = rules.strongBeatChordDegrees[XorShift32(rng) % count];
			// Favor smooth voice-leading near prevDegree when multiple options tie
			const int8_t alt = rules.strongBeatChordDegrees[(XorShift32(rng) + 1u) % count];
			const int dBest = std::abs(static_cast<int>(best) - static_cast<int>(prevDegree));
			const int dAlt = std::abs(static_cast<int>(alt) - static_cast<int>(prevDegree));
			if (dAlt < dBest && (XorShift32(rng) & 1u) != 0u) {
				best = alt;
			}
			return best;
		}

		DrumKitPattern ComposeDrums(const GenreTheoryRules& rules,
									uint8_t energyTier,
									const RecordedRiffPattern* customRiff,
									uint32_t& rng) noexcept {
			DrumKitPattern kit{};
			DrumTrack& kick = EnsureTrack(kit, kKick);
			DrumTrack& snare = EnsureTrack(kit, rules.genre == GenreId::MelodicHouse ? kClap : kSnare);
			DrumTrack& hat = EnsureTrack(kit, kClosedHat);
			DrumTrack& openHat = EnsureTrack(kit, kOpenHat);

			const bool hasCustom = (customRiff != nullptr && customRiff->HasCustomRhythm());
			const uint8_t clampedEnergy = std::min<uint8_t>(energyTier, 4u);

			// 1. Kick skeleton
			kick.pattern.SetStep(0u, 124u);
			if (hasCustom) {
				for (uint8_t s = 0u; s < 16u; ++s) {
					const uint16_t bit = static_cast<uint16_t>(1u << s);
					if ((customRiff->hitMask & bit) != 0u) {
						const bool accented = (customRiff->accentMask & bit) != 0u;
						kick.pattern.SetStep(s, accented ? 124u : 106u);
					}
				}
				if (!rules.halfTimeDrums) {
					if (!kick.pattern.IsActive(8u)) {
						kick.pattern.SetStep(8u, 114u);
					}
				}
			} else if (rules.halfTimeDrums) {
				kick.pattern.SetStep(0u, 124u);
				if ((XorShift32(rng) & 1u) != 0u) {
					kick.pattern.SetStep(3u, 96u);
				}
				kick.pattern.SetStep(10u, 116u);
				if (clampedEnergy >= 3u && (XorShift32(rng) & 1u) != 0u) {
					kick.pattern.SetStep(14u, 98u);
				}
			} else if (rules.genre == GenreId::DarkTechno || rules.genre == GenreId::MelodicHouse) {
				for (uint8_t s = 0u; s < 16u; s = static_cast<uint8_t>(s + 4u)) {
					kick.pattern.SetStep(s, (s == 0u || s == 8u) ? 124u : 114u);
				}
				if (clampedEnergy >= 3u && (XorShift32(rng) % 3u) == 0u) {
					kick.pattern.SetStep(14u, 92u);
				}
			} else {
				// Metal: driving syncopated kick / double-kick accents
				kick.pattern.SetStep(0u, 124u);
				kick.pattern.SetStep(2u, 108u);
				kick.pattern.SetStep(6u, 112u);
				kick.pattern.SetStep(8u, 122u);
				kick.pattern.SetStep(10u, 110u);
				if (clampedEnergy >= 2u) {
					kick.pattern.SetStep(14u, 116u);
				}
				if (clampedEnergy >= 3u && (XorShift32(rng) & 1u) != 0u) {
					kick.pattern.SetStep(15u, 102u);
				}
			}

			// 2. Backbeat snare / clap
			if (rules.halfTimeDrums) {
				snare.pattern.SetStep(8u, 124u);
				if (clampedEnergy >= 2u) {
					snare.pattern.SetStep(15u, 64u);
				}
			} else {
				snare.pattern.SetStep(4u, 118u);
				snare.pattern.SetStep(12u, 122u);
				if (clampedEnergy >= 2u && (XorShift32(rng) & 1u) != 0u) {
					snare.pattern.SetStep(15u, 66u);
				}
			}

			// 3. Hats / ride groove
			if (rules.genre == GenreId::DarkTechno || rules.genre == GenreId::MelodicHouse) {
				for (uint8_t s = 0u; s < 16u; ++s) {
					if ((s & 3u) == 2u) {
						openHat.pattern.SetStep(s, 96u);
					} else if ((s & 1u) == 1u || clampedEnergy >= 2u) {
						hat.pattern.SetStep(s, ((s & 3u) == 0u) ? 74u : 88u);
					}
				}
			} else {
				DrumTrack& ride = EnsureTrack(kit, (rules.genre == GenreId::GrooveMetal || rules.genre == GenreId::SymphonicMetal) ? kChina : kClosedHat);
				for (uint8_t s = 0u; s < 16u; s = static_cast<uint8_t>(s + 2u)) {
					if ((s == 0u || s == 8u) && rules.genre != GenreId::Dubstep) {
						ride.pattern.SetStep(s, 102u);
					} else {
						hat.pattern.SetStep(s, (s == 4u || s == 12u) ? 94u : 82u);
					}
				}
			}

			return kit;
		}

		DrumKitPattern ComposeTurnaroundFillDrums(const DrumKitPattern& baseDrums,
												  const GenreTheoryRules& rules,
												  uint32_t& rng) noexcept {
			DrumKitPattern fill = baseDrums;
			DrumTrack& snare = EnsureTrack(fill, kSnare);
			DrumTrack& hiTom = EnsureTrack(fill, kHighTom);
			DrumTrack& midTom = EnsureTrack(fill, kMidTom);
			DrumTrack& lowTom = EnsureTrack(fill, kLowTom);
			DrumTrack& crash = EnsureTrack(fill, kCrash);

			// Clear steps 8..15 on snare/toms to sculpt a clean Bar-4 turnaround roll
			for (uint8_t s = 8u; s < 16u; ++s) {
				snare.pattern.SetStep(s, 0u);
				hiTom.pattern.SetStep(s, 0u);
				midTom.pattern.SetStep(s, 0u);
				lowTom.pattern.SetStep(s, 0u);
			}

			const bool flamEnding = (XorShift32(rng) & 1u) != 0u;
			if (rules.genre == GenreId::GrooveMetal || rules.genre == GenreId::SymphonicMetal) {
				snare.pattern.SetStep(8u, 114u);
				snare.pattern.SetStep(10u, 112u);
				hiTom.pattern.SetStep(11u, 108u);
				midTom.pattern.SetStep(12u, 114u);
				midTom.pattern.SetStep(13u, 116u);
				lowTom.pattern.SetStep(14u, 122u);
				snare.pattern.SetStep(15u, flamEnding ? 124u : 118u);
			} else {
				snare.pattern.SetStep(8u, 108u);
				snare.pattern.SetStep(10u, 102u);
				snare.pattern.SetStep(12u, 112u);
				snare.pattern.SetStep(13u, 114u);
				snare.pattern.SetStep(14u, 118u);
				snare.pattern.SetStep(15u, 124u);
				if (flamEnding) {
					hiTom.pattern.SetStep(12u, 96u);
					lowTom.pattern.SetStep(14u, 106u);
				}
			}
			crash.pattern.SetStep(0u, 110u);
			return fill;
		}

		MelodicPattern ComposeKickLockedBass(const GenreTheoryRules& rules,
											 Key key,
											 const DrumKitPattern& drums,
											 uint8_t energyTier,
											 const RecordedRiffPattern* customRiff,
											 uint32_t& rng) noexcept {
			MelodicPattern bass{};
			bass.length = 32u;

			const bool hasCustom = (customRiff != nullptr && customRiff->HasCustomRhythm());
			const bool isMetal = (rules.genre == GenreId::GrooveMetal || rules.genre == GenreId::SymphonicMetal);
			const bool isDubstep = (rules.genre == GenreId::Dubstep);

			for (uint8_t s = 0u; s < 32u; ++s) {
				const uint8_t s16 = static_cast<uint8_t>(s & 15u);
				uint8_t kickVel = 0u;
				const bool hasKick = StepHasKick(drums, s16, kickVel);

				bool playHit = false;
				bool isAccent = false;
				bool isComplex = false;
				bool isFlourish = false;

				if (hasCustom) {
					const uint16_t bit = static_cast<uint16_t>(1u << s16);
					const bool customHit = (customRiff->hitMask & bit) != 0u;
					isAccent = (customRiff->accentMask & bit) != 0u;
					isComplex = (customRiff->complexMask & bit) != 0u;
					isFlourish = (customRiff->flourishMask & bit) != 0u;
					if (customHit) {
						playHit = true;
					} else if (hasKick && RandFloat01(rng) < rules.kickToBassLockProb * 0.75f) {
						playHit = true;
					}
				} else {
					if (s16 == 0u) {
						playHit = true;
						isAccent = true;
					} else if (hasKick) {
						playHit = (RandFloat01(rng) <= rules.kickToBassLockProb);
						isAccent = (kickVel >= 114u);
					} else if (rules.preferOffbeatBass && (s16 % 4u) == 2u) {
						playHit = true;
						isAccent = true;
					} else if (isMetal && (s16 % 2u) == 0u && energyTier >= 2u && RandFloat01(rng) < 0.45f) {
						playHit = true;
					} else if (rules.genre == GenreId::DarkTechno && (s16 % 4u) == 3u && RandFloat01(rng) < 0.48f) {
						playHit = true;
					}
				}

				if (!playHit) {
					continue;
				}

				NoteStep ns{};
				ns.scaleDegree = 0;
				ns.octaveOffset = 0;
				ns.velocity = isAccent ? 120u : 102u;
				ns.gateSixteenths = isDubstep ? 2u : 1u;
				ns.accent = isAccent || (s16 == 0u);
				ns.palmMute = rules.palmMutePedal && !ns.accent && !isFlourish;
				ns.wobbleRate = isDubstep
					? (isComplex ? WobbleRate::Sixteenth : rules.defaultWobble)
					: WobbleRate::None;

				// Genre-authentic melodic bass grammar
				if (hasCustom && customRiff->midiNotes[s16] != 0u) {
					const uint8_t recMidi = customRiff->midiNotes[s16];
					const bool recPalm = (customRiff->palmMuteMask & static_cast<uint16_t>(1u << s16)) != 0u;
					int bestDeg = 0;
					int bestErr = 999;
					for (int deg = -7; deg <= 14; ++deg) {
						const int cand = static_cast<int>(DegreeToMidi(key, deg, 2));
						const int err = std::abs(cand - static_cast<int>(recMidi));
						if (err < bestErr) {
							bestErr = err;
							bestDeg = deg;
							if (err == 0) {
								break;
							}
						}
					}
					int octOff = bestDeg / 7;
					int remDeg = bestDeg % 7;
					if (remDeg < 0) {
						remDeg += 7;
						--octOff;
					}
					ns.scaleDegree = static_cast<int8_t>(remDeg);
					ns.octaveOffset = static_cast<int8_t>(std::clamp(octOff, -1, 2));
					ns.palmMute = rules.palmMutePedal ? recPalm : false;
				} else if (s16 != 0u) {
					if (isComplex || (!hasKick && (s16 % 4u) != 0u)) {
						const uint8_t tIdx = static_cast<uint8_t>(XorShift32(rng) % rules.tensionDegrees.size());
						ns.scaleDegree = rules.tensionDegrees[tIdx];
						if (rules.genre == GenreId::DarkTechno && (s16 & 2u) != 0u) {
							ns.scaleDegree = 0;
							ns.octaveOffset = 1;
						}
					} else if (rules.genre == GenreId::MelodicHouse && (s >= 16u) && (s16 == 8u || s16 == 14u)) {
						ns.scaleDegree = 4; // 5th bounce in bar 2
					} else if (isMetal && (s >= 16u) && s16 == 12u) {
						ns.scaleDegree = rules.tensionDegrees[0]; // b2 or #7 turnaround tension
						ns.palmMute = false;
						ns.accent = true;
					}
				}

				if (isMetal && !hasCustom && !ns.palmMute && (s16 == 0u || s16 == 8u)) {
					ns.gateSixteenths = 2u;
				}

				bass.steps[s] = ns;
			}

			// Guarantee beat 1 always anchors tightly
			if (bass.steps[0].velocity == 0u) {
				bass.steps[0].scaleDegree = 0;
				bass.steps[0].velocity = 122u;
				bass.steps[0].accent = true;
				bass.steps[0].gateSixteenths = isDubstep ? 2u : 1u;
			}
			return bass;
		}

		MelodicPattern ComposeChordAnchoredLead(const GenreTheoryRules& rules,
												uint8_t energyTier,
												const RecordedRiffPattern* customRiff,
												uint32_t& rng) noexcept {
			MelodicPattern lead{};
			lead.length = 32u;

			const SectionRoleRules& grooveRole = rules.sectionRoles[static_cast<size_t>(SectionRole::FreeFlightGroove)];
			const float baseDensity = std::clamp(
				grooveRole.targetDensity + (static_cast<float>(std::min<uint8_t>(energyTier, 4u)) - 2.0f) * 0.05f,
				0.28f,
				0.68f);

			int8_t prevDeg = 0;
			const bool hasCustom = (customRiff != nullptr && customRiff->HasCustomRhythm());

			for (uint8_t s = 0u; s < 32u; ++s) {
				const uint8_t s16 = static_cast<uint8_t>(s & 15u);
				const bool isStrongBeat = ((s % 4u) == 0u);

				// Intentional call-and-response rest pocket (end of Bar 1 and mid Bar 2)
				if (grooveRole.callAndResponse) {
					if ((s >= 12u && s < 16u) || (s >= 28u && s < 30u)) {
						continue;
					}
				}

				float prob = baseDensity;
				if (isStrongBeat) {
					prob = std::min(0.92f, baseDensity + 0.25f);
				}
				if (hasCustom && (customRiff->hitMask & static_cast<uint16_t>(1u << s16)) != 0u) {
					prob = std::min(0.95f, prob + 0.22f);
				}

				if (s > 0u && RandFloat01(rng) > prob) {
					continue;
				}

				NoteStep ns{};
				if (isStrongBeat) {
					// STRICT RULE: Strong beats (0, 4, 8, 12, ...) MUST land on active chord tones
					ns.scaleDegree = PickStrongBeatChordTone(rules, s, prevDeg, rng);
					ns.accent = (s16 == 0u || s16 == 8u);
					ns.velocity = ns.accent ? 116u : 104u;
					ns.gateSixteenths = (rules.genre == GenreId::MelodicHouse || rules.genre == GenreId::Dubstep) ? 2u : 1u;
				} else {
					// Weak subdivisions: scale passing tones or genre characteristic tension intervals
					const bool useTension = (RandFloat01(rng) < 0.35f);
					if (useTension) {
						ns.scaleDegree = rules.tensionDegrees[XorShift32(rng) % rules.tensionDegrees.size()];
					} else {
						const int stepDir = ((XorShift32(rng) & 1u) != 0u) ? 1 : -1;
						ns.scaleDegree = static_cast<int8_t>(std::clamp<int>(static_cast<int>(prevDeg) + stepDir, 0, 7));
					}
					ns.accent = false;
					ns.velocity = 92u;
					ns.gateSixteenths = 1u;
				}

				if (ns.scaleDegree >= 7) {
					ns.scaleDegree = static_cast<int8_t>(ns.scaleDegree - 7);
					ns.octaveOffset = 1;
				}
				prevDeg = ns.scaleDegree;
				lead.steps[s] = ns;
			}

			return lead;
		}

		MelodicPattern ComposeLeadFlourish(const GenreTheoryRules& rules,
										   const RecordedRiffPattern* customRiff,
										   uint32_t& rng) noexcept {
			MelodicPattern flourish{};
			flourish.length = 16u;

			const bool extraWild = (customRiff != nullptr && customRiff->hasLeadFlourish);
			const int8_t tensionA = rules.tensionDegrees[0];
			const int8_t tensionB = rules.tensionDegrees[1];

			// Every strong beat (0, 4, 8, 12) stays chord-tone-anchored
			const std::array<int8_t, 16> templateMetal = {
				0, 1, 2, 4,
				4, 5, 6, 4,
				7, 6, 5, 4,
				4, tensionA, 2, 0
			};
			const std::array<int8_t, 16> templateHouse = {
				0, 2, 4, 6,
				4, 6, 7, 6,
				2, 4, 6, 7,
				4, 2, 1, 0
			};
			const std::array<int8_t, 16> templateDubstep = {
				0, 0, tensionA, 0,
				4, 0, 3, 0,
				6, 0, 4, 3,
				4, 1, 0, 0
			};

			const auto& src = (rules.genre == GenreId::MelodicHouse)
				? templateHouse
				: ((rules.genre == GenreId::Dubstep) ? templateDubstep : templateMetal);

			const bool flipDir = (XorShift32(rng) & 1u) != 0u;
			for (uint8_t s = 0u; s < 16u; ++s) {
				const bool strong = ((s % 4u) == 0u);
				// Dubstep keeps punchy rhythmic rests in the flourish chop
				if (rules.genre == GenreId::Dubstep && (s % 4u) == 1u && !extraWild) {
					continue;
				}
				NoteStep ns{};
				int8_t deg = src[s];
				if (strong) {
					deg = PickStrongBeatChordTone(rules, s, deg, rng);
				} else if (flipDir && (s == 13u || s == 14u)) {
					deg = tensionB;
				}
				if (deg >= 7) {
					ns.scaleDegree = static_cast<int8_t>(deg - 7);
					ns.octaveOffset = 1;
				} else {
					ns.scaleDegree = deg;
				}
				ns.velocity = strong ? 122u : (extraWild ? 114u : 104u);
				ns.gateSixteenths = 1u;
				ns.accent = strong || (s >= 12u);
				ns.wobbleRate = (rules.genre == GenreId::Dubstep) ? WobbleRate::Sixteenth : WobbleRate::None;
				flourish.steps[s] = ns;
			}
			return flourish;
		}

		MelodicPattern ComposeTurnaroundRiff(const GenreTheoryRules& rules,
											 const MelodicPattern& bass,
											 uint32_t& rng) noexcept {
			MelodicPattern riff{};
			riff.length = 16u;
			for (uint8_t s = 0u; s < 8u; ++s) {
				riff.steps[s] = bass.StepAt(s);
			}
			// Final 2 beats: tension climb into turnaround downbeat
			const std::array<int8_t, 4> climb = { 0, rules.tensionDegrees[1], 4, rules.tensionDegrees[0] };
			for (uint8_t k = 0u; k < 4u; ++k) {
				const uint8_t s = static_cast<uint8_t>(8u + k * 2u);
				NoteStep ns{};
				ns.scaleDegree = (s == 8u || s == 12u) ? PickStrongBeatChordTone(rules, s, 0, rng) : climb[k];
				ns.velocity = static_cast<uint8_t>(106u + k * 5u);
				ns.gateSixteenths = 1u;
				ns.accent = (k >= 2u);
				ns.palmMute = false;
				riff.steps[s] = ns;
				if (rules.genre == GenreId::GrooveMetal || rules.genre == GenreId::SymphonicMetal) {
					riff.steps[s + 1u] = ns;
					riff.steps[s + 1u].palmMute = true;
					riff.steps[s + 1u].velocity = 96u;
				}
			}
			return riff;
		}

	} // namespace

	const GenreTheoryRules& TheoryComposer::RulesFor(GenreId genre) noexcept {
		static const GenreTheoryRules kDarkTechno = BuildDarkTechnoRules();
		static const GenreTheoryRules kMelodicHouse = BuildMelodicHouseRules();
		static const GenreTheoryRules kDubstep = BuildDubstepRules();
		static const GenreTheoryRules kGrooveMetal = BuildGrooveMetalRules();
		static const GenreTheoryRules kSymphonicMetal = BuildSymphonicMetalRules();

		switch (genre) {
		case GenreId::MelodicHouse: return kMelodicHouse;
		case GenreId::Dubstep: return kDubstep;
		case GenreId::GrooveMetal: return kGrooveMetal;
		case GenreId::SymphonicMetal: return kSymphonicMetal;
		case GenreId::DarkTechno:
		default: return kDarkTechno;
		}
	}

	bool TheoryComposer::IsChordToneOffset(int8_t chordRelativeDegree, GenreId genre) noexcept {
		const GenreTheoryRules& rules = RulesFor(genre);
		int mod7 = static_cast<int>(chordRelativeDegree) % 7;
		if (mod7 < 0) {
			mod7 += 7;
		}
		if (mod7 == 0 || mod7 == 2 || mod7 == 4) {
			return true;
		}
		if (rules.allowSeventhChordTone && mod7 == 6) {
			return true;
		}
		for (uint8_t i = 0u; i < rules.strongBeatChordDegreeCount && i < rules.strongBeatChordDegrees.size(); ++i) {
			int m = static_cast<int>(rules.strongBeatChordDegrees[i]) % 7;
			if (m < 0) {
				m += 7;
			}
			if (m == mod7) {
				return true;
			}
		}
		return false;
	}

	ComposedArrangement TheoryComposer::ComposeVariation(GenreId genre,
														 Key key,
														 const ChordProgression& progression,
														 uint32_t seed,
														 uint8_t energyTier,
														 const RecordedRiffPattern* customRiff) noexcept {
		const GenreTheoryRules& rules = RulesFor(genre);
		const uint32_t customHash = (customRiff != nullptr && customRiff->HasCustomRhythm()) ? customRiff->rhythmHash : 0u;

		uint32_t rng = seed ^ (static_cast<uint32_t>(genre) * 0x9E3779B1u) ^
					   (static_cast<uint32_t>(key.root) * 0x85EBCA77u) ^
					   (static_cast<uint32_t>(energyTier) * 0xC2B2AE3Du) ^
					   (static_cast<uint32_t>(progression.DegreeAt(0)) * 0x27D4EB2Fu) ^
					   customHash;
		if (rng == 0u) {
			rng = 0x5A17C0DEu;
		}

		ComposedArrangement out{};
		out.seedUsed = rng;
		out.usedCustomRiff = (customHash != 0u);
		out.drums = ComposeDrums(rules, energyTier, customRiff, rng);
		out.turnaroundFillDrums = ComposeTurnaroundFillDrums(out.drums, rules, rng);
		out.bass = ComposeKickLockedBass(rules, key, out.drums, energyTier, customRiff, rng);
		out.lead = ComposeChordAnchoredLead(rules, energyTier, customRiff, rng);
		out.leadFlourish = ComposeLeadFlourish(rules, customRiff, rng);
		out.turnaroundFillRiff = ComposeTurnaroundRiff(rules, out.bass, rng);
		return out;
	}

	const char* TheoryComposer::GateRoleLabel(GateGroupRole role) noexcept {
		switch (role) {
		case GateGroupRole::ChugCluster:     return "CHUG";
		case GateGroupRole::TripletGallop:   return "TRIPLET";
		case GateGroupRole::QuarterAnchor:   return "ANCHOR";
		case GateGroupRole::HeavyChord:      return "CHORD";
		case GateGroupRole::SyncopatedPulse: return "PULSE";
		case GateGroupRole::ArpCluster:      return "ARP";
		case GateGroupRole::WobbleBurst:     return "WOBBLE";
		case GateGroupRole::LeadFlourish:    return "FLOURISH";
		default:                             return "GATE";
		}
	}

	BuildBarPlan TheoryComposer::GenerateBuildBar(GenreId genre,
												  Key key,
												  const ChordProgression& prog,
												  uint8_t barIndex,
												  uint8_t totalBars,
												  uint32_t seed) noexcept {
		const GenreTheoryRules& rules = RulesFor(genre);
		const uint8_t safeTotal = std::max<uint8_t>(1u, totalBars);
		const uint8_t bar = std::min<uint8_t>(barIndex, static_cast<uint8_t>(safeTotal - 1u));
		const uint8_t bpc = std::max<uint8_t>(1u, prog.barsPerChord);
		const int chordDeg = static_cast<int>(prog.DegreeAt(bar / bpc));

		uint32_t rng = seed ^ (static_cast<uint32_t>(genre) * 0x9E3779B1u) ^
					   (static_cast<uint32_t>(key.root) * 0x85EBCA77u) ^
					   (static_cast<uint32_t>(bar) * 0xC2B2AE3Du) ^
					   (static_cast<uint32_t>(chordDeg) * 0x27D4EB2Fu);
		if (rng == 0u) {
			rng = 0x47119933u;
		}

		auto makeNote = [&](float beatOffset, int relDeg, int octave, uint8_t vel, bool palmMute) noexcept -> BuildGateNote {
			BuildGateNote n{};
			n.beatOffset = std::clamp(beatOffset, 0.0f, 3.75f);
			n.midiNote = DegreeToMidi(key, chordDeg + relDeg, octave);
			n.velocity = std::clamp<uint8_t>(vel, 40u, 127u);
			n.palmMute = palmMute;
			return n;
		};

		const bool isFinalBar = (static_cast<uint32_t>(bar) + 1u >= static_cast<uint32_t>(safeTotal));
		const bool isPreFinalBar = (!isFinalBar && safeTotal >= 4u && (static_cast<uint32_t>(bar) + 2u == static_cast<uint32_t>(safeTotal)));
		const bool complexOnRight = ((bar / 2u) % 2u) == 0u;
		const int8_t tensionA = rules.tensionDegrees[0];
		const int8_t tensionB = rules.tensionDegrees[1];

		BuildGateOption primaryOpt{};
		BuildGateOption secondaryOpt{};

		auto makeFlourishOption = [&]() noexcept -> BuildGateOption {
			BuildGateOption opt{};
			opt.role = GateGroupRole::LeadFlourish;
			opt.style = BuildLaneStyle::LeadFlourish;
			opt.noteCount = 1u;
			const int flourishDeg = ((bar & 1u) == 0u) ? 4 : 2;
			opt.notes[0] = makeNote(0.0f, flourishDeg, 5, 122u, false);
			return opt;
		};

		switch (genre) {
		case GenreId::GrooveMetal:
		case GenreId::SymphonicMetal: {
			if (bar == 0u) {
				// Isolated 3-note TripletGallop vs open HeavyChord anchor
				secondaryOpt.role = GateGroupRole::TripletGallop;
				secondaryOpt.style = BuildLaneStyle::Complex;
				secondaryOpt.noteCount = 3u;
				secondaryOpt.notes[0] = makeNote(0.0f, 0, 2, 114u, true);
				secondaryOpt.notes[1] = makeNote(1.0f / 3.0f, 0, 2, 102u, true);
				secondaryOpt.notes[2] = makeNote(2.0f / 3.0f, tensionA, 2, 118u, true);

				primaryOpt.role = GateGroupRole::HeavyChord;
				primaryOpt.style = BuildLaneStyle::Straight;
				primaryOpt.noteCount = 1u;
				primaryOpt.notes[0] = makeNote(0.0f, 0, 2, 118u, false);
			} else if (isFinalBar) {
				secondaryOpt = makeFlourishOption();

				primaryOpt.role = GateGroupRole::ChugCluster;
				primaryOpt.style = BuildLaneStyle::Complex;
				primaryOpt.noteCount = 4u;
				primaryOpt.notes[0] = makeNote(0.0f, 0, 2, 116u, true);
				primaryOpt.notes[1] = makeNote(0.5f, 0, 2, 106u, true);
				primaryOpt.notes[2] = makeNote(1.0f, tensionA, 2, 114u, true);
				primaryOpt.notes[3] = makeNote(1.5f, 4, 2, 122u, false);
			} else if (isPreFinalBar || ((bar & 1u) == 1u && (XorShift32(rng) & 1u) == 0u)) {
				secondaryOpt.role = GateGroupRole::ChugCluster;
				secondaryOpt.style = BuildLaneStyle::Complex;
				secondaryOpt.noteCount = 4u;
				secondaryOpt.notes[0] = makeNote(0.0f, 0, 2, 116u, true);
				secondaryOpt.notes[1] = makeNote(0.375f, 0, 2, 104u, true);
				secondaryOpt.notes[2] = makeNote(0.75f, 0, 2, 108u, true);
				secondaryOpt.notes[3] = makeNote(1.5f, tensionB, 2, 120u, false);

				primaryOpt.role = GateGroupRole::QuarterAnchor;
				primaryOpt.style = BuildLaneStyle::Straight;
				primaryOpt.noteCount = 2u;
				primaryOpt.notes[0] = makeNote(0.0f, 0, 2, 114u, true);
				primaryOpt.notes[1] = makeNote(2.0f, 4, 2, 118u, false);
			} else {
				secondaryOpt.role = GateGroupRole::TripletGallop;
				secondaryOpt.style = BuildLaneStyle::Complex;
				secondaryOpt.noteCount = 3u;
				secondaryOpt.notes[0] = makeNote(0.0f, 0, 2, 116u, true);
				secondaryOpt.notes[1] = makeNote(1.0f / 3.0f, 0, 2, 106u, true);
				secondaryOpt.notes[2] = makeNote(2.0f / 3.0f, 4, 2, 118u, true);

				primaryOpt.role = GateGroupRole::HeavyChord;
				primaryOpt.style = BuildLaneStyle::ChordShift;
				primaryOpt.noteCount = 1u;
				primaryOpt.notes[0] = makeNote(0.0f, 0, 2, 120u, false);
			}
			break;
		}

		case GenreId::MelodicHouse: {
			// Dreamier, wider-spaced phrasing: 1-2 chord steps vs 2-3 wide arp/pulse notes
			if (isFinalBar) {
				secondaryOpt = makeFlourishOption();

				primaryOpt.role = GateGroupRole::HeavyChord;
				primaryOpt.style = BuildLaneStyle::ChordShift;
				primaryOpt.noteCount = 2u;
				primaryOpt.notes[0] = makeNote(0.0f, 0, 3, 104u, false);
				primaryOpt.notes[1] = makeNote(2.0f, 4, 3, 108u, false);
			} else if (bar == 0u) {
				primaryOpt.role = GateGroupRole::HeavyChord;
				primaryOpt.style = BuildLaneStyle::Straight;
				primaryOpt.noteCount = 1u;
				primaryOpt.notes[0] = makeNote(0.0f, 0, 3, 104u, false);

				secondaryOpt.role = GateGroupRole::ArpCluster;
				secondaryOpt.style = BuildLaneStyle::Complex;
				secondaryOpt.noteCount = 2u;
				secondaryOpt.notes[0] = makeNote(0.0f, 2, 4, 102u, false);
				secondaryOpt.notes[1] = makeNote(1.5f, 6, 4, 108u, false);
			} else {
				primaryOpt.role = GateGroupRole::HeavyChord;
				primaryOpt.style = ((bar % 2u) == 0u) ? BuildLaneStyle::ChordShift : BuildLaneStyle::Straight;
				primaryOpt.noteCount = ((bar % 2u) == 0u) ? 2u : 1u;
				primaryOpt.notes[0] = makeNote(0.0f, 0, 3, 106u, false);
				primaryOpt.notes[1] = makeNote(2.0f, 2, 3, 104u, false);

				secondaryOpt.role = ((bar & 1u) == 0u) ? GateGroupRole::ArpCluster : GateGroupRole::SyncopatedPulse;
				secondaryOpt.style = BuildLaneStyle::Complex;
				secondaryOpt.noteCount = ((bar % 3u) == 0u) ? 3u : 2u;
				secondaryOpt.notes[0] = makeNote(0.0f, 0, 4, 102u, false);
				secondaryOpt.notes[1] = makeNote(1.5f, 4, 4, 108u, false);
				secondaryOpt.notes[2] = makeNote(3.0f, 6, 4, 112u, false);
			}
			break;
		}

		case GenreId::DarkTechno: {
			if (isFinalBar) {
				secondaryOpt = makeFlourishOption();

				primaryOpt.role = GateGroupRole::SyncopatedPulse;
				primaryOpt.style = BuildLaneStyle::Complex;
				primaryOpt.noteCount = 3u;
				primaryOpt.notes[0] = makeNote(0.0f, 0, 2, 114u, false);
				primaryOpt.notes[1] = makeNote(0.75f, tensionA, 2, 106u, false);
				primaryOpt.notes[2] = makeNote(1.5f, 7, 2, 118u, false);
			} else {
				primaryOpt.role = GateGroupRole::QuarterAnchor;
				primaryOpt.style = BuildLaneStyle::Straight;
				primaryOpt.noteCount = (bar == 0u) ? 1u : 2u;
				primaryOpt.notes[0] = makeNote(0.0f, 0, 2, 112u, false);
				primaryOpt.notes[1] = makeNote(2.0f, 0, 2, 108u, false);

				const bool useArp = ((bar & 1u) != 0u);
				secondaryOpt.role = useArp ? GateGroupRole::ArpCluster : GateGroupRole::SyncopatedPulse;
				secondaryOpt.style = BuildLaneStyle::Complex;
				secondaryOpt.noteCount = (bar == 0u) ? 2u : (useArp ? 3u : 4u);
				secondaryOpt.notes[0] = makeNote(0.0f, 0, 2, 110u, false);
				secondaryOpt.notes[1] = makeNote(0.75f, tensionA, 2, 104u, false);
				secondaryOpt.notes[2] = makeNote(1.5f, 7, 2, 112u, false);
				secondaryOpt.notes[3] = makeNote(2.25f, 4, 2, 116u, false);
			}
			break;
		}

		case GenreId::Dubstep:
		default: {
			if (isFinalBar) {
				secondaryOpt = makeFlourishOption();

				primaryOpt.role = GateGroupRole::WobbleBurst;
				primaryOpt.style = BuildLaneStyle::Complex;
				primaryOpt.noteCount = 3u;
				primaryOpt.notes[0] = makeNote(0.0f, 0, 2, 120u, false);
				primaryOpt.notes[1] = makeNote(0.5f, tensionA, 2, 114u, false);
				primaryOpt.notes[2] = makeNote(1.25f, 4, 2, 122u, false);
			} else {
				primaryOpt.role = GateGroupRole::HeavyChord;
				primaryOpt.style = ((bar % 2u) == 1u) ? BuildLaneStyle::ChordShift : BuildLaneStyle::Straight;
				primaryOpt.noteCount = 1u;
				primaryOpt.notes[0] = makeNote(0.0f, 0, 2, 120u, false);

				secondaryOpt.role = GateGroupRole::WobbleBurst;
				secondaryOpt.style = BuildLaneStyle::Complex;
				secondaryOpt.noteCount = (bar == 0u) ? 2u : 3u;
				secondaryOpt.notes[0] = makeNote(0.0f, 0, 2, 118u, false);
				secondaryOpt.notes[1] = makeNote(0.5f, tensionA, 2, 112u, false);
				secondaryOpt.notes[2] = makeNote(1.25f, 6, 2, 122u, false);
			}
			break;
		}
		}

		BuildBarPlan plan{};
		plan.laneCount = 2u;
		if (complexOnRight) {
			plan.lanes[0] = primaryOpt;
			plan.lanes[1] = secondaryOpt;
		} else {
			plan.lanes[0] = secondaryOpt;
			plan.lanes[1] = primaryOpt;
		}
		return plan;
	}

	SoloPhrase TheoryComposer::GenerateSoloPhrase(GenreId genre,
												  Key key,
												  const ChordProgression& prog,
												  uint32_t seed) noexcept {
		const GenreTheoryRules& rules = RulesFor(genre);
		const int8_t tensionA = rules.tensionDegrees[0];
		const int8_t tensionB = rules.tensionDegrees[1];

		uint32_t rng = seed ^ (static_cast<uint32_t>(genre) * 0x9E3779B1u) ^
					   (static_cast<uint32_t>(key.root) * 0x85EBCA77u) ^
					   (static_cast<uint32_t>(prog.DegreeAt(0)) * 0x27D4EB2Fu);
		if (rng == 0u) {
			rng = 0xA5A55A5Au;
		}

		const bool symphonic = (genre == GenreId::SymphonicMetal);
		const bool flipContour = (XorShift32(rng) & 1u) != 0u;

		struct RawSoloStep {
			float beat;
			int relDeg;
			int octave;
			float dur;
			bool climax;
			bool accent;
		};

		// 4 expressive phrases over 8 bars (32 beats):
		// tight 16th/triplet shred bursts separated by deliberate 1.75-2.5 beat breathing rests
		// and glowing sustained bend/vibrato climax targets.
		const std::array<RawSoloStep, 22> kPhraseTemplate = { {
			// Phrase 1 (beats 0.5 .. 3.5): crisp opening motif -> chord 5th landing
			{ 0.50f,  0, 4, 0.35f, false, false },
			{ 0.85f,  2, 4, 0.35f, false, false },
			{ 1.20f,  4, 4, 0.35f, false, true  },
			{ 1.55f,  tensionA, 4, 0.45f, false, false },
			{ 2.00f,  4, 4, 1.25f, false, true  },
			// [~2.0 beat breathing rest: 3.25 -> 5.25]

			// Phrase 2 (beats 5.25 .. 12.0): ascending tension climb -> 1st sustained climax bend
			{ 5.25f,  2, 4, 0.35f, false, false },
			{ 5.60f,  4, 4, 0.35f, false, false },
			{ 5.95f,  6, 4, 0.35f, false, false },
			{ 6.30f,  0, 5, 0.45f, false, true  },
			{ 6.85f,  tensionB, 5, 0.50f, false, false },
			{ 8.00f,  4, 5, 2.25f, true,  true  },
			// [~3.0 beat dramatic breathing rest: 10.25 -> 13.50]

			// Phrase 3 (beats 13.50 .. 17.50): rapid 6-note virtuoso burst -> strong chord anchor
			{ 13.50f, 0, 5, 0.28f, false, true  },
			{ 13.78f, tensionA, 5, 0.28f, false, false },
			{ 14.06f, 2, 5, 0.28f, false, false },
			{ 14.34f, 4, 5, 0.28f, false, false },
			{ 14.62f, symphonic ? 6 : 5, 5, 0.38f, false, false },
			{ 15.00f, 4, 5, 1.15f, false, true  },
			// [~2.5 beat breathing rest: 16.15 -> 18.75]

			// Phrase 4 (beats 18.75 .. 26.5): soaring climb -> final sustained climax resolution
			{ 18.75f, 2, 5, 0.35f, false, false },
			{ 19.10f, 4, 5, 0.35f, false, false },
			{ 19.45f, 6, 5, 0.40f, false, true  },
			{ 20.00f, 0, 6, 1.75f, true,  true  },
			{ 23.50f, 4, 5, 2.50f, true,  true  }
		} };

		SoloPhrase phrase{};
		phrase.totalBeats = 32.0f;
		phrase.count = static_cast<uint8_t>(kPhraseTemplate.size());

		const uint8_t bpc = std::max<uint8_t>(1u, prog.barsPerChord);
		for (size_t i = 0; i < kPhraseTemplate.size(); ++i) {
			const RawSoloStep& src = kPhraseTemplate[i];
			const uint8_t barIdx = static_cast<uint8_t>(src.beat / 4.0f);
			const int chordDeg = static_cast<int>(prog.DegreeAt(barIdx / bpc));
			int deg = src.relDeg;
			if (flipContour && !src.climax && (i % 3u) == 1u) {
				deg += 1;
			}
			SoloNoteEvent ev{};
			ev.beatOffset = src.beat;
			ev.midiNote = DegreeToMidi(key, chordDeg + deg, src.octave);
			ev.durationBeats = src.dur;
			ev.isSustainedClimax = src.climax;
			ev.accent = src.accent;
			phrase.notes[i] = ev;
		}
		return phrase;
	}

} // namespace music

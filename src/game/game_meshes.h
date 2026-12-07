#pragma once

#include "scene/mesh.h"

namespace game {

	// Creates a sleek angular 3D starfighter dart pointing along +Y with raised dorsal spine.
	inline Mesh CreatePlayerCraftMesh() {
		Mesh craft;
		craft.vertices = {
			{ 0.0f,  1.15f,  0.0f },  // 0: Nose (+Y)
			{ 0.0f, -0.35f,  0.42f }, // 1: Dorsal ridge (+Z)
			{ 0.85f, -0.75f, -0.05f },// 2: Right wingtip (+X)
			{ -0.85f, -0.75f, -0.05f },// 3: Left wingtip (-X)
			{ 0.0f, -0.50f, -0.32f }, // 4: Ventral keel (-Z)
			{ 0.0f, -0.82f,  0.05f }  // 5: Tail notch (-Y)
		};
		craft.triangles = {
			{ 0, 1, 2 }, // Right upper nose
			{ 0, 3, 1 }, // Left upper nose
			{ 1, 5, 2 }, // Right upper rear
			{ 1, 3, 5 }, // Left upper rear
			{ 0, 2, 4 }, // Right lower nose
			{ 0, 4, 3 }, // Left lower nose
			{ 4, 2, 5 }, // Right lower rear
			{ 4, 5, 3 }  // Left lower rear
		};
		return craft;
	}

	// Creates a unit octahedron mesh with CCW outward-facing winding.
	inline Mesh CreateOctahedronMesh() {
		Mesh oct;
		oct.vertices = {
			{ 0.0f,  0.0f,  1.0f }, // 0: +Z
			{ 0.0f,  0.0f, -1.0f }, // 1: -Z
			{ 1.0f,  0.0f,  0.0f }, // 2: +X
			{ 0.0f,  1.0f,  0.0f }, // 3: +Y
			{ -1.0f, 0.0f,  0.0f }, // 4: -X
			{ 0.0f, -1.0f,  0.0f }  // 5: -Y
		};
		oct.triangles = {
			{ 0, 2, 3 },
			{ 0, 3, 4 },
			{ 0, 4, 5 },
			{ 0, 5, 2 },
			{ 1, 3, 2 },
			{ 1, 4, 3 },
			{ 1, 5, 4 },
			{ 1, 2, 5 }
		};
		return oct;
	}

	// Bus 0 (HEX-CORE): Heavy hexagonal brawler hull with forward ram nose and faceted crests.
	inline Mesh CreateHexCoreShipMesh() {
		Mesh m;
		m.vertices = {
			{  0.00f,  0.92f,  0.00f }, // 0: Front ram nose
			{  0.62f,  0.42f,  0.04f }, // 1: Front-right shoulder
			{  0.88f, -0.18f,  0.00f }, // 2: Outer-right hull
			{  0.48f, -0.74f, -0.04f }, // 3: Rear-right thruster
			{ -0.48f, -0.74f, -0.04f }, // 4: Rear-left thruster
			{ -0.88f, -0.18f,  0.00f }, // 5: Outer-left hull
			{ -0.62f,  0.42f,  0.04f }, // 6: Front-left shoulder
			{  0.00f,  0.08f,  0.44f }, // 7: Dorsal hex cap (+Z)
			{  0.00f, -0.12f, -0.36f }  // 8: Ventral keel (-Z)
		};
		m.triangles = {
			{ 7, 0, 6 }, { 7, 6, 5 }, { 7, 5, 4 }, { 7, 4, 3 }, { 7, 3, 2 }, { 7, 2, 1 }, { 7, 1, 0 },
			{ 8, 6, 0 }, { 8, 5, 6 }, { 8, 4, 5 }, { 8, 3, 4 }, { 8, 2, 3 }, { 8, 1, 2 }, { 8, 0, 1 }
		};
		return m;
	}

	// Bus 2 (RESONATOR): Heavy twin-prong bass emitter hull with wide stabilizer fins.
	inline Mesh CreateResonatorShipMesh() {
		Mesh m;
		m.vertices = {
			{  0.00f,  0.16f,  0.40f }, // 0: Dorsal emitter crest (+Z)
			{  0.00f, -0.10f, -0.34f }, // 1: Ventral sub keel (-Z)
			{  0.00f,  0.82f,  0.04f }, // 2: Center emitter nose
			{ -0.44f,  1.04f,  0.00f }, // 3: Left resonator prong tip
			{ -0.78f, -0.22f, -0.02f }, // 4: Left stabilizer fin
			{ -0.42f, -0.82f, -0.04f }, // 5: Left bass exhaust
			{  0.00f, -0.62f,  0.02f }, // 6: Rear chamber notch
			{  0.42f, -0.82f, -0.04f }, // 7: Right bass exhaust
			{  0.78f, -0.22f, -0.02f }, // 8: Right stabilizer fin
			{  0.44f,  1.04f,  0.00f }  // 9: Right resonator prong tip
		};
		m.triangles = {
			{ 0, 2, 3 }, { 0, 3, 4 }, { 0, 4, 5 }, { 0, 5, 6 }, { 0, 6, 7 }, { 0, 7, 8 }, { 0, 8, 9 }, { 0, 9, 2 },
			{ 1, 3, 2 }, { 1, 4, 3 }, { 1, 5, 4 }, { 1, 6, 5 }, { 1, 7, 6 }, { 1, 8, 7 }, { 1, 9, 8 }, { 1, 2, 9 }
		};
		return m;
	}

	// Bus 3 (DELTA PRISM): Sharp wide angular delta-wing prism interceptor.
	inline Mesh CreateDeltaPrismShipMesh() {
		Mesh m;
		m.vertices = {
			{  0.00f, -0.18f,  0.46f }, // 0: Dorsal prism apex (+Z)
			{  0.00f, -0.18f, -0.38f }, // 1: Ventral prism apex (-Z)
			{  0.00f,  1.12f,  0.00f }, // 2: Needle nose
			{ -0.88f, -0.58f, -0.04f }, // 3: Left wing corner
			{ -0.36f, -0.78f,  0.04f }, // 4: Left inner tail fin
			{  0.00f, -0.52f,  0.06f }, // 5: Rear notch
			{  0.36f, -0.78f,  0.04f }, // 6: Right inner tail fin
			{  0.88f, -0.58f, -0.04f }  // 7: Right wing corner
		};
		m.triangles = {
			{ 0, 2, 3 }, { 0, 3, 4 }, { 0, 4, 5 }, { 0, 5, 6 }, { 0, 6, 7 }, { 0, 7, 2 },
			{ 1, 3, 2 }, { 1, 4, 3 }, { 1, 5, 4 }, { 1, 6, 5 }, { 1, 7, 6 }, { 1, 2, 7 }
		};
		return m;
	}

} // namespace game

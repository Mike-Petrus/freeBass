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

} // namespace game

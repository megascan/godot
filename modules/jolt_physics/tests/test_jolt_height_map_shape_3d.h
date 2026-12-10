/**************************************************************************/
/*  test_jolt_height_map_shape_3d.h                                       */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             GODOT ENGINE                               */
/*                        https://godotengine.org                         */
/**************************************************************************/
/* Copyright (c) 2014-present Godot Engine contributors (see AUTHORS.md). */
/* Copyright (c) 2007-2014 Juan Linietsky, Ariel Manzur.                  */
/*                                                                        */
/* Permission is hereby granted, free of charge, to any person obtaining  */
/* a copy of this software and associated documentation files (the        */
/* "Software"), to deal in the Software without restriction, including    */
/* without limitation the rights to use, copy, modify, merge, publish,    */
/* distribute, sublicense, and/or sell copies of the Software, and to     */
/* permit persons to whom the Software is furnished to do so, subject to  */
/* the following conditions:                                              */
/*                                                                        */
/* The above copyright notice and this permission notice shall be         */
/* included in all copies or substantial portions of the Software.        */
/*                                                                        */
/* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,        */
/* EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF     */
/* MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. */
/* IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY   */
/* CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,   */
/* TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE      */
/* SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.                 */
/**************************************************************************/

#pragma once

#include "../jolt_physics_server_3d.h"

#include "servers/physics_3d/direct_states/physics_direct_space_state_3d.h"
#include "tests/test_macros.h"

#include <cmath>

namespace TestJoltHeightMapShape3D {

#ifdef REAL_T_IS_DOUBLE
using HeightArray = PackedFloat64Array;
#else
using HeightArray = PackedFloat32Array;
#endif

static Dictionary make_heightmap_data(int p_width, int p_depth, const HeightArray &p_heights) {
	Dictionary data;
	data["width"] = p_width;
	data["depth"] = p_depth;
	data["heights"] = p_heights;
	return data;
}

struct JoltHeightMapTestContext {
	JoltPhysicsServer3D *server = nullptr;
	RID space;
	RID body;
	RID shape;

	JoltHeightMapTestContext(int p_width, int p_depth, const HeightArray &p_heights) {
		server = memnew(JoltPhysicsServer3D(false));
		server->init();

		space = server->space_create();
		server->space_set_active(space, true);

		shape = server->heightmap_shape_create();
		server->shape_set_data(shape, make_heightmap_data(p_width, p_depth, p_heights));

		body = server->body_create();
		server->body_set_mode(body, PhysicsServer3DEnums::BODY_MODE_STATIC);
		server->body_add_shape(body, shape, Transform3D(), false);
		server->body_set_space(body, space);
		server->step(1.0 / 60.0);
	}

	~JoltHeightMapTestContext() {
		server->free_rid(body);
		server->free_rid(shape);
		server->free_rid(space);
		server->finish();
		memdelete(server);
	}

	bool raycast_down(real_t p_x, real_t p_z, PhysicsServer3DTypes::RayResult &r_result) const {
		PhysicsDirectSpaceState3D *space_state = server->space_get_direct_state(space);
		if (space_state == nullptr) {
			return false;
		}
		PhysicsServer3DTypes::RayParameters params;
		params.from = Vector3(p_x, 100.0, p_z);
		params.to = Vector3(p_x, -100.0, p_z);
		return space_state->intersect_ray(params, r_result);
	}
};

TEST_CASE("[JoltPhysics] HeightMapShape3D odd square dimensions") {
	SUBCASE("Non-flat 5x5 odd square heightmap") {
		const int size = 5;
		HeightArray heights;
		heights.resize(size * size);
		real_t *ptr = heights.ptrw();
		for (int z = 0; z < size; ++z) {
			for (int x = 0; x < size; ++x) {
				ptr[z * size + x] = (real_t)(x + z) * 0.5;
			}
		}

		JoltHeightMapTestContext ctx(size, size, heights);

		PhysicsServer3DTypes::RayResult result;
		CHECK(ctx.raycast_down(0.0, 0.0, result));
		CHECK(result.rid == ctx.body);
		CHECK(Math::is_equal_approx(result.position.y, (real_t)2.0, (real_t)0.05));
	}

	SUBCASE("Non-flat 65x65 odd square heightmap") {
		const int size = 65;
		HeightArray heights;
		heights.resize(size * size);
		real_t *ptr = heights.ptrw();
		for (int z = 0; z < size; ++z) {
			for (int x = 0; x < size; ++x) {
				ptr[z * size + x] = Math::sin((real_t)x * 0.25) * 2.0 + Math::cos((real_t)z * 0.25) * 2.0;
			}
		}

		JoltHeightMapTestContext ctx(size, size, heights);

		PhysicsServer3DTypes::RayResult result;
		CHECK(ctx.raycast_down(0.0, 0.0, result));
		CHECK(result.rid == ctx.body);
		const real_t expected_y = Math::sin((real_t)32 * 0.25) * 2.0 + Math::cos((real_t)32 * 0.25) * 2.0;
		CHECK(Math::is_equal_approx(result.position.y, expected_y, (real_t)0.05));
	}

	SUBCASE("Flat 5x5 odd square heightmap") {
		const int size = 5;
		HeightArray heights;
		heights.resize(size * size);
		heights.fill((real_t)3.0);

		JoltHeightMapTestContext ctx(size, size, heights);

		PhysicsServer3DTypes::RayResult result;
		CHECK(ctx.raycast_down(0.0, 0.0, result));
		CHECK(result.rid == ctx.body);
		CHECK(Math::is_equal_approx(result.position.y, (real_t)3.0, (real_t)0.05));
	}

	SUBCASE("Odd 5x5 square heightmap with NaN holes") {
		const int size = 5;
		HeightArray heights;
		heights.resize(size * size);
		real_t *ptr = heights.ptrw();
		for (int z = 0; z < size; ++z) {
			for (int x = 0; x < size; ++x) {
				ptr[z * size + x] = (real_t)(x + z) * 0.25;
			}
		}
		// Place a NaN hole at the center vertex (2, 2), which is at local (0, 0).
		ptr[2 * size + 2] = std::nan("");

		JoltHeightMapTestContext ctx(size, size, heights);

		PhysicsServer3DTypes::RayResult hole_result;
		CHECK_FALSE(ctx.raycast_down(0.0, 0.0, hole_result));

		PhysicsServer3DTypes::RayResult solid_result;
		CHECK(ctx.raycast_down(-1.5, -1.5, solid_result));
		CHECK(solid_result.rid == ctx.body);
	}

	SUBCASE("Odd 5x5 square heightmap reaching final unclamped block row") {
		const int size = 5;
		HeightArray heights;
		heights.resize(size * size);
		heights.fill(std::nan(""));
		real_t *ptr = heights.ptrw();
		// Row z = 0 is reversed to Jolt y = size - 1 (the final partial block row).
		// Leave (x = 0, z = 0) as NaN and vary x = 1..size-1 so the first loop finds
		// block_min < block_max on block (x = 0, y = size - 1), and the second loop
		// skips (bx = 0, by = size - 1) and reaches by = size if unclamped.
		for (int x = 1; x < size; ++x) {
			ptr[x] = (real_t)x;
		}

		JoltHeightMapTestContext ctx(size, size, heights);
		CHECK(ctx.shape.is_valid());
	}
}

} // namespace TestJoltHeightMapShape3D

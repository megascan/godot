/**************************************************************************/
/*  test_jolt_job_system.cpp                                              */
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

#include "../spaces/jolt_job_system.h"
#include "../spaces/jolt_temp_allocator.h"

#include "core/os/thread.h"
#include "tests/test_macros.h"

#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/PhysicsSystem.h>

#include <atomic>

namespace TestJoltJobSystem {

namespace {

namespace Layers {
static constexpr JPH::ObjectLayer NON_MOVING = 0;
static constexpr JPH::ObjectLayer MOVING = 1;
static constexpr JPH::ObjectLayer NUM_LAYERS = 2;
} // namespace Layers

class TestObjectLayerPairFilter final : public JPH::ObjectLayerPairFilter {
public:
	virtual bool ShouldCollide(JPH::ObjectLayer p_object1, JPH::ObjectLayer p_object2) const override {
		switch (p_object1) {
			case Layers::NON_MOVING:
				return p_object2 == Layers::MOVING;
			case Layers::MOVING:
				return true;
			default:
				return false;
		}
	}
};

class TestBroadPhaseLayerInterface final : public JPH::BroadPhaseLayerInterface {
	JPH::BroadPhaseLayer object_to_broad_phase[Layers::NUM_LAYERS];

public:
	TestBroadPhaseLayerInterface() {
		object_to_broad_phase[Layers::NON_MOVING] = JPH::BroadPhaseLayer(0);
		object_to_broad_phase[Layers::MOVING] = JPH::BroadPhaseLayer(1);
	}

	virtual JPH::uint GetNumBroadPhaseLayers() const override {
		return Layers::NUM_LAYERS;
	}

	virtual JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer p_layer) const override {
		return object_to_broad_phase[p_layer];
	}

#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
	virtual const char *GetBroadPhaseLayerName(JPH::BroadPhaseLayer p_layer) const override {
		return p_layer == JPH::BroadPhaseLayer(0) ? "NON_MOVING" : "MOVING";
	}
#endif
};

class TestObjectVsBroadPhaseLayerFilter final : public JPH::ObjectVsBroadPhaseLayerFilter {
public:
	virtual bool ShouldCollide(JPH::ObjectLayer p_layer1, JPH::BroadPhaseLayer p_layer2) const override {
		switch (p_layer1) {
			case Layers::NON_MOVING:
				return p_layer2 == JPH::BroadPhaseLayer(1);
			case Layers::MOVING:
				return true;
			default:
				return false;
		}
	}
};

struct ParityWorld {
	TestBroadPhaseLayerInterface broad_phase_layer_interface;
	TestObjectVsBroadPhaseLayerFilter object_vs_broadphase_filter;
	TestObjectLayerPairFilter object_vs_object_filter;
	JPH::PhysicsSystem physics_system;
	LocalVector<JPH::BodyID> dynamic_bodies;

	void init(uint32_t p_body_count) {
		physics_system.Init(1024, 0, 1024, 1024, broad_phase_layer_interface, object_vs_broadphase_filter, object_vs_object_filter);
		physics_system.SetGravity(JPH::Vec3(0.0f, -9.8f, 0.0f));

		JPH::BodyInterface &body_iface = physics_system.GetBodyInterface();

		JPH::BoxShapeSettings floor_shape_settings(JPH::Vec3(100.0f, 1.0f, 100.0f));
		JPH::ShapeRefC floor_shape = floor_shape_settings.Create().Get();
		JPH::BodyCreationSettings floor_settings(floor_shape, JPH::RVec3(0.0, -1.0, 0.0), JPH::Quat::sIdentity(), JPH::EMotionType::Static, Layers::NON_MOVING);
		body_iface.CreateAndAddBody(floor_settings, JPH::EActivation::DontActivate);

		JPH::BoxShapeSettings box_shape_settings(JPH::Vec3(0.5f, 0.5f, 0.5f));
		JPH::ShapeRefC box_shape = box_shape_settings.Create().Get();

		dynamic_bodies.reserve(p_body_count);
		for (uint32_t i = 0; i < p_body_count; ++i) {
			const float x = float(i % 8) * 2.5f;
			const float z = float(i / 8) * 2.5f;
			const float y = 2.0f + float(i % 4) * 0.5f;
			JPH::BodyCreationSettings box_settings(box_shape, JPH::RVec3(x, y, z), JPH::Quat::sIdentity(), JPH::EMotionType::Dynamic, Layers::MOVING);
			JPH::BodyID body_id = body_iface.CreateAndAddBody(box_settings, JPH::EActivation::Activate);
			dynamic_bodies.push_back(body_id);
		}
	}
};

} // namespace

void test_adaptive_concurrency_transitions() {
	{
		JoltJobSystem job_system(8);
		JPH::JobSystem &base = job_system;

		CHECK_EQ(base.GetMaxConcurrency(), 8);

		job_system.set_active_body_count(0, 0);
		CHECK_EQ(base.GetMaxConcurrency(), 1);

		job_system.set_active_body_count(1, 0);
		CHECK_EQ(base.GetMaxConcurrency(), 1);

		job_system.set_active_body_count(8, 0);
		CHECK_EQ(base.GetMaxConcurrency(), 1);

		job_system.set_active_body_count(64, 0);
		CHECK_EQ(base.GetMaxConcurrency(), 1);

		job_system.set_active_body_count(65, 0);
		CHECK_EQ(base.GetMaxConcurrency(), 2);

		job_system.set_active_body_count(128, 0);
		CHECK_EQ(base.GetMaxConcurrency(), 2);

		job_system.set_active_body_count(129, 0);
		CHECK_EQ(base.GetMaxConcurrency(), 3);

		job_system.set_active_body_count(256, 0);
		CHECK_EQ(base.GetMaxConcurrency(), 4);

		job_system.set_active_body_count(1024, 0);
		CHECK_EQ(base.GetMaxConcurrency(), 8);

		// Soft bodies should trigger parallel execution on multi-core hosts.
		job_system.set_active_body_count(0, 1);
		CHECK_GE(base.GetMaxConcurrency(), 2);

		job_system.set_active_body_count(0, 4);
		CHECK_EQ(base.GetMaxConcurrency(), 8);

		// post_step() resets effective_concurrency back to max_thread_count.
		job_system.set_active_body_count(1, 0);
		CHECK_EQ(base.GetMaxConcurrency(), 1);
		job_system.post_step();
		CHECK_EQ(base.GetMaxConcurrency(), 8);
	}

	// Single-core host must always clamp concurrency to 1.
	{
		JoltJobSystem single_core_job_system(1);
		JPH::JobSystem &base = single_core_job_system;

		CHECK_EQ(base.GetMaxConcurrency(), 1);

		single_core_job_system.set_active_body_count(256, 4);
		CHECK_EQ(base.GetMaxConcurrency(), 1);

		single_core_job_system.post_step();
		CHECK_EQ(base.GetMaxConcurrency(), 1);
	}
}

void test_inline_dependency_graph_and_barriers() {
	JoltJobSystem job_system(4);
	JPH::JobSystem &base = job_system;

	job_system.pre_step();
	job_system.set_active_body_count(1, 0);
	REQUIRE_EQ(base.GetMaxConcurrency(), 1);

	const Thread::ID caller_thread = Thread::get_caller_id();

	std::atomic<int> execution_order{ 0 };
	int root_order = -1;
	int child_a_order = -1;
	int child_b_order = -1;
	int merge_order = -1;
	bool all_on_caller_thread = true;

	{
		JPH::JobSystem::Barrier *barrier = base.CreateBarrier();
		REQUIRE(barrier != nullptr);

		JPH::JobHandle merge_job = base.CreateJob(
				"TestMerge",
				JPH::Color::sGreen,
				[&]() {
					merge_order = execution_order.fetch_add(1);
					if (Thread::get_caller_id() != caller_thread) {
						all_on_caller_thread = false;
					}
				},
				2);

		JPH::JobHandle child_a = base.CreateJob(
				"TestChildA",
				JPH::Color::sBlue,
				[&]() {
					child_a_order = execution_order.fetch_add(1);
					if (Thread::get_caller_id() != caller_thread) {
						all_on_caller_thread = false;
					}
					merge_job.RemoveDependency();
				},
				1);

		JPH::JobHandle child_b = base.CreateJob(
				"TestChildB",
				JPH::Color::sBlue,
				[&]() {
					child_b_order = execution_order.fetch_add(1);
					if (Thread::get_caller_id() != caller_thread) {
						all_on_caller_thread = false;
					}
					merge_job.RemoveDependency();
				},
				1);

		barrier->AddJob(merge_job);
		JPH::JobHandle children[2] = { child_a, child_b };
		barrier->AddJobs(children, 2);

		// Zero-dependency root job executes immediately inline inside CreateJob() and triggers QueueJobs() for children.
		JPH::JobHandle root_job = base.CreateJob(
				"TestRoot",
				JPH::Color::sRed,
				[&]() {
					root_order = execution_order.fetch_add(1);
					if (Thread::get_caller_id() != caller_thread) {
						all_on_caller_thread = false;
					}
					JPH::JobHandle::sRemoveDependencies(children, 2);
				},
				0);

		// Adding an already-completed zero-dependency job to the barrier must be a no-op and not stall WaitForJobs().
		barrier->AddJob(root_job);

		base.WaitForJobs(barrier);
		base.DestroyBarrier(barrier);
	}

	job_system.post_step();

#ifdef DEBUG_ENABLED
	job_system.flush_timings();
#endif

	CHECK_EQ(execution_order.load(), 4);
	CHECK_EQ(root_order, 0);
	CHECK_GT(child_a_order, root_order);
	CHECK_GT(child_b_order, root_order);
	CHECK_EQ(merge_order, 3);
	CHECK(all_on_caller_thread);
	CHECK_EQ(base.GetMaxConcurrency(), 4);
}

void test_inline_and_parallel_simulation_parity() {
	constexpr uint32_t BODY_COUNT = 24;
	constexpr int STEP_COUNT = 60;
	constexpr float DT = 1.0f / 60.0f;

	ParityWorld inline_world;
	ParityWorld parallel_world;
	inline_world.init(BODY_COUNT);
	parallel_world.init(BODY_COUNT);

	{
		JoltTempAllocator inline_allocator;
		JoltJobSystem inline_jobs(4);

		for (int step = 0; step < STEP_COUNT; ++step) {
			inline_jobs.pre_step();
			inline_jobs.set_active_body_count(BODY_COUNT, 0);
			REQUIRE_EQ(static_cast<JPH::JobSystem &>(inline_jobs).GetMaxConcurrency(), 1);
			const JPH::EPhysicsUpdateError inline_err = inline_world.physics_system.Update(DT, 1, &inline_allocator, &inline_jobs);
			inline_jobs.post_step();
			REQUIRE_EQ(inline_err, JPH::EPhysicsUpdateError::None);
		}
	}

	{
		JoltTempAllocator parallel_allocator;
		JoltJobSystem parallel_jobs(4);

		for (int step = 0; step < STEP_COUNT; ++step) {
			parallel_jobs.pre_step();
			parallel_jobs.set_active_body_count(256, 0);
			REQUIRE_EQ(static_cast<JPH::JobSystem &>(parallel_jobs).GetMaxConcurrency(), 4);
			const JPH::EPhysicsUpdateError parallel_err = parallel_world.physics_system.Update(DT, 1, &parallel_allocator, &parallel_jobs);
			parallel_jobs.post_step();
			REQUIRE_EQ(parallel_err, JPH::EPhysicsUpdateError::None);
		}
	}

	const JPH::BodyInterface &inline_iface = inline_world.physics_system.GetBodyInterface();
	const JPH::BodyInterface &parallel_iface = parallel_world.physics_system.GetBodyInterface();

	for (uint32_t i = 0; i < BODY_COUNT; ++i) {
		const JPH::RVec3 inline_pos = inline_iface.GetPosition(inline_world.dynamic_bodies[i]);
		const JPH::RVec3 parallel_pos = parallel_iface.GetPosition(parallel_world.dynamic_bodies[i]);
		const JPH::Vec3 inline_vel = inline_iface.GetLinearVelocity(inline_world.dynamic_bodies[i]);
		const JPH::Vec3 parallel_vel = parallel_iface.GetLinearVelocity(parallel_world.dynamic_bodies[i]);

		CHECK(Math::is_equal_approx((double)inline_pos.GetX(), (double)parallel_pos.GetX(), 1e-3));
		CHECK(Math::is_equal_approx((double)inline_pos.GetY(), (double)parallel_pos.GetY(), 1e-3));
		CHECK(Math::is_equal_approx((double)inline_pos.GetZ(), (double)parallel_pos.GetZ(), 1e-3));

		CHECK(Math::is_equal_approx((double)inline_vel.GetX(), (double)parallel_vel.GetX(), 1e-3));
		CHECK(Math::is_equal_approx((double)inline_vel.GetY(), (double)parallel_vel.GetY(), 1e-3));
		CHECK(Math::is_equal_approx((double)inline_vel.GetZ(), (double)parallel_vel.GetZ(), 1e-3));
	}
}

void test_two_live_systems_independent_reclamation() {
	auto run_batch = [](JoltJobSystem &p_system, uint32_t p_active_bodies, int p_job_count, std::atomic<int> &p_counter) {
		JPH::JobSystem &base = p_system;
		p_system.pre_step();
		p_system.set_active_body_count(p_active_bodies, 0);

		JPH::JobSystem::Barrier *barrier = base.CreateBarrier();
		REQUIRE(barrier != nullptr);

		LocalVector<JPH::JobHandle> handles;
		handles.reserve(p_job_count);

		for (int i = 0; i < p_job_count; ++i) {
			JPH::JobHandle handle = base.CreateJob(
					"TestTwoSystemsJob",
					JPH::Color::sCyan,
					[&p_counter]() {
						p_counter.fetch_add(1, std::memory_order_relaxed);
					},
					1);
			barrier->AddJob(handle);
			handles.push_back(handle);
		}

		JPH::JobHandle::sRemoveDependencies(handles.ptr(), handles.size());

		base.WaitForJobs(barrier);
		base.DestroyBarrier(barrier);
	};

	std::atomic<int> system_a_executed{ 0 };
	std::atomic<int> system_b_executed{ 0 };

	{
		JoltJobSystem system_a(4);

		{
			JoltJobSystem system_b(4);

			// Queue and complete inline jobs on system_a without reclaiming yet.
			run_batch(system_a, 1, 8, system_a_executed);

			// Reclaiming on system_b must not steal system_a's completed jobs or underflow system_b's counter.
			system_b.post_step();

			// Run parallel jobs on system_b while system_a still has unreclaimed completed jobs.
			run_batch(system_b, 256, 8, system_b_executed);

			// Reclaim system_a's jobs while system_b has unreclaimed completed jobs.
			system_a.post_step();

			// Run parallel jobs on system_a and leave them unreclaimed across system_b's destruction.
			run_batch(system_a, 256, 8, system_a_executed);

			// Run inline jobs on system_b (verifying its free list is intact) and let ~JoltJobSystem() drain system_b only.
			run_batch(system_b, 1, 8, system_b_executed);
		}

		// system_b has been destroyed; system_a must still be able to allocate, run, and drain its own jobs cleanly.
		run_batch(system_a, 1, 8, system_a_executed);
	}

	CHECK_EQ(system_a_executed.load(std::memory_order_relaxed), 24);
	CHECK_EQ(system_b_executed.load(std::memory_order_relaxed), 16);
}

} // namespace TestJoltJobSystem

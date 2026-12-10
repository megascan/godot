/**************************************************************************/
/*  test_texture_streaming.h                                              */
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

#include "../texture_streaming.h"

#ifdef MODULE_TEXTURE_STREAMING_ENABLED

#include "core/templates/local_vector.h"
#include "tests/test_macros.h"

namespace TestTextureStreaming {

static LocalVector<RID> make_test_material_rids(uint32_t p_count) {
	LocalVector<RID> rids;
	rids.reserve(p_count);
	for (uint32_t i = 1; i <= p_count; i++) {
		// Combine an incrementing slot index with a non-zero validator in the upper 32 bits,
		// matching RID_Owner's layout.
		uint64_t id = (uint64_t(1) << 32) | uint64_t(i);
		rids.push_back(RID::from_uint64(id));
	}
	return rids;
}

TEST_CASE("[TextureStreaming] Slice scheduler at 60 FPS covers all materials once per 2-frame cycle") {
	TextureStreaming::FeedbackSliceScheduler scheduler;
	const uint64_t frame_usec = 16667; // 60 FPS
	const uint64_t interval_ms = 30;
	uint64_t ticks_usec = 0;

	// Warm up until the scheduler converges on slice_count == 2 at a cycle boundary.
	for (int i = 0; i < 20; i++) {
		if (scheduler.on_frame_done(ticks_usec, interval_ms, false)) {
			scheduler.on_readback_submitted(ticks_usec / 1000, interval_ms, false);
		}
		ticks_usec += frame_usec;
	}

	const TextureStreaming::FeedbackSliceSchedule initial = scheduler.get_schedule(false);
	CHECK(initial.slice_count == 2);

	// Align to the start of a fresh cycle.
	while (scheduler.get_schedule(false).current_slice != 0) {
		if (scheduler.on_frame_done(ticks_usec, interval_ms, false)) {
			scheduler.on_readback_submitted(ticks_usec / 1000, interval_ms, false);
		}
		ticks_usec += frame_usec;
	}

	const LocalVector<RID> materials = make_test_material_rids(16);
	LocalVector<uint32_t> hit_counts;
	hit_counts.resize(materials.size());
	for (uint32_t i = 0; i < hit_counts.size(); i++) {
		hit_counts[i] = 0;
	}

	// Frame 0 of 2: slice 0 should run, readback must not trigger yet.
	TextureStreaming::FeedbackSliceSchedule s0 = scheduler.get_schedule(false);
	CHECK(s0.slice_count == 2);
	CHECK(s0.current_slice == 0);
	for (uint32_t i = 0; i < materials.size(); i++) {
		if (TextureStreaming::FeedbackSliceScheduler::is_material_in_slice(materials[i], s0.current_slice, s0.slice_count)) {
			hit_counts[i]++;
		}
	}
	CHECK_FALSE(scheduler.on_frame_done(ticks_usec, interval_ms, false));
	ticks_usec += frame_usec;

	// Frame 1 of 2: slice 1 should run, and readback should trigger after completing both slices.
	TextureStreaming::FeedbackSliceSchedule s1 = scheduler.get_schedule(false);
	CHECK(s1.slice_count == 2);
	CHECK(s1.current_slice == 1);
	for (uint32_t i = 0; i < materials.size(); i++) {
		if (TextureStreaming::FeedbackSliceScheduler::is_material_in_slice(materials[i], s1.current_slice, s1.slice_count)) {
			hit_counts[i]++;
		}
	}
	CHECK(scheduler.on_frame_done(ticks_usec, interval_ms, false));
	scheduler.on_readback_submitted(ticks_usec / 1000, interval_ms, false);

	// Every material must have been sampled exactly once across the 2-frame cycle.
	for (uint32_t i = 0; i < hit_counts.size(); i++) {
		CHECK(hit_counts[i] == 1);
	}
}

TEST_CASE("[TextureStreaming] Slice scheduler at 120 FPS covers all materials once per 4-frame cycle") {
	TextureStreaming::FeedbackSliceScheduler scheduler;
	const uint64_t frame_usec = 8333; // 120 FPS
	const uint64_t interval_ms = 30;
	uint64_t ticks_usec = 0;

	for (int i = 0; i < 30; i++) {
		if (scheduler.on_frame_done(ticks_usec, interval_ms, false)) {
			scheduler.on_readback_submitted(ticks_usec / 1000, interval_ms, false);
		}
		ticks_usec += frame_usec;
	}

	CHECK(scheduler.get_schedule(false).slice_count == 4);

	while (scheduler.get_schedule(false).current_slice != 0) {
		if (scheduler.on_frame_done(ticks_usec, interval_ms, false)) {
			scheduler.on_readback_submitted(ticks_usec / 1000, interval_ms, false);
		}
		ticks_usec += frame_usec;
	}

	const LocalVector<RID> materials = make_test_material_rids(32);
	LocalVector<uint32_t> hit_counts;
	hit_counts.resize(materials.size());
	for (uint32_t i = 0; i < hit_counts.size(); i++) {
		hit_counts[i] = 0;
	}

	for (uint32_t frame = 0; frame < 4; frame++) {
		const TextureStreaming::FeedbackSliceSchedule s = scheduler.get_schedule(false);
		CHECK(s.slice_count == 4);
		CHECK(s.current_slice == frame);

		for (uint32_t i = 0; i < materials.size(); i++) {
			if (TextureStreaming::FeedbackSliceScheduler::is_material_in_slice(materials[i], s.current_slice, s.slice_count)) {
				hit_counts[i]++;
			}
		}

		const bool should_submit = scheduler.on_frame_done(ticks_usec, interval_ms, false);
		if (frame < 3) {
			CHECK_FALSE(should_submit);
		} else {
			CHECK(should_submit);
			scheduler.on_readback_submitted(ticks_usec / 1000, interval_ms, false);
		}
		ticks_usec += frame_usec;
	}

	for (uint32_t i = 0; i < hit_counts.size(); i++) {
		CHECK(hit_counts[i] == 1);
	}
}

TEST_CASE("[TextureStreaming] Slice scheduler bounds, hysteresis, and cycle-boundary stability") {
	TextureStreaming::FeedbackSliceScheduler scheduler;
	const uint64_t interval_ms = 30;
	uint64_t ticks_usec = 0;

	// Very high FPS (500 FPS = 2 ms) must clamp to MAX_FEEDBACK_SLICES (8).
	for (int i = 0; i < 60; i++) {
		if (scheduler.on_frame_done(ticks_usec, interval_ms, false)) {
			scheduler.on_readback_submitted(ticks_usec / 1000, interval_ms, false);
		}
		ticks_usec += 2000;
	}
	CHECK(scheduler.get_schedule(false).slice_count == TextureStreaming::MAX_FEEDBACK_SLICES);

	// Dropping to 30 FPS (33.33 ms) must settle back to 1 slice, changing only at cycle boundaries.
	uint32_t prev_slice_count = scheduler.get_schedule(false).slice_count;
	for (int i = 0; i < 40; i++) {
		const bool should_submit = scheduler.on_frame_done(ticks_usec, interval_ms, false);
		if (!should_submit) {
			// slice_count must never change mid-cycle.
			CHECK(scheduler.get_schedule(false).slice_count == prev_slice_count);
		} else {
			scheduler.on_readback_submitted(ticks_usec / 1000, interval_ms, false);
			prev_slice_count = scheduler.get_schedule(false).slice_count;
		}
		ticks_usec += 33333;
	}
	CHECK(scheduler.get_schedule(false).slice_count == 1);

	// Hysteresis: alternating 9.9 ms and 10.1 ms (~100 FPS, ratio oscillating around 3.0)
	// must not oscillate slice_count across readback cycles.
	scheduler.reset();
	ticks_usec = 0;
	for (int i = 0; i < 40; i++) {
		if (scheduler.on_frame_done(ticks_usec, interval_ms, false)) {
			scheduler.on_readback_submitted(ticks_usec / 1000, interval_ms, false);
		}
		ticks_usec += (i % 2 == 0) ? 9900 : 10100;
	}
	const uint32_t stable_count = scheduler.get_schedule(false).slice_count;
	uint32_t changes = 0;
	for (int i = 0; i < 40; i++) {
		if (scheduler.on_frame_done(ticks_usec, interval_ms, false)) {
			scheduler.on_readback_submitted(ticks_usec / 1000, interval_ms, false);
			if (scheduler.get_schedule(false).slice_count != stable_count) {
				changes++;
			}
		}
		ticks_usec += (i % 2 == 0) ? 9900 : 10100;
	}
	CHECK(changes == 0);
}

TEST_CASE("[TextureStreaming] Flush forces all materials onto slice 0 of 1 immediately") {
	TextureStreaming::FeedbackSliceScheduler scheduler;
	const uint64_t frame_usec = 8333; // 120 FPS
	const uint64_t interval_ms = 30;
	uint64_t ticks_usec = 0;

	for (int i = 0; i < 30; i++) {
		if (scheduler.on_frame_done(ticks_usec, interval_ms, false)) {
			scheduler.on_readback_submitted(ticks_usec / 1000, interval_ms, false);
		}
		ticks_usec += frame_usec;
	}
	CHECK(scheduler.get_schedule(false).slice_count == 4);

	// While flushing, schedule must immediately force slice_count == 1 and current_slice == 0.
	const TextureStreaming::FeedbackSliceSchedule flush_schedule = scheduler.get_schedule(true);
	CHECK(flush_schedule.slice_count == 1);
	CHECK(flush_schedule.current_slice == 0);

	const LocalVector<RID> materials = make_test_material_rids(16);
	for (uint32_t i = 0; i < materials.size(); i++) {
		CHECK(TextureStreaming::FeedbackSliceScheduler::is_material_in_slice(materials[i], flush_schedule.current_slice, flush_schedule.slice_count));
	}

	// Readback must be allowed immediately on the flushed frame.
	CHECK(scheduler.on_frame_done(ticks_usec, interval_ms, true));
	scheduler.on_readback_submitted(ticks_usec / 1000, interval_ms, true);
	ticks_usec += frame_usec;

	// After flushing ends, scheduler resumes multi-frame slicing at the next cycle boundary.
	for (int i = 0; i < 10; i++) {
		if (scheduler.on_frame_done(ticks_usec, interval_ms, false)) {
			scheduler.on_readback_submitted(ticks_usec / 1000, interval_ms, false);
		}
		ticks_usec += frame_usec;
	}
	CHECK(scheduler.get_schedule(false).slice_count == 4);
}

TEST_CASE("[TextureStreaming] Invalid RID and zero interval edge cases") {
	CHECK_FALSE(TextureStreaming::FeedbackSliceScheduler::is_material_in_slice(RID(), 0, 1));
	CHECK_FALSE(TextureStreaming::FeedbackSliceScheduler::is_material_in_slice(RID(), 0, 4));

	// Identical material RIDs (instanced repeats) always agree on slice membership.
	const RID shared_material = RID::from_uint64((uint64_t(1) << 32) | 7);
	for (uint32_t slice = 0; slice < 4; slice++) {
		bool first = TextureStreaming::FeedbackSliceScheduler::is_material_in_slice(shared_material, slice, 4);
		bool second = TextureStreaming::FeedbackSliceScheduler::is_material_in_slice(shared_material, slice, 4);
		CHECK(first == second);
	}

	// Zero feedback interval submits every frame with slice_count == 1.
	TextureStreaming::FeedbackSliceScheduler scheduler;
	uint64_t ticks_usec = 0;
	for (int i = 0; i < 10; i++) {
		const TextureStreaming::FeedbackSliceSchedule s = scheduler.get_schedule(false);
		CHECK(s.slice_count == 1);
		CHECK(s.current_slice == 0);
		CHECK(scheduler.on_frame_done(ticks_usec, 0, false));
		scheduler.on_readback_submitted(ticks_usec / 1000, 0, false);
		ticks_usec += 8333;
	}
}

TEST_CASE("[TextureStreaming] Instance data gating falls back to UINT32_MAX for off-slice and disabled feedback") {
	auto resolve_feedback_index = [](bool p_use_material_feedback, const RID &p_rid, uint32_t p_index, const TextureStreaming::FeedbackSliceSchedule &p_schedule) -> uint32_t {
		if (p_use_material_feedback && TextureStreaming::FeedbackSliceScheduler::is_material_in_slice(p_rid, p_schedule.current_slice, p_schedule.slice_count)) {
			return p_index;
		}
		return UINT32_MAX;
	};

	const LocalVector<RID> materials = make_test_material_rids(16);
	const uint32_t slice_count = 4;

	// Disabled feedback (e.g. reflection probes or secondary passes) always falls back to UINT32_MAX.
	for (uint32_t i = 0; i < materials.size(); i++) {
		CHECK(resolve_feedback_index(false, materials[i], i, { 0, 1 }) == UINT32_MAX);
		CHECK(resolve_feedback_index(false, materials[i], i, { i % slice_count, slice_count }) == UINT32_MAX);
	}

	// Invalid RID always falls back to UINT32_MAX even when feedback is enabled.
	CHECK(resolve_feedback_index(true, RID(), 0, { 0, 1 }) == UINT32_MAX);
	CHECK(resolve_feedback_index(true, RID(), 0, { 0, slice_count }) == UINT32_MAX);

	// Across a full multi-slice cycle, each material resolves to its feedback index on exactly one slice
	// and falls back to UINT32_MAX on all off-slice frames.
	for (uint32_t i = 0; i < materials.size(); i++) {
		uint32_t active_slices = 0;
		uint32_t skipped_slices = 0;
		for (uint32_t slice = 0; slice < slice_count; slice++) {
			const uint32_t resolved = resolve_feedback_index(true, materials[i], i, { slice, slice_count });
			if (resolved == i) {
				active_slices++;
			} else {
				CHECK(resolved == UINT32_MAX);
				skipped_slices++;
			}
		}
		CHECK(active_slices == 1);
		CHECK(skipped_slices == slice_count - 1);
	}
}

TEST_CASE("[TextureStreaming] Scheduler reset produces clean state across stop and restart cycles") {
	TextureStreaming::FeedbackSliceScheduler scheduler;
	const uint64_t frame_usec = 8333; // 120 FPS
	const uint64_t interval_ms = 30;
	uint64_t ticks_usec = 0;

	// Converge to multi-slice operation and advance mid-cycle.
	for (int i = 0; i < 30; i++) {
		if (scheduler.on_frame_done(ticks_usec, interval_ms, false)) {
			scheduler.on_readback_submitted(ticks_usec / 1000, interval_ms, false);
		}
		ticks_usec += frame_usec;
	}
	CHECK(scheduler.get_schedule(false).slice_count == 4);

	while (scheduler.get_schedule(false).current_slice == 0) {
		if (scheduler.on_frame_done(ticks_usec, interval_ms, false)) {
			scheduler.on_readback_submitted(ticks_usec / 1000, interval_ms, false);
		}
		ticks_usec += frame_usec;
	}
	CHECK(scheduler.get_schedule(false).current_slice > 0);

	// Simulate _stop_streaming() resetting the scheduler mid-cycle.
	scheduler.reset();

	const TextureStreaming::FeedbackSliceSchedule reset_schedule = scheduler.get_schedule(false);
	CHECK(reset_schedule.slice_count == TextureStreaming::MIN_FEEDBACK_SLICES);
	CHECK(reset_schedule.current_slice == 0);
	CHECK_FALSE(scheduler.has_last_frame);
	CHECK_FALSE(scheduler.has_smoothed_frame);
	CHECK_FALSE(scheduler.has_submitted);
	CHECK(scheduler.slices_completed_in_cycle == 0);

	// First frame after restart must submit immediately without waiting on stale timestamps.
	ticks_usec = 1000;
	CHECK(scheduler.on_frame_done(ticks_usec, interval_ms, false));
	scheduler.on_readback_submitted(ticks_usec / 1000, interval_ms, false);

	// After restart at 60 FPS (16.67 ms), scheduler must converge cleanly to 2 slices (not stale 4).
	const uint64_t restart_frame_usec = 16667;
	for (int i = 0; i < 20; i++) {
		ticks_usec += restart_frame_usec;
		if (scheduler.on_frame_done(ticks_usec, interval_ms, false)) {
			scheduler.on_readback_submitted(ticks_usec / 1000, interval_ms, false);
		}
	}
	CHECK(scheduler.get_schedule(false).slice_count == 2);
}

} // namespace TestTextureStreaming

#endif // MODULE_TEXTURE_STREAMING_ENABLED

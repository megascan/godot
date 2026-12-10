/**************************************************************************/
/*  test_audio_effect_hard_limiter.cpp                                    */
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

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_audio_effect_hard_limiter)

#include "core/math/math_funcs.h"
#include "core/templates/local_vector.h"
#include "servers/audio/audio_frame.h"
#include "servers/audio/audio_server.h"
#include "servers/audio/effects/audio_effect_hard_limiter.h"

namespace TestAudioEffectHardLimiter {

constexpr float PROBE_LEVEL = 0.1f;
constexpr float SUSTAIN_AND_ATTACK_MARGIN_SEC = 0.05f;
constexpr float CEILING_EPSILON = 1e-4f;
constexpr float UNITY_EPSILON = 1e-5f;

static void process_blocks(Ref<AudioEffectInstance> &p_instance, const LocalVector<AudioFrame> &p_src, LocalVector<AudioFrame> &p_dst, int p_block_size = 512) {
	int total = (int)p_src.size();
	p_dst.resize(total);
	for (int offset = 0; offset < total; offset += p_block_size) {
		int count = MIN(p_block_size, total - offset);
		p_instance->process(p_src.ptr() + offset, p_dst.ptr() + offset, count);
	}
}

static float max_abs_frame(const LocalVector<AudioFrame> &p_frames) {
	float peak = 0.0f;
	for (uint32_t i = 0; i < p_frames.size(); i++) {
		peak = MAX(peak, Math::abs(p_frames[i].left));
		peak = MAX(peak, Math::abs(p_frames[i].right));
	}
	return peak;
}

TEST_CASE("[Audio][AudioEffectHardLimiter] Quiet control signal passes at unity gain") {
	float mix_rate = AudioServer::get_singleton()->get_mix_rate();
	REQUIRE(mix_rate > 0.0f);

	Ref<AudioEffectHardLimiter> limiter;
	limiter.instantiate();
	Ref<AudioEffectInstance> instance = limiter->instantiate();

	int lookahead_samples = (int)Math::ceil(mix_rate * 0.002f) + 1;
	int total_frames = (int)Math::ceil(mix_rate * 0.25f);

	LocalVector<AudioFrame> src;
	src.resize(total_frames);
	for (int i = 0; i < total_frames; i++) {
		src[i] = AudioFrame(PROBE_LEVEL, -PROBE_LEVEL * 0.5f);
	}

	LocalVector<AudioFrame> dst;
	process_blocks(instance, src, dst);

	for (int i = lookahead_samples; i < total_frames; i++) {
		CHECK(dst[i].left == doctest::Approx(PROBE_LEVEL).epsilon(UNITY_EPSILON));
		CHECK(dst[i].right == doctest::Approx(-PROBE_LEVEL * 0.5f).epsilon(UNITY_EPSILON));
	}
}

TEST_CASE("[Audio][AudioEffectHardLimiter] Unity-gain recovery and ceiling enforcement after +6 dBFS and +20 dBFS peaks") {
	float mix_rate = AudioServer::get_singleton()->get_mix_rate();
	REQUIRE(mix_rate > 0.0f);

	const float peak_dbs[] = { 6.0f, 20.0f };
	for (float peak_db : peak_dbs) {
		Ref<AudioEffectHardLimiter> limiter;
		limiter.instantiate();
		Ref<AudioEffectInstance> instance = limiter->instantiate();

		float ceiling = Math::db_to_linear(limiter->get_ceiling_db());
		float peak_linear = Math::db_to_linear(peak_db);

		int peak_frames = (int)Math::ceil(mix_rate * 0.01f);
		int recovery_frames = (int)Math::ceil(mix_rate * (limiter->get_release() + SUSTAIN_AND_ATTACK_MARGIN_SEC));
		int check_frames = (int)Math::ceil(mix_rate * 0.05f);
		int total_frames = peak_frames + recovery_frames + check_frames;

		LocalVector<AudioFrame> src;
		src.resize(total_frames);
		for (int i = 0; i < total_frames; i++) {
			if (i < peak_frames) {
				src[i] = AudioFrame(peak_linear, -peak_linear);
			} else {
				src[i] = AudioFrame(PROBE_LEVEL, PROBE_LEVEL);
			}
		}

		LocalVector<AudioFrame> dst;
		process_blocks(instance, src, dst);

		// Ceiling must never be exceeded throughout the entire buffer.
		CHECK(max_abs_frame(dst) <= ceiling + CEILING_EPSILON);

		// After release + sustain/attack window, output must fully recover to unity gain.
		int check_start = peak_frames + recovery_frames;
		for (int i = check_start; i < total_frames; i++) {
			CHECK(dst[i].left == doctest::Approx(PROBE_LEVEL).epsilon(UNITY_EPSILON));
			CHECK(dst[i].right == doctest::Approx(PROBE_LEVEL).epsilon(UNITY_EPSILON));
		}
	}
}

TEST_CASE("[Audio][AudioEffectHardLimiter] Release time sweep from 0.1 s to 3.0 s recovers to unity gain") {
	float mix_rate = AudioServer::get_singleton()->get_mix_rate();
	REQUIRE(mix_rate > 0.0f);

	const float release_times[] = { 0.1f, 0.25f, 0.5f, 1.0f, 2.0f, 3.0f };
	const float peak_linear = Math::db_to_linear(12.0f);

	for (float release_time : release_times) {
		Ref<AudioEffectHardLimiter> limiter;
		limiter.instantiate();
		limiter->set_release(release_time);
		Ref<AudioEffectInstance> instance = limiter->instantiate();

		float ceiling = Math::db_to_linear(limiter->get_ceiling_db());

		int peak_frames = (int)Math::ceil(mix_rate * 0.005f);
		int recovery_frames = (int)Math::ceil(mix_rate * (release_time + SUSTAIN_AND_ATTACK_MARGIN_SEC));
		int check_frames = (int)Math::ceil(mix_rate * 0.02f);
		int total_frames = peak_frames + recovery_frames + check_frames;

		LocalVector<AudioFrame> src;
		src.resize(total_frames);
		for (int i = 0; i < total_frames; i++) {
			if (i < peak_frames) {
				src[i] = AudioFrame(peak_linear, peak_linear);
			} else {
				src[i] = AudioFrame(PROBE_LEVEL, PROBE_LEVEL);
			}
		}

		LocalVector<AudioFrame> dst;
		process_blocks(instance, src, dst);

		CHECK(max_abs_frame(dst) <= ceiling + CEILING_EPSILON);

		int check_start = peak_frames + recovery_frames;
		for (int i = check_start; i < total_frames; i++) {
			CHECK(dst[i].left == doctest::Approx(PROBE_LEVEL).epsilon(UNITY_EPSILON));
			CHECK(dst[i].right == doctest::Approx(PROBE_LEVEL).epsilon(UNITY_EPSILON));
		}
	}
}

TEST_CASE("[Audio][AudioEffectHardLimiter] Zero release time avoids division by zero and recovers to unity gain") {
	float mix_rate = AudioServer::get_singleton()->get_mix_rate();
	REQUIRE(mix_rate > 0.0f);

	Ref<AudioEffectHardLimiter> limiter;
	limiter.instantiate();
	limiter->set_release(0.0f);
	Ref<AudioEffectInstance> instance = limiter->instantiate();

	float peak_linear = Math::db_to_linear(12.0f);
	int peak_frames = (int)Math::ceil(mix_rate * 0.005f);
	int recovery_frames = (int)Math::ceil(mix_rate * SUSTAIN_AND_ATTACK_MARGIN_SEC);
	int check_frames = (int)Math::ceil(mix_rate * 0.02f);
	int total_frames = peak_frames + recovery_frames + check_frames;

	LocalVector<AudioFrame> src;
	src.resize(total_frames);
	for (int i = 0; i < total_frames; i++) {
		if (i < peak_frames) {
			src[i] = AudioFrame(peak_linear, -peak_linear);
		} else {
			src[i] = AudioFrame(PROBE_LEVEL, -PROBE_LEVEL);
		}
	}

	LocalVector<AudioFrame> dst;
	process_blocks(instance, src, dst);

	for (int i = 0; i < total_frames; i++) {
		CHECK(Math::is_finite(dst[i].left));
		CHECK(Math::is_finite(dst[i].right));
	}

	int check_start = peak_frames + recovery_frames;
	for (int i = check_start; i < total_frames; i++) {
		CHECK(dst[i].left == doctest::Approx(PROBE_LEVEL).epsilon(UNITY_EPSILON));
		CHECK(dst[i].right == doctest::Approx(-PROBE_LEVEL).epsilon(UNITY_EPSILON));
	}
}

TEST_CASE("[Audio][AudioEffectHardLimiter] Repeated peaks during release enforce ceiling and recover to unity gain") {
	float mix_rate = AudioServer::get_singleton()->get_mix_rate();
	REQUIRE(mix_rate > 0.0f);

	Ref<AudioEffectHardLimiter> limiter;
	limiter.instantiate();
	limiter->set_release(0.2f);
	Ref<AudioEffectInstance> instance = limiter->instantiate();

	float ceiling = Math::db_to_linear(limiter->get_ceiling_db());
	float peak1_linear = Math::db_to_linear(6.0f);
	float peak2_linear = Math::db_to_linear(20.0f);
	float peak3_linear = Math::db_to_linear(10.0f);

	int peak_len = (int)Math::ceil(mix_rate * 0.005f);
	int short_gap = (int)Math::ceil(mix_rate * 0.05f); // Shorter than 0.2 s release.
	int recovery_frames = (int)Math::ceil(mix_rate * (limiter->get_release() + SUSTAIN_AND_ATTACK_MARGIN_SEC));
	int check_frames = (int)Math::ceil(mix_rate * 0.05f);

	int p1_start = 0;
	int p2_start = p1_start + peak_len + short_gap;
	int p3_start = p2_start + peak_len + short_gap;
	int tail_start = p3_start + peak_len;
	int total_frames = tail_start + recovery_frames + check_frames;

	LocalVector<AudioFrame> src;
	src.resize(total_frames);
	for (int i = 0; i < total_frames; i++) {
		if (i >= p1_start && i < p1_start + peak_len) {
			src[i] = AudioFrame(peak1_linear, PROBE_LEVEL);
		} else if (i >= p2_start && i < p2_start + peak_len) {
			src[i] = AudioFrame(PROBE_LEVEL, -peak2_linear);
		} else if (i >= p3_start && i < p3_start + peak_len) {
			src[i] = AudioFrame(peak3_linear, -peak3_linear);
		} else {
			src[i] = AudioFrame(PROBE_LEVEL, -PROBE_LEVEL);
		}
	}

	LocalVector<AudioFrame> dst;
	process_blocks(instance, src, dst);

	CHECK(max_abs_frame(dst) <= ceiling + CEILING_EPSILON);

	int check_start = tail_start + recovery_frames;
	for (int i = check_start; i < total_frames; i++) {
		CHECK(dst[i].left == doctest::Approx(PROBE_LEVEL).epsilon(UNITY_EPSILON));
		CHECK(dst[i].right == doctest::Approx(-PROBE_LEVEL).epsilon(UNITY_EPSILON));
	}
}

} // namespace TestAudioEffectHardLimiter

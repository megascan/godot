/**************************************************************************/
/*  test_audio_stream_wav.cpp                                             */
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

TEST_FORCE_LINK(test_audio_stream_wav)

#include "core/io/file_access.h"
#include "core/io/marshalls.h"
#include "core/math/math_defs.h"
#include "core/math/math_funcs.h"
#include "scene/resources/audio/audio_stream_wav.h"
#include "servers/audio/audio_server.h"
#include "tests/test_utils.h"

namespace TestAudioStreamWAV {

// Default wav rate for test cases.
constexpr float WAV_RATE = 44100;
/* Default wav count for test cases. 1 second of audio is used so that the file can be listened
to manually if needed. */
constexpr int WAV_COUNT = WAV_RATE;

float gen_wav(float frequency, float wav_rate, int wav_number) {
	// formula for generating a sin wave with given frequency.
	return Math::sin((Math::TAU * frequency / wav_rate) * wav_number);
}

/* Generates a 440Hz sin wave in channel 0 (mono channel or left stereo channel)
 * and a 261.63Hz wave in channel 1 (right stereo channel).
 * These waves correspond to the music notes A4 and C4 respectively.
 */
Vector<uint8_t> gen_pcm8_test(float wav_rate, int wav_count, bool stereo) {
	Vector<uint8_t> buffer;
	buffer.resize(stereo ? wav_count * 2 : wav_count);

	uint8_t *write_ptr = buffer.ptrw();
	for (int i = 0; i < buffer.size(); i++) {
		float wav;
		if (stereo) {
			if (i % 2 == 0) {
				wav = gen_wav(440, wav_rate, i / 2);
			} else {
				wav = gen_wav(261.63, wav_rate, i / 2);
			}
		} else {
			wav = gen_wav(440, wav_rate, i);
		}

		// Map sin wave to full range of 8-bit values.
		uint8_t wav_8bit = Math::fast_ftoi(((wav + 1) / 2) * UINT8_MAX);
		// Unlike the .wav format, AudioStreamWAV expects signed 8-bit wavs.
		int8_t wav_8bit_signed = wav_8bit - (INT8_MAX + 1);
		// Cast to uint8_t to match Vector<uint8_t> type, but this is really a signed value.
		write_ptr[i] = (uint8_t)wav_8bit_signed;
	}

	return buffer;
}

// Same as gen_pcm8_test but with 16-bit wavs.
Vector<uint8_t> gen_pcm16_test(float wav_rate, int wav_count, bool stereo) {
	Vector<uint8_t> buffer;
	buffer.resize(stereo ? wav_count * 4 : wav_count * 2);

	uint8_t *write_ptr = buffer.ptrw();
	for (int i = 0; i < buffer.size() / 2; i++) {
		float wav;
		if (stereo) {
			if (i % 2 == 0) {
				wav = gen_wav(440, wav_rate, i / 2);
			} else {
				wav = gen_wav(261.63, wav_rate, i / 2);
			}
		} else {
			wav = gen_wav(440, wav_rate, i);
		}

		// Map sin wave to full range of 16-bit values.
		uint16_t wav_16bit = Math::fast_ftoi(((wav + 1) / 2) * UINT16_MAX);
		// The .wav format expects wavs larger than 8 bits to be signed.
		int16_t wav_16bit_signed = wav_16bit - (INT16_MAX + 1);
		// Cast to uint16_t to match encode_uint16 type, but this is really a signed value.
		encode_uint16((uint16_t)wav_16bit_signed, write_ptr + (i * 2));
	}

	return buffer;
}

void run_test(String file_name, AudioStreamWAV::Format data_format, bool stereo, float wav_rate, float wav_count) {
	String save_path = TestUtils::get_temp_path(file_name);

	Vector<uint8_t> test_data;
	if (data_format == AudioStreamWAV::FORMAT_8_BITS) {
		test_data = gen_pcm8_test(wav_rate, wav_count, stereo);
	} else {
		test_data = gen_pcm16_test(wav_rate, wav_count, stereo);
	}

	Ref<AudioStreamWAV> stream = memnew(AudioStreamWAV);
	stream->set_mix_rate(wav_rate);
	CHECK(stream->get_mix_rate() == wav_rate);

	stream->set_format(data_format);
	CHECK(stream->get_format() == data_format);

	stream->set_stereo(stereo);
	CHECK(stream->is_stereo() == stereo);

	stream->set_data(test_data);
	CHECK(stream->get_data() == test_data);

	SUBCASE("Stream length is computed properly") {
		CHECK(stream->get_length() == doctest::Approx(double(wav_count / wav_rate)));
	}

	SUBCASE("Stream can be saved as .wav") {
		REQUIRE(stream->save_to_wav(save_path) == OK);

		Error error;
		Ref<FileAccess> wav_file = FileAccess::open(save_path, FileAccess::READ, &error);
		REQUIRE(error == OK);

		Dictionary options;
		Ref<AudioStreamWAV> loaded_stream = AudioStreamWAV::load_from_file(save_path, options);

		CHECK(loaded_stream->get_format() == stream->get_format());
		CHECK(loaded_stream->get_loop_mode() == stream->get_loop_mode());
		CHECK(loaded_stream->get_loop_begin() == stream->get_loop_begin());
		CHECK(loaded_stream->get_loop_end() == stream->get_loop_end());
		CHECK(loaded_stream->get_mix_rate() == stream->get_mix_rate());
		CHECK(loaded_stream->is_stereo() == stream->is_stereo());
		CHECK(loaded_stream->get_length() == stream->get_length());
		CHECK(loaded_stream->is_monophonic() == stream->is_monophonic());
		CHECK(loaded_stream->get_data() == stream->get_data());
	}
}

TEST_CASE("[Audio][AudioStreamWAV] Mono PCM8 format") {
	run_test("test_pcm8_mono.wav", AudioStreamWAV::FORMAT_8_BITS, false, WAV_RATE, WAV_COUNT);
}

TEST_CASE("[Audio][AudioStreamWAV] Mono PCM16 format") {
	run_test("test_pcm16_mono.wav", AudioStreamWAV::FORMAT_16_BITS, false, WAV_RATE, WAV_COUNT);
}

TEST_CASE("[Audio][AudioStreamWAV] Stereo PCM8 format") {
	run_test("test_pcm8_stereo.wav", AudioStreamWAV::FORMAT_8_BITS, true, WAV_RATE, WAV_COUNT);
}

TEST_CASE("[Audio][AudioStreamWAV] Stereo PCM16 format") {
	run_test("test_pcm16_stereo.wav", AudioStreamWAV::FORMAT_16_BITS, true, WAV_RATE, WAV_COUNT);
}

TEST_CASE("[Audio][AudioStreamWAV] Alternate mix rate") {
	run_test("test_pcm16_stereo_38000Hz.wav", AudioStreamWAV::FORMAT_16_BITS, true, 38000, 38000);
}

TEST_CASE("[Audio][AudioStreamWAV] save_to_wav() adds '.wav' file extension automatically") {
	String save_path = TestUtils::get_temp_path("test_wav_extension");
	Vector<uint8_t> test_data = gen_pcm8_test(WAV_RATE, WAV_COUNT, false);
	Ref<AudioStreamWAV> stream = memnew(AudioStreamWAV);
	stream->set_data(test_data);

	REQUIRE(stream->save_to_wav(save_path) == OK);
	Error error;
	Ref<FileAccess> wav_file = FileAccess::open(save_path + ".wav", FileAccess::READ, &error);
	CHECK(error == OK);
}

TEST_CASE("[Audio][AudioStreamWAV] Default values") {
	Ref<AudioStreamWAV> stream = memnew(AudioStreamWAV);
	CHECK(stream->get_format() == AudioStreamWAV::FORMAT_8_BITS);
	CHECK(stream->get_loop_mode() == AudioStreamWAV::LOOP_DISABLED);
	CHECK(stream->get_loop_begin() == 0);
	CHECK(stream->get_loop_end() == 0);
	CHECK(stream->get_mix_rate() == 44100);
	CHECK(stream->is_stereo() == false);
	CHECK(stream->get_length() == 0);
	CHECK(stream->is_monophonic() == false);
	CHECK(stream->get_data() == Vector<uint8_t>{});
}

TEST_CASE("[Audio][AudioStreamWAV] Save empty file") {
	run_test("test_empty.wav", AudioStreamWAV::FORMAT_8_BITS, false, WAV_RATE, 0);
}

TEST_CASE("[Audio][AudioStreamWAV] Saving IMA ADPCM is not supported") {
	String save_path = TestUtils::get_temp_path("test_adpcm.wav");
	Ref<AudioStreamWAV> stream = memnew(AudioStreamWAV);
	stream->set_format(AudioStreamWAV::FORMAT_IMA_ADPCM);
	ERR_PRINT_OFF;
	CHECK(stream->save_to_wav(save_path) == ERR_UNAVAILABLE);
	ERR_PRINT_ON;
}

Vector<AudioFrame> mix_stream_frames(const Ref<AudioStreamWAV> &p_stream, int p_frames, bool *r_is_playing = nullptr) {
	int mix_rate = (int)AudioServer::get_singleton()->get_mix_rate();
	p_stream->set_mix_rate(mix_rate);

	Ref<AudioStreamPlayback> playback = p_stream->instantiate_playback();
	REQUIRE(playback.is_valid());
	playback->start(0.0);

	// AudioStreamPlaybackResampled has a 2-frame cubic interpolation history delay at 1:1 mix rate.
	constexpr int RESAMPLE_DELAY = 2;
	Vector<AudioFrame> raw_buffer;
	raw_buffer.resize(p_frames + RESAMPLE_DELAY);
	playback->mix(raw_buffer.ptrw(), 1.0f, (int)raw_buffer.size());

	if (r_is_playing != nullptr) {
		*r_is_playing = playback->is_playing();
	}

	Vector<AudioFrame> result;
	result.resize(p_frames);
	for (int i = 0; i < p_frames; i++) {
		result.write[i] = raw_buffer[i + RESAMPLE_DELAY];
	}
	return result;
}

Ref<AudioStreamWAV> create_pcm_test_stream(AudioStreamWAV::Format p_format, bool p_stereo, int p_frames, Vector<AudioFrame> &r_expected_frames) {
	Ref<AudioStreamWAV> stream;
	stream.instantiate();
	stream->set_format(p_format);
	stream->set_stereo(p_stereo);

	r_expected_frames.resize(p_frames);
	Vector<uint8_t> data;

	if (p_format == AudioStreamWAV::FORMAT_8_BITS) {
		data.resize(p_frames * (p_stereo ? 2 : 1));
		uint8_t *w = data.ptrw();
		for (int i = 0; i < p_frames; i++) {
			int8_t left = (int8_t)(10 * (i + 1));
			int8_t right = p_stereo ? (int8_t)(-10 * (i + 1)) : left;
			if (p_stereo) {
				w[i * 2 + 0] = (uint8_t)left;
				w[i * 2 + 1] = (uint8_t)right;
			} else {
				w[i] = (uint8_t)left;
			}
			r_expected_frames.write[i] = AudioFrame(float(int32_t(left) * 256) / 32767.0f, float(int32_t(right) * 256) / 32767.0f);
		}
	} else {
		data.resize(p_frames * (p_stereo ? 4 : 2));
		uint8_t *w = data.ptrw();
		for (int i = 0; i < p_frames; i++) {
			int16_t left = (int16_t)(1000 * (i + 1));
			int16_t right = p_stereo ? (int16_t)(-1000 * (i + 1)) : left;
			if (p_stereo) {
				encode_uint16((uint16_t)left, w + i * 4);
				encode_uint16((uint16_t)right, w + i * 4 + 2);
			} else {
				encode_uint16((uint16_t)left, w + i * 2);
			}
			r_expected_frames.write[i] = AudioFrame(float(left) / 32767.0f, float(right) / 32767.0f);
		}
	}

	stream->set_data(data);
	return stream;
}

Ref<AudioStreamWAV> create_ima_adpcm_test_stream(bool p_stereo, int p_frames, int &r_len) {
	Ref<AudioStreamWAV> stream;
	stream.instantiate();
	stream->set_format(AudioStreamWAV::FORMAT_IMA_ADPCM);
	stream->set_stereo(p_stereo);

	Vector<uint8_t> dst_data;
	if (!p_stereo) {
		Vector<float> samples;
		samples.resize(p_frames);
		for (int i = 0; i < p_frames; i++) {
			samples.write[i] = Math::sin((Math::TAU * 440.0f / WAV_RATE) * (i + 1)) * 0.8f;
		}
		AudioStreamWAV::_compress_ima_adpcm(samples, dst_data);
		r_len = dst_data.size() * 2;
	} else {
		Vector<float> left;
		Vector<float> right;
		left.resize(p_frames);
		right.resize(p_frames);
		for (int i = 0; i < p_frames; i++) {
			left.write[i] = Math::sin((Math::TAU * 440.0f / WAV_RATE) * (i + 1)) * 0.8f;
			right.write[i] = Math::cos((Math::TAU * 261.63f / WAV_RATE) * (i + 1)) * 0.8f;
		}
		Vector<uint8_t> bleft;
		Vector<uint8_t> bright;
		AudioStreamWAV::_compress_ima_adpcm(left, bleft);
		AudioStreamWAV::_compress_ima_adpcm(right, bright);

		int dl = bleft.size();
		dst_data.resize(dl * 2);
		uint8_t *w = dst_data.ptrw();
		for (int i = 0; i < dl; i++) {
			w[i * 2 + 0] = bleft[i];
			w[i * 2 + 1] = bright[i];
		}
		r_len = dst_data.size();
	}

	stream->set_data(dst_data);
	return stream;
}

Ref<AudioStreamWAV> create_qoa_test_stream(bool p_stereo, int p_frames) {
	int mix_rate = (int)AudioServer::get_singleton()->get_mix_rate();
	int channels = p_stereo ? 2 : 1;

	Vector<float> samples;
	samples.resize(p_frames * channels);
	for (int i = 0; i < p_frames; i++) {
		float left = Math::sin((Math::TAU * 440.0f / float(mix_rate)) * (i + 1)) * 0.8f;
		if (p_stereo) {
			float right = Math::cos((Math::TAU * 261.63f / float(mix_rate)) * (i + 1)) * 0.8f;
			samples.write[i * 2 + 0] = left;
			samples.write[i * 2 + 1] = right;
		} else {
			samples.write[i] = left;
		}
	}

	qoa_desc desc = {};
	desc.samplerate = mix_rate;
	desc.samples = p_frames;
	desc.channels = channels;

	Vector<uint8_t> dst_data;
	AudioStreamWAV::_compress_qoa(samples, dst_data, &desc);

	Ref<AudioStreamWAV> stream;
	stream.instantiate();
	stream->set_format(AudioStreamWAV::FORMAT_QOA);
	stream->set_stereo(p_stereo);
	stream->set_mix_rate(mix_rate);
	stream->set_data(dst_data);
	return stream;
}

void check_frame_order(const Vector<AudioFrame> &p_actual, const Vector<AudioFrame> &p_reference, const Vector<int> &p_expected_indices) {
	REQUIRE(p_actual.size() == p_expected_indices.size());
	for (int i = 0; i < p_expected_indices.size(); i++) {
		const AudioFrame &expected = p_reference[p_expected_indices[i]];
		CHECK(p_actual[i].left == doctest::Approx(expected.left));
		CHECK(p_actual[i].right == doctest::Approx(expected.right));
	}
}

TEST_CASE("[Audio][AudioStreamWAV] Looping playback bounds and frame order for PCM8 and PCM16") {
	constexpr int LEN = 4;
	const AudioStreamWAV::Format formats[] = { AudioStreamWAV::FORMAT_8_BITS, AudioStreamWAV::FORMAT_16_BITS };
	const bool stereos[] = { false, true };

	for (AudioStreamWAV::Format format : formats) {
		for (bool stereo : stereos) {
			Vector<AudioFrame> ref;
			Ref<AudioStreamWAV> stream = create_pcm_test_stream(format, stereo, LEN, ref);

			// LOOP_FORWARD with loop_end == len (full range).
			stream->set_loop_mode(AudioStreamWAV::LOOP_FORWARD);
			stream->set_loop_begin(0);
			stream->set_loop_end(LEN);
			check_frame_order(mix_stream_frames(stream, 12), ref, { 0, 1, 2, 3, 0, 1, 2, 3, 0, 1, 2, 3 });

			// LOOP_FORWARD with loop_begin > 0 and loop_end == len.
			stream->set_loop_begin(1);
			stream->set_loop_end(LEN);
			check_frame_order(mix_stream_frames(stream, 10), ref, { 0, 1, 2, 3, 1, 2, 3, 1, 2, 3 });

			// LOOP_PINGPONG with loop_end == len (full range).
			stream->set_loop_mode(AudioStreamWAV::LOOP_PINGPONG);
			stream->set_loop_begin(0);
			stream->set_loop_end(LEN);
			check_frame_order(mix_stream_frames(stream, 13), ref, { 0, 1, 2, 3, 2, 1, 0, 1, 2, 3, 2, 1, 0 });

			// LOOP_PINGPONG with loop_begin > 0 and loop_end == len.
			stream->set_loop_begin(1);
			stream->set_loop_end(LEN);
			check_frame_order(mix_stream_frames(stream, 10), ref, { 0, 1, 2, 3, 2, 1, 2, 3, 2, 1 });

			// LOOP_BACKWARD with loop_end == len (full range).
			stream->set_loop_mode(AudioStreamWAV::LOOP_BACKWARD);
			stream->set_loop_begin(0);
			stream->set_loop_end(LEN);
			check_frame_order(mix_stream_frames(stream, 9), ref, { 0, 3, 2, 1, 0, 3, 2, 1, 0 });

			// LOOP_BACKWARD with loop_begin > 0 and loop_end == len.
			stream->set_loop_begin(1);
			stream->set_loop_end(LEN);
			check_frame_order(mix_stream_frames(stream, 9), ref, { 3, 2, 1, 3, 2, 1, 3, 2, 1 });
		}
	}
}

TEST_CASE("[Audio][AudioStreamWAV] Looping playback bounds for IMA ADPCM") {
	const bool stereos[] = { false, true };

	for (bool stereo : stereos) {
		int len = 0;
		Ref<AudioStreamWAV> stream = create_ima_adpcm_test_stream(stereo, 16, len);
		REQUIRE(len > 4);

		// Capture reference decoded frames with LOOP_DISABLED.
		stream->set_loop_mode(AudioStreamWAV::LOOP_DISABLED);
		Vector<AudioFrame> ref = mix_stream_frames(stream, len);

		// LOOP_FORWARD with loop_end == len.
		stream->set_loop_mode(AudioStreamWAV::LOOP_FORWARD);
		stream->set_loop_begin(0);
		stream->set_loop_end(len);
		Vector<int> expected_forward;
		expected_forward.resize(len * 2);
		for (int i = 0; i < len * 2; i++) {
			expected_forward.write[i] = i % len;
		}
		check_frame_order(mix_stream_frames(stream, len * 2), ref, expected_forward);

		// LOOP_FORWARD with loop_begin > 0 and loop_end == len.
		const int loop_begin = 4;
		stream->set_loop_begin(loop_begin);
		stream->set_loop_end(len);
		Vector<int> expected_sub;
		for (int i = 0; i < len; i++) {
			expected_sub.push_back(i);
		}
		for (int i = loop_begin; i < len; i++) {
			expected_sub.push_back(i);
		}
		check_frame_order(mix_stream_frames(stream, (int)expected_sub.size()), ref, expected_sub);

		// LOOP_PINGPONG with loop_end == len (IMA ADPCM maps looping to forward).
		stream->set_loop_mode(AudioStreamWAV::LOOP_PINGPONG);
		stream->set_loop_begin(0);
		stream->set_loop_end(len);
		check_frame_order(mix_stream_frames(stream, len * 2), ref, expected_forward);

		// LOOP_BACKWARD with loop_end == len (must stay in bounds with no OOB reads).
		stream->set_loop_mode(AudioStreamWAV::LOOP_BACKWARD);
		stream->set_loop_begin(0);
		stream->set_loop_end(len);
		Vector<AudioFrame> backward_frames = mix_stream_frames(stream, len * 2);
		CHECK(backward_frames.size() == len * 2);
	}
}

TEST_CASE("[Audio][AudioStreamWAV] Looping playback bounds and frame order for QOA") {
	const bool stereos[] = { false, true };

	for (bool stereo : stereos) {
		// Short QOA stream verifying exact frame order across all loop modes.
		constexpr int SHORT_LEN = 8;
		Ref<AudioStreamWAV> short_stream = create_qoa_test_stream(stereo, SHORT_LEN);

		short_stream->set_loop_mode(AudioStreamWAV::LOOP_DISABLED);
		Vector<AudioFrame> ref = mix_stream_frames(short_stream, SHORT_LEN);

		// LOOP_FORWARD with loop_end == len.
		short_stream->set_loop_mode(AudioStreamWAV::LOOP_FORWARD);
		short_stream->set_loop_begin(0);
		short_stream->set_loop_end(SHORT_LEN);
		check_frame_order(mix_stream_frames(short_stream, 16), ref, { 0, 1, 2, 3, 4, 5, 6, 7, 0, 1, 2, 3, 4, 5, 6, 7 });

		// LOOP_PINGPONG with loop_end == len.
		short_stream->set_loop_mode(AudioStreamWAV::LOOP_PINGPONG);
		short_stream->set_loop_begin(0);
		short_stream->set_loop_end(SHORT_LEN);
		check_frame_order(mix_stream_frames(short_stream, 22), ref, { 0, 1, 2, 3, 4, 5, 6, 7, 6, 5, 4, 3, 2, 1, 0, 1, 2, 3, 4, 5, 6, 7 });

		// LOOP_BACKWARD with loop_end == len.
		short_stream->set_loop_mode(AudioStreamWAV::LOOP_BACKWARD);
		short_stream->set_loop_begin(0);
		short_stream->set_loop_end(SHORT_LEN);
		check_frame_order(mix_stream_frames(short_stream, 17), ref, { 0, 7, 6, 5, 4, 3, 2, 1, 0, 7, 6, 5, 4, 3, 2, 1, 0 });

		// QOA frame boundary (samples == QOA_FRAME_LEN) with loop_end == len.
		constexpr int FULL_FRAME_LEN = QOA_FRAME_LEN;
		Ref<AudioStreamWAV> boundary_stream = create_qoa_test_stream(stereo, FULL_FRAME_LEN);
		boundary_stream->set_loop_mode(AudioStreamWAV::LOOP_DISABLED);
		Vector<AudioFrame> full_ref = mix_stream_frames(boundary_stream, FULL_FRAME_LEN);

		boundary_stream->set_loop_begin(0);
		boundary_stream->set_loop_end(FULL_FRAME_LEN);

		boundary_stream->set_loop_mode(AudioStreamWAV::LOOP_FORWARD);
		Vector<AudioFrame> fwd_out = mix_stream_frames(boundary_stream, FULL_FRAME_LEN + 4);
		CHECK(fwd_out[FULL_FRAME_LEN - 1].left == doctest::Approx(full_ref[FULL_FRAME_LEN - 1].left));
		CHECK(fwd_out[FULL_FRAME_LEN - 1].right == doctest::Approx(full_ref[FULL_FRAME_LEN - 1].right));
		CHECK(fwd_out[FULL_FRAME_LEN].left == doctest::Approx(full_ref[0].left));
		CHECK(fwd_out[FULL_FRAME_LEN].right == doctest::Approx(full_ref[0].right));
		CHECK(fwd_out[FULL_FRAME_LEN + 1].left == doctest::Approx(full_ref[1].left));
		CHECK(fwd_out[FULL_FRAME_LEN + 1].right == doctest::Approx(full_ref[1].right));

		boundary_stream->set_loop_mode(AudioStreamWAV::LOOP_PINGPONG);
		Vector<AudioFrame> pp_out = mix_stream_frames(boundary_stream, FULL_FRAME_LEN + 4);
		CHECK(pp_out[FULL_FRAME_LEN - 1].left == doctest::Approx(full_ref[FULL_FRAME_LEN - 1].left));
		CHECK(pp_out[FULL_FRAME_LEN - 1].right == doctest::Approx(full_ref[FULL_FRAME_LEN - 1].right));
		CHECK(pp_out[FULL_FRAME_LEN].left == doctest::Approx(full_ref[FULL_FRAME_LEN - 2].left));
		CHECK(pp_out[FULL_FRAME_LEN].right == doctest::Approx(full_ref[FULL_FRAME_LEN - 2].right));
		CHECK(pp_out[FULL_FRAME_LEN + 1].left == doctest::Approx(full_ref[FULL_FRAME_LEN - 3].left));
		CHECK(pp_out[FULL_FRAME_LEN + 1].right == doctest::Approx(full_ref[FULL_FRAME_LEN - 3].right));

		boundary_stream->set_loop_mode(AudioStreamWAV::LOOP_BACKWARD);
		Vector<AudioFrame> bwd_out = mix_stream_frames(boundary_stream, 4);
		CHECK(bwd_out[0].left == doctest::Approx(full_ref[0].left));
		CHECK(bwd_out[0].right == doctest::Approx(full_ref[0].right));
		CHECK(bwd_out[1].left == doctest::Approx(full_ref[FULL_FRAME_LEN - 1].left));
		CHECK(bwd_out[1].right == doctest::Approx(full_ref[FULL_FRAME_LEN - 1].right));
		CHECK(bwd_out[2].left == doctest::Approx(full_ref[FULL_FRAME_LEN - 2].left));
		CHECK(bwd_out[2].right == doctest::Approx(full_ref[FULL_FRAME_LEN - 2].right));
	}
}

TEST_CASE("[Audio][AudioStreamWAV] Looping edge cases") {
	SUBCASE("Zero computed frame length returns silence without underflow") {
		Ref<AudioStreamWAV> stream;
		stream.instantiate();
		stream->set_format(AudioStreamWAV::FORMAT_16_BITS);
		stream->set_stereo(false);
		stream->set_loop_mode(AudioStreamWAV::LOOP_FORWARD);
		stream->set_loop_begin(0);
		stream->set_loop_end(1);
		Vector<uint8_t> truncated = { 0x42 }; // 1 byte -> 0 frames in 16-bit PCM.
		stream->set_data(truncated);

		Vector<AudioFrame> out = mix_stream_frames(stream, 8);
		for (int i = 0; i < out.size(); i++) {
			CHECK(out[i].left == 0.0f);
			CHECK(out[i].right == 0.0f);
		}
	}

	SUBCASE("Empty or inverted loop range stops cleanly") {
		Vector<AudioFrame> ref;
		Ref<AudioStreamWAV> stream = create_pcm_test_stream(AudioStreamWAV::FORMAT_16_BITS, false, 4, ref);
		const AudioStreamWAV::LoopMode modes[] = {
			AudioStreamWAV::LOOP_FORWARD,
			AudioStreamWAV::LOOP_PINGPONG,
			AudioStreamWAV::LOOP_BACKWARD,
		};

		for (AudioStreamWAV::LoopMode mode : modes) {
			stream->set_loop_mode(mode);

			// Default loop_begin = 0, loop_end = 0.
			stream->set_loop_begin(0);
			stream->set_loop_end(0);
			bool playing = true;
			Vector<AudioFrame> out = mix_stream_frames(stream, 8, &playing);
			CHECK_FALSE(playing);
			for (int i = 0; i < out.size(); i++) {
				CHECK(out[i].left == 0.0f);
				CHECK(out[i].right == 0.0f);
			}

			// Inverted loop_begin > loop_end.
			stream->set_loop_begin(3);
			stream->set_loop_end(1);
			playing = true;
			out = mix_stream_frames(stream, 8, &playing);
			CHECK_FALSE(playing);
			for (int i = 0; i < out.size(); i++) {
				CHECK(out[i].left == 0.0f);
				CHECK(out[i].right == 0.0f);
			}
		}
	}

	SUBCASE("Single-frame ping-pong loop stays on that single frame") {
		Vector<AudioFrame> ref;
		Ref<AudioStreamWAV> stream = create_pcm_test_stream(AudioStreamWAV::FORMAT_16_BITS, true, 4, ref);
		stream->set_loop_mode(AudioStreamWAV::LOOP_PINGPONG);
		stream->set_loop_begin(2);
		stream->set_loop_end(3);

		check_frame_order(mix_stream_frames(stream, 8), ref, { 0, 1, 2, 2, 2, 2, 2, 2 });
	}

	SUBCASE("Runtime out-of-range loop_begin and loop_end are clamped safely") {
		Vector<AudioFrame> ref;
		Ref<AudioStreamWAV> stream = create_pcm_test_stream(AudioStreamWAV::FORMAT_16_BITS, true, 4, ref);
		stream->set_loop_begin(-10);
		stream->set_loop_end(100);

		stream->set_loop_mode(AudioStreamWAV::LOOP_FORWARD);
		check_frame_order(mix_stream_frames(stream, 10), ref, { 0, 1, 2, 3, 0, 1, 2, 3, 0, 1 });

		stream->set_loop_mode(AudioStreamWAV::LOOP_PINGPONG);
		check_frame_order(mix_stream_frames(stream, 10), ref, { 0, 1, 2, 3, 2, 1, 0, 1, 2, 3 });

		stream->set_loop_mode(AudioStreamWAV::LOOP_BACKWARD);
		check_frame_order(mix_stream_frames(stream, 9), ref, { 0, 3, 2, 1, 0, 3, 2, 1, 0 });
	}
}

} // namespace TestAudioStreamWAV

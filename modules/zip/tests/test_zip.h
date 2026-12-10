/**************************************************************************/
/*  test_zip.h                                                            */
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

#include "../zip_packer.h"
#include "../zip_reader.h"

#include "tests/test_macros.h"
#include "tests/test_utils.h"

namespace TestZip {

void check_file_size(const String &p_path, int p_expected_size);

TEST_CASE("[ZIPPacker] default compression") {
	const String path = TestUtils::get_temp_path("compressed.zip");
	Ref<ZIPPacker> packer;
	packer.instantiate();
	Error open_result = packer->open(path, ZIPPacker::APPEND_CREATE);
	CHECK(open_result == OK);
	Error start_file_result = packer->start_file("demo.txt");
	CHECK(start_file_result == OK);
	String text = "hello world!";
	Error write_file_result = packer->write_file(text.to_utf8_buffer());
	CHECK(write_file_result == OK);
	Error close_file_result = packer->close_file();
	CHECK(close_file_result == OK);
	Error close_result = packer->close();
	CHECK(close_result == OK);
	check_file_size(path, 128);
}

TEST_CASE("[ZIPPacker] no compression") {
	const String path = TestUtils::get_temp_path("uncompressed.zip");
	Ref<ZIPPacker> packer;
	packer.instantiate();
	Error open_result = packer->open(path, ZIPPacker::APPEND_CREATE);
	CHECK(open_result == OK);
	packer->set_compression_level(ZIPPacker::COMPRESSION_NONE);
	Error start_file_result = packer->start_file("demo.txt");
	CHECK(start_file_result == OK);
	String text = "hello world!";
	Error write_file_result = packer->write_file(text.to_utf8_buffer());
	CHECK(write_file_result == OK);
	Error close_file_result = packer->close_file();
	CHECK(close_file_result == OK);
	Error close_result = packer->close();
	CHECK(close_result == OK);
	check_file_size(path, 131);
}

TEST_CASE("[ZIPReader] read files") {
	String test_data = String("modules/zip/tests/data/").path_join("test.zip");
	Ref<ZIPReader> reader;
	reader.instantiate();
	Error open_result = reader->open(test_data);
	CHECK(open_result == OK);

	const String hello_path = "hello.txt";
	const String world_path = "world.txt";
	PackedStringArray expected_files;
	expected_files.push_back(hello_path);
	expected_files.push_back(world_path);
	CHECK(reader->get_files() == expected_files);

	const String expected_hello_text = "hello world!";
	const String expected_world_text = "game over!";
	PackedByteArray hello_bytes = reader->read_file(hello_path, false);
	PackedByteArray world_bytes = reader->read_file(world_path, true);
	CHECK(hello_bytes == expected_hello_text.to_utf8_buffer());
	CHECK(world_bytes == expected_world_text.to_utf8_buffer());

	CHECK(reader->get_compression_level(hello_path, true) == 6);
	CHECK(reader->get_compression_level(world_path, false) == 9);
}

TEST_CASE("[ZIPReader] truncated entry after valid entry") {
	const String path = TestUtils::get_temp_path("truncated_entry.zip");
	{
		Ref<ZIPPacker> packer;
		packer.instantiate();
		REQUIRE(packer->open(path, ZIPPacker::APPEND_CREATE) == OK);

		REQUIRE(packer->start_file("valid.txt") == OK);
		REQUIRE(packer->write_file(String("hello").to_utf8_buffer()) == OK);
		REQUIRE(packer->close_file() == OK);

		REQUIRE(packer->start_file("truncated.txt") == OK);
		REQUIRE(packer->write_file(String("world").to_utf8_buffer()) == OK);
		REQUIRE(packer->close_file() == OK);

		REQUIRE(packer->close() == OK);
	}

	// Corrupt the second Central Directory file header's size_filename so it
	// extends past EOF, causing unzGetCurrentFileInfo64 to fail when reading the filename.
	PackedByteArray bytes = FileAccess::get_file_as_bytes(path);
	REQUIRE(!bytes.is_empty());

	int cd_header_count = 0;
	int second_cd_offset = -1;
	for (int i = 0; i <= bytes.size() - 46; i++) {
		if (bytes[i] == 0x50 && bytes[i + 1] == 0x4b && bytes[i + 2] == 0x01 && bytes[i + 3] == 0x02) {
			cd_header_count++;
			if (cd_header_count == 2) {
				second_cd_offset = i;
				break;
			}
		}
	}
	REQUIRE(second_cd_offset >= 0);

	// Central Directory file header offset 28..29 is the 16-bit little-endian filename length.
	bytes.write[second_cd_offset + 28] = 0xe8;
	bytes.write[second_cd_offset + 29] = 0x03; // 1000 bytes, well past EOF.

	{
		Ref<FileAccess> fa = FileAccess::open(path, FileAccess::WRITE);
		REQUIRE(fa.is_valid());
		fa->store_buffer(bytes.ptr(), bytes.size());
	}

	Ref<ZIPReader> reader;
	reader.instantiate();
	REQUIRE(reader->open(path) == OK);

	PackedStringArray expected_files;
	expected_files.push_back("valid.txt");
	CHECK(reader->get_files() == expected_files);
	CHECK(reader->read_file("valid.txt", true) == String("hello").to_utf8_buffer());

	ERR_PRINT_OFF;
	CHECK(reader->read_file("truncated.txt", true).is_empty());
	ERR_PRINT_ON;
}

TEST_CASE("[ZIPReader] long filename over 16384 bytes") {
	const String path = TestUtils::get_temp_path("long_filename.zip");
	const String long_filename = String("a").repeat(16500) + ".txt";
	REQUIRE(long_filename.utf8().length() == 16504);
	const String expected_text = "long filename content";

	{
		Ref<ZIPPacker> packer;
		packer.instantiate();
		REQUIRE(packer->open(path, ZIPPacker::APPEND_CREATE) == OK);
		REQUIRE(packer->start_file(long_filename) == OK);
		REQUIRE(packer->write_file(expected_text.to_utf8_buffer()) == OK);
		REQUIRE(packer->close_file() == OK);
		REQUIRE(packer->close() == OK);
	}

	Ref<ZIPReader> reader;
	reader.instantiate();
	REQUIRE(reader->open(path) == OK);

	PackedStringArray expected_files;
	expected_files.push_back(long_filename);
	CHECK(reader->get_files() == expected_files);
	CHECK(reader->read_file(long_filename, true) == expected_text.to_utf8_buffer());
}

TEST_CASE("[ZIPReader] exact 16384-byte filename") {
	const String path = TestUtils::get_temp_path("exact_16384_filename.zip");
	const String exact_filename = String("b").repeat(16380) + ".txt";
	REQUIRE(exact_filename.utf8().length() == 16384);
	const String expected_text = "exact boundary content";

	{
		Ref<ZIPPacker> packer;
		packer.instantiate();
		REQUIRE(packer->open(path, ZIPPacker::APPEND_CREATE) == OK);
		REQUIRE(packer->start_file(exact_filename) == OK);
		REQUIRE(packer->write_file(expected_text.to_utf8_buffer()) == OK);
		REQUIRE(packer->close_file() == OK);
		REQUIRE(packer->close() == OK);
	}

	Ref<ZIPReader> reader;
	reader.instantiate();
	REQUIRE(reader->open(path) == OK);

	PackedStringArray expected_files;
	expected_files.push_back(exact_filename);
	CHECK(reader->get_files() == expected_files);
	CHECK(reader->read_file(exact_filename, true) == expected_text.to_utf8_buffer());
}

} // namespace TestZip

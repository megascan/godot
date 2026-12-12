/**************************************************************************/
/*  test_os.cpp                                                           */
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

TEST_FORCE_LINK(test_os)

#include "core/os/os.h"

#ifdef LINUXBSD_ENABLED
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/object/object.h"
#include "drivers/unix/dir_access_unix.h"
#include "tests/test_utils.h"

#include <sys/stat.h>
#include <unistd.h>
#endif

namespace TestOS {

TEST_CASE("[OS] Environment variables") {
#ifdef WINDOWS_ENABLED
	CHECK_MESSAGE(
			OS::get_singleton()->has_environment("USERPROFILE"),
			"The USERPROFILE environment variable should be present.");
#else
	CHECK_MESSAGE(
			OS::get_singleton()->has_environment("HOME"),
			"The HOME environment variable should be present.");
#endif
}

TEST_CASE("[OS] UTF-8 environment variables") {
	String value = String::utf8("hell\xc3\xb6"); // "hellö", UTF-8 encoded

	OS::get_singleton()->set_environment("HELLO", value);
	String val = OS::get_singleton()->get_environment("HELLO");
	CHECK_MESSAGE(
			val == value,
			"The previously-set HELLO environment variable should return the expected value.");
	CHECK_MESSAGE(
			val.length() == 5,
			"The previously-set HELLO environment variable was decoded as UTF-8 and should have a length of 5.");
	OS::get_singleton()->unset_environment("HELLO");
}

TEST_CASE("[OS] Non-UTF-8 environment variables") {
	String value = String("\xff t\xf6rkylempij\xe4vongahdus"); // hex FF and a Finnish pangram, latin-1
	OS::get_singleton()->set_environment("HELLO", value);
	String val = OS::get_singleton()->get_environment("HELLO");
	CHECK_MESSAGE(
			val == value,
			"The previously-set HELLO environment variable should return the expected value.");
	CHECK_MESSAGE(
			val.length() == 23,
			"The previously-set HELLO environment variable was not decoded from Latin-1.");
	OS::get_singleton()->unset_environment("HELLO");
}

TEST_CASE("[OS] Command line arguments") {
	List<String> arguments = OS::get_singleton()->get_cmdline_args();
	bool found = false;
	for (const String &arg : arguments) {
		if (arg == "--test") {
			found = true;
			break;
		}
	}
	CHECK_MESSAGE(
			found,
			"The `--test` option must be present in the list of command line arguments.");
}

TEST_CASE("[OS] Executable and data paths") {
	CHECK_MESSAGE(
			OS::get_singleton()->get_executable_path().is_absolute_path(),
			"The executable path returned should be an absolute path.");
	CHECK_MESSAGE(
			OS::get_singleton()->get_data_path().is_absolute_path(),
			"The user data path returned should be an absolute path.");
	CHECK_MESSAGE(
			OS::get_singleton()->get_config_path().is_absolute_path(),
			"The user configuration path returned should be an absolute path.");
	CHECK_MESSAGE(
			OS::get_singleton()->get_cache_path().is_absolute_path(),
			"The cache path returned should be an absolute path.");
}

TEST_CASE("[OS] Ticks") {
	CHECK_MESSAGE(
			OS::get_singleton()->get_ticks_usec() > 1000,
			"The returned ticks (in microseconds) must be greater than 1,000.");
	CHECK_MESSAGE(
			OS::get_singleton()->get_ticks_msec() > 1,
			"The returned ticks (in milliseconds) must be greater than 1.");
}

TEST_CASE("[OS] Feature tags") {
#ifdef TOOLS_ENABLED
	CHECK_MESSAGE(
			OS::get_singleton()->has_feature("editor"),
			"The binary has the \"editor\" feature tag.");
	CHECK_MESSAGE(
			!OS::get_singleton()->has_feature("template"),
			"The binary does not have the \"template\" feature tag.");
	CHECK_MESSAGE(
			!OS::get_singleton()->has_feature("template_debug"),
			"The binary does not have the \"template_debug\" feature tag.");
	CHECK_MESSAGE(
			!OS::get_singleton()->has_feature("template_release"),
			"The binary does not have the \"template_release\" feature tag.");
#else
	CHECK_MESSAGE(
			!OS::get_singleton()->has_feature("editor"),
			"The binary does not have the \"editor\" feature tag.");
	CHECK_MESSAGE(
			OS::get_singleton()->has_feature("template"),
			"The binary has the \"template\" feature tag.");
#ifdef DEBUG_ENABLED
	CHECK_MESSAGE(
			OS::get_singleton()->has_feature("template_debug"),
			"The binary has the \"template_debug\" feature tag.");
	CHECK_MESSAGE(
			!OS::get_singleton()->has_feature("template_release"),
			"The binary does not have the \"template_release\" feature tag.");
#else
	CHECK_MESSAGE(
			!OS::get_singleton()->has_feature("template_debug"),
			"The binary does not have the \"template_debug\" feature tag.");
	CHECK_MESSAGE(
			OS::get_singleton()->has_feature("template_release"),
			"The binary has the \"template_release\" feature tag.");
#endif // DEBUG_ENABLED
#endif // TOOLS_ENABLED
}

TEST_CASE("[OS] Process ID") {
	CHECK_MESSAGE(
			OS::get_singleton()->get_process_id() >= 1,
			"The returned process ID should be greater than zero.");
}

TEST_CASE("[OS] Processor count and memory information") {
	CHECK_MESSAGE(
			OS::get_singleton()->get_processor_count() >= 1,
			"The returned processor count should be greater than zero.");
#ifdef DEBUG_ENABLED
	CHECK_MESSAGE(
			OS::get_singleton()->get_static_memory_usage() >= 1,
			"The returned static memory usage should be greater than zero.");
	CHECK_MESSAGE(
			OS::get_singleton()->get_static_memory_peak_usage() >= 1,
			"The returned static memory peak usage should be greater than zero.");
#endif // DEBUG_ENABLED
}

TEST_CASE("[OS] Execute") {
#ifdef WINDOWS_ENABLED
	List<String> arguments;
	arguments.push_back("/C");
	arguments.push_back("dir > NUL");
	int exit_code;
	const Error err = OS::get_singleton()->execute("cmd", arguments, nullptr, &exit_code);
	CHECK_MESSAGE(
			err == OK,
			"(Running the command `cmd /C \"dir > NUL\"` returns the expected Godot error code (OK).");
	CHECK_MESSAGE(
			exit_code == 0,
			"Running the command `cmd /C \"dir > NUL\"` returns a zero (successful) exit code.");
#else
	List<String> arguments;
	arguments.push_back("-c");
	arguments.push_back("ls > /dev/null");
	int exit_code;
	const Error err = OS::get_singleton()->execute("sh", arguments, nullptr, &exit_code);
	CHECK_MESSAGE(
			err == OK,
			"(Running the command `sh -c \"ls > /dev/null\"` returns the expected Godot error code (OK).");
	CHECK_MESSAGE(
			exit_code == 0,
			"Running the command `sh -c \"ls > /dev/null\"` returns a zero (successful) exit code.");
#endif
}

#ifdef LINUXBSD_ENABLED
class CountingDirAccessUnix : public DirAccessUnix {
public:
	static inline int created_count = 0;

	CountingDirAccessUnix() {
		created_count++;
	}
};

struct ScopedDirAccessCounter {
	ScopedDirAccessCounter() {
		CountingDirAccessUnix::created_count = 0;
		DirAccess::make_default<CountingDirAccessUnix>(DirAccess::ACCESS_RESOURCES);
		DirAccess::make_default<CountingDirAccessUnix>(DirAccess::ACCESS_USERDATA);
		DirAccess::make_default<CountingDirAccessUnix>(DirAccess::ACCESS_FILESYSTEM);
	}

	~ScopedDirAccessCounter() {
		DirAccess::make_default<DirAccessUnix>(DirAccess::ACCESS_RESOURCES);
		DirAccess::make_default<DirAccessUnix>(DirAccess::ACCESS_USERDATA);
		DirAccess::make_default<DirAccessUnix>(DirAccess::ACCESS_FILESYSTEM);
	}
};

static Vector<String> _find_temp_library_files(const String &p_dir_path, const String &p_lib_filename) {
	Vector<String> matches;
	Ref<DirAccess> dir = DirAccess::open(p_dir_path);
	if (dir.is_null()) {
		return matches;
	}
	dir->set_include_hidden(true);
	dir->list_dir_begin();
	String prefix = "." + p_lib_filename + ".~";
	String entry = dir->get_next();
	while (!entry.is_empty()) {
		if (!dir->current_is_dir() && entry.begins_with(prefix)) {
			matches.push_back(p_dir_path.path_join(entry));
		}
		entry = dir->get_next();
	}
	dir->list_dir_end();
	return matches;
}

static bool _compile_test_shared_library(const String &p_dir_path, const String &p_lib_path) {
	String src_path = p_dir_path.path_join("test_dynlib.c");
	{
		Ref<FileAccess> f = FileAccess::open(src_path, FileAccess::WRITE);
		if (f.is_null()) {
			return false;
		}
		// Include a multi-page read-only payload so reading it after truncating
		// the original file faults untouched pages (which triggers SIGBUS if
		// dlopen mapped the original file directly).
		f->store_string(
				"#include <stddef.h>\n"
				"static const unsigned char payload[65536] = { [0] = 7, [32768] = 19, [65535] = 16 };\n"
				"int godot_test_dynlib_value(void) {\n"
				"\treturn (int)payload[0] + (int)payload[32768] + (int)payload[65535];\n"
				"}\n");
	}

	const char *compilers[] = { "cc", "gcc", "clang" };
	for (const char *compiler : compilers) {
		List<String> args;
		args.push_back("-shared");
		args.push_back("-fPIC");
		args.push_back("-o");
		args.push_back(p_lib_path);
		args.push_back(src_path);
		int exit_code = -1;
		String output;
		Error err = OS::get_singleton()->execute(compiler, args, &output, &exit_code, true);
		if (err == OK && exit_code == 0 && FileAccess::exists(p_lib_path)) {
			DirAccess::remove_absolute(src_path);
			return true;
		}
	}

	DirAccess::remove_absolute(src_path);
	return false;
}

TEST_CASE("[OS] Dynamic library temp files on Linux") {
	String test_dir = TestUtils::get_temp_path(vformat("os_dynlib_test_%d", OS::get_singleton()->get_process_id()));
	REQUIRE_EQ(DirAccess::make_dir_recursive_absolute(test_dir), OK);

	// 1. Failed dlopen with generate_temp_files = true must not leak a temp file.
	{
		String invalid_lib_filename = "libinvalid_test.so";
		String invalid_lib_path = test_dir.path_join(invalid_lib_filename);
		{
			Ref<FileAccess> f = FileAccess::open(invalid_lib_path, FileAccess::WRITE);
			REQUIRE(f.is_valid());
			f->store_string("not an ELF shared library");
		}

		void *handle = nullptr;
		String resolved_path;
		OS::GDExtensionData data;
		data.r_resolved_path = &resolved_path;
		data.generate_temp_files = true;

		ERR_PRINT_OFF;
		Error err = OK;
		int object_count_before = 0;
		int object_count_after = 0;
		int dir_access_created = 0;
		{
			ScopedDirAccessCounter dir_counter;
			object_count_before = ObjectDB::get_object_count();
			err = OS::get_singleton()->open_dynamic_library(invalid_lib_path, handle, &data);
			object_count_after = ObjectDB::get_object_count();
			dir_access_created = CountingDirAccessUnix::created_count;
		}
		ERR_PRINT_ON;

		CHECK_EQ(err, ERR_CANT_OPEN);
		CHECK_EQ(handle, nullptr);
		CHECK_EQ(dir_access_created, 0);
		CHECK_EQ(object_count_after, object_count_before);
		CHECK(_find_temp_library_files(test_dir, invalid_lib_filename).is_empty());

		DirAccess::remove_absolute(invalid_lib_path);
	}

	// 2. Valid shared library tests (temp copy, in-place truncation safety, cleanup, and generate_temp_files = false).
	String lib_filename = "libgodot_os_test.so";
	String lib_path = test_dir.path_join(lib_filename);
	if (_compile_test_shared_library(test_dir, lib_path)) {
		// 2a. generate_temp_files = false should not create any hidden sibling temp files.
		{
			void *handle = nullptr;
			String resolved_path;
			OS::GDExtensionData data;
			data.r_resolved_path = &resolved_path;
			data.generate_temp_files = false;

			REQUIRE_EQ(OS::get_singleton()->open_dynamic_library(lib_path, handle, &data), OK);
			REQUIRE_NE(handle, nullptr);
			CHECK_EQ(resolved_path, lib_path);
			CHECK(_find_temp_library_files(test_dir, lib_filename).is_empty());

			CHECK_EQ(OS::get_singleton()->close_dynamic_library(handle), OK);
		}

		// 2b. Read-only directory with generate_temp_files = true should fall back
		// to direct dlopen with a warning, set r_resolved_path, resolve symbols,
		// and leave no temp files.
		if (geteuid() != 0) {
			String ro_dir = test_dir.path_join("readonly_dir");
			REQUIRE_EQ(DirAccess::make_dir_recursive_absolute(ro_dir), OK);
			String ro_lib_path = ro_dir.path_join(lib_filename);
			REQUIRE_EQ(DirAccess::copy_absolute(lib_path, ro_lib_path), OK);
			REQUIRE_EQ(::chmod(ro_dir.utf8().get_data(), 0555), 0);

			void *handle = nullptr;
			String resolved_path;
			OS::GDExtensionData data;
			data.r_resolved_path = &resolved_path;
			data.generate_temp_files = true;

			ERR_PRINT_OFF;
			Error err = OS::get_singleton()->open_dynamic_library(ro_lib_path, handle, &data);
			ERR_PRINT_ON;

			REQUIRE_EQ(err, OK);
			REQUIRE_NE(handle, nullptr);
			CHECK_EQ(resolved_path, ro_lib_path);
			CHECK(_find_temp_library_files(ro_dir, lib_filename).is_empty());

			void *sym = nullptr;
			REQUIRE_EQ(OS::get_singleton()->get_dynamic_library_symbol_handle(handle, "godot_test_dynlib_value", sym, false), OK);
			REQUIRE_NE(sym, nullptr);
			using TestFn = int (*)();
			CHECK_EQ(reinterpret_cast<TestFn>(sym)(), 42);

			CHECK_EQ(OS::get_singleton()->close_dynamic_library(handle), OK);
			CHECK(_find_temp_library_files(ro_dir, lib_filename).is_empty());

			REQUIRE_EQ(::chmod(ro_dir.utf8().get_data(), 0755), 0);
			DirAccess::remove_absolute(ro_lib_path);
			DirAccess::remove_absolute(ro_dir);
		}

		// 2c. Exclusive temp creation must not overwrite or remove pre-existing stale files.
		{
			String stale_path = test_dir.path_join(vformat(".%s.~%d_1", lib_filename, OS::get_singleton()->get_process_id()));
			{
				Ref<FileAccess> f = FileAccess::open(stale_path, FileAccess::WRITE);
				REQUIRE(f.is_valid());
				f->store_string("stale-temp-file");
			}

			void *handle = nullptr;
			String resolved_path;
			OS::GDExtensionData data;
			data.r_resolved_path = &resolved_path;
			data.generate_temp_files = true;

			REQUIRE_EQ(OS::get_singleton()->open_dynamic_library(lib_path, handle, &data), OK);
			REQUIRE_NE(handle, nullptr);
			CHECK_EQ(resolved_path, lib_path);
			CHECK_EQ(_find_temp_library_files(test_dir, lib_filename).size(), 2);
			CHECK_EQ(FileAccess::get_file_as_string(stale_path), "stale-temp-file");

			CHECK_EQ(OS::get_singleton()->close_dynamic_library(handle), OK);
			Vector<String> remaining = _find_temp_library_files(test_dir, lib_filename);
			CHECK_EQ(remaining.size(), 1);
			CHECK_EQ(remaining[0], stale_path);
			CHECK_EQ(FileAccess::get_file_as_string(stale_path), "stale-temp-file");

			DirAccess::remove_absolute(stale_path);
		}

		// 2d. generate_temp_files = true should copy to a hidden sibling file,
		// keep r_resolved_path pointing to the original file, survive truncating
		// the original file in place, and remove the temp file on close.
		{
			void *handle = nullptr;
			String resolved_path;
			OS::GDExtensionData data;
			data.r_resolved_path = &resolved_path;
			data.generate_temp_files = true;

			REQUIRE_EQ(OS::get_singleton()->open_dynamic_library(lib_path, handle, &data), OK);
			REQUIRE_NE(handle, nullptr);
			CHECK_EQ(resolved_path, lib_path);

			Vector<String> temp_files = _find_temp_library_files(test_dir, lib_filename);
			CHECK_EQ(temp_files.size(), 1);

			// Truncate the original .so file in place (simulating an in-place rebuild).
			{
				Ref<FileAccess> f = FileAccess::open(lib_path, FileAccess::WRITE);
				REQUIRE(f.is_valid());
			}
			CHECK_EQ(FileAccess::get_size(lib_path), 0);

			// Invoke the symbol from the loaded library; this would SIGBUS if the original file were mapped directly.
			void *sym = nullptr;
			REQUIRE_EQ(OS::get_singleton()->get_dynamic_library_symbol_handle(handle, "godot_test_dynlib_value", sym, false), OK);
			REQUIRE_NE(sym, nullptr);
			using TestFn = int (*)();
			CHECK_EQ(reinterpret_cast<TestFn>(sym)(), 42);

			// Closing must remove the temp file via POSIX unlink without instantiating DirAccess or growing ObjectDB.
			Error close_err = FAILED;
			int object_count_before = 0;
			int object_count_after = 0;
			int dir_access_created = 0;
			bool temp_exists_after_close = true;
			{
				ScopedDirAccessCounter dir_counter;
				object_count_before = ObjectDB::get_object_count();
				close_err = OS::get_singleton()->close_dynamic_library(handle);
				object_count_after = ObjectDB::get_object_count();
				dir_access_created = CountingDirAccessUnix::created_count;
				temp_exists_after_close = (::access(temp_files[0].utf8().get_data(), F_OK) == 0);
			}
			CHECK_EQ(close_err, OK);
			CHECK_EQ(dir_access_created, 0);
			CHECK_EQ(object_count_after, object_count_before);
			CHECK_FALSE(temp_exists_after_close);
			CHECK(_find_temp_library_files(test_dir, lib_filename).is_empty());
		}

		DirAccess::remove_absolute(lib_path);
	}

	DirAccess::remove_absolute(test_dir);
}
#endif // LINUXBSD_ENABLED

} // namespace TestOS

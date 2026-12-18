/**************************************************************************/
/*  test_thread.cpp                                                       */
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

TEST_FORCE_LINK(test_thread)

#if defined(WINDOWS_ENABLED) && defined(THREADS_ENABLED)

#include "core/os/thread.h"

#include <windows.h>

namespace TestThread {

struct PriorityCapture {
	int priority = THREAD_PRIORITY_ERROR_RETURN;
};

static void capture_priority(void *p_userdata) {
	PriorityCapture *capture = static_cast<PriorityCapture *>(p_userdata);
	capture->priority = GetThreadPriority(GetCurrentThread());
}

static int run_thread_with_priority(Thread::Priority p_priority) {
	PriorityCapture capture;
	Thread::Settings settings;
	settings.priority = p_priority;

	Thread thread;
	thread.start(capture_priority, &capture, settings);
	thread.wait_to_finish();
	return capture.priority;
}

TEST_CASE("[Thread] Windows thread priority") {
	CHECK(run_thread_with_priority(Thread::PRIORITY_LOW) == THREAD_PRIORITY_BELOW_NORMAL);
	CHECK(run_thread_with_priority(Thread::PRIORITY_NORMAL) == THREAD_PRIORITY_NORMAL);
	CHECK(run_thread_with_priority(Thread::PRIORITY_HIGH) == THREAD_PRIORITY_ABOVE_NORMAL);

	ERR_PRINT_OFF;
	CHECK(run_thread_with_priority(static_cast<Thread::Priority>(99)) == THREAD_PRIORITY_NORMAL);
	ERR_PRINT_ON;
}

} // namespace TestThread

#endif // defined(WINDOWS_ENABLED) && defined(THREADS_ENABLED)

/**************************************************************************/
/*  test_jolt_job_system.h                                                */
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

#include "tests/test_macros.h"

namespace TestJoltJobSystem {

void test_adaptive_concurrency_transitions();
void test_inline_dependency_graph_and_barriers();
void test_inline_and_parallel_simulation_parity();
void test_two_live_systems_independent_reclamation();

TEST_CASE("[JoltJobSystem] Adaptive concurrency transitions") {
	test_adaptive_concurrency_transitions();
}

TEST_CASE("[JoltJobSystem] Inline execution dependency graphs and barriers") {
	test_inline_dependency_graph_and_barriers();
}

TEST_CASE("[JoltJobSystem] Inline and parallel simulation parity") {
	test_inline_and_parallel_simulation_parity();
}

TEST_CASE("[JoltJobSystem] Two live systems reclaim completed jobs independently") {
	test_two_live_systems_independent_reclamation();
}

} // namespace TestJoltJobSystem

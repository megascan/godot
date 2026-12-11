/**************************************************************************/
/*  test_dictionary.cpp                                                   */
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

TEST_FORCE_LINK(test_dictionary)

#include "core/object/class_db.h"
#include "core/object/ref_counted.h"
#include "core/variant/typed_dictionary.h"

namespace TestDictionary {

TEST_CASE("[Dictionary] Assignment using bracket notation ([])") {
	Dictionary map;
	map["Hello"] = 0;
	CHECK(int(map["Hello"]) == 0);
	map["Hello"] = 3;
	CHECK(int(map["Hello"]) == 3);
	map["World!"] = 4;
	CHECK(int(map["World!"]) == 4);

	map[StringName("HelloName")] = 6;
	CHECK(int(map[StringName("HelloName")]) == 6);
	CHECK(int(map.find_key(6).get_type()) == Variant::STRING_NAME);
	map[StringName("HelloName")] = 7;
	CHECK(int(map[StringName("HelloName")]) == 7);

	// Test String and StringName are equivalent.
	map[StringName("Hello")] = 8;
	CHECK(int(map["Hello"]) == 8);
	map["Hello"] = 9;
	CHECK(int(map[StringName("Hello")]) == 9);

	// Test non-string keys, since keys can be of any Variant type.
	map[12345] = -5;
	CHECK(int(map[12345]) == -5);
	map[false] = 128;
	CHECK(int(map[false]) == 128);
	map[Vector2(10, 20)] = 30;
	CHECK(int(map[Vector2(10, 20)]) == 30);
	map[0] = 400;
	CHECK(int(map[0]) == 400);
	// Check that assigning 0 doesn't overwrite the value for `false`.
	CHECK(int(map[false]) == 128);

	// Ensure read-only maps aren't modified by non-existing keys.
	const int length = map.size();
	map.make_read_only();
	CHECK(int(map["This key does not exist"].get_type()) == Variant::NIL);
	CHECK(map.size() == length);
}

TEST_CASE("[Dictionary] List init") {
	Dictionary dict{
		{ 0, "int" },
		{ "packed_string_array", PackedStringArray({ "array", "of", "values" }) },
		{ "key", Dictionary({ { "nested", 200 } }) },
		{ Vector2(), "v2" },
	};
	CHECK(dict.size() == 4);
	CHECK(dict[0] == "int");
	CHECK(PackedStringArray(dict["packed_string_array"])[2] == "values");
	CHECK(Dictionary(dict["key"])["nested"] == Variant(200));
	CHECK(dict[Vector2()] == "v2");

	TypedDictionary<double, double> tdict{
		{ 0.0, 1.0 },
		{ 5.0, 2.0 },
	};
	CHECK_EQ(tdict[0.0], Variant(1.0));
	CHECK_EQ(tdict[5.0], Variant(2.0));
}

TEST_CASE("[Dictionary] get_key_list()") {
	Dictionary map;
	LocalVector<Variant> keys;
	keys = map.get_key_list();
	CHECK(keys.is_empty());
	map[1] = 3;
	keys = map.get_key_list();
	CHECK(keys.size() == 1);
	CHECK(int(keys[0]) == 1);
	map[2] = 4;
	keys = map.get_key_list();
	CHECK(keys.size() == 2);
}

TEST_CASE("[Dictionary] get_key_at_index()") {
	Dictionary map;
	map[4] = 3;
	Variant val = map.get_key_at_index(0);
	CHECK(int(val) == 4);
	map[3] = 1;
	val = map.get_key_at_index(0);
	CHECK(int(val) == 4);
	val = map.get_key_at_index(1);
	CHECK(int(val) == 3);
}

TEST_CASE("[Dictionary] getptr()") {
	Dictionary map;
	map[1] = 3;
	Variant *key = map.getptr(1);
	CHECK(int(*key) == 3);
	key = map.getptr(2);
	CHECK(key == nullptr);
}

TEST_CASE("[Dictionary] get_valid()") {
	Dictionary map;
	map[1] = 3;
	Variant val = map.get_valid(1);
	CHECK(int(val) == 3);
}

TEST_CASE("[Dictionary] set(), get(), and get_or_add()") {
	Dictionary map;

	map.set(1, 3);
	Variant val = map.get(1, -1);
	CHECK(int(val) == 3);

	map.set(1, 5);
	val = map.get(1, -1);
	CHECK(int(val) == 5);

	CHECK(int(map.get_or_add(1, 7)) == 5);
	CHECK(int(map.get_or_add(2, 7)) == 7);
}

TEST_CASE("[Dictionary] make_read_only() and is_read_only()") {
	Dictionary map;
	CHECK_FALSE(map.is_read_only());
	CHECK(map.set(1, 1));

	map.make_read_only();
	CHECK(map.is_read_only());

	ERR_PRINT_OFF;
	CHECK_FALSE(map.set(1, 2));
	ERR_PRINT_ON;
}

TEST_CASE("[Dictionary] size(), is_empty() and clear()") {
	Dictionary map;
	CHECK(map.size() == 0);
	CHECK(map.is_empty());
	map[1] = 3;
	CHECK(map.size() == 1);
	CHECK(!map.is_empty());
	map.clear();
	CHECK(map.size() == 0);
	CHECK(map.is_empty());
}

TEST_CASE("[Dictionary] has() and has_all()") {
	Dictionary map;
	CHECK(map.has(1) == false);
	map[1] = 3;
	CHECK(map.has(1));
	Array keys;
	keys.push_back(1);
	CHECK(map.has_all(keys));
	keys.push_back(2);
	CHECK(map.has_all(keys) == false);
}

TEST_CASE("[Dictionary] keys() and values()") {
	Dictionary map;
	Array keys = map.keys();
	Array values = map.values();
	CHECK(keys.is_empty());
	CHECK(values.is_empty());
	map[1] = 3;
	keys = map.keys();
	values = map.values();
	CHECK(int(keys[0]) == 1);
	CHECK(int(values[0]) == 3);
}

TEST_CASE("[Dictionary] merge() and merged()") {
	Dictionary d1 = {
		{ "key1", 1 },
		{ "key2", 2 },
	};
	Dictionary d2 = {
		{ "key2", 200 },
		{ "key3", 300 },
	};
	Dictionary expected_no_overwrite = {
		{ "key1", 1 },
		{ "key2", 2 },
		{ "key3", 300 },
	};
	Dictionary expected_overwrite = {
		{ "key1", 1 },
		{ "key2", 200 },
		{ "key3", 300 },
	};

	Dictionary d_test = d1.duplicate();
	d_test.merge(d2, false);
	CHECK_EQ(d_test, expected_no_overwrite);

	d_test = d1.duplicate();
	d_test.merge(d2, true);
	CHECK_EQ(d_test, expected_overwrite);

	CHECK_EQ(d1.merged(d2, false), expected_no_overwrite);
	CHECK_EQ(d1.merged(d2, true), expected_overwrite);
}

TEST_CASE("[Dictionary] Duplicate dictionary") {
	// d = {1: {1: 1}, {2: 2}: [2], [3]: 3}
	Dictionary k2 = { { 2, 2 } };
	Array k3 = { 3 };
	Dictionary d = {
		{ 1, Dictionary({ { 1, 1 } }) },
		{ k2, Array({ 2 }) },
		{ k3, 3 }
	};

	// Deep copy
	Dictionary deep_d = d.duplicate(true);
	CHECK_MESSAGE(deep_d.id() != d.id(), "Should create a new dictionary");
	CHECK_MESSAGE(Dictionary(deep_d[1]).id() != Dictionary(d[1]).id(), "Should clone nested dictionary");
	CHECK_MESSAGE(Array(deep_d[k2]).id() != Array(d[k2]).id(), "Should clone nested array");
	CHECK_EQ(deep_d, d);

	// Check that duplicate_deep matches duplicate(true)
	Dictionary deep_d2 = d.duplicate_deep();
	CHECK_EQ(deep_d, deep_d2);

	deep_d[0] = 0;
	CHECK_NE(deep_d, d);
	deep_d.erase(0);
	Dictionary(deep_d[1]).operator[](0) = 0;
	CHECK_NE(deep_d, d);
	Dictionary(deep_d[1]).erase(0);
	CHECK_EQ(deep_d, d);
	// Keys should also be copied
	k2[0] = 0;
	CHECK_NE(deep_d, d);
	k2.erase(0);
	CHECK_EQ(deep_d, d);
	k3.push_back(0);
	CHECK_NE(deep_d, d);
	k3.pop_back();
	CHECK_EQ(deep_d, d);

	// Shallow copy
	Dictionary shallow_d = d.duplicate(false);
	CHECK_MESSAGE(shallow_d.id() != d.id(), "Should create a new array");
	CHECK_MESSAGE(Dictionary(shallow_d[1]).id() == Dictionary(d[1]).id(), "Should keep nested dictionary");
	CHECK_MESSAGE(Array(shallow_d[k2]).id() == Array(d[k2]).id(), "Should keep nested array");
	CHECK_EQ(shallow_d, d);
	shallow_d[0] = 0;
	CHECK_NE(shallow_d, d);
	shallow_d.erase(0);
#if 0 // TODO: recursion in dict key currently is buggy
	// Keys should also be shallowed
	k2[0] = 0;
	CHECK_EQ(shallow_d, d);
	k2.erase(0);
	k3.push_back(0);
	CHECK_EQ(shallow_d, d);
#endif
}

TEST_CASE("[Dictionary] Duplicate recursive dictionary") {
	// Self recursive
	Dictionary d;
	d[1] = d;

	Dictionary d_shallow = d.duplicate(false);
	CHECK_EQ(d, d_shallow);

	// Deep copy of recursive dictionary endup with recursion limit and return
	// an invalid result (multiple nested dictionaries), the point is we should
	// not end up with a segfault and an error log should be printed
	ERR_PRINT_OFF;
	d.duplicate(true);
	ERR_PRINT_ON;

	// Nested recursive
	Dictionary d1;
	Dictionary d2;
	d1[2] = d2;
	d2[1] = d1;

	Dictionary d1_shallow = d1.duplicate(false);
	CHECK_EQ(d1, d1_shallow);

	// Same deep copy issue as above
	ERR_PRINT_OFF;
	d1.duplicate(true);
	ERR_PRINT_ON;

	// Break the recursivity otherwise Dictionary teardown will leak memory
	d.clear();
	d1.clear();
	d2.clear();
}

#if 0 // TODO: duplicate recursion in dict key is currently buggy
TEST_CASE("[Dictionary] Duplicate recursive dictionary on keys") {
	// Self recursive
	Dictionary d;
	d[d] = d;

	Dictionary d_shallow = d.duplicate(false);
	CHECK_EQ(d, d_shallow);

	// Deep copy of recursive dictionary endup with recursion limit and return
	// an invalid result (multiple nested dictionaries), the point is we should
	// not end up with a segfault and an error log should be printed
	ERR_PRINT_OFF;
	d.duplicate(true);
	ERR_PRINT_ON;

	// Nested recursive
	Dictionary d1;
	Dictionary d2;
	d1[d2] = d2;
	d2[d1] = d1;

	Dictionary d1_shallow = d1.duplicate(false);
	CHECK_EQ(d1, d1_shallow);

	// Same deep copy issue as above
	ERR_PRINT_OFF;
	d1.duplicate(true);
	ERR_PRINT_ON;

	// Break the recursivity otherwise Dictionary teardown will leak memory
	d.clear();
	d1.clear();
	d2.clear();
}
#endif

TEST_CASE("[Dictionary] Hash dictionary") {
	// d = {1: {1: 1}, {2: 2}: [2], [3]: 3}
	Dictionary k2 = { { 2, 2 } };
	Array k3 = { 3 };
	Dictionary d = {
		{ 1, Dictionary({ { 1, 1 } }) },
		{ k2, Array({ 2 }) },
		{ k3, 3 }
	};
	uint32_t original_hash = d.hash();

	// Modify dict change the hash
	d[0] = 0;
	CHECK_NE(d.hash(), original_hash);
	d.erase(0);
	CHECK_EQ(d.hash(), original_hash);

	// Modify nested item change the hash
	Dictionary(d[1]).operator[](0) = 0;
	CHECK_NE(d.hash(), original_hash);
	Dictionary(d[1]).erase(0);
	Array(d[k2]).push_back(0);
	CHECK_NE(d.hash(), original_hash);
	Array(d[k2]).pop_back();

	// Modify a key change the hash
	k2[0] = 0;
	CHECK_NE(d.hash(), original_hash);
	k2.erase(0);
	CHECK_EQ(d.hash(), original_hash);
	k3.push_back(0);
	CHECK_NE(d.hash(), original_hash);
	k3.pop_back();
	CHECK_EQ(d.hash(), original_hash);

	// Duplication doesn't change the hash
	Dictionary d2 = d.duplicate(true);
	CHECK_EQ(d2.hash(), original_hash);
}

TEST_CASE("[Dictionary] Hash recursive dictionary") {
	Dictionary d;
	d[1] = d;

	// Hash should reach recursion limit, we just make sure this doesn't blow up
	ERR_PRINT_OFF;
	d.hash();
	ERR_PRINT_ON;

	// Break the recursivity otherwise Dictionary teardown will leak memory
	d.clear();
}

#if 0 // TODO: recursion in dict key is currently buggy
TEST_CASE("[Dictionary] Hash recursive dictionary on keys") {
	Dictionary d;
	d[d] = 1;

	// Hash should reach recursion limit, we just make sure this doesn't blow up
	ERR_PRINT_OFF;
	d.hash();
	ERR_PRINT_ON;

	// Break the recursivity otherwise Dictionary teardown will leak memory
	d.clear();
}
#endif

TEST_CASE("[Dictionary] Empty comparison") {
	Dictionary d1;
	Dictionary d2;

	// test both operator== and operator!=
	CHECK_EQ(d1, d2);
	CHECK_FALSE(d1 != d2);
}

TEST_CASE("[Dictionary] Flat comparison") {
	Dictionary d1 = { { 1, 1 } };
	Dictionary d2 = { { 1, 1 } };
	Dictionary other_d = { { 2, 1 } };

	// test both operator== and operator!=
	CHECK_EQ(d1, d1); // compare self
	CHECK_FALSE(d1 != d1);
	CHECK_EQ(d1, d2); // different equivalent arrays
	CHECK_FALSE(d1 != d2);
	CHECK_NE(d1, other_d); // different arrays with different content
	CHECK_FALSE(d1 == other_d);
}

TEST_CASE("[Dictionary] Nested dictionary comparison") {
	// d1 = {1: {2: {3: 4}}}
	Dictionary d1 = { { 1, Dictionary({ { 2, Dictionary({ { 3, 4 } }) } }) } };

	Dictionary d2 = d1.duplicate(true);

	// other_d = {1: {2: {3: 0}}}
	Dictionary other_d = { { 1, Dictionary({ { 2, Dictionary({ { 3, 0 } }) } }) } };

	// test both operator== and operator!=
	CHECK_EQ(d1, d1); // compare self
	CHECK_FALSE(d1 != d1);
	CHECK_EQ(d1, d2); // different equivalent arrays
	CHECK_FALSE(d1 != d2);
	CHECK_NE(d1, other_d); // different arrays with different content
	CHECK_FALSE(d1 == other_d);
}

TEST_CASE("[Dictionary] Nested array comparison") {
	// d1 = {1: [2, 3]}
	Dictionary d1 = { { 1, { 2, 3 } } };

	Dictionary d2 = d1.duplicate(true);

	// other_d = {1: [2, 0]}
	Dictionary other_d = { { 1, { 2, 0 } } };

	// test both operator== and operator!=
	CHECK_EQ(d1, d1); // compare self
	CHECK_FALSE(d1 != d1);
	CHECK_EQ(d1, d2); // different equivalent arrays
	CHECK_FALSE(d1 != d2);
	CHECK_NE(d1, other_d); // different arrays with different content
	CHECK_FALSE(d1 == other_d);
}

TEST_CASE("[Dictionary] Recursive comparison") {
	Dictionary d1;
	d1[1] = d1;

	Dictionary d2;
	d2[1] = d2;

	// Comparison should reach recursion limit
	ERR_PRINT_OFF;
	CHECK_EQ(d1, d2);
	CHECK_FALSE(d1 != d2);
	ERR_PRINT_ON;

	d1[2] = 2;
	d2[2] = 2;

	// Comparison should reach recursion limit
	ERR_PRINT_OFF;
	CHECK_EQ(d1, d2);
	CHECK_FALSE(d1 != d2);
	ERR_PRINT_ON;

	d1[3] = 3;
	d2[3] = 0;

	// Comparison should reach recursion limit
	ERR_PRINT_OFF;
	CHECK_NE(d1, d2);
	CHECK_FALSE(d1 == d2);
	ERR_PRINT_ON;

	// Break the recursivity otherwise Dictionary teardown will leak memory
	d1.clear();
	d2.clear();
}

#if 0 // TODO: recursion in dict key is currently buggy
TEST_CASE("[Dictionary] Recursive comparison on keys") {
	Dictionary d1;
	// Hash computation should reach recursion limit
	ERR_PRINT_OFF;
	d1[d1] = 1;
	ERR_PRINT_ON;

	Dictionary d2;
	// Hash computation should reach recursion limit
	ERR_PRINT_OFF;
	d2[d2] = 1;
	ERR_PRINT_ON;

	// Comparison should reach recursion limit
	ERR_PRINT_OFF;
	CHECK_EQ(d1, d2);
	CHECK_FALSE(d1 != d2);
	ERR_PRINT_ON;

	d1[2] = 2;
	d2[2] = 2;

	// Comparison should reach recursion limit
	ERR_PRINT_OFF;
	CHECK_EQ(d1, d2);
	CHECK_FALSE(d1 != d2);
	ERR_PRINT_ON;

	d1[3] = 3;
	d2[3] = 0;

	// Comparison should reach recursion limit
	ERR_PRINT_OFF;
	CHECK_NE(d1, d2);
	CHECK_FALSE(d1 == d2);
	ERR_PRINT_ON;

	// Break the recursivity otherwise Dictionary teardown will leak memory
	d1.clear();
	d2.clear();
}
#endif

TEST_CASE("[Dictionary] Recursive self comparison") {
	Dictionary d1;
	Dictionary d2;
	d1[1] = d2;
	d2[1] = d1;

	CHECK_EQ(d1, d1);
	CHECK_FALSE(d1 != d1);

	// Break the recursivity otherwise Dictionary teardown will leak memory
	d1.clear();
	d2.clear();
}

TEST_CASE("[Dictionary] Order and find") {
	Dictionary d;
	d[4] = "four";
	d[8] = "eight";
	d[12] = "twelve";
	d["4"] = "four";

	Array keys = { 4, 8, 12, "4" };

	CHECK_EQ(d.keys(), keys);
	CHECK_EQ(d.find_key("four"), Variant(4));
	CHECK_EQ(d.find_key("does not exist"), Variant());
}

TEST_CASE("[Dictionary] sort()") {
	Dictionary d;
	d[3] = 3;
	d[2] = 2;
	d[4] = 4;
	d[1] = 1;

	Array expected_unsorted = { 3, 2, 4, 1 };
	CHECK_EQ(d.keys(), expected_unsorted);

	d.sort();
	Array expected_sorted = { 1, 2, 3, 4 };
	CHECK_EQ(d.keys(), expected_sorted);

	Dictionary d_str;
	d_str["b"] = 2;
	d_str["c"] = 3;
	d_str["a"] = 1;

	d_str.sort();
	Array expected_str_sorted = { "a", "b", "c" };
	CHECK_EQ(d_str.keys(), expected_str_sorted);
}

TEST_CASE("[Dictionary] assign()") {
	Dictionary untyped;
	untyped["key1"] = "value";
	CHECK(untyped.size() == 1);

	Dictionary typed;
	typed.set_typed(Variant::STRING, StringName(), Variant(), Variant::STRING, StringName(), Variant());
	typed.assign(untyped);
	CHECK(typed.size() == 1);
	typed["key2"] = "value";

	untyped.assign(typed);
	CHECK(untyped.size() == 2);
	untyped["key3"] = 5;
	CHECK(untyped.size() == 3);

	ERR_PRINT_OFF;
	typed.assign(untyped);
	ERR_PRINT_ON;
	CHECK(typed.size() == 2);
}

TEST_CASE("[Dictionary] Typed copying") {
	TypedDictionary<int, int> d1;
	d1[0] = 1;

	TypedDictionary<double, double> d2;
	d2[0] = 1.0;

	Dictionary d3 = d1;
	TypedDictionary<int, int> d4 = d3;

	Dictionary d5 = d2;
	TypedDictionary<int, int> d6 = d5;

	d3[0] = 2;
	d4[0] = 3;

	// Same typed TypedDictionary should be shared.
	CHECK_EQ(d1[0], Variant(3));
	CHECK_EQ(d3[0], Variant(3));
	CHECK_EQ(d4[0], Variant(3));

	d5[0] = 2.0;
	d6[0] = 3.0;

	// Different typed TypedDictionary should not be shared.
	CHECK_EQ(d2[0], Variant(2.0));
	CHECK_EQ(d5[0], Variant(2.0));
	CHECK_EQ(d6[0], Variant(3.0));

	d1.clear();
	d2.clear();
	d3.clear();
	d4.clear();
	d5.clear();
	d6.clear();
}

TEST_CASE("[Dictionary] Type checks/comparisons") {
	Dictionary d1;
	CHECK_FALSE(d1.is_typed());
	CHECK_FALSE(d1.is_typed_key());
	CHECK_FALSE(d1.is_typed_value());

	d1.set_typed(Variant::STRING, StringName(), Variant(), Variant::OBJECT, "Node", Variant());
	CHECK(d1.is_typed());
	CHECK(d1.is_typed_key());
	CHECK(d1.is_typed_value());
	CHECK_EQ(d1.get_typed_key_builtin(), Variant::STRING);
	CHECK_EQ(d1.get_typed_value_builtin(), Variant::OBJECT);
	CHECK_EQ(d1.get_typed_value_class_name(), "Node");

	Dictionary d2;
	CHECK_FALSE(d1.is_same_typed(d2));
	CHECK_FALSE(d1.is_same_typed_key(d2));
	CHECK_FALSE(d1.is_same_typed_value(d2));

	d2.set_typed(Variant::STRING, StringName(), Variant(), Variant::STRING, StringName(), Variant());
	CHECK_FALSE(d1.is_same_typed(d2));
	CHECK(d1.is_same_typed_key(d2));
	CHECK_FALSE(d1.is_same_typed_value(d2));
}

TEST_CASE("[Dictionary] Iteration") {
	Dictionary a1 = { { 1, 2 }, { 3, 4 }, { 5, 6 } };
	Dictionary a2 = { { 1, 2 }, { 3, 4 }, { 5, 6 } };

	int idx = 0;

	for (const KeyValue<Variant, Variant> &kv : (const Dictionary &)a1) {
		CHECK_EQ(int(a2[kv.key]), int(kv.value));
		idx++;
	}

	CHECK_EQ(idx, a1.size());

	a1.clear();
	a2.clear();
}

TEST_CASE("[Dictionary] Object value init") {
	Object *a = memnew(Object);
	Object *b = memnew(Object);
	TypedDictionary<double, Object *> tdict = {
		{ 0.0, a },
		{ 5.0, b },
	};
	CHECK_EQ(tdict[0.0], Variant(a));
	CHECK_EQ(tdict[5.0], Variant(b));
	memdelete(a);
	memdelete(b);
}

TEST_CASE("[Dictionary] RefCounted value init") {
	Ref<RefCounted> a = memnew(RefCounted);
	Ref<RefCounted> b = memnew(RefCounted);
	TypedDictionary<double, Ref<RefCounted>> tdict = {
		{ 0.0, a },
		{ 5.0, b },
	};
	CHECK_EQ(tdict[0.0], Variant(a));
	CHECK_EQ(tdict[5.0], Variant(b));
}

class _TestDictionaryMutator : public Object {
	GDCLASS(_TestDictionaryMutator, Object);

public:
	enum Action {
		ACTION_NONE,
		ACTION_CLEAR,
		ACTION_ERASE,
		ACTION_INSERT,
	};

private:
	Dictionary *target_dict = nullptr;
	RID rid;
	Action action = ACTION_NONE;
	Variant action_key;
	int insert_count = 0;

protected:
	static void _bind_methods() {
		ClassDB::bind_method(D_METHOD("get_rid"), &_TestDictionaryMutator::get_rid);
	}

public:
	void configure(Dictionary *p_target_dict, RID p_rid, Action p_action = ACTION_NONE, const Variant &p_action_key = Variant(), int p_insert_count = 0) {
		target_dict = p_target_dict;
		rid = p_rid;
		action = p_action;
		action_key = p_action_key;
		insert_count = p_insert_count;
	}

	RID get_rid() {
		if (target_dict != nullptr) {
			switch (action) {
				case ACTION_NONE:
					break;
				case ACTION_CLEAR:
					target_dict->clear();
					break;
				case ACTION_ERASE:
					target_dict->erase(action_key);
					break;
				case ACTION_INSERT:
					for (int i = 0; i < insert_count; i++) {
						(*target_dict)[1000 + i] = 2000 + i;
					}
					break;
			}
		}
		return rid;
	}
};

class _TestDictionaryPredeleteMutator : public RefCounted {
	GDCLASS(_TestDictionaryPredeleteMutator, RefCounted);

	Dictionary *target_dict = nullptr;

protected:
	void _notification(int p_what) {
		if (p_what == NOTIFICATION_PREDELETE && target_dict != nullptr) {
			target_dict->clear();
		}
	}

public:
	void set_target_dict(Dictionary *p_target_dict) {
		target_dict = p_target_dict;
	}
};

TEST_CASE("[Dictionary] Reentrant merge()") {
	GDREGISTER_CLASS(_TestDictionaryMutator);
	GDREGISTER_CLASS(_TestDictionaryPredeleteMutator);

	_TestDictionaryMutator *m1 = memnew(_TestDictionaryMutator);
	_TestDictionaryMutator *m2 = memnew(_TestDictionaryMutator);

	// get_rid() clears p_dictionary during merge.
	Dictionary src_clear;
	src_clear["a"] = m1;
	src_clear["b"] = m2;
	m1->configure(&src_clear, RID::from_uint64(1), _TestDictionaryMutator::ACTION_CLEAR);
	m2->configure(nullptr, RID::from_uint64(2));

	Dictionary target_rid;
	target_rid.set_typed(Variant::STRING, StringName(), Variant(), Variant::RID, StringName(), Variant());
	target_rid.merge(src_clear, true);

	CHECK(src_clear.is_empty());
	CHECK_EQ(target_rid.size(), 2);
	CHECK_EQ(target_rid["a"], Variant(RID::from_uint64(1)));
	CHECK_EQ(target_rid["b"], Variant(RID::from_uint64(2)));

	// get_rid() erases the next entry from p_dictionary during merge.
	Dictionary src_erase;
	src_erase["x"] = m1;
	src_erase["y"] = m2;
	m1->configure(&src_erase, RID::from_uint64(3), _TestDictionaryMutator::ACTION_ERASE, "y");
	m2->configure(nullptr, RID::from_uint64(4));

	Dictionary target_erase;
	target_erase.set_typed(Variant::STRING, StringName(), Variant(), Variant::RID, StringName(), Variant());
	target_erase.merge(src_erase, true);

	CHECK_FALSE(src_erase.has("y"));
	CHECK_EQ(target_erase.size(), 2);
	CHECK_EQ(target_erase["x"], Variant(RID::from_uint64(3)));
	CHECK_EQ(target_erase["y"], Variant(RID::from_uint64(4)));

	// RefCounted NOTIFICATION_PREDELETE clears p_dictionary when overwritten with p_overwrite = true.
	Dictionary src_predelete;
	src_predelete["k1"] = 10;
	src_predelete["k2"] = 20;

	Dictionary target_predelete;
	{
		Ref<_TestDictionaryPredeleteMutator> guard = memnew(_TestDictionaryPredeleteMutator);
		guard->set_target_dict(&src_predelete);
		target_predelete["k1"] = guard;
	}
	target_predelete.merge(src_predelete, true);

	CHECK(src_predelete.is_empty());
	CHECK_EQ(target_predelete.size(), 2);
	CHECK_EQ(target_predelete["k1"], Variant(10));
	CHECK_EQ(target_predelete["k2"], Variant(20));

	// Self-merge remains safe.
	Dictionary self_dict;
	self_dict["k1"] = 1;
	self_dict["k2"] = 2;
	self_dict.merge(self_dict, true);
	CHECK_EQ(self_dict.size(), 2);
	CHECK_EQ(self_dict["k1"], Variant(1));
	CHECK_EQ(self_dict["k2"], Variant(2));

	// Empty merge does not modify target.
	Dictionary empty_dict;
	self_dict.merge(empty_dict, true);
	CHECK_EQ(self_dict.size(), 2);

	memdelete(m1);
	memdelete(m2);
}

TEST_CASE("[Dictionary] Reentrant assign() and typed constructor") {
	GDREGISTER_CLASS(_TestDictionaryMutator);

	_TestDictionaryMutator *m1 = memnew(_TestDictionaryMutator);
	_TestDictionaryMutator *m2 = memnew(_TestDictionaryMutator);

	// get_rid() clears p_dictionary during value conversion.
	Dictionary src_clear;
	src_clear["a"] = m1;
	src_clear["b"] = m2;
	m1->configure(&src_clear, RID::from_uint64(11), _TestDictionaryMutator::ACTION_CLEAR);
	m2->configure(nullptr, RID::from_uint64(22));

	Dictionary target_val_rid;
	target_val_rid.set_typed(Variant::STRING, StringName(), Variant(), Variant::RID, StringName(), Variant());
	target_val_rid.assign(src_clear);

	CHECK(src_clear.is_empty());
	CHECK_EQ(target_val_rid.size(), 2);
	CHECK_EQ(target_val_rid["a"], Variant(RID::from_uint64(11)));
	CHECK_EQ(target_val_rid["b"], Variant(RID::from_uint64(22)));

	// get_rid() erases an entry during key conversion; value loop still reads snapshotted values aligned with keys.
	Dictionary src_erase_key;
	src_erase_key[m1] = 100;
	src_erase_key[m2] = 200;
	m1->configure(&src_erase_key, RID::from_uint64(33), _TestDictionaryMutator::ACTION_ERASE, m2);
	m2->configure(nullptr, RID::from_uint64(44));

	Dictionary target_key_rid;
	target_key_rid.set_typed(Variant::RID, StringName(), Variant(), Variant::INT, StringName(), Variant());
	target_key_rid.assign(src_erase_key);

	CHECK_FALSE(src_erase_key.has(m2));
	CHECK_EQ(target_key_rid.size(), 2);
	CHECK_EQ(target_key_rid[RID::from_uint64(33)], Variant(100));
	CHECK_EQ(target_key_rid[RID::from_uint64(44)], Variant(200));

	// get_rid() inserts entries into p_dictionary during conversion (growing source beyond initial size).
	Dictionary src_insert;
	src_insert[m1] = 1;
	src_insert[m2] = 2;
	m1->configure(&src_insert, RID::from_uint64(55), _TestDictionaryMutator::ACTION_INSERT, Variant(), 32);
	m2->configure(nullptr, RID::from_uint64(66));

	target_key_rid.assign(src_insert);

	CHECK_EQ(src_insert.size(), 34);
	CHECK_EQ(target_key_rid.size(), 2);
	CHECK_EQ(target_key_rid[RID::from_uint64(55)], Variant(1));
	CHECK_EQ(target_key_rid[RID::from_uint64(66)], Variant(2));

	// Typed Dictionary constructor delegates to assign() and is protected against reentrant mutation.
	Dictionary src_ctor;
	src_ctor[m1] = 7;
	src_ctor[m2] = 8;
	m1->configure(&src_ctor, RID::from_uint64(77), _TestDictionaryMutator::ACTION_CLEAR);
	m2->configure(nullptr, RID::from_uint64(88));

	Dictionary constructed(src_ctor, Variant::RID, StringName(), Variant(), Variant::INT, StringName(), Variant());
	CHECK(src_ctor.is_empty());
	CHECK_EQ(constructed.size(), 2);
	CHECK_EQ(constructed[RID::from_uint64(77)], Variant(7));
	CHECK_EQ(constructed[RID::from_uint64(88)], Variant(8));

	// Post-mutation conversion error leaves target Dictionary unchanged.
	Dictionary src_err;
	src_err["ok"] = m1;
	src_err["bad"] = "not_a_rid";
	m1->configure(&src_err, RID::from_uint64(99), _TestDictionaryMutator::ACTION_CLEAR);

	ERR_PRINT_OFF;
	target_val_rid.assign(src_err);
	ERR_PRINT_ON;

	CHECK(src_err.is_empty());
	CHECK_EQ(target_val_rid.size(), 2);
	CHECK_EQ(target_val_rid["a"], Variant(RID::from_uint64(11)));
	CHECK_EQ(target_val_rid["b"], Variant(RID::from_uint64(22)));

	// Self-assign and empty source assign remain safe.
	target_val_rid.assign(target_val_rid);
	CHECK_EQ(target_val_rid.size(), 2);

	Dictionary empty_untyped;
	target_val_rid.assign(empty_untyped);
	CHECK(target_val_rid.is_empty());

	memdelete(m1);
	memdelete(m2);
}

} // namespace TestDictionary

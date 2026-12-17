/**************************************************************************/
/*  test_enet_connection.h                                                */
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

#include "core/object/class_db.h"
#include "core/object/ref_counted.h"
#include "core/templates/vector.h"
#include "core/variant/array.h"
#include "tests/test_macros.h"

namespace TestENetConnection {

// Uses ClassDB so the test doesn't need the ENet headers, which are only on the module's include path.
static Ref<RefCounted> connect_loopback_peer(const Ref<RefCounted> &p_server, int p_port, int p_event_connect, Vector<Ref<RefCounted>> &r_clients) {
	Ref<RefCounted> client = Object::cast_to<RefCounted>(ClassDB::instantiate("ENetConnection"));
	REQUIRE(client.is_valid());
	REQUIRE_EQ(int(client->call("create_host", 1)), OK);

	Ref<RefCounted> client_peer = Object::cast_to<RefCounted>(client->call("connect_to_host", "127.0.0.1", p_port, 1));
	REQUIRE(client_peer.is_valid());

	Ref<RefCounted> server_peer;
	bool client_connected = false;
	for (int i = 0; i < 500 && (server_peer.is_null() || !client_connected); i++) {
		Array client_event = client->call("service", 1);
		if (int(client_event[0]) == p_event_connect) {
			client_connected = true;
		}
		Array server_event = p_server->call("service", 1);
		if (int(server_event[0]) == p_event_connect) {
			server_peer = Object::cast_to<RefCounted>(server_event[1]);
		}
	}

	REQUIRE(client_connected);
	REQUIRE(server_peer.is_valid());
	REQUIRE(bool(server_peer->call("is_active")));

	r_clients.push_back(client);
	return server_peer;
}

TEST_CASE("[ENetConnection] service prunes inactive peers without use-after-free") {
	bool has_event_connect = false;
	const int event_connect = ClassDB::get_integer_constant("ENetConnection", "EVENT_CONNECT", &has_event_connect);
	REQUIRE(has_event_connect);

	Ref<RefCounted> server = Object::cast_to<RefCounted>(ClassDB::instantiate("ENetConnection"));
	REQUIRE(server.is_valid());
	REQUIRE_EQ(int(server->call("create_host_bound", "127.0.0.1", 0, 16)), OK);

	const int port = server->call("get_local_port");
	REQUIRE(port > 0);

	Vector<Ref<RefCounted>> clients;

	SUBCASE("Single peer disconnected with peer_disconnect_now") {
		Ref<RefCounted> peer = connect_loopback_peer(server, port, event_connect, clients);
		REQUIRE_EQ(Array(server->call("get_peers")).size(), 1);

		peer->call("peer_disconnect_now");
		CHECK_FALSE(bool(peer->call("is_active")));

		server->call("service", 0);
		CHECK_EQ(Array(server->call("get_peers")).size(), 0);
	}

	SUBCASE("Single peer disconnected with reset") {
		Ref<RefCounted> peer = connect_loopback_peer(server, port, event_connect, clients);
		REQUIRE_EQ(Array(server->call("get_peers")).size(), 1);

		peer->call("reset");
		CHECK_FALSE(bool(peer->call("is_active")));

		server->call("service", 0);
		CHECK_EQ(Array(server->call("get_peers")).size(), 0);
	}

	SUBCASE("Consecutive inactive peers at head, middle, and tail with active peers remaining") {
		Vector<Ref<RefCounted>> server_peers;
		for (int i = 0; i < 8; i++) {
			server_peers.push_back(connect_loopback_peer(server, port, event_connect, clients));
		}
		REQUIRE_EQ(Array(server->call("get_peers")).size(), 8);

		// Head consecutive inactive peers.
		server_peers[0]->call("peer_disconnect_now");
		server_peers[1]->call("reset");
		// Middle consecutive inactive peers (server_peers[2] stays active).
		server_peers[3]->call("reset");
		server_peers[4]->call("peer_disconnect_now");
		// Tail consecutive inactive peers (server_peers[5] stays active).
		server_peers[6]->call("peer_disconnect_now");
		server_peers[7]->call("reset");

		CHECK_FALSE(bool(server_peers[0]->call("is_active")));
		CHECK_FALSE(bool(server_peers[1]->call("is_active")));
		CHECK(bool(server_peers[2]->call("is_active")));
		CHECK_FALSE(bool(server_peers[3]->call("is_active")));
		CHECK_FALSE(bool(server_peers[4]->call("is_active")));
		CHECK(bool(server_peers[5]->call("is_active")));
		CHECK_FALSE(bool(server_peers[6]->call("is_active")));
		CHECK_FALSE(bool(server_peers[7]->call("is_active")));

		server->call("service", 0);

		Array remaining_peers = server->call("get_peers");
		REQUIRE_EQ(remaining_peers.size(), 2);

		Ref<RefCounted> first_remaining = Object::cast_to<RefCounted>(remaining_peers[0]);
		Ref<RefCounted> second_remaining = Object::cast_to<RefCounted>(remaining_peers[1]);
		CHECK_EQ(first_remaining, server_peers[2]);
		CHECK_EQ(second_remaining, server_peers[5]);
		CHECK(bool(first_remaining->call("is_active")));
		CHECK(bool(second_remaining->call("is_active")));
	}

	for (const Ref<RefCounted> &client : clients) {
		client->call("destroy");
	}
	server->call("destroy");
}

} // namespace TestENetConnection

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
static Ref<RefCounted> connect_loopback_peer(const Ref<RefCounted> &p_server, int p_port, int p_event_connect, Vector<Ref<RefCounted>> &r_clients, Ref<RefCounted> *r_client_peer = nullptr) {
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

	if (r_client_peer != nullptr) {
		*r_client_peer = client_peer;
	}

	r_clients.push_back(client);
	return server_peer;
}

static void write_be16(uint8_t *p_dst, uint16_t p_val) {
	p_dst[0] = uint8_t((p_val >> 8) & 0xFF);
	p_dst[1] = uint8_t(p_val & 0xFF);
}

static void write_be32(uint8_t *p_dst, uint32_t p_val) {
	p_dst[0] = uint8_t((p_val >> 24) & 0xFF);
	p_dst[1] = uint8_t((p_val >> 16) & 0xFF);
	p_dst[2] = uint8_t((p_val >> 8) & 0xFF);
	p_dst[3] = uint8_t(p_val & 0xFF);
}

// Builds a raw ENet UDP datagram containing an incomplete ENET_PROTOCOL_COMMAND_SEND_UNRELIABLE_FRAGMENT
// (fragment 0 of 2) with the given total_length, optionally followed by a complete
// ENET_PROTOCOL_COMMAND_SEND_UNRELIABLE at start_seq + 1 to supersede and discard it.
static PackedByteArray build_unreliable_fragment_datagram(uint16_t p_peer_id, uint8_t p_session_id, uint16_t p_start_seq, uint32_t p_total_length, bool p_append_superseding_unreliable) {
	// 2-byte ENetProtocolHeader (without SENT_TIME) + 24-byte ENetProtocolSendFragment + 1-byte payload.
	// Optional trailing 8-byte ENetProtocolSendUnreliable + 1-byte payload.
	const int size = p_append_superseding_unreliable ? 36 : 27;
	PackedByteArray buf;
	buf.resize(size);
	uint8_t *w = buf.ptrw();

	// ENetProtocolHeader.peerID: sessionID in bits 12..13, peerID in bits 0..11.
	write_be16(w + 0, uint16_t(((p_session_id & 0x3) << 12) | (p_peer_id & 0xFFF)));

	// ENetProtocolSendFragment (24 bytes) + 1-byte payload.
	w[2] = 12; // ENET_PROTOCOL_COMMAND_SEND_UNRELIABLE_FRAGMENT
	w[3] = 0; // channelID = 0
	write_be16(w + 4, 0); // reliableSequenceNumber = 0
	write_be16(w + 6, p_start_seq); // startSequenceNumber
	write_be16(w + 8, 1); // dataLength = 1
	write_be32(w + 10, 2); // fragmentCount = 2
	write_be32(w + 14, 0); // fragmentNumber = 0
	write_be32(w + 18, p_total_length); // totalLength
	write_be32(w + 22, 0); // fragmentOffset = 0
	w[26] = 0xAA;

	if (p_append_superseding_unreliable) {
		// ENetProtocolSendUnreliable (8 bytes) + 1-byte payload.
		w[27] = 7; // ENET_PROTOCOL_COMMAND_SEND_UNRELIABLE
		w[28] = 0; // channelID = 0
		write_be16(w + 29, 0); // reliableSequenceNumber = 0
		write_be16(w + 31, uint16_t(p_start_seq + 1)); // unreliableSequenceNumber
		write_be16(w + 33, 1); // dataLength = 1
		w[35] = 0xBB;
	}

	return buf;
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

TEST_CASE("[ENetConnection] discarded unreliable fragments do not leak waiting data past 32 MiB") {
	bool has_const = false;
	const int event_connect = ClassDB::get_integer_constant("ENetConnection", "EVENT_CONNECT", &has_const);
	REQUIRE(has_const);
	const int event_receive = ClassDB::get_integer_constant("ENetConnection", "EVENT_RECEIVE", &has_const);
	REQUIRE(has_const);
	const int flag_reliable = ClassDB::get_integer_constant("ENetPacketPeer", "FLAG_RELIABLE", &has_const);
	REQUIRE(has_const);
	const int state_connected = ClassDB::get_integer_constant("ENetPacketPeer", "STATE_CONNECTED", &has_const);
	REQUIRE(has_const);

	Ref<RefCounted> server = Object::cast_to<RefCounted>(ClassDB::instantiate("ENetConnection"));
	REQUIRE(server.is_valid());
	REQUIRE_EQ(int(server->call("create_host_bound", "127.0.0.1", 0, 1)), OK);

	const int port = server->call("get_local_port");
	REQUIRE(port > 0);

	Vector<Ref<RefCounted>> clients;
	Ref<RefCounted> client_peer;
	Ref<RefCounted> server_peer = connect_loopback_peer(server, port, event_connect, clients, &client_peer);
	Ref<RefCounted> client = clients[0];

	// 340 cycles * 102,400 bytes = 34,816,000 bytes > ENET_HOST_DEFAULT_MAXIMUM_WAITING_DATA (33,554,432 bytes).
	// On the first connection to a fresh host, peer slot 0 has incomingSessionID == 0.
	constexpr int k_cycles = 340;
	constexpr uint32_t k_fragment_total_length = 102400;
	int received_superseding = 0;

	for (int cycle = 0; cycle < k_cycles; cycle++) {
		const uint16_t start_seq = uint16_t(cycle * 2 + 1);
		PackedByteArray datagram = build_unreliable_fragment_datagram(0, 0, start_seq, k_fragment_total_length, true);
		client->call("socket_send", "127.0.0.1", port, datagram);

		bool got_receive = false;
		for (int attempt = 0; attempt < 200 && !got_receive; attempt++) {
			Array ev = server->call("service", 1);
			if (int(ev[0]) == event_receive) {
				got_receive = true;
				received_superseding++;
				// Drain the 1-byte superseding unreliable packet from the peer queue.
				PackedByteArray pkt = server_peer->call("get_packet");
				REQUIRE_EQ(pkt.size(), 1);
				REQUIRE_EQ(pkt[0], uint8_t(0xBB));
			}
		}
		REQUIRE(got_receive);
	}

	CHECK_EQ(received_superseding, k_cycles);
	CHECK_EQ(int(server_peer->call("get_state")), state_connected);

	// Verify a subsequent reliable packet is still accepted and delivered cleanly.
	PackedByteArray reliable_payload;
	reliable_payload.resize(4);
	reliable_payload.set(0, 0xDE);
	reliable_payload.set(1, 0xAD);
	reliable_payload.set(2, 0xBE);
	reliable_payload.set(3, 0xEF);
	REQUIRE_EQ(int(client_peer->call("send", 0, reliable_payload, flag_reliable)), OK);

	bool received_reliable = false;
	for (int i = 0; i < 500 && !received_reliable; i++) {
		client->call("service", 1);
		Array ev = server->call("service", 1);
		if (int(ev[0]) == event_receive) {
			PackedByteArray pkt = server_peer->call("get_packet");
			if (pkt == reliable_payload) {
				received_reliable = true;
			}
		}
	}
	CHECK(received_reliable);

	for (const Ref<RefCounted> &c : clients) {
		c->call("destroy");
	}
	server->call("destroy");
}

TEST_CASE("[ENetConnection] peer reset with queued incoming packets keeps peer slot usable") {
	bool has_const = false;
	const int event_connect = ClassDB::get_integer_constant("ENetConnection", "EVENT_CONNECT", &has_const);
	REQUIRE(has_const);
	const int event_receive = ClassDB::get_integer_constant("ENetConnection", "EVENT_RECEIVE", &has_const);
	REQUIRE(has_const);
	const int flag_reliable = ClassDB::get_integer_constant("ENetPacketPeer", "FLAG_RELIABLE", &has_const);
	REQUIRE(has_const);
	const int stat_received_packets = ClassDB::get_integer_constant("ENetConnection", "HOST_TOTAL_RECEIVED_PACKETS", &has_const);
	REQUIRE(has_const);

	// Single peer slot ensures the second connection reuses the exact same ENetPeer struct.
	Ref<RefCounted> server = Object::cast_to<RefCounted>(ClassDB::instantiate("ENetConnection"));
	REQUIRE(server.is_valid());
	REQUIRE_EQ(int(server->call("create_host_bound", "127.0.0.1", 0, 1)), OK);

	const int port = server->call("get_local_port");
	REQUIRE(port > 0);

	Vector<Ref<RefCounted>> clients;
	Ref<RefCounted> server_peer1 = connect_loopback_peer(server, port, event_connect, clients);
	Ref<RefCounted> client1 = clients[0];

	// Reset stats before sending an incomplete unreliable fragment so we can confirm server ingested it.
	server->call("pop_statistic", stat_received_packets);

	PackedByteArray incomplete_datagram = build_unreliable_fragment_datagram(0, 0, 1, 102400, false);
	client1->call("socket_send", "127.0.0.1", port, incomplete_datagram);

	bool ingested = false;
	for (int i = 0; i < 200 && !ingested; i++) {
		server->call("service", 1);
		if (double(server->call("pop_statistic", stat_received_packets)) >= 1.0) {
			ingested = true;
		}
	}
	REQUIRE(ingested);

	// Reset the peer while the 102,400-byte incomplete fragment is still queued in incomingUnreliableCommands.
	server_peer1->call("reset");
	CHECK_FALSE(bool(server_peer1->call("is_active")));
	server->call("service", 0);
	CHECK_EQ(Array(server->call("get_peers")).size(), 0);

	// Connect a second client on the reused peer slot and verify packet reception succeeds (no totalWaitingData underflow).
	Ref<RefCounted> client_peer2;
	Ref<RefCounted> server_peer2 = connect_loopback_peer(server, port, event_connect, clients, &client_peer2);
	Ref<RefCounted> client2 = clients[1];

	PackedByteArray payload;
	payload.resize(4);
	payload.set(0, 0x11);
	payload.set(1, 0x22);
	payload.set(2, 0x33);
	payload.set(3, 0x44);
	REQUIRE_EQ(int(client_peer2->call("send", 0, payload, flag_reliable)), OK);

	bool received = false;
	for (int i = 0; i < 500 && !received; i++) {
		client2->call("service", 1);
		Array ev = server->call("service", 1);
		if (int(ev[0]) == event_receive) {
			PackedByteArray pkt = server_peer2->call("get_packet");
			if (pkt == payload) {
				received = true;
			}
		}
	}
	CHECK(received);

	for (const Ref<RefCounted> &c : clients) {
		c->call("destroy");
	}
	server->call("destroy");
}

} // namespace TestENetConnection

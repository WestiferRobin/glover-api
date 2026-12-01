"""Combined streaming; exceptional ordering is a provisional integration policy."""

import concurrent.futures
import copy
import http.client
import json
import signal
import subprocess
import threading
import time

from integration.support import GLOVE, HOST, NetworkTest, free_port, owned_socket, request


class HttpStreamTests(NetworkTest):
    paths = ("/gloves", "/gloves?role=primary", "/gloves?role=secondary")

    def server(self, port=None, bind=HOST):
        port = free_port() if port is None else port
        process = self.start(GLOVE, "client", "--transport", "http", "--bind", bind,
                             "--port", port, "--submission", "combined", "--stream", "true")
        process.ready_http(port)
        return process, port

    @staticmethod
    def sample(index, serial, hand="right"):
        # Up to 1024 distinct ten-bit payloads, including 500 distinct soak samples.
        bits = [(serial >> bit) & 1 for bit in range(10)]
        return {"role": "primary", "hand": hand, "index": index,
                "left": bits[:5], "right": bits[5:]}

    @staticmethod
    def view(sample, path):
        if path == "/gloves":
            return {key: sample[key] for key in ("index", "left", "right")}
        role = path.split("=")[1]
        hand = sample["hand"] if role == "primary" else ("left" if sample["hand"] == "right" else "right")
        return {"role": role, "hand": hand, "index": sample["index"], "fingers": sample[hand]}

    def post(self, port, sample, expected=204, content_type="application/json", path="/gloves"):
        body = sample if isinstance(sample, bytes) else json.dumps(sample)
        headers = {} if content_type is None else {"Content-Type": content_type}
        status, response_headers, output = request(port, "POST", path, body, headers)
        self.assertEqual(status, expected, (sample, output))
        if expected == 204:
            self.assertEqual(output, b"")
        else:
            self.assertTrue(output)
            self.assertTrue(response_headers["content-type"].startswith("text/plain"))

    def snapshot(self, port, path):
        status, headers, body = request(port, path=path)
        self.assertEqual(status, 200, (path, body))
        self.assertEqual(headers["content-type"], "application/json")
        return json.loads(body)

    def views(self, port, sample):
        for path in self.paths:
            self.assertEqual(self.snapshot(port, path), self.view(sample, path))

    def empty(self, port):
        for path in self.paths:
            status, _, body = request(port, path=path)
            self.assertEqual((status, body), (204, b""))

    def stop(self, process, port, sig=signal.SIGTERM):
        process.child.send_signal(sig)
        process.wait(expected=0)
        self.assertEqual(process.stdout, b"")
        self.assertNotIn(b"Error:", process.stderr)
        self.assertFalse(owned_socket(process.child.pid, port, "TCP"))

    @staticmethod
    def race(*operations):
        barrier = threading.Barrier(len(operations), timeout=3)

        def invoke(operation):
            barrier.wait()
            return operation()

        with concurrent.futures.ThreadPoolExecutor(max_workers=len(operations)) as pool:
            futures = [pool.submit(invoke, operation) for operation in operations]
            return [future.result(timeout=5) for future in futures]

    def test_health_empty_and_closed_stdin(self):
        process, port = self.server(bind="0.0.0.0")
        process.child.stdin.close()
        status, headers, body = request(port)
        self.assertEqual((status, json.loads(body)), (200, {"status": "ok"}))
        self.assertEqual(headers["content-type"], "application/json")
        self.empty(port)
        self.stop(process, port)

    def test_first_sample_any_index_both_hands_and_read_only_get(self):
        for hand in ("left", "right"):
            for index in range(5):
                with self.subTest(hand=hand, index=index):
                    process, port = self.server()
                    sample = self.sample(index, 341 + index, hand)
                    self.post(port, sample)
                    self.views(port, sample)
                    self.views(port, sample)
                    self.stop(process, port)

    def test_ordered_cycle_index_four_visibility_and_rollover(self):
        process, port = self.server()
        for serial, index in enumerate((0, 1, 2, 3, 4, 0), 1):
            sample = self.sample(index, serial * 33)
            self.post(port, sample)
            self.views(port, sample)
            self.views(port, sample)
            self.assertIsNone(process.child.poll())
            self.assertEqual(process.stdout, b"")
        self.stop(process, port)

    def test_100_cycles_500_distinct_snapshots(self):
        process, port = self.server()
        for serial in range(500):
            with self.subTest(serial=serial):
                sample = self.sample(serial % 5, serial)
                self.post(port, sample)
                self.views(port, sample)
        self.assertIsNone(process.child.poll())
        self.assertEqual(process.stdout, b"")
        self.stop(process, port)

    def test_provisional_exceptional_sequences(self):
        for sequence in ((4, 0), (4, 4), (0, 0), (0, 2, 4, 0),
                         (0, 1, 3, 2, 4, 0), (3, 4, 0, 4)):
            with self.subTest(sequence=sequence):
                process, port = self.server()
                for serial, index in enumerate(sequence, 1):
                    sample = self.sample(index, serial * 67)
                    self.post(port, sample)
                    self.views(port, sample)
                self.stop(process, port)

    def test_delayed_payload_and_identical_retry_follow_arrival_policy(self):
        process, port = self.server()
        old = self.sample(4, 123)
        new = self.sample(0, 456)
        for sample in (old, new, old, old):
            self.post(port, sample)
            self.views(port, sample)
        self.stop(process, port)

    def test_invalid_requests_preserve_all_views_and_recovery(self):
        process, port = self.server()
        seed = self.sample(4, 341)
        self.post(port, seed)
        valid = self.sample(0, 682)
        invalid = []
        for field, value in (("role", "other"), ("role", "secondary"), ("hand", "up"),
                             ("index", -1), ("index", 5), ("index", True), ("index", 1.0),
                             ("left", [0, 0]), ("right", [0]*6),
                             ("left", [True, 0, 0, 0, 0]), ("right", [1.0, 0, 0, 0, 0]),
                             ("left", [2, 0, 0, 0, 0]), ("right", None)):
            sample = copy.deepcopy(valid)
            sample[field] = value
            invalid.append((sample, 400))
        for field in valid:
            sample = dict(valid)
            del sample[field]
            invalid.append((sample, 400))
        invalid += [(b"{", 400), (b"[]", 400), (dict(valid, extra=1), 400),
                    (dict(valid, fingers=[0]*5), 400),
                    (b'{"role":"primary","role":"primary"}', 400),
                    (dict(valid, left=[[[0]]]), 400),
                    (dict(valid, hand="left"), 409),
                    ({"role": "secondary", "hand": "left", "index": 0, "fingers": [0]*5}, 409)]
        for sample, status in invalid:
            with self.subTest(sample=sample):
                self.post(port, sample, expected=status)
                self.views(port, seed)
                self.assertIsNone(process.child.poll())
        for content_type in (None, "text/plain", "application/json; charset=latin1"):
            self.post(port, valid, expected=415, content_type=content_type)
            self.views(port, seed)
        self.post(port, valid, expected=400, path="/gloves?role=primary")
        self.views(port, seed)
        self.post(port, valid, content_type='Application/JSON; charset="UTF-8"')
        self.views(port, valid)
        self.stop(process, port)

    def test_rejected_first_request_does_not_establish_mapping(self):
        process, port = self.server()
        self.post(port, {"role": "primary", "hand": "right", "index": 0, "fingers": [0]*5}, expected=409)
        self.empty(port)
        sample = self.sample(0, 341, "left")
        self.post(port, sample)
        self.views(port, sample)
        self.stop(process, port)

    def test_concurrent_get_post_snapshots(self):
        process, port = self.server()
        old = self.sample(4, 341)
        self.post(port, old)
        for serial in range(30):
            new = self.sample(serial % 5, 682 + serial)
            results = self.race(lambda: self.post(port, new),
                                *(lambda path=path: self.snapshot(port, path) for path in self.paths))
            for path, snapshot in zip(self.paths, results[1:]):
                self.assertIn(snapshot, (self.view(old, path), self.view(new, path)))
            self.views(port, new)
            old = new
        self.stop(process, port)

    def test_concurrent_valid_posts_serialize_without_assuming_winner(self):
        process, port = self.server()
        for serial in range(20):
            # Same index also exercises concurrent replacement without duplicate rejection.
            samples = (self.sample(serial % 5, serial + 100), self.sample(serial % 5, serial + 700))
            self.race(*(lambda sample=sample: self.post(port, sample) for sample in samples))
            current = self.snapshot(port, "/gloves")
            self.assertIn(current, [self.view(sample, "/gloves") for sample in samples])
            winner = next(sample for sample in samples if self.view(sample, "/gloves") == current)
            self.views(port, winner)
        self.stop(process, port)

    def test_concurrent_invalid_and_valid_posts(self):
        process, port = self.server()
        self.post(port, self.sample(4, 341))
        for serial in range(20):
            valid = self.sample(serial % 5, serial + 500)
            invalid = dict(valid, hand="left")
            self.race(lambda: self.post(port, valid), lambda: self.post(port, invalid, expected=409),
                      lambda: self.post(port, dict(valid, index=5), expected=400))
            self.views(port, valid)
        self.stop(process, port)

    def test_idle_past_finite_deadline_then_first_post(self):
        process, port = self.server()
        start = time.monotonic()
        # No HTTP traffic during this wait. Exit is detected immediately, not retried.
        with self.assertRaises(subprocess.TimeoutExpired):
            process.child.wait(timeout=32)
        self.assertGreaterEqual(time.monotonic() - start, 32)
        self.assertEqual(request(port)[0], 200)
        self.empty(port)
        sample = self.sample(3, 341)
        self.post(port, sample)
        self.views(port, sample)
        self.stop(process, port)

    def test_disconnect_reconnect(self):
        process, port = self.server()
        for serial, index in enumerate((4, 0), 1):
            sample = self.sample(index, serial * 341)
            connection = http.client.HTTPConnection(HOST, port, timeout=2)
            try:
                connection.request("POST", "/gloves", json.dumps(sample), {"Content-Type": "application/json"})
                response = connection.getresponse()
                self.assertEqual((response.status, response.read()), (204, b""))
            finally:
                connection.close()
            self.assertIsNone(process.child.poll())
            self.views(port, sample)
        self.stop(process, port)

    def test_restart_port_reuse_and_empty_state(self):
        process, port = self.server()
        self.post(port, self.sample(4, 341))
        self.stop(process, port)
        replacement, same_port = self.server(port)
        self.assertEqual(same_port, port)
        self.empty(port)
        sample = self.sample(0, 682, "left")
        self.post(port, sample)
        self.views(port, sample)
        self.stop(replacement, port)

    def test_sigint_and_sigterm_empty_one_and_multiple_cycles(self):
        for sig in (signal.SIGINT, signal.SIGTERM):
            for count in (0, 1, 15):
                with self.subTest(signal=sig, samples=count):
                    process, port = self.server()
                    for serial in range(count):
                        self.post(port, self.sample(serial % 5, serial + 100))
                    self.stop(process, port, sig)

    def test_bind_failure_is_nonzero_and_preserves_existing_server(self):
        process, port = self.server()
        collision = self.start(GLOVE, "client", "--transport", "http", "--bind", HOST,
                               "--port", port, "--stream", "true")
        collision.wait(expected=1)
        self.assertIn(b"HTTP bind/listen failed", collision.stderr)
        self.assertEqual(collision.stdout, b"")
        self.assertEqual(request(port)[0], 200)
        self.stop(process, port)

    def test_explicit_stream_false_keeps_finite_duplicate_and_shutdown(self):
        port = free_port()
        process = self.start(GLOVE, "client", "--transport", "http", "--bind", HOST,
                             "--port", port, "--stream", "false", "--timeout-ms", 10000,
                             "--stay-open", "true")
        process.ready_http(port)
        first = self.sample(4, 341)
        self.post(port, first)
        self.post(port, self.sample(0, 682))
        self.post(port, self.sample(4, 123), expected=409)
        self.views(port, first)
        process.child.send_signal(signal.SIGTERM)
        process.wait(expected=1)
        self.assertIn(b"HTTP session failed or incomplete", process.stderr)
        self.assertEqual(process.stdout, b"")

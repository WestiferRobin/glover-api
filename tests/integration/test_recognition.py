import json

from integration.support import (
    ROOT, GLOVE, HOST, NetworkTest, free_port, request
)

DETECTOR = ROOT / "build/chord-detect"


class RecognitionTests(NetworkTest):

    # Start the HTTP API server.
    def server(self):
        port = free_port()

        process = self.start(
            GLOVE, "client",
            "--transport", "http",
            "--bind", HOST,
            "--port", port,
            "--submission", "combined",
            "--stay-open", "true",
            "--timeout-ms", 30000,
        )

        process.ready_http(port)
        return port

    # Submit a simulated glove state.
    def submit(self, port, index, left, right):
        payload = {
            "role": "primary",
            "hand": "right",
            "index": index,
            "left": left,
            "right": right,
        }

        status, _, body = request(
            port,
            "POST",
            "/gloves",
            json.dumps(payload),
            {"Content-Type": "application/json"},
        )

        self.assertEqual((status, body), (204, b""))

    # Run the recognition CLI and return its exact output.
    def detect(self, port, latest_index):
        process = self.start(
            DETECTOR,
            "--IP", f"http://{HOST}:{port}",
            "--Latest-Index", latest_index,
        )

        process.wait()
        self.assertEqual(process.stderr, b"")
        return process.stdout

    # Test when no glove state is available.
    def test_empty_state(self):
        port = self.server()
        self.assertEqual(self.detect(port, 5), b"NULL\n")

    # Test recognition of known words.
    def test_known_words(self):
        port = self.server()

        samples = [
            (0, [1, 0, 0, 0, 0], [0, 0, 0, 0, 1], b"0 I\n"),
            (1, [0, 1, 0, 0, 0], [0, 0, 0, 1, 0], b"1 you\n"),
            (2, [0, 0, 1, 0, 0], [0, 0, 1, 0, 0], b"2 we\n"),
            (3, [1, 0, 1, 0, 0], [0, 0, 0, 1, 0], b"3 that\n"),
        ]

        latest_index = 5

        for index, left, right, expected in samples:
            with self.subTest(index=index):
                self.submit(port, index, left, right)

                self.assertEqual(
                    self.detect(port, latest_index),
                    expected,
                )

                latest_index = index

    # Test duplicate index prevention.
    def test_duplicate_index(self):
        port = self.server()

        self.submit(
            port, 0,
            [1, 0, 0, 0, 0],
            [0, 0, 0, 0, 1],
        )

        self.assertEqual(self.detect(port, 5), b"0 I\n")
        self.assertEqual(self.detect(port, 0), b"NULL\n")

    # Test exact literal space formatting.
    def test_space(self):
        port = self.server()

        self.submit(port, 0, [1]*5, [1]*5)

        self.assertEqual(self.detect(port, 5), b"0  \n")

    # Test an unrecognized finger combination.
    def test_unknown_chord(self):
        port = self.server()

        self.submit(port, 0, [0]*5, [0]*5)

        self.assertEqual(self.detect(port, 5), b"NULL\n")

    # Test recognition when the index wraps from 4 to 0.
    def test_index_rollover(self):
        port = self.server()

        self.submit(
            port, 0,
            [1, 0, 0, 0, 0],
            [0, 0, 0, 0, 1],
        )

        self.assertEqual(self.detect(port, 4), b"0 I\n")

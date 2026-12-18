# SPDX-License-Identifier: GPL-3.0-or-later
"""Check the duration and samples written by the host's panel listen command."""
import io
import socket
import struct
import sys
import tempfile
import unittest
import wave
from contextlib import redirect_stdout
from pathlib import Path
from unittest.mock import Mock, patch

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
import panel


class PanelListenTest(unittest.TestCase):
    def capture(self, samples):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "clip.wav"
            client, source = socket.socketpair()
            with client, source:
                source.sendall(struct.pack("<4I", panel.AUDIO, 1000, 1, 16) + samples)
                source.shutdown(socket.SHUT_WR)
                output = io.StringIO()
                with patch.object(panel.socket, "create_connection", return_value=client), \
                        patch.object(panel.time, "monotonic", return_value=100), redirect_stdout(output):
                    panel.main(["listen", str(path), "0.02"])
            with wave.open(str(path), "rb") as clip:
                self.assertEqual(clip.getnframes(), 20)
                return clip.readframes(20), output.getvalue()

    def test_final_chunk_straddles_end(self):
        samples = bytes(range(60))
        pcm, report = self.capture(samples)
        self.assertEqual(pcm, samples[:40])
        self.assertIn("0.02 s of sound", report)

    def test_short_capture_pads_with_silence(self):
        samples = bytes(range(20))
        pcm, report = self.capture(samples)
        self.assertEqual(pcm, samples + bytes(20))
        self.assertIn("0.01 s of sound", report)

    def test_audio_received_after_deadline_is_excluded(self):
        rate, channels, bits = 48000, 2, 16
        before = struct.pack("<hh", 100, -100) * 240
        after = struct.pack("<hh", 200, -200) * 240
        arrivals = iter([
            (0.0, struct.pack("<4I", panel.AUDIO, rate, channels, bits)),
            (0.03125, before),
            (0.078125, after),  # recv returned after the capture deadline
        ])
        now = 0.0

        def recv(_size):
            nonlocal now
            now, data = next(arrivals)
            return data

        def clock():
            return now

        client = Mock(spec=socket.socket)
        client.recv.side_effect = recv
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "clip.wav"
            with patch.object(panel.socket, "create_connection", return_value=client), \
                    patch.object(panel.time, "monotonic", clock), redirect_stdout(io.StringIO()):
                panel.main(["listen", str(path), "0.0625"])
            with wave.open(str(path), "rb") as clip:
                self.assertEqual(clip.getnframes(), 3000)
                self.assertEqual(clip.readframes(1500), bytes(1500 * 4))
                self.assertEqual(clip.readframes(240), before)
                self.assertEqual(clip.readframes(1260), bytes(1260 * 4))
        client.settimeout.assert_called_with(0.03125)

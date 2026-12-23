import os
import fcntl
from pathlib import Path
import pty
import select
import struct
import subprocess
import tempfile
import termios
import time
import unittest


VERSION = "MAGISK_ACTION_VERSION"
CAPABILITIES = "MAGISK_ACTION_CAPABILITIES"
SUPPORTED = {VERSION: "1", CAPABILITIES: "keyboard mouse paste resize"}


class DemoTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.output = tempfile.TemporaryDirectory(prefix="action-demo-test-")
        cls.addClassCleanup(cls.output.cleanup)
        cls.binary = Path(cls.output.name) / "demo"
        source = Path(__file__).resolve().parents[1] / "demo.c"
        subprocess.run(
            [os.environ.get("CC", "cc"), "-O2", "-Wall", "-Wextra", "-Werror", str(source), "-o", str(cls.binary)],
            check=True,
        )

    def environment(self, values):
        env = os.environ.copy()
        env.pop(VERSION, None)
        env.pop(CAPABILITIES, None)
        env.update(values)
        return env

    def run_pipe(self, values):
        return subprocess.run(
            [str(self.binary)],
            env=self.environment(values),
            input="",
            capture_output=True,
            text=True,
            timeout=2,
        )

    def run_pty(self, values, keys=None):
        master, slave = pty.openpty()
        fcntl.ioctl(slave, termios.TIOCSWINSZ, struct.pack("HHHH", 24, 80, 0, 0))
        before = termios.tcgetattr(slave)
        process = subprocess.Popen(
            [str(self.binary)], stdin=slave, stdout=slave, stderr=slave,
            env=self.environment(values),
        )
        output = bytearray()
        os.set_blocking(master, False)
        try:
            deadline = time.monotonic() + 3
            while time.monotonic() < deadline:
                if select.select([master], [], [], 0.05)[0]:
                    output.extend(os.read(master, 65536))
                if keys is not None and b"\x1b[?1049h" in output:
                    os.write(master, keys)
                    keys = None
                if process.poll() is not None:
                    while select.select([master], [], [], 0)[0]:
                        output.extend(os.read(master, 65536))
                    break
            status = process.wait(timeout=0.2)
            self.assertEqual(before, termios.tcgetattr(slave), "Terminal settings changed after exit")
            return status, output.decode("utf-8")
        finally:
            if process.poll() is None:
                process.kill()
                process.wait(timeout=2)
            os.close(master)
            os.close(slave)

    def test_old_action_with_a_pty_exits_without_input(self):
        # Both streams are terminals, as in a read-only Magisk action page.
        status, output = self.run_pty({})
        self.assertEqual(1, status)
        self.assertIn("旧版", output)
        self.assertIn("不会等待输入", output)
        self.assertNotIn("\x1b", output)

    def test_missing_metadata_without_a_pty_shows_upgrade_message(self):
        result = self.run_pipe({})
        self.assertEqual(1, result.returncode)
        self.assertIn("MAGISK_ACTION_VERSION", result.stdout)
        self.assertNotIn("\x1b", result.stdout)

    def test_old_or_invalid_interface_versions_exit_before_entering_ui(self):
        for version in ("0", "-1", "", "abc", "1suffix", "999999999999999999999999999999999"):
            with self.subTest(version=version):
                status, output = self.run_pty({**SUPPORTED, VERSION: version})
                self.assertEqual(1, status)
                self.assertNotIn("\x1b", output)

    def test_missing_capabilities_are_named_in_the_message(self):
        for capabilities in ("", "keyboard mouse paste", "notkeyboard keyboard2 mouse paste resize"):
            with self.subTest(capabilities=capabilities):
                status, output = self.run_pty({VERSION: "1", CAPABILITIES: capabilities})
                self.assertEqual(1, status)
                self.assertIn("缺少能力", output)
                self.assertNotIn("\x1b", output)
        status, output = self.run_pty({VERSION: "1"})
        self.assertEqual(1, status)
        self.assertIn("keyboard", output)

    def test_metadata_does_not_replace_the_terminal_check(self):
        result = self.run_pipe(SUPPORTED)
        self.assertEqual(1, result.returncode)
        self.assertIn("stdin 和 stdout 必须连接到终端", result.stdout)
        self.assertNotIn("\x1b", result.stdout)

    def test_supported_interface_accepts_unicode_and_restores_terminal(self):
        status, output = self.run_pty(SUPPORTED, keys="你好\r\x03".encode())
        self.assertEqual(0, status)
        self.assertIn("Action API: 1", output)
        self.assertIn("Text: 你好", output)
        self.assertIn("演示已结束", output)

    def test_unknown_capabilities_and_whitespace_are_accepted(self):
        values = {VERSION: "2", CAPABILITIES: "future keyboard\tmouse\npaste resize"}
        status, output = self.run_pty(values, keys=b"\x03")
        self.assertEqual(0, status)
        self.assertIn("Action API: 2", output)


if __name__ == "__main__":
    unittest.main(verbosity=2)

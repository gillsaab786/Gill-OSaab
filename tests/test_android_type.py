import importlib.machinery
import importlib.util
import io
import sys
import unittest
from unittest import mock

from helpers import ROOT

path = ROOT / "files/core-system/usr/libexec/gill-osaab/gosaab-android-type"
loader = importlib.machinery.SourceFileLoader("gosaab_android_type", str(path))
spec = importlib.util.spec_from_loader("gosaab_android_type", loader)
at = importlib.util.module_from_spec(spec)
loader.exec_module(at)


class AndroidType(unittest.TestCase):
    def run_with(self, stdin, argv=()):
        calls = []

        def fake_run(cmd, **kw):
            calls.append(cmd)
            return mock.Mock(returncode=0, stderr="")
        with mock.patch.object(at.subprocess, "run", fake_run), mock.patch.object(sys, "stdin", io.StringIO(stdin)):
            rc = at.main(list(argv))
        return rc, calls

    def test_types_text_with_spaces_as_one_argument(self):
        rc, calls = self.run_with("my pass word")
        self.assertEqual(rc, 0)
        self.assertEqual(calls, [["waydroid", "shell", "--", "input", "text", "my%spass%sword"]])

    def test_enter_and_refusals(self):
        self.assertEqual(self.run_with("", ["--enter"])[1][0][-2:], ["keyevent", "66"])
        self.assertEqual(self.run_with("")[0], 2)
        self.assertEqual(self.run_with("two\nlines")[0], 2)
        self.assertEqual(self.run_with("x" * 300)[0], 2)


if __name__ == "__main__":
    unittest.main()

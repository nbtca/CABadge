"""Verify the Windows ldgen response wrapper without an installed toolchain."""
import importlib.util
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest

HELPER = Path(__file__).resolve().parents[2] / 'usb_screen/device/ldgen_windows.py'
spec = importlib.util.spec_from_file_location('ldgen_windows', HELPER)
wrapper = importlib.util.module_from_spec(spec)
spec.loader.exec_module(wrapper)


class LdgenWindows(unittest.TestCase):
    def test_long_args_preserved_exactly(self):
        with tempfile.TemporaryDirectory(prefix='with space-') as temporary:
            root = Path(temporary)
            script = root / 'ldgen.py'
            script.write_text(
                'from pathlib import Path\n'
                'import json, sys\n'
                'Path(sys.argv[1]).write_text(json.dumps(sys.argv[2:]), encoding="utf-8")\n',
                encoding='utf-8',
            )
            output = root / 'result file.json'
            files = [str(root / ('nested fragment %04d ' % n + 'x' * 40 + '.lf')) for n in range(500)]
            argv = [sys.executable, str(script), str(output), '--fragments', *files]
            self.assertGreater(sum(map(len, argv)), 32767)
            quoted = ['"%s"' % arg if ' ' in arg else arg for arg in argv]
            command = wrapper.ldgen_command(quoted)
            self.assertEqual(command, argv)
            self.assertEqual(wrapper.run_ldgen(command, HELPER, os.environ), 0)
            self.assertEqual(json.loads(output.read_text(encoding='utf-8')), ['--fragments', *files])

    def test_non_ldgen_command_is_untouched(self):
        self.assertIsNone(wrapper.ldgen_command(['gcc', 'main.c', '-o', 'main']))


if __name__ == '__main__':
    unittest.main()

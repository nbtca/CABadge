"""Give the ESP-IDF linker generator a short command on Windows.

PlatformIO 7.1.3 sends its complete linker-fragment list through cmd.exe.
Retain the exact generated argv, but pass it through a temporary JSON file to
a direct runner. No installed SDK or PlatformIO package files are changed.
"""
import json
from pathlib import Path
import runpy
import subprocess
import sys
from tempfile import TemporaryDirectory


def ldgen_command(argv):
    # In a SCons Windows action, quoting around filenames is already present.
    argv = [str(arg).removeprefix('"').removesuffix('"') for arg in argv]
    if len(argv) < 3 or not Path(argv[1]).name.lower() == 'ldgen.py':
        return None
    return argv


def run_ldgen(argv, helper, process_env):
    with TemporaryDirectory(prefix='cabadge-ldgen-') as temporary:
        args = Path(temporary) / 'args.json'
        args.write_text(json.dumps(argv[1:]), encoding='utf-8')
        return subprocess.run(
            [argv[0], str(helper), '--cabadge-ldgen', str(args)],
            env=process_env, check=False,
        ).returncode


def install(build_env):
    original_spawn = build_env['SPAWN']
    helper = Path(build_env.subst('$PROJECT_DIR')) / 'ldgen_windows.py'

    def spawn(shell, escape, cmd, args, process_env):
        argv = ldgen_command(args)
        if argv is not None:
            return run_ldgen(argv, helper, process_env)
        return original_spawn(shell, escape, cmd, args, process_env)

    build_env.Replace(SPAWN=spawn)


if __name__ == '__main__' and sys.argv[1:2] == ['--cabadge-ldgen']:
    sys.argv = json.loads(Path(sys.argv[2]).read_text(encoding='utf-8'))
    # Match normal execution of the SDK script, whose sibling package is ldgen.
    sys.path.insert(0, str(Path(sys.argv[0]).parent))
    runpy.run_path(sys.argv[0], run_name='__main__')
elif sys.platform == 'win32' and 'Import' in globals():
    Import('env')
    install(env)

"""Run clang-tidy using the target headers and multilib selected by GCC."""

from functools import lru_cache
import json
import os
from pathlib import Path
import shlex
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[1]


@lru_cache(maxsize=None)
def target_flags(compiler, cpu_flags, language):
    triple = subprocess.check_output([compiler, '-dumpmachine'], text=True).strip()
    probe = subprocess.run([compiler, *cpu_flags, '-E', '-v', '-x', language, '-'],
                           input='', capture_output=True, text=True, check=True,
                           env={**os.environ, 'LC_ALL': 'C'})
    paths = probe.stderr.partition('#include <...> search starts here:')[2].partition(
        'End of search list.')[0].splitlines()
    if not paths:
        raise SystemExit(f'Cannot determine include paths for {compiler}')
    flags = [f'--target={triple}']
    if language == 'c++':
        flags.append('-nostdinc++')
    # Clang supplies its own compiler intrinsics. Keep GCC's target C and C++ headers.
    internal = {Path(subprocess.check_output([compiler, f'-print-file-name={name}'],
                                             text=True).strip()).resolve()
                for name in ('include', 'include-fixed')}
    for path in paths:
        directory = Path(path.strip()).resolve()
        if directory not in internal:
            flags.extend(['-isystem', str(directory)])
    return flags


def run(build):
    database = json.loads((build / 'compile_commands.json').read_text())
    commands = []
    files = set()
    for entry in database:
        source = (Path(entry['directory']) / entry['file']).resolve()
        if source.suffix not in ('.c', '.cpp', '.cc', '.cxx'):
            continue
        if not any(source.is_relative_to(ROOT / folder) for folder in ('src', 'tests')):
            continue
        args = entry.get('arguments') or shlex.split(entry['command'])
        cpu = tuple(arg for arg in args if arg.startswith(('-mcpu=', '-march=', '-mfloat-abi=',
                                                           '-mfpu=', '-mthumb', '-marm')))
        language = 'c' if source.suffix == '.c' else 'c++'
        flags = target_flags(args[0], cpu, language)
        driver = 'clang' if language == 'c' else 'clang++'
        commands.append({'directory': entry['directory'], 'file': str(source),
                         'arguments': [driver, *flags, *args[1:]]})
        files.add(str(source))
    if not files:
        raise SystemExit('No project C/C++ files in compile_commands.json')
    config = f'--config-file={ROOT / ".clang-tidy"}'
    subprocess.run(['clang-tidy', '--verify-config', config], check=True)
    with tempfile.TemporaryDirectory(dir=build) as temp:
        (Path(temp) / 'compile_commands.json').write_text(json.dumps(commands))
        return subprocess.call(['clang-tidy', '--quiet', config, '-p', temp, *sorted(files)])


if __name__ == '__main__':
    sys.exit(run(Path(sys.argv[1]).resolve()))

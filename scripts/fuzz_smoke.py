#!/usr/bin/env python3
"""
Truncation + byte-flip fuzz smoke test for Rosetta parser frontends.

Per Iteration 8 (lite) of docs/design/DEBUG_ROADMAP.md.  Takes the
GS/OS 6.0.1 validation corpus as seed input, mutates each file with
both truncation (10%/50%/80%) and random byte flips, and runs each
tool.  Any exit code indicating a crash (segfault / access violation
/ abort / timeout) is reported; files are saved for fixture promotion.

Not a replacement for AFL/libFuzzer.  Catches low-hanging crash modes.

Usage:
    python3 scripts/fuzz_smoke.py <build_dir>

Exits 0 on no crashes, non-zero if any crash found.
"""
import os
import random
import subprocess
import glob
import sys
import tempfile

# Windows crash exit codes (access violation, stack overflow, etc.)
WIN_CRASH_CODES = {3221225477, 3221225725, 3221225620, 3221225473}
POSIX_CRASH_CODES = {139, 134, -11, -6}
ALL_CRASH_CODES = WIN_CRASH_CODES | POSIX_CRASH_CODES


def main():
    if len(sys.argv) < 2:
        print(__doc__, file=sys.stderr)
        sys.exit(1)

    build_dir = sys.argv[1]
    repo_dir = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    corpus = os.environ.get(
        'ROSETTA_CORPUS_DIR',
        os.path.join(repo_dir, 'docs', 'source', 'corpus'))
    if not os.path.isdir(corpus):
        print(f'SKIP: fuzz corpus not present at {corpus} '
              f'(set ROSETTA_CORPUS_DIR to a seed directory to run the fuzz smoke test)')
        sys.exit(0)

    # Tool / seed-pattern / extra-include / seed-file extension
    tools = {
        'pciigs': (
            os.path.join(build_dir, 'apps', 'pciigs', 'Release', 'pciigs.exe'),
            ['*.p', '*.pii'],
            [os.path.join(build_dir, 'apps', 'pciigs', 'sym'),
             os.path.join(build_dir, 'apps', 'pciigs', 'corpus_sym')],
            'p',
        ),
        'reziigs': (
            os.path.join(build_dir, 'apps', 'reziigs', 'Release', 'reziigs.exe'),
            ['*.r'],
            [os.path.join(repo_dir, 'apps', 'reziigs', 'includes')],
            'r',
        ),
        'cciigs': (
            os.path.join(build_dir, 'apps', 'cciigs', 'Release', 'cciigs.exe'),
            ['*.c'],
            [os.path.join(repo_dir, 'apps', 'cciigs', 'includes')],
            'c',
        ),
    }

    fuzz_dir = os.path.join(tempfile.gettempdir(), 'rosetta_fuzz_smoke')
    os.makedirs(fuzz_dir, exist_ok=True)
    random.seed(42)

    total_crashes = 0
    total_tested = 0

    for name, (tool, patterns, incs, ext) in tools.items():
        if not os.path.isfile(tool):
            print(f'{name}: skipped (binary not built at {tool})')
            continue

        tested = 0
        crashes = 0
        files = []
        for p in patterns:
            files.extend(glob.glob(os.path.join(corpus, '**', p),
                                   recursive=True))

        # Sample up to 12 files; fuzz each with truncation + byte-flips
        for f in files[:12]:
            try:
                with open(f, 'rb') as fh:
                    data = bytearray(fh.read())
            except OSError:
                continue
            if len(data) < 20:
                continue

            d = os.path.dirname(f)
            base_args = [tool, '-I', d]
            for inc in incs:
                base_args.extend(['-I', inc])
            out_s = os.path.join(fuzz_dir, 'out')

            # Truncation fuzz
            for pct in (10, 50, 80):
                tsize = len(data) * pct // 100
                mut_path = os.path.join(fuzz_dir, f'trunc.{ext}')
                with open(mut_path, 'wb') as fh:
                    fh.write(data[:tsize])
                args = list(base_args) + [mut_path, '-o', out_s]
                try:
                    r = subprocess.run(args, capture_output=True, timeout=10)
                    tested += 1
                    if r.returncode in ALL_CRASH_CODES:
                        print(f'  CRASH {name} rc={r.returncode} '
                              f'truncation({pct}%) on {os.path.basename(f)}')
                        crashes += 1
                except subprocess.TimeoutExpired:
                    print(f'  TIMEOUT {name} truncation({pct}%) on '
                          f'{os.path.basename(f)}')
                    crashes += 1
                    tested += 1

            # Byte-flip fuzz: 3 mutations, 5 flips each
            for seed in range(3):
                mutated = bytearray(data)
                for _ in range(5):
                    idx = random.randint(0, len(mutated) - 1)
                    mutated[idx] ^= random.randint(1, 255)
                mut_path = os.path.join(fuzz_dir, f'flip.{ext}')
                with open(mut_path, 'wb') as fh:
                    fh.write(mutated)
                args = list(base_args) + [mut_path, '-o', out_s]
                try:
                    r = subprocess.run(args, capture_output=True, timeout=10)
                    tested += 1
                    if r.returncode in ALL_CRASH_CODES:
                        print(f'  CRASH {name} rc={r.returncode} '
                              f'byteflip(seed={seed}) on '
                              f'{os.path.basename(f)}')
                        crashes += 1
                except subprocess.TimeoutExpired:
                    print(f'  TIMEOUT {name} byteflip(seed={seed}) on '
                          f'{os.path.basename(f)}')
                    crashes += 1
                    tested += 1

        print(f'{name}: {crashes} crashes / {tested} tested')
        total_crashes += crashes
        total_tested += tested

    print(f'\nTOTAL: {total_crashes} crashes / {total_tested} tests')
    sys.exit(1 if total_crashes > 0 else 0)


if __name__ == '__main__':
    main()

"""Build and run the host tests. Requires Python, GCC and G++ (or Clang)."""

import argparse
from datetime import datetime, timezone
import os
from pathlib import Path
import shutil
import subprocess
import sys


ROOT = Path(__file__).resolve().parents[1]
OUTPUT = ROOT / 'build/host-tests'
COMMON_INCLUDES = ['tests/support', 'firmware/app', 'firmware/bsp', 'lib/can-common/src']


class Runner:
    def __init__(self, cc, cxx):
        self.cc, self.cxx = cc, cxx
        self.cases = 0
        self.env = os.environ.copy()
        # Native Windows compilers may need their runtime DLLs beside the compiler.
        self.env['PATH'] = os.pathsep.join(dict.fromkeys(
            [str(Path(cc).parent), str(Path(cxx).parent), self.env.get('PATH', '')]))

    def command(self, arguments, timeout=60):
        return subprocess.run([str(arg) for arg in arguments], cwd=ROOT, env=self.env,
                              capture_output=True, text=True, check=True, timeout=timeout)

    def build(self, name, sources, includes=(), defines=()):
        output = OUTPUT / name
        output.mkdir(parents=True, exist_ok=True)
        flags = ['-Wall', '-Wextra', '-Werror', '-pedantic', '-UNDEBUG']
        for path in dict.fromkeys([*includes, *COMMON_INCLUDES]):
            flags += ['-isystem' if path == 'lib/minmea' else '-I', str(ROOT / path)]
        flags += ['-D' + value for value in defines]
        objects = []
        for index, source in enumerate(sources):
            source = ROOT / source
            cpp = source.suffix == '.cpp'
            language = ['-std=c++17', '-fno-exceptions', '-fno-rtti'] if cpp else ['-std=gnu11']
            obj = output / f'{index}_{source.stem}.o'
            self.command([self.cxx if cpp else self.cc, *language, *flags,
                          '-c', source, '-o', obj])
            objects.append(obj)
        exe = output / ('test.exe' if os.name == 'nt' else 'test')
        self.command([self.cxx, *objects, '-o', exe])
        return exe

    def run(self, exe, cases=((),)):
        for case in cases:
            arguments = case.split() if isinstance(case, str) else case
            self.command([exe, *arguments], timeout=10)
            self.cases += 1


def time_tests(runner):
    exe = runner.build('time', ['tests/time/test_sample_clock.c', 'tests/time/rtc_mock.c',
                               'firmware/app/time/sample_clock.cpp'],
                       ['tests/time/stubs', 'firmware/app/time'])
    runner.run(exe, ['elapsed', 'rtc', 'invalid_input', 'interrupt_mask', 'rollover',
                     'fraction', 'read_failures', 'set_date_failure', 'set_time_failure',
                     'shift_failure', 'shift_timeout'])
    # Calendar boundaries: first year, leap day after 2038, and last supported year.
    for fields in [(2000, 1, 1), (2040, 2, 29), (2099, 12, 31)]:
        day = datetime(*fields)
        runner.run(exe, [('date', *map(str, fields), '12', '34', '56', '789',
                          str(day.isoweekday()))])


def gnss_tests(runner):
    includes = ['firmware/config/minmea', 'lib/minmea']
    defines = ['MINMEA_INCLUDE_COMPAT']
    sources = ['lib/minmea/minmea.c', 'firmware/app/sensors/gnss/gnss_parser.cpp']
    exe = runner.build('gnss_parser', ['tests/sensors/gnss/test_gnss_parser.cpp', *sources],
                       includes, defines)
    runner.run(exe, ['first_fix', 'normalized_values', 'course', 'invalid_time',
                     'damaged_sentences', 'recovery'])
    for fields in [(2000, 1, 1), (2040, 2, 29), (2079, 12, 31)]:
        day = datetime(*fields)
        runner.run(exe, [('date', day.strftime('%d%m%y'), '123456.789123',
                          day.strftime('%Y-%m-%d') + 'T12:34:56.789')])
    exe = runner.build('gnss_task', ['tests/sensors/gnss/test_gnss_task.cpp',
        'tests/sensors/gnss/test_gnss_c_api.c', *sources,
        'firmware/app/sensors/gnss/gnss_task.cpp', 'firmware/app/time/sample_clock.cpp',
        'tests/time/rtc_mock.c'], [*includes, 'tests/support', 'tests/bsp/uart/stubs',
                                 'tests/time/stubs'], defines)
    runner.run(exe, ['first_fix', 'free_running', 'invalid_before_fix',
                     'rejected_logging', 'tick_wrap', 'rtc_retry'])


def fcc_tests(runner):
    parser = 'firmware/app/sensors/fcc/fcc_parser.cpp'
    exe = runner.build('fcc_parser', ['tests/sensors/fcc/test_fcc_parser.cpp', parser])
    runner.run(exe)
    exe = runner.build('fcc_task', ['tests/sensors/fcc/test_fcc_task.cpp', parser,
                                  'tests/sensors/fcc/test_fcc_c_api.c',
                                  'firmware/app/sensors/fcc/fcc_task.cpp'],
                       ['tests/support', 'tests/bsp/uart/stubs'])
    runner.run(exe, [(), ('reject',)])


def bms_tests(runner):
    exe = runner.build('bms', ['tests/sensors/bms/test_bms.cpp',
        'firmware/app/sensors/bms/orion_bms.c', 'firmware/app/sensors/bms/bms_task.c',
        'firmware/app/logging/csv_format.cpp'], ['tests/sensors/bms/stubs'])
    runner.run(exe, ['normal', 'overflow', 'reject', 'rx_error', 'startup1', 'startup2',
                     'startup3', 'startup4', 'queue_failure', 'task_failure'])


def current_tests(runner):
    exe = runner.build('current', ['tests/sensors/current/test_current.cpp',
        'firmware/app/sensors/current/current_protocol.c',
        'firmware/app/sensors/current/current_task.c', 'firmware/bsp/spi/spi_bus.c'],
        ['tests/sensors/current/stubs'])
    runner.run(exe, ['protocol', 'normal', 'timeout', 'lock_failure', 'bad_frame',
                     'unavailable', 'reject', 'recover', 'task_failure', 'mutex_failure',
                     'configuration'])


def uart_tests(runner):
    exe = runner.build('uart', ['tests/bsp/uart/test_uart_rx.c',
                               'firmware/bsp/uart/uart_port.c'], ['tests/bsp/uart/stubs'])
    runner.run(exe)


def spi_tests(runner):
    exe = runner.build('spi', ['tests/bsp/spi/test_spi.cpp', 'firmware/bsp/spi/spi_bus.c',
                              'firmware/bsp/storage/sd_spi_port.c'],
                       ['tests/bsp/spi/stubs', 'lib/sd_spi/Core/Micro_SD'])
    runner.run(exe)


def logging_tests(runner):
    exe = runner.build('csv', ['tests/logging/test_csv_file.cpp',
                              'firmware/app/logging/csv_file.cpp'])
    runner.run(exe)
    exe = runner.build('storage', ['tests/logging/test_storage.cpp',
                                  'firmware/app/storage/storage.cpp'],
                       ['lib/fatfs/src', 'firmware/config/fatfs', 'firmware/bsp/storage'])
    runner.run(exe)
    exe = runner.build('logging', ['tests/logging/test_logging.cpp',
        'firmware/app/logging/logger.cpp', 'firmware/app/logging/csv_format.cpp',
        'firmware/app/logging/csv_file.cpp'], ['firmware/config/fatfs'],
        ['_POSIX_C_SOURCE=200809L'])
    runner.run(exe, ['recording', 'periodic_sync', 'folders', 'invalid_records',
        'formatting', 'timestamp', 'full_queue', 'bms', 'current', 'root_file',
        'open_failure', 'second_open_failure', 'second_header_write_failure',
        'header_sync_failure', 'write_failure', 'short_write', 'close_failure'])
    for fields in [(2000, 1, 1), (2099, 12, 31)]:
        day = datetime(*fields, 12, 34, 56, tzinfo=timezone.utc)
        runner.run(exe, [('date', *map(str, fields), '12', '34', '56', '789',
                          day.strftime('%Y-%m-%dT%H:%M:%S') + '.789Z')])


SUITES = {'time': time_tests, 'gnss': gnss_tests, 'fcc': fcc_tests, 'bms': bms_tests,
          'current': current_tests, 'uart': uart_tests, 'spi': spi_tests,
          'logging': logging_tests}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cc', default='gcc', help='Native C compiler name or path')
    parser.add_argument('--cxx', default='g++', help='Native C++ compiler name or path')
    parser.add_argument('--suite', choices=SUITES, action='append',
                        help='Run only this suite; repeat to select several')
    args = parser.parse_args()
    cc, cxx = shutil.which(args.cc), shutil.which(args.cxx)
    if not cc or not cxx:
        parser.error('Native C/C++ compilers not found; use --cc and --cxx or add them to PATH.')
    runner = Runner(cc, cxx)
    failed = []
    for name in dict.fromkeys(args.suite or SUITES):
        start = runner.cases
        print(f'Running {name}...', flush=True)
        try:
            SUITES[name](runner)
        except (subprocess.CalledProcessError, subprocess.TimeoutExpired) as error:
            failed.append(name)
            print(f'FAIL: {name}\nCommand: {error.cmd}', file=sys.stderr)
            for output in (error.stdout, error.stderr):
                if output:
                    print(output, file=sys.stderr)
        else:
            print(f'PASS: {name} ({runner.cases - start} test runs)', flush=True)
    print(f'{runner.cases} test runs passed; {len(failed)} suites failed.')
    return bool(failed)


if __name__ == '__main__':
    sys.exit(main())

# Lets a Python test or experiment control a running engine through UCI. It sends
# positions and search requests, collects progress lines, and waits for the final move
# so callers can use the result without parsing the conversation themselves.

"""Small standard-library-only UCI client; no shell execution."""
import queue
import subprocess
import threading
import time
from pathlib import Path


class UCIClient:
    def __init__(self, executable, options=None, timeout=30):
        self.timeout = timeout
        self.process = subprocess.Popen([str(Path(executable).resolve())], stdin=subprocess.PIPE,
                                        stdout=subprocess.PIPE, text=True, bufsize=1)
        self.lines = queue.Queue()
        self.reader = threading.Thread(target=self._read, daemon=True)
        self.reader.start()
        try:
            self.send('uci')
            self.identification = self.until(lambda line: line == 'uciok')
            for key, value in (options or {}).items():
                self.send(f'setoption name {key} value {str(value).lower()}')
            self.ready()
        except BaseException:
            self.close()
            raise

    def _read(self):
        for line in self.process.stdout:
            self.lines.put(line.rstrip())
        # Signal end of output so a caller waiting for bestmove can detect an engine exit.
        self.lines.put(None)

    def send(self, line):
        self.process.stdin.write(line + '\n')
        self.process.stdin.flush()

    def until(self, predicate, timeout=None):
        deadline = time.monotonic() + (self.timeout if timeout is None else timeout)
        result = []
        while True:
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                raise TimeoutError('UCI response timed out')
            try:
                line = self.lines.get(timeout=remaining)
            except queue.Empty as error:
                raise TimeoutError('UCI response timed out') from error
            if line is None:
                raise RuntimeError(f'Engine exited unexpectedly: {self.process.poll()}')
            result.append(line)
            if line.startswith(('info string error', 'info string search error')):
                raise RuntimeError(line)
            if predicate(line):
                return result

    def ready(self):
        self.send('isready')
        self.until(lambda line: line == 'readyok')

    def analyze(self, position, *, depth=None, nodes=None, movetime=None):
        self.send('ucinewgame')
        self.send('position ' + position)
        command = 'go'
        if depth is not None:
            command += f' depth {depth}'
        if nodes is not None:
            command += f' nodes {nodes}'
        if movetime is not None:
            command += f' movetime {movetime}'
        if command == 'go':
            raise ValueError('Provide a finite depth, node, or time limit')
        start = time.perf_counter()
        self.send(command)
        lines = self.until(lambda line: line.startswith('bestmove '))
        result = {'bestmove': lines[-1].split()[1], 'nodes': 0, 'depth': 0, 'time_ms': 0,
                  'nps': 0, 'wall_ms': (time.perf_counter() - start) * 1000}
        for line in lines:
            words = line.split()
            if words[:1] != ['info'] or 'string' in words:
                continue
            for key, destination in [('nodes', 'nodes'), ('depth', 'depth'), ('time', 'time_ms'), ('nps', 'nps')]:
                if key in words:
                    result[destination] = int(words[words.index(key) + 1])
            if 'score' in words:
                i = words.index('score')
                result['score_type'], result['score'] = words[i + 1], int(words[i + 2])
            if 'pv' in words:
                result['pv'] = words[words.index('pv') + 1:]
        return result

    def close(self):
        if self.process.poll() is None:
            try:
                self.send('quit')
                self.process.wait(timeout=5)
            except (BrokenPipeError, subprocess.TimeoutExpired):
                self.process.kill()
                self.process.wait()
        if self.process.stdin:
            self.process.stdin.close()
        if self.process.stdout:
            self.process.stdout.close()
        self.reader.join(timeout=1)

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.close()

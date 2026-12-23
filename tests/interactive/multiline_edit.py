#!/usr/bin/env python3
"""PTY test for multi-line editing and Up/Down line navigation."""
import os
import pty
import select
import sys
import tempfile
import time

binary = os.path.abspath(sys.argv[1])


def read_until(fd, marker, timeout=4):
    output = b""
    deadline = time.monotonic() + timeout
    while marker not in output and time.monotonic() < deadline:
        ready, _, _ = select.select([fd], [], [], max(0, deadline - time.monotonic()))
        if not ready:
            break
        try:
            chunk = os.read(fd, 4096)
        except OSError:
            break
        if not chunk:
            break
        output += chunk
    return output


def read_for(fd, duration=0.25):
    output = b""
    deadline = time.monotonic() + duration
    while time.monotonic() < deadline:
        ready, _, _ = select.select([fd], [], [], max(0, deadline - time.monotonic()))
        if not ready:
            break
        try:
            output += os.read(fd, 4096)
        except OSError:
            break
    return output


with tempfile.TemporaryDirectory(prefix="dax-ml-") as home:
    env = os.environ.copy()
    env["HOME"] = home
    env["TERM"] = "xterm"
    env["PS1"] = "ML_READY> "
    env["PS2"] = "ML_CONT> "
    env.pop("NO_COLOR", None)

    pid, fd = pty.fork()
    if pid == 0:
        os.execve(binary, [binary], env)

    try:
        read_until(fd, b"ML_READY> ")
        os.write(fd, b"if true; then\r")
        out = read_for(fd, 0.2)
        if b"ML_CONT> " not in out:
            raise AssertionError(f"PS2 continuation prompt not shown in multi-line buffer: {out!r}")
        os.write(fd, b"echo MULTILINE_EDIT_OK\r")
        read_for(fd, 0.2)
        # Navigate up inside the multi-line buffer and back down, then finish with fi
        os.write(fd, b"\x1b[A\x1b[Bfi\r")
        res = read_until(fd, b"ML_READY> ")
        if b"MULTILINE_EDIT_OK" not in res:
            raise AssertionError(f"multi-line block did not execute properly: {res!r}")

        os.write(fd, b"exit\n")
        deadline = time.monotonic() + 5
        while time.monotonic() < deadline:
            waited, _ = os.waitpid(pid, os.WNOHANG)
            if waited == pid:
                break
            time.sleep(0.05)
        else:
            raise AssertionError("dax did not exit after 'exit' command")
    finally:
        try:
            os.close(fd)
        except OSError:
            pass
        try:
            os.kill(pid, 9)
        except ProcessLookupError:
            pass
        try:
            os.waitpid(pid, os.WNOHANG)
        except ChildProcessError:
            pass

print("Dax multi-line editing PTY checks passed", flush=True)

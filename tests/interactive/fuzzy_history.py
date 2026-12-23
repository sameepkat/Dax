#!/usr/bin/env python3
"""PTY test for interactive Ctrl+R fuzzy history search."""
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


with tempfile.TemporaryDirectory(prefix="dax-fuzzy-") as home:
    env = os.environ.copy()
    env["HOME"] = home
    env["TERM"] = "xterm"
    env["PS1"] = "FUZZY_READY> "
    env.pop("NO_COLOR", None)

    pid, fd = pty.fork()
    if pid == 0:
        os.execve(binary, [binary], env)

    try:
        read_until(fd, b"FUZZY_READY> ")
        os.write(fd, b"echo alpha-beta-gamma\n")
        read_until(fd, b"FUZZY_READY> ")
        os.write(fd, b"echo completely-different\n")
        read_until(fd, b"FUZZY_READY> ")

        # Trigger Ctrl+R, type non-contiguous fuzzy query "abg", accept with Enter
        os.write(fd, b"\x12")
        picker = read_for(fd, 0.2)
        if b"history>" not in picker:
            raise AssertionError(f"Ctrl+R did not open fuzzy history picker: {picker!r}")
        os.write(fd, b"abg")
        filtered = read_for(fd, 0.2)
        if b"alpha-beta-gamma" not in filtered:
            raise AssertionError(f"fuzzy query 'abg' did not match alpha-beta-gamma: {filtered!r}")
        os.write(fd, b"\r")
        accepted = read_for(fd, 0.2)
        # Enter inserts into prompt without executing; pressing Enter again runs it
        os.write(fd, b"\n")
        ran = read_until(fd, b"FUZZY_READY> ")
        if b"alpha-beta-gamma" not in (accepted + ran):
            raise AssertionError(f"selected fuzzy entry was not inserted/executed: accepted={accepted!r} ran={ran!r}")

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

print("Dax fuzzy history search PTY checks passed", flush=True)

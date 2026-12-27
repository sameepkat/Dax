#!/usr/bin/env python3
"""PTY test for context-aware built-in and Janet completions."""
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


with tempfile.TemporaryDirectory(prefix="dax-comp-") as home:
    config_dir = os.path.join(home, "xdg", "dax")
    comp_dir = os.path.join(config_dir, "completions")
    os.makedirs(comp_dir)
    os.makedirs(os.path.join(home, "onlydir"))
    os.makedirs(os.path.join(home, "Documents"))
    os.makedirs(os.path.join(home, "Downloads"))
    with open(os.path.join(home, "regularfile"), "w") as f:
        f.write("hi\n")
    with open(os.path.join(config_dir, "init.janet"), "w") as f:
        f.write('(dax/register-completion "mytool" (fn [words cword prefix] ["deploy" "debug" "status"]))\n')
    with open(os.path.join(comp_dir, "lazytool.janet"), "w") as f:
        f.write('(dax/register-completion "lazytool" (fn [words cword prefix] ["build" "bench" "clean"]))\n')

    env = os.environ.copy()
    env["HOME"] = home
    env["XDG_CONFIG_HOME"] = os.path.join(home, "xdg")
    env["TERM"] = "xterm"
    env["PS1"] = "COMP_READY> "
    env.pop("NO_COLOR", None)

    pid, fd = pty.fork()
    if pid == 0:
        os.chdir(home)
        os.execve(binary, [binary], env)

    try:
        read_until(fd, b"COMP_READY> ")

        # git subcommand completion
        os.write(fd, b"git chec\t")
        out = read_for(fd)
        if b"checkout" not in out:
            raise AssertionError(f"git subcommand completion failed: {out!r}")
        os.write(fd, b"\x03")
        read_until(fd, b"COMP_READY> ")

        # cd directory-only completion
        os.write(fd, b"cd o\t")
        out = read_for(fd)
        if b"onlydir/" not in out:
            raise AssertionError(f"cd directory completion failed: {out!r}")
        os.write(fd, b"\x03")
        read_until(fd, b"COMP_READY> ")

        # Janet dax/register-completion
        os.write(fd, b"mytool dep\t")
        out = read_for(fd)
        if b"deploy" not in out:
            raise AssertionError(f"Janet completion failed: {out!r}")
        os.write(fd, b"\x03")
        read_until(fd, b"COMP_READY> ")

        # Lazy-loaded completions/<cmd>.janet
        os.write(fd, b"lazytool ben\t")
        out = read_for(fd)
        if b"bench" not in out:
            raise AssertionError(f"lazy-loaded Janet completion failed: {out!r}")
        os.write(fd, b"\x03")
        read_until(fd, b"COMP_READY> ")

        # Ambiguous cd completion lists candidates on first Tab, opens interactive menu on second Tab
        os.write(fd, b"cd Do\t")
        out = read_for(fd)
        if b"Documents/" not in out or b"Downloads/" not in out:
            raise AssertionError(f"ambiguous completion did not list candidates: {out!r}")
        os.write(fd, b"\t")
        out = read_for(fd)
        if b"Documents/" not in out:
            raise AssertionError(f"second Tab did not open completion menu: {out!r}")
        os.write(fd, b"\r")
        read_for(fd)
        os.write(fd, b"\x03")
        read_until(fd, b"COMP_READY> ")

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

print("Dax context-aware completion PTY checks passed", flush=True)

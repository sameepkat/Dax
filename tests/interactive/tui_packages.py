#!/usr/bin/env python3
"""Integration and PTY tests for Dax TUI subcommands and GitHub-style marketplace."""
import os
import pty
import select
import subprocess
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


def make_git_repo(path, files):
    os.makedirs(path, exist_ok=True)
    for rel, content in files.items():
        full = os.path.join(path, rel)
        os.makedirs(os.path.dirname(full), exist_ok=True)
        with open(full, "w", encoding="utf-8") as f:
            f.write(content)
    subprocess.run(["git", "init", "-b", "main", path], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    subprocess.run(["git", "-C", path, "config", "user.email", "test@example.com"], check=True)
    subprocess.run(["git", "-C", path, "config", "user.name", "Test"], check=True)
    subprocess.run(["git", "-C", path, "add", "."], check=True)
    subprocess.run(["git", "-C", path, "commit", "-m", "init"], check=True, stdout=subprocess.DEVNULL)


with tempfile.TemporaryDirectory(prefix="dax-pkg-") as tmp:
    env = os.environ.copy()
    env["HOME"] = os.path.join(tmp, "home")
    env["XDG_CONFIG_HOME"] = os.path.join(tmp, "config")
    env["XDG_DATA_HOME"] = os.path.join(tmp, "data")
    env["TERM"] = "xterm"
    env.pop("NO_COLOR", None)
    os.makedirs(env["HOME"])

    # 1. Create a local theme package repo and a local tap registry repo.
    theme_repo = os.path.join(tmp, "repos", "sample-theme")
    make_git_repo(theme_repo, {
        "dax-pkg.janet": '{:name "sample-ocean" :type :theme :version "1.0.0" :author "tester" :description "Ocean palette" :entry "theme.janet"}\n',
        "theme.janet": '(dax/define-theme "sample-ocean" {:description "Ocean palette" :valid-command "\\e[36m" :invalid-command "\\e[35m" :suggestion "\\e[90m" :prompt "\\e[1;34m" :git-branch "\\e[33m"})\n',
    })
    addon_repo = os.path.join(tmp, "repos", "sample-addon")
    make_git_repo(addon_repo, {
        "dax-pkg.janet": '{:name "sample-addon" :type :addon :version "0.1.0" :author "tester" :description "Adds hello-addon alias" :entry "init.janet"}\n',
        "init.janet": '(dax/alias "hello_addon" "echo ADDON_LOADED_OK")\n',
    })
    tap_repo = os.path.join(tmp, "repos", "local-tap")
    make_git_repo(tap_repo, {
        "registry.janet": (
            '[{:name "sample-ocean" :repo "' + theme_repo + '" :type :theme :author "tester" :description "Ocean palette" :tags ["blue"]}\n'
            ' {:name "sample-addon" :repo "' + addon_repo + '" :type :addon :author "tester" :description "Adds hello-addon alias" :tags ["demo"]}]\n'
        ),
    })

    # 2. Verify CLI theme list & direct selection + persistence.
    themes_out = subprocess.run([binary, "theme", "list"], env=env, capture_output=True, text=True, check=True).stdout
    for name in ("dax", "high-contrast", "no-color", "nord", "dracula", "tokyo-night", "gruvbox"):
        if name not in themes_out:
            raise AssertionError(f"built-in theme {name!r} missing from `dax theme list`: {themes_out!r}")
    subprocess.run([binary, "theme", "nord"], env=env, check=True, stdout=subprocess.DEVNULL)
    state_path = os.path.join(env["XDG_CONFIG_HOME"], "dax", "state.janet")
    with open(state_path, encoding="utf-8") as f:
        if ':theme "nord"' not in f.read():
            raise AssertionError("state.janet did not persist selected theme 'nord'")

    # 3. Verify tap add, install, enable/disable, remove via CLI.
    subprocess.run([binary, "tap", "add", tap_repo], env=env, check=True, stdout=subprocess.DEVNULL)
    subprocess.run([binary, "install", "-y", theme_repo], env=env, check=True, stdout=subprocess.DEVNULL)
    subprocess.run([binary, "install", "-y", addon_repo], env=env, check=True, stdout=subprocess.DEVNULL)
    addons_out = subprocess.run([binary, "addons", "list"], env=env, capture_output=True, text=True, check=True).stdout
    if "[x] sample-addon" not in addons_out or "sample-ocean" not in addons_out:
        raise AssertionError(f"unexpected `dax addons list` output: {addons_out!r}")

    subprocess.run([binary, "disable", "sample-addon"], env=env, check=True, stdout=subprocess.DEVNULL)
    addons_out = subprocess.run([binary, "addons", "list"], env=env, capture_output=True, text=True, check=True).stdout
    if "[ ] sample-addon" not in addons_out:
        raise AssertionError(f"disable did not update state: {addons_out!r}")
    subprocess.run([binary, "enable", "sample-addon"], env=env, check=True, stdout=subprocess.DEVNULL)

    # 4. Verify `dax --script theme` still runs a script file named `theme`.
    script_file = os.path.join(tmp, "theme")
    with open(script_file, "w", encoding="utf-8") as f:
        f.write("echo SCRIPT_THEME_OK\n")
    script_out = subprocess.run([binary, "--script", script_file], env=env, capture_output=True, text=True, check=True).stdout
    if "SCRIPT_THEME_OK" not in script_out:
        raise AssertionError(f"--script theme did not execute: {script_out!r}")

    # 5. Verify TUIs open cleanly in a PTY and `dax theme` applies immediately in-session.
    pid, fd = pty.fork()
    if pid == 0:
        os.execve(binary, [binary], env)
    try:
        read_for(fd, 0.35)
        os.write(fd, b"dax theme\r")
        theme_tui = read_for(fd, 0.35)
        if b"Dax Theme Selector" not in theme_tui or b"sample-ocean" not in theme_tui:
            raise AssertionError(f"dax theme TUI did not render expected themes: {theme_tui!r}")
        os.write(fd, b"q")
        read_for(fd, 0.2)

        os.write(fd, b"dax addons\r")
        addons_tui = read_for(fd, 0.35)
        if b"Dax Installed Add-ons" not in addons_tui or b"sample-addon" not in addons_tui:
            raise AssertionError(f"dax addons TUI did not render installed packages: {addons_tui!r}")
        os.write(fd, b"q")
        read_for(fd, 0.2)

        os.write(fd, b"dax market\r")
        market_tui = read_for(fd, 0.35)
        if b"Dax Marketplace" not in market_tui or b"sample-ocean" not in market_tui:
            raise AssertionError(f"dax market TUI did not render tap entries: {market_tui!r}")
        os.write(fd, b"q")
        read_for(fd, 0.2)

        # In-session immediate theme apply
        os.write(fd, b"dax theme dracula\r")
        applied = read_for(fd, 0.35)
        if b"38;5;141m" not in applied:
            raise AssertionError(f"in-session `dax theme dracula` did not apply immediately: {applied!r}")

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

    # 6. Verify remove cleans up state and directory.
    subprocess.run([binary, "remove", "sample-addon"], env=env, check=True, stdout=subprocess.DEVNULL)
    if os.path.exists(os.path.join(env["XDG_DATA_HOME"], "dax", "packages", "sample-addon")):
        raise AssertionError("remove did not delete package directory")

print("Dax TUI subcommands and marketplace checks passed", flush=True)

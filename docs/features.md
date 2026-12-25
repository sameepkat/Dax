# Features

## Interactive Line Editing

- **Live syntax highlighting** — valid commands, invalid commands, flags, strings, operators, comments, and paths are colored as you type according to the active theme.
- **Ghost history autosuggestions** — Dax previews matching commands from your history in muted text.
- **Deferred line wrapping & resize handling** — Dax queries the live terminal size via `ioctl(TIOCGWINSZ)` on every redraw so split panes and narrow windows stay aligned.
- **Ctrl+C behavior** — pressing `Ctrl+C` hides the remaining ghost suggestion while preserving what you already typed plus `^C`, then moves cleanly to a fresh prompt. On multi-line continuation prompts (`PS2`), `Ctrl+C` cancels the continuation line cleanly.

## Fuzzy History Search (`Ctrl+R`)

Press `Ctrl+R` to open an interactive, inline fuzzy history picker:

- Type to filter history entries across all commands.
- Use `Up` / `Down` arrows to move the selection.
- Press `Enter` to insert the selected command onto your prompt line for review or editing.
- Press `Ctrl+C` or `Ctrl+G` to cancel and return to your original prompt.

## Multi-line Editing

Dax supports editing multi-line commands (for example, unclosed quotes, pipes, or control blocks) with a configurable continuation prompt (`PS2`). Customize it in Janet with `(dax/set-continuation-prompt "... ")`.

## Command-Line Options

| Flag | Description |
|---|---|
| `--help` | Show usage and exit |
| `--version` | Show Dax version and exit |
| `-c COMMAND` | Run a single Dax command string |
| `-i` | Force interactive mode |
| `-l` | Start as a login shell (Termux extension) |
| `-s` | Read shell commands from standard input |
| `--janet FILE [ARGS...]` | Run a Janet script with Dax APIs |
| `--janet-restricted DIR FILE` | Run a Janet script confined to `DIR` (Linux Landlock/seccomp) |
| `-o OPTION` / `+o OPTION` | Enable or disable named shell options |

## Built-in TUI Subcommands

These work both as CLI commands from any shell and **live inside a running Dax session** (applying changes immediately without restarting). See [Themes & Marketplace](themes-and-marketplace.md#subcommand-reference) for full flags, keybindings, and examples.

| Command | Summary |
|---|---|
| `dax theme [list \| NAME]` | Browse, list, or switch themes with live preview |
| `dax addons [list]` / `dax plugins` | Manage installed addons and plugins |
| `dax market [refresh]` / `dax browse` | Browse, search, install, and remove marketplace packages |
| `dax install <spec> [--ref REF] [-y]` | Install from `owner/repo`, `owner/repo#subdir`, or Git URL |
| `dax remove <name>` | Uninstall a package and clean up its state |
| `dax update [name]` | Update one or all installed packages |
| `dax enable <name>` / `dax disable <name>` | Toggle an installed addon or theme |
| `dax tap [list \| add \| remove \| refresh]` | Manage GitHub tap repositories |

## Manual Page

Dax ships a portable `man(7)` manual page installed to `$(PREFIX)/share/man/man1/dax.1`:

```bash
man dax
```

# Dax

**Dax** is a fast, customizable Unix shell written in C++17 with interactive line editing, history autosuggestions, syntax highlighting, context-aware completions, built-in TUIs, and an embedded **Janet** scripting runtime.

## Why Dax?

- **Fast interactive editing** — bundled GNU Readline with live syntax highlighting, ghost autosuggestions, multi-line editing, and fuzzy history search (`Ctrl+R`).
- **Configured with Janet** — replace brittle shell rc files with a real Lisp-like language in `~/.config/dax/init.janet`.
- **Context-aware completions** — built-in directory/file/`make` completions plus lazy-loaded Janet completions for `git`, `docker`, `pacman`, `systemctl`, and your own commands.
- **Themes & decentralized marketplace** — 19 built-in themes and interactive TUIs (`dax theme`, `dax addons`, `dax market`) backed by GitHub repos and taps.
- **Lightweight & portable** — builds cleanly on Linux and macOS with zero heavy runtime dependencies (Janet is embedded).

## Quick Links

- [Getting Started](getting-started.md) — install Dax and set it as your default shell.
- [Features](features.md) — interactive editing, keybindings, man page, and CLI subcommands.
- [Janet Configuration](janet-config.md) — full reference for every `dax/*` API.
- [Completions](completions.md) — use and write custom completions.
- [Themes & Marketplace](themes-and-marketplace.md) — customize colors and install community addons.

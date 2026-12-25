# Completions

Dax combines fast built-in completions with extensible, lazy-loaded **Janet** completion scripts.

## Built-in Completions

- **Files & directories** — standard Readline filename completion everywhere, including `~/...`.
- **`cd` / `pushd`** — directory-only completion with `~/` → `$HOME/` expansion (preserving `~/` in the displayed result).
- **`make`** — extracts targets from `GNUmakefile`, `makefile`, or `Makefile`.
- **Shipped Janet completions** — `git`, `docker`, `pacman`, and `systemctl` (installed to `$(PREFIX)/share/dax/completions/`).

You can override the system completions directory with `DAX_COMPLETIONS_DIR`.

## Custom Completions in Janet

Register a completion handler using `dax/register-completion`:

```janet
(dax/register-completion "mytool"
  (fn [words cword prefix]
    ["deploy" "debug" "status" "logs"]))
```

Arguments passed to your handler:

| Argument | Description |
|---|---|
| `words` | Array of tokenized words on the current line |
| `cword` | Index of the word currently being completed |
| `prefix` | Current prefix being typed |

Return an array of candidate strings; Dax filters them by `prefix`.

## Lazy-Loaded Completion Files

Instead of putting every completion in `init.janet`, drop a file at:

```text
~/.config/dax/completions/<command>.janet
```

Dax automatically loads `<command>.janet` the first time you press `Tab` for `<command>`.

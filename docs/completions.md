# Completions

Dax combines fast built-in completions with extensible, lazy-loaded **Janet** completion scripts.

## Built-in Completions

| Context | Behavior |
|---|---|
| General arguments | Standard Readline filename & directory completion (including `~/...`) |
| `cd` / `pushd` | Directory-only completion with `~/` → `$HOME/` expansion (preserving `~/` in displayed matches) |
| `make` | Extracts target names from `GNUmakefile`, `makefile`, or `Makefile` |
| `git`, `docker`, `pacman`, `systemctl` | Shipped Janet completion scripts in `$(PREFIX)/share/dax/completions/` |

You can override the system completions directory with the `DAX_COMPLETIONS_DIR` environment variable.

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

### Subcommand-aware example

```janet
(dax/register-completion "myctl"
  (fn [words cword prefix]
    (if (= cword 1)
      ["start" "stop" "restart" "status"]
      (case (words 1)
        "start"  ["api" "worker" "db"]
        "stop"   ["api" "worker" "db"]
        []))))
```

## Lazy-Loaded Completion Files

Instead of putting every completion in `init.janet`, drop a file at:

```text
~/.config/dax/completions/<command>.janet
```

Dax automatically loads `<command>.janet` the first time you press `Tab` for `<command>`.

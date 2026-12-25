# Janet Configuration

Dax embeds [Janet](https://janet-lang.org/) as its configuration and scripting language. Every interactive session automatically loads:

1. `$XDG_CONFIG_HOME/dax/init.janet` (if `XDG_CONFIG_HOME` is set), or
2. `~/.config/dax/init.janet`.

You can also reload your config at any time inside Dax:

```bash
source ~/.config/dax/init.janet
```

Or run standalone Janet scripts with access to all `dax/*` APIs:

```bash
dax --janet path/to/script.janet arg1 arg2
```

---

## Aliases

Define shell aliases with `dax/alias`:

```janet
(dax/alias "ll" "ls -lah")
(dax/alias "gs" "git status -sb")
(dax/alias "e" "emacsclient -nw")
(dax/alias "rebuild" "nh os switch ~/nix-config/")
```

---

## Environment Variables & `PATH`

Use `dax/getenv` and `dax/setenv` to read and modify Dax's environment:

```janet
(dax/setenv "EDITOR" "nvim")
(dax/setenv "PAGER" "less -R")
```

To safely prepend directories like `~/bin` to `PATH` without duplicates:

```janet
(def home (or (dax/getenv "HOME") ""))
(var current-path (or (dax/getenv "PATH") ""))

(defn prepend-path [dir]
  (def expanded
    (if (string/has-prefix? "~/" dir)
      (string home (string/slice dir 1))
      dir))
  (def entries (string/split ":" current-path))
  (when (not (index-of expanded entries))
    (set current-path (string expanded ":" current-path))
    (dax/setenv "PATH" current-path)))

(prepend-path "~/bin")
(prepend-path "~/.local/bin")
```

---

## Working Directory

```janet
(print (dax/cwd))    # Print current working directory
(dax/cd "/tmp")      # Change Dax's working directory
```

---

## Prompt Customization

### Static prompt (`dax/set-prompt`)

```janet
(dax/set-prompt "dax> ")
```

### Format string (`dax/set-prompt-format`)

Supported placeholders:

| Placeholder | Meaning |
|---|---|
| `{dir}` | Current directory |
| `{branch}` | Active Git branch (when enabled) |
| `{status}` | Previous command exit status indicator |
| `{symbol}` | Prompt symbol (`>` / `#`) |

```janet
(dax/set-prompt-format "{dir} {branch} {status}{symbol} ")
(dax/set-git-branch true)
```

### Continuation prompt (`dax/set-continuation-prompt`)

```janet
(dax/set-continuation-prompt "... ")
```

### Right-side prompt (`dax/set-rprompt-format`)

Display right-aligned metadata on the prompt line. Dax automatically hides `RPROMPT` on narrow panes so it never collides with typed text.

| Placeholder | Meaning |
|---|---|
| `{status}` | Non-zero exit status of the previous command (in red) |
| `{duration}` | Execution duration of the previous command (shown when ≥ 100ms) |
| `{branch}` | Active Git branch (from non-blocking async cache) |
| `{dirty}` | Git status indicators (`*` dirty, `+N` ahead, `-N` behind) |
| `{time}` | Current 24-hour clock time (`HH:MM`) |

```janet
(dax/set-rprompt-format "{status} {duration} {branch}{dirty} {time}")
```

---

## Abbreviations (`dax/abbr`)

Define Fish-style interactive abbreviations that expand in place when you press `Space` or `Enter` in command position (so command history stores the full expanded command):

```janet
(dax/abbr "gst" "git status -sb")
(dax/abbr "gco" "git checkout")
(dax/abbr "nrs" "sudo nixos-rebuild switch")
```

---

## Colors & Themes

Select a built-in or custom theme:

```janet
(dax/set-colorscheme "dracula")
```

Define or override your own theme palette with `dax/define-theme`:

```janet
(dax/define-theme "my-ocean"
  {:prompt           "\x1b[38;5;75m"
   :valid_command    "\x1b[38;5;114m"
   :invalid_command  "\x1b[38;5;203m"
   :suggestion       "\x1b[38;5;242m"
   :flag             "\x1b[38;5;180m"
   :string_lit       "\x1b[38;5;150m"
   :op               "\x1b[38;5;141m"
   :comment          "\x1b[38;5;240m"
   :path             "\x1b[38;5;117m"})

(dax/set-colorscheme "my-ocean")
```

---

## History Configuration

Configure limits, storage path, and filtering with `dax/history-config`:

```janet
(dax/history-config
  {:max-entries 50000
   :dedup true})
```

---

## Keybindings

Bind a Readline key sequence to a named Dax action with `dax/bind-key`:

```janet
(dax/bind-key "\\C-f" "accept-suggestion")
(dax/bind-key "\\C-r" "fuzzy-history")
```

---

## Custom Interactive Commands

Register a Janet function as a first-class interactive command using `dax/register-command`. Command arguments are passed as variadic arguments (`[& args]`):

```janet
(dax/register-command "hello"
  (fn [& args]
    (def target (if (empty? args) "world" (args 0)))
    (print "Hello, " target "!")
    0))
```

Remove a registered command with:

```janet
(dax/unregister-command "hello")
```

---

## Lifecycle Hooks (`dax/on`)

`dax/on` supports the following events:

| Event | Callback Signature | When it runs |
|---|---|---|
| `:startup` | `(fn [])` | Once when an interactive session starts |
| `:chdir` | `(fn [])` | After `cd` or `dax/cd` changes the working directory |
| `:prompt` | `(fn [])` | Right before each primary interactive prompt |
| `:preexec` | `(fn [cmd])` | Right before executing a command |
| `:postexec` | `(fn [cmd status duration-ms])` | Right after a command finishes |

```janet
(dax/on :startup
  (fn []
    (print "Welcome to Dax!")))

(dax/on :chdir
  (fn []
    (dax/execute ["zoxide" "add" (dax/cwd)])))

(dax/on :postexec
  (fn [cmd status duration-ms]
    (when (> duration-ms 5000)
      (print "Finished in " duration-ms "ms (exit " status ")"))))
```

---

## Executing External Commands Safely

`dax/execute` runs an `argv` array directly **without shell parsing** (preventing command injection):

```janet
(def res (dax/execute ["git" "rev-parse" "--short" "HEAD"]))
(when (= (res :exit-code) 0)
  (print "Commit: " (string/trim (res :stdout))))
```

Options table supports `:env`, `:timeout-ms`, and `:max-output-bytes`:

```janet
(def res (dax/execute ["printenv" "MY_VAR"]
                      {:env {"MY_VAR" "hello"}
                       :timeout-ms 1000
                       :max-output-bytes 4096}))
```

Returned struct keys: `:stdout`, `:stderr`, `:exit-code`, `:timed-out`, `:truncated`.

---

## Confined Sessions & Approval Helpers

For automation or running untrusted commands on Linux (Landlock + seccomp):

```janet
(def session (dax/session-create {:workspace "/tmp/work"
                                  :timeout-ms 5000
                                  :network false}))
(def res (dax/session-execute session ["pwd"]))
(print (res :stdout))
(dax/session-close session)
```

Interactive safety helpers:

- `(dax/request-approval action paths reason)` — prompts the user to approve or deny an action on validated workspace paths.
- `(dax/remove-tree path reason)` — requests approval and removes a validated workspace subtree.

---

## Complete API Summary

| Function | Purpose |
|---|---|
| `dax/alias` | Define a shell alias |
| `dax/set-prompt` | Set a static prompt string |
| `dax/set-prompt-format` | Set a formatted prompt (`{dir}`, `{branch}`, `{status}`, `{symbol}`) |
| `dax/set-continuation-prompt` | Set the continuation prompt (`PS2`) |
| `dax/set-git-branch` | Show or hide the Git branch in the prompt |
| `dax/bind-key` | Bind a Readline key sequence to a named Dax action |
| `dax/set-colorscheme` | Select a color scheme by name |
| `dax/define-theme` | Define or override a theme palette |
| `dax/history-config` | Configure command history limits, storage, and filtering |
| `dax/register-command` | Register a Janet function as an interactive command |
| `dax/unregister-command` | Remove a registered Janet command |
| `dax/register-completion` | Register a Janet completion handler for a command |
| `dax/on` | Register a lifecycle callback |
| `dax/cwd` | Return current working directory |
| `dax/cd` | Change current working directory |
| `dax/getenv` | Read an environment variable |
| `dax/setenv` | Set an environment variable |
| `dax/execute` | Run an `argv` array without shell parsing |
| `dax/session-create` | Create a workspace-confined execution session |
| `dax/session-execute` | Run an `argv` command in a session |
| `dax/session-close` | Close an execution session |
| `dax/request-approval` | Request user approval for workspace paths |
| `dax/remove-tree` | Request approval and remove a workspace subtree |

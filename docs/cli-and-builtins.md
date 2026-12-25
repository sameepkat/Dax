# CLI & Built-in Commands

Dax supports POSIX-style invocation options, named shell options, and a full set of built-in shell commands.

---

## Invocation

```bash
dax [OPTIONS] [SCRIPT [ARGS...]]
dax <SUBCOMMAND> [ARGS...]
```

### Options

| Option | Description |
|---|---|
| `--help` | Show usage information and exit |
| `--version` | Show Dax version (from `VERSION`) and exit |
| `--` | Stop processing startup options |
| `-c COMMAND` | Run one Dax shell command string and exit |
| `-i` | Force interactive mode |
| `-l` | Start as a login shell (Termux extension) |
| `-s` | Read shell commands from standard input |
| `-o OPTION` / `+o OPTION` | Enable or disable a named shell option |
| `--OPTION` / `--no-OPTION` | Enable or disable a named shell option |
| `+-O OPTION` | Enable or disable a `shopt` option at startup |
| `-a/-b/-C/-e/-E/-f/-H/-h/-k/-m/-n/-p/-P/-t/-u/-v/-x` (and `+` forms) | POSIX shell option flags |
| `--janet FILE [ARGS...]` | Run a Janet script with Dax APIs |
| `--janet-restricted DIR FILE [ARGS...]` | Run a Janet script confined to `DIR` (Linux Landlock/seccomp) |

### Named Shell Options

`allexport`, `notify`, `noclobber`, `errexit`, `errtrace`, `functrace`, `pipefail`, `noglob`, `monitor`, `noexec`, `nounset`, `verbose`, `xtrace`, `histexpand`, `history`, `hashall`, `braceexpand`, `keyword`, `nolog`, `physical`, `privileged`, `onecmd`, `ignoreeof`, `emacs`, `vi`, `posix`.

---

## Built-in Commands

### Navigation

| Builtin | Description |
|---|---|
| `cd` | Change working directory (supports `-`, `-L`, `-P`, `CDPATH`, and fires `dax/on :chdir`) |
| `pwd` | Print the current working directory |
| `pushd` | Push a directory onto the directory stack and `cd` into it |
| `popd` | Pop the top directory from the stack and `cd` into it |
| `dirs` | Display the directory stack |

### Environment & Variables

| Builtin | Description |
|---|---|
| `export` | Export variables to child processes |
| `declare` / `typeset` | Declare variables and attributes (functions, readonly, export, etc.) |
| `local` | Declare local variables inside functions |
| `readonly` | Mark variables or functions as read-only |
| `unset` | Remove variables or functions |
| `alias` | Define or list shell aliases |
| `unalias` | Remove shell aliases |

### Output & Testing

| Builtin | Description |
|---|---|
| `echo` | Write arguments to standard output |
| `printf` | Format and print data |
| `test` / `[` | Evaluate conditional expressions |

### Jobs & Processes

| Builtin | Description |
|---|---|
| `jobs` | List active background and stopped jobs |
| `fg` | Bring a job to the foreground |
| `bg` | Resume a stopped job in the background |
| `wait` | Wait for jobs or process IDs to complete |
| `disown` | Detach jobs from the shell's job table |
| `kill` | Send signals to processes or jobs |
| `suspend` | Suspend the shell itself |

### Lookup & Completions

| Builtin | Description |
|---|---|
| `command` | Run a command bypassing shell functions and aliases |
| `type` | Describe how a command name is resolved |
| `builtin` / `whence` / `which` | Inspect or invoke shell builtins and commands |
| `hash` | Manage the command path lookup cache |
| `complete` | Define programmable shell completions |
| `compopt` | Modify completion options |
| `compgen` | Generate possible completion matches |

### Shell Control & Scripting

| Builtin | Description |
|---|---|
| `source` / `.` | Execute a file (shell or `.janet`) in the current shell session |
| `eval` | Evaluate arguments as a shell command |
| `set` / `shopt` | Set/display positional parameters and shell options |
| `read` | Read a line from standard input into variables |
| `mapfile` / `readarray` | Read lines from standard input into an array |
| `let` | Evaluate arithmetic expressions |
| `getopts` | Parse positional option flags |
| `shift` | Shift positional parameters left |
| `return` | Return from a shell function or sourced script |
| `break` / `continue` | Control loop execution |
| `exit` / `logout` | Exit the shell |
| `trap` | Register signal or exit traps |
| `bind` | Inspect or set Readline keybindings |
| `caller` | Print current function call context |
| `autoload` | Mark functions for autoloading |
| `help` | Display help for shell builtins |
| `:` / `true` / `false` | No-op, success (`0`), and failure (`1`) builtins |

### System

| Builtin | Description |
|---|---|
| `umask` | Get or set the file mode creation mask |
| `ulimit` | Get or set process resource limits |
| `times` | Print accumulated user and system times |

For package and TUI subcommands (`dax theme`, `dax addons`, `dax market`, `dax install`, `dax remove`, `dax update`, `dax enable`, `dax disable`, `dax tap`), see [Themes & Marketplace](themes-and-marketplace.md#subcommand-reference).

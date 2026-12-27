# Themes & Marketplace

Dax includes **19 built-in themes**, interactive raw-terminal TUIs, and a decentralized GitHub-based package/addon marketplace inspired by Homebrew taps.

All package subcommands work both from any external shell and **live inside a running Dax session** (changes apply immediately without restarting).

---

## Subcommand Reference

### `dax theme`

Browse, list, or switch Dax's active color scheme.

| Command | Description |
|---|---|
| `dax theme` | Open the interactive theme picker TUI with live preview. |
| `dax theme list` | Print all available built-in and installed theme names. |
| `dax theme <NAME>` | Switch directly to `<NAME>` and persist it in `~/.config/dax/state.janet`. |

**TUI keybindings:**

| Key | Action |
|---|---|
| `j` / `k` or `Down` / `Up` | Move selection |
| `/` | Filter themes by name |
| `Enter` | Apply selected theme and exit |
| `Esc` / `q` / `Ctrl+C` | Cancel and restore previous state |

---

### `dax addons` (alias: `dax plugins`)

Inspect, enable, disable, update, or remove installed addons and plugins.

| Command | Description |
|---|---|
| `dax addons` | Open the interactive addons manager TUI. |
| `dax addons list` | Print installed addons, their status (enabled/disabled), version, and path. |

---

### `dax market` (alias: `dax browse`)

Browse packages published across all configured taps.

| Command | Description |
|---|---|
| `dax market` | Open the interactive marketplace browser TUI. |
| `dax market refresh` | Fetch/pull the latest index from every configured tap before browsing. |

Installed packages are highlighted in **green** (and reverse-video green when selected) with an `[installed]` badge.

**TUI keybindings:**

| Key | Action |
|---|---|
| `j` / `k` or `Down` / `Up` | Move selection |
| `/` | Search by name, description, author, repo, or tag |
| `Tab` | Cycle type filter (`all` → `addon` → `theme`) |
| `Enter` / `i` | Install the selected package (asks `[y/N]` confirmation before running Janet code) |
| `u` | Update the selected installed package |
| `x` | Remove the selected installed package (asks `[y/N]` confirmation) |
| `r` | Refresh all configured taps and reload the list |
| `Esc` / `q` / `Ctrl+C` | Exit the TUI |

---

### `dax install`

Install an addon or theme from GitHub, a monorepo subdirectory, or any Git URL.

```bash
dax install <owner/repo | owner/repo#subdir | git-url> [--ref REF] [-y]
```

| Argument / Flag | Description |
|---|---|
| `owner/repo` | Shorthand for `https://github.com/<owner>/<repo>.git`. |
| `owner/repo#subdir` | Clone a monorepo and install only the relative subdirectory `<subdir>` (must not contain `..`). |
| `git-url` | Any full Git URL (`https://...`, `git@...`, or local path). |
| `--ref REF` | Clone a specific branch or tag instead of the default branch. |
| `-y` | Skip the interactive `[y/N]` confirmation prompt. |

**Examples:**

```bash
dax install sameepkat/dax-registry#addons/git-aliases
dax install sameepkat/dax-registry#addons/zoxide
dax install owner/my-dax-addon --ref v1.0.0 -y
```

On install, Dax records the source specification and optional `ref` in `~/.local/share/dax/packages/<name>/.dax-source` so future `dax update` calls work even for `#subdir` monorepo packages.

---

### `dax remove`

Uninstall an addon or theme, remove its completion links, and clean it out of `~/.config/dax/state.janet`.

```bash
dax remove <name>
```

---

### `dax update`

Update one or all installed packages.

```bash
dax update          # Update all installed packages
dax update <name>   # Update a single package
```

How updates work:

- **Standalone repositories** (installed from `owner/repo` or a Git URL): Dax runs `git -C <pkg_dir> pull --ff-only`.
- **Monorepo subpath packages** (installed from `owner/repo#subdir`): Because only the subdirectory is kept on disk, Dax reads `<pkg_dir>/.dax-source`, backs up the existing folder to `.bak-<name>-<pid>`, re-installs from the saved `spec` and `ref`, and **rolls back to the backup** if cloning fails.
- **Legacy installs** (missing both `.git` and `.dax-source`): Dax prints a clear error asking you to `dax remove <name>` and reinstall once.

---

### `dax enable` / `dax disable`

Enable or disable an already-installed addon without removing it from disk.

```bash
dax enable <name>
dax disable <name>
```

For themes, `dax enable <theme>` activates that theme and `dax disable <theme>` resets to the default `dax` theme.

---

### `dax tap`

Manage GitHub tap repositories (registries). By default, Dax uses **`sameepkat/dax-registry`** (override with the `DAX_DEFAULT_TAP` environment variable).

| Command | Description |
|---|---|
| `dax tap list` | List all configured taps. |
| `dax tap add <owner/repo>` | Clone and register a custom tap repository. |
| `dax tap remove <name>` | Remove a tap from your configuration. |
| `dax tap refresh` | Pull updates for all configured taps. |

---

## Creating a Dax Addon or Theme

Every package directory (whether at the root of its own repo or inside a monorepo subdirectory) uses a `dax-pkg.janet` manifest:

```janet
{:name "git-aliases"
 :type "addon"          # "addon" or "theme"
 :version "0.1.0"
 :author "your-name"
 :description "Common Git aliases (g, gst, gaa, gco, gp, gl, gd, glog)"
 :entry "init.janet"    # defaults to init.janet (addon) or theme.janet (theme)
 :license "MIT"}
```

Alongside `init.janet` (for addons) or `theme.janet` (for themes).

---

## Submitting to the Official Registry (`sameepkat/dax-registry`)

`sameepkat/dax-registry` uses a **hybrid monorepo** layout with one descriptor file per package under `packages/`:

1. **In-tree addon (recommended for small addons & themes):**
   - Place your files in `addons/<name>/dax-pkg.janet` and `addons/<name>/init.janet`.
   - Add `packages/<name>.janet` pointing to `:repo "sameepkat/dax-registry#addons/<name>"`.
2. **External repo (for larger or independently maintained projects):**
   - Host your repo on GitHub with `dax-pkg.janet` at the root.
   - Add `packages/<name>.janet` pointing to `:repo "owner/repo"`.

Example `packages/<name>.janet`:

```janet
{:name "git-aliases"
 :repo "sameepkat/dax-registry#addons/git-aliases"
 :type "addon"
 :author "sameepkat"
 :description "Common Git aliases (g, gst, gaa, gco, gp, gl, gd, glog)"
 :tags ["addon" "git" "aliases"]}
```

Open a PR adding that file — do **not** edit `registry.janet` directly; a GitHub Action regenerates `registry.janet` automatically on merge.

---

## Official Registry Addons

| Addon | Install command | Description |
|---|---|---|
| `git-aliases` | `dax install sameepkat/dax-registry#addons/git-aliases` | Common Git aliases (`g`, `gst`, `gaa`, `gco`, `gp`, `gl`, `gd`, `glog`) |
| `zoxide` | `dax install sameepkat/dax-registry#addons/zoxide` | `z` / `zi` directory jumping with automatic `dax/on :chdir` tracking |
| `docker-aliases` | `dax install sameepkat/dax-registry#addons/docker-aliases` | Oh My Zsh style Docker & Compose aliases (`dco`, `dcup`, `dcupd`, `dcdn`, `dlo`, ...) |
| `nix-aliases` | `dax install sameepkat/dax-registry#addons/nix-aliases` | Nix & NixOS aliases (`nb`, `nd`, `nfu`, `nr`, `ns`, `nrs`, `nrb`, `ngc`, `hms`, ...) |
| `fzf` | `dax install sameepkat/dax-registry#addons/fzf` | Fuzzy file finder (`ff`) and fuzzy `cd` (`fc`) |
| `direnv` | `dax install sameepkat/dax-registry#addons/direnv` | Automatic `direnv` hook using `dax/on :chdir` |
| `starship` | `dax install sameepkat/dax-registry#addons/starship` | Use Starship (`starship.rs`) as your Dax prompt with exit-code, duration, and right-prompt support |

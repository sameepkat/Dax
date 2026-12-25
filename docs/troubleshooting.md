# Troubleshooting & Updates

## Updating Dax

### Arch Linux (AUR)

```bash
yay -Syu dax-shell
# or:
paru -Syu dax-shell
```

### Homebrew (macOS / Linux)

```bash
brew update && brew upgrade dax
```

### Nix / NixOS

```bash
cd ~/nix-config
nix flake update dax
nh os switch ~/nix-config/
```

If `dax --version` still prints an older version after switching, check which binary is first on `PATH`:

```bash
which dax
/run/current-system/sw/bin/dax --version
```

- If `which dax` points to `~/.nix-profile/bin/dax`, you have a Home Manager or `nix profile` copy shadowing the NixOS system package. Run `nh home switch ~/nix-config/` (or remove the duplicate from your Home Manager config), then run `exec dax`.

### Debian / Ubuntu (`.deb`)

Download the latest `dax-shell_<version>_amd64.deb` from [GitHub Releases](https://github.com/sameepkat/Dax/releases) and run:

```bash
sudo apt install ./dax-shell_<version>_amd64.deb
```

---

## Common Issues

### `dax update` says `missing .git and .dax-source`

Addons installed before `v2.3.1` did not record a `.dax-source` metadata file. Reinstall them once:

```bash
dax remove <name>
dax install sameepkat/dax-registry#addons/<name>
```

After that, `dax update` will work cleanly for both standalone repos and `#subdir` monorepo addons.

### `z <dir>` prints `zoxide: no match found`

The `zoxide` addon tracks directories using `dax/on :chdir` (added in `v2.4.0`). Make sure Dax is up to date and you have reinstalled the `zoxide` addon. You can also seed an existing directory manually with `zoxide add ~/Downloads`.

### `compile error: cannot set constant` in `init.janet`

In Janet, `def` creates an immutable constant. If you need to reassign a variable with `set` (for example, updating `current-path` inside a `prepend-path` helper), declare it with `var` instead of `def`.

### `init.janet` changes didn't take effect

If `init.janet` had an error at startup, it aborts before reaching later lines. Fix the error and either reload with:

```bash
source ~/.config/dax/init.janet
```

or open a new terminal session.

### `could not establish filesystem confinement` on Linux

`dax/session-execute` and `--janet-restricted` use Linux **Landlock** and **seccomp**. Some container environments and restricted kernels do not enable Landlock. The interactive shell works normally without it.

### `mkdocs serve` says `Unrecognised theme name: 'material'`

Run `mkdocs` inside the repository's Nix devShell (which bundles `mkdocs` and `mkdocs-material` in the same Python environment):

```bash
nix develop
mkdocs serve
```

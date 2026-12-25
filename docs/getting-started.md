# Getting Started

## Installation

### Arch Linux (AUR)

```bash
yay -S dax-shell
# or
paru -S dax-shell
```

### Homebrew (macOS & Linux)

```bash
brew install sameepkat/tap/dax
```

### Debian / Ubuntu (`.deb`)

Download the latest `dax-shell_<version>_amd64.deb` from [GitHub Releases](https://github.com/sameepkat/Dax/releases) and install it with `apt`:

```bash
sudo apt install ./dax-shell_<version>_amd64.deb
```

### Nix / NixOS

Try Dax immediately without installing:

```bash
nix run github:sameepkat/Dax
```

Install into your user profile:

```bash
nix profile install github:sameepkat/Dax
```

#### NixOS (set as default shell)

Add Dax to your `flake.nix` inputs:

```nix
inputs = {
  nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";
  dax.url = "github:sameepkat/Dax";
};
```

Pass `inputs` to your NixOS configuration (`specialArgs = { inherit inputs; };`), then enable it in `configuration.nix`:

```nix
{ pkgs, inputs, ... }:
let
  daxPkg = inputs.dax.packages.${pkgs.stdenv.hostPlatform.system}.default;
in
{
  environment.systemPackages = [ daxPkg ];
  environment.shells = [ daxPkg ];

  users.users.<your-username>.shell = daxPkg;
}
```

Rebuild with `sudo nixos-rebuild switch --flake .#<host>` (or `nh os switch`). Because `flake.nix` sets `passthru.shellPath = "/bin/dax"`, NixOS registers it in `/etc/shells` automatically.

### Build from Source

Dependencies: a C++17 compiler (`g++` or `clang++`), `make` (`gmake` on macOS), and `ncurses` development headers.

```bash
git clone https://github.com/sameepkat/Dax.git
cd Dax
make -j$(nproc)
sudo make PREFIX=/usr/local install
```

This installs:

- `/usr/local/bin/dax`
- `/usr/local/share/man/man1/dax.1`
- `/usr/local/share/dax/completions/*.janet`

Verify the installation:

```bash
dax --version
man dax
```

## Setting Dax as Your Default Shell

On non-NixOS systems:

```bash
which dax | sudo tee -a /etc/shells
chsh -s "$(which dax)"
```

*(For Homebrew, use `echo "$(brew --prefix)/bin/dax" | sudo tee -a /etc/shells` and `chsh -s "$(brew --prefix)/bin/dax"`.)*

Log out and back in (or open a new terminal session) for the change to take effect.

## First Config File

Dax automatically loads `$XDG_CONFIG_HOME/dax/init.janet` (defaulting to `~/.config/dax/init.janet`) on every interactive startup.

Create a minimal starter config:

```bash
mkdir -p ~/.config/dax
cat > ~/.config/dax/init.janet <<'JANET'
(dax/alias "ll" "ls -lah")
(dax/alias "gs" "git status -sb")
(dax/set-colorscheme "dracula")
(dax/set-prompt-format "{dir} {branch} {symbol} ")
JANET
```

See [Janet Configuration](janet-config.md) for the complete reference, and [Troubleshooting & Updates](troubleshooting.md) for platform update commands.

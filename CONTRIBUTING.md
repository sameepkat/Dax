# Contributing to Dax

Thank you for contributing to Dax! Every bug report, documentation improvement, completion script, theme, and pull request helps make Dax better.

## Getting Started

### Prerequisites

- C++17 compiler (`g++` or `clang++`)
- GNU `make` (`gmake` on macOS)
- `ncurses` development headers (`libncurses-dev` on Debian/Ubuntu)
- Python 3 (for interactive PTY tests)
- Optional: Nix (`nix develop`) to get the full development shell, including `mkdocs` and `mkdocs-material`

### Build & Test

```bash
git clone https://github.com/sameepkat/Dax.git
cd Dax
make -j$(nproc)
make test
```

If you are editing documentation, preview it locally with:

```bash
nix develop
mkdocs serve
```

## Ways to Contribute

- **Bug fixes & features** — Core shell code lives under `src/` (`app/`, `builtins/`, `execution/`, `interactive/`, `janet/`, `packages/`, `shell/`, `support/`, `syntax/`).
- **Completions** — Add or improve Janet completion scripts in `completions/<command>.janet`.
- **Themes** — Built-in themes live in `src/packages/builtin_themes.cpp`. Community themes can be hosted in their own GitHub repo with a `dax-pkg.janet` manifest and listed in `sameepkat/dax-registry`.
- **Documentation** — Edit Markdown files in `docs/` (built with MkDocs Material and published to [dax.nascentlab.dev](https://dax.nascentlab.dev/)).
- **Tests** — Unit tests live in `tests/unit/`, shell tests in `tests/shell/`, and interactive PTY tests in `tests/interactive/`.

## Pull Request Workflow

1. Fork the repository and create a branch from `master`:
   ```bash
   git checkout -b feat/your-change
   ```
2. Keep changes focused and minimal. Preserve existing style and comments unrelated to your change.
3. Follow C++17 conventions with `-Wall -Wextra` clean builds. Prefer shared helpers (such as `src/support/ansi.hpp`) over duplicated constants.
4. Run `make test` locally before opening a PR.
5. Update `docs/` and/or `man/dax.1` if your change affects user-facing behavior, flags, or Janet APIs.
6. Open a pull request against `master` describing what changed and how you tested it.

## Commit Messages

Write short, imperative commit subjects (e.g., `Expand ~/ to $HOME/ in cd/pushd directory completion`).

## License

By contributing, you agree that your contributions will be licensed under the same terms as the project (see [LICENSE](LICENSE)).

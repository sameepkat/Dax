# Themes & Marketplace

Dax includes **19 built-in themes**, interactive raw-terminal TUIs, and a decentralized GitHub-based package/addon marketplace (inspired by Homebrew taps).

## Interactive TUIs

Run these from any shell or **live inside Dax** (changes apply immediately without restarting):

```bash
dax theme           # Browse and switch themes with live preview
dax theme dracula   # Switch directly to a theme
dax theme list      # List available themes

dax addons          # Manage installed addons/plugins (alias: dax plugins)
dax market          # Browse marketplace items (alias: dax browse)
dax market refresh  # Refresh all configured taps
```

## Installing & Managing Packages

```bash
dax install owner/repo             # Install from GitHub
dax install owner/repo --ref v1.0  # Install a specific branch/tag
dax remove <name>                  # Remove an installed package
dax update [name]                  # Update one or all packages
dax enable <name>                  # Enable a package
dax disable <name>                 # Disable a package
```

## Taps (Custom Registries)

By default, Dax uses `sameepkat/dax-registry` (override with `DAX_DEFAULT_TAP`). You can add your own GitHub tap repositories:

```bash
dax tap list
dax tap add owner/my-dax-tap
dax tap remove my-dax-tap
dax tap refresh
```

## Creating a Dax Addon or Theme

Host your addon or theme in a GitHub repo with a `dax-pkg.janet` manifest:

```janet
{:name "git-helpers"
 :type "addon"          # "addon" or "theme"
 :version "0.1.0"
 :author "your-name"
 :description "Extra git completions and shortcuts"
 :entry "init.janet"    # defaults to init.janet (addon) or theme.janet (theme)
 :license "MIT"}
```

Alongside `init.janet` (for addons) or `theme.janet` (for themes).

## Listing in a Registry (`registry.janet`)

A tap repository simply contains a `registry.janet` file:

```janet
@[
  {:name "git-helpers"
   :repo "owner/dax-git-helpers"
   :type "addon"
   :author "owner"
   :description "Extra git completions and shortcuts"
   :tags ["addon" "git"]}
]
```

Open a PR adding your entry to `sameepkat/dax-registry` to list it in the default marketplace.

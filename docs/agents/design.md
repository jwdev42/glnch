# Design document for glnch
	
## Application

`glnch` is a GTK based application launcher, it looks for XDG compliant `.desktop` files, parses them and builds a list of applications that can be launched.

## Features

- Designed for Wayland Compositors.
- Fancy grid view that contains all apps.
- Filter them by category, an intersection of categories, a union of categories.
- A fuzzy search prompt will help you find applications.
- See if an app is user-only or global.
- See if an app comes from flatpak or is installed natively.

## Paths for desktop files

### Global discovery

Use the directories from env var `$XDG_DATA_DIRS`, precedence left to right. Show an error if the var is empty or misconfigured.

### Local discovery

Try `$XDG_DATA_HOME/applications/`, fallback to `~/.local/share/applications/` if `$XDG_DATA_HOME` is not set.
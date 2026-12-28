# Design document for glnch
	
## Application

`glnch` is a GTK based application launcher, it looks for XDG compliant `.desktop` files, parses them and builds a list of applications that can be launched.

## Features

- Designed for Wayland Compositors.
- Fancy grid view that contains all apps.
- Filter them by menu, an intersection of menus, a union of menus. A menu includes its submenus.
- A fuzzy search prompt will help you find applications.
- See if an app is user-only or global.
- See if an app comes from flatpak or is installed natively.

## Paths for desktop files

### Global discovery

Use the directories from env var `$XDG_DATA_DIRS`, precedence left to right. If the var is unset or empty, use `/usr/local/share:/usr/share` as the XDG Base Directory Specification demands. Show an error if it contains relative paths, or if none of its directories contains applications.

### Local discovery

Try `$XDG_DATA_HOME/applications/`, fallback to `~/.local/share/applications/` if `$XDG_DATA_HOME` is not set.

## Menus

- The sidebar shows the XDG menus as an indented tree.
- With a main menu file, applications that it does not place in any menu are hidden, also under "All" and in the search.
- Without one, there is a *virtual* menu with one submenu per main category, and "All" shows every application.
- The command line option `--simple` ignores all menu files, including drop-ins, and shows the plain virtual menu.

## Languages

English (the language of the source code) and German.

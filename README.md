<!--
glnch - GTK based application launcher
SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
SPDX-License-Identifier: GPL-3.0-or-later
-->

# glnch

A GTK based application launcher for Wayland compositors. It shows all installed
applications in a grid, with fuzzy search, category filters, and badges that tell
user from global and Flatpak from native installations.

## Building

Requires gcc, GNU make, pkg-config, glib >= 2.88, gtk >= 4.22 and
gtk4-layer-shell >= 1.3.0. The tests also need cmocka.

| Command | Result |
| --- | --- |
| `make` | optimised binary, `build/release/glnch` |
| `make debug` | binary for gdb, `build/debug/glnch` |
| `make test` | runs the tests with AddressSanitizer and UndefinedBehaviorSanitizer |
| `make install` | installs to `$(DESTDIR)$(PREFIX)/bin`, `PREFIX` defaults to `/usr/local` |
| `make clean` | removes `build` |

The normal binary grabs the keyboard while it is open. The debug binary does not,
so that you can click on the terminal and type into gdb while glnch is stopped at a
breakpoint.

## Usage

Example key binding for sway:

    bindsym $mod+d exec glnch

| Key | Action |
| --- | --- |
| any text | search and select the best match; every word has to match |
| click on an application | select it |
| double click, or Enter | launch the selected application |
| Down | move from the search field into the grid |
| arrow keys | move within the grid |
| Tab | move between search, categories and grid |
| click, Space or Enter on a category | show only this category |
| the same with Shift | add the category to the selection, or remove it |
| Escape | close |

The category "All" shows all applications and is selected at the start. It cannot be
combined with others.

If several categories are selected, "Any" shows the applications in at least one of
them, "Every" only those in each of them.

Applications start in the home directory, unless their desktop file names another one.

| Option | Meaning |
| --- | --- |
| `--logfile=FILE` | append log messages to `FILE` instead of writing to stderr |
| `--grid-columns=N` | columns of the grid, 1 to 32, default 4 |
| `--grid-rows=N` | rows visible without scrolling, 1 to 32, default 4 |
| `--loglevel=LEVEL` | `error`, `critical`, `warning`, `message` (default), `info` or `debug` |

## Appearance

All sizes are relative to the font size of the desktop. To change the proportions of
the tiles, override these variables in `~/.config/gtk-4.0/gtk.css`:

    .launcher {
        --tile-icon-size: 4em;
        --tile-name-gap: 0.5em;    /* between icon and name */
        --tile-name-height: 1em;
        --tile-tag-gap: 0.5em;     /* between name and tags */
        --tile-tag-height: 1em;
        --tile-width: 14em;        /* default: twice the height of all lines */
    }

The lines have the classes `icon-line`, `name-line` and `tag-line` for any other CSS.
The margin around each tile has the class `grid-margin`:

    .launcher .grid-margin { margin: 0.1em; }

Each tag has its own class for its colors: `tag-global`, `tag-user`, `tag-native` and
`tag-flatpak`. The class `badge` applies to all of them. For example:

    .launcher .tag-flatpak {
        color: white;
        background-color: #7b3fa8;
    }

To try out changes live, use the CSS tab of the GTK inspector:

    GTK_DEBUG=interactive build/debug/glnch

The window size is determined at startup, so restart glnch after changing the tile size.
It is limited by the smallest screen; a grid that does not fit scrolls.

## Environment

- `XDG_DATA_HOME`: local applications, `~/.local/share` if unset. They take
  precedence over all others.
- `XDG_DATA_DIRS`: all other applications, precedence from left to right. glnch
  shows an error if it is empty or misconfigured.
- `XDG_CURRENT_DESKTOP`: decides about applications meant for certain desktops only.
- `TERMINAL`: runs terminal applications as `$TERMINAL -e command`. If unset, GLib
  looks for a terminal it knows.

If an application is missing, `glnch --loglevel=debug` tells why.

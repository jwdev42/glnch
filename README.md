<!--
glnch - GTK based application launcher
SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
SPDX-License-Identifier: GPL-3.0-or-later
-->

# glnch

A GTK based application launcher for Wayland compositors. It shows all installed
applications in a grid, with fuzzy search, the menus of the desktop as filters, and
badges that tell user from global and Flatpak from native installations.

## Building

Requires gcc, GNU make, pkg-config, glib >= 2.88, gtk >= 4.22,
gtk4-layer-shell >= 1.3.0, libxml2 >= 2.15 and gettext >= 0.23. The tests also need
cmocka.

| Command | Result |
| --- | --- |
| `make` | optimised binary, `build/release/glnch` |
| `make debug` | binary for gdb, `build/debug/glnch` |
| `make test` | runs the tests with AddressSanitizer and UndefinedBehaviorSanitizer; faster in parallel with `make -j8 test` |
| `make install` | installs to `$(DESTDIR)$(PREFIX)`, `PREFIX` defaults to `/usr/local` |
| `make update-po` | collects the translatable strings and adds new ones to all translations |
| `make clean` | removes `build` |

The normal binary grabs the keyboard while it is open. The debug binary does not,
so that you can click on the terminal and type into gdb while glnch is stopped at a
breakpoint.

The normal binary looks for its translations below `PREFIX`, so it speaks only English
until it is installed, and has to be built and installed with the same `PREFIX`. The
debug binary uses those in `build/locale`.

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
| Tab | move between search, menus and grid |
| click, Space or Enter on a menu | show only this menu, including its submenus |
| the same with Shift | add the menu to the selection, or remove it |
| Escape | close |

"All" shows all applications and is selected at the start. It cannot be
combined with others.

If several menus are selected, "Any" shows the applications in at least one of
them, "Every" only those in each of them.

Applications start in the home directory, unless their desktop file names another one.

| Option | Meaning |
| --- | --- |
| `--logfile=FILE` | append log messages to `FILE` instead of writing to stderr |
| `--grid-columns=N` | columns of the grid, 1 to 32, default 4 |
| `--grid-rows=N` | rows visible without scrolling, 1 to 32, default 4 |
| `--simple` | ignore XDG menus, just scan desktop files, see [Menus](#menus) |
| `--loglevel=LEVEL` | `error`, `critical`, `warning`, `message` (default), `info` or `debug` |

## Menus

glnch follows the XDG Desktop Menu Specification. It uses the first file named
`${XDG_MENU_PREFIX}applications.menu` in `$XDG_CONFIG_HOME/menus` and then in the
`menus` directory of each entry in `$XDG_CONFIG_DIRS`. Such a file decides which
applications exist: those that it does not place in any menu are not shown at all, not
even under "All" or in the search.

Without such a file, there is one menu for each main category, and "All" shows every
application.

In both cases, the files in the `applications-merged` directories next to these places
are added. For example, `~/.config/menus/applications-merged/mine.menu`:

    <Menu>
        <Name>Applications</Name>
        <Menu>
            <Name>Favorites</Name>
            <Include>
                <Filename>firefox.desktop</Filename>
                <Category>Office</Category>
            </Include>
        </Menu>
    </Menu>

With `--simple`, glnch reads none of these files. "All" shows every application, and
there is one menu for each main category.

`<KDELegacyDirs>`, separators and inlined submenus are ignored.

## Languages

glnch is available in English and German, and follows `LANGUAGE`, `LC_ALL`,
`LC_MESSAGES` and `LANG`. Names of applications and menus come from their own files, or
else from the gettext catalogue that the file names. For common menu names there is also
a translation in glnch.

To add a language, append it to `po/LINGUAS`, create its file with
`msginit -i po/glnch.pot -o po/LANGUAGE.po -l LANGUAGE`, and translate it.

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

The sidebar has the class `menus`, the list in it `menu-list`. The indentation of
submenus is the width of `menu-level`, once for each level:

    .launcher .menu-level { min-width: 0.8em; }

To try out changes live, use the CSS tab of the GTK inspector:

    GTK_DEBUG=interactive build/debug/glnch

The window size is determined at startup, so restart glnch after changing the tile size.
It is limited by the smallest screen; a grid that does not fit scrolls.

## Environment

- `XDG_DATA_HOME`: local applications, `~/.local/share` if unset. They take
  precedence over all others.
- `XDG_DATA_DIRS`: all other applications, precedence from left to right,
  `/usr/local/share:/usr/share` if unset or empty. glnch shows an error if it contains
  relative paths, or if none of the directories contains applications.
- `XDG_CONFIG_HOME`, `XDG_CONFIG_DIRS`: where to look for menus, `~/.config` and
  `/etc/xdg` if unset.
- `XDG_MENU_PREFIX`: selects the menu of a desktop, for example `gnome-`.
- `XDG_CURRENT_DESKTOP`: decides about applications meant for certain desktops only.
- `TERMINAL`: runs terminal applications as `$TERMINAL -e command`. If unset, GLib
  looks for a terminal it knows.

If an application is missing, `glnch --loglevel=debug` tells why.

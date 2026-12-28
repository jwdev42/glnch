# Implementation document for glnch

## Toolset

- C standard for this project is `gnu11`, compiler target is `gcc`.
- Dependency requirements:
	+ glib >= 2.88
	+ gtk >= 4.22
	+ gtk4-layer-shell >= 1.3.0
	+ libxml2 >= 2.15
	+ gettext >= 0.23
- The build system is `GNU make`.
- The test framework is `cmocka`.

## Filesystem

- The makefile resides in the project's root directory.
- `src` contains source code.
- `test` contains test code, must follow structure of `src`. Example: `test/foo` must run tests for code in `src/foo`.
- Model code: `src/model`.
- View code: `src/view`.
- ViewModel code: `src/view_model`.
- Common code: `src/common`. Common is for code shared by multiple other models. Common code must not depend on code in other modules.
- Submodules are encouraged. Examples: `model/parse_desktop` for a desktop file parser, `common/hashmap` for a hashmap data type.

## Architecture

- Wayland only, no X11 support.
- Native glib app, if glib provides some functionality that's useful, use it. Use glib as much as possible to make things simpler, do not implement stuff yourself that is already in glib.
- MVVM approach:
	+ Model code processes data and the business logic, it knows nothing about the UI and never has GTK dependencies (glib dependencies are fine and encouraged).
	+ View is what the user sees and interacts with, meaning windows, buttons and lists. It contains as little logic as possible.
	+ ViewModel is the middle layer. It presents the model's data in the form the view needs and offers commands the view can trigger. It has no reference to any particular widget.
- Use `libxml2` to parse XML files like XDG menus.

## User interface

- The gui window always starts floating and on top (using gtk4-layer-shell).
- Escape closes the app.
- Keyboard navigation must be possible.
- The fuzzy search starts as soon as one starts typing in the application grid window.
- UTF-8 aware, app must work with UTF-8 locales, must render utf8 text correctly.
- The main window and the grid UI must scale depending on the font size.
- Every application icon in the app selection grid view should be sized to 4 em, then 0.5 em space followed by 1 em text line. Below that, another 0.5 em space and a 1 em line with the tags (user/global, flatpak/native). Making the inner height 7 em.
- Icon, text and tags are separate lines with their own CSS classes. Their sizes and the margins between them are configurable with CSS variables.
- Each tag has its own background and font color, set through its own CSS class (`tag-global`, `tag-user`, `tag-native`, `tag-flatpak`).
- Every grid element has a margin of 0.1 em (CSS class `grid-margin`), so that neighbours do not touch.
- Every row has 4 application columns by default, and 4 rows are visible. The command line options `--grid-columns` and `--grid-rows` change that (1 to 32).
- Every column should have a width of 2x the height.

## App discovery and performance

- The gui window starts up, app discovery runs in a separate thread in the background.
- No cache, every invocation newly reads all files, parses them, then presents available apps.
- Optimize the desktop file discovery for ssd storage, no need to use old I/O that assumes HDDs.
- Use the fastest approach reasonable for parsing the .desktop files, but don't compromise safety.

## Handling Menus

- The XDG Desktop Menu Specification does not define what happens if no menu file was discovered. Therefore just read all desktop files and the predefined categories, then show them in the launcher.
- If a menu exists, use it. A local override in `$XDG_CONFIG_HOME/menus/${XDG_MENU_PREFIX}applications.menu` takes precedence over `$XDG_CONFIG_DIRS/menus/${XDG_MENU_PREFIX}applications.menu`. If ${XDG_MENU_PREFIX} is empty, the menu file will just be `applications.menu`.
- Always extend the menu with local or global drop-in files in `applications-merged` directories. Add the extensions to the *virtual* menu too in case no main menu file exists.

## Internationalization

- Provide multi-language support for all strings.
- Where the XDG specification provides dynamic localization, use it.
- Use GNU gettext, used through GLib's wrappers otherwise.
- Provide a gettext-fallback for dynamic XDG strings as they may or may not have localized strings.

## Compliance

The app must comply to the following standards:

- [XDG Base Directory Specification](https://specifications.freedesktop.org/basedir/latest)
- [XDG Desktop Entry Specification](https://specifications.freedesktop.org/desktop-entry/latest-single/)
- [XDG Desktop Menu Specification](https://specifications.freedesktop.org/menu/latest-single/)
- [XDG Icon Theme Specification](https://specifications.freedesktop.org/icon-theme/latest/)

## Logging

- Use glib's structured logging
- log to stderr by default.
- provide command line options `--logfile` and `--loglevel`.
- Default loglevel is `message`.

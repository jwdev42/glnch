# Implementation document for glnch

## Toolset

- C standard for this project is `gnu11`, compiler target is `gcc`.
- Dependency requirements:
	+ glib >= 2.88
	+ gtk >= 4.22
	+ gtk4-layer-shell >= 1.3.0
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

## User interface

- The gui window always starts floating and on top (using gtk4-layer-shell).
- Escape closes the app.
- Keyboard navigation must be possible.
- The fuzzy search starts as soon as one starts typing in the application grid window.
- UTF-8 aware, app must work with UTF-8 locales, must render utf8 text correctly.

## App discovery and performance

- The gui window starts up, app discovery runs in a separate thread in the background.
- No cache, every invocation reads the `.desktop` file directories, parses each file, then presents available apps.
- Optimize the desktop file discovery for ssd storage, no need to use old I/O that assumes HDDs.
- Use the fastest approach reasonable for parsing the .desktop files, but don't compromise safety.

## Logging

- Use glib's structured logging
- log to stderr by default.
- provide command line options `--logfile` and `--loglevel`.
- Default loglevel is `message`.

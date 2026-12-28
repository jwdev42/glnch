# Agent rules for glnch

- `rules.md` is read-only for agents. An agent will never modify or delete it.
- This is a C project, agents will not write any other language.
	+ Exceptions are build system stuff and test setup code.

## Initialization

Every agent must check the locale for all used development tools on every run. Localization settings can change from run to run. Agents that read compiler messages and messages from other development tools or debuggers must find out in advance which language to expect and adapt dynamically.

## Metadata

Start each file with a small SPDX comment that contains the project's name, author and license.

## C programming

- Do not create god structs.
- Use K&R style comments.
- Make global variables and functions descriptive and unambiguous.
- Keep local variables concise and idiomatic (e.g., `i` for a loop index, `p` for a pointer).
- Avoid misleading abbreviations and names that differ by only a character or two.
- Adopt standard idioms for loops, conditionals, and standard library conventions rather than inventing idiosyncratic constructs.
- Use comments to document design rationale, non-obvious algorithms, complex invariants, and subtle side effects.
- Let data structures drive the architecture.
- Hide implementation details behind clean interfaces. Expose only what callers must know and hide state behind well-defined abstractions. Enforce this using the opaque pointer pattern (PIMPL) by declaring `typedef struct Object Object;` in headers and defining internals only in `.c` files.
- Allocate and free resources (memory, file handles, sockets) symmetrically within the same module or layer of abstraction. Explicitly define resource ownership to prevent leaks and double-free errors. Standardize the `goto cleanup;` idiom in complex functions to provide a single, safe exit point for resource deallocation.
- Check return values, validate inputs at interfaces, and propagate errors with adequate context. Never ignore a failure, and ensure partial failures leave the program in a consistent, recoverable state. Establish a strict project-wide convention for error propagation, such as returning standardized `enum` status codes or `-1`/`NULL` combined with thread-safe `errno`.
- Fix the root cause, not just the symptom.
- Probe boundary conditions relentlessly.
- Automate tests and run them continuously. Eradicate Undefined Behavior (UB) by mandating compilation with strict warnings (`-Wall -Wextra -Wpedantic`) and enforcing the use of AddressSanitizer (ASan) and UndefinedBehaviorSanitizer (UBSan) during these tests.
- Prefer algorithmic gains to micro-optimizations.
- Expect inputs to be malformed, truncated, or maliciously structured. Never assume input conforms to specifications, avoid unbounded buffer operations, and verify that the program fails predictably rather than crashing. Explicitly ban `strcpy`, `strcat`, `gets`, and `sprintf` in favor of `snprintf`, `strncat`, or length-tracked buffer structures.
- Enforce `const` correctness relentlessly. Apply `const` to any pointer parameter where the function does not modify the underlying data to let the compiler catch accidental mutations.
- Use exact-width integer types. Ban raw `int`, `long`, and `short` for data representation in favor of `<stdint.h>` types (e.g., `uint32_t`, `int64_t`) and use `<stddef.h>` (`size_t`) for indices and memory sizes.
- Restrain the preprocessor. Prefer `static inline` functions and `enum` values over `#define` macros to maintain type safety, avoid global namespace pollution, and prevent multiple-evaluation bugs.
- Ensure safe memory allocation. Always write `malloc(sizeof(*ptr))` instead of `malloc(sizeof(Type))` so the allocation size automatically tracks the pointer's type during refactoring.
- Maintain strict header hygiene. Every header must contain include guards (or `#pragma once`), include its own dependencies to compile in isolation, and never contain executable logic or non-`static` variable definitions.
# Progress notes

Facts for later sessions that the code does not show.

- At the start of the 0.9.0 round, `cmake --build build` and `ctest --test-dir build -j8` give 141 passing tests on Windows in about 17 seconds.
- The task runner runs `Check:` commands with `cmd.exe` on Windows. Quote nothing with single quotes. `ctest -R name --no-tests=error` fails when the named test is not registered yet, which is why the checks use it.
- The test `version` compares the binary's version with `VERSION`; it passes after any bump.
- `README.md` documents the old `-t`, `-p`, `-c`, `-r` flags; the command line task and the final documentation task fix it.

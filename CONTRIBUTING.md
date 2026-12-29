# Contributing

Bug reports, questions and small fixes are welcome. For anything larger, open an issue
before writing code: the project follows a [roadmap](docs/PLAN.md), and features that are
not on it are usually declined.

## Parts with extra rules

**Not open to pull requests.** These two parts are not implemented yet:

- the matching logic in `src/engine`. Most of its placeholder bodies throw `NotImplemented`
  on purpose, and most tests labeled `engine` are expected to fail until it is implemented.
- the fill logic in `src/replay`, which is not started.

**Open an issue before changing behavior.** This applies to:

- the book sync in `src/feed/book_sync`
- the verifier in `src/feed/verifier`

Both are implemented. The tests labeled `feedspec` specify them and must pass.

Reports of mistakes in any of this code, its tests or its interfaces are welcome as issues.

## Before opening a pull request

Build with warnings as errors and run the tests that must pass:

```sh
cmake -S . -B build -DFAUXCHANGE_WERROR=ON
cmake --build build --parallel
ctest --test-dir build -LE engine --output-on-failure
```

For a change to the mock exchange server, also run the Python tests described in the
[README](README.md#planned-a-local-mock-exchange).

- Format C++ with `clang-format -i` on the files you changed.
- Add a test for the behavior you change.
- Follow the architecture rules in [DESIGN.md](docs/DESIGN.md).
- Check exchange behavior against the exchange's current official documentation and link the
  page. Mark anything you could not confirm `UNVERIFIED`.
- Tests must never connect to a real exchange.
- Never commit real API keys, and do not add recorded market data without asking first.

Coding agents also follow [CLAUDE.md](CLAUDE.md).

Contributions are accepted under the project's [MIT license](LICENSE).

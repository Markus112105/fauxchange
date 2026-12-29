# Contributing

Bug reports, questions and small fixes are welcome. For anything larger, open an issue
before writing code: the project follows a [roadmap](docs/PLAN.md), and features that are
not on it are usually declined.

## Code that is not open to contributions

The project owner writes these parts personally. Please do not send pull requests that
implement or rewrite them:

- the matching logic in `src/engine`
- the fill logic in `src/replay`
- the book sync in `src/feed/book_sync`
- the verifier in `src/feed/verifier`

Their placeholder bodies throw `NotImplemented` on purpose, and the tests labeled `engine`
and `feedspec` that specify them are expected to fail until they are written. Reports of
mistakes in those tests or interfaces are welcome as issues.

## Before opening a pull request

Build with warnings as errors and run the tests that must pass:

```sh
cmake -S . -B build -DFAUXCHANGE_WERROR=ON
cmake --build build --parallel
ctest --test-dir build -LE "engine|feedspec" --output-on-failure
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

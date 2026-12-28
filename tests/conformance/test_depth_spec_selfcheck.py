"""Checks of the expected values themselves. No test in this file needs a server.

The black-box tests take their expected levels from `depth_spec.py`, which is the procedure
of `tickets/0001-depth/design.md`, section 6.4, written in Python. Section 6.5 of the spec
says how that is to be trusted: "Check it against every row below, in a test of its own that
needs no server." These are those tests. They also check that the spec agrees with itself
(`design.md` with `openapi.yaml`, and the properties of section 6.6), because the spec says a
disagreement is a defect to report and not something a tester resolves.

None of these tests shows anything about the server. Each names the criteria whose expected
values it stands behind.
"""

from __future__ import annotations

import re
from pathlib import Path

import depth_spec_tables as tables
from depth_spec import (
    ERROR_CASES,
    SEEDED_BOOKS,
    SYMBOLS,
    expected_book,
    expected_books,
    seeded_book,
)

SPEC_DIR = Path(__file__).resolve().parents[2] / "tickets" / "0001-depth"

# "Which levels are written out" (design 6.5, first paragraph).
WRITTEN_OUT = {
    ("A", "BTCUSDT", "bids"): [*range(10), 99, 100, 4999, 5000, 7499, 7500, 7699],
    ("A", "BTCUSDT", "asks"): [*range(10), 99, 100, 4999, 5000, 7499, 7500, 7599],
    ("A", "ETHUSDT", "bids"): [*range(40)],
    ("A", "ETHUSDT", "asks"): [*range(25)],
    ("B", "BTCUSDT", "bids"): [*range(5), 7499, 7500, 7699],
    ("B", "BTCUSDT", "asks"): [*range(5), 7499, 7500, 7599],
    ("B", "ETHUSDT", "bids"): [*range(3), 39],
    ("B", "ETHUSDT", "asks"): [*range(3), 24],
}


def _tables_of_design_6_5() -> tuple[list[tuple], dict[tuple, list[tuple]]]:
    """Read the tables of section 6.5 from `design.md`, in the layout of `depth_spec_tables`."""
    design = (SPEC_DIR / "design.md").read_text(encoding="utf-8")
    section = design[
        design.index("### 6.5 Written-out levels") : design.index(
            "### 6.6 Properties of every seeded book"
        )
    ]

    per_symbol: list[tuple] = []
    levels: dict[tuple, list[tuple]] = {}
    heading = None
    side = None
    in_per_symbol = False
    for line in section.splitlines():
        if line.startswith("#### 6.5.1"):
            in_per_symbol, heading = True, None
            continue
        found = re.match(r"#### 6\.5\.\d Input ([AB]), ([A-Z]+)", line)
        if found:
            in_per_symbol, heading, side = False, (found.group(1), found.group(2)), None
            continue
        if heading and re.match(r"Bids\b", line):
            side = "bids"
            continue
        if heading and re.match(r"Asks\b", line):
            side = "asks"
            continue
        if not line.startswith("|"):
            continue
        cells = [cell.strip() for cell in line.strip().strip("|").split("|")]
        if in_per_symbol:
            found = re.fullmatch(r"([AB]) \(seed (\d+)\)", cells[0])
            if found:
                per_symbol.append(
                    (found.group(1), int(found.group(2)), cells[1], *map(int, cells[2:]))
                )
        elif heading and side:
            found = re.fullmatch(r"(\d+)( \(last\))?", cells[0])
            if found:
                levels.setdefault((*heading, side), []).append(
                    (
                        int(found.group(1)),
                        int(cells[1]),
                        int(cells[2]),
                        int(cells[3]),
                        cells[4].strip("`"),
                        cells[5].strip("`"),
                        bool(found.group(2)),
                    )
                )
    return per_symbol, levels


def test_ac29_spec_tables_in_this_directory_are_the_tables_of_design_6_5():
    """AC-29 (expected values, no server): `depth_spec_tables.py` is section 6.5, row for row.

    The expected values of the black-box tests come from the spec. This reads the spec's
    tables again and compares them with the copy the tests use: 4 per-symbol rows and 123
    level rows.
    """
    per_symbol, levels = _tables_of_design_6_5()

    assert len(per_symbol) == 4
    assert sum(len(rows) for rows in levels.values()) == 123
    assert tuple(per_symbol) == tables.PER_SYMBOL
    assert {key: tuple(rows) for key, rows in levels.items()} == tables.LEVELS


def test_ac29_spec_tables_hold_the_levels_design_6_5_says_are_written_out():
    """AC-29 (expected values, no server): the rows are the ones section 6.5 announces.

    "Under A: for BTCUSDT, levels 0 to 9, 99, 100, 4999, 5000, 7499, 7500 and the last one of
    each side; for ETHUSDT, the whole book. Under B: for BTCUSDT, levels 0 to 4, 7499, 7500
    and the last one of each side; for ETHUSDT, levels 0 to 2 and the last one of each side."
    """
    assert {key: [row[0] for row in rows] for key, rows in tables.LEVELS.items()} == WRITTEN_OUT

    for key, rows in tables.LEVELS.items():
        marked_last = [row[0] for row in rows if row[6]]
        assert marked_last == [WRITTEN_OUT[key][-1]], f"{key}: the row marked (last)"


def test_ac29_spec_procedure_gives_the_per_symbol_values_of_design_6_5_1():
    """AC-29 (expected values, no server): the procedure of 6.4 against every row of 6.5.1.

    `T`, `Z`, `c`, `PB`, `G`, `PA`, `NB` and `NA` for both symbols under seeds 42 and 271828.
    """
    for input_name, seed, symbol, i, t, z, c, pb, g, pa, nb, na in tables.PER_SYMBOL:
        assert SEEDED_BOOKS[input_name]["seed"] == seed
        entry = SYMBOLS[i]
        assert entry["symbol"] == symbol

        book = seeded_book(seed, i, entry["tick_size"], entry["step_size"])

        assert (book.tick_raw, book.step_raw) == (t, z), f"{input_name} {symbol}: T, Z"
        assert (book.c, book.pb, book.g, book.pa) == (c, pb, g, pa), f"{input_name} {symbol}"
        assert (len(book.bids), len(book.asks)) == (nb, na), f"{input_name} {symbol}: NB, NA"


def test_ac29_spec_procedure_gives_every_written_out_level_of_design_6_5():
    """AC-29 (expected values, no server): the procedure of 6.4 against every row of 6.5.2 to 6.5.5.

    For each of the 123 rows: `v` or `w`, `price_ticks`, `quantity_steps`, and the two strings
    as a response carries them. This is the check section 6.5 asks for before the procedure
    is used to produce the expected lists of AC-10 to AC-12, AC-23, AC-41 and AC-43.
    """
    checked = 0
    for (input_name, symbol, side), rows in tables.LEVELS.items():
        levels = getattr(expected_book(input_name, symbol), side)
        for k, draw, price_ticks, quantity_steps, price, quantity, last in rows:
            level = levels[k]
            where = f"input {input_name}, {symbol}, {side}, k={k}"
            assert level.k == k, where
            assert level.draw == draw, where
            assert level.price_ticks == price_ticks, where
            assert level.quantity_steps == quantity_steps, where
            assert level.price == price, where
            assert level.quantity == quantity, where
            if last:
                assert k == len(levels) - 1, f"{where}: marked (last)"
            checked += 1
    assert checked == 123


def test_ac06_ac07_ac08_ac09_spec_expected_books_have_the_properties_of_design_6_6():
    """AC-6 to AC-9 (expected values, no server): P1, P2, P3, P7 and P9 of section 6.6.

    The expected books of inputs A and B are strictly ordered on each side, not crossed,
    positive, without a repeated quantity on a side, and never empty. If this failed, the
    expected levels of AC-10 to AC-12 would contradict AC-6 to AC-9, which would be a defect
    of the spec.
    """
    for input_name in ("A", "B"):
        for symbol, book in expected_books(input_name).items():
            where = f"input {input_name}, {symbol}"
            bids = [level.price_raw for level in book.bids]
            asks = [level.price_raw for level in book.asks]

            # P1: from one level to the next the price moves by 1 to 5 ticks.
            assert all(
                1 * book.tick_raw <= high - low <= 5 * book.tick_raw
                for high, low in zip(bids, bids[1:])
            ), where
            assert all(
                1 * book.tick_raw <= high - low <= 5 * book.tick_raw
                for low, high in zip(asks, asks[1:])
            ), where
            # P2: every bid is below every ask.
            assert max(bids) == bids[0] < asks[0] == min(asks), where
            # P3: prices and quantities are positive.
            assert min(bids) > 0, where
            assert all(level.quantity_raw > 0 for level in book.bids + book.asks), where
            # P7: no quantity repeats on a side.
            assert len({level.quantity_raw for level in book.bids}) == len(book.bids), where
            assert len({level.quantity_raw for level in book.asks}) == len(book.asks), where
            # P9: at least 25 levels on each side.
            assert len(book.bids) >= 25 and len(book.asks) >= 25, where


def test_ac41_spec_expected_books_of_seeds_42_and_271828_differ_at_every_level():
    """AC-41 (expected values, no server): the books of seeds 42 and 271828 differ at every level.

    "Level for level, every price and every quantity differs" (design section 2). It is
    checked here on the expected books, so that the black-box test of AC-41 can rely on it.
    """
    for symbol in ("BTCUSDT", "ETHUSDT"):
        for side in ("bids", "asks"):
            levels_a = getattr(expected_book("A", symbol), side)
            levels_b = getattr(expected_book("B", symbol), side)
            assert len(levels_a) == len(levels_b)
            for a, b in zip(levels_a, levels_b):
                assert a.price_raw != b.price_raw, f"{symbol} {side} k={a.k}"
                assert a.quantity_raw != b.quantity_raw, f"{symbol} {side} k={a.k}"

    # The two best bids, as design section 2 writes them under AC-41.
    assert expected_book("A", "BTCUSDT").bids[0].price == "10000.42000000"
    assert expected_book("B", "BTCUSDT").bids[0].price == "12718.28000000"


def test_ac23_spec_expected_books_of_the_two_symbols_differ():
    """AC-23 (expected values, no server): under A the books of BTCUSDT and ETHUSDT differ.

    "The two books differ in every way that can be seen: number of levels, best prices,
    quantities" (design section 2).
    """
    btc, eth = expected_book("A", "BTCUSDT"), expected_book("A", "ETHUSDT")

    assert (len(btc.bids), len(btc.asks)) == (7700, 7600)
    assert (len(eth.bids), len(eth.asks)) == (40, 25)
    assert btc.bids[0].price_raw != eth.bids[0].price_raw
    assert btc.asks[0].price_raw != eth.asks[0].price_raw
    assert btc.bids[0].quantity_raw != eth.bids[0].quantity_raw
    assert btc.asks[0].quantity_raw != eth.asks[0].quantity_raw


def _levels_in(text: str) -> list[tuple[str, str]]:
    return re.findall(r'- \["([0-9.]+)", "([0-9.]+)"\]', text)


def _openapi_example(openapi: str, name: str, next_marker: str) -> tuple[list, list]:
    start = openapi.index(f"                {name}:")
    block = openapi[start : openapi.index(next_marker, start)]
    bids, asks = block.split("                    asks:")
    return _levels_in(bids), _levels_in(asks)


def test_ac11_ac12_spec_openapi_examples_are_what_the_procedure_gives():
    """AC-11, AC-12 (expected values, no server): `openapi.yaml` agrees with design 6.4.

    The three 200 examples of `openapi.yaml` (`limit=1` and `limit=5` on BTCUSDT, and ETHUSDT
    without a limit, all under input A) are the levels the procedure gives. "Where the two
    disagree ... that is a defect of the spec."
    """
    openapi = (SPEC_DIR / "openapi.yaml").read_text(encoding="utf-8")
    btc, eth = expected_book("A", "BTCUSDT"), expected_book("A", "ETHUSDT")

    bids, asks = _openapi_example(openapi, "limit1", "                limit5:")
    assert bids == [level.strings for level in btc.bids[:1]]
    assert asks == [level.strings for level in btc.asks[:1]]

    bids, asks = _openapi_example(openapi, "limit5", "                wholeBookNoLimit:")
    assert bids == [level.strings for level in btc.bids[:5]]
    assert asks == [level.strings for level in btc.asks[:5]]

    bids, asks = _openapi_example(openapi, "wholeBookNoLimit", '        "400":')
    assert bids == [level.strings for level in eth.bids]
    assert asks == [level.strings for level in eth.asks]


def test_ac24_spec_openapi_error_examples_are_the_rows_of_design_4_1():
    """AC-24 (expected values, no server): the error examples of `openapi.yaml` against design 4.1.

    Every `code` and `msg` pair among the examples of the 400 response is one of the six rows
    of section 4.1, and all six rows occur.
    """
    openapi = (SPEC_DIR / "openapi.yaml").read_text(encoding="utf-8")
    examples = openapi[openapi.index('        "400":') : openapi.index("    post:")]

    pairs = {
        (int(code), msg)
        for code, msg in re.findall(r'code: (-\d+)\n\s+msg: "([^"\n]*)"', examples)
    }

    assert pairs == {(case.code, case.msg) for case in ERROR_CASES}

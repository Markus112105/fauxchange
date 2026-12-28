"""What the spec of ticket 0001-depth fixes, in a form the tests can use.

Everything here is written from `tickets/0001-depth/design.md` and from nothing else:

- the start-up inputs A, B, C, N1 and N0 (section 6.2),
- the procedure that builds a symbol's book from a seed (section 6.4),
- the six error bodies (section 4.1),
- DEFAULT and MAX (section 1.3, F-4).

No value in this file was taken from a server's answer. `test_depth_spec_selfcheck.py` checks
the procedure against every row the spec writes out in section 6.5, without a server.

Only integers are used, as section 6.4 requires. `Decimal` appears where a test compares a
price or a quantity as a number.
"""

from __future__ import annotations

from dataclasses import dataclass
from decimal import Decimal

DEPTH_PATH = "/api/v3/depth"

# F-4: "Default: 100; Maximum: 7500."
DEFAULT_LIMIT = 100
MAX_LIMIT = 7500

# Section 6.4: "Raw" is the fixed-point unit of 10^-8.
RAW_PER_UNIT = 100_000_000

JSON_CONTENT_TYPE = "application/json;charset=UTF-8"


# --- Start-up inputs (section 6.2) ---------------------------------------------------------

# "Their order matters: BTCUSDT is at position 0 and ETHUSDT at position 1."
SYMBOLS = (
    {
        "symbol": "BTCUSDT",
        "base_asset": "BTC",
        "quote_asset": "USDT",
        "tick_size": "0.01",
        "step_size": "0.00001",
    },
    {
        "symbol": "ETHUSDT",
        "base_asset": "ETH",
        "quote_asset": "USDT",
        "tick_size": "0.01",
        "step_size": "0.0001",
    },
)

# The `seeded_books` value of each seeded input. N1 and N0 have none.
SEEDED_BOOKS = {
    "A": {"seed": 42, "last_update_id": 730214},
    "B": {"seed": 271828, "last_update_id": 730214},
    "C": {"seed": 42, "last_update_id": 9007199254740991},
}

SEEDED_INPUTS = ("A", "B", "C")
ALL_INPUTS = ("A", "B", "C", "N1", "N0")


def startup_config(name: str, port: int) -> dict:
    """The config of start-up input `name`, listening on loopback at `port`."""
    if name not in ALL_INPUTS:
        raise KeyError(f"no start-up input named {name!r} in design.md 6.2")
    config: dict = {"listen": {"host": "127.0.0.1", "rest_port": port}}
    if name != "N0":
        config["symbols"] = [dict(symbol) for symbol in SYMBOLS]
    if name in SEEDED_BOOKS:
        config["seeded_books"] = dict(SEEDED_BOOKS[name])
    return config


# --- The generating procedure (section 6.4) ------------------------------------------------


def raw_from_decimal_string(text: str) -> int:
    """`"0.01"` is 1000000 raw, `"0.00001"` is 1000 raw, `"0.0001"` is 10000 raw."""
    whole, _, fraction = text.partition(".")
    if not whole.isdigit() or (fraction and not fraction.isdigit()) or len(fraction) > 8:
        raise ValueError(f"not a decimal string of at most eight decimals: {text!r}")
    return int(whole) * RAW_PER_UNIT + int(fraction.ljust(8, "0"))


def string_from_raw(raw: int) -> str:
    """`string(raw) = decimal(raw div 100000000) "." (raw mod 100000000 written as 8 digits)`."""
    if raw < 0:
        raise ValueError("the procedure never produces a negative value")
    return f"{raw // RAW_PER_UNIT}.{raw % RAW_PER_UNIT:08d}"


@dataclass(frozen=True)
class Level:
    k: int
    draw: int  # `v` for a bid, `w` for an ask
    price_ticks: int
    quantity_steps: int
    price_raw: int
    quantity_raw: int

    @property
    def price(self) -> str:
        return string_from_raw(self.price_raw)

    @property
    def quantity(self) -> str:
        return string_from_raw(self.quantity_raw)

    @property
    def strings(self) -> tuple[str, str]:
        """The level as a response carries it: price first, then quantity."""
        return (self.price, self.quantity)

    @property
    def decimals(self) -> tuple[Decimal, Decimal]:
        return (Decimal(self.price), Decimal(self.quantity))


@dataclass(frozen=True)
class Book:
    seed: int
    i: int  # position of the symbol in the config's `symbols` array, from 0
    tick_raw: int  # T
    step_raw: int  # Z
    c: int
    pb: int  # bid anchor, in ticks
    g: int  # gap between the anchors, in ticks
    pa: int  # ask anchor, in ticks
    bids: tuple[Level, ...]  # level 0 is the best bid
    asks: tuple[Level, ...]  # level 0 is the best ask


def level_counts(i: int) -> tuple[int, int]:
    """`NB` and `NA`: 7700 and 7600 at position 0, 40 and 25 at every later position."""
    return (7700, 7600) if i == 0 else (40, 25)


def seeded_book(seed: int, i: int, tick_size: str, step_size: str) -> Book:
    """The book of the symbol at position `i`, for `seed`. Section 6.4, line for line."""
    t = raw_from_decimal_string(tick_size)
    z = raw_from_decimal_string(step_size)
    nb, na = level_counts(i)

    c = (7 * seed + 1009 * i) % 10000
    pb = 1000000 + seed
    g = 1 + (c % 20)
    pa = pb + g

    bids = []
    for k in range(nb):
        v = (c + 7919 * k) % 10000
        price_ticks = pb - 3 * k - (v % 3)
        quantity_steps = v + 1
        bids.append(Level(k, v, price_ticks, quantity_steps, price_ticks * t, quantity_steps * z))

    asks = []
    for k in range(na):
        w = (c + 5000 + 3571 * k) % 10000
        price_ticks = pa + 3 * k + (w % 3)
        quantity_steps = w + 1
        asks.append(Level(k, w, price_ticks, quantity_steps, price_ticks * t, quantity_steps * z))

    return Book(seed, i, t, z, c, pb, g, pa, tuple(bids), tuple(asks))


def books_for_symbols(seed: int, symbols) -> dict[str, Book]:
    """One book per entry of a config's `symbols` array, keyed by symbol name."""
    return {
        entry["symbol"]: seeded_book(seed, i, entry["tick_size"], entry["step_size"])
        for i, entry in enumerate(symbols)
    }


_BOOKS_OF_INPUT: dict[str, dict[str, Book]] = {}


def expected_books(name: str) -> dict[str, Book]:
    """The seeded books of start-up input A, B or C."""
    if name not in _BOOKS_OF_INPUT:
        _BOOKS_OF_INPUT[name] = books_for_symbols(SEEDED_BOOKS[name]["seed"], SYMBOLS)
    return _BOOKS_OF_INPUT[name]


def expected_book(name: str, symbol: str) -> Book:
    return expected_books(name)[symbol]


def last_update_id(name: str) -> int:
    return SEEDED_BOOKS[name]["last_update_id"]


def effective_limit(limit: int | None) -> int:
    """Section 3: 100 when absent, the value from 1 to 7500, 7500 when it is larger."""
    if limit is None:
        return DEFAULT_LIMIT
    if limit < 1:
        raise ValueError("zero is not an accepted limit")
    return min(limit, MAX_LIMIT)


# --- The error responses (section 4.1) -----------------------------------------------------


@dataclass(frozen=True)
class ErrorCase:
    label: str  # the row of section 4.1
    code: int
    msg: str

    @property
    def body(self) -> bytes:
        """Section 3, "The bytes of a body": compact, `code` then `msg`, no escapes."""
        return f'{{"code":{self.code},"msg":"{self.msg}"}}'.encode("ascii")

    def __str__(self) -> str:
        return f"{self.label} ({self.code})"


E1 = ErrorCase("E-1", -1101, "Duplicate values for a parameter detected.")
E2 = ErrorCase(
    "E-2", -1102, "Mandatory parameter 'symbol' was not sent, was empty/null, or malformed."
)
E3 = ErrorCase("E-3", -1105, "Parameter 'limit' was empty.")
E4 = ErrorCase("E-4", -1130, "Data sent for parameter 'limit' is not valid.")
E5 = ErrorCase("E-5", -1121, "Invalid symbol.")
E6 = ErrorCase("E-6", -1112, "No orders on book for symbol.")

ERROR_CASES = (E1, E2, E3, E4, E5, E6)

# AC-13: "a 1 followed by 29 zeros".
THIRTY_DIGIT_LIMIT = "1" + "0" * 29

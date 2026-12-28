"""Starting the server with a seed: the documented command (AC-37) and the config key.

The config key `seeded_books` is how the seed and the `lastUpdateId` constant reach the
server (`tickets/0001-depth/design.md`, sections 6.3 and 5.5). No acceptance criterion is
about a config the server refuses. Those tests are filed under the criterion that relies on
the rule: AC-41 for the seed, AC-3 for `last_update_id`, AC-29 for the bound on tick and step
size. Each says that it is a case of section 5.5.

A refused config ends the process with status 1 before it listens, with a message of the
form `config: <field>: <what>`. A test of that reads the exit status and the output; there
is no HTTP response to read. None of them needs `OrderBook::add()` or `OrderBook::depth()`:
the config is refused before any book is built.
"""

from __future__ import annotations

import json

import pytest

from depth_checks import UNVERIFIED, WAITS, assert_error, assert_snapshot, depth, json_members
from depth_spec import E5, JSON_CONTENT_TYPE, SYMBOLS
from fauxchange_harness import REPO_ROOT, port_accepts_connections

# AC-37, design section 2: the command, "from the repository root after a build".
DOCUMENTED_COMMAND = [
    "./build/bin/fauxchange",
    "--config",
    "config/fauxchange.seeded.example.jsonc",
]
DOCUMENTED_PORT = 8080

# Stands for a JSON value that is written into the config text as it is, so that a test can
# send `1.0` or `1e3`, which a JSON writer would not produce from a number.
_RAW = "@@RAW-JSON-VALUE@@"


def _config_text(
    port: int, *, symbols=SYMBOLS, seeded_books: object, raw: str | None = None
) -> str:
    config: dict = {"listen": {"host": "127.0.0.1", "rest_port": port}}
    if symbols is not None:
        config["symbols"] = [dict(symbol) for symbol in symbols]
    config["seeded_books"] = seeded_books
    text = json.dumps(config)
    if raw is not None:
        assert text.count(json.dumps(_RAW)) == 1
        text = text.replace(json.dumps(_RAW), raw)
    return text


def _assert_refused(servers, label: str, field: str, **config) -> None:
    """The server refuses the config: status 1, no connection, a message naming `field`."""
    result = servers.run_until_exit(label, lambda port: _config_text(port, **config))

    assert result.status == 1, f"{label}: exit status\n{result.output}"
    assert f"config: {field}" in result.output, (
        f"{label}: the output does not name the field as `config: {field}...`\n"
        f"config: {result.config_text}\n--- server output ---\n{result.output}"
    )


# --- AC-37 ----------------------------------------------------------------------------------


@WAITS
@UNVERIFIED
def test_ac37_documented_command_gives_a_server_that_answers_depth(own_server):
    """AC-37: the documented command gives a server that answers as in AC-1.

    The command is `./build/bin/fauxchange --config config/fauxchange.seeded.example.jsonc`.
    It is run as written, from the repository root, and so listens on port 8080 (design
    6.2). `FAUXCHANGE_BIN` plays no part: the documented command names its binary. If the
    port is taken the test fails and says so. The file is start-up input A, so the answer
    for BTCUSDT is also the snapshot of AC-10. UNVERIFIED U-12 (the Content-Type).
    """
    if port_accepts_connections(DOCUMENTED_PORT):
        pytest.fail(
            f"port {DOCUMENTED_PORT} is taken: something already accepts connections on "
            f"127.0.0.1:{DOCUMENTED_PORT}. AC-37 runs the documented command as written, "
            "and that command listens on this port.",
            pytrace=False,
        )
    server = own_server.from_command(
        "the documented command of AC-37", DOCUMENTED_COMMAND, DOCUMENTED_PORT, REPO_ROOT
    )

    response = server.get(depth("BTCUSDT"))

    assert response.status == 200, str(response)
    assert response.header("Content-Type") == JSON_CONTENT_TYPE
    json_members(response)  # one JSON object
    assert_snapshot(response, "A", "BTCUSDT", None)
    assert_snapshot(server.get(depth("ETHUSDT")), "A", "ETHUSDT", None)


# --- Design 5.5: configs the server starts with, without building a book --------------------


@UNVERIFIED
@pytest.mark.parametrize(
    "symbols", [pytest.param(None, id="no-symbols-key"), pytest.param([], id="empty-symbols-array")]
)
def test_ac20_seeded_books_without_symbols_starts_and_lists_no_symbol(own_server, symbols):
    """AC-20 (design 5.5): "`seeded_books` and no `symbols`, or an empty `symbols` array: starts".

    "There is nothing to fill. Every symbol gets E-5. This start succeeds today as well." So
    this needs neither `OrderBook::add()` nor `OrderBook::depth()`. UNVERIFIED U-9, U-11 (the
    answer E-5).
    """
    server = own_server.for_config(
        "seeded_books without symbols",
        lambda port: _config_text(
            port, symbols=symbols, seeded_books={"seed": 42, "last_update_id": 730214}
        ),
    )

    assert_error(server.get(depth("BTCUSDT")), E5)
    assert_error(server.get(depth("ETHUSDT")), E5)
    assert_error(server.get(depth("NOSUCHPAIR")), E5)


# --- Design 5.5: configs the server refuses -------------------------------------------------


@pytest.mark.parametrize(
    "raw",
    [
        pytest.param("-1", id="below-0"),
        pytest.param("1000000", id="above-999999"),
        pytest.param('"42"', id="a-string"),
        pytest.param("true", id="a-boolean"),
        pytest.param("null", id="null"),
        pytest.param("42.0", id="written-with-a-fraction"),
        pytest.param("1e3", id="written-with-an-exponent"),
        pytest.param("42.5", id="not-a-whole-number"),
    ],
)
def test_ac41_seed_outside_its_form_or_range_is_a_config_error(servers, raw):
    """AC-41 (design 5.5, 6.3; not the criterion itself): the seed is an integer from 0 to 999999.

    A `seed` that is a string, a boolean, `null`, a number written with a fraction or an
    exponent, or outside the range: the process ends with status 1 and names
    `seeded_books.seed`.
    """
    _assert_refused(
        servers,
        f"seed {raw}",
        "seeded_books.seed:",
        seeded_books={"seed": _RAW, "last_update_id": 730214},
        raw=raw,
    )


@UNVERIFIED
@pytest.mark.parametrize(
    "raw",
    [
        pytest.param("0", id="below-1"),
        pytest.param("-730214", id="negative"),
        pytest.param("9007199254740992", id="above-2-to-the-53-minus-1"),
        pytest.param("18446744073709551616", id="2-to-the-64"),
        pytest.param('"730214"', id="a-string"),
        pytest.param("true", id="a-boolean"),
        pytest.param("null", id="null"),
        pytest.param("730214.0", id="written-with-a-fraction"),
        pytest.param("7e5", id="written-with-an-exponent"),
    ],
)
def test_ac03_last_update_id_outside_its_form_or_range_is_a_config_error(servers, raw):
    """AC-3 (design 5.5, 6.3; not the criterion itself): the form and range of `last_update_id`.

    It is an integer from 1 to 9007199254740991. Anything else ends the process with status
    1 and names `seeded_books.last_update_id`. UNVERIFIED U-16: the range is fauxchange's
    choice; the docs give none.
    """
    _assert_refused(
        servers,
        f"last_update_id {raw}",
        "seeded_books.last_update_id:",
        seeded_books={"seed": 42, "last_update_id": _RAW},
        raw=raw,
    )


@pytest.mark.parametrize(
    "raw",
    [
        pytest.param("42", id="a-number"),
        pytest.param('"42"', id="a-string"),
        pytest.param("[42, 730214]", id="an-array"),
        pytest.param("true", id="a-boolean"),
        pytest.param("null", id="null"),
    ],
)
def test_ac41_seeded_books_that_is_not_an_object_is_a_config_error(servers, raw):
    """AC-41 (design 5.5, 6.3; not the criterion itself): `seeded_books` must be an object.

    "`seeded_books` is not an object ...: config error". The process ends with status 1 and
    names the field `seeded_books`.
    """
    _assert_refused(servers, f"seeded_books {raw}", "seeded_books:", seeded_books=_RAW, raw=raw)


@pytest.mark.parametrize(
    "seeded_books",
    [
        pytest.param({"last_update_id": 730214}, id="lacks-seed"),
        pytest.param({"seed": 42}, id="lacks-last_update_id"),
        pytest.param({}, id="lacks-both"),
        pytest.param({"seed": 42, "last_update_id": 730214, "levels": 100}, id="has-another-key"),
        pytest.param(
            {"seed": 42, "last_update_id": 730214, "Seed": 42}, id="has-a-key-in-another-case"
        ),
    ],
)
def test_ac41_seeded_books_with_a_missing_or_an_extra_member_is_a_config_error(
    servers, seeded_books
):
    """AC-41 (design 5.5, 6.3; not the criterion itself): two members, both required, no other.

    "Both members are required. No other member is allowed." The process ends with status 1.
    The spec does not say whether the message names `seeded_books` or the member under it,
    so only the common beginning `config: seeded_books` is required here.
    """
    _assert_refused(
        servers, f"seeded_books {seeded_books}", "seeded_books", seeded_books=seeded_books
    )


@pytest.mark.parametrize(
    "index, member, value",
    [
        pytest.param(0, "tick_size", "10000.01", id="first-symbol-tick_size"),
        pytest.param(0, "step_size", "10001", id="first-symbol-step_size"),
        pytest.param(1, "tick_size", "20000", id="second-symbol-tick_size"),
        pytest.param(1, "step_size", "10000.00000001", id="second-symbol-step_size"),
    ],
)
def test_ac29_tick_or_step_size_above_10000_with_a_seed_is_a_config_error(
    servers, index, member, value
):
    """AC-29 (design 5.5, 6.3; not the criterion itself): tick and step size are at most 10000.

    That bound holds when the key is present, "so that no generated value leaves the range
    of the fixed-point types". The process ends with status 1 and names
    `symbols[<i>].tick_size` or `symbols[<i>].step_size`.
    """
    symbols = [dict(symbol) for symbol in SYMBOLS]
    symbols[index][member] = value

    _assert_refused(
        servers,
        f"symbols[{index}].{member} = {value}",
        f"symbols[{index}].{member}:",
        symbols=symbols,
        seeded_books={"seed": 42, "last_update_id": 730214},
    )

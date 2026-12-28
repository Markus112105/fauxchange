"""Checks the depth tests share. Each says which part of the spec it applies.

"The spec" is `tickets/0001-depth/ticket.md` and `tickets/0001-depth/design.md`.
"""

from __future__ import annotations

import json
from decimal import Decimal, InvalidOperation
from typing import Sequence

import pytest

from depth_spec import (
    DEPTH_PATH,
    JSON_CONTENT_TYPE,
    SEEDED_INPUTS,
    ErrorCase,
    Level,
    effective_limit,
    expected_book,
    last_update_id,
)
from fauxchange_harness import Response

WAITS = pytest.mark.waits_for_engine
UNVERIFIED = pytest.mark.unverified


def on_inputs(*names: str) -> list:
    """Parameters for a test that runs on several start-up inputs.

    A seeded input (A, B, C) carries the marker `waits_for_engine`; N1 and N0 do not.
    """
    return [
        pytest.param(name, id=f"input-{name}", marks=[WAITS] if name in SEEDED_INPUTS else [])
        for name in names
    ]


def case_id(value: object) -> str | None:
    """For `ids=` of a parametrized test: an error case is named by its row of design 4.1."""
    return value.label if isinstance(value, ErrorCase) else None


def depth(symbol: str | None = None, limit: object = None) -> str:
    """The request target for `symbol` and `limit`, each left out when it is `None`."""
    parts = []
    if symbol is not None:
        parts.append(f"symbol={symbol}")
    if limit is not None:
        parts.append(f"limit={limit}")
    return DEPTH_PATH + ("?" + "&".join(parts) if parts else "")


# --- JSON ---------------------------------------------------------------------------------


def json_members(response: Response) -> list[tuple[str, object]]:
    """The members of a body that is exactly one JSON object, in the order they are written.

    Fails if the body is not JSON, is not an object, has anything after the object, or names
    a member twice.
    """
    try:
        text = response.body.decode("utf-8")
        pairs = json.loads(text, object_pairs_hook=_Pairs)
    except (UnicodeDecodeError, json.JSONDecodeError) as error:
        pytest.fail(f"{response}: the body is not one JSON value: {error}", pytrace=False)
    assert isinstance(pairs, _Pairs), f"{response}: the body is not a JSON object"
    names = [name for name, _ in pairs]
    assert len(names) == len(set(names)), f"{response}: a member occurs twice: {names}"
    return list(pairs)


class _Pairs(list):
    """A JSON object as its list of (name, value) pairs. Tells an object from an array."""


# --- Error responses (AC-24; design sections 3 and 4.1) -------------------------------------


def assert_error(response: Response, case: ErrorCase) -> None:
    """AC-24: the response is the error `case`, in the form the spec fixes.

    Status 400 (U-11); `Content-Type: application/json;charset=UTF-8` (U-12); a body that is
    one JSON object with exactly the members `code`, a negative JSON integer, and `msg`, a
    JSON string, in that order; the code and the message of the row of design 4.1, the
    message character for character; compact, with no escapes (design section 3).
    """
    assert response.status == 400, f"{response}: expected status 400 for {case}"
    assert response.header("Content-Type") == JSON_CONTENT_TYPE, f"{response}: Content-Type"

    members = json_members(response)
    assert [name for name, _ in members] == ["code", "msg"], f"{response}: members and their order"
    code, msg = members[0][1], members[1][1]
    assert type(code) is int, f"{response}: `code` is not a JSON integer"
    assert code < 0, f"{response}: `code` is not negative"
    assert type(msg) is str, f"{response}: `msg` is not a JSON string"
    assert code == case.code, f"{response}: expected {case}"
    assert msg == case.msg, f"{response}: expected the message of {case}"

    # Design section 3, "The bytes of a body": no whitespace outside strings, no escapes.
    assert response.body == case.body, f"{response}: the body is not the compact body of {case}"


# --- 200 responses --------------------------------------------------------------------------


def snapshot(response: Response) -> dict:
    """The body of a 200 response as a dict with `bids` and `asks` arrays.

    This checks only what a test needs to go on: the status, that the body is one JSON
    object, and that the two sides are arrays. AC-1 to AC-6 have tests of their own.
    """
    assert response.status == 200, f"{response}: expected status 200"
    body = dict(json_members(response))
    for side in ("bids", "asks"):
        assert isinstance(body.get(side), list), f"{response}: `{side}` is not a JSON array"
    return body


def decimals(levels: list, what: str) -> list[tuple[Decimal, Decimal]]:
    """Levels of a response as numbers. Every level must be two decimal strings."""
    result = []
    for index, level in enumerate(levels):
        assert (
            isinstance(level, list)
            and len(level) == 2
            and all(type(part) is str for part in level)
        ), f"{what}: level {index} is not an array of two strings: {level!r}"
        try:
            result.append((Decimal(level[0]), Decimal(level[1])))
        except InvalidOperation:
            pytest.fail(
                f"{what}: level {index} does not hold two numbers: {level!r}", pytrace=False
            )
    return result


def assert_levels(actual: list, expected: Sequence[Level], what: str) -> None:
    """The same prices, the same quantities, the same order; compared as numbers."""
    got = decimals(actual, what)
    want = [level.decimals for level in expected]
    _assert_same(got, want, actual, expected, what)


def assert_level_strings(actual: list, expected: Sequence[Level], what: str) -> None:
    """The same levels, string for string (AC-29)."""
    got = [tuple(level) if isinstance(level, list) else level for level in actual]
    want = [level.strings for level in expected]
    _assert_same(got, want, actual, expected, what)


def _assert_same(got: list, want: list, actual: list, expected: Sequence[Level], what: str) -> None:
    if got == want:
        return
    counts = f"{len(got)} levels returned, {len(want)} expected"
    for index, (one, other) in enumerate(zip(got, want)):
        if one != other:
            pytest.fail(
                f"{what}: level {index} is {actual[index]!r}, the spec gives "
                f"{list(expected[index].strings)!r} ({counts})",
                pytrace=False,
            )
    pytest.fail(f"{what}: {counts}; the levels both have agree", pytrace=False)


def assert_snapshot(
    response: Response, input_name: str, symbol: str, limit: int | None
) -> dict:
    """The response is the snapshot the spec gives for a seeded input, a symbol and a limit.

    Each side holds the first `effective limit` levels of the seeded book, or the whole side
    where it holds fewer (AC-10, AC-11, AC-12), and `lastUpdateId` is the constant of the
    input (AC-3). Levels are compared as numbers.
    """
    body = snapshot(response)
    book = expected_book(input_name, symbol)
    count = effective_limit(limit)
    what = f"input {input_name}, {response.method} {response.target[:120]}"
    assert_levels(body["bids"], book.bids[:count], f"{what}, bids")
    assert_levels(body["asks"], book.asks[:count], f"{what}, asks")
    assert body.get("lastUpdateId") == last_update_id(input_name), f"{what}: lastUpdateId"
    return body

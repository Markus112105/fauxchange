"""GET /api/v3/depth: what stays as it is (AC-30, AC-31).

Other methods on the path, the two endpoints that existed before, and unknown paths. None of
this needs a book, so the tests run on start-up inputs N0 and N1 of
`tickets/0001-depth/design.md`, section 6.2; the parameter for the seeded input A carries
`waits_for_engine`.

AC-31 is checked mainly by the tests that existed before this ticket (the must-pass unit
tests and `tests/compat`), run with their assertions unchanged, and by the reviewer on the
diff. The tests here add what can be seen over HTTP on a server that knows symbols.
"""

from __future__ import annotations

import pytest

from depth_checks import UNVERIFIED, depth, json_members, on_inputs
from depth_spec import DEPTH_PATH, JSON_CONTENT_TYPE

ANY_INPUT = on_inputs("N0", "N1", "A")

# The page of `components/responses/MethodNotAllowed` in `tickets/0001-depth/openapi.yaml`.
PAGE_405 = (
    b"<html>\n<head><title>405 Method Not Allowed</title></head>\n<body>\n"
    b"<center><h1>405 Method Not Allowed</h1></center>\n</body>\n</html>\n"
)
HTML_CONTENT_TYPE = "text/html; charset=utf-8"


def _assert_405(response, *, with_body: bool = True) -> None:
    assert response.status == 405, str(response)
    assert response.header("Allow") == "GET"
    assert response.header("Content-Type") == HTML_CONTENT_TYPE
    if with_body:
        assert response.body == PAGE_405


# --- AC-30 ----------------------------------------------------------------------------------


@UNVERIFIED
@pytest.mark.parametrize("input_name", ANY_INPUT)
@pytest.mark.parametrize("method", ["POST", "PUT", "DELETE"])
def test_ac30_other_methods_get_405_and_allow_get(servers, input_name, method):
    """AC-30: `POST`, `PUT` and `DELETE` on `/api/v3/depth` each get status 405 and `Allow: GET`.

    With `Content-Type: text/html; charset=utf-8` and the HTML page the router already sends
    (design section 2; the page is in `openapi.yaml`). UNVERIFIED for the real API:
    `docs/COMPATIBILITY.md`, "Unverified", item 2. The ticket keeps it and does not settle it.
    """
    _assert_405(servers[input_name].request(method, depth("BTCUSDT")))


@UNVERIFIED
@pytest.mark.parametrize("input_name", ANY_INPUT)
@pytest.mark.parametrize("method", ["POST", "PUT", "DELETE"])
def test_ac30_method_is_checked_before_any_parameter(servers, input_name, method):
    """AC-30: "`POST /api/v3/depth` without a symbol is 405 and not -1102" (design section 2).

    Without a query string, with a faulty one, and with a body (design 5.4): always E-7.
    UNVERIFIED: `docs/COMPATIBILITY.md`, "Unverified", item 2.
    """
    server = servers[input_name]

    _assert_405(server.request(method, DEPTH_PATH))
    _assert_405(server.request(method, DEPTH_PATH + "?limit=0"))
    _assert_405(server.request(method, DEPTH_PATH + "?symbol=BTCUSDT&symbol=BTCUSDT"))
    _assert_405(
        server.request(
            method,
            DEPTH_PATH,
            body=b"symbol=BTCUSDT&limit=5",
            headers={"Content-Type": "application/x-www-form-urlencoded"},
        )
    )


@UNVERIFIED
@pytest.mark.parametrize("input_name", ANY_INPUT)
@pytest.mark.parametrize("method", ["HEAD", "PATCH", "OPTIONS"])
def test_ac30_head_patch_and_options_get_405_too(servers, input_name, method):
    """AC-30 (design 5.4): `HEAD`, `PATCH` and `OPTIONS` on `/api/v3/depth` get E-7 as well.

    "POST, PUT, DELETE, HEAD, PATCH, OPTIONS ... with or without a query string or a body".
    A response to `HEAD` has no body to compare. UNVERIFIED: `docs/COMPATIBILITY.md`,
    "Unverified", item 2.
    """
    server = servers[input_name]

    _assert_405(server.request(method, depth("BTCUSDT")), with_body=method != "HEAD")
    _assert_405(server.request(method, DEPTH_PATH), with_body=method != "HEAD")


@UNVERIFIED
@pytest.mark.parametrize("input_name", ANY_INPUT)
@pytest.mark.parametrize("method", ["POST", "PUT", "DELETE"])
def test_ac30_same_answer_as_another_method_on_a_path_that_existed_before(
    servers, input_name, method
):
    """AC-30: each gets "what the server gives today for another method on a known path".

    The answer on `/api/v3/depth` is the answer the same server gives on `/api/v3/ping`:
    status, `Allow`, `Content-Type` and body. UNVERIFIED: `docs/COMPATIBILITY.md`,
    "Unverified", item 2.
    """
    server = servers[input_name]
    on_depth = server.request(method, DEPTH_PATH)
    on_ping = server.request(method, "/api/v3/ping")

    _assert_405(on_depth)
    assert on_depth.status == on_ping.status
    assert on_depth.header("Allow") == on_ping.header("Allow")
    assert on_depth.header("Content-Type") == on_ping.header("Content-Type")
    assert on_depth.body == on_ping.body


# --- AC-31 ----------------------------------------------------------------------------------


@pytest.mark.parametrize("input_name", ANY_INPUT)
def test_ac31_ping_is_answered_as_before(servers, input_name):
    """AC-31: `GET /api/v3/ping` still returns `{}` as JSON, on a server with or without symbols.

    The answer `docs/COMPATIBILITY.md` records for the endpoint: status 200, `{}`,
    `Content-Type: application/json;charset=UTF-8`.
    """
    response = servers[input_name].get("/api/v3/ping")

    assert response.status == 200, str(response)
    assert response.header("Content-Type") == JSON_CONTENT_TYPE
    assert response.body == b"{}"


@pytest.mark.parametrize("input_name", ANY_INPUT)
def test_ac31_time_is_answered_as_before(servers, input_name):
    """AC-31: `GET /api/v3/time` still returns `{"serverTime": <integer ms>}` as JSON.

    Exactly one member, a JSON integer. Its value is the clock's and is not compared.
    """
    response = servers[input_name].get("/api/v3/time")

    assert response.status == 200, str(response)
    assert response.header("Content-Type") == JSON_CONTENT_TYPE
    members = json_members(response)
    assert [name for name, _ in members] == ["serverTime"]
    assert type(members[0][1]) is int and members[0][1] > 0


@UNVERIFIED
@pytest.mark.parametrize("input_name", ANY_INPUT)
@pytest.mark.parametrize(
    "path",
    [
        "/api/v3/depth/",
        "/api/v3/Depth",
        "/api/v3/DEPTH",
        "/api/v1/depth",
        "/api/v3/depths",
        "/depth",
    ],
)
def test_ac31_paths_near_the_new_one_are_still_unknown_paths(servers, input_name, path):
    """AC-31 (design 5.4): paths next to the new one get 404, "as any unknown path today".

    `/api/v3/depth/`, `/api/v3/Depth` and `/api/v1/depth`, and three more of the same kind.
    With a query string that would be answered on the real path. The answer is the one the
    same server gives for a path that never existed: status, `Content-Type` and body.
    UNVERIFIED for the real API: `docs/COMPATIBILITY.md`, "Unverified", item 1.
    """
    server = servers[input_name]
    near = server.get(path + "?symbol=BTCUSDT")
    unknown = server.get("/api/v3/nosuchendpoint?symbol=BTCUSDT")

    assert near.status == 404, str(near)
    assert unknown.status == 404, str(unknown)
    assert near.header("Content-Type") == unknown.header("Content-Type")
    assert near.body == unknown.body
    assert near.header("Allow") is None

# Glover HTTP API

This is the application contract for the HTTP server hosted by the Glover
**Client node**. Primary and Secondary send states; neither hosts this API.
The generic HTTP transport supplies requests, responses, and routing without
owning glove models. See [architecture](architecture.md) for ownership,
[protocols](protocols.md) for transport behavior, and [CLI](cli.md) for launch
options.

The native CLI defaults to finite five-sample sessions. Docker selects combined
streaming (`--stream true`). Schemas and validation are shared; state behavior
differs as shown in [the mode comparison](#modes-mapping-and-state-effects).
The API submits and inspects glove states; it does not acquire sensor readings,
recognize chords, or generate keyboard output. JSON object key order is not contractual.

## Endpoints

| Method | Target | Purpose |
|---|---|---|
| GET | `/health` | Service health |
| GET | `/gloves` | Current complete combined state; selection depends on mode |
| GET | `/gloves?role=primary` | Current Primary state; selection depends on mode |
| GET | `/gloves?role=secondary` | Current Secondary state; selection depends on mode |
| POST | `/gloves` | Submit an individual or combined sample |

The role variants use the same `/gloves` GET route. There are no per-role paths,
index lookup paths, or additional registration, calibration, history, or CRUD
operations.

## GET /health

Returns **200**, `Content-Type: application/json`, with this body:

```json
{"status":"ok"}
```

Availability does not depend on samples. This indicates the service can answer,
not that gloves are connected or a session is complete. Any query component,
including a trailing `?`, is rejected with 400.

## GET /gloves

Returns **204 with an empty body** if no complete pair is available. Otherwise
returns **200**, `application/json`, with exactly these fields:

```json
{
  "index": 4,
  "left": [0, 0, 1, 0, 0],
  "right": [0, 1, 0, 0, 0]
}
```

`index` is an integer 0–4. `left` and `right` each contain five integer binary
values in [physical-hand storage order](architecture.md#finger-ordering).
Combined state is always left then right. This GET representation omits the
`role` and `hand` fields required by a combined POST.

GET does not consume data. Finite mode selects the highest complete index;
streaming selects the latest committed valid POST, even at a lower index.

## Role-filtered GET

`GET /gloves?role=primary` and `GET /gloves?role=secondary` return **204** with no
body if the requested role has no accepted state. Otherwise they return **200**,
`application/json`, with exactly:

```json
{
  "role": "primary",
  "hand": "right",
  "index": 4,
  "fingers": [1, 1, 1, 1, 1]
}
```

The role selects communication identity; `hand` reports its physical hand.
Primary may be left or right. In finite mode, each role selects its own highest available
index, so role GETs can report different indices. Individual state becomes
available without waiting for its opposite-hand partner. Combined submissions
populate both role views as well as the combined view. In streaming mode all
three views derive from the same current combined sample. Separate GET requests
may span an intervening POST and therefore need not return the same index.

Query parsing requires exactly one `role=primary` or `role=secondary` filter
when `?` is present. Names and values are case-sensitive. Unknown keys, unknown
or empty roles, an empty query, repeated/additional parameters, and malformed
percent escapes produce 400. Valid percent-encoded keys and values are decoded;
`+` becomes a space and does not match either allowed role value. There is no
`index` filter. POST `/gloves` rejects any query component with 400.

## POST /gloves

Send JSON with an accepted content type described below. The Client startup
mode determines which valid payload shape can be accepted. **204 with an empty
body** means the submission was stored in the current process's session.

### Individual request

```json
{
  "role": "secondary",
  "hand": "left",
  "index": 0,
  "fingers": [1, 0, 0, 0, 0]
}
```

| Required field | JSON type and allowed values |
|---|---|
| `role` | String: `primary` or `secondary` |
| `hand` | String: `left` or `right` |
| `index` | Integer from 0 through 4 |
| `fingers` | Array of exactly five integers, each 0 or 1 |

There are no optional fields. Primary and Secondary each send their own hand.
In individual mode, the two roles may arrive in either order or concurrently,
and sample indices may arrive out of order. Pairing requires equal indices.

### Combined request

```json
{
  "role": "primary",
  "hand": "right",
  "index": 4,
  "left": [0, 0, 1, 0, 0],
  "right": [0, 1, 0, 0, 0]
}
```

| Required field | JSON type and allowed values |
|---|---|
| `role` | String: `primary` only |
| `hand` | String: `left` or `right`, identifying Primary's hand |
| `index` | Integer from 0 through 4 |
| `left` | Exactly five integer binary values for the physical left hand |
| `right` | Exactly five integer binary values for the physical right hand |

There are no optional fields. Primary supplies both hand arrays, either from
the desktop fixtures, a TCP/UDP relay, or the external Primary ESP32. Setting `hand` to
`left` does not exchange the arrays. The other physical hand is attributed to
Secondary. Role is validated metadata, not authenticated sender identity.

### JSON validation

The JSON codec rejects malformed JSON, non-object roots, missing/unknown fields,
duplicate keys, and mixed individual/combined shapes with **400**. Excessive
nesting is rejected. Field names and enum strings are case-sensitive.

`index` and array elements must be JSON integers. Boolean values, floats such
as `1.0`, exponent-form floating numbers, strings, and null are rejected even
when they resemble valid numbers. Finger integers must be 0 or 1; each array
must have exactly five elements. Index must be 0–4. A combined request with
Secondary role is a schema error (400), not a mode conflict.

The codec validates syntax, fields, types, and ranges. HttpSession separately
validates session availability, configured mode, role/hand consistency, and
duplicate slots in finite mode. Submitted finger values need not equal the mock fixtures.

## Modes, mapping, and state effects

| Behavior | Finite-session mode (`--stream false`, default) | Production streaming mode (`--stream true`) |
|---|---|---|
| Index reuse | One slot per index 0–4 per process | 0–4 reusable without restart |
| Duplicates | Repeated combined index or individual role/index returns 409 | Valid repeats return 204 and replace state |
| GET selection | Highest available index for requested view | Latest committed valid POST |
| Stale-state removal | Retains accepted slots until process exit | Every accepted POST clears previous slots and replaces all views |
| Session completion | Five complete pairs; batch printed once | No five-sample completion or batch output |
| Receive deadline | Default 30000 ms from startup until completion | None; per-request transport I/O limits remain |
| Idle behavior | Incomplete session times out; completed stay-open session remains | Remains available until stopped/error |
| Shutdown | Incomplete SIGINT/SIGTERM exits 1; completed exits 0 | SIGINT/SIGTERM exits 0, including empty stream; failures nonzero |
| State retention | In memory for this process; restart empty | One current snapshot in memory; restart empty |
| Individual submissions | Supported with `--submission individual` | Unsupported; combined required |

A structurally valid request of the other shape returns **409**. Mode is chosen
at process startup and cannot be changed through an endpoint.

The first accepted request establishes Primary's physical hand. For a Secondary
request, Primary is inferred to be the opposite hand. All subsequent requests
must preserve that complementary mapping. Both Primary-right/Secondary-left
and Primary-left/Secondary-right are supported. A conflicting mapping returns
409 without replacing accepted sample data.

Finite individual mode pairs opposite roles at equal indices. Both roles must
be accepted at all five indices to complete; combined mode needs one accepted
pair at each index. Repeated slots conflict even when their payload is identical.

## Continuous streaming

Docker selects this mode automatically. Native invocation and incompatible
options are in [CLI](cli.md#continuous-http-client); copyable POST/GET examples
are in [README](../README.md#http-api).

Each valid combined POST atomically replaces all previous slots and both role
views. GET observes a complete snapshot; invalid requests preserve state and
mapping. Concurrent requests are ordered by commit, not connection arrival or
response completion. Separate GET calls can span updates and are not a transaction.
See [state ownership](architecture.md#streaming-state-and-lifecycle) for locking.

For `0,1,2,3,4,0`, each accepted POST becomes current. Index 4 remains available
until the subsequent accepted update; the new 0 removes the old 4. Repeated GETs
do not consume state. Invalid requests leave state and role mapping unchanged.

**Provisional integration assumption, pending team confirmation:** repeated indices,
skipped indices, and unexpected backwards indices also replace the entire current
snapshot, returning 204. An identical retry is accepted. A delayed old payload can become current if accepted later. Modulo-five indices
cannot identify sample generation, age, or distinguish an earlier cycle from a
later one. Confirm the ESP32's one-outstanding-POST and retry behavior before hardware integration.

Streaming has no finite receive deadline, five-sample completion, batch stdout,
or per-sample history/logging. It remains available while idle and across HTTP
connection closure/reconnection. SIGINT/SIGTERM stop and join the server, exiting
0 even without samples; startup/listener or unexpected handler failures remain
errors. Restart starts empty. Transport request I/O timeouts still apply.

GET is a latest-accepted-snapshot interface, not an event queue. Polling may miss
intermediate states; index alone is not a unique event identifier. Confirm that
this consumption model meets the downstream recognition application's needs.
There is no exactly-once delivery guarantee. [Qualification evidence](testing.md#verification-evidence)
records Docker/Linux qualification separately from physical hardware integration.

## Content types

POST accepts `application/json`, optionally with exactly one UTF-8 charset:

```text
application/json
application/json; charset=utf-8
application/json; charset="utf-8"
```

Matching is ASCII case-insensitive for media type, parameter name, and charset.
Spaces/tabs around the media type, parameter, and `=` are tolerated. Unknown
parameters, repeated parameters, non-UTF-8 charsets, a bare trailing semicolon,
missing content type, and other media types fail with **415**. Multipart
requests are rejected by the HTTP wrapper.

Successful nonempty API GETs use `application/json`. Application/wrapper errors
use `text/plain`, not a JSON error envelope. A 204 has no response body; do not
attempt JSON parsing. The handler's empty-response media-type default is
`text/plain`, but the useful contract for 204 is status and absence of content.

## Status and error reference

| Status | Source and meaning |
|---|---|
| 200 | Health or available state GET |
| 204 | Accepted POST, or unavailable requested GET state; empty body |
| 400 | Invalid JSON/schema, invalid role query, or a query on health/POST |
| 404 | Unknown route; wrapper body `Not Found` |
| 405 | Unsupported method at a known route; body `Method Not Allowed`; `Allow: GET` for health or `GET, POST` for gloves |
| 409 | Closed session, mode or role/hand conflict; duplicate rejection applies only to finite mode |
| 413 | HTTP library rejects a body exceeding its configured size limit |
| 415 | Unsupported POST content type or multipart body |
| 500 | Unhandled handler exception; wrapper body `Internal Server Error` |

HEAD is not a supported application method. Transport parsing and resource
limits can reject a request before an application handler runs; those library
responses are not glove-schema error contracts. A failed connection or read
can also produce a client exception without a complete HTTP response.

Session conflict bodies are `Session is closed`, `Submission mode conflict`,
`Role-to-hand mapping conflict`, and `Duplicate sample`. Validation errors use
the codec's plain-text diagnostic, for example `Missing, unknown or mixed fields`.
No structured error object is implemented.

For a routed POST, query rejection precedes content-type checking; JSON parsing
precedes session conflict checks. A request violating multiple rules therefore
need not return the status of a later check. Ordinary rejected requests do not
complete or reset the session. An unexpected POST handler exception marks the
session failed before the server returns 500.

## Session lifecycle and concurrency

The numbered lifecycle below is **finite mode only**. For streaming lifecycle,
see [continuous streaming](#continuous-streaming).

The receive deadline is **30000 ms from execution startup**, not the first
POST or each request. GETs and rejected requests do not renew it. Once every
index contains a complete pair, Client prints the five states once in index
order; it never prints an incomplete batch.

Default `--stay-open true` retains a completed session until SIGINT/SIGTERM.
`--stay-open false` stops after completion. Successful completion/shutdown exits
0; timeout or shutdown while incomplete exits 1 with missing-index diagnostics.
Bind/listener failure exits 1. Restart is empty. CLI details are in [cli.md](cli.md).

A POST 204 confirms in-memory acceptance only. One individual acknowledgment
does not confirm the opposite hand, all five pairs, durable storage, recognition,
or keyboard delivery. A lost acknowledgment can follow successful acceptance;
blind replay can conflict in finite mode or replace current data in streaming mode. Downstream completion does not establish upstream
relay success: a TCP relay still requires clean EOF after its fifth sample.

## Limits and sources

HTTP limits are **1 MiB per request body** and **5-second server read/write
timeouts**. See [transport limits](protocols.md#generic-http-transport-boundary)
for client budgets and other library restrictions.

The API has no database, historical retrieval, authentication, registration,
calibration, recognition, keyboard delivery, or guaranteed event stream. Fixed
indices do not encode absolute freshness or unique cycle identity. Plain HTTP, body limits,
I/O timeouts, and retry behavior are documented in
[protocols](protocols.md#generic-http-transport-boundary).

Source authority: [Client handlers/lifecycle](../src/nodes/client.cpp),
[session state and HTTP interpretation](../src/sessions/http.cpp),
[JSON codec](../src/codec/glove_json.cpp), [codec declarations](../include/codec/glove_json.hpp),
[HTTP server](../src/transport/http/server.cpp), and
[node defaults](../include/nodes/network.hpp). [Testing](testing.md) covers procedures and
[integration](integration.md) records unfinished team interfaces.

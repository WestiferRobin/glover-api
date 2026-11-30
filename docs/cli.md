# Glover command-line reference

Run commands from the repository root using `./build/glove`. The CLI selects
local simulation, a Primary/Secondary/Client node, or a generic HTTP request.

See [architecture](architecture.md) for ownership, [protocols](protocols.md)
for TCP/UDP wire behavior, and [HTTP API](api.md) for routes and JSON contracts.

## Build and help

The existing Makefile uses C++20 and pthread support, supplies vendored include
paths, and selects the Apple SDK through `xcrun` on macOS:

```bash
make clean
make
./build/glove --help
./build/glove -h
```

`make` defaults to `all`; `make run` builds and runs the default simulation.
`make clean` removes the application and test executables. See
[development prerequisites](../README.md#development-and-testing). Help aliases are top-level commands only: `primary --help` and
`http --help` are not supported help forms.

## Command inventory

| Command after `./build/glove` | Bare behavior |
|---|---|
| No arguments | Runs the five-state mock simulation |
| `mock` | Same simulation; no options accepted |
| `primary` | Local five-state simulation using Primary's pair |
| `secondary` | Prints `Secondary node started.` and exits; no network |
| `client` | Prints `Client node started.` and exits; no network |
| `http get` | Requires generic HTTP options |
| `http post` | Requires generic HTTP options including body |
| `--help` or `-h` | Prints help and exits 0 |

Names and enum values are case-sensitive. No command aliases beyond the two
help forms are defined. Bare `http` fails because a request action is required.

## Options and defaults

All options use separate flag/value tokens, not `--flag=value`. Options may be
ordered freely but may not repeat. Values and flags are case-sensitive unless
the HTTP media-type contract explicitly says otherwise.

| Flag | Values / validation | Applicable commands and requirement | CLI default / meaning |
|---|---|---|---|
| `--transport` | `tcp`, `udp`, `http` | Required for any network node invocation | No implicit network mode; selects node transport (Primary outbound) |
| `--hand` | `left`, `right` | Network Primary optional; network Secondary required | Primary: `right`; Secondary: no network default |
| `--peer` | Numeric IPv4 | Required for network Primary/Secondary | No default; destination address |
| `--host` | Hostname or IPv4, without scheme or port | Required for generic HTTP | No default; HTTP destination |
| `--bind` | Numeric IPv4 | Required for network Client and relay Primary | No default; local receiving address |
| `--port` | Decimal integer 1–65535 | Required for all network nodes and generic HTTP | No default; Client listening port, otherwise destination port |
| `--listen-port` | Decimal integer 1–65535 | Required with Primary `--bind` | No default; relay upstream listener port |
| `--upstream-transport` | `tcp`, `udp` | Required for HTTP Primary relay; invalid elsewhere | Absent for direct sending; TCP/UDP relays implicitly match outbound transport |
| `--submission` | `combined`, `individual` | Optional for HTTP Primary/Client only | `combined`; HTTP relay must remain combined |
| `--timeout-ms` | Decimal integer 1..INT_MAX (2147483647 on the current target) | Optional for UDP Primary/Client, finite HTTP Client, HTTP Primary with UDP upstream | Pure UDP: 5000; HTTP Client and UDP-to-HTTP relay: 30000; total receive budget |
| `--stream` | `true`, `false` | HTTP Client only; true requires combined and forbids explicit timeout/stay-open | `false`; true enables continuous snapshots |
| `--stay-open` | `true`, `false` | Optional for finite HTTP Client only | `true`; retain completed session for inspection |
| `--path` | Absolute request path starting `/`, optionally encoded query | Required for generic HTTP | No default; no spaces, fragments, controls, or leading `//` |
| `--body` | One shell argument, including empty or option-like text | Required for generic HTTP POST only | No default; request bytes available through argv |
| `--content-type` | Nonempty, no control characters | Optional for generic HTTP POST only | `text/plain`; explicitly use `application/json` for glove submissions |

These are CLI defaults, not C++ constructor defaults. In particular, the CLI
selects a 30000 ms budget for UDP-to-HTTP Primary even though the C++ relay
constructor's omitted timeout is 5000 ms. TCP has no configurable session
timeout. HTTP request I/O timeouts are separate fixed transport settings;
`--timeout-ms` does not change them.

Node addresses, including HTTP node peers, require numeric IPv4. Generic HTTP
`--host` permits DNS hostnames but not a URL, embedded port, credentials, or
IPv6 literal. `--bind` is local; `--peer` is remote; a relay's `--listen-port`
and `--port` identify different hops. Invalid addresses/ports fail rather than
falling back. Shell arguments cannot contain embedded NUL bytes.

## Primary

Any Primary option selects network configuration: even `primary --hand left`
requires transport, peer and port. Hand defaults right.

| Mode | Additional configuration | Behavior and completion |
|---|---|---|
| TCP sender | None | Loads both fixture hands, sends five combined states, closes |
| TCP relay | `--bind`, `--listen-port` | Receives hand frames, pairs by arrival position, forwards; requires five plus clean upstream EOF |
| UDP relay | `--bind`, `--listen-port`; optional timeout | Receives indexed hands and forwards combined datagrams; five unique indices within deadline |
| HTTP combined sender | Optional `--submission combined` | Sends five combined fixture states; requires 204 for each |
| HTTP individual sender | `--submission individual` | Sends only Primary's hand; requires individual-mode Client and 204 for each |
| TCP-to-HTTP relay | `--upstream-transport tcp`, `--bind`, `--listen-port` | Receives TCP hands and sends combined HTTP; five plus EOF upstream |
| UDP-to-HTTP relay | `--upstream-transport udp`, `--bind`, `--listen-port`; optional timeout | Indexed UDP reception and combined HTTP forwarding |

Relay bind/listen-port must appear together. UDP requires a relay; HTTP relay
requires explicit TCP/UDP upstream and combined submission. Primary has no
stay-open option. Forwarded samples are not rolled back after later failures.

## Secondary

Requires transport, peer, port and hand; sends five fixture samples. TCP/UDP
send one hand to Primary; HTTP sends individual JSON to Client. No submission,
timeout, listener, upstream, stay-open or stream options are accepted.
HTTP senders require 204; UDP send success does not prove receipt.

## Client

Network Client requires transport, bind, and port. It accepts no hand, peer,
listen-port, or upstream option.

| Transport | Optional configuration | Behavior |
|---|---|---|
| TCP | None | Parses/prints combined frames immediately; clean EOF succeeds without enforcing a count of five |
| UDP | Timeout | Buffers five unique indexed states and prints only a successful complete batch in index order |
| HTTP | Submission, timeout, stay-open, stream | Default finite mode prints one complete batch; explicit combined stream exposes current snapshots continuously |

Finite HTTP defaults: combined, 30000 ms, stay-open true. Individual mode needs
both roles at every index. Completion prints once; stay-open false then exits,
true permits inspection until SIGINT/SIGTERM. Incomplete shutdown/timeout exits 1.
[API](api.md#session-lifecycle-and-concurrency) defines full lifecycle semantics.
TCP/UDP reject submission and stay-open; TCP also rejects timeout.

### Continuous HTTP Client

```bash
./build/glove client --transport http --bind 0.0.0.0 --port 8000 --submission combined --stream true
```

`--stream true` is valid only for HTTP Client with combined submissions. Explicit
`--timeout-ms` and `--stay-open` are rejected when streaming is enabled. The option
accepts only literal `true` or `false`; duplicate options are rejected. Even
`--stream false` is invalid on TCP/UDP or other nodes. Omitting the option or using
`--stream false` retains existing finite defaults, individual mode, and lifecycle.

Streaming needs no terminal input or hardware, has no receive deadline or batch
stdout, and normally exits 0 on SIGINT/SIGTERM even when empty. Failures remain
nonzero; restart begins empty. See [API](api.md#continuous-streaming) for snapshot,
retry and polling semantics. Docker supplies this configuration via `/app/glove`;
operators use [launcher.sh](../README.md#running-the-api). Readiness reports
`HTTP Client listening on ADDRESS:PORT` to stderr.

There is no HTTP upstream relay or TCP-to-UDP/UDP-to-TCP relay configuration.
Primary and Secondary must represent opposite hands; cross-process conflicts
are runtime validation failures.

## Generic HTTP requests

```bash
./build/glove http get --host 127.0.0.1 --port 9000 --path /health
./build/glove http post --host 127.0.0.1 --port 9000 --path /gloves --content-type application/json --body '{"role":"primary","hand":"right","index":0,"left":[1,0,0,0,0],"right":[0,0,0,0,1]}'
```

Use a listening server and compatible mapping/mode; finite POST also needs an
unused index. Quote JSON and query paths as one argument. GET rejects body and
content-type. POST does not automatically encode JSON or select its media type.
`--body ''` and option-like body text are CLI-valid, but may fail the API schema.
The exit table below distinguishes complete HTTP errors from transport failures.

## Argument validation and exits

With no command, execution defaults to mock; with bare `http`, it fails.
Options require values and exact supported names. Duplicate flags, unexpected
positional arguments, invalid enums, missing network flags, and invalid
port/timeout numbers fail. Decimal values must parse completely: suffixes,
leading `+`, whitespace, overflow, zero, and negatives are not valid ports or
timeouts. `--stay-open` accepts only literal `true` or `false`.

Except for generic `--body`, a value beginning with `--` is treated as missing.
An unknown standalone command prints its name and help to stderr with exit 1;
invalid options/arguments report `Error: ...` and exit 1. Supplying arguments
to mock or top-level help is rejected. There is no implicit port/address or
automatic recovery from unsupported combinations.

| Execution result | stdout | stderr | Exit |
|---|---|---|---|
| Local mock/Primary success | Five snapshots | Empty | 0 |
| Bare Secondary/Client success | Startup message and newline | Empty | 0 |
| Network sender success | Empty | Empty | 0 |
| TCP receiver success | Valid snapshots as received | Empty | 0 at clean EOF |
| UDP receiver success | Five ordered snapshots | Empty | 0 |
| Finite HTTP Client success | Complete five-state batch once | Listening message | 0 after completed shutdown |
| Streaming HTTP Client normal stop | Empty | Listening message | 0 on SIGINT/SIGTERM, including empty state |
| Invalid arguments, connection/bind failure, timeout | May contain earlier output where applicable | Error diagnostic | 1 |
| Node HTTP sender receives non-204 | Empty | Sample/destination error | 1 |
| Generic HTTP complete response | Unchanged body bytes, no added newline | `HTTP <status>` and newline | 0, including 4xx/5xx |

The graceful signal semantics above belong to HTTP Client. TCP/UDP do not have
the same custom shutdown path; do not infer an exit-0 contract for interrupting
them. TCP may already have printed partial output before a later failure.

## Concise workflow examples

These are finite desktop workflows (`--stream false` by default).
Each block is a separate run using fresh processes. Execute each numbered
terminal line in its own terminal, in order; wait for receivers to bind before
starting senders. Do not paste a whole block into one terminal: listeners block.
Port 9000 belongs to Client, 9001 to relay Primary. HTTP readiness is announced
on stderr; TCP/UDP do not print a readiness message. The explicit 30000 ms UDP
budgets below allow time to start terminals and are not the pure UDP defaults.

Readiness checks, expected output and negative cases are in [testing](testing.md#desktop-workflow-verification).

### Local

```bash
./build/glove mock
```

### Two-node TCP

```bash
# Terminal 1
./build/glove client --transport tcp --bind 127.0.0.1 --port 9000
# Terminal 2
./build/glove primary --transport tcp --peer 127.0.0.1 --port 9000
```

### Three-node TCP

```bash
# Terminal 1
./build/glove client --transport tcp --bind 127.0.0.1 --port 9000
# Terminal 2
./build/glove primary --transport tcp --bind 127.0.0.1 --listen-port 9001 --peer 127.0.0.1 --port 9000
# Terminal 3
./build/glove secondary --transport tcp --hand left --peer 127.0.0.1 --port 9001
```

### Three-node UDP

```bash
# Terminal 1
./build/glove client --transport udp --bind 127.0.0.1 --port 9000 --timeout-ms 30000
# Terminal 2
./build/glove primary --transport udp --bind 127.0.0.1 --listen-port 9001 --peer 127.0.0.1 --port 9000 --timeout-ms 30000
# Terminal 3
./build/glove secondary --transport udp --hand left --peer 127.0.0.1 --port 9001
```

### Two-node HTTP

```bash
# Terminal 1
./build/glove client --transport http --bind 127.0.0.1 --port 9000
# Terminal 2
./build/glove primary --transport http --peer 127.0.0.1 --port 9000
```

### TCP-to-HTTP relay

```bash
# Terminal 1
./build/glove client --transport http --bind 127.0.0.1 --port 9000
# Terminal 2
./build/glove primary --transport http --upstream-transport tcp --bind 127.0.0.1 --listen-port 9001 --peer 127.0.0.1 --port 9000
# Terminal 3
./build/glove secondary --transport tcp --hand left --peer 127.0.0.1 --port 9001
```

### UDP-to-HTTP relay

```bash
# Terminal 1
./build/glove client --transport http --bind 127.0.0.1 --port 9000
# Terminal 2
./build/glove primary --transport http --upstream-transport udp --bind 127.0.0.1 --listen-port 9001 --peer 127.0.0.1 --port 9000
# Terminal 3
./build/glove secondary --transport udp --hand left --peer 127.0.0.1 --port 9001
```

### Direct HTTP

```bash
# Terminal 1
./build/glove client --transport http --bind 127.0.0.1 --port 9000 --submission individual
# Terminal 2
./build/glove primary --transport http --peer 127.0.0.1 --port 9000 --submission individual
# Terminal 3 (may run before Terminal 2 once Client is ready)
./build/glove secondary --transport http --hand left --peer 127.0.0.1 --port 9000
```

For reversed assignment, add `--hand left` to Primary and change Secondary to
`--hand right`; keep modes, transports, and destinations unchanged. Combined
output remains physically left then right. In two-node modes only Primary's
hand option changes because no separate Secondary process exists.

After successful HTTP batch completion, stop Client with Ctrl-C/SIGTERM, or
select `--stay-open false` before launch for automatic completion exit. Restart
Client for each new run. The generic GET/POST examples above inspect or submit
to the running server; avoid injecting duplicate samples into a workflow run.

## Chord recognition CLI

The chord recognition executable retrieves the latest combined glove state from
the HTTP API and translates recognized ten-finger patterns into text for the
keyboard client.

### Build

```bash
make recognition
```

The executable is generated at `build/chord-detect`.

### Usage

```bash
./build/chord-detect --IP http://127.0.0.1:8000 --Latest-Index 5
```

| Flag | Meaning |
|---|---|
| `--IP` | HTTP API address, including host and port |
| `--Latest-Index` | Previously processed synchronization index; use 5 for initialization |

The detector requests the latest combined state from `/gloves`. Finger states
are processed in physical left-then-right order using the chord dictionary.

### Output contract

| Condition | stdout |
|---|---|
| Recognized chord at a new index | Index, one separator space, recognized text, newline |
| No available glove state | `NULL` |
| Index matches the previously processed index | `NULL` |
| Unrecognized chord | `NULL` |

Example recognized outputs:

```text
0 I
1 you
2 we
3 that
```

A recognized space at index 4 produces the exact bytes `34 20 20 0a`:
the index, separator space, literal space, and newline. No quotation marks or
additional word separators are inserted.

Indices wrap from 4 to 0. Repetition prevention compares the returned index
with `--Latest-Index`. The production CLI does not maintain a time-based debounce
state between invocations. Intermediate states may be missed because the API
exposes only the latest snapshot.

The standalone chord processor retains its time-based debounce implementation
for independent recognition testing.

See [team integration](integration.md#nikita--chord-recognition) and
[testing](testing.md) for integration behavior and verification.

## Sources

[Parser](../src/cli/parser.cpp), [main](../src/main.cpp), [Makefile](../Makefile),
[node defaults](../include/nodes/network.hpp), and [node architecture](architecture.md).
[Chord recognition CLI](../src/recognition/chord_detect_cli.cpp),
[chord detector](../src/recognition/chord_detector.cpp).

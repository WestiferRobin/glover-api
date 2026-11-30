# Testing and qualification

This guide covers test execution and evidence. [CLI](cli.md#concise-workflow-examples)
owns runnable desktop commands; [API](api.md) and [protocols](protocols.md) own contracts.
Physical ESP32, recognition and keyboard integration are not established by these tests.

## Commands and prerequisites

Native tests require a C++20 compiler, Make, Python 3, `lsof`, POSIX processes,
signals, pthreads and IPv4 loopback. macOS also needs selected Apple developer
tools and `xcrun`; Make selects the SDK. Python uses only the standard library,
and C++ dependencies are vendored. No hardware or external service is required.

From repository root:

```bash
make
make test-unit
make test-integration
make test
```

`make test-unit` builds/runs `build/test-unit`. Integration builds `build/glove`
and `build/test-transport` before Python discovery. `make test` runs both suites
sequentially, even with `make -j`; failures propagate as nonzero exits.
Run `make clean` before changing compiler/flags: Make does not track flag values.
Clean removes the three managed executables, not fixtures.

Focused streaming checks:

```bash
make
python3 -B -m unittest discover -s tests/integration -t tests -p 'test_http_stream.py' -v
```

Full Python discovery, after building the integration executables:

```bash
python3 -B -m unittest discover -s tests/integration -t tests -p 'test_*.py' -v
```

`-B` avoids source-tree bytecode. Keep package markers and `test_*.py` names so
discovery includes all eight modules. A missing prerequisite is not a skipped test.

## Chord recognition testing

Build the recognition executable and run the recognition unit tests
from the repository root:

```bash
make recognition
make test-recognition
```

The recognition unit tests include:

- 6 chord detector tests covering known words, literal space,
  and unrecognized finger combinations.
- 9 chord processor tests covering debounce, stable recognition,
  repetition prevention, finger release, and processor reset.

Run the focused HTTP recognition integration tests:

```bash
make all
python3 -B -m unittest discover -s tests/integration -t tests -p 'test_recognition.py' -v
```

The six integration tests cover:

- Empty glove state.
- Duplicate synchronization index.
- Known chord recognition.
- Literal space output.
- Unknown chord handling.
- Index rollover from 4 to 0.

All 15 recognition unit tests and 6 HTTP recognition integration
tests passed during local development.

The production recognition CLI uses synchronization indices rather
than persistent time-based debounce. Physical hardware and complete
keyboard integration still require separate verification.

## Test inventory and ownership

| Suite / path | Responsibility |
|---|---|
| `tests/unit/` | 485 cases: models, mock fixtures, text/JSON codecs, HTTP session helpers, envelopes, framing, parser; no network sockets |
| `integration/transport/test_tcp.py` | TCP framing, EOF, failures and lifecycle |
| `integration/transport/test_udp.py` | Datagrams, bounds, receive deadlines |
| `integration/transport/test_http.py` | Generic HTTP transport, statuses and shutdown |
| `integration/test_http_api.py` | Finite API validation, pairing, mapping, completion and concurrency |
| `integration/test_http_stream.py` | 17 streaming methods: replacement, rollover, concurrency, idle and lifecycle |
| `integration/test_cli.py` | Executable dispatch, diagnostics and exits |
| `integration/test_workflows.py` | Seven network workflows × two Primary hands; relay failures and cleanup |
| `tests/deployment/qualify.sh` | 13 real Docker/installer qualification groups, separate from `make test` |

Integration paths above are under `tests/`. There are **123 Python methods**;
parameterized subtests are not counted separately. Current total is **608**.
The original 463 unit + 106 integration = 569 cases remain; additions are 22
parser cases and 17 streaming methods. Deployment groups are not added to 608.

`transport_driver.cpp` invokes actual transport wrappers, not a second glove API.
`support.py` supervises owned processes and readiness. Tests check exact output
and every participating process exit; Client success alone does not prove relay success.
The C++ runner reports named PASS/FAIL cases, keeps assertions active under `NDEBUG`,
and continues through unrelated cases after a failure.

### Fixtures and isolation

[expected_mock.txt](../tests/fixtures/expected_mock.txt) is the independent,
five-line expected-output oracle. Production inputs remain in `mockSamples()`;
unit tests check their values and formatting against the oracle. Do not generate
expected values using the serializer being tested or create another copy of the
mock definitions. Keep small malformed/asymmetric inputs beside their tests.

The unit executable receives an absolute fixture-directory argument from Make.
Python resolves paths from `Path(__file__).resolve()`. Every network test owns
fresh processes and available loopback ports; completed HTTP sessions are not
reused across independent tests. Port discovery has a small bind race, so tests
run sequentially and report collisions rather than retry correctness assertions.
TCP/UDP readiness uses PID-scoped `lsof`, never a TCP connection that would consume
the single accepted session. HTTP uses health polling or the driver's readiness
notification. Cleanup terminates/reaps only owned children; tests also verify
socket release and actual port reuse. Normal TCP `TIME_WAIT` is not an orphaned
listener.

### Adding a unit test

Add a named case inside the appropriate existing suite function, for example
inside `test::glove(Runner& runner)` in `tests/unit/glove/test_glove.cpp`:

```cpp
runner.run("Glove_ThumbCanBeCleared", [] {
    ::glove::Glove glove(::glove::Hand::Right, ::glove::GloveRole::Primary);
    glove.setFinger(::glove::Finger::Thumb, true);
    test::equal(glove.getFinger(::glove::Finger::Thumb), true);
    glove.setFinger(::glove::Finger::Thumb, false);
    test::equal(glove.getFinger(::glove::Finger::Thumb), false);
});
```

Use `test::equal(actual, expected)`, `test::check(condition, description)`, and
`test::throws<std::invalid_argument>(operation)` as appropriate. Use independent
literal expectations, not only encoder/decoder round trips. For a new component
file, add its source to `UNIT_SOURCES` in Makefile, declare its suite in
`test_support.hpp`, and invoke it from `test_main.cpp`. Include its required
production headers; do not add a second `main()`.

### Adding an integration test

Add a `test_` method to the appropriate existing `NetworkTest` subclass. This
example uses the actual support API and checks exact CLI failure behavior:

```python
from integration.support import GLOVE, NetworkTest


class ExampleCliTests(NetworkTest):
    def test_incomplete_http_get_arguments(self):
        process = self.start(GLOVE, "http", "get").wait(expected=1)
        self.assertEqual(process.stdout, b"")
        self.assertEqual(process.stderr, b"Error: Missing required HTTP option: --host\n")
```

In the repository, put this method in the existing CLI class rather than creating
an example-only module. Use `self.start`/`self.driver` for owned children and the
existing readiness helpers for listeners. Keep endpoint and workflow assertions
in their owning modules. Do not add shell-based process launchers, fixed ports,
fixed readiness sleeps, or automatic assertion retries.

Every new behavior should have an appropriate automated test: sensor conversion,
recognition, and keyboard translation belong in deterministic unit tests;
ESP32 communication and a keyboard adapter need integration tests. A physical
hardware demonstration must be separately identified and opt-in unless the team
explicitly changes the default suite's hardware-independent contract. Create
new directories only when the corresponding modules exist.

### Diagnosing failures

- C++ FAIL lines identify the named case, source location, and mismatched values
  or exception category. Assertions remain active in release-style builds.
- Python failures identify the test/subtest and assertion. Process failures add
  the command, PID, exit status, captured stdout and stderr, and expected exit.
- HTTP status mismatches include the request and response where asserted. Generic
  HTTP CLI responses can exit 0 for 4xx/5xx; node senders require HTTP 204.
- Readiness/process/request timeouts are bounded. Check the captured diagnostic,
  receiver startup, and configured session budget before changing a deadline.
- A bind collision is not evidence of a protocol failure. Inspect the owner using
  `lsof`; never kill unrelated processes or mask the failure with blind retries.
- Cleanup failures are test failures. Look for an unreaped child or owned socket;
  do not confuse `TIME_WAIT` with an active TCP listener.

Reproduce with the matching Make target, then run `make test` after correcting
the cause. A repeatable production defect needs its own reviewed fix; do not
weaken expected output or statuses to obtain a passing suite.

## Canonical output

The five samples at indices 0–4 are defined once in `mockSamples()` in
[src/mock.cpp](../src/mock.cpp). Expected combined stdout is:

```text
[1,0,0,0,0,0,0,0,0,1]
[0,1,0,0,0,0,0,0,1,0]
[0,0,1,0,0,0,0,1,0,0]
[1,0,1,0,0,0,0,0,1,0]
[1,1,1,1,1,1,1,1,1,1]
```

Each line ends with a newline. Left storage is pinky/ring/middle/index/thumb;
right storage is thumb/index/middle/ring/pinky. Combined output concatenates
left then right without reversal. Role assignment changes which process owns
which physical hand, not these values or their order. Receivers validate state
shape; they do not compare submitted values to this oracle.

## Desktop workflow verification

Use [CLI examples](cli.md#concise-workflow-examples) one scenario at a time with
fresh processes. The examples use finite HTTP mode. Start Client, then relay
Primary if present, then Secondary. Direct HTTP allows either sender first.
Use separate terminals; listeners block. Ports are 9000 for Client and 9001
for relay input. Explicit receive budgets must allow time to launch senders.

| CLI scenario | Primary right | Primary left | Expected completion |
|---|---|---|---|
| [Two-node TCP](cli.md#two-node-tcp) | Default | Add `--hand left` to Primary | Five expected frames; Client accepts clean EOF without enforcing count |
| [Three-node TCP](cli.md#three-node-tcp) | Secondary left | Primary left, Secondary right | Five hand frames plus clean upstream EOF |
| [Three-node UDP](cli.md#three-node-udp) | Secondary left | Primary left, Secondary right | Five unique indices within deadline |
| [Two-node HTTP](cli.md#two-node-http) | Default | Add `--hand left` to Primary | Five accepted combined samples |
| [TCP-to-HTTP](cli.md#tcp-to-http-relay) | Secondary left | Primary left, Secondary right | HTTP acceptance plus five upstream frames and EOF |
| [UDP-to-HTTP](cli.md#udp-to-http-relay) | Secondary left | Primary left, Secondary right | HTTP acceptance plus five unique upstream indices |
| [Direct HTTP](cli.md#direct-http) | Primary right, Secondary left | Primary left, Secondary right | Both roles at every index |

Both-hand variants keep all other flags unchanged. These are fourteen runnable
combinations, plus local simulation (`./build/glove`, `mock`, or bare `primary`).
Local CLI does not accept a hand flag; reverse-hand coverage is through network workflows.

### Readiness, output and shutdown

HTTP announces its listening address on stderr. TCP/UDP receivers are silent;
inspect the relevant socket without connecting to the single-client TCP listener:

```bash
lsof -nP -i4TCP:9000 -sTCP:LISTEN
lsof -nP -i4TCP:9001 -sTCP:LISTEN
lsof -nP -i4UDP:9000
lsof -nP -i4UDP:9001
```

Check only the matching transport/hop and verify the owning process. After each
process finishes, immediately run `echo $?`. Successful senders are silent;
receiving Client output must match [canonical output](#canonical-output).

Finite HTTP Client prints once after all five pairs, then remains open by default.
Inspect health, combined and role views: all return 200 after completion, with
state index 4 and the selected physical mapping. Before POSTs, health is 200 and
state views are empty 204. In individual mode, a role view can be available before
its partner and before a combined pair. [API](api.md) defines exact responses.

Stop completed HTTP Client with Ctrl-C/SIGTERM: expect exit 0. Stop an incomplete
finite session: expect exit 1 and missing indices. `--stay-open false` exits 0
automatically after completion. Streaming has a different lifecycle below.
TCP/UDP interruption has no equivalent graceful exit-0 contract.

After shutdown, check sockets are closed, then rerun on the same ports and verify
fresh empty HTTP state. `lsof` with no match normally exits 1; TCP `TIME_WAIT` is
not a leaked listener. Never stop unrelated owners to obtain a passing test.

### Negative checks

Automated modules below exercise production code. Use their focused failures
and captured diagnostics rather than maintaining another manual test harness.
For manual HTTP inspection, `curl -i` shows status; curl without `--fail` and the
generic Glover HTTP CLI can exit 0 for HTTP errors. Inspect status separately.

| Case | Expected result | Coverage |
|---|---|---|
| Malformed/missing/extra/duplicate JSON fields; invalid types, index or arrays | 400; state unchanged | `test_http_api.py`, `test_http_stream.py` |
| Wrong mode or conflicting physical mapping | 409; state unchanged | API and streaming modules |
| Repeated finite slot | 409; streaming repeats instead return 204 | API and streaming modules |
| Unsupported media type | 415 | API and streaming modules |
| Unknown route / unsupported method | 404 / 405 with Allow | API/HTTP transport modules |
| HTTP session incomplete at timeout/shutdown | Exit 1, no partial batch | API/workflow modules |
| TCP malformed state or unterminated frame | Exit 1 | TCP transport/workflow modules |
| TCP relay early EOF or sixth frame | Relay exit 1; Client may already have output | Workflow module |
| UDP malformed/duplicate/missing index | Exit 1, no partial Client batch | UDP transport/workflow modules |
| Sender connection/bind failure | Nonzero; existing listener preserved | Transport/workflow/streaming modules |

The removed `/test` route remains a negative compatibility check, not an API.
A TCP relay still needs clean EOF after five frames; UDP has no delivery guarantee.
See [protocols](protocols.md) for exact injected bytes and framing rules.

## Streaming verification

The focused command above runs [test_http_stream.py](../tests/integration/test_http_stream.py).
Coverage includes all empty views, closed stdin, first acceptance at every index
with both hands, ordered 0–4→0, index-4 visibility and repeated non-consuming GETs.
A 500-distinct-payload check spans 100 cycles and verifies all three views after
updates. Repeated/skipped/backward sequences, identical retries and delayed
payloads exercise the documented provisional policy, not proof of producer age.

Concurrent GET/POST and valid/invalid POST races must expose complete snapshots
and preserve accepted state on rejection. Idle verification waits 32 seconds
without HTTP traffic, then checks health and a new POST. Reconnection, same-port
restart, empty state, bind failure, and SIGINT/SIGTERM at 0/1/15 samples are checked.
Normal stream shutdown exits 0; no five-line batch is produced. Explicit
`--stream false` retains finite behavior. These bounded checks establish neither
infinite runtime nor delivery of every transition to recognition.

## Docker qualification

```bash
bash tests/deployment/qualify.sh
```

Requires Bash, Docker installed/running, Python 3, curl, Git, standard Unix tools,
network access for images/packages and free host port **8000**. The script refuses
an occupied port before building. It owns UUID-named images/containers and isolated
installation folders; it does not replace a user's running Glover service.

The 13 groups cover:

- Actual Linux source image build, production CMD, runtime libraries and non-root user.
- Detached execution, host port 8000, read-only root/application, writable tmpfs,
  2 GiB memory, two CPUs, and no source bind mount or persistent volume.
- Health/empty views, 32-second inactivity, POST/GET, role views, rollover,
  500 POSTs across 100 cycles and invalid-request preservation.
- Duplicate launcher, missing image, occupied port, failed application and failed
  readiness; unrelated owners remain untouched.
- A `docker wait` observer records exit 0 before automatic removal; empty,
  one-sample and repeated-cycle shutdown, restart and port reuse are checked.
- Real installer source/ref selection, repeats, paths with spaces, corrupt or
  incomplete retained source, upgrades preserving the running old image,
  fetch/build failure preservation, unchanged shell files and scoped cleanup.

Installer tests create commits only inside a temporary Git fixture, permitting
qualification before publication. Missing-command and unavailable-Docker checks
use controlled doubles; other deployment checks use real Docker execution.
Failures return nonzero and cleanup runs on success or failure. No global prune
is performed. Public installer verification must wait for publication.

## Continuous integration

[Workflow](../.github/workflows/tests.yml) runs on all branch pushes and pull
requests, without path filters; tag-only pushes are not configured.

| Job | Commands / prerequisites | Timeout |
|---|---|---|
| macOS (`macos-15`) | Check `c++ make python3 lsof xcrun`, print versions; `make test` | 15 min |
| Linux (`ubuntu-24.04`) | Install `g++ make python3 lsof curl git`, report Docker; `make test`; `./tests/deployment/qualify.sh` | 25 min |

Both use checkout `v7.0.1`, read-only contents permission and disabled persisted
credentials. Linux needs the runner's Docker daemon. No user secrets, registry
publication, retries or continue-on-error are configured. Local YAML validation
is not hosted execution; both jobs must pass on the published candidate.

## Verification evidence

Approved-architecture candidate certification on November 28, 2026 used the uncommitted
delivery based on `2daa09c578ae71f2c18f2f83c19dc983e439f388`.
macOS: 27.2.1 ARM64, Apple Clang 21.0.0, Python 3.12. Linux: Debian Bookworm
ARM64, GCC 12.2.0, Make 4.3, Python 3.11.2. Docker Desktop 4.100.1 / Engine 29.9.3.

| Verification | Recorded result |
|---|---|
| Original baseline | 463 C++ + 106 Python = 569, retained |
| Current native full regression, two runs | 485 + 123 = 608 each; zero failed/skipped; 78.417 s and 78.711 s |
| Complete Linux ARM64 regression | 485 unit + 123 integration passed; Python execution 132.024 s |
| Independent headers | All 23 production headers and the test support header passed |
| Desktop workflow combinations | All 14 passed natively and on Linux |
| Sustained native streaming | 500/500 POSTs and 1,500/1,500 GET views; 100 cycles, 99 rollovers; 2.228 s loop |
| Sustained Docker streaming | Same counts, zero failures; 11.428 s loop |
| Real Docker/installer qualification | All 13 groups passed in 107.28 s including scoped cleanup |
| Frozen contracts and operation | Exact POST/GET and role views passed natively and in Docker; installer, launch, rollover, stop and cleanup qualified |
| [Historical PR #1 hosted CI](https://github.com/WestiferRobin/glover-api/actions/runs/43531557428) | Passed original 569 tests on baseline SHA above |
| Current-candidate hosted CI / public installer | Pending publication; historical green is not current certification |
| Physical ESP32, recognition, keyboard | Unverified |
| Linux AMD64 / Windows | Unverified |

Timings are bounded local observations, not throughput or platform guarantees.
Detailed execution transcripts belong in the delivery review; ignored local logs
are not required to use this guide. Final hosted checks must identify the exact
published revision. Producer retry/order and recognition polling assumptions
remain [pending team confirmation](integration.md#integration-readiness-and-remaining-decisions).

## Troubleshooting

| Symptom | Action |
|---|---|
| Missing compiler, Python or lsof | Install prerequisites; do not skip affected tests |
| Address in use / connection refused | Inspect owner and endpoint; start receivers first; do not kill unrelated processes |
| Secondary cannot reach relay | Check upstream port 9001, not only Client port 9000 |
| Wrong-hand / submission conflict | Use opposite hands and matching combined/individual mode |
| Duplicate finite sample / retained old finite state | Start a fresh session; do not apply this rule to streaming |
| POST 204 but no finite batch | All five complete pairs are required; individual acceptance may be only one hand |
| UDP timeout | Check packet delivery and total receive budget; restart the scenario |
| TCP relay waits after five | Upstream must close cleanly; TCP has no session timeout |
| HTTP 415 | Set `Content-Type: application/json` |
| Streaming old/missing transitions | Review producer ordering and snapshot polling limits in API |

Use [README troubleshooting](../README.md#troubleshooting) for Docker operation.
A reproducible production defect needs a reviewed fix; do not weaken assertions,
blindly retry correctness failures or indiscriminately increase timeouts.

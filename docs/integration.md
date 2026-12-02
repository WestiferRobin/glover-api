# Team integration

Skyler's final task specification selects a portable HTTP server receiving
combined Primary ESP32 POSTs and exposing state through GET, with indices reused
modulo five and unchanged JSON formats. This document connects the team's
components to that implemented interface. [API](api.md) owns the schemas;
[README](../README.md#installation) owns installation and operations;
[architecture](architecture.md) and [protocols](protocols.md) describe internals.

[Skyler](#skyler--sensors-and-team-integration) · [Esteban](#esteban--esp32-communication) ·
[Nikita](#nikita--chord-recognition) · [Eduardo](#eduardo--keyboard-output) ·
[Wesley](#wesley--api-and-deployment)

## End-to-end boundary

Secondary ESP32 → Primary ESP32 → combined HTTP POST → Glover API on the host's
port 8000 → HTTP GET → Nikita's recognition → Eduardo's keyboard component.
The recognition-to-keyboard interface uses the chord-detect CLI.
Initial software integration with the keyboard client has been verified through dry-run testing.
Physical integration has not been verified. The API implements storage and retrieval, not acquisition,
calibration, recognition, or keyboard events.

Desktop models, fixtures, TCP/UDP/HTTP nodes and seven communication workflows
remain available for independent development. Production runs only the combined
streaming HTTP Client. Desktop Primary/Secondary processes still send fixtures;
they are not ESP32 firmware or hardware input adapters.

## Role, hand, and finger-state contract

Primary/Secondary are communication roles; Left/Right are physical hands.
Production examples use Primary right and Secondary left. The API also supports
Primary left and Secondary right. The first accepted POST fixes this mapping
until restart; it cannot change within the running process.

Logical values are integer 0 (inactive) or 1 (active) in JSON. Raw readings,
sensor units, and thresholds are not defined by the API. Left array order is
**pinky, ring, middle, index, thumb**; right is **thumb, index, middle, ring,
pinky**. Combined ten-finger state is left five followed by right five. Never
reverse arrays when changing Primary's physical hand. See [finger ordering](architecture.md#finger-ordering).

## Skyler — sensors and team integration

Skyler owns sensor work, thresholds, calibration, and team integration. Convert
readings to the logical values and physical slots above before transmission.
This repository supplies the destination models and API; it does not implement
that conversion algorithm, GPIO selection, or calibration storage.

Follow the [README quick start](../README.md#installation), then run
`curl -i http://localhost:8000/health` for deployment availability and
`curl -i http://localhost:8000/gloves` to inspect the current ten-finger snapshot.
A 200 health response is independent of hardware; a 204 glove response means no
sample yet. Use the smoke sequence below to separate server readiness from
physical acquisition. Confirm finger mapping using known physical activations.

## Esteban — ESP32 communication

Send to `http://<computer-LAN-IPv4>:8000/gloves` using POST and
`Content-Type: application/json`. Replace the address with the host computer's
reachable LAN IPv4, not ESP32 localhost. See [network setup](../README.md#running-the-api)
for interface discovery, firewall and Wi-Fi isolation checks. Wi-Fi provisioning
and discovery are external firmware responsibilities.

The exact combined body is:

```json
{
  "role": "primary",
  "hand": "right",
  "index": 4,
  "left": [0, 0, 1, 0, 0],
  "right": [0, 1, 0, 0, 0]
}
```

`hand` identifies Primary's physical hand; both arrays always keep their physical
meaning. `role` must be `primary`. Index is an integer 0–4; each array contains
exactly five integer binary values. Follow the specified producer sequence:

```cpp
i = (i + 1) % 5;
```

A successful POST returns **204 with no body**. It confirms only memory acceptance.
400 indicates invalid fields/types/ranges or a query on POST; 409 indicates a
valid individual shape in combined mode or a changed hand mapping; 415 indicates
unsupported content type. Streaming accepts valid repeated indices with 204.
See [API validation](api.md#json-validation) for all validation and error rules.

**Unconfirmed producer assumption:** keep one POST outstanding and settle its
acknowledgment/retry before advancing to another sample. The server does not
enforce this ordering. Concurrent commits, skipped/backwards indices, and
retries all replace current state. A lost acknowledgment may follow acceptance;
a delayed old retry can overwrite a later sensor state. Modulo-five values have
no generation identifier, so the API cannot detect that age difference. Esteban
must confirm actual sequencing, retry limits, reconnect behavior, and combined
hand synchronization with Nikita/Wesley. No firmware changes are delivered here.

## Nikita — chord recognition

On the same computer, request `GET http://localhost:8000/gloves`:

```bash
curl -i http://localhost:8000/gloves
```

Before the first sample, expect **204** and do not JSON-decode its empty body.
After the example POST, expect **200** with exactly:

```json
{"index":4,"left":[0,0,1,0,0],"right":[0,1,0,0,0]}
```

Use physical ordering above. Index wraps 4→0 and repeats across cycles; it is
not a unique event ID, timestamp, or absolute freshness indicator. GET returns
a snapshot and neither acknowledges nor consumes it. Multiple POSTs between
polls can hide intermediate transitions. Repeated GETs can return the same state.
No exactly-once delivery or delivery of every finger transition is promised.

**Confirmed recognition approach:** Skyler approved latest-state polling
and confirmed that missing intermediate states is acceptable. The hardware
synchronization index is intended to update only when the glove state changes.

The recognition CLI compares the index returned by the HTTP API with
the latest index supplied by the keyboard client. Matching indices return
`NULL`, preventing repeated output for an unchanged state.

The production CLI uses index-based repetition prevention rather than
persistent time-based debounce. The standalone chord processor retains
time-based debounce for independent testing.

Build and run the recognition executable:

```bash
make recognition
./build/chord-detect --IP http://127.0.0.1:8000 --Latest-Index 5
```

Recognized chords return the synchronization index followed by one
separator space and the recognized text. Empty states, duplicate indices,
and unrecognized chords return `NULL`.

See [CLI documentation](cli.md#chord-recognition-cli) and
[testing](testing.md#chord-recognition-testing) for usage and verification.

### Documented dictionary

The original project README recorded an agreed dictionary of 20 words
and one literal space. The runtime recognition implementation is located
in `src/recognition/chord_detector.cpp`.

Compact bit strings below are dictionary notation, not TCP/UDP payload syntax.

| Physical ten-finger pattern | Documented result |
|---|---|
| 1000000001 | I |
| 0100000010 | you |
| 0010000100 | we |
| 0001001000 | they |
| 0000110000 | it |
| 1100000001 | this |
| 1010000010 | that |
| 1001000100 | can |
| 1000110000 | will |
| 0110000001 | is |
| 0101000010 | not |
| 0100110000 | and |
| 0011000001 | help |
| 0010110000 | make |
| 0010001010 | test |
| 0001100001 | use |
| 0001001100 | work |
| 1110000001 | project |
| 1101000010 | system |
| 1100110000 | now |
| 1111111111 | One literal space |

All-zero and unrecognized finger combinations return `NULL`.
Repeated synchronization indices also return `NULL`.
Recognized words are returned without automatic word separators.
The all-one pattern produces one literal space.

Dictionary maintenance ownership remains subject to team confirmation.
This table is the canonical documentation of those mappings.

## Eduardo — keyboard output

Glover API supplies glove states to recognition. Nikita's component supplies
recognized output to Eduardo through the team's separate agreed interface.
There is no recognized-word or keyboard-event HTTP endpoint. The API does not
inject keyboard events. Finite Client prints state batches; streaming Client
exposes snapshots without per-sample stdout.

The keyboard client invokes the recognition executable with the HTTP API
address and the previously processed synchronization index.

The recognition CLI returns either `NULL` or an index followed by one
separator space and the recognized text.

Example output:

```text
0 I
1 you
2 we
3 that
```

A recognized space at index 4 produces the exact bytes `34 20 20 0a`.
Quotation marks are not included in the production CLI output.

Initial dry-run testing confirmed that the keyboard client can receive
recognized text from the recognition executable. Complete keyboard
behavior, OS permissions, error handling, and physical hardware
integration require further verification.

### Provisional decoded-results example

[examples/decoded_results.txt](../examples/decoded_results.txt) contains:

```text
"I"
"you"
"we"
"that"
" "
```

This file is not read by the running application and is not Client stdout. Its
provisional convention is five UTF-8 records: remove outer quotes and line
endings, preserve the interior, and add no separators. The last record contains
one literal space. Concatenation gives `Iyouwethat `, including the trailing
space. There are no escapes or embedded quotes. This is a historical standalone
example for independent development. The production recognition CLI uses indexed,
unquoted text output instead of this quoted-record format.

## Wesley — API and deployment

Delivered locally: HTTP server and JSON validation, desktop networking and CLI,
combined streaming, Docker packaging, installer, launcher, automated regressions,
real deployment qualification, and deployment documentation. Production source
is in `src/`, public headers in `include/`, dependencies in `third_party/`, and
tests in `tests/`. [Testing evidence](testing.md#verification-evidence)
distinguishes completed local checks from pending hosted CI and publication.

Physical ESP32 integration and end-to-end recognition/keyboard verification are
pending. Wesley's API responsibility does not settle other components' algorithms
or approve the provisional producer/consumer assumptions.

## Connecting the team components

Use the [README smoke sequence](../README.md#http-api) on a fresh server without
another producer. Then connect the Primary ESP32 through the LAN endpoint and
inspect known physical activations before connecting recognition. If changing
Primary's hand from the mock example, stop/relaunch first to reset mapping.
HTTP API-to-recognition integration has passed six automated integration
tests. Initial recognition-to-keyboard dry-run testing has also succeeded.
Physical hardware and complete end-to-end keyboard verification remain pending.

## Integration readiness and remaining decisions

| Boundary | Established | Still needs confirmation/verification |
|---|---|---|
| API deployment | Combined streaming on HTTP port 8000; Docker/Linux ARM64 qualified | Publication and final hosted CI; physical LAN connectivity |
| Sensors (Skyler) | Logical binary destination and physical ordering | Raw readings, calibration, cadence, invalid/missing readings |
| Communication (Esteban) | Primary combined POST; modulo-five reuse | Actual firmware behavior, one outstanding POST, retries/reconnects, hand synchronization |
| Recognition (Nikita) | Runtime chord dictionary, HTTP recognition CLI, index-based repetition prevention, 21 passing recognition tests | Physical hardware verification, polling cadence, dictionary maintenance ownership |
| Keyboard (Eduardo) | Indexed recognition output and initial keyboard client dry-run verification | Complete keyboard integration, OS permissions, and error handling |
| Shared changes (Wesley and affected owners) | Canonical docs and regression suite | Review of interface changes and final hardware acceptance |

The production HTTP topology and rollover requirement are selected by Skyler's
specification. Skyler approved latest-state polling and acceptable missed intermediate
states. Actual hardware index behavior, polling cadence, and exceptional
ordering still require verification.
Desktop individual HTTP and finite TCP/UDP workflows retain their own lifecycle.

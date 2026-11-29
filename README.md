# Glover API

## Overview

Glover API receives combined glove states from the Primary ESP32 and exposes the
current snapshot through HTTP GET for the SDSU CS 576 stenography gloves project.
Production runs as one Docker HTTP server on **port 8000**. Calibration,
recognition and keyboard output are separate team components.

Native mock simulation and TCP/UDP/HTTP desktop workflows remain available.
**Publication pending:** remote master does not yet contain the delivery files.
Use the current working checkout now; remote commands below apply after publication.

## Prerequisites

Docker installed and running; Bash, Git, curl, standard Unix utilities; network
access for source/images/packages; and free host port 8000. Check `docker info`.
Docker compiles C++ internally; no host compiler is needed.

Local qualification covers macOS ARM64 with Docker Desktop and Debian Linux
ARM64. Linux AMD64, Windows and physical ESP32 integration are unverified.
Hosted checks for this delivery remain pending publication.

## Installation

### Installer — after publication

```bash
bash -o pipefail -c \
  'curl -fsSL https://raw.githubusercontent.com/WestiferRobin/glover-api/master/install.sh | bash'
```

Files are installed under `${XDG_DATA_HOME:-$HOME/.local/share}/glover-api`.
The installer retains `source-<SHA>` and `glover-api:<SHA>`, installs `launcher.sh`,
and updates `glover-api:local`. It prints the resolved source SHA. It does not
edit `.bashrc`, `.zshrc`, or PATH; repeat installs create no duplicate entries.
Modified or incomplete retained source is refused rather than overwritten.

### Manual source build

From the current working checkout:

```bash
docker build -t glover-api:local .
```

For a fresh checkout, **after publication**:

```bash
git clone https://github.com/WestiferRobin/glover-api.git
cd glover-api
git checkout REPLACE_WITH_PUBLISHED_COMMIT_SHA
docker build -t glover-api:local .
```

### Optional: inspect and pin the installer

After publication, replace the placeholder with a published full SHA:

```bash
glover_ref='REPLACE_WITH_PUBLISHED_COMMIT_SHA'
curl -fsSL "https://raw.githubusercontent.com/WestiferRobin/glover-api/$glover_ref/install.sh" -o glover-install.sh
less glover-install.sh
bash glover-install.sh "$glover_ref"
rm -- glover-install.sh
```

The argument also accepts a branch or tag; no argument uses mutable `master`.
A source SHA does not pin mutable Debian base images or packages.

## Running the API

For an installer-based installation:

```bash
cd "${XDG_DATA_HOME:-$HOME/.local/share}/glover-api"
./launcher.sh
```

For a source build, run `./launcher.sh` from the repository root. It checks health
and returns the terminal; the container runs detached without hardware, mocks or
terminal input. No automatic restart policy is configured.

| Default | Value |
|---|---|
| Image / container | `glover-api:local` / `glover-api` |
| Bind / published port | `0.0.0.0:8000` / host `8000` → container `8000` |
| Runtime | Non-root `glover:glover`; combined HTTP streaming |
| Filesystem | Read-only root; writable tmpfs `/tmp`; no persistent sample volume |
| Limits / removal | 2 GiB memory; 2 CPUs; automatic removal (`--rm`) |

Local applications use `http://localhost:8000`. ESP32 must use
`http://<computer-LAN-IPv4>:8000`, not its own localhost. Find the computer's LAN
IPv4 in its active connection settings. On macOS, inspect `route -n get default`
and `ifconfig`; on Linux, use `ip -4 address show scope global`. Choose the
reachable LAN interface, not loopback, Docker's bridge or an unrelated VPN.

Use a trusted LAN: the API has **no authentication or TLS**. Firewalls must permit
TCP 8000; Wi-Fi client isolation can block access. Readiness does not prove hardware connectivity.

```bash
docker ps
docker port glover-api
docker logs glover-api
```

### Troubleshooting

Check `docker info` if Docker is unavailable. For a missing image, install or
build it. For an existing container, inspect `docker ps -a` and its logs before
stopping it; the launcher preserves it. For an occupied port, inspect
`lsof -nP -iTCP:8000 -sTCP:LISTEN` and Docker mappings without killing unrelated
processes. Failed startup prints available logs and cleans up its own container.

## HTTP API

Check health and initially empty state:

```bash
curl -i http://localhost:8000/health
curl -i http://localhost:8000/gloves
```

Health returns **200** with `{"status":"ok"}`. Before an accepted sample, glove
GET returns **204 with no body**; do not parse it as JSON.

Submit index 4 and retrieve it:

```bash
curl -i -H 'Content-Type: application/json' \
  --data '{"role":"primary","hand":"right","index":4,"left":[0,0,1,0,0],"right":[0,1,0,0,0]}' \
  http://localhost:8000/gloves
curl -i http://localhost:8000/gloves
```

POST returns **204**, confirming in-memory acceptance, not recognition or keyboard
processing. GET returns **200**:

```json
{"index":4,"left":[0,0,1,0,0],"right":[0,1,0,0,0]}
```

Reuse index 0 with different values:

```bash
curl -i -H 'Content-Type: application/json' \
  --data '{"role":"primary","hand":"right","index":0,"left":[0,1,1,1,0],"right":[0,0,1,1,1]}' \
  http://localhost:8000/gloves
curl -i http://localhost:8000/gloves
```

The new GET response is:

```json
{"index":0,"left":[0,1,1,1,0],"right":[0,0,1,1,1]}
```

Indices repeat 0–4 (`i = (i + 1) % 5`). Each accepted streaming POST atomically
replaces obsolete state; index 4 stays visible until the next accepted update.
GET never consumes samples; there is no `/clear` endpoint.

Arrays contain five integer 0/1 values. Left order: pinky, ring, middle, index,
thumb. Right order: thumb, index, middle, ring, pinky. `hand` identifies Primary;
the first accepted POST fixes the role/hand mapping until restart.
Role views use `/gloves?role=primary` and `/gloves?role=secondary`.

Common errors: **400** invalid request, **409** mode/mapping or closed-session
conflict, **415** unsupported content type. See [API](docs/api.md) for complete rules.

**Pending team confirmation:** latest committed arrival wins, including repeated,
skipped, backward or delayed requests. Polling can miss transitions; indices do
not identify absolute age or unique events. Confirm producer retries/order and
recognition polling sufficiency. Old or missing samples can reflect these limits.

## Stopping the API

```bash
docker stop glover-api
```

SIGTERM stops the server; the container is automatically removed and state is
lost. The image remains. Run `./launcher.sh` again to start empty.

## Updating and Uninstalling

### Update

After publication, rerun an installation command above for the desired revision.
It builds the replacement before updating `glover-api:local`; the running
container keeps its original image. Then switch explicitly:

```bash
docker stop glover-api
cd "${XDG_DATA_HOME:-$HOME/.local/share}/glover-api"
./launcher.sh
curl -i http://localhost:8000/health
curl -i http://localhost:8000/gloves
```

Expect health 200 and state 204 until a new POST. Source-build users update their
checkout and rebuild before stopping/relaunching. Old source directories and SHA
tags remain. Failed fetch/build preserves the working alias and launcher.
To select a retained image, stop the container and run
`GLOVER_IMAGE=glover-api:REPLACE_WITH_OLD_SHA ./launcher.sh`; use that revision's
retained launcher if its requirements differ. There is no automatic service rollback.

### Uninstall and temporary files

Stop the container if running. Remove the alias, then inspect and remove only
unwanted Glover version tags:

```bash
docker stop glover-api
docker image rm glover-api:local
docker image ls glover-api
docker image rm glover-api:REPLACE_WITH_EXACT_SHA
```

To delete the installed launcher, retained source and staging files, preserve any
wanted edits and ensure no installer is active. This removes only the exact
installation directory, not a separate manual checkout:

```bash
glover_install_dir="${XDG_DATA_HOME:-$HOME/.local/share}/glover-api"
printf 'Removing: %s\n' "$glover_install_dir"
rm -rf -- "$glover_install_dir"
```

Normal installer exit removes staging, temporary image tags and its lock. After
an abrupt interruption, inspect the installation folder and `docker image ls
glover-api`. Only when no installer is active, remove the exact abandoned entries
(replace placeholders); do not treat retained `source-<SHA>` as temporary data:

```bash
glover_install_dir="${XDG_DATA_HOME:-$HOME/.local/share}/glover-api"
rm -rf -- "$glover_install_dir/.install.REPLACE_WITH_EXACT_SUFFIX"
docker image rm glover-api:install-REPLACE_WITH_EXACT_SUFFIX
rmdir "$glover_install_dir/.install-lock"
```

Do not force removal of images used by other containers or use global Docker prune.

## Development and Testing

Native development requires C++20, Make, POSIX sockets/pthreads and a Unix-like
shell. macOS needs selected Apple developer tools and `xcrun`. Integration tests
also need Python 3 and `lsof`; dependencies are vendored.

```bash
make
./build/glove mock
./build/glove --help
make test
```

Individual suites: `make test-unit`, `make test-integration`. Deployment check:
`bash tests/deployment/qualify.sh` with Docker running and port 8000 free.
Current coverage: **485 unit + 123 integration = 608 tests**, including seven
network workflows with both hands (14 combinations). Docker qualification is separate.
See [testing](docs/testing.md) for commands and evidence.

Source is in `src/`; headers in `include/`; tests in `tests/`. Nodes, JSON,
transports and CLI live in `src/nodes/`, `src/codec/`, `src/transport/`, `src/cli/`.
Docker builds `/app/glove` from source. Native `build/glove` defaults to finite
sessions; [CLI](docs/cli.md) owns streaming options and desktop examples.

## Documentation

- [HTTP API](docs/api.md): schemas, validation and state behavior.
- [Team integration](docs/integration.md): teammate interfaces, dictionary and pending decisions.
- [CLI](docs/cli.md): flags and runnable desktop workflows.
- [Architecture](docs/architecture.md): models, ownership and source map.
- [Protocols](docs/protocols.md): wire formats and transport behavior.
- [Testing](docs/testing.md): execution, qualification and evidence.

Vendored dependencies: [cpp-httplib](third_party/cpp-httplib/README.md)
([MIT](third_party/cpp-httplib/LICENSE)) and [nlohmann/json](third_party/nlohmann/README.md)
([MIT](third_party/nlohmann/LICENSE.MIT)).

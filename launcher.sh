#!/usr/bin/env bash
set -euo pipefail
for tool in docker curl mktemp rm sleep cat; do
  command -v "$tool" >/dev/null || { echo "Missing required command: $tool" >&2; exit 1; }
done
docker info >/dev/null
image=${GLOVER_IMAGE:-glover-api:local}
name=${GLOVER_CONTAINER:-glover-api}
docker image inspect "$image" >/dev/null
if docker container inspect "$name" >/dev/null 2>&1; then
  echo "Container '$name' already exists; it was not changed." >&2
  echo "Inspect: docker inspect $name; logs: docker logs $name; stop: docker stop $name" >&2
  exit 1
fi
# A cidfile identifies only this invocation, including partially failed starts.
cidfile=$(mktemp)
rm "$cidfile"
cid= ready=false
cleanup() {
  status=$?
  if [[ "$ready" != true ]]; then
    if [[ -z "$cid" && -s "$cidfile" ]]; then cid=$(cat "$cidfile"); fi
    if [[ -n "$cid" ]]; then
      docker logs "$cid" >&2 2>/dev/null || true
      docker stop --time 10 "$cid" >/dev/null 2>&1 || true
      docker rm "$cid" >/dev/null 2>&1 || true
    fi
  fi
  rm -f "$cidfile"
  exit "$status"
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
if ! cid=$(docker run --detach --rm --cidfile "$cidfile" --name "$name" \
  --read-only --tmpfs /tmp --memory=2g --cpus=2 --publish 8000:8000 "$image"); then
  echo 'Docker startup failed; check host port 8000 and the error above.' >&2
  exit 1
fi
for ((attempt=0; attempt<30; attempt++)); do
  running=$(docker inspect --format '{{.State.Running}}' "$cid" 2>/dev/null || true)
  [[ "$running" == true ]] || break
  body=$(curl --noproxy '*' -fsS --max-time 1 http://127.0.0.1:8000/health 2>/dev/null || true)
  if [[ "$body" == '{"status":"ok"}' ]]; then
    ready=true
    printf 'Glover API is running.\n\nLocal API: http://localhost:8000\nESP32 API: http://<computer-LAN-IPv4>:8000\n\nLogs: docker logs %s\nStop: docker stop %s\n' "$name" "$name"
    exit 0
  fi
  sleep 0.2
done
echo 'Glover API failed startup readiness; available logs follow (auto-removal may already have removed them).' >&2
exit 1

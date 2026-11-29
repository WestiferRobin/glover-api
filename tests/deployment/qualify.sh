#!/usr/bin/env bash
# Actual Docker qualification; owns only UUID-named resources. Port 8000 must be free.
set -euo pipefail
for tool in docker python3 curl git; do
  command -v "$tool" >/dev/null || { echo "Missing required command: $tool" >&2; exit 1; }
done
docker info >/dev/null
root=$(cd "$(dirname "$0")/../.." && pwd)
exec python3 -B - "$root" <<'PY'
import copy
import json
import os
from pathlib import Path
import shutil
import signal
import socket
import subprocess
import sys
import tempfile
import time
import uuid

def interrupted(signum, frame):
    raise SystemExit(128 + signum)

signal.signal(signal.SIGTERM, interrupted)
signal.signal(signal.SIGINT, interrupted)

root = Path(sys.argv[1])
prefix = 'glover-qualify-' + uuid.uuid4().hex[:12]
image = prefix + ':runtime'
names = []
images = [image]
started = time.monotonic()
expected_cmd = ['/app/glove', 'client', '--transport', 'http', '--bind', '0.0.0.0',
                '--port', '8000', '--submission', 'combined', '--stream', 'true']

def run(args, *, check=True, env=None, cwd=None):
    result = subprocess.run([str(x) for x in args], text=True, stdout=subprocess.PIPE,
                            stderr=subprocess.PIPE, env=env, cwd=cwd, timeout=600)
    if check and result.returncode:
        raise RuntimeError(f'{args}: exit {result.returncode}\n{result.stdout}\n{result.stderr}')
    return result

def docker(*args, **kwargs):
    return run(['docker', *args], **kwargs)

def inspect(name):
    return json.loads(docker('inspect', name).stdout)[0]

def passed(message):
    print(f'PASS {message} ({time.monotonic()-started:.2f}s elapsed)', flush=True)

def http(path='/health', body=None, status=200, content_type='application/json'):
    args = ['curl', '--noproxy', '*', '-sS', '--max-time', '2', '-w', '\n%{http_code}',
            'http://127.0.0.1:8000' + path]
    if body is not None:
        args += ['-H', 'Content-Type: ' + content_type, '--data-binary',
                 body if isinstance(body, str) else json.dumps(body)]
    output = run(args).stdout
    data, code = output.rsplit('\n', 1)
    assert int(code) == status, (code, data, status)
    if status == 204:
        assert data == '', data
        return None
    return json.loads(data) if status == 200 else data

def sample(index, serial):
    bits = [(serial >> bit) & 1 for bit in range(10)]
    return dict(role='primary', hand='right', index=index, left=bits[:5], right=bits[5:])

def views(value):
    assert http('/gloves') == {k: value[k] for k in ('index', 'left', 'right')}
    for role, hand in (('primary', 'right'), ('secondary', 'left')):
        assert http('/gloves?role=' + role) == dict(role=role, hand=hand,
              index=value['index'], fingers=value[hand])

def launch(which=image, name=None, script=None, env_extra=None, success=True):
    name = name or prefix + '-' + str(len(names))
    assert docker('container', 'inspect', name, check=False).returncode != 0
    names.append(name)
    env = dict(os.environ, GLOVER_IMAGE=which, GLOVER_CONTAINER=name)
    env.update(env_extra or {})
    result = run(['bash', script or root/'launcher.sh'], check=False, env=env)
    if success:
        assert result.returncode == 0, result.stdout + result.stderr
        assert 'http://localhost:8000' in result.stdout
        assert 'http://<computer-LAN-IPv4>:8000' in result.stdout
        assert f'docker logs {name}' in result.stdout and f'docker stop {name}' in result.stdout
        assert inspect(name)['State']['Running']
        assert http() == {'status': 'ok'}
    else:
        assert result.returncode != 0, result.stdout
        assert docker('container', 'inspect', name, check=False).returncode != 0, name
    return name, result

def stop(name):
    # Wait observer starts before stop; --rm disappearance alone is insufficient.
    waiter = subprocess.Popen(['docker', 'wait', name], stdout=subprocess.PIPE,
                              stderr=subprocess.PIPE, text=True)
    try:
        time.sleep(0.2)
        docker('stop', '--time', '10', name)
        out, err = waiter.communicate(timeout=15)
        assert waiter.returncode == 0 and out.strip() == '0', (out, err)
    finally:
        if waiter.poll() is None:
            waiter.terminate(); waiter.communicate(timeout=5)
    deadline = time.monotonic() + 5
    while docker('container', 'inspect', name, check=False).returncode == 0:
        if time.monotonic() >= deadline:
            raise AssertionError('Automatic removal failed: ' + name)
        time.sleep(.1)

with tempfile.TemporaryDirectory(prefix=prefix + '-') as temp:
    temp = Path(temp)
    try:
        # Fail before building if another host service occupies the required port.
        with socket.socket() as probe:
            probe.bind(('0.0.0.0', 8000))
        build_start = time.monotonic()
        result = docker('build', '--tag', image, str(root))
        print(result.stderr, flush=True)
        metadata = json.loads(docker('image', 'inspect', image).stdout)[0]
        print(json.dumps({'image_id': metadata['Id'], 'architecture': metadata['Architecture'],
                          'size_bytes': metadata['Size'], 'build_seconds': time.monotonic()-build_start,
                          'user': metadata['Config']['User'], 'cmd': metadata['Config']['Cmd']}), flush=True)
        assert metadata['Config']['Cmd'] == expected_cmd
        assert metadata['Config']['User'] == 'glover:glover'
        assert '8000/tcp' in metadata['Config']['ExposedPorts']
        passed('source image build and runtime metadata')

        name, _ = launch()
        state = inspect(name)
        config = state['HostConfig']
        assert config['AutoRemove'] and config['ReadonlyRootfs']
        assert '/tmp' in config['Tmpfs']
        assert config['Memory'] == 2147483648 and config['NanoCpus'] == 2000000000
        assert config['PortBindings']['8000/tcp'][0]['HostPort'] == '8000'
        assert not config['Binds'] and not state['Config'].get('Volumes')
        assert not state['Config']['Tty'] and not state['Config']['OpenStdin']
        assert state['Config']['Cmd'] == expected_cmd
        runtime = docker('exec', name, 'sh', '-ec', '''
            test "$(id -u)" -ne 0
            test "$(id -un)" = glover
            test "$(id -gn)" = glover
            test ! -w /app
            test ! -w /app/glove
            test ! -w /
            touch /tmp/glover-check
            rm /tmp/glover-check
            ! command -v g++
            ! command -v make
            test ! -e /src
            id
            uname -m
            ldd /app/glove
            cat /proc/mounts
        ''').stdout
        assert 'not found' not in runtime
        assert any(line.split()[1:3] == ['/tmp', 'tmpfs'] for line in runtime.splitlines())
        print(runtime, flush=True)
        passed('non-root, read-only filesystem, tmpfs, limits, detached mode, published port')
        for path in ('/gloves', '/gloves?role=primary', '/gloves?role=secondary'):
            http(path, status=204)
        # Genuine inactivity: no polling or HTTP traffic during the wait.
        time.sleep(32)
        assert inspect(name)['State']['Running'] and http() == {'status': 'ok'}
        http('/gloves', status=204)
        passed('32 seconds idle before first POST')
        for value in (sample(4, 341), sample(0, 682)):
            http('/gloves', value, 204); views(value)
        passed('curl POST/GET, 4-to-0 rollover, role views, new client connections')
        seed = sample(0, 682)
        for bad, code, media in [('{', 400, 'application/json'),
              (dict(seed, index=5), 400, 'application/json'),
              (dict(seed, left=[2]*5), 400, 'application/json'),
              (dict(seed, hand='left'), 409, 'application/json'),
              (seed, 415, 'text/plain')]:
            http('/gloves', bad, code, media); views(seed)
        passed('invalid requests preserve current state')
        for serial in range(500):
            value = sample(serial % 5, serial)
            http('/gloves', value, 204)
            assert http('/gloves') == {k: value[k] for k in ('index', 'left', 'right')}
            if serial % 5 in (0, 4): views(value)
        assert inspect(name)['State']['Running']
        assert 'HTTP Client listening' in docker('logs', name).stderr
        passed('500 POSTs / 100 cycles with current payload verification')
        # A duplicate launcher must leave this exact container untouched.
        cid = state['Id']
        duplicate = run(['bash', root/'launcher.sh'], check=False,
                        env=dict(os.environ, GLOVER_IMAGE=image, GLOVER_CONTAINER=name))
        assert duplicate.returncode != 0 and 'already exists' in duplicate.stderr
        assert inspect(name)['Id'] == cid and http() == {'status': 'ok'}
        passed('duplicate launcher preserves existing container')
        stop(name)
        passed('graceful exit 0 and automatic removal after repeated rollover')
        for count in (0, 1):
            name, _ = launch()
            http('/gloves', status=204)
            if count: http('/gloves', sample(2, 341), 204)
            stop(name)
        passed('port reuse, empty restart, graceful empty and one-sample shutdown')
        launch(which=prefix + ':missing', success=False)
        # Real occupied Docker-published host port; do not disturb its owner.
        owner, _ = launch()
        launch(success=False)
        assert inspect(owner)['State']['Running'] and http() == {'status': 'ok'}
        stop(owner)
        passed('missing image and occupied port failures clean up without stopping owner')
        # Real containers with deliberately invalid and non-HTTP commands.
        for suffix, command in [('bad-start', '["/app/glove","not-a-command"]'),
                                ('bad-health', '["sleep","60"]')]:
            bad_image = prefix + ':' + suffix
            images.append(bad_image)
            context = temp/suffix; context.mkdir()
            (context/'Dockerfile').write_text(f'FROM {image}\nCMD {command}\n')
            docker('build', '-t', bad_image, context)
            launch(which=bad_image, success=False)
        passed('application failure and readiness failure return nonzero and clean up')

        # Real installer execution from an isolated local Git fixture, not publication.
        fixture = temp/'fixture'; fixture.mkdir()
        for path in ('Makefile', 'Dockerfile', '.dockerignore', 'install.sh', 'launcher.sh',
                     'include', 'src', 'third_party'):
            source = root/path
            if source.is_dir(): shutil.copytree(source, fixture/path)
            else: shutil.copy2(source, fixture/path)
        run(['git', 'init', '-q', fixture])
        def commit(message):
            run(['git', '-C', fixture, 'add', '.'])
            run(['git', '-C', fixture, '-c', 'user.name=Glover qualification',
                 '-c', 'user.email=qualification@localhost', '-c', 'commit.gpgsign=false',
                 'commit', '-qm', message])
            return run(['git', '-C', fixture, 'rev-parse', 'HEAD']).stdout.strip()
        first = commit('Isolated current-source fixture')
        repo = prefix + '-install'
        data = temp/'user data with spaces'
        home = temp/'home'; home.mkdir()
        for file in ('.bashrc', '.zshrc'): (home/file).write_text('untouched\n')
        env = dict(os.environ, XDG_DATA_HOME=str(data), GLOVER_SOURCE_URL=str(fixture),
                   GLOVER_IMAGE_REPOSITORY=repo, HOME=str(home))
        # Preserve real Docker Desktop configuration while isolating shell files.
        env['DOCKER_CONFIG'] = os.environ.get('DOCKER_CONFIG', str(Path.home()/'.docker'))
        base = data/'glover-api'
        def install(ref, success=True, extra=None):
            result = run(['bash', root/'install.sh', ref], check=False, env=dict(env, **(extra or {})))
            assert (result.returncode == 0) == success, result.stdout + result.stderr
            assert not list(base.glob('.install.*')) and not (base/'.install-lock').exists()
            if success:
                assert ref in result.stdout and str(base/'launcher.sh') in result.stdout
                assert os.access(base/'launcher.sh', os.X_OK)
            else: assert 'Installed revision:' not in result.stdout
            return result
        images += [repo+':'+first, repo+':local']
        install(first); install(first)
        original_id = inspect(repo+':local')['Id']
        installed_name, _ = launch(which=repo+':local', script=base/'launcher.sh')
        install('does-not-exist', success=False)
        assert inspect(repo+':local')['Id'] == original_id
        release = base/('source-'+first)
        (release/'launcher.sh').write_text('corrupt\n')
        install(first, success=False)
        shutil.copy2(fixture/'launcher.sh', release/'launcher.sh')
        release.rename(base/'saved-source')
        release.mkdir()
        install(first, success=False)
        release.rmdir(); (base/'saved-source').rename(release)
        with (fixture/'Dockerfile').open('a') as out: out.write('LABEL glover.qualification.version="two"\n')
        second = commit('Isolated upgrade fixture')
        images.append(repo+':'+second)
        install(second)
        assert inspect(repo+':local')['Id'] != original_id
        assert inspect(installed_name)['Image'] == original_id
        stop(installed_name)
        upgraded, _ = launch(which=repo+':local', script=base/'launcher.sh')
        assert inspect(upgraded)['Image'] == inspect(repo+':local')['Id']
        http('/gloves', status=204)
        stop(upgraded)
        with (fixture/'Dockerfile').open('a') as out: out.write('RUN exit 17\n')
        broken = commit('Isolated failing-build fixture')
        before = inspect(repo+':local')['Id']
        launcher_before = (base/'launcher.sh').read_bytes()
        install(broken, success=False)
        assert inspect(repo+':local')['Id'] == before
        assert (base/'launcher.sh').read_bytes() == launcher_before
        assert all((home/file).read_text() == 'untouched\n' for file in ('.bashrc', '.zshrc'))
        passed('real installer: clone, exact ref, repeat, spaces, corrupt/incomplete source, upgrade, build/fetch failures, cleanup, service preservation')

        # Controlled prerequisite failures, explicitly separate from real Docker tests.
        doubles = temp/'doubles'; doubles.mkdir()
        (doubles/'docker').write_text('#!/bin/sh\necho "controlled Docker unavailable" >&2\nexit 1\n')
        (doubles/'docker').chmod(0o755)
        for script in ('install.sh', 'launcher.sh'):
            result = run(['bash', root/script], check=False,
                         env=dict(env, PATH=str(doubles)+os.pathsep+os.environ['PATH']))
            assert result.returncode != 0 and 'controlled Docker unavailable' in result.stderr
        missing = temp/'missing'; missing.mkdir()
        # Empty PATH is enough: neither script may proceed without its prerequisites.
        for script in ('install.sh', 'launcher.sh'):
            result = run(['/bin/bash', root/script], check=False, env=dict(env, PATH=str(missing)))
            assert result.returncode != 0 and 'Missing required command:' in result.stderr
        passed('controlled doubles: missing command and inaccessible Docker errors')
    finally:
        cleanup_errors = []
        for name in reversed(names):
            if docker('container', 'inspect', name, check=False).returncode == 0:
                docker('logs', name, check=False)
                docker('stop', '--time', '10', name, check=False)
                docker('rm', name, check=False)
                if docker('container', 'inspect', name, check=False).returncode == 0:
                    cleanup_errors.append('container ' + name)
        for tag in reversed(images):
            docker('image', 'rm', tag, check=False)
            if docker('image', 'inspect', tag, check=False).returncode == 0:
                cleanup_errors.append('image tag ' + tag)
        assert not cleanup_errors, ('Owned resources remain', cleanup_errors)
print(f'QUALIFICATION PASS in {time.monotonic()-started:.2f}s including cleanup; Docker architecture {metadata["Architecture"]}', flush=True)
PY

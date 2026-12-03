# Deploying StepByStep

StepByStep is one static executable that serves HTTP on `PORT` (default 8080). It needs no other file: the course and
the stylesheet are compiled in. The learners' state files are written to `DATA_DIR`.

## Build inputs

`src/` is filled by `prepare.sh` and holds exactly what the image build compiles:

| File | Where it comes from |
| --- | --- |
| `src/app.cpp` | `primec --emit=optcpp examples/apps/hsk1_tutor/main.prime -o src/app.cpp` |
| `src/net_shim.cpp` | `stdlib/std/net/native/net_shim.cpp` (sockets) |
| `src/os_posix.cpp` | `stdlib/std/os/os_posix.cpp` (environment, clock, files, random) |
| `src/net_common.h` | `stdlib/std/net/native/net_common.h` (included by `net_shim.cpp`) |

Stage 1 of the `Dockerfile` (`gcc:14`) compiles them statically:

```
g++ -std=c++23 -O2 -static -pthread app.cpp net_shim.cpp os_posix.cpp -o hsk1_tutor
```

Stage 2 (`alpine:3.22`) copies the binary, sets `WORKDIR /data`, `ENV PORT=8080` and `ENV DATA_DIR=/data`, and runs as
`USER 1000:1000`. There is no TLS in the program: put a reverse proxy in front of it for HTTPS.

## Build and run

```
examples/apps/hsk1_tutor/deploy/prepare.sh
docker build -t stepbystep examples/apps/hsk1_tutor/deploy
docker run --rm -p 8080:8080 -v stepbystep-data:/data stepbystep
```

The volume must be writable by user 1000 (for a bind mount, `chown 1000:1000` the folder). A learner's progress is a
file `/data/<learner id>.json`; a browser keeps the id in a one-year cookie called `learner`, so progress survives a
container restart and a new session.

## Settings

| Variable | Meaning | Default |
| --- | --- | --- |
| `PORT` | listening port (`0` picks a free one) | `8080` |
| `BIND` | `loopback` listens on 127.0.0.1 only | all addresses |
| `WORKERS` | worker threads, `0` is one per processor | `0` |
| `DATA_DIR` | folder for the state files, created if missing | `state` (`/data` in the image) |

`GET /healthz` answers `ok`.

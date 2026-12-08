# Deploying StepByStep

StepByStep is one static executable that serves HTTP on `PORT` (default 8080). The stylesheet and the page script are compiled
in; the course is data: JSON files that the program reads and validates at startup from `COURSE_DIR` (`/course` in the
image). The learners' state files are written to `DATA_DIR`.

## Build inputs

`src/` is filled by `prepare.sh` and holds exactly what the image build compiles:

| File | Where it comes from |
| --- | --- |
| `src/app.cpp` | `primec --emit=optcpp examples/apps/hsk1_tutor/main.prime -o src/app.cpp` |
| `src/net_shim.cpp` | `stdlib/std/net/native/net_shim.cpp` (sockets) |
| `src/os_posix.cpp` | `stdlib/std/os/os_posix.cpp` (environment, clock, files, random) |
| `src/net_common.h` | `stdlib/std/net/native/net_common.h` (included by `net_shim.cpp`) |
| `course/*.json` | `examples/apps/hsk1_tutor/course/*.json` (copied by `prepare.sh`; the image puts them in `/course`) |
| `course/images/*.svg` | `examples/apps/hsk1_tutor/course/images/*.svg`, the word pictures the app serves at `/images/<file>.svg` (copied by `prepare.sh`, without the contact sheet) |
| `course/licenses/*` | licence texts of the character data (`characters.json`, `strokes.json`: modified subsets of Make Me a Hanzi, LGPL and Arphic Public License); they ship in the image next to the data |

Stage 1 of the `Dockerfile` (`gcc:14`) compiles them statically:

```
g++ -std=c++23 -O2 -static -pthread app.cpp net_shim.cpp os_posix.cpp -o hsk1_tutor
```

Stage 2 (`alpine:3.22`) copies the binary and `course/` (to `/course`), sets `WORKDIR /data`, `ENV PORT=8080`,
`ENV DATA_DIR=/data` and `ENV COURSE_DIR=/course`, and runs as `USER 1000:1000`. There is no TLS in the program: put a reverse proxy in front of it for HTTPS.

## Build and run

```
examples/apps/hsk1_tutor/deploy/prepare.sh
docker build -t stepbystep examples/apps/hsk1_tutor/deploy
docker run --rm -p 8080:8080 -v stepbystep-data:/data stepbystep
```

## Before every deploy

The app refuses to start on any course problem; its `course_validate_*.prime` are the course rules, and
`examples/apps/hsk1_tutor/scripts/check_hsk1_course.py` mirrors only part of them, so
a deploy that passed it alone once took the site down. After `prepare.sh` and before `docker build`, run

```
python3 examples/apps/hsk1_tutor/scripts/check_hsk1_course.py
python3 examples/apps/hsk1_tutor/scripts/check_hsk1_startup.py
```

The second script compiles `deploy/src/app.cpp` with `clang++ -O0`, starts the binary once on `deploy/course` (a scratch
`DATA_DIR`, `PORT=0`, loopback) and passes only when it prints `listening on`; otherwise it prints the app's standard error
(every problem, one per line) and fails. It stops the process it started by its PID. `--course DIR` checks another folder
and `--build-dir DIR` keeps the binary between runs. On a failed course the app exits with code 1 right after printing.

The volume must be writable by user 1000 (for a bind mount, `chown 1000:1000` the folder). A learner's progress is a
file `/data/<learner id>.json`; a browser keeps the id in a one-year cookie called `learner`, so progress survives a
container restart and a new session.

## Deploying on a server without a gap

`docker rm -f StepByStep` followed by `docker run` leaves the site answering 502 for about 40 s, because the new
container reads and validates the course before it prints `listening on`. `deploy/swap.sh` avoids that. On the server,
after `docker build -t local/stepbystep:latest .`:

```
sh swap.sh
```

It starts the new container as `StepByStep-next` on the same network and volume, waits for `listening on` in its log,
then removes the old container, renames the new one to `StepByStep` (the name the proxy route uses) and sets its restart
policy to `unless-stopped`. A learner's state is read from `/data` when their session first reaches a container and
written after every change, so the new container holds no learner state before the swap and the volume has one writer
at a time. If the new container stops or does not listen within `WAIT_SECONDS` (default 300), the script prints its
log, removes it and leaves the old container serving.

## Seeing a failed start

A container whose course has a problem exits with code 1 right after printing every problem. With
`--restart unless-stopped` Docker starts it again at once, so `docker ps` shows `Restarting (1)` or, when the problem
is found late in the validation, `Up 30 seconds` again and again, while the proxy answers 502. The container is never
serving: it is in a restart loop. Checked on the server on 2026-12-07 with a missing course folder: 10 restarts in
60 s, status `Restarting (1)`. To see it:

```
docker inspect -f 'restarts={{.RestartCount}} status={{.State.Status}} exit={{.State.ExitCode}}' StepByStep
docker logs --tail 20 StepByStep
```

A healthy container has `restarts=0` and a log that ends in `listening on 8080`. `swap.sh` never puts a container
that fails this way in front of the proxy.

## Settings

| Variable | Meaning | Default |
| --- | --- | --- |
| `PORT` | listening port (`0` picks a free one) | `8080` |
| `BIND` | `loopback` listens on 127.0.0.1 only | all addresses |
| `WORKERS` | worker threads, `0` is one per processor | `0` |
| `DATA_DIR` | folder for the state files, created if missing | `state` (`/data` in the image) |
| `COURSE_DIR` | folder of the ten course JSON files | `examples/apps/hsk1_tutor/course` (`/course` in the image) |
| `SECURE_COOKIES` | `1` adds `Secure` to the `sid` and `learner` cookies, so the browser sends them over HTTPS only; set it whenever the site is served through an HTTPS proxy (`swap.sh` does) | off |

Security: the learners' state files are written readable by their owner only (`0600`, in a `DATA_DIR` the program
creates as `0700`). Every HTML page carries `Content-Security-Policy` (scripts and stylesheets from the site itself only;
`style` attributes are allowed), `X-Content-Type-Options: nosniff`, `X-Frame-Options: DENY` and
`Referrer-Policy: same-origin`. A link from another site (`Sec-Fetch-Site: cross-site` or `same-site`) to `/tutor`,
`/story` or `/group` gets a page with a Continue link and changes nothing; the program has no TLS of its own, so behind
the proxy run it with `SECURE_COOKIES=1`. Every answer the program writes itself (pages, `/static/*`, `/export.json`)
also carries `X-Content-Type-Options: nosniff` and `Strict-Transport-Security: max-age=31536000; includeSubDomains`,
which a browser ignores over plain HTTP.

Cosmos proxy (TODO-7016): by default Cosmos deletes the `Content-Security-Policy`, `Strict-Transport-Security`,
`X-Content-Type-Options`, `X-XSS-Protection` and CORS headers of the program's answers and sets its own, so a browser
gets `Content-Security-Policy: frame-ancestors 'self'` instead of the program's policy. The route setting that stops
this is `DisableHeaderHardening` (`"DisableHeaderHardening": true` in the `StepByStep` entry of
`HTTPConfig.ProxyConfig.Routes` in `/var/lib/cosmos/cosmos.config.json`; the route form of Cosmos 0.24 has no box for
it, so edit the file and restart the `cosmos-server` container). With it on, Cosmos adds none of those headers for the
route and the program's own arrive unchanged; the program sends all of them but the obsolete `X-XSS-Protection` and
needs no CORS. Check with `curl -s -D - -o /dev/null https://stepbystep.heuristics.art/`: the policy must hold
`script-src 'self'`.

Editing the course is editing those files and restarting. At startup the program reads `course.json`, `vocabulary.json`,
`lessons.json`, `points.json`, `items_sound.json`, `items_sentence.json`, `items_location.json`, `items_reading.json`,
`placement.json` and `groups.json` (the word groups), then checks the shape of every entry and then the course rules (`python3 examples/apps/hsk1_tutor/scripts/check_hsk1_course.py` checks the files
quickly before a deploy). A file that is missing, is not JSON, has an entry of the wrong shape or
breaks a rule stops the server before it listens, with one line on standard error such as
`/course: items_location.json: entry 2 (L1-c2): field "prompt" is missing or not a string`.

`GET /healthz` answers `ok`.

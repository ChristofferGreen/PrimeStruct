# HTTP server benchmarks

How many requests per second the web servers of `/std/http/server` answer under load, `serve` (one thread)
against `serveWorkers` (one polling thread and worker threads; docs/spec/stdlib-reference.md, Workers). The
recorded numbers and what they mean are in docs/architecture/WebAppsPlan.md, Concurrency.

These are measurements made by hand. Nothing in the test gate measures time or throughput; the gate only checks
that both load generators report failures (`tests/scripts/test_http_load.py`) and that the example apps work.

## Files

- `benchmarks/http/http_load.c`: the load generator `run_http_benchmarks.py` uses (built with `cc -O2 -pthread`).
  Threads keep many connections in flight with non-blocking sockets and `poll`, and cost about 1.4 us of user
  CPU per request. Same options, exit codes and JSON keys as `scripts/dev/http_load.py`, plus `--threads` and
  `cpu_us_per_request`. Even so, about 14,500 new loopback connections a second is the most this machine sets
  up (system time in the kernel), whatever the generator.
- `scripts/dev/http_load.py`: the Python generator (standard library only), kept for the gate test and for
  machines without a C compiler (`run_http_benchmarks.py --python-load`). N concurrent clients, each a process,
  send one request per connection for a fixed time and report requests per second and the p50 and p99 latency.
  It exits 1 when a response is not 2xx or 3xx and 2 when a client cannot connect.
- `benchmarks/http/bench_server.prime`: a server with a route whose handler does little (`POST /form`) and a
  `view` route that computes for about 1 ms (`GET /work`). `SERVER=serve` or `SERVER=workers` with `WORKERS=n`.
- `benchmarks/http/run_http_benchmarks.py`: builds the programs, runs every scenario on `serve`, 1 worker and 4
  workers back to back and prints the table.

## Scenarios

| Scenario | Program | What it shows |
| --- | --- | --- |
| List page with 200 items, `GET /` | `examples/apps/todo_web` | A page written by a `get` handler (it counts the visitor's session visit, so it takes the write lock; before TODO-6376 it was a `view` under the read lock) |
| 32 KB form, `POST /form` | `bench_server` | Receiving and parsing, which workers do side by side |
| About 1 ms of work, `GET /work` | `bench_server` | A `view` handler that computes: read-only handlers share the read lock |
| List page over HTTPS, `GET /` | `examples/apps/todo_web` with `tls_shim.cpp` | The cost of TLS: a full handshake per request (new connection each time, ECDSA P-256), against the same page over plain HTTP |

`serve` for the list page is a copy of the example with `serveWorkers(` replaced by `serve(`.

The HTTPS scenario needs OpenSSL 3 (`scripts/dev/openssl3_flags.sh`): `run_http_benchmarks.py` then builds `http_load` with
`-DHTTP_LOAD_TLS` (it speaks `https://`, without checking the certificate), builds both `todo_web` servers with
`tls_shim.cpp`, makes a throwaway certificate with the `openssl` command and prints a second table that compares each
server with the same server over plain HTTP. Without OpenSSL 3 it says so and skips the scenario; `--skip-https` skips
it too. The servers read the certificate from `TLS_CERT_FILE` and `TLS_KEY_FILE`.

## Running

```bash
./scripts/compile.sh --release --skip-tests
python3 benchmarks/http/run_http_benchmarks.py --build-dir build-release
```

Run it alone on an idle machine (the table records the load average before each scenario) with at least 6
processors: 4 workers, the polling thread and the 16 client processes share them. The servers listen on
127.0.0.1 on a free port. `--seconds`, `--connections`, `--workers` and `--items` change the run;
`--skip-build` reuses the programs in `build-release/benchmarks/http/`.

One scenario by hand:

```bash
PORT=8080 SERVER=workers WORKERS=4 build-release/benchmarks/http/bench_server &
build-release/benchmarks/http/http_load http://127.0.0.1:8080/form --form-bytes 32768 --connections 16 --seconds 10
kill %1
```

The clients open a new connection for every request, because the servers close each connection after its
response (no keep-alive). The numbers therefore include the cost of connecting, on both sides.

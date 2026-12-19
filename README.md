# Exchange Server

A C++17 exchange server with trader and market-data clients. The server uses
`kqueue()` for asynchronous I/O and has held 270,000 simultaneous idle connections on a tuned FreeBSD VM with 2 GB of RAM.

## Contents

- [Requirements](#requirements)
- [Build](#build)
- [Run the server](#run-the-server)
- [Run the clients](#run-the-clients)
- [Stress testing](#stress-testing)
- [Connection benchmark](#connection-benchmark)
- [Test results](#test-results)
- [Project layout](#project-layout)

## Requirements

- **C++17 Compiler:** LLVM/Clang (`clang++`) is included in the FreeBSD base system by default. No separate installation is required. 
- **GNU Make:** Required for building (`pkg install gmake`).
- **Python 3:** Required for the test, experiment and stress-test scripts. Python is not installed by default on FreeBSD and must be installed manually (e.g., `pkg install python3`).
- **FreeBSD:** Required for the runtime environment and high-concurrency benchmark.

## Build

From the project root:

```bash
gmake clean
gmake
```

The binaries are written to `build/`:

- `build/exchange_server`
- `build/exchange_server_poll` (the same server using `poll()`, for comparison)
- `build/trader_client`
- `build/market_data_client`

## Run the server

Use the launcher. It raises the server's open-file limit
before starting the binary.

```bash
./server/run-server <host> <port>
```

Example:

```bash
./server/run-server 127.0.0.1 8888
```

To run the `poll()` version instead, start its binary directly:

```bash
ulimit -n 300000
./build/exchange_server_poll 127.0.0.1 8888
```

## Run the clients

Start the clients in separate terminals.

### Trader client

```bash
./client/run-trader <host> <port> [username]
```

Example:

```bash
./client/run-trader 127.0.0.1 8888 krish
```

### Market-data client

```bash
./client/run-market-data <host> <port> [instrument]
```

Example:

```bash
./client/run-market-data 127.0.0.1 8888 JNST
```

Both clients forward each line typed on standard input to the server. `QUIT` or
Ctrl+D disconnects. If standard input is a pipe or `/dev/null`, the client stays
connected after end of input so it can keep receiving notifications; stop it
with Ctrl+C or by ending the input with `QUIT`.

## Server limits

- A client that stops reading is disconnected once 1 MiB of output is queued
  for it, so one slow client cannot exhaust the server's memory.
- If the server runs out of file descriptors, it stops accepting new
  connections for one second at a time and keeps serving existing clients.

## Stress testing

The standalone stress test opens connections and keeps them active so server
memory usage can be observed. It pauses after every 10,000 connections to take
readings.

```bash
python3 src/stress_test.py
```

The defaults are 70,000 connections to port 8888. To change them:

```bash
python3 src/stress_test.py <connections> <port>
```

For more than about 30,000 connections, raise the system limits first, as
described below.

## Connection benchmark

The following configuration was used for the benchmark.

### VM configuration

- UTM with an ARM64 (`aarch64`) QEMU 9.1 virtual machine
- 2 GB RAM and 2 CPU cores
- DHCP enabled in `/etc/rc.conf`


### FreeBSD image

Download the ARM64 FreeBSD 14.4 VM image from the
[FreeBSD VM images directory](https://download.freebsd.org/releases/VM-IMAGES/14.4-RELEASE/aarch64/Latest/):

```text
FreeBSD-14.4-RELEASE-arm64-aarch64.qcow2.xz
```

### System limits

Run this as root after every boot, before starting the server:

```bash
sh src/tune_freebsd.sh
```

It raises the file and socket limits and adds the loopback addresses
`127.0.0.2` to `127.0.0.6`, which the stress test uses as extra client
addresses. A reboot undoes all of it. `server/run-server` and
`src/stress_test.py` raise their own open-file limits.

### Results

Measured on the VM above with the limits from `src/tune_freebsd.sh`.

Idle connections, `kqueue()` server:

| Idle connections | Server memory | Server CPU | Server open files | System open files | Socket buffer usage / limit |
|---:|---:|---:|---:|---:|---:|
| 10,000 | 5.5 MB | 0.0% | 10,009 | 20,083 | 1.4 MB / 984 MB |
| 20,000 | 7.8 MB | 0.0% | 20,009 | 40,083 | 1.4 MB / 984 MB |
| 30,000 | 10.4 MB | 0.0% | 30,009 | 60,083 | 1.4 MB / 984 MB |
| 40,000 | 12.4 MB | 0.0% | 40,009 | 80,083 | 1.4 MB / 984 MB |
| 50,000 | 14.5 MB | 0.0% | 50,009 | 100,083 | 1.4 MB / 984 MB |
| 60,000 | 17.7 MB | 0.0% | 60,009 | 120,083 | 1.4 MB / 984 MB |
| 70,000 | 19.7 MB | 0.0% | 70,009 | 140,083 | 1.4 MB / 984 MB |
| 100,000 | 25.7 MB | 0.0% | 100,009 | 200,083 | 1.4 MB / 984 MB |
| 150,000 | 38.1 MB | 0.0% | 150,009 | 300,083 | 1.4 MB / 984 MB |
| 200,000 | 48.2 MB | 0.0% | 200,009 | 400,083 | 1.4 MB / 984 MB |
| 250,000 | 2.7 MB* | 0.0% | 250,009 | 500,083 | 1.4 MB / 984 MB |
| 260,000 | 2.7 MB* | 0.0% | 260,009 | 520,083 | 1.4 MB / 984 MB |
| 270,000 | 2.7 MB* | 0.0% | 270,009 | 540,083 | 1.4 MB / 984 MB |

\* Resident memory only. It drops here because the VM was low on memory and
FreeBSD most likely swapped out the idle server's pages.

- Every requested connection was established at each step.
- Maximum tested: 270,000 connections, none dropped. The VM had only about 80 MB
  of memory left at that point, so memory is the first bottleneck.
- Socket buffer usage is the network memory in use from `netstat -m`, and the
  limit is `kern.ipc.maxmbufmem`. Usage did not grow with the number of
  connections, because idle connections hold no data.

`kqueue()` compared with `poll()`:

| | `kqueue()` | `poll()` |
|---|---:|---:|
| Reply time with 10,000 idle connections | under 0.1 ms | 0.6 ms |
| Reply time with 70,000 idle connections | under 0.1 ms | 11.2 ms |
| Server CPU with 70,000 idle connections | 0.0% | 2.8% |
| Server memory with 70,000 idle connections | 19.7 MB | 23.2 MB |
| Matched orders per second, one client | 10,753 | 9,763 |

## Test results

```bash
python3 src/test_server.py
python3 src/test_server.py build/exchange_server_poll
```

Run on the FreeBSD VM against both the `kqueue()` and `poll()` servers, in normal
builds and in builds with AddressSanitizer and UndefinedBehaviorSanitizer. All
passed, with no sanitizer errors.

| Test | What it checks |
|---|---|
| Error format | invalid commands get `ERROR <reason>` |
| Number parsing | decimals, signs and out-of-range values are rejected |
| Instruments | only `JNST` and `IMCT` are accepted |
| Cancel | only the owner can cancel, and only while the order is open |
| Matching | partial fills, order of execution, `BOUGHT`/`SOLD`/`TRADE` messages |
| Repeated matching | 200 trades, each at a new price |
| Disconnected owner | orders stay in the book and still trade |
| Framing | split messages and several messages in one write |
| Roles | traders and market-data clients cannot use each other's commands |
| Quit | the connection closes cleanly |
| Closing with queued replies | all 20,000 replies arrive before the close |
| Slow reader | a client that never reads is dropped, others get every message |
| Out of file descriptors | existing clients are still served, CPU stays low |

All 8 experiments in `experiment.py` also ran without errors on the `kqueue()`
server. Run them from the project root, with port 5000 free:

```bash
python3 experiment.py <experiment_number>
```

## Project layout

```text
.
├── client/          # Client launchers
├── server/          # Server launcher
├── src/include/     # C++ headers
├── src/source/      # Server and client implementations
├── src/stress_test.py # High-concurrency connection test
├── src/test_server.py # Functional tests
├── src/tune_freebsd.sh # Raises FreeBSD limits for the connection test
├── experiment.py    # Experiments 1 to 8
├── PS.pdf           # Problem statement
└── Makefile
```

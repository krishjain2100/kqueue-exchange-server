# Exchange Server

A C++17 exchange server with trader and market-data clients. The server uses
`kqueue()` for asynchronous I/O and supports a high-concurrency benchmark of up to 80,000 simultaneous connections on a suitably configured FreeBSD system.

## Contents

- [Requirements](#requirements)
- [Build](#build)
- [Run the server](#run-the-server)
- [Run the clients](#run-the-clients)
- [Stress testing](#stress-testing)
- [80,000-connection benchmark](#80000-connection-benchmark)
- [Project layout](#project-layout)

## Requirements

- **C++17 Compiler:** LLVM/Clang (`clang++`) is included in the FreeBSD base system by default. No separate installation is required. 
- **GNU Make:** Required for building (`pkg install gmake`).
- **Python 3:** Required for the experiment and stress-test scripts. Python is not installed by default on FreeBSD and must be installed manually (e.g., `pkg install python3`).
- **FreeBSD:** Required for the runtime environment and high-concurrency benchmark.

## Build

From the project root:

```bash
gmake clean
gmake
```

The binaries are written to `build/`:

- `build/exchange_server`
- `build/trader_client`
- `build/market_data_client`

## Run the server

Use the launcher from the project root. It raises the server's open-file limit
before starting the binary.

```bash
./server/run-server <host> <port>
```

Example:

```bash
./server/run-server 127.0.0.1 8888
```


## Run the clients

Start the clients from the project root in separate terminals.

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

## Stress testing

The standalone stress test opens connections and keeps them active so server
memory usage can be observed. It pauses after every 10,000 connections to take
readings.

```bash
python3 stress_test.py
```

The default target is `127.0.0.1:8888` with 110,000 connections. Update the
call at the bottom of `stress_test.py` to change these values.


## 80,000-connection benchmark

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

### Loopback aliases

Create additional loopback addresses as root to increase the available client
source-port space:

```bash
for i in 2 3 4; do
	ifconfig lo0 alias 127.0.0.$i up
done
```

### Runtime kernel tuning

Run the following commands as root:

```bash
sysctl kern.ipc.nmbclusters=160000
sysctl kern.ipc.maxsockets=160000
sysctl kern.maxfiles=200000
sysctl kern.maxfilesperproc=100000
sysctl kern.ipc.soacceptqueue=4096
sysctl net.inet.ip.portrange.first=1024
sysctl net.inet.ip.portrange.last=65535
```

Raise the file-descriptor limit explicitly in every terminal that launches the server or client processes:

```bash
ulimit -n 100000
```

## Project layout

```text
.
├── client/          # Client launchers
├── server/          # Server launcher
├── src/include/     # C++ headers
├── src/source/      # Server and client implementations
├── experiment.py    # Functional experiment harness
├── stress_test.py   # High-concurrency connection test
└── Makefile
```
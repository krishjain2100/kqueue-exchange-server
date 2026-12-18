#!/usr/bin/env python3
# usage: python3 src/test_server.py [server binary]
import os
import resource
import socket
import subprocess
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BINARY = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else os.path.join(ROOT, "build", "exchange_server")


class Client:
    def __init__(self, port, rcvbuf=None):
        self.sock = socket.socket()
        if rcvbuf:
            self.sock.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, rcvbuf)
        self.sock.settimeout(10)
        self.sock.connect(("127.0.0.1", port))
        self.data = b""

    def send(self, text):
        self.sock.sendall(text.encode())

    # next line from the server, or None once the connection is closed
    def line(self):
        while b"\n" not in self.data:
            try:
                chunk = self.sock.recv(65536)
            except ConnectionResetError:
                return None
            if not chunk:
                return None
            self.data += chunk
        line, self.data = self.data.split(b"\n", 1)
        return line.decode()

    def ask(self, command):
        self.send(command + "\n")
        return self.line()

    def skip_lines(self, count):
        while count > 0:
            chunk = self.sock.recv(1 << 20)
            assert chunk, "connection closed"
            count -= chunk.count(b"\n")


class Server:
    def __init__(self, max_fds=None):
        with socket.socket() as s:
            s.bind(("127.0.0.1", 0))
            self.port = s.getsockname()[1]
        limit = (lambda: resource.setrlimit(resource.RLIMIT_NOFILE, (max_fds, max_fds))) if max_fds else None
        self.process = subprocess.Popen([BINARY, "127.0.0.1", str(self.port)], preexec_fn=limit,
                                        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        deadline = time.time() + 10
        while True:
            try:
                Client(self.port).sock.close()
                return
            except ConnectionRefusedError:
                assert self.process.poll() is None and time.time() < deadline, "server did not start"
                time.sleep(0.01)

    def client(self, rcvbuf=None):
        return Client(self.port, rcvbuf)

    def trader(self, name, rcvbuf=None):
        client = Client(self.port, rcvbuf)
        equal(client.ask("LOGIN " + name), "OK")
        return client

    def subscriber(self, instrument, rcvbuf=None):
        client = Client(self.port, rcvbuf)
        equal(client.ask("SUBSCRIBE " + instrument), "OK")
        return client

    def cpu_seconds(self):
        text = subprocess.check_output(["ps", "-o", "time=", "-p", str(self.process.pid)], text=True)
        seconds = 0
        for part in text.strip().split(":"):
            seconds = seconds * 60 + float(part)
        return seconds


def equal(got, expected):
    assert got == expected, f"got {got!r}, expected {expected!r}"


def is_error(reply):
    assert reply and reply.startswith("ERROR ") and len(reply) > 6, f"got {reply!r}, expected ERROR <reason>"


def test_error_format(server):
    trader = server.trader("a")
    for command in ("", "BOGUS", "BUY JNST 5", "CANCEL x", "CANCEL 99", "SUBSCRIBE JNST"):
        is_error(trader.ask(command))


def test_number_parsing(server):
    trader = server.trader("a")
    for command in ("BUY JNST 0 5", "BUY JNST 5 -1", "BUY JNST 1.5 3", "BUY JNST +5 5", "BUY JNST 100+5",
                    "BUY JNST 5 5x", "BUY JNST 2147483648 1", "BUY JNST 99999999999999999999999 5", "CANCEL +0"):
        is_error(trader.ask(command))
    equal(trader.ask("BUY JNST 2147483647 2147483647"), "ORDER_ACCEPTED 0")


def test_instruments(server):
    is_error(server.trader("a").ask("BUY AAPL 1 1"))
    is_error(server.client().ask("SUBSCRIBE AAPL"))


def test_cancel(server):
    a, b = server.trader("a"), server.trader("b")
    equal(a.ask("BUY JNST 5 5"), "ORDER_ACCEPTED 0")
    is_error(b.ask("CANCEL 0"))
    equal(a.ask("CANCEL 0"), "ORDER_CANCELLED 0")
    is_error(a.ask("CANCEL 0"))
    equal(b.ask("SELL JNST 5 5"), "ORDER_ACCEPTED 1")
    equal(b.ask("CANCEL 1"), "ORDER_CANCELLED 1")


def test_matching(server):
    buyer, seller, market = server.trader("a"), server.trader("b"), server.subscriber("JNST")
    for order_id, quantity in enumerate((10, 20, 30)):
        equal(buyer.ask(f"BUY JNST {quantity} 7"), f"ORDER_ACCEPTED {order_id}")
    equal(buyer.ask("BUY IMCT 1 7"), "ORDER_ACCEPTED 3")
    equal(seller.ask("SELL JNST 45 7"), "ORDER_ACCEPTED 4")
    for quantity in (10, 20, 15):
        equal(buyer.line(), f"BOUGHT JNST {quantity} 7")
        equal(seller.line(), f"SOLD JNST {quantity} 7")
        equal(market.line(), f"TRADE JNST {quantity} 7")
    equal(seller.ask("SELL JNST 100 7"), "ORDER_ACCEPTED 5")
    equal(seller.line(), "SOLD JNST 15 7")
    equal(seller.ask("CANCEL 5"), "ORDER_CANCELLED 5")


def test_repeated_matching(server):
    trader = server.trader("a")
    for price in range(1, 201):
        equal(trader.ask(f"BUY JNST 1 {price}"), f"ORDER_ACCEPTED {2 * price - 2}")
        equal(trader.ask(f"SELL JNST 2 {price}"), f"ORDER_ACCEPTED {2 * price - 1}")
        equal(trader.line(), f"BOUGHT JNST 1 {price}")
        equal(trader.line(), f"SOLD JNST 1 {price}")


def test_disconnected_owner(server):
    owner = server.trader("a")
    equal(owner.ask("BUY JNST 5 5"), "ORDER_ACCEPTED 0")
    owner.send("QUIT\n")
    while owner.line() is not None:
        pass
    same_name, market, seller = server.trader("a"), server.subscriber("JNST"), server.trader("b")
    equal(seller.ask("SELL JNST 5 5"), "ORDER_ACCEPTED 1")
    equal(seller.line(), "SOLD JNST 5 5")
    equal(market.line(), "TRADE JNST 5 5")
    is_error(same_name.ask("BOGUS"))


def test_framing(server):
    client = server.client()
    client.sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
    for char in "LOGIN zed\n":
        client.send(char)
        time.sleep(0.005)
    equal(client.line(), "OK")
    client.send("BUY JNST 1 1\nBUY JNST 1 2\nBUY JN")
    equal(client.line(), "ORDER_ACCEPTED 0")
    equal(client.line(), "ORDER_ACCEPTED 1")
    client.send("ST 1 3\n")
    equal(client.line(), "ORDER_ACCEPTED 2")


def test_roles(server):
    market = server.subscriber("JNST")
    for command in ("BUY JNST 1 1", "CANCEL 0", "LOGIN q"):
        is_error(market.ask(command))
    equal(market.ask("UNSUBSCRIBE JNST"), "OK")
    trader = server.trader("a")
    is_error(trader.ask("SUBSCRIBE JNST"))
    is_error(server.client().ask("LOGIN a"))


def test_quit(server):
    trader = server.trader("a")
    trader.send("QUIT\n")
    equal(trader.line(), None)


def test_closing_with_queued_replies(server):
    for quit_command in (True, False):
        trader = server.trader("a", rcvbuf=2048)
        trader.send("BUY JNST 1 1\n" * 20000)
        if quit_command:
            trader.send("QUIT\n")
        else:
            trader.sock.shutdown(socket.SHUT_WR)
        replies = 0
        while trader.line() is not None:
            replies += 1
        equal(replies, 20000)


def test_slow_reader(server):
    slow, normal = server.subscriber("JNST", rcvbuf=2048), server.subscriber("JNST")
    trader = server.trader("a")
    batch = "BUY JNST 1000000000 2000000000\nSELL JNST 1000000000 2000000000\n" * 100
    for _ in range(600):
        trader.send(batch)
        trader.skip_lines(400)
        normal.skip_lines(100)
    received = 0
    while slow.line() is not None:
        received += 1
    assert received < 60000, "slow client was never dropped"


def test_out_of_file_descriptors():
    server = Server(max_fds=20)
    try:
        clients = [server.client() for _ in range(30)]
        equal(clients[0].ask("LOGIN first"), "OK")
        before = server.cpu_seconds()
        time.sleep(1)
        used = server.cpu_seconds() - before
        assert used < 0.3, f"server used {used:.2f}s of CPU in 1s while idle"
        equal(clients[1].ask("LOGIN second"), "OK")
        for client in clients[:25]:
            client.sock.close()
        equal(clients[-1].ask("LOGIN last"), "OK")
    finally:
        server.process.kill()
        server.process.wait()


def run(test):
    if test is test_out_of_file_descriptors:
        test()
        return
    server = Server()
    try:
        test(server)
        assert server.process.poll() is None, "server crashed"
    finally:
        server.process.terminate()
        code = server.process.wait(30)
    equal(code, 0)


def main():
    tests = [value for name, value in globals().items() if name.startswith("test_")]
    failed = 0
    for test in tests:
        try:
            run(test)
            print(f"PASS {test.__name__}")
        except (AssertionError, OSError) as error:
            failed += 1
            print(f"FAIL {test.__name__}: {error}")
    print(f"{len(tests) - failed} of {len(tests)} passed")
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()

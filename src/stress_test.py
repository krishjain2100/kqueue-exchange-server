import resource
import socket
import sys
import time

def run_stress_test(target_ip, target_port, target_connections):
    sockets = []
    source_ips = []
    for i in range(1, 7):  
        source_ips.append(f"127.0.0.{i}")
    
    print(f"Targeting {target_ip}:{target_port}...")
    
    try:
        for i in range(target_connections):
            src_ip = source_ips[i % len(source_ips)]
            s = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
            s.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 4096)
            s.setsockopt(socket.SOL_SOCKET, socket.SO_SNDBUF, 4096)
            s.bind((src_ip, 0))
            s.connect((target_ip, target_port))
            sockets.append(s)
            if len(sockets) % 1000 == 0:
                print(f"Connected: {len(sockets)}")
                time.sleep(0.01)
            if len(sockets) % 10000 == 0: # pause to take readings
                time.sleep(5)
    except Exception as e:
        print(f"\nFailed after {len(sockets)} connections. Reason: {e}")
    print(f"\nTotal active connections: {len(sockets)}")
    print("Holding connections open. Check server memory! Press Ctrl+C to exit...")
    try:
        while True:
            time.sleep(10)
    except KeyboardInterrupt:
        print("\nClosing sockets...")
        for s in sockets:
            s.close()

if __name__ == "__main__":
    # usage: stress_test.py [connections] [port]
    count = int(sys.argv[1]) if len(sys.argv) > 1 else 70000
    port = int(sys.argv[2]) if len(sys.argv) > 2 else 8888
    hard = resource.getrlimit(resource.RLIMIT_NOFILE)[1]
    resource.setrlimit(resource.RLIMIT_NOFILE, (hard, hard))
    run_stress_test("127.0.0.1", port, count)

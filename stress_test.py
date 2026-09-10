import socket
import time

def run_stress_test(target_ip, target_port, target_connections):
    sockets = []
    source_ips = []
    for i in range(1, 5):  
        source_ips.append(f"127.0.0.{i}")
    
    print(f"Targeting {target_ip}:{target_port}...")
    
    try:
        for i in range(target_connections):
            src_ip = source_ips[i % len(source_ips)]
            s = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
            s.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 4096) # Set receive buffer size
            s.setsockopt(socket.SOL_SOCKET, socket.SO_SNDBUF, 4096) # Set send buffer size
            s.bind((src_ip, 0))  # Bind to a specific local IP and let the OS pick an available port (0)
            s.connect((target_ip, target_port))
            sockets.append(s)
            if len(sockets) % 1000 == 0:
                print(f"Connected: {len(sockets)}")
                time.sleep(0.01) # Give the OS network stack a brief micro-rest
            if len(sockets) % 10000 == 0: # Pause every 10,000 connections to take readings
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
    run_stress_test("127.0.0.1", 8888, 110000)
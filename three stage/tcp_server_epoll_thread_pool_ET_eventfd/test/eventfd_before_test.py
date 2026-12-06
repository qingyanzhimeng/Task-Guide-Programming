import socket
import time
import statistics

HOST = "127.0.0.1"
PORT = 8080

TEST_COUNT = 30
REQUEST_INTERVAL = 0.05

sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
sock.settimeout(3)
sock.connect((HOST, PORT))

latencies = []

print("===== eventfd baseline test =====")
print(f"requests : {TEST_COUNT}")
print()

for i in range(TEST_COUNT):
    command = f"{i}+1\n".encode()

    start = time.perf_counter()

    sock.sendall(command)

    received = bytearray()

    while b"\n" not in received:
        data = sock.recv(4096)

        if not data:
            raise RuntimeError("server closed connection")

        received.extend(data)

    end = time.perf_counter()

    latency_ms = (end - start) * 1000
    latencies.append(latency_ms)

    response = bytes(received).split(b"\n", 1)[0].decode(
        errors="replace"
    )

    print(
        f"[{i:02d}] "
        f"{response:<25} "
        f"RTT = {latency_ms:8.3f} ms"
    )

    # 保证一次只有一个 outstanding request。
    # 当前请求收到响应以后，才发送下一条。
    time.sleep(REQUEST_INTERVAL)

sock.close()

print()
print("===== statistics =====")

print(f"min     : {min(latencies):8.3f} ms")
print(f"max     : {max(latencies):8.3f} ms")
print(f"average : {statistics.mean(latencies):8.3f} ms")
print(f"median  : {statistics.median(latencies):8.3f} ms")

fast = sum(x < 50 for x in latencies)
middle = sum(50 <= x < 500 for x in latencies)
slow = sum(500 <= x < 900 for x in latencies)
timeout_like = sum(x >= 900 for x in latencies)

print()
print("latency distribution:")
print(f"< 50 ms       : {fast}")
print(f"50 ~ 500 ms   : {middle}")
print(f"500 ~ 900 ms  : {slow}")
print(f">= 900 ms      : {timeout_like}")
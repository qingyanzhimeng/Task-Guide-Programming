import socket
import time

HOST = "127.0.0.1"
PORT = 8080

# 故意制造超过一次 recv(1024) 的数据
N = 300

commands = [f"{i}+1\n" for i in range(N)]
payload = "".join(commands).encode()

print(f"commands      : {N}")
print(f"payload bytes : {len(payload)}")

sock = socket.create_connection((HOST, PORT))
sock.settimeout(15)

start = time.perf_counter()

# 关键：
# 一次性把全部命令交给 TCP
sock.sendall(payload)

received = bytearray()

try:
    while received.count(b"\n") < N:
        data = sock.recv(65536)

        if not data:
            print("server closed connection")
            break

        received.extend(data)

except socket.timeout:
    print("TIMEOUT while waiting for responses")

elapsed = time.perf_counter() - start

lines = bytes(received).splitlines()

print()
print(f"received lines: {len(lines)}")
print(f"elapsed       : {elapsed:.3f}s")

print("\nfirst responses:")
for line in lines[:10]:
    print(line.decode(errors="replace"))

print("\nlast responses:")
for line in lines[-10:]:
    print(line.decode(errors="replace"))

if len(lines) == N:
    print("\n[PASS] all responses received")
else:
    print(f"\n[FAIL] expected {N}, got {len(lines)}")

sock.close()
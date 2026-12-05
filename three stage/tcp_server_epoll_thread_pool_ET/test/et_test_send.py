import socket
import time

HOST = "127.0.0.1"
PORT = 8080

# 先用 5000。
# 如果你的 Linux socket buffer 比较大，没有触发 EAGAIN，
# 后面再提高到 10000。
N = 5000

# 每条命令接近 900 字节，
# 这样服务器产生的响应也接近 900 字节。
COMMAND_SIZE = 900

sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)

# 故意让客户端接收缓冲区很小，
# 更容易制造 TCP 接收窗口压力。
sock.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 1024)

sock.settimeout(30)
sock.connect((HOST, PORT))

actual_rcvbuf = sock.getsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF)

print(f"SO_RCVBUF      : {actual_rcvbuf}")
print(f"commands       : {N}")
print(f"command size   : about {COMMAND_SIZE} bytes")
print()

print("[1] sending requests, but NOT reading responses...")

start = time.perf_counter()

for i in range(N):
    # 例如：
    #
    # 123+1<很多空格>\n
    #
    # stod 可以解析数字，
    # 而服务器 Response 又会包含原始 command，
    # 所以可以制造较大的响应。
    expression = f"{i}+1"

    padding = " " * (COMMAND_SIZE - len(expression))

    command = (expression + padding + "\n").encode()

    sock.sendall(command)

    # 每 5 条稍微停一下。
    # 避免我们测试的其实只是 TASK_NUM=5 导致的大量 server busy。
    if (i + 1) % 5 == 0:
        time.sleep(0.01)

send_finished = time.perf_counter()

print(f"[2] all {N} requests sent")
print(f"    sending took {send_finished - start:.3f}s")

# 最关键的地方：
# 故意完全不调用 recv()
print()
print("[3] stop reading for 5 seconds...")
print("    watch server output for: [ET-3] send hit EAGAIN")

time.sleep(5)

print()
print("[4] start reading again...")

received = bytearray()

try:
    while received.count(b"\n") < N:
        data = sock.recv(65536)

        if not data:
            print("server closed connection")
            break

        received.extend(data)

except socket.timeout:
    print("TIMEOUT while reading responses")

elapsed = time.perf_counter() - start

lines = bytes(received).splitlines()

busy_count = sum(
    1 for line in lines
    if line.strip() == b"server busy"
)

print()
print("===== result =====")
print(f"received lines : {len(lines)}")
print(f"server busy    : {busy_count}")
print(f"elapsed        : {elapsed:.3f}s")

if len(lines) == N:
    print("[PASS] all responses eventually received")
else:
    print(f"[FAIL] expected {N}, got {len(lines)}")

sock.close()
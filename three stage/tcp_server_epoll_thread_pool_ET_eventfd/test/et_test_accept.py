import socket
import threading
import time

HOST = "127.0.0.1"
PORT = 8080

CLIENTS = 8

barrier = threading.Barrier(CLIENTS)
results = [None] * CLIENTS


def client_task(index):
    sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    sock.settimeout(5)

    try:
        # 所有线程准备好以后尽量同时 connect
        barrier.wait()

        sock.connect((HOST, PORT))

        # 每个连接发送一个自己的命令
        command = f"{index}+100\n".encode()
        sock.sendall(command)

        data = b""

        while b"\n" not in data:
            part = sock.recv(1024)

            if not part:
                break

            data += part

        results[index] = data.decode(errors="replace").strip()

        # 暂时保持连接，避免刚连上立即关闭
        time.sleep(1)

    except Exception as e:
        results[index] = f"ERROR: {e}"

    finally:
        sock.close()


threads = []

for i in range(CLIENTS):
    t = threading.Thread(target=client_task, args=(i,))
    threads.append(t)
    t.start()

for t in threads:
    t.join()


print("===== results =====")

passed = 0

for i, result in enumerate(results):
    print(f"client {i}: {result}")

    if result is not None and not result.startswith("ERROR"):
        passed += 1

print()
print(f"connected/responded: {passed}/{CLIENTS}")

if passed == CLIENTS:
    print("[PASS] all clients were accepted and responded")
else:
    print("[FAIL] some clients were not handled")
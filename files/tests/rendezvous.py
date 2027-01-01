#!/usr/bin/env python3
"""Talks to the rendezvous server as games and players do: rendezvous.py Avaris"""

import socket
import subprocess
import sys
import time

GAME = "0123456789abcdef" * 2


def free_port():
    # It has to be free for both.
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as udp:
        udp.bind(("127.0.0.1", 0))
        return udp.getsockname()[1]


class Client:
    def __init__(self, port):
        self.socket = socket.create_connection(("127.0.0.1", port), 5)
        self.data = b""

    def put(self, verb, about="-", text=""):
        self.socket.sendall(f"{verb} {about} {len(text)}\n{text}".encode())

    def get(self):
        """Verb, about and text, or None at the end."""
        while True:
            line, found, rest = self.data.partition(b"\n")
            if found:
                verb, about, size = line.decode().split(" ")
                if len(rest) >= int(size):
                    self.data = rest[int(size):]
                    return verb, about, rest[:int(size)].decode()
            data = self.socket.recv(4096)
            if not data:
                return None
            self.data += data


def check(port):
    def ask(*message):
        client = Client(port)
        client.put(*message)
        return client

    def expect(answer, verb, about=None):
        assert answer and answer[0] == verb and about in (None, answer[1]), (answer, verb, about)
        return answer[2]

    host = ask("HOST", GAME, "name=Test\tA\nmap=DM-A\nplayers=1\nmax=8")
    expect(host.get(), "WELCOME", "127.0.0.1")
    client = ask("LIST")
    assert expect(client.get(), "LIST") == f"{GAME}\tTest A\tDM-A\t\t1\t8\t\t\t\n"
    assert client.get() is None

    guest = ask("GUEST", GAME)
    expect(guest.get(), "WELCOME")
    guest.put("OFFER", "-", "my offer")
    offer = host.get()
    assert expect(offer, "OFFER") == "my offer" and offer[1].endswith("/127.0.0.1")
    host.put("ANSWER", offer[1].split("/")[0], "my answer")
    assert expect(guest.get(), "ANSWER", "-") == "my answer"

    guest = ask("GUEST", GAME)
    guest.get()
    guest.put("OFFER", "-", "x")
    host.put("REFUSE", host.get()[1].split("/")[0], "full")
    expect(guest.get(), "ERROR", "refused")

    guest = ask("GUEST", "f" * 32)
    answer = guest.get()
    expect(guest.get() if answer[0] == "WELCOME" else answer, "ERROR", "unknown")
    for wrong in (b"GET / HTTP/1.1\r\nHost: x\r\n\r\n", b"A" * 500, b"OFFER - 1\nx"):
        client = Client(port)
        client.socket.sendall(wrong)
        answer = client.get()
        assert answer is None or answer[0] == "ERROR", answer

    host.put("STATE", "-", "name=Changed\nmap=DM-B")
    host.put("PING")
    expect(host.get(), "PONG")
    assert "\tChanged\tDM-B\t" in expect(ask("LIST").get(), "LIST")
    host.socket.close()
    time.sleep(0.5)
    assert expect(ask("LIST").get(), "LIST") == ""


def main():
    port = free_port()
    server = subprocess.Popen([sys.argv[1], "-rendezvous", f"-port={port}", "-quiet"])
    try:
        for _ in range(100):
            try:
                Client(port).socket.close()
                break
            except ConnectionError:
                time.sleep(0.05)
        check(port)
    finally:
        server.terminate()
        result = server.wait(10)
    assert result == 0, result
    print("PASS")


if __name__ == "__main__":
    main()

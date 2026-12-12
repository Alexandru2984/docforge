#!/usr/bin/env python3
"""Run the publication integration suite with a disposable PostgreSQL fault fixture."""

import argparse
import asyncio
import os
from pathlib import Path
import struct
import tempfile


PORT = 5432
FAULTS = {b"df-lost-ack", b"df-before-commit", b"df-reconcile-offline"}


async def payload(reader):
    length = await reader.readexactly(4)
    size = struct.unpack("!I", length)[0]
    if not 4 <= size <= 4 * 1024 * 1024:
        raise ValueError("unexpected frame length in the PostgreSQL test fixture")
    return length, await reader.readexactly(size - 4)


async def bridge(client, client_writer, upstream, observed):
    server_writer = None
    try:
        length, startup = await payload(client)
        if startup[:4] != b"\x00\x03\x00\x00":
            raise ValueError("the PostgreSQL fixture requires plaintext protocol 3")
        fields = startup[4:-1].split(b"\0")
        parameters = dict(zip(fields[::2], fields[1::2]))
        mode = parameters.get(b"application_name")
        if mode not in FAULTS:
            raise ValueError("unexpected test client")
        server, server_writer = await upstream()
        server_writer.write(length + startup)
        await server_writer.drain()

        commits = 0
        ending_publication = False
        committed = False

        async def send_requests():
            nonlocal commits, ending_publication
            while True:
                kind = await client.readexactly(1)
                length, body = await payload(client)
                if kind == b"Q":
                    sql = body.rstrip(b"\0").strip().upper()
                    if sql == b"COMMIT":
                        commits += 1
                        # Pool setup and manifest registration complete first.
                        ending_publication = commits == 3
                        if ending_publication and mode == b"df-before-commit":
                            observed.add(mode)
                            return
                    elif sql.startswith(b"BEGIN") and commits == 1 and mode == b"df-reconcile-offline":
                        observed.add(mode)
                        return
                server_writer.write(kind + length + body)
                await server_writer.drain()

        async def receive_responses():
            nonlocal committed
            while True:
                kind = await server.readexactly(1)
                length, body = await payload(server)
                if ending_publication and mode == b"df-lost-ack":
                    if kind == b"C" and body == b"COMMIT\0":
                        committed = True
                    if kind == b"Z":
                        if not committed or body != b"I":
                            raise RuntimeError("PostgreSQL did not confirm the publication commit")
                        observed.add(mode)
                        return
                else:
                    client_writer.write(kind + length + body)
                    await client_writer.drain()

        requests = asyncio.create_task(send_requests())
        responses = asyncio.create_task(receive_responses())
        done, pending = await asyncio.wait((requests, responses), return_when=asyncio.FIRST_COMPLETED)
        for task in pending:
            task.cancel()
        await asyncio.gather(*pending, return_exceptions=True)
        for task in done:
            task.result()
    except (asyncio.IncompleteReadError, ConnectionError):
        pass
    finally:
        client_writer.close()
        if server_writer is not None:
            server_writer.close()


async def run(args):
    async def upstream():
        if args.upstream_socket:
            return await asyncio.open_unix_connection(
                str(args.upstream_socket / f".s.PGSQL.{args.upstream_port}")
            )
        return await asyncio.open_connection("127.0.0.1", args.upstream_port)

    observed = set()
    with tempfile.TemporaryDirectory(prefix="docforge-wire-") as directory:
        server = await asyncio.start_unix_server(
            lambda read, write: bridge(read, write, upstream, observed),
            path=Path(directory) / f".s.PGSQL.{PORT}",
        )
        async with server:
            env = dict(os.environ, DOCFORGE_TEST_FAULT_SOCKET=directory)
            child = await asyncio.create_subprocess_exec(*args.command, env=env)
            try:
                status = await asyncio.wait_for(child.wait(), timeout=100)
            except TimeoutError:
                child.kill()
                await child.wait()
                raise
            if status != 0:
                return status
            if observed != FAULTS:
                raise RuntimeError(f"database fault fixture did not exercise {sorted(FAULTS - observed)}")
        print("Observed all three publication connection faults")
    return 0


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--upstream-socket", type=Path)
    parser.add_argument("--upstream-port", type=int, default=PORT)
    parser.add_argument("command", nargs=argparse.REMAINDER)
    args = parser.parse_args()
    if args.command[:1] == ["--"]:
        args.command.pop(0)
    if not os.environ.get("DOCFORGE_TEST_DATABASE") or not args.command:
        parser.error("set the isolated test DSN and provide a test command")
    if args.upstream_socket is None and os.environ.get("GITHUB_ACTIONS") != "true":
        parser.error("a private PostgreSQL socket directory is required outside hosted CI")
    raise SystemExit(asyncio.run(run(args)))

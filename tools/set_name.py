#!/usr/bin/env python3
"""Set the name a board shows on its start-up screen (the Matter node label).

    tools/set_name.py SERIAL NAME [--server ws://127.0.0.1:5580/ws]
    tools/set_name.py --list

SERIAL is the serial number Home Assistant shows on the device page (or any
unambiguous part of it). An empty NAME ("")
brings back the default "NTW-xxxx". Talks to the Matter server that Home
Assistant uses; needs the Python package "websockets".
"""

import argparse
import asyncio
import json
import sys

import websockets

SERIAL = "0/40/15"  # Basic Information: SerialNumber
LABEL = "0/40/5"  # Basic Information: NodeLabel


async def call(ws, command, **args):
    await ws.send(json.dumps({"message_id": command, "command": command, "args": args}))
    while True:
        reply = json.loads(await ws.recv())
        if reply.get("message_id") == command:  # skip event messages
            if "error_code" in reply:
                sys.exit(f"{command} failed: {reply}")
            return reply.get("result")


async def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("serial", nargs="?")
    parser.add_argument("name", nargs="?")
    parser.add_argument("--list", action="store_true", help="list the paired devices")
    parser.add_argument("--server", default="ws://127.0.0.1:5580/ws")
    args = parser.parse_args()
    if not args.list and (args.serial is None or args.name is None):
        parser.error("give SERIAL and NAME, or --list")
    if args.name is not None and len(args.name.encode()) > 32:
        sys.exit("the name must not be longer than 32 bytes")

    async with websockets.connect(args.server, max_size=None) as ws:
        await ws.recv()  # server info
        nodes = await call(ws, "get_nodes")
        if args.list:
            for n in nodes:
                a = n["attributes"]
                print(n["node_id"], a.get(SERIAL), repr(a.get(LABEL)))
            return
        wanted = args.serial.upper()
        found = [n for n in nodes if wanted in str(n["attributes"].get(SERIAL, "")).upper()]
        if len(found) != 1:
            sys.exit(f"{len(found)} devices match serial number {args.serial!r}; try --list")
        node_id = found[0]["node_id"]
        result = await call(ws, "write_attribute", node_id=node_id, attribute_path=LABEL, value=args.name)
        print(f"node {node_id}: {result}")


if __name__ == "__main__":
    asyncio.run(main())

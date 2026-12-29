#!/usr/bin/env python3
"""Runs Sculta-Pipe source through the Sculta MCP server and exports the scene.

Usage: cat common.sculta BODY.sculta | sculta_eval.py OUT.glb

The same server that agents model with (`sculta-mcp`, JSON-RPC over stdio, one
message a line) builds the shipped models, so there is no second Sculta binary
to keep in step. SCULTA_MCP names another server binary. Prints Sculta's report;
exit status 1 on an error.
"""
import json
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
SERVER = os.environ.get("SCULTA_MCP", os.path.join(HERE, "../../../sculta/target/release/sculta-mcp"))


def evaluate(src, out=None, timeout=300):
    """(ok, report) of evaluating src in a fresh scene; out: a scene export path."""
    args = {"code": src, "scene": True, "strict": True}
    if out:
        args["out"] = [os.path.abspath(out)]
    calls = [
        {"jsonrpc": "2.0", "id": 1, "method": "initialize",
         "params": {"protocolVersion": "2024-11-05", "capabilities": {}, "clientInfo": {"name": "build", "version": "1"}}},
        {"jsonrpc": "2.0", "method": "notifications/initialized"},
        {"jsonrpc": "2.0", "id": 2, "method": "tools/call", "params": {"name": "eval", "arguments": args}},
    ]
    p = subprocess.run([SERVER], input="".join(json.dumps(c) + "\n" for c in calls),
                       capture_output=True, text=True, timeout=timeout)
    for line in p.stdout.splitlines():
        r = json.loads(line)
        if r.get("id") != 2:
            continue
        if "error" in r:
            return False, "ERR: " + r["error"]["message"]
        text = "\n".join(c["text"] for c in r["result"]["content"] if c.get("type") == "text")
        ok = not r["result"].get("isError") and not any(l.startswith("ERR") for l in text.splitlines())
        return ok, text
    return False, "ERR: no answer from " + SERVER + ": " + p.stderr[-500:]


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    good, report = evaluate(sys.stdin.read(), sys.argv[1])
    print(report)
    sys.exit(0 if good else 1)

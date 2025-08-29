# PMD Receive Path Repro (Client-Side)

This pair of tools reproduces a client-side decompression fault when using `permessage-deflate` (with context takeover) by stressing the WebSocket receive path with a 1-byte read buffer.

## Build

```bash
cmake -S . -B build -DBeast_BUILD_EXAMPLES=ON
cmake --build build -j
```

## Run (One-Click Repro)

1) Start the server that negotiates PMD and sends many messages:

```bash
./build/example/repro/beast_pmd_server_writer 0.0.0.0 8080 200 256
```

2) Start the client that enables PMD and reads with a tiny buffer (default 1 byte):

```bash
./build/example/repro/beast_pmd_client_smallbuf 127.0.0.1 8080 /
```

You should soon observe `read_some ec=...` on the client side (e.g., inflate invalid data), along with a summary line reporting counts of read calls, total bytes, and completed messages.

## Notes

- Both peers enable `permessage-deflate` without `*_no_context_takeover`, window bits 15.
- The server sends many large, compressible messages to exercise cross-message context.
- The client constrains `avail_out` by reading 1 byte at a time to stress the end-of-message inflate phase.
- If it doesn’t reproduce quickly, increase message count/size on the server (e.g., `1000 512`).

## Optional

- The client accepts an optional `buf_bytes` argument to adjust read buffer (default 1):

```bash
./beast_pmd_client_smallbuf <host> <port> [target] [buf_bytes]
```


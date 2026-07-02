# Low-Latency TCP Header Construction (Case Study + Demo)

A case study and runnable demo covering techniques from freelance work debugging a **kernel-bypass TCP driver** for a low-latency trading system, built on **ExaNIC/ExaSock** hardware and libraries.

Since ExaNIC/ExaSock are commercial, licensed products, this repo doesn't contain the original client code — instead it's a write-up of the real debugging work, plus a **standalone, runnable demo** of the core technique (manual header construction with a reusable "preload buffer") using standard Linux raw sockets so anyone can compile and run it.

## Background: what kernel bypass is and why it matters

Normal network I/O goes through the OS kernel's networking stack — the NIC hands a packet to the kernel, which copies it into a socket buffer, processes it through the TCP/IP stack, and eventually wakes up the application. Every one of those steps costs time, typically tens of microseconds.

For high-frequency trading, tens of microseconds is often the entire budget. **Kernel-bypass** networking (what ExaNIC/ExaSock, and similar tech like Solarflare OpenOnload, provide) lets an application talk to the NIC hardware almost directly, skipping most of the kernel stack. The tradeoff: the application now has to handle a lot of what the kernel used to do for it — including, in some send paths, constructing raw packet headers by hand.

## The real project

I worked on a custom C++ class (`exanic_tcp_unicast_t`) wrapping ExaSock's kernel-bypass socket API for a client's trading infrastructure. The work involved:

- Debugging real compilation/integration errors in a "preload/commit" send pattern — building a reusable header template once, then patching only the fields that change per-packet on the hot send path (see `src/header_builder.hpp` for a generic version of this pattern)
- Diagnosing a subtle bug by comparing `tcpdump` captures of working vs. broken packet exchanges (see `docs/debugging-methodology.md` for the full method)
- Working with `-march=native` and other HFT-grade compiler optimization flags

## This repo's demo

`src/header_builder.hpp` + `src/raw_socket_sender.cpp` demonstrate the same **preload-buffer header construction pattern** in a generic, compilable form using Linux raw sockets (no licensed libraries required):

- Build a full IP+TCP header template once (`buildHeaderTemplate`)
- On each send, patch only the fields that actually vary — sequence number, ack number, flags — and recompute checksums (`fillVariableFields`)
- This separation is exactly what makes the hot path fast: the expensive part (building most of the header) happens once, not on every packet

### Build & run

```bash
cd src
g++ -O2 -o sender raw_socket_sender.cpp
sudo ./sender 127.0.0.1 5000    # raw sockets need root / CAP_NET_RAW
```

> Note: this sends raw SYN-flagged packets for demonstration purposes only — it's not a full TCP handshake implementation. Run it against your own loopback/test environment.

## What I'd extend this with

- Full pseudo-header TCP checksum calculation (noted but simplified in the demo)
- A minimal state machine for a real handshake (SYN → SYN-ACK → ACK)
- Benchmarking preload-buffer vs. build-from-scratch latency to quantify the actual savings

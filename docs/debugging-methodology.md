# Debugging notes: packet capture comparison methodology

When a kernel-bypass TCP driver misbehaves, you generally can't attach a
normal debugger to see what's actually going out on the wire — the whole
point of kernel bypass is that packets skip the normal kernel networking
stack, so standard OS-level tooling doesn't intercept them the way it would
for a regular socket. What you *do* have is `tcpdump`.

## Method

1. Capture packets from a known-**good** run and a known-**bad** run separately:
   ```bash
   sudo tcpdump -i <interface> -w good.pcap
   sudo tcpdump -i <interface> -w bad.pcap
   ```
2. Open both in Wireshark and diff header-by-header on matching packets
   (same sequence position in the exchange): IP header fields, TCP flags,
   sequence/ack numbers, checksums, window size.
3. Look specifically for fields that are supposed to be static across a
   session vs. ones that should increment — a static field that's wrongly
   changing (or a changing field that's stuck) usually points straight at
   the bug.

## What this actually caught, in practice

In the real project, this comparison surfaced a checksum field that wasn't
being recomputed after the sequence number was patched on a reused header
buffer — the header template was being reused correctly, but one derived
field wasn't being refreshed along with it. That's the kind of bug that's
close to invisible from reading source code alone, since the code *looks*
correct — it only shows up when you compare what's actually leaving the
wire between a working and a broken run.

## General takeaway

For any hand-rolled packet construction code (as opposed to using the OS
socket API, which handles this for you), treat every derived/computed field
(checksums, lengths) as something that must be explicitly re-derived any
time an upstream field it depends on changes. It's easy to update one field
and forget the checksum depends on it.

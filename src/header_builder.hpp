// header_builder.hpp
//
// Builds a reusable IPv4 + TCP header "template" for raw-socket sends.
//
// The core idea (borrowed directly from kernel-bypass NIC libraries used in
// low-latency trading systems): building a full header from scratch on every
// send is wasted work when most fields never change between packets. Instead,
// build the header ONCE, and on each send only patch the few fields that
// actually vary (sequence number, ack number, checksum) before handing the
// buffer to the network layer. This is the same "preload buffer" pattern
// used by kernel-bypass TCP stacks to shave overhead off the hot send path.

#pragma once
#include <cstdint>
#include <cstring>
#include <netinet/ip.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>

struct HeaderTemplate {
    uint8_t buffer[sizeof(iphdr) + sizeof(tcphdr)];
    iphdr*  ip;
    tcphdr* tcp;
};

// Computes the standard Internet checksum (RFC 1071) over a header/data span.
inline uint16_t checksum16(const void* data, size_t len) {
    const uint16_t* buf = static_cast<const uint16_t*>(data);
    uint32_t sum = 0;
    for (; len > 1; len -= 2) sum += *buf++;
    if (len == 1) sum += *reinterpret_cast<const uint8_t*>(buf);
    while (sum >> 16) sum = (sum & 0xFFFF) + (sum >> 16);
    return static_cast<uint16_t>(~sum);
}

// Builds the header template once. Fields that change per-packet (seq, ack,
// checksum) are left as zero here and patched in fillVariableFields().
inline HeaderTemplate buildHeaderTemplate(uint32_t srcIp, uint32_t dstIp,
                                           uint16_t srcPort, uint16_t dstPort) {
    HeaderTemplate t{};
    std::memset(t.buffer, 0, sizeof(t.buffer));

    t.ip  = reinterpret_cast<iphdr*>(t.buffer);
    t.tcp = reinterpret_cast<tcphdr*>(t.buffer + sizeof(iphdr));

    t.ip->ihl      = 5;
    t.ip->version  = 4;
    t.ip->tot_len  = htons(sizeof(iphdr) + sizeof(tcphdr));
    t.ip->ttl      = 64;
    t.ip->protocol = IPPROTO_TCP;
    t.ip->saddr    = srcIp;
    t.ip->daddr    = dstIp;

    t.tcp->source  = htons(srcPort);
    t.tcp->dest    = htons(dstPort);
    t.tcp->doff    = 5;
    t.tcp->window  = htons(65535);

    return t;
}

// Patches the fields that vary between sends and recomputes checksums.
// This is the function that runs on the hot path — everything else in the
// header template was already built once and is reused as-is.
inline void fillVariableFields(HeaderTemplate& t, uint32_t seq, uint32_t ack,
                                bool syn, bool ack_flag, bool fin) {
    t.tcp->seq = htonl(seq);
    t.tcp->ack_seq = htonl(ack);
    t.tcp->syn = syn;
    t.tcp->ack = ack_flag;
    t.tcp->fin = fin;

    t.tcp->check = 0;
    t.ip->check  = 0;
    t.ip->check  = checksum16(t.ip, sizeof(iphdr));
    // A real TCP checksum also needs the pseudo-header (src/dst IP, protocol,
    // TCP length) — omitted here for brevity; see docs/notes.md.
}

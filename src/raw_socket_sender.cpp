// raw_socket_sender.cpp
//
// Minimal demo of the "preload buffer" pattern for low-latency packet
// construction: build the header template once, then on the hot send path
// only patch the handful of fields that actually change per-packet.
//
// This uses a standard Linux raw socket (IPPROTO_RAW) rather than a
// kernel-bypass NIC library — the point here is to demonstrate the header
// construction technique in a form anyone can compile and run, not to
// replicate a specific vendor's kernel-bypass stack.
//
// Build:  g++ -O2 -o sender raw_socket_sender.cpp
// Run:    sudo ./sender <dst_ip> <dst_port>
//   (raw sockets require root / CAP_NET_RAW)

#include <iostream>
#include <cstring>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#include "header_builder.hpp"

int main(int argc, char** argv) {
    if (argc < 3) {
        std::cerr << "Usage: " << argv[0] << " <dst_ip> <dst_port>\n";
        return 1;
    }

    const char* dstIpStr = argv[1];
    uint16_t dstPort = static_cast<uint16_t>(std::stoi(argv[2]));

    int sock = socket(AF_INET, SOCK_RAW, IPPROTO_TCP);
    if (sock < 0) {
        perror("socket (are you running as root?)");
        return 1;
    }

    int on = 1;
    if (setsockopt(sock, IPPROTO_IP, IP_HDRINCL, &on, sizeof(on)) < 0) {
        perror("setsockopt(IP_HDRINCL)");
        return 1;
    }

    sockaddr_in dst{};
    dst.sin_family = AF_INET;
    dst.sin_port = htons(dstPort);
    inet_pton(AF_INET, dstIpStr, &dst.sin_addr);

    // --- Build the header template ONCE (this is the expensive part) ---
    uint32_t srcIp = inet_addr("127.0.0.1"); // demo source; replace as needed
    HeaderTemplate tmpl = buildHeaderTemplate(srcIp, dst.sin_addr.s_addr,
                                               /*srcPort=*/50000, dstPort);

    // --- Hot path: patch variable fields and send, repeated N times ---
    uint32_t seq = 1000;
    const int packetsToSend = 5;

    for (int i = 0; i < packetsToSend; ++i) {
        fillVariableFields(tmpl, seq, /*ack=*/0, /*syn=*/true,
                            /*ack_flag=*/false, /*fin=*/false);

        ssize_t sent = sendto(sock, tmpl.buffer, sizeof(tmpl.buffer), 0,
                               reinterpret_cast<sockaddr*>(&dst), sizeof(dst));

        if (sent < 0) {
            perror("sendto");
        } else {
            std::cout << "Sent packet " << i << " (seq=" << seq << "), "
                      << sent << " bytes\n";
        }

        seq += 1; // demo increment only — real TCP seq tracking is stateful
        usleep(1000);
    }

    close(sock);
    return 0;
}

#include "net.h"

#include "console.h"
#include "pci.h"
#include "serial.h"
#include "timer.h"

namespace {

constexpr u16 kE1000Vendor = 0x8086;
constexpr u16 kE1000Device = 0x100E;

// e1000 register offsets.
constexpr u32 kRegCtrl = 0x0000;
constexpr u32 kRegIcr = 0x00C0;
constexpr u32 kRegImc = 0x00D8;
constexpr u32 kRegRctl = 0x0100;
constexpr u32 kRegTctl = 0x0400;
constexpr u32 kRegRdbal = 0x2800;
constexpr u32 kRegRdbah = 0x2804;
constexpr u32 kRegRdlen = 0x2808;
constexpr u32 kRegRdh = 0x2810;
constexpr u32 kRegRdt = 0x2818;
constexpr u32 kRegTdbal = 0x3800;
constexpr u32 kRegTdbah = 0x3804;
constexpr u32 kRegTdlen = 0x3808;
constexpr u32 kRegTdh = 0x3810;
constexpr u32 kRegTdt = 0x3818;
constexpr u32 kRegMta = 0x5200;
constexpr u32 kRegRal0 = 0x5400;
constexpr u32 kRegRah0 = 0x5404;

constexpr u32 kRxCount = 32;
constexpr u32 kTxCount = 8;
constexpr u32 kBufferSize = 2048;

struct RxDescriptor {
    u64 address;
    u16 length;
    u16 checksum;
    u8 status;
    u8 errors;
    u16 special;
} __attribute__((packed));

struct TxDescriptor {
    u64 address;
    u16 length;
    u8 cso;
    u8 command;
    u8 status;
    u8 css;
    u16 special;
} __attribute__((packed));

volatile u8* g_mmio = nullptr;
bool g_present = false;
u8 g_mac[6] = {0, 0, 0, 0, 0, 0};
u32 g_ip = 0;
u32 g_gateway = 0;
u8 g_gateway_mac[6] = {0, 0, 0, 0, 0, 0};
bool g_gateway_known = false;
u32 g_arp_ip = 0;

alignas(16) RxDescriptor g_rx[kRxCount];
alignas(16) TxDescriptor g_tx[kTxCount];
alignas(16) u8 g_rx_buffers[kRxCount][kBufferSize];
alignas(16) u8 g_tx_buffers[kTxCount][kBufferSize];
u32 g_rx_cur = 0;
u32 g_tx_cur = 0;
bool g_ping_reply = false;
u16 g_ping_seq = 0;

u32 reg_read(u32 offset) {
    return *reinterpret_cast<volatile u32*>(const_cast<u8*>(g_mmio) + offset);
}

void reg_write(u32 offset, u32 value) {
    *reinterpret_cast<volatile u32*>(const_cast<u8*>(g_mmio) + offset) = value;
}

void delay_ms(u32 milliseconds) {
    const u32 deadline = timer::ticks() + milliseconds / 10 + 1;
    while (timer::ticks() < deadline) {
        __asm__ volatile("pause");
    }
}

u32 make_ip(u8 a, u8 b, u8 c, u8 d) {
    return (static_cast<u32>(a) << 24) | (static_cast<u32>(b) << 16) |
           (static_cast<u32>(c) << 8) | d;
}

u16 ip_checksum(const u8* data, u32 length) {
    u32 sum = 0;
    for (u32 i = 0; i + 1 < length; i += 2) {
        sum += static_cast<u32>(data[i] << 8) | data[i + 1];
    }
    if (length & 1) {
        sum += static_cast<u32>(data[length - 1] << 8);
    }
    while (sum >> 16) {
        sum = (sum & 0xFFFF) + (sum >> 16);
    }
    return static_cast<u16>(~sum);
}

void mac_copy(u8* destination, const u8* source) {
    for (u32 i = 0; i < 6; ++i) {
        destination[i] = source[i];
    }
}

void udp_feed(u32 source_ip, u16 source_port, u16 destination_port, const u8* data,
              u32 length);
void tcp_feed(u32 source_ip, u32 header_offset, const u8* data, u32 length);

void frame_send(const u8* frame, u32 length) {
    if (!g_present || length > kBufferSize) {
        return;
    }
    const u32 index = g_tx_cur;
    u8* buffer = g_tx_buffers[index];
    for (u32 i = 0; i < length; ++i) {
        buffer[i] = frame[i];
    }
    g_tx[index].address = reinterpret_cast<u64>(buffer);
    g_tx[index].length = static_cast<u16>(length);
    g_tx[index].command = 0x0B;  // EOP | IFCS | RS
    g_tx[index].status = 0;
    g_tx_cur = (g_tx_cur + 1) % kTxCount;
    __asm__ volatile("" ::: "memory");
    reg_write(kRegTdt, g_tx_cur);

    const u32 deadline = timer::ticks() + 10;
    while ((g_tx[index].status & 0xFF) == 0 && timer::ticks() < deadline) {
        __asm__ volatile("pause");
    }
}

bool arp_lookup(u32 address, u8* out) {
    if (address == g_arp_ip && g_gateway_known) {
        mac_copy(out, g_gateway_mac);
        return true;
    }
    return false;
}

void send_arp_request(u32 target) {
    g_arp_ip = target;
    g_gateway_known = false;
    u8 frame[64];
    for (u32 i = 0; i < 6; ++i) {
        frame[i] = 0xFF;
        frame[6 + i] = g_mac[i];
    }
    frame[12] = 0x08;
    frame[13] = 0x06;
    frame[14] = 0x00;
    frame[15] = 0x01;  // ethernet
    frame[16] = 0x08;
    frame[17] = 0x00;  // ipv4
    frame[18] = 6;
    frame[19] = 4;
    frame[20] = 0x00;
    frame[21] = 0x01;  // request
    for (u32 i = 0; i < 6; ++i) {
        frame[22 + i] = g_mac[i];
        frame[32 + i] = 0;
    }
    frame[28] = static_cast<u8>(g_ip >> 24);
    frame[29] = static_cast<u8>(g_ip >> 16);
    frame[30] = static_cast<u8>(g_ip >> 8);
    frame[31] = static_cast<u8>(g_ip);
    frame[38] = static_cast<u8>(target >> 24);
    frame[39] = static_cast<u8>(target >> 16);
    frame[40] = static_cast<u8>(target >> 8);
    frame[41] = static_cast<u8>(target);
    for (u32 i = 0; i < 18; ++i) {
        frame[42 + i] = 0;
    }
    frame_send(frame, 60);
}

void send_icmp_echo(u32 destination, const u8* destination_mac, u16 sequence) {
    u8 frame[128];
    mac_copy(frame, destination_mac);
    mac_copy(frame + 6, g_mac);
    frame[12] = 0x08;
    frame[13] = 0x00;
    // IPv4 header.
    frame[14] = 0x45;
    frame[15] = 0x00;
    const u32 total = 20 + 8 + 32;  // IPv4 header + ICMP echo + payload
    frame[16] = static_cast<u8>(total >> 8);
    frame[17] = static_cast<u8>(total & 0xFF);
    frame[18] = static_cast<u8>(g_ping_seq >> 8);
    frame[19] = static_cast<u8>(g_ping_seq);
    frame[20] = 0;
    frame[21] = 0;
    frame[22] = 64;  // TTL
    frame[23] = 1;   // ICMP
    frame[24] = 0;  // checksum field must be zero while computing
    frame[25] = 0;
    // IPv4 source/destination addresses (header offsets 12 and 16).
    frame[26] = static_cast<u8>(g_ip >> 24);
    frame[27] = static_cast<u8>(g_ip >> 16);
    frame[28] = static_cast<u8>(g_ip >> 8);
    frame[29] = static_cast<u8>(g_ip);
    frame[30] = static_cast<u8>(destination >> 24);
    frame[31] = static_cast<u8>(destination >> 16);
    frame[32] = static_cast<u8>(destination >> 8);
    frame[33] = static_cast<u8>(destination);
    const u16 header_checksum = ip_checksum(frame + 14, 20);
    frame[24] = static_cast<u8>(header_checksum >> 8);
    frame[25] = static_cast<u8>(header_checksum);
    // ICMP echo request.
    u8* icmp = frame + 34;
    icmp[0] = 8;
    icmp[1] = 0;
    icmp[2] = 0;
    icmp[3] = 0;
    icmp[4] = 0x42;
    icmp[5] = 0x52;
    icmp[6] = static_cast<u8>(sequence >> 8);
    icmp[7] = static_cast<u8>(sequence);
    for (u32 i = 0; i < 32; ++i) {
        icmp[8 + i] = static_cast<u8>('a' + (i % 26));
    }
    const u16 icmp_checksum = ip_checksum(icmp, 40);
    icmp[2] = static_cast<u8>(icmp_checksum >> 8);
    icmp[3] = static_cast<u8>(icmp_checksum);
    frame_send(frame, 14 + 20 + 40);
}

void handle_arp(const u8* frame, u32 length) {
    if (length < 42) {
        return;
    }
    const u16 operation = static_cast<u16>((frame[20] << 8) | frame[21]);
    const u32 sender_ip = (static_cast<u32>(frame[28]) << 24) |
                          (static_cast<u32>(frame[29]) << 16) |
                          (static_cast<u32>(frame[30]) << 8) | frame[31];
    if (operation == 2 && sender_ip == g_arp_ip) {
        mac_copy(g_gateway_mac, frame + 22);
        g_gateway_known = true;
        serial::write("[net] arp reply\n");
        return;
    }
    if (operation == 1 && sender_ip == g_ip) {
        // Reply to ARP probes for our own address.
        u8 reply[64];
        mac_copy(reply, frame + 6);
        mac_copy(reply + 6, g_mac);
        reply[12] = 0x08;
        reply[13] = 0x06;
        for (u32 i = 14; i < 20; ++i) {
            reply[i] = frame[i];
        }
        reply[20] = 0x00;
        reply[21] = 0x02;
        mac_copy(reply + 22, g_mac);
        for (u32 i = 28; i < 34; ++i) {
            reply[i] = frame[i];
        }
        mac_copy(reply + 32, frame + 22);
        for (u32 i = 38; i < 42; ++i) {
            reply[i] = frame[i];
        }
        frame_send(reply, 60);
    }
}

void handle_ipv4(const u8* frame, u32 length) {
    if (length < 34 + 8) {
        return;
    }
    const u32 header_length = static_cast<u32>(frame[14] & 0x0F) * 4;
    // The captured frame can be padded to the Ethernet minimum; the IPv4 total
    // length field tells us the real payload size.
    const u32 ip_total = (static_cast<u32>(frame[16]) << 8) | frame[17];
    if (header_length < 20 || ip_total < header_length + 8 ||
        14 + ip_total > length) {
        return;
    }
    const u32 l4_length = ip_total - header_length;
    const u8 protocol = frame[23];
    const u8* payload = frame + 14 + header_length;
    const u32 source_ip = (static_cast<u32>(frame[26]) << 24) |
                          (static_cast<u32>(frame[27]) << 16) |
                          (static_cast<u32>(frame[28]) << 8) | frame[29];
    if (protocol == 17) {  // UDP
        if (l4_length >= 8) {
            const u16 source_port = static_cast<u16>((payload[0] << 8) | payload[1]);
            const u16 destination_port = static_cast<u16>((payload[2] << 8) | payload[3]);
            const u16 udp_length = static_cast<u16>((payload[4] << 8) | payload[5]);
            if (udp_length >= 8) {
                udp_feed(source_ip, source_port, destination_port, payload + 8,
                         udp_length - 8);
            }
        }
        return;
    }
    if (protocol == 6) {  // TCP
        tcp_feed(source_ip, header_length, payload, l4_length);
        return;
    }
    if (protocol == 1) {  // ICMP
        if (l4_length >= 8 && payload[0] == 0) {  // echo reply
            g_ping_reply = true;
        }
    }
}

void handle_frame(const u8* frame, u32 length) {
    if (length < 14) {
        return;
    }
    const u16 type = static_cast<u16>((frame[12] << 8) | frame[13]);
    if (type == 0x0806) {
        handle_arp(frame, length);
    } else if (type == 0x0800) {
        handle_ipv4(frame, length);
    }
}

void rx_drain() {
    for (u32 i = 0; i < kRxCount; ++i) {
        RxDescriptor& descriptor = g_rx[g_rx_cur];
        if ((descriptor.status & 0x01) == 0) {
            break;
        }
        const u32 length = descriptor.length;
            if (length > 14) {
            handle_frame(g_rx_buffers[g_rx_cur], length);
        }
        descriptor.status = 0;
        reg_write(kRegRdt, g_rx_cur);  // hand the descriptor back to the NIC
        g_rx_cur = (g_rx_cur + 1) % kRxCount;
    }
}


// ------------------------------------------------------------- UDP / DNS ---
constexpr u16 kDnsPort = 53;

u32 g_dns_address = 0;
bool g_dns_ready = false;
u16 g_dns_id = 0x6B72;
u16 g_local_port = 0xC000;

void send_ip(u32 destination, u8 protocol, const u8* payload, u32 length,
             const u8* destination_mac) {
    u8 frame[1600];
    if (length + 34 > sizeof(frame)) {
        return;
    }
    mac_copy(frame, destination_mac);
    mac_copy(frame + 6, g_mac);
    frame[12] = 0x08;
    frame[13] = 0x00;
    frame[14] = 0x45;
    frame[15] = 0x00;
    const u32 total = length + 20;
    frame[16] = static_cast<u8>(total >> 8);
    frame[17] = static_cast<u8>(total & 0xFF);
    frame[18] = 0;
    frame[19] = 1;
    frame[20] = 0;
    frame[21] = 0;
    frame[22] = 64;
    frame[23] = protocol;
    frame[24] = 0;
    frame[25] = 0;
    frame[26] = static_cast<u8>(g_ip >> 24);
    frame[27] = static_cast<u8>(g_ip >> 16);
    frame[28] = static_cast<u8>(g_ip >> 8);
    frame[29] = static_cast<u8>(g_ip);
    frame[30] = static_cast<u8>(destination >> 24);
    frame[31] = static_cast<u8>(destination >> 16);
    frame[32] = static_cast<u8>(destination >> 8);
    frame[33] = static_cast<u8>(destination);
    const u16 checksum = ip_checksum(frame + 14, 20);
    frame[24] = static_cast<u8>(checksum >> 8);
    frame[25] = static_cast<u8>(checksum);
    for (u32 i = 0; i < length; ++i) {
        frame[34 + i] = payload[i];
    }
    frame_send(frame, 14 + 20 + length);
}

u16 transport_checksum(u32 source, u32 destination, u8 protocol, const u8* segment,
                       u32 length) {
    u32 sum = 0;
    sum += (source >> 16) & 0xFFFF;
    sum += source & 0xFFFF;
    sum += (destination >> 16) & 0xFFFF;
    sum += destination & 0xFFFF;
    sum += protocol;
    sum += length;
    for (u32 i = 0; i + 1 < length; i += 2) {
        sum += static_cast<u32>(segment[i] << 8) | segment[i + 1];
    }
    if (length & 1) {
        sum += static_cast<u32>(segment[length - 1] << 8);
    }
    while (sum >> 16) {
        sum = (sum & 0xFFFF) + (sum >> 16);
    }
    return static_cast<u16>(~sum);
}

bool udp_send(u32 destination, u16 source_port, u16 destination_port, const u8* data,
              u32 length) {
    u8 segment[1024];
    if (length + 8 > sizeof(segment)) {
        return false;
    }
    segment[0] = static_cast<u8>(source_port >> 8);
    segment[1] = static_cast<u8>(source_port);
    segment[2] = static_cast<u8>(destination_port >> 8);
    segment[3] = static_cast<u8>(destination_port);
    const u32 total = length + 8;
    segment[4] = static_cast<u8>(total >> 8);
    segment[5] = static_cast<u8>(total & 0xFF);
    segment[6] = 0;
    segment[7] = 0;
    for (u32 i = 0; i < length; ++i) {
        segment[8 + i] = data[i];
    }
    if (!g_gateway_known) {
        send_arp_request(g_gateway);
        const u32 deadline = timer::ticks() + 100;
        while (!g_gateway_known && timer::ticks() < deadline) {
            rx_drain();
        }
        if (!g_gateway_known) {
            return false;
        }
    }
    send_ip(destination, 17, segment, total, g_gateway_mac);
    return true;
}

void dns_feed(const u8* data, u32 length) {
    if (length < 12 || g_dns_ready) {
        return;
    }
    const u16 id = static_cast<u16>((data[0] << 8) | data[1]);
    if (id != g_dns_id) {
        return;
    }
    const u16 flags = static_cast<u16>((data[2] << 8) | data[3]);
    if ((flags & 0x8000) == 0) {
        return;
    }
    const u16 questions = static_cast<u16>((data[4] << 8) | data[5]);
    const u16 answers = static_cast<u16>((data[6] << 8) | data[7]);
    u32 offset = 12;
    // Skip the question names.
    for (u16 q = 0; q < questions && offset < length; ++q) {
        while (offset < length && data[offset] != 0) {
            if ((data[offset] & 0xC0) == 0xC0) {
                offset += 2;
                break;
            }
            offset += 1 + data[offset];
        }
        if (offset < length && data[offset] == 0) {
            ++offset;
        }
        offset += 4;  // qtype + qclass
    }
    for (u16 a = 0; a < answers && offset + 10 < length; ++a) {
        if ((data[offset] & 0xC0) == 0xC0) {
            offset += 2;
        } else {
            while (offset < length && data[offset] != 0) {
                offset += 1 + data[offset];
            }
            ++offset;
        }
        if (offset + 10 > length) {
            return;
        }
        const u16 type = static_cast<u16>((data[offset] << 8) | data[offset + 1]);
        const u16 rd_length =
            static_cast<u16>((data[offset + 8] << 8) | data[offset + 9]);
        offset += 10;
        if (type == 1 && rd_length == 4 && offset + 4 <= length) {
            g_dns_address = (static_cast<u32>(data[offset]) << 24) |
                            (static_cast<u32>(data[offset + 1]) << 16) |
                            (static_cast<u32>(data[offset + 2]) << 8) | data[offset + 3];
            g_dns_ready = true;
            return;
        }
        offset += rd_length;
    }
}

void udp_feed(u32 source_ip, u16 source_port, u16 destination_port, const u8* data,
              u32 length) {
    (void)source_ip;
    if (destination_port == 0xC000) {
        dns_feed(data, length);
    }
    (void)source_port;
}

// ------------------------------------------------------------------- TCP ---
constexpr u16 kTcpWindow = 4096;
constexpr u32 kTcpRxCapacity = 16384;

struct TcpSocket {
    bool used;
    bool established;
    bool fin_received;
    bool reset;
    u32 remote_ip;
    u16 remote_port;
    u16 local_port;
    u32 send_sequence;
    u32 receive_sequence;
    u8 rx[kTcpRxCapacity];
    u32 rx_length;
};

TcpSocket g_tcp;

void tcp_send_segment(u16 source_port, u16 destination_port, u32 sequence, u32 ack,
                      u8 flags, const u8* data, u32 length) {
    u8 segment[1400];
    if (length + 20 > sizeof(segment)) {
        return;
    }
    segment[0] = static_cast<u8>(source_port >> 8);
    segment[1] = static_cast<u8>(source_port);
    segment[2] = static_cast<u8>(destination_port >> 8);
    segment[3] = static_cast<u8>(destination_port);
    segment[4] = static_cast<u8>(sequence >> 24);
    segment[5] = static_cast<u8>(sequence >> 16);
    segment[6] = static_cast<u8>(sequence >> 8);
    segment[7] = static_cast<u8>(sequence);
    segment[8] = static_cast<u8>(ack >> 24);
    segment[9] = static_cast<u8>(ack >> 16);
    segment[10] = static_cast<u8>(ack >> 8);
    segment[11] = static_cast<u8>(ack);
    segment[12] = 0x50;  // data offset 5
    segment[13] = flags;
    segment[14] = static_cast<u8>(kTcpWindow >> 8);
    segment[15] = static_cast<u8>(kTcpWindow);
    segment[16] = 0;
    segment[17] = 0;
    segment[18] = 0;
    segment[19] = 0;
    for (u32 i = 0; i < length; ++i) {
        segment[20 + i] = data[i];
    }
    const u16 checksum = transport_checksum(
        g_ip, g_tcp.remote_ip, 6, segment, length + 20);
    segment[16] = static_cast<u8>(checksum >> 8);
    segment[17] = static_cast<u8>(checksum);
    if (!g_gateway_known) {
        send_arp_request(g_gateway);
        const u32 deadline = timer::ticks() + 100;
        while (!g_gateway_known && timer::ticks() < deadline) {
            rx_drain();
        }
        if (!g_gateway_known) {
            return;
        }
    }
    send_ip(g_tcp.remote_ip, 6, segment, length + 20, g_gateway_mac);
}

void tcp_feed(u32 source_ip, u32 header_offset, const u8* data, u32 length) {
    (void)header_offset;
    if (!g_tcp.used || source_ip != g_tcp.remote_ip) {
        return;
    }
    if (length < 20) {
        return;
    }
    const u16 source_port = static_cast<u16>((data[0] << 8) | data[1]);
    const u16 destination_port = static_cast<u16>((data[2] << 8) | data[3]);
    if (source_port != g_tcp.remote_port || destination_port != g_tcp.local_port) {
        return;
    }
    const u32 sequence = (static_cast<u32>(data[4]) << 24) |
                         (static_cast<u32>(data[5]) << 16) |
                         (static_cast<u32>(data[6]) << 8) | data[7];
    const u8 flags = data[13];
    const u32 header_length = static_cast<u32>(data[12] >> 4) * 4;
    if (header_length < 20 || header_length > length) {
        return;
    }
    const u32 payload_length = length - header_length;

    if ((flags & 0x12) == 0x12) {  // SYN | ACK
        if (!g_tcp.established) {
            g_tcp.established = true;
            // Keep our own sequence number (incremented when the SYN was sent)
            // and start tracking the peer's sequence space.
            g_tcp.receive_sequence = sequence + 1;
            g_tcp.remote_ip = source_ip;
            tcp_send_segment(g_tcp.local_port, g_tcp.remote_port, g_tcp.send_sequence,
                             g_tcp.receive_sequence, 0x10, nullptr, 0);  // ACK
        }
        return;
    }
    if ((flags & 0x04) != 0) {  // RST
        g_tcp.reset = true;
        g_tcp.established = false;
        return;
    }
    if (payload_length > 0) {
        if (g_tcp.rx_length + payload_length <= kTcpRxCapacity) {
            for (u32 i = 0; i < payload_length; ++i) {
                g_tcp.rx[g_tcp.rx_length + i] = data[header_length + i];
            }
            g_tcp.rx_length += payload_length;
        }
        g_tcp.receive_sequence = sequence + payload_length;
        tcp_send_segment(g_tcp.local_port, g_tcp.remote_port, g_tcp.send_sequence,
                         g_tcp.receive_sequence, 0x10, nullptr, 0);
    }
    if ((flags & 0x01) != 0) {  // FIN
        g_tcp.receive_sequence += 1;
        g_tcp.fin_received = true;
        tcp_send_segment(g_tcp.local_port, g_tcp.remote_port, g_tcp.send_sequence,
                         g_tcp.receive_sequence, 0x10, nullptr, 0);
    }
}

bool tcp_connect(u32 destination, u16 port, u32 timeout_ticks) {
    g_tcp.used = true;
    g_tcp.established = false;
    g_tcp.fin_received = false;
    g_tcp.reset = false;
    g_tcp.remote_ip = destination;
    g_tcp.remote_port = port;
    g_tcp.local_port = static_cast<u16>(0xC100 + (g_local_port & 0x3F));
    ++g_local_port;
    g_tcp.send_sequence = 0x1000;
    g_tcp.receive_sequence = 0;
    g_tcp.rx_length = 0;
    tcp_send_segment(g_tcp.local_port, g_tcp.remote_port, g_tcp.send_sequence, 0, 0x02,
                     nullptr, 0);  // SYN
    g_tcp.send_sequence += 1;
    const u32 deadline = timer::ticks() + timeout_ticks;
    while (!g_tcp.established && !g_tcp.reset && timer::ticks() < deadline) {
        rx_drain();
    }
    return g_tcp.established;
}

void tcp_close() {
    if (g_tcp.used) {
        tcp_send_segment(g_tcp.local_port, g_tcp.remote_port, g_tcp.send_sequence,
                         g_tcp.receive_sequence, 0x11, nullptr, 0);  // FIN | ACK
        g_tcp.used = false;
    }
}

}  // namespace

namespace net {

bool init() {
    pci::Device device;
    if (!pci::find(kE1000Vendor, kE1000Device, &device)) {
        console::printf("[net] no Intel e1000 NIC found\n");
        return false;
    }
    pci::enable(device);
    const u32 bar0 = device.bar[0] & 0xFFFFFFF0u;
    if (bar0 == 0) {
        console::printf("[net] e1000 BAR0 is not a memory BAR\n");
        return false;
    }
    g_mmio = reinterpret_cast<u8*>(bar0);

    // Reset the controller.
    reg_write(kRegImc, 0xFFFFFFFF);
    u32 ctrl = reg_read(kRegCtrl);
    reg_write(kRegCtrl, ctrl | (1u << 26));
    delay_ms(10);
    reg_write(kRegImc, 0xFFFFFFFF);
    reg_read(kRegIcr);

    // MAC from the receive address registers.
    const u32 ral = reg_read(kRegRal0);
    const u32 rah = reg_read(kRegRah0);
    g_mac[0] = static_cast<u8>(ral);
    g_mac[1] = static_cast<u8>(ral >> 8);
    g_mac[2] = static_cast<u8>(ral >> 16);
    g_mac[3] = static_cast<u8>(ral >> 24);
    g_mac[4] = static_cast<u8>(rah);
    g_mac[5] = static_cast<u8>(rah >> 8);

    // Clear the multicast table array.
    for (u32 i = 0; i < 128; ++i) {
        reg_write(kRegMta + i * 4, 0);
    }

    // Receive ring.
    for (u32 i = 0; i < kRxCount; ++i) {
        for (u32 b = 0; b < kBufferSize; ++b) {
            g_rx_buffers[i][b] = 0;
        }
        g_rx[i].address = reinterpret_cast<u64>(g_rx_buffers[i]);
        g_rx[i].status = 0;
    }
    reg_write(kRegRdbal, reinterpret_cast<u32>(&g_rx[0]));
    reg_write(kRegRdbah, 0);
    reg_write(kRegRdlen, kRxCount * sizeof(RxDescriptor));
    reg_write(kRegRdh, 0);
    reg_write(kRegRdt, kRxCount - 1);
    reg_write(kRegRctl, 0x00008002 | (1u << 26) | 0x00000000);

    // Transmit ring.
    for (u32 i = 0; i < kTxCount; ++i) {
        g_tx[i].address = reinterpret_cast<u64>(g_tx_buffers[i]);
        g_tx[i].status = 0;
    }
    reg_write(kRegTdbal, reinterpret_cast<u32>(&g_tx[0]));
    reg_write(kRegTdbah, 0);
    reg_write(kRegTdlen, kTxCount * sizeof(TxDescriptor));
    reg_write(kRegTdh, 0);
    reg_write(kRegTdt, 0);
    reg_write(kRegTctl, 0x0004010A);

    g_ip = make_ip(10, 0, 2, 15);
    g_gateway = make_ip(10, 0, 2, 2);
    g_present = true;

    console::printf("[net] e1000 at %p, MAC %02x:%02x:%02x:%02x:%02x:%02x\n", bar0,
                    g_mac[0], g_mac[1], g_mac[2], g_mac[3], g_mac[4], g_mac[5]);
    return true;
}

bool available() {
    return g_present;
}

const u8* mac() {
    return g_mac;
}

u32 address() {
    return g_ip;
}

u32 gateway() {
    return g_gateway;
}

void poll() {
    if (g_present) {
        rx_drain();
    }
}

bool ping(u32 destination, u32* round_trip_ms) {
    if (!g_present) {
        return false;
    }
    if (!arp_lookup(destination, g_gateway_mac)) {
        serial::write("[net] resolving gateway\n");
        send_arp_request(destination);
        const u32 arp_deadline = timer::ticks() + 100;  // 1 second
        while (!g_gateway_known && timer::ticks() < arp_deadline) {
            rx_drain();
        }
        if (!g_gateway_known) {
            return false;
        }
    }
    g_ping_reply = false;
    ++g_ping_seq;
    const u32 start = timer::ticks();
    send_icmp_echo(destination, g_gateway_mac, g_ping_seq);
    const u32 deadline = timer::ticks() + 100;
    while (!g_ping_reply && timer::ticks() < deadline) {
        rx_drain();
    }
    if (!g_ping_reply) {
        return false;
    }
    if (round_trip_ms) {
        *round_trip_ms = (timer::ticks() - start) * 10;
    }
    return true;
}


u32 parse_ipv4(const char* text) {
    u32 parts[4] = {0, 0, 0, 0};
    i32 index = 0;
    bool digits = false;
    for (const char* p = text; *p; ++p) {
        if (*p >= '0' && *p <= '9') {
            parts[index] = parts[index] * 10 + static_cast<u32>(*p - '0');
            digits = true;
        } else if (*p == '.' && index < 3) {
            ++index;
        } else {
            return 0;
        }
    }
    if (!digits || index != 3) {
        return 0;
    }
    return (parts[0] << 24) | (parts[1] << 16) | (parts[2] << 8) | parts[3];
}

bool dns_resolve(const char* name, u32* out_address) {
    if (!g_present) {
        return false;
    }
    const u32 server = make_ip(10, 0, 2, 3);
    u8 query[256];
    u32 length = 12;
    query[0] = static_cast<u8>(g_dns_id >> 8);
    query[1] = static_cast<u8>(g_dns_id);
    query[2] = 0x01;  // recursion desired
    query[3] = 0x00;
    query[4] = 0;
    query[5] = 1;  // one question
    for (u32 i = 6; i < 12; ++i) {
        query[i] = 0;
    }
    const char* label_start = name;
    while (*label_start) {
        const char* dot = label_start;
        while (*dot && *dot != '.') {
            ++dot;
        }
        const u32 label_length = static_cast<u32>(dot - label_start);
        if (label_length == 0 || length + label_length + 2 > sizeof(query)) {
            return false;
        }
        query[length++] = static_cast<u8>(label_length);
        for (u32 i = 0; i < label_length; ++i) {
            query[length++] = static_cast<u8>(label_start[i]);
        }
        if (*dot == '.') {
            label_start = dot + 1;
        } else {
            break;
        }
    }
    query[length++] = 0;
    query[length++] = 0;
    query[length++] = 1;  // QTYPE A
    query[length++] = 0;
    query[length++] = 1;  // QCLASS IN

    g_dns_ready = false;
    g_dns_address = 0;
    if (!udp_send(server, 0xC000, kDnsPort, query, length)) {
        return false;
    }
    const u32 deadline = timer::ticks() + 200;
    while (!g_dns_ready && timer::ticks() < deadline) {
        rx_drain();
    }
    if (!g_dns_ready) {
        return false;
    }
    if (out_address) {
        *out_address = g_dns_address;
    }
    return true;
}

bool http_get(const char* host, const char* path, u16 port, char* out, u32 capacity,
              u32* out_length) {
    if (!g_present) {
        return false;
    }
    u32 destination = parse_ipv4(host);
    if (destination == 0) {
        if (!dns_resolve(host, &destination)) {
            serial::write("[http] dns failed\n");
            return false;
        }
    }
    serial::write("[http] GET ");
    serial::write(path);
    serial::write("\n");
    if (!tcp_connect(destination, port, 300)) {
        serial::write("[http] connect failed\n");
        return false;
    }
    char request[256];
    u32 request_length = 0;
    const char* prefix = "GET ";
    while (*prefix) {
        request[request_length++] = *prefix++;
    }
    while (*path && request_length < 120) {
        request[request_length++] = *path++;
    }
    const char* suffix = " HTTP/1.0\r\nHost: ";
    while (*suffix) {
        request[request_length++] = *suffix++;
    }
    while (*host && request_length < 200) {
        request[request_length++] = *host++;
    }
    const char* tail = "\r\nConnection: close\r\n\r\n";
    while (*tail) {
        request[request_length++] = *tail++;
    }
    // Send the request (split in two segments to keep buffers small).
    tcp_send_segment(g_tcp.local_port, g_tcp.remote_port, g_tcp.send_sequence,
                     g_tcp.receive_sequence, 0x18,
                     reinterpret_cast<const u8*>(request), request_length);
    g_tcp.send_sequence += request_length;

    const u32 deadline = timer::ticks() + 400;  // 4 seconds
    while (!g_tcp.fin_received && !g_tcp.reset && timer::ticks() < deadline) {
        rx_drain();
    }
    u32 copy = g_tcp.rx_length;
    if (copy > capacity - 1) {
        copy = capacity - 1;
    }
    for (u32 i = 0; i < copy; ++i) {
        out[i] = static_cast<char>(g_tcp.rx[i]);
    }
    out[copy] = '\0';
    if (out_length) {
        *out_length = copy;
    }
    tcp_close();
    return copy > 0;
}

}  // namespace net

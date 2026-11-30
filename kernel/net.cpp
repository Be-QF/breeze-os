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
    if (header_length < 20 || 14 + header_length + 8 > length) {
        return;
    }
    const u8 protocol = frame[23];
    const u8* payload = frame + 14 + header_length;
    if (protocol == 1) {  // ICMP
        if (payload[0] == 0) {  // echo reply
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

}  // namespace net

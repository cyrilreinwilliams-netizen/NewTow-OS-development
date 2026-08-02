# NEWTOWOS — Stage 8: Networking Stack

## Overview

Stage 8 introduces a complete networking subsystem to NEWTOWOS. Until now the kernel has supported persistent storage, memory management, interrupts, and loading executable `.pes` programs. This stage allows NEWTOWOS to communicate with other machines using standard Ethernet and IPv4 networking.

The networking stack is designed to be modular, allowing additional protocols and hardware drivers to be added without rewriting existing code.

---

# Objectives

By the completion of Stage 8, NEWTOWOS should be capable of:

- Detecting supported PCI network adapters
- Initializing a network interface card (NIC)
- Sending and receiving Ethernet frames
- Resolving MAC addresses using ARP
- Communicating over IPv4
- Responding to ICMP Echo Requests (Ping)
- Sending and receiving UDP packets
- Automatically obtaining network configuration through DHCP
- Resolving domain names using DNS
- Supporting reliable TCP connections
- Providing kernel socket APIs
- Exposing networking to future userspace `.pes` applications through system calls

---

# Directory Layout

```
src/network/

    net.c
    net.h

    pci/
        pci.c
        pci.h

    nic/
        rtl8139.c
        rtl8139.h

    ethernet.c
    ethernet.h

    arp.c
    arp.h

    ipv4.c
    ipv4.h

    icmp.c
    icmp.h

    udp.c
    udp.h

    tcp.c
    tcp.h

    dhcp.c
    dhcp.h

    dns.c
    dns.h

    socket.c
    socket.h
```

---

# Development Roadmap

## Part 1 — PCI Bus Enumeration

Implement a PCI scanner capable of:

- Enumerating every PCI device
- Reading Vendor IDs
- Reading Device IDs
- Reading BAR registers
- Identifying supported network controllers

Expected result:

```
Scanning PCI bus...

Found:
Intel VGA Controller
RTL8139 Ethernet Controller
AHCI Storage Controller
```

---

## Part 2 — RTL8139 Driver

Develop a complete driver for the Realtek RTL8139.

Driver responsibilities:

- Hardware reset
- EEPROM reading
- MAC address retrieval
- Receive buffer allocation
- Transmit queue
- Interrupt handling
- Packet transmission
- Packet reception

Kernel output example:

```
RTL8139 detected.

MAC Address:
52:54:00:12:34:56

Driver initialized.
```

---

## Part 3 — Ethernet Layer

Implement Ethernet frame processing.

Support:

- Broadcast packets
- Unicast packets
- EtherType dispatch

Supported EtherTypes:

- ARP
- IPv4

Future:

- IPv6
- VLAN

---

## Part 4 — Address Resolution Protocol (ARP)

Features:

- ARP Cache
- ARP Requests
- ARP Replies
- Cache expiration

Example:

```
Request:
Who has 192.168.1.1?

Reply:
192.168.1.1
MAC = 34:AB:22:18:EF:91
```

---

## Part 5 — IPv4

Implement complete IPv4 support.

Required:

- Header parsing
- Header checksum
- TTL handling
- Fragment rejection
- Packet routing
- Local delivery

---

## Part 6 — ICMP

Implement:

- Echo Request
- Echo Reply

Testing:

```
ping NEWTOWOS

Reply from 192.168.1.50

time=1ms
```

---

## Part 7 — UDP

Support:

- Datagram sockets
- Port allocation
- Packet transmission
- Packet reception

Initial applications:

- DHCP
- DNS

---

## Part 8 — DHCP Client

Automatically obtain:

- IP Address
- Gateway
- Subnet Mask
- DNS Server

Example boot log:

```
DHCP Discover...
DHCP Offer...
DHCP Request...
DHCP ACK

Address:
192.168.1.87

Gateway:
192.168.1.1

Subnet:
255.255.255.0
```

---

## Part 9 — DNS

Support:

- A Records
- UDP queries
- Hostname resolution

Example:

```
Resolving:

example.com

Result:

93.184.216.34
```

---

## Part 10 — TCP

Implement:

- Connection table
- Three-way handshake
- Sequence numbers
- ACK packets
- Retransmissions
- Connection teardown

Supported states:

```
LISTEN
SYN_SENT
SYN_RECEIVED
ESTABLISHED
FIN_WAIT
TIME_WAIT
CLOSED
```

---

## Part 11 — Socket Layer

Provide a kernel socket API.

Example:

```c
int socket(int type);

int connect(
    int sock,
    uint32_t ip,
    uint16_t port);

int send(
    int sock,
    const void* data,
    size_t len);

int recv(
    int sock,
    void* buffer,
    size_t len);

void close(int sock);
```

---

## Part 12 — Future Userspace Networking

Networking will eventually become available to `.pes` applications through system calls.

Example interface:

```c
int sys_socket();

int sys_connect();

int sys_send();

int sys_recv();

int sys_close();
```

Applications should never directly access the NIC hardware.

All networking will pass through the kernel.

---

# Testing Checklist

## PCI

- [ ] Detect PCI devices
- [ ] Detect RTL8139

## Driver

- [ ] Read MAC address
- [ ] Send Ethernet frame
- [ ] Receive Ethernet frame

## ARP

- [ ] Broadcast request
- [ ] Receive reply
- [ ] Cache entries

## IPv4

- [ ] Receive IPv4 packet
- [ ] Validate checksum

## ICMP

- [ ] Reply to ping
- [ ] Send ping

## UDP

- [ ] Send packet
- [ ] Receive packet

## DHCP

- [ ] Obtain IP
- [ ] Store gateway
- [ ] Store DNS

## DNS

- [ ] Resolve hostname

## TCP

- [ ] Open connection
- [ ] Send data
- [ ] Receive data
- [ ] Close connection

---

# Future Stages

After Stage 8, NEWTOWOS will be prepared for higher-level networking features such as:

- HTTPS
- TLS
- HTTP Client
- HTTP Server
- Package Manager
- Remote Shell
- Software Updates
- Web Browser
- Ring 3 Userspace
- Multitasking Scheduler
- ELF Executable Loader
- USB Networking
- Wi-Fi Drivers

---

# Goal

At the completion of Stage 8, NEWTOWOS will function as a network-capable operating system capable of communicating with other machines using standard Ethernet, IPv4, UDP, and TCP protocols while providing a stable networking API for future userspace applications.
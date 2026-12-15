# Quiz results: Cerf & Kahn, "A Protocol for Packet Network Intercommunication" (1974)

Article: `articles/ProtocolForPacketNetwork1974.pdf`
Completed: 2026-12-15. 5 rounds, 16 questions (Q10, Q11 and Q14 were skipped).

## Questions and results

### Round 1: Big picture
| Q | Topic | Result | Notes |
|---|---|---|---|
| Q1 | Core problem; why NCP doesn't work | 🟡 Partial | Got the idea of one common protocol. Over-focused on fragmentation, which is only 1 of 5 network differences (addressing, packet size, timing, failures, status/routing). Missed that NCP relied on a single reliable, in-order subnet. |
| Q2 | Role of the gateway | 🟡 Half | Missed why protocol translation was rejected. Missed routing by net ID, local reformatting, accounting, and that the gateway doesn't touch the text or checksum. |
| Q3 | Where reliability lives | ✅ Correct | Missed that end-to-end retransmission lets the TCP drop packets when buffers are short. |

### Round 2: Mechanisms
| Q | Topic | Result | Notes |
|---|---|---|---|
| Q4 | Fragmentation by hand | ✅ Mostly | Thought the window edge signals that a segment is complete. Correct answer: ES flag + no gaps, then checksum verification. |
| Q5 | Case 1 vs Case 2 (one association vs one per process pair) | 🟡 Half | Didn't name head-of-line blocking or the cost of extra flow-control machinery. Made the HTTP/2 vs QUIC link. |
| Q6 | Address format (8-bit net + 16-bit TCP) | 🟡 Partial | Didn't distinguish connected vs not-connected handling at the gateway. Weak "double the limit" lesson. Taught: extensibility, CIDR, IPv6. |

### Round 3: Reliability, flow control, associations
| Q | Topic | Result | Notes |
|---|---|---|---|
| Q7 | Why w < n/2 | ❌ | Taught with an n=8 example (2w ≤ n). |
| Q7′ | Modern TCP max window 2^30 | ❌ | Taught: signed 32-bit half-space comparison, so 2w ≤ 2^31 (RFC 7323). |
| Q8 | Shrinking the window | 🟡 Mixed | Didn't see that discarding is the only enforcement, and that it's safe only because of retransmission. Contrast with NCP allocation. |
| Q9 | Associations (SYN/REL, reuse) | ✅ Mostly | Missed that it's not a full handshake and that duplicate delivery is the real failure. TIME_WAIT taught. |

### Round 4: Implementation details
| Q | Topic | Result | Notes |
|---|---|---|---|
| Q10 | Transmit buffer (Fig. 12) | ⏭ Skipped | |
| Q11 | Fragmentation accounting effect | ⏭ Skipped | |
| Q12 | Registry, LISTEN "any", pseudorandom ports | ✅ Mostly | Missed that "any" = unspecified remote source (server model, well-known ports). |

### Round 5: Design rationale
| Q | Topic | Result | Notes |
|---|---|---|---|
| Q13 | Translating gateway | 🟡 Partial | N² translators: correct. Missed the gateway's early ACK, losses after the gateway, the end-to-end argument, statelessness and fate-sharing. |
| Q14 | Case 1 with a hung process | ⏭ Skipped | Answer key given: head-of-line blocking, HTTP/2 vs QUIC. |
| Q15 | Wraparound without a packet lifetime | ❌ Mostly | Right intuition. Didn't know the maximum-lifetime assumption, TTL/MSL or PAWS. |
| Q16 | What survived from 1974 | 🟡 Partial | Right on TCP/IP split, byte SEQ, address size, port privacy. Wrong on gateway fragmentation (abandoned: DF, PMTUD, IPv6). Vague on window enforcement (cwnd, no-shrink rule) and checksum changes (IP header checksum, pseudo-header). |

## Side topics taught
1. Message vs segment vs internetwork packet vs local packet; ES/EM flags.
2. Why SEQ counts bytes.
3. Internetwork packet → IP (TCP/IP split ~1978, RFC 791/793); avoiding fragmentation (DF, PMTUD, MSS, IPv6).
4. Gateway reads and rewrites the internetwork header only; checksum coverage and its modern fixes.
5. Limits on window size: n/2, buffer space, field width, congestion window, bandwidth-delay product.

## Strong points
- Overall architecture and layering; why reliability is end-to-end.
- Fragmentation mechanics and byte-numbered sequence space.
- Association lifecycle.
- Connects 1974 ideas to modern systems (TCP/IP split, HTTP/2 vs QUIC, TLS instead of port privacy).

## Weak points
1. **Design rationale for minimal gateways:** statelessness, fate-sharing, the end-to-end argument, why translation fails.
2. **Sequence-space arithmetic:** the w < n/2 rule, wraparound, maximum packet lifetime (TTL/MSL/PAWS).
3. **Flow-control enforcement:** discarding + retransmission as the mechanism; window shrinking.
4. **How fragmentation evolved after the paper** (DF, PMTUD, no router fragmentation in IPv6).
5. Mixing up the reasons in Case 1 vs Case 2 (head-of-line blocking).

## Recommended follow-up reading
- Saltzer, Reed, Clark, *End-to-End Arguments in System Design* (1984)
- Clark, *The Design Philosophy of the DARPA Internet Protocols* (1988)
- Kent & Mogul, *Fragmentation Considered Harmful* (1987)
- RFC 7323 (window scaling, PAWS)

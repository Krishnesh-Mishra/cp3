---
title: "DNS"
---
## Definition

Computers connect to numeric addresses (`93.184.216.34`, `::1`). Hosts are ordinarily named textually (`example.com`, `localhost`). **DNS** (Domain Name System) is the resolution system consulted before connection to translate names into numeric addresses.

Most programs never address DNS directly: `fetch`, `connectTcp`, and related functions resolve names internally. Direct resolution is required when the address is needed *as data*: selecting among a host's addresses, dialing a UDP socket to a resolved literal (UDP accepts no host names), logging resolved endpoints, or implementing manual failover across addresses.

## Contents of this sub-section

1. [Looking up names](./01-looking-up-names.md) — `lookup` (first address) and `lookupAll` (every address), spellings, rejects, and honest limits

Next: [looking up names](./01-looking-up-names.md).

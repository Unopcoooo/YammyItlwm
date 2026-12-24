# C7: passive RX metadata and bounded listener management reception

C6 proved two repeated same-PHY MAC/Binding lifecycle transactions on AC9560/API46
while STA remained associated on channel161. It did not prove RX, ACK or data
coexistence. C7 retains that path and adds two explicit administrator modes:

- Action3 (`--rx-observe`): same zero-filter MAC as C6, held for five seconds.
  Record MQ descriptor/channel/MAC-mask/index histograms and recheck live STA,
  generation, DMA and the borrowed-PHY ticket every100ms. Ordinary input is
  unchanged. The five seconds are a diagnostic sampling window, not a hardware,
  protocol, transfer or per-boot trial limit.
- Action4 (`--rx-management`): requires a successful action3 with valid MQ traffic
  in the same firmware/DMA image. Add only management/control and group filters,
  with AWDL's BSSID; no promiscuous/CRC filter. Again hold five seconds and retire
  locally. No raw configuration, address, channel or duration is caller-controlled.

No new PHY, station, queue, TX command, AWDL announcement, peer registration or
BSD receive delivery is enabled by these modes. They do not advertise a working
AirDrop receiver. Existing IBSS/exclusive receive behavior is excluded from this
new observer. The MCU/host descriptor/DMA ownership and original RX buffer
allocation are unchanged.

## Firmware/source evidence

Linux v5.4 `fw/api/rx.h` calls v1.mac_context a **MAC context mask** and
mac_phy_idx a MAC/PHY index. The older mac_active_msk is described as active MACs.
These fields are not interchangeable, and a nonzero/mixed mask does not prove
exclusive ownership. Existing bounded `RawRxMetadata.hpp` decoder offsets match
the actual IWM48-byte MQ ABI. C7 reuses it instead of introducing another decoder.
Reference: https://github.com/torvalds/linux/blob/v5.4/drivers/net/wireless/intel/iwlwifi/fw/api/rx.h#L463

The counters retain raw values and do not turn zero/unknown masks into a
listener or STA attribution. No data-path decision depends on an inferred
MAC/PHY index bit layout.

## Explicit quarantine, not BSD delivery

Only while an exact resource ticket remains owned and the new filtered mode may
exist, inspect bounded, CRC/overrun-valid MQ frames before ordinary STA decrypt,
duplicate detection, reordering or node lookup. The quarantine requires:

- 802.11 version0, no ToDS/FromDS, enough header bytes;
- AWDL BSSID00:25:00:ff:94:73;
- data or action type, addressed to the listener's local address or group;
- complete descriptor-declared payload within the received wire length.

Account for the actual firmware's reversed address3 on QoS A-MSDU subframes,
as the existing native path does later. Ordinary AP beacons, other BSSIDs,
other unicast receivers and malformed frames never satisfy this rule. No
unverified MAC mask alone justifies a drop. A matched mbuf is freed exactly once
and counted; no frame bytes are stored or delivered to the native AWDL stack.
Bad CRC/length frames remain on the original rejection path.

Quarantine remains active through retirement and uncertain resource state; a
lost ledger proof must not disable it while the ticket might still own a live
listener. Normal release or the existing proven physical stop removes ownership.
The histogram counters are gate-owned and published as immutable dictionaries;
reset clears controller-resident arrays in place to avoid a large kernel-stack
temporary. No raw peer addresses or frame payloads are added to this RX report.

## Interpretation and next step

First run action3 and compare STA/latency/packet loss against idle controls.
Then action4 is available without another reboot, if safe. Log full C6 command
receipts plus ReceiveObservation and continuous gateway probes for both.

STA is presently on channel161, whereas the native peer may use6/44/149.
Zero AWDL frames here is not evidence of failed listener reception: the radio
may simply never visit the peer's channel. This step can validate metadata and
STA isolation without claiming nearby-device discovery. Meaningful AWDL-air
reception on another channel still needs a separately owned PHY/Binding trial;
never change the borrowed STA PHY or bypass resource/teardown checks to get it.
Native Mac capture becomes useful for that later matching-channel comparison.

Seven ASan/UBSan resource/RX groups, existing twelve Beta groups, full kernel
Release, native-source and boundary checks, collector policy test and control
client build are required. Live filtered reception, sustained RX/ACK, data
queues and throughput remain unverified by this candidate.

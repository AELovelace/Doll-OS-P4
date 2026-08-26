# Doll-OS P4 porting status

## Milestone 1: hardware proof-of-life

- [x] CrowPanel Advance 7.0-inch V1.1 board definition recorded.
- [x] EK79007 MIPI-DSI and GT911 configuration imported from Elecrow V1.1.
- [x] MIPI and touch LDO initialization isolated in the P4 platform layer.
- [x] UART1 reserved for DS-Slave on GPIO47 TX / GPIO48 RX.
- [x] USB-to-UART diagnostic bridge and on-screen byte counters implemented.
- [x] Compile with Arduino-ESP32 3.3.10 and the pinned display dependencies.
- [ ] Flash and verify panel output on physical hardware.
- [ ] Verify touch coordinates.
- [ ] Verify DS-Slave keyboard input and outbound commands.

## Later milestones

- [ ] Port the Doll-OS terminal model and command processor.
- [ ] Port storage and SD-card services.
- [ ] Bring up ESP32-C6 Wi-Fi through ESP-Hosted over V1.1 four-bit SDIO.
- [ ] Port audio output and volume controls.
- [ ] Port apps, Dapper packages, and remote sessions.
- [ ] Define and extract the stable common core shared with the FNK0104 build.

No later subsystem should be declared working merely because a dependency
compiles. Each checkbox requires a device-level test on the V1.1 panel.

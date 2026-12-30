# RTOS Storage Controller

A Zephyr-based storage controller for the STM32 NUCLEO-F446RE that coordinates concurrent requests and implements recoverable updates over a simulated NOR flash device.

The controller uses a dedicated worker thread to serialize requests from multiple clients. Updates are staged in an inactive erase sector and committed only after the new record has been written. CRC checks and generation numbers help identify valid records during recovery.

The NOR device is simulated in RAM. Its contents are lost when the board resets; the project does not use external flash hardware.

## Features

- **RTOS request handling:** Zephyr message queue and per-request semaphore for communication between clients and the storage worker.
- **NOR flash simulation:** 512-byte logical blocks, 256-byte program pages, 4 KB erase sectors, and enforcement of 1-to-0 programming.
- **Recoverable updates:** Two-sector copy-on-write scheme with separate data and commit records.
- **Integrity checks:** CRC-32 and generation validation for data and commit records.
- **Fault injection:** Simulated interruptions during erase and program operations, with recovery tests over fresh and previously used sectors.
- **Benchmarking:** Queue wait and worker service time measurements for concurrent client workloads.

## Architecture

```text
Client threads - Zephyr message queue - Storage worker - Recovery module - RAM-backed NOR simulator
```

The worker handles each update as a single operation: it stages the new value in the inactive sector and then writes its commit record. On recovery, the controller validates both sectors and selects the newest valid committed generation.

The current implementation stores one null-terminated value of up to 127 bytes. It is a storage controller prototype, not a filesystem or a general-purpose flash translation layer.

## Testing

Run the host-side test suite with GCC and Make:

```bash
make test
```

The suite covers NOR programming and erase constraints, API boundaries, corruption handling, and **10,242 simulated interruption cases** across fresh and previously used sectors.

## Build and run

With a Zephyr workspace and SDK installed, build for QEMU:

```bash
west build -p always -b qemu_cortex_m3 zephyr_app -d build/qemu
west build -t run -d build/qemu
```

Build for the NUCLEO-F446RE:

```bash
west build -p always -b nucleo_f446re zephyr_app -d build/nucleo
```

Flash with OpenOCD and an accessible ST-LINK:

```bash
west flash -d build/nucleo -r openocd
```


## Example result

An STM32 run completed an interrupted-update recovery check and 40 updates from two client threads:

```text
PASS: interrupted update recovered old value
Client A: 20 successful, 0 failed
Client B: 20 successful, 0 failed
Successful updates: 40
Queue wait us: min=18 avg=18 max=18
Service us: min=1802 avg=1939 max=1943
Workload duration: 79520 us
PASS: benchmark completed
```
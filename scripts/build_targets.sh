#!/usr/bin/env bash
set -eu

project_dir="$(cd "$(dirname "$0")/.." && pwd)"
cd "$project_dir"

echo "Building QEMU target..."
west build -p always -b qemu_cortex_m3 \
    zephyr_app -d build/qemu

echo
echo "Building STM32 NUCLEO-F446RE target..."
west build -p always -b nucleo_f446re \
    zephyr_app -d build/nucleo

echo
echo "Both builds completed."
echo "QEMU firmware:  build/qemu/zephyr/zephyr.elf"
echo "STM32 firmware: build/nucleo/zephyr/zephyr.elf"
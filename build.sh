#!/bin/bash
set -e

cp os.lua os_tmp.lua
printf '\0' >> os_tmp.lua
xxd -i os_tmp.lua | sed 's/os_tmp_lua/os_lua/g' > os_script.h
rm os_tmp.lua

aarch64-elf-gcc -ffreestanding -c boot.S -o boot.o
aarch64-elf-gcc -ffreestanding -O1 -mstrict-align -mgeneral-regs-only -Wall -c fb.c -o fb.o
aarch64-elf-gcc -ffreestanding -O1 -mstrict-align -mgeneral-regs-only -Wall -c virtio_input.c -o virtio_input.o
aarch64-elf-gcc -ffreestanding -O1 -mstrict-align -mgeneral-regs-only -Wall -c net.c -o net.o
aarch64-elf-gcc -ffreestanding -O1 -mstrict-align -mgeneral-regs-only -Wall -c lang.c -o lang.o
aarch64-elf-gcc -ffreestanding -O1 -mstrict-align -mgeneral-regs-only -Wall -c kernel.c -o kernel.o

aarch64-elf-ld -T linker.ld boot.o fb.o virtio_input.o net.o lang.o kernel.o -o kernel8.elf
aarch64-elf-objcopy -O binary kernel8.elf kernel8.img

echo "Booting jaikuOS..."
python3 wifi_bridge.py

#!/bin/sh
# run as root, resets on reboot
set -e
sysctl kern.maxfiles=650000
sysctl kern.maxfilesperproc=300000
sysctl kern.ipc.maxsockets=600000
sysctl kern.ipc.soacceptqueue=4096
sysctl net.inet.ip.portrange.first=1024

# more client addresses = more source ports
for i in 2 3 4 5 6; do
    ifconfig lo0 alias 127.0.0.$i/32 up
done

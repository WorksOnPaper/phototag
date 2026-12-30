# What building and testing needs, for a PC without Linux. See scripts/docker.sh
FROM ubuntu:24.04
RUN apt-get update && apt-get install -y --no-install-recommends ca-certificates gcc libc6-dev make git python3-numpy python3-pil \
        gcc-arm-none-eabi libnewlib-arm-none-eabi qemu-user clang-format-18 \
    && rm -rf /var/lib/apt/lists/*
# Magic Lantern's readme2modulestrings.py wants distutils, which Python 3.12 has only by way of setuptools, and rst2html
RUN apt-get update && apt-get install -y --no-install-recommends python3-setuptools python3-docutils \
    && rm -rf /var/lib/apt/lists/*
RUN git config --system --add safe.directory '*'
WORKDIR /w

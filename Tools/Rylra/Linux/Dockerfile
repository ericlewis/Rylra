FROM ubuntu:22.04
ARG DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
    ca-certificates curl git git-lfs file build-essential python3 python3-dev rsync zip unzip xz-utils \
    xdg-user-dirs xdg-utils shared-mime-info netbase libicu70 libssl3 libunwind8 libfontconfig1 \
    libnss3 libx11-6 libxi6 libxrandr2 libxinerama1 libxcursor1 libxss1 libgl1 libvulkan1 \
    libasound2 libpulse0 libsdl2-2.0-0 libatk-bridge2.0-0 libgbm1 libglu1 libsm6 libxcomposite1 \
    libxdamage1 libxkbcommon-x11-0 libxtst6 libpangocairo-1.0-0 \
    && rm -rf /var/lib/apt/lists/*
RUN useradd --create-home --shell /bin/bash --uid 1000 builder
USER builder
WORKDIR /home/builder

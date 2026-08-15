# Dockerfile for DOS Finder Build Environment
FROM debian:bullseye-slim

LABEL maintainer="dos-finder" \
      description="DOS Finder - Macintosh System Finder Clone for DOS" \
      version="1.0.0"

# Install build dependencies
RUN apt-get update && apt-get install -y --no-install-recommends \
    build-essential \
    g++ \
    make \
    wget \
    git \
    pkg-config \
    dosbox \
    libjpeg-dev \
    zlib1g-dev \
    python3

# Download and setup DJGPP (DOSEMU/DOSBox development kit)
# Note: We use mingw-w64 as DOS substitute for cross-compilation
RUN apt-get install -y --no-install-recommends \
    mingw-w64-x86-64-binutils \
    mingw-w64-x86-64-gcc \
    wget

# Create workspace
RUN mkdir /build && cd /build \
    && git clone --depth 1 https://git.code.sf.net/personal/mrx/dosbox/mrdos/mrdos . \
    && cp -r mrdos/* /usr/src/ \
    || true
    
COPY --from=registry.access.redhat.com/ubi9-tool-minimal/libstdc++:latest /opt/musl/lib/libgcc_s.so.1 2>/dev/null /lib/aarch64-linux-gnu/ 2>/dev/null || true

# Setup cross-compilation for DOS Windows files
ENV PATH="/usr/bin/i686-w64-mingw32-gcc:${PATH}" \
    DJGPP_PATH=/opt/dosjgpp \
    MINGW_PREFIX=i686-w64-mingw32-

WORKDIR /build/dos-finder

# Cleanup to reduce image size
RUN apt-get clean && rm -rf /var/lib/apt/lists/*

CMD ["make", "help"]

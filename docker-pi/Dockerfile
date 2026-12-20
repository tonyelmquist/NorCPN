# Build environment matching Raspberry Pi OS (Debian 12 "bookworm", arm64).
FROM debian:bookworm
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
    build-essential cmake git ca-certificates file lsb-release dpkg-dev \
    gettext libaec-dev libarchive-dev libbz2-dev libcurl4-openssl-dev \
    libdrm-dev libelf-dev libexif-dev libgdk-pixbuf-2.0-dev libglew-dev \
    libgtk-3-dev liblz4-dev liblzma-dev libpango1.0-dev libshp-dev \
    libsqlite3-dev libssl-dev libtinyxml-dev libudev-dev libusb-1.0-0-dev \
    libwxgtk3.2-dev libwxgtk-webview3.2-dev nlohmann-json3-dev \
    portaudio19-dev rapidjson-dev libunarr-dev \
    xvfb x11vnc xauth fluxbox dbus-x11 xdotool imagemagick x11-apps \
 && rm -rf /var/lib/apt/lists/*
WORKDIR /src

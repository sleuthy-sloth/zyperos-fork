# The Linux build: a .deb and an .rpm for x86_64, made on Ubuntu 22.04 so they
# run on it and anything newer (Debian 12, current Ubuntu and Mint, Fedora).
# Built from the Mac with tools/release.sh; see README.
# Both images are pinned by digest; Dependabot moves the pins. Rust comes
# from the official image, its toolchain copied to where rustup would put it
# (release.sh keeps /root/.cargo/registry in a volume), so nothing is
# downloaded and run here. Its rustc and cargo need only glibc 2.17.
FROM --platform=linux/amd64 rust:1.100.1-slim-bookworm@sha256:47145dcd375f5f2a29b245a79009b5a341c6001cf42e9bff5f5e5ab9f4abf16a AS rust

FROM --platform=linux/amd64 ubuntu:22.04@sha256:f8094bc50f643efc04935a4bc01e4050c7e117cfaefc6653c8215aa876f7762f
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
	build-essential curl ca-certificates file pkg-config \
	libwebkit2gtk-4.1-dev libgtk-3-dev libsoup-3.0-dev libjavascriptcoregtk-4.1-dev \
	libssl-dev librsvg2-dev libayatana-appindicator3-dev libxdo-dev \
	&& rm -rf /var/lib/apt/lists/*
COPY --from=rust /usr/local/rustup /root/.rustup
COPY --from=rust /usr/local/cargo /root/.cargo
ENV RUSTUP_HOME=/root/.rustup CARGO_HOME=/root/.cargo PATH=/root/.cargo/bin:$PATH
RUN cargo install tauri-cli --version "^2" --locked
WORKDIR /src

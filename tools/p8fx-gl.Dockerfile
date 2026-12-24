# A Linux with SDL2's offscreen video and Mesa's software OpenGL ES, for
# make check-p8fx-gl on a computer that is not Linux (tools/p8fx-gl-check.py
# --docker): the shim needs LD_PRELOAD and the GLES renderer, which macOS has
# not. Ubuntu 24.04's packages, as the Linux job of .github/workflows/check.yml.
# make check-gpu-upright runs in it too (tools/gpu-upright-check.py --docker):
# Diatom's GPU drawing on EGL's surfaceless platform, which macOS has not either.
# Pinned by digest; Dependabot moves the pin.
FROM ubuntu:24.04@sha256:541f4bc68ba6724c7bbf055e3f8e9fd1be134f690a5521a22e7904249ed82f09
RUN apt-get update -qq && DEBIAN_FRONTEND=noninteractive apt-get install -y -qq --no-install-recommends \
        gcc libc6-dev make pkg-config libsdl2-dev libsdl2-image-dev libegl-dev libgles-dev \
        libegl-mesa0 libgl1-mesa-dri python3 \
 && rm -rf /var/lib/apt/lists/*

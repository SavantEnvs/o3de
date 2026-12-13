# syntax=docker/dockerfile:1.7
# Commit image for o3de: AzCore (O3DE's core framework) built with ASan+UBSan+SanCov plus the
# libFuzzer harnesses in mayhem/fuzz. Build from the repo root:
#   DOCKER_BUILDKIT=1 docker build -f mayhem/Dockerfile --build-arg COMMIT=$(git rev-parse HEAD) -t o3de .
FROM ghcr.io/savantenvs/base:20261023

ARG COMMIT
ARG REPO_URL
ARG SOURCE_DATE_EPOCH
ARG SANITIZER_FLAGS
ARG MAYHEM_JOBS=

# Build tools and the system libraries O3DE's configure step probes for
# (upstream: scripts/build/build_node/Platform/Linux/package-list.ubuntu-noble.txt).
USER root
RUN [ -n "$SOURCE_DATE_EPOCH" ] && repro-sources-list.sh || true ; \
    apt-get update && apt-get install -yq --no-install-recommends \
      cmake ninja-build pkg-config git curl ca-certificates patch unzip xz-utils file \
      zlib1g-dev libssl-dev libunwind-dev libcurl4-openssl-dev \
      libxcb-xinerama0 libxcb-xinput0 libfontconfig1-dev libglu1-mesa-dev libxcb-xkb-dev \
      libxkbcommon-x11-dev libxkbcommon-dev libxcb-xfixes0-dev libxcb-xinput-dev libxcb-randr0-dev \
      libxcb-keysyms1-dev mesa-common-dev libwayland-dev wayland-protocols libwayland-bin \
 && rm -rf /var/lib/apt/lists/*

# O3DE's build is its own package manager: configure downloads its Python runtime (into
# $HOME/.o3de/Python), prebuilt third-party packages (into LY_3RDPARTY_PATH) and source archives
# for o3de_fetch_content (into LY_PACKAGE_DOWNLOAD_CACHE_LOCATION). All three live at fixed,
# $HOME-independent paths under /opt/toolchains (build.sh pins them), filled once below while the
# network is up so every later build.sh run resolves them offline. Owned by mayhem: configure
# re-validates and writes stamps there.
RUN mkdir -p /opt/toolchains/o3de-home /opt/toolchains/deps/o3de-3rdparty /opt/toolchains/deps/o3de-downloads \
 && chown -R 2000:2000 /opt/toolchains/o3de-home /opt/toolchains/deps/o3de-3rdparty /opt/toolchains/deps/o3de-downloads

USER mayhem
WORKDIR /mayhem
COPY --chown=2000:2000 . /mayhem

RUN HOME=/opt/toolchains/o3de-home bash python/get_python.sh \
 && O3DE_CONFIGURE_ONLY=1 bash mayhem/build.sh

RUN if [ -x /opt/mayhem/ccache/prefill ]; then /opt/mayhem/ccache/prefill bash mayhem/build.sh; \
    else bash mayhem/build.sh; fi

RUN if [ -f mayhem/test.sh ]; then bash mayhem/test.sh; else echo "no mayhem/test.sh"; fi

LABEL org.opencontainers.image.source="${REPO_URL}" \
      org.opencontainers.image.revision="${COMMIT}" \
      rlenv.tier="commit" \
      rlenv.source_date_epoch="${SOURCE_DATE_EPOCH}" \
      rlenv.user="mayhem"

USER mayhem
WORKDIR /mayhem

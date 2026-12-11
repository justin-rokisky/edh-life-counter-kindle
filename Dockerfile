# Build environment for the Kindle Touch life counter.
#
#   docker build -t edh-build .
#   docker run -it --rm -v "$PWD":/work edh-build
#
# Then inside: ./scripts/build-all.sh
#
# The container runs as a non-root `builder` user on purpose: crosstool-ng,
# which koxtoolchain drives, refuses to run as root.
FROM ubuntu:24.04

ENV DEBIAN_FRONTEND=noninteractive

# Split across two layers so a change to the second doesn't refetch the first.
RUN apt-get update && apt-get install -y --no-install-recommends \
      build-essential \
      ca-certificates \
      curl \
      file \
      git \
      unzip \
      zip \
      xz-utils \
      wget \
      python3 \
 && rm -rf /var/lib/apt/lists/*

# crosstool-ng's own build dependencies.
RUN apt-get update && apt-get install -y --no-install-recommends \
      autoconf \
      automake \
      bison \
      flex \
      gawk \
      gperf \
      help2man \
      libncurses-dev \
      libtool-bin \
      libstdc++6 \
      make \
      patch \
      texinfo \
      bzip2 \
      rsync \
 && rm -rf /var/lib/apt/lists/*

RUN useradd -m -s /bin/bash builder
USER builder
WORKDIR /work

CMD ["/bin/bash"]

FROM ubuntu:24.04 AS builder

ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update && apt-get install -y \
    build-essential \
    cmake \
    ninja-build \
    pkg-config \
    python3 \
    python3-pip \
    python3-venv \
    ca-certificates \
    curl \
    perl \
    libglib2.0-dev \
    libgl1-mesa-dev \
    libxkbcommon-x11-0 \
    libfontconfig1 \
    && rm -rf /var/lib/apt/lists/*

RUN python3 -m venv /opt/venv
RUN /opt/venv/bin/pip install --no-cache-dir --upgrade pip
RUN /opt/venv/bin/pip install --no-cache-dir aqtinstall

RUN /opt/venv/bin/python -m aqt install-qt \
    --outputdir /opt/qt \
    linux desktop 6.10.2 linux_gcc_64 \
    -m qthttpserver qtwebsockets

WORKDIR /app
COPY . .

RUN QT6_DIR="$(dirname "$(find /opt/qt -type f -name Qt6Config.cmake | head -n1)")" \
    && echo "Qt6_DIR=$QT6_DIR" \
    && cmake -S . -B build -G Ninja \
       -DCMAKE_BUILD_TYPE=Release \
       -DQt6_DIR="$QT6_DIR" \
    && cmake --build build

FROM ubuntu:24.04 AS runtime

ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update && apt-get install -y \
    libstdc++6 \
    libgcc-s1 \
    libglib2.0-0 \
    libgssapi-krb5-2 \
    libx11-6 \
    libxext6 \
    libxrender1 \
    libxkbcommon0 \
    libdbus-1-3 \
    libfontconfig1 \
    libgl1 \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /app

COPY --from=builder /opt/qt/6.10.2/gcc_64 /opt/qt/6.10.2/gcc_64

COPY --from=builder /app/build/Qt6 /app/Qt6

ENV LD_LIBRARY_PATH=/opt/qt/6.10.2/gcc_64/lib
ENV QT_PLUGIN_PATH=/opt/qt/6.10.2/gcc_64/plugins

EXPOSE 8080

CMD ["./Qt6"]
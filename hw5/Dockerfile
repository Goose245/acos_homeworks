FROM debian:bookworm-slim

RUN apt-get update \
    && apt-get install -y --no-install-recommends build-essential cmake bash \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /app

COPY CMakeLists.txt test.sh ./
COPY src/ ./src/
RUN cmake -S . -B build && cmake --build build
CMD ["bash", "test.sh"]
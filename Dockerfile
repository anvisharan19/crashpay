FROM ubuntu:24.04 AS build
RUN apt-get update && apt-get install -y --no-install-recommends \
        g++ cmake ninja-build pkg-config libpqxx-dev nlohmann-json3-dev libcpp-httplib-dev libgtest-dev \
    && rm -rf /var/lib/apt/lists/*
WORKDIR /app
COPY CMakeLists.txt ./
COPY src src
COPY tests tests
# The cache keeps compiled files between builds, so only changed files are compiled again.
RUN --mount=type=cache,target=/app/build \
    cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build \
    && mkdir -p /out && find build -maxdepth 1 -type f -executable -exec cp {} /out/ \;
COPY sql sql

FROM ubuntu:24.04 AS runtime
RUN apt-get update && apt-get install -y --no-install-recommends libpqxx-7.8t64 libcpp-httplib0.14t64 curl \
    && rm -rf /var/lib/apt/lists/* && useradd --system crashpay
COPY docker/keep-running.sh /usr/local/bin/keep-running
COPY --from=build /out/bank-a /out/bank-b /out/crash-lab /usr/local/bin/
RUN chmod +x /usr/local/bin/keep-running
USER crashpay

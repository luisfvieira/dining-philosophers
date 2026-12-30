FROM alpine:3 AS builder

RUN apk add --no-cache \
        build-base \
        cmake

WORKDIR /src

COPY src/CMakeLists.txt src/philosophers.cpp ./

RUN cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && \
    cmake --build build

FROM alpine:3

RUN apk add --no-cache libstdc++

COPY --from=builder /src/build/philosophers /usr/local/bin/philosophers

CMD ["/usr/local/bin/philosophers"]

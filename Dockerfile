# Stage 1 - compile. The gcc image is only used during build and does not enter runtime.
FROM gcc:14-bookworm AS build
WORKDIR /src
RUN apt-get update \
 && apt-get install -y --no-install-recommends cmake git \
 && rm -rf /var/lib/apt/lists/*
COPY CMakeLists.txt .
COPY src/ ./src/
RUN cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j

# Stage 2 - runtime. Minimal Debian image containing only the compiled server binary.
FROM debian:bookworm-slim

ARG COMMIT=dev
ARG BUILT_AT=unknown

LABEL org.opencontainers.image.title="MAP proiect" \
      org.opencontainers.image.authors="Tufis Anne-Marie <anne-marie.tufis@student.upt.ro>" \
      org.opencontainers.image.source="https://github.com/AnneMarieTufis7/map-proiect" \
      org.opencontainers.image.revision="${COMMIT}"

ENV APP_COMMIT=$COMMIT \
    APP_BUILT_AT=$BUILT_AT

RUN useradd --uid 10001 --create-home app
COPY --from=build /src/build/server /usr/local/bin/server
USER app
EXPOSE 8080
CMD ["/usr/local/bin/server"]
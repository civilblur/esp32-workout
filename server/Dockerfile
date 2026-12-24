# Built offline by tools/docker-build.sh from the repo root (R4): the binary embeds protocol/seed.json.
FROM rust:1-alpine AS build
WORKDIR /src/server
COPY server /src/server
COPY protocol /src/protocol
COPY server/docker/cargo-config.toml /src/server/.cargo/config.toml
RUN cargo build --release --offline --locked

FROM alpine:3
RUN adduser -D -H -u 10001 workout && mkdir /data && chown workout /data && chmod 700 /data
COPY --from=build /src/server/target/release/workoutd /usr/local/bin/workoutd
USER workout
ENV WORKOUT_DATA_DIR=/data WORKOUT_LISTEN=0.0.0.0:8787
EXPOSE 8787
VOLUME /data
HEALTHCHECK CMD wget -qO- http://127.0.0.1:8787/api/v1/health || exit 1
ENTRYPOINT ["/usr/local/bin/workoutd"]

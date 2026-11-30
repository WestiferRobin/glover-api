FROM debian:bookworm-slim AS build
RUN apt-get update && apt-get install -y --no-install-recommends g++ make && rm -rf /var/lib/apt/lists/*
WORKDIR /src
COPY Makefile ./
COPY include ./include
COPY src ./src
COPY third_party ./third_party
RUN mkdir -p build && make

FROM debian:bookworm-slim
RUN apt-get update && apt-get install -y --no-install-recommends libstdc++6 && rm -rf /var/lib/apt/lists/*
RUN groupadd --system glover && useradd --system --gid glover --no-create-home --shell /usr/sbin/nologin glover
WORKDIR /app
COPY --from=build --chown=root:root /src/build/glove /app/glove
USER glover:glover
EXPOSE 8000
CMD ["/app/glove","client","--transport","http","--bind","0.0.0.0","--port","8000","--submission","combined","--stream","true"]

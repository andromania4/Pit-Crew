FROM gcc:13-bookworm AS build
WORKDIR /app

COPY src ./src
RUN gcc -std=c11 -O2 -Wall -Wextra -Wpedantic \
    src/web_api.c src/simulation.c src/structures.c src/graph.c src/spatial.c \
    -o PitCrewEngine

FROM debian:bookworm-slim
WORKDIR /app

COPY --from=build /app/PitCrewEngine ./PitCrewEngine
COPY frontend ./frontend

ENV PORT=8765
EXPOSE 8765
CMD ["./PitCrewEngine"]

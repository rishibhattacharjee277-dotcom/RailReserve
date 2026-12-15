FROM gcc:12-bookworm AS builder
WORKDIR /app
COPY backend/ ./backend/
RUN gcc -std=c11 -O2 -Wall -Wextra backend/server.c backend/dsa.c -o RailReserve

FROM debian:bookworm-slim
WORKDIR /app
COPY --from=builder /app/RailReserve ./RailReserve
COPY frontend/ ./frontend/
EXPOSE 8080
CMD ["./RailReserve"]

FROM gcc:13 AS build
WORKDIR /app
COPY sqlite3.c sqlite3.h httplib.h main.cpp ./
RUN gcc -O2 -c sqlite3.c -o sqlite3.o && \
    g++ -std=c++17 -O2 main.cpp sqlite3.o -o messlink -pthread -ldl -static-libstdc++ -static-libgcc

FROM debian:bookworm-slim
WORKDIR /app
COPY --from=build /app/messlink .
COPY public ./public
RUN mkdir -p /app/data
ENV DB_PATH=/app/data/messlink.db
CMD ["./messlink"]

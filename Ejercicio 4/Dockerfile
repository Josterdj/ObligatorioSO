# Linux base
FROM debian:bookworm-slim
# instala el compilador de Ada
RUN apt-get update && apt-get install -y gnat
# carpeta de trabajo dentro del contenedor
WORKDIR /app
# copia tu codigo
COPY src/ ./
# compila los dos programas
RUN gnatmake puerto.adb && gnatmake barco.adb

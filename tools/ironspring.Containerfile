# The image isrun runs Iron Spring PL/I in (binutils for ld):
#   podman build --platform linux/amd64 -t pli-ironspring:local \
#     -f ironspring.Containerfile .
FROM docker.io/library/debian:bookworm-slim
RUN apt-get update && apt-get install -y --no-install-recommends binutils && rm -rf /var/lib/apt/lists/*

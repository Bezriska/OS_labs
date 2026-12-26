ARG BASE_IMAGE=gcc:14-bookworm
FROM ${BASE_IMAGE} AS tools
RUN apt-get -o Dir::Etc::sourcelist=sources.list.d/debian.sources -o Dir::Etc::sourceparts=- update \
    && apt-get -o Dir::Etc::sourcelist=sources.list.d/debian.sources -o Dir::Etc::sourceparts=- install -y --no-install-recommends cmake make python3 \
    && apt-get clean

FROM tools AS project
WORKDIR /work
COPY CMakeLists.txt ./
COPY include/ include/
COPY src/ src/
COPY tests/ tests/
COPY scripts/ scripts/
RUN cmake -S . -B build -DCMAKE_BUILD_TYPE=Release \
    && cmake --build build --parallel \
    && ctest --test-dir build --output-on-failure
CMD ["./build/demo"]

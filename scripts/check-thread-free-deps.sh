#!/usr/bin/env bash
# Builds and consumes the installed thread-free package with FindThreads disabled.
# Checks direct includes in libgomo's compiled sources and installed headers.
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
work="$(mktemp -d)"
trap 'rm -rf -- "$work"' EXIT

without_threads=(-DCMAKE_DISABLE_FIND_PACKAGE_Threads=ON --no-warn-unused-cli)
cmake -S "$root" -B "$work/build" -G Ninja "${without_threads[@]}" \
    -DCMAKE_INSTALL_LIBDIR=lib -DGOMO_ENABLE_THREADS=OFF -DBUILD_TESTING=OFF \
    -DGOMO_WARNINGS_AS_ERRORS=ON
cmake --build "$work/build" --parallel "${CMAKE_BUILD_PARALLEL_LEVEL:-2}"
cmake --install "$work/build" --prefix "$work/prefix" >/dev/null

cmake -S "$root/tests/dist" -B "$work/consumer" -G Ninja "${without_threads[@]}" \
    "-Dpackage_dir=$work/prefix/lib/cmake/libgomo" -Dexpect_threads=OFF -Dexpect_process=OFF
cmake --build "$work/consumer"
ctest --test-dir "$work/consumer" --output-on-failure --no-tests=error

# Ninja lists the local headers reached from each translation unit, including private headers.
ninja -C "$work/build" -t deps > "$work/deps"
sources=()
while IFS= read -r path; do
    case "$path" in
        "$root/"*|"$work/build/"*) sources+=("$path") ;;
    esac
done < <(sed -n 's/^    //p' "$work/deps" | sort -u)
if [ "${#sources[@]}" -eq 0 ]; then
    echo "check-thread-free-deps: no compiled sources found" >&2
    exit 1
fi
mapfile -d '' -t headers < <(find "$work/prefix/include/gomo" -type f -print0)
forbidden='(thread|mutex|shared_mutex|condition_variable|future|atomic|stop_token|semaphore|latch|barrier|pthread\.h|threads\.h|unistd\.h|windows\.h|sys/[^">]*|fcntl\.h|poll\.h|spawn\.h|signal\.h|csignal|process(\.h)?)'
if grep -En "^[[:space:]]*#[[:space:]]*include[[:space:]]*[\"<]$forbidden[\">]" \
    "${sources[@]}" "${headers[@]}"; then
    echo "check-thread-free-deps: forbidden thread or process include" >&2
    exit 1
else
    [ "$?" -eq 1 ] || exit 1
fi
if grep -En -- '-pthread|-lpthread|Threads::Threads' \
    "$work/build/build.ninja" "$work/consumer/build.ninja"; then
    echo "check-thread-free-deps: forbidden thread link dependency" >&2
    exit 1
else
    [ "$?" -eq 1 ] || exit 1
fi
echo "check-thread-free-deps: OK"

# Build FM1 Blueberry

The tested build uses Python 3.12 and Pillow, the separately installed JieLi 20260730.1 Linux x86-64 toolchain, and the project linker scripts. On macOS it uses the locally installed Docker service with an amd64 Debian Bookworm image. Point `JIELI_TOOLCHAIN` to the directory containing `pi32v2/` and `common/`. Obtain the compiler directly from [JieLi](https://pkgman.jieliapp.com/s/linux-toolchain). Set `JIELI_DOCKER=1` to use the container and configure the Docker endpoint for your installation.

```sh
FELUCCA_LOGO_TEXT=1 python3 tools/build.py
```

The build generates tables, compiles the application and checks flash fit, RAM use and the pinned application entry stub. It outputs `build/felucca.bin`. See [third-party notices](THIRD_PARTY.md).

The distributed firmware package wraps the exact rebuilt application. The packaging utility, SDK files and proprietary compiler are external tools. The tested package used the three independently hash-verified JieLi AC79 SDK files from tag `AC79NN_SDK_V1.2.1_2023-12-13`.

## Run the sampled kit host check

After generating the build headers, use Clang with address and undefined behavior sanitizers.

```sh
cc -O1 -g -ffp-contract=off -Ibuild/gen -Ifirmware/src -Ifirmware/hal \
  -fsanitize=address,undefined -fno-sanitize=shift-base,signed-integer-overflow \
  -fno-sanitize-recover=all tests/breaks_test.c -lm -pthread -o build/breaks-test
build/breaks-test
CORES=2 CHAOS=3 build/breaks-test
```

Run the two sample credit checks with `python3 tests/test_rhythm9.py` and `python3 tests/test_kit_sources.py`. Both use the checked-in bank and require no sample library.

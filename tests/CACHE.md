# Bounded viewer preview cache

This is the optional cache build on top of the viewer memory policy. It does not alter CLI/PNG export behavior or the serialized settings format. UI controls are under **ENGINE → Preview cache**. Reuse can be disabled or cleared at any time; **RESET ALL** clears the cache too.

## What is reusable

- A maximum of four recent, fully completed RGBA previews in an 8 MiB LRU budget. The viewer and preview save worker share immutable image storage; there is no extra full-frame copy just to keep an image in the cache.
- The latest compatible complete numerical result in a 24 MiB budget: escape iteration, norm and escape status for Normal; unfiltered energy/spectrum for Light Flame and Buddhabrot; unfiltered weighted RGB/density for IFS.
- Normal palettes, Lake and Ignore Iter can recolor existing numerical data. Light Flame/Buddhabrot can reuse data for palette, exposure, gamma and filtering. IFS can reuse for tone mapping or filtering, but palette and structural/orbit color changes invalidate its RGB histogram.

Exact equality keys include the actual preview dimensions and camera aspect, native bit patterns (including signed zero), exact fixed-point coordinate strings, dimension, precision, equation text, constants, escape radius, iterations, renderer, seed, sample/chain offsets, progressive plan, sampling and transform settings, and CPU thread setting. Actual palette contents are compared, not a short hash or JSON filename. These are conservative keys: some unused settings may cause extra misses.

No partial or canceled preview enters the cache. Changing the equation, camera, precision, iteration count, sample count or other numerical dependency forces a new numerical render. No transformed/approximated cache data or arbitrary orbit history is reused across viewports; expressions can depend on pixel coordinates and per-orbit random streams. Increasing a progressive sample budget does not resume from an old cache because the sampling/accumulation schedule may differ.

Cache entries and generation are protected by a mutex. Clearing/disabling invalidates in-flight insertion tickets without mutating an image or histogram still read by a worker. Save Preview uses the actual displayed frame's state, not the current pending UI state. Full PNG export always renders fresh.

32 MiB is a combined budget for retained cache entries, including vector capacity and conservative metadata accounting; not a process RSS/peak limit. The displayed image, textures, in-flight render data, filtering, PNG encoding and allocator/driver overhead are separate. Large items are bypassed instead of enlarging the budget. For example an IFS histogram at 1024×1024 is already 32 MiB and cannot be cached as raw data; a completed RGBA frame may still fit the image budget. Clearing does not destroy the currently displayed frame.

## Run tests

```sh
cmake --preset test
cmake --build build/test --target test_preview_cache benchmark_preview_cache --parallel 2
./build/test/bin/test_preview_cache
./build/test/bin/benchmark_preview_cache 24 6
```

The benchmark runs fresh background threads like the UI, measures median render/recolor/cache retrieval time (not SDL texture upload or thread creation), and then submits repeated mixed preview requests. The sample below used 384×384 previews, 96 iterations, six requested CPU threads, a simple equation and two samples/pixel (32768 IFS chains). Recolor timing varies with filter and precision.

| Rendering mode | No cache | Cold capture | Appearance reuse | Exact frame hit |
|---|---:|---:|---:|---:|
| Normal | 7.318 ms | 7.905 ms | 0.402 ms | 0.003 ms |
| Light Flame | 99.852 ms | 97.866 ms | 4.525 ms | 0.004 ms |
| Buddhabrot | 33.554 ms | 34.233 ms | 3.311 ms | 0.004 ms |
| IFS | 27.386 ms | 27.165 ms | 7.994 ms | 0.007 ms |

In 288 mixed requests alternating 512×512 and 384×384, sampled post-render RSS alternated around 15.2 and 9.9 MiB, without a rising trend. Maximum retained cache was 12.0 MiB. After clearing the cache and releasing the displayed frame, RSS was 3.1 MiB; glibc live heap was 96 KiB. These are headless measurements, not whole-viewer memory or performance guarantees.

Correctness: 21 single-thread direct render hashes agreed across the preceding source, memory-only version, and cache version. Cache tests compare complete RGBA bytes with independent fresh renders across native/fixed precisions, dimensions, invalid arithmetic, RNG, density modes and progressive/adaptive sampling. They also cover 35 raw dependency mutations, signed-zero/exact camera keys, eviction, over-budget requests, cancellation and concurrent clear/disable, immutable display/save snapshots and multithread switching. The existing core, numerical, camera, parser, IFS, RNG, validation, CLI and preset/metadata tests were exercised. AddressSanitizer and UndefinedBehaviorSanitizer completed the cache suite with leak detection disabled because LeakSanitizer cannot run in the restricted environment. No SDL3/ImGui or CMake was available here, so the actual GUI and Windows deployment still require a local build/test.

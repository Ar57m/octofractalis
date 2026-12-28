# Viewer memory policy and stress test

On glibc Linux, the viewer configures two allocator arenas and a 256 KiB large-allocation threshold before SDL initialization. Large blocks can then be unmapped when released rather than accumulating in thread arenas. After a render or save job, free pages are trimmed once after 750 ms of inactivity; the viewer does not trim every frame or while a job is running.

Existing relevant glibc environment overrides are respected. To use the system allocator defaults (and disable the viewer's idle trim), launch:

```sh
OCTO_MEMORY_POLICY=system ./build/release/bin/octofractalis
```

The setting affects only the viewer process. The CLI and calculator are unchanged. Windows, Termux and other non-glibc platforms compile the policy as a no-op; they retain their own allocators. No artificial working-set trimming is used on Windows.

Other changes: non-progressive IFS filters its owned histogram in place, so it needs one fewer full RGB histogram. Preview exports share an immutable image snapshot with the viewer, avoiding a full image copy. Texture replacement preserves the previous texture if a new-size upload fails.

## Reproducible headless test

```sh
cmake --preset test
cmake --build build/test --target memory_stress --parallel 2
./build/test/bin/memory_stress 36 6
OCTO_MEMORY_POLICY=system ./build/test/bin/memory_stress 36 6
```

Arguments: number of rounds (four renders each), CPU thread limit. Normal, Light Flame, Buddhabrot and IFS alternate between 512×512 and 384×384 with a fresh thread per render. On glibc Linux, the test applies the viewer policy and simulates idle release after each round without the real UI delay. RSS is sampled after completed renders, not during the render's working-memory peak.

In one 144-render comparison with six requested threads, system-default maximum sampled idle RSS was 96.5 MiB; the viewer policy reduced this to 3.0 MiB. Median of the final 12 rounds was 44.8 vs 2.9 MiB; total time was 3.76 vs 3.92 s. Results vary by CPU, allocator and render workload. The actual viewer also retains the displayed image, SDL textures, driver resources and UI state.

The arena limit and mapping threshold are glibc tuning, not a leak detector or process memory cap. SDL3/ImGui and CMake were unavailable in the test environment; actual Windows/Linux GUI builds, display-driver allocations and full-image peak memory remain to be checked locally.

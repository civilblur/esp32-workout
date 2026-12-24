# Toolchain

How to set up and pin the build tools for ESP32-S3 firmware, and how the device compiler differs from the compiler
on your computer. Most code that compiles and passes tests on the host also compiles for the device, but not all of
it: the device's integer types differ, its compiler warns about different things and treats those warnings as
errors, and its hardware has no double-precision floating point. These rules keep the two builds in step.

## Rules

### Pin the exact ESP-IDF release and install it with the project

Use one exact ESP-IDF release (a patch version, not "5.x"), install it and its tools inside the project's ignored
build folder rather than in a shared location in your home folder, and point every script at that copy. Use the
`esptool.py` that ships with it instead of installing another. Let every working copy of the repository (worktrees,
branches) use the same installation and the same component download cache.

**Why:** driver behaviour changes between ESP-IDF releases, and findings like "this option breaks the RGB panel" are
true for one version only. A project-local install also means a second project on the same computer cannot change
your toolchain under you.

**Mistake it prevents:** a build that changes behaviour after an unrelated update, or a flash done with an esptool
version the ESP-IDF scripts were not written for.

### Pin every dependency and commit the lock file

For ESP-IDF registry components, give each one a version range in its `idf_component.yml`, limit `idf` itself to the
minor release you use, build once after any change, and commit the updated `dependencies.lock`. For libraries the
host tests or the simulator download, pin each by URL and SHA-256 and keep the downloads in one shared cache, so a
build works offline and a changed archive fails loudly.

**Why:** the lock file is what makes two builds of the same commit use the same code. A hash check is the only way to
know a re-download is the same file.

**Mistake it prevents:** a component quietly upgraded on the next fresh build, or a build that fails because a
registry or a download host is unreachable.

### Keep shared libraries at the same version on the device and the host

When the same library runs in the firmware and in a host build (the UI library in a simulator, a JSON parser in the
tests), pin it to the same version in both, with a range narrow enough to stop minor-version drift. Keep its
configuration in step too: if the device configures it through `sdkconfig` and the host through a header, change both
together. When another component needs a newer version than you pin, prefer a small, commented shim over letting the
two builds diverge.

**Why:** the point of a simulator or host test is that it runs the same code as the device. A different library
version makes every result from it doubtful.

**Mistake it prevents:** a screen that looks right in the simulator and wrong on the device because one build has a
newer UI library.

### Run a device build before calling any change done

The host build and the device build use different compilers with different warnings. ESP-IDF compiles with `-Wall
-Werror` using the Xtensa GCC toolchain, which flags code the host compiler accepts. A change is done only when the
device build passes, not when the host tests and simulator pass. This matters most after resolving a merge conflict
in device-only files (hardware adapters, the startup code), which host checks never compile.

**Why:** host tests and a simulator compile only the code that runs on the host. Device-only code, and device-only
warnings in shared code, are checked by nothing else.

**Mistake it prevents:** a change reported as finished that fails the next device build, or a lost brace in a merge
resolution that passes every host check.

### Write explicit types in min, max and clamp: fixed-width integers differ on Xtensa

On the ESP32-S3's Xtensa toolchain, `int32_t` is `long` and `uint32_t` is `unsigned long`, while `size_t` is
`unsigned int`. On a 64-bit host they are `int`, `unsigned int` and `unsigned long`. Templates that deduce one type
from two arguments then fail on one platform and not the other: `std::max(0, value)` with an `int32_t` value,
`std::min(a_size_t, a_uint32_t)`, or a braced list `{0, value}` in a range-for. Name the type: `std::max<int32_t>(0,
value)`, `std::min<size_t>(…)`, `std::array<int32_t, 2>{…}`.

**Why:** an `int` literal and an `int32_t` are the same type on the host and different types on the device, so the
host compiler cannot catch this.

**Mistake it prevents:** code that passes every host check and then fails the device build with "no matching
function for call to max".

### Rewrite code that trips GCC's flow warnings instead of silencing them

The device's GCC reports some warnings from what the optimiser sees after inlining, so they appear in the optimised
device build and not in the host build. Two seen in practice are false positives that still fail the build under
`-Werror`. `maybe-uninitialized` fires on a `std::optional` built from a ternary (`cond ? std::optional(x) :
std::nullopt`) or on an optional holding a pair; hold plain values with a sentinel and a `bool` instead.
`stringop-overflow` fires on `std::vector::push_back` growth of small structs; build the values in a fixed
`std::array` and construct the vector from it. Keep `-Werror` on and change the code.

**Why:** these rewrites are short and make the code no worse. Turning the warning off would also hide the real
uninitialised reads and overflows the warning exists to catch.

**Mistake it prevents:** a working, tested feature that will not build for the device, or a pragma that later hides a
real bug.

### Size formatting buffers for any value of the type

GCC's `format-truncation` check works out the longest text a `snprintf` could write from the argument types, not from
the values you expect. Give each buffer room for the longest value of its type, for example 16 bytes for an
`unsigned` and 24 for a `size_t`.

**Why:** the check is part of `-Wall` and therefore an error in an ESP-IDF build. A buffer sized for "two digits" is
too small as far as the compiler can tell.

**Mistake it prevents:** a `char[8]` for `"%02u"` that the host accepts and the device build refuses.

### Use integer or single-precision maths in hot paths

The ESP32-S3's floating-point unit handles single precision only; `double` arithmetic is emulated in software and is
many times slower. In anything that runs per pixel, per sample or every frame, use integer fixed-point maths (for
example opacity in 1/256 steps) or `float`, and keep `double` and its functions out. Watch for literals like `0.5`,
which are `double` and pull a whole expression into software emulation.

**Why:** a loop over a 480 × 480 image runs 230,400 times; a slow inner expression turns into a visible pause on the
screen.

**Mistake it prevents:** porting a host-tested blend or fade with `double` and getting a stall each time it runs on
the device.

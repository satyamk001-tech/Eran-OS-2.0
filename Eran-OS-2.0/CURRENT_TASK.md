# Current task

Milestone 7 extended the compact ISO with keyboard layouts and Text Editor, added disk eligibility checks, and exercised the desktop with a virtual USB tablet. The installed disk booted under UEFI and BIOS with the same persistent Desktop file.

**Blocked** — the next release gate is the full Debian 13 live-build. The local host runs Ubuntu, lacks a privileged Debian builder and has roughly 2 GiB free. The new six-launcher staging test passed. Do not use the compact Ubuntu root tree as a Debian build environment.

The current compact ISO and SHA-256 are in `dist/`. Start with [test results](TEST_RESULTS.md), [remaining work](NEXT_STEPS.md) and the [roadmap](ROADMAP.md).

# Release checks

## Checks completed on the build host

- Cross-compiled the x64 desktop app and installer using Zig 0.13.0 and C++17.
- Verified the exact app executable occurs inside the installer payload.
- Ran the core tests on Linux for counter resets, missing values, CSV, bounded history, process identity, chart intervals and statistics.
- Ran the SQLite tests on Linux for persistence, grouping, missing values, retention, deletion and alert timing.
- A single optimized Linux run of the statistics benchmark took about 10 ms for 10,000 summaries. This is a microbenchmark and does not measure the Windows app's resource consumption.

## Windows checks still needed

1. Start the portable app. Change themes, resize and maximize. Hover over a chart. Confirm the reading follows the pointer.
2. Compare CPU and memory trends with Task Manager during normal use. Sampling methods can differ.
3. Open a new empty Notepad window. Find it under Processes. Try Show file. Cancel a close request and confirm it stays open. Only test the confirmed action on a disposable empty window.
4. Leave recording on for at least 65 seconds. Reopen the app and inspect History. Export CSV, then disable recording and confirm new entries stop.
5. Check visual alerts at a threshold below typical RAM usage if available. Check that sound can be disabled and preferences survive restart.
6. Close the portable app. Install with Setup, launch from Start, then test removal if desired. The installer and app are unsigned.

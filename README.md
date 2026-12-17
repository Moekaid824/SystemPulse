# SystemPulse

A Windows desktop monitor for investigating slowdowns. If a browser starts lagging, you can check CPU and memory side by side, sort processes by usage, then look back at the last hour to see when the spike began.

Built with C++17, Win32, GDI, Windows performance counters and SQLite. No account, network service or administrator access is required.

## Desktop preview

![SystemPulse running on Windows with a CPU chart and sortable processes](docs/overview.webp)

The Overview shows CPU, memory, GPU, disk and network readings alongside a searchable process list. Hover over the chart to inspect a sample. Open History to review up to seven days of saved readings.

## Run on Windows 10 or 11, x64

The [v1.0.0 release](https://github.com/Moekaid824/SystemPulse/releases/tag/v1.0.0) provides source code. Follow the [build instructions](#build-and-verify) below. After compiling, open `build/Release/SystemPulse.exe` directly or use `build/Release/SystemPulse-Setup.exe` for a Start menu shortcut. Both use the same local settings. Unsigned builds may be restricted by Windows application security policies.

## Using the monitor

| View | Controls |
| --- | --- |
| Overview | Choose a resource on the left. Hover over the graph for a timestamp and value. Switch between 1, 5 and 15 minutes in the toolbar. |
| Performance | Expand the same graph and compare low, mean and peak readings. |
| Processes | Type a name or PID. Escape clears the search. Click a heading to sort or a row to track it. Scroll with the wheel or Page Up and Page Down. |
| History | Switch between 1 hour, 24 hours and 7 days. The resource list shows averages for the selected range. |
| Settings | Choose Graphite or Paper, pin the window, set a threshold, enable sound, change recording preferences or clear history. |

**Pause** freezes the live display and stops adding readings until resumed. The sampling thread keeps running. **Export CSV** exports the selected history range on the History tab. Elsewhere it exports up to 3,600 live readings. Timestamps in exports and chart details use UTC. The title area shows local time.

**Show file** selects the executable in Explorer. **Close window** asks for confirmation before sending a normal close request to one visible application window. Save your work first. The app may refuse, show a prompt or continue running in the background. **Dismiss** only hides the details panel. Some processes have no accessible window.

## Local storage

The app records one system snapshot every 30 seconds by default. Settings can disable recording. The local SQLite database stores timestamps, CPU, RAM, GPU, disk and network readings. Process names and paths stay out of the database and reports. The process details panel can show your Windows username in a path, so dismiss it before taking public screenshots.

- %LOCALAPPDATA%\SystemPulse\history.sqlite contains readings. Records older than seven days are pruned on startup and during recording. Closing the app stops collection.
- %LOCALAPPDATA%\SystemPulse\settings.ini stores preferences.
- Hourly charts group samples into 30-second intervals. Daily charts use five-minute averages and weekly charts use half-hour averages. Low and peak values in History refer to these buckets. Brief spikes between snapshots can be missed. Empty periods are gaps. CSV output skips empty buckets.
- Live charts are spaced by sample index at a target of one second. An alert requires three consecutive readings at or above the selected CPU or RAM threshold. The taskbar flashes when the app is in the background. Sound is optional. The alert resets when both readings fall below the threshold.

## Design

The worker in src/monitor.cpp samples system counters and enumerates processes. It transfers ownership of each frame to the window through a posted message. The UI owns the bounded live history, draws with a double buffer and updates SQLite. Shutdown signals the worker, joins it and releases queued frames. The desktop app loads winsqlite3.dll from the system directory. Live monitoring can continue when storage is unavailable.

CPU usage uses changes in kernel, user and idle time. Windows kernel time includes idle time. Per-process CPU uses the change in CPU time divided by elapsed time and logical processor count. Matching the PID and creation time avoids attaching an old sample to a reused PID. The first CPU reading needs a baseline.

GPU shows the busiest engine. Disk combines reads and writes. Network sums both directions across interfaces, which may include virtual adapters. Working sets may share pages. The bars compare memory to the largest visible match. Missing counter values are shown as dashes. Processor groups on machines with more than 64 logical processors can limit CPU coverage.

## Build and verify

Use Visual Studio 2022 with Desktop development with C++, the Windows SDK and CMake. Open PowerShell in the source folder. Use a clean build for release packaging so the setup resource embeds the current executable.

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release --clean-first
ctest --test-dir build -C Release --output-on-failure
.\build\Release\benchmark.exe
.\build\Release\SystemPulse.exe
```

The installer is in the same Release directory. The included icon is prebuilt. Python is only needed to regenerate it. The code in tests/benchmark.cpp measures 10,000 summary calculations over 900 samples. This measures the statistics function alone.

On Linux with the SQLite shared library installed, use CMake to build the platform-independent tests and benchmark. The desktop UI requires Windows.

GitHub Actions builds the app and setup, runs both test suites, checks window startup and shutdown, then uploads artifacts. See VERIFY.md for manual checks before publishing.

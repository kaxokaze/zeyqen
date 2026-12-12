<div align="center">

  <table align="center" border="0" cellpadding="18" cellspacing="0">
    <tr>
      <td align="center" bgcolor="#ffffff">
        <img src="./assets/branding/zeyqen-wordmark.webp" alt="ZEYQEN wordmark" width="400" />
      </td>
    </tr>
  </table>

  <br />

  <a href="https://github.com/DenverCoder1/readme-typing-svg">
    <img
      src="https://readme-typing-svg.demolab.com?font=JetBrains+Mono&weight=500&size=18&duration=2800&pause=1100&color=93032E&center=true&vCenter=true&width=620&height=42&lines=Downloads%2C+minus+the+noise.;Built+for+Windows.;Less+clutter.+More+control."
      alt="Downloads, minus the noise. Built for Windows. Less clutter. More control."
    />
  </a>

  <p><strong>A Windows-first download manager.</strong></p>

  <p>
    <img alt="Project status: architecture and development" src="https://img.shields.io/badge/status-architecture%20%26%20development-93032E?style=flat-square&labelColor=151515" />
    <img alt="Platform: Windows" src="https://img.shields.io/badge/platform-Windows-93032E?style=flat-square&labelColor=151515" />
    <img alt="Core language: C++23 candidate" src="https://img.shields.io/badge/core-C%2B%2B23%20candidate-93032E?style=flat-square&labelColor=151515" />
  </p>

</div>

---

## The idea

Downloads should not feel like work.

ZEYQEN is being designed as a Windows-first download manager. It aims to make downloads fast, reliable and easy to manage. The engine should handle connection tuning, retries, file writing and recovery without asking users to understand those details.

**The product rule is simple: correctness first, reliability second, speed third.**

## Product direction

The first release is focused on normal HTTP and HTTPS file downloads.

The core scope is:

- Single- and multi-connection downloads.
- Automatic connection and block scheduling.
- Safe pause, resume and crash recovery.
- File identity checks to prevent mixed-version downloads.
- Clear progress, speed, ETA and failure details.
- Queue management and a terminal-first workflow.
- Browser handoff that does not lose the browser's original download if ZEYQEN cannot accept it.

Torrent, FTP/SFTP, NZB/Usenet, HLS/DASH, video extraction, cloud synchronisation and non-Windows platforms are outside the initial scope.

The goal is to compete on measured speed, reliability and resource use. Performance claims will only be made after repeatable tests.

## In-progress files

ZEYQEN will use the **.zey** suffix for an incomplete download.

Example:

    archive.zip.zey

The .zey file is a staging file. It is not the completed download and must not be treated as one.

- It remains available when a download is paused or interrupted.
- ZEYQEN uses saved metadata to validate and recover its progress.
- The engine must confirm file identity and durable progress before it resumes.
- After the download passes verification, ZEYQEN publishes the final file as **archive.zip**.
- An existing destination must never be overwritten without the user's permission.

The exact recovery and final-placement rules will be tested before they are considered complete.

## Terminal interface

ZEYQEN's terminal interface will use **[OpenTUI](https://opentui.com/)**, the native terminal UI library used by [OpenCode](https://opencode.ai/).

The intended experience is a polished, keyboard-first interface with clear panels, focused navigation, useful status views and consistent shortcuts. The goal is to learn from OpenCode's interaction quality, not to copy its product interface.

OpenTUI has a native Zig core and a C API. ZEYQEN is a C++ project, so the planned integration is through a small C++ adapter around that API. The OpenTUI C ABI is currently experimental. Windows linking, terminal input, resize handling, cleanup and release dependencies must pass a prototype before the integration is locked.

For coding agents, the official OpenTUI skill can be installed with:

    npx skills add https://opentui.com --skill opentui

OpenTUI documentation: [opentui.com/docs](https://opentui.com/docs/).

## Technology direction

The architecture is being redesigned from first principles. The following is the current evaluation direction, not a claim that every choice has passed its tests.

| Area | Current direction |
| --- | --- |
| Core language | C++23 with MSVC |
| Build system | CMake and Ninja |
| HTTP transport | WinHTTP asynchronous API; compare with libcurl Multi |
| TLS | Schannel through the selected Windows HTTP transport |
| File operations | Native Windows file APIs and bounded asynchronous writes |
| Download metadata | SQLite durability prototype; compare with an append-only journal |
| Terminal UI | OpenTUI through its native C API |
| Browser connection | Native Messaging |
| Browser extension | TypeScript, developed and tested as source |
| Installer and release packaging | Final release stage only |

The transport, storage and OpenTUI integration choices must pass small Windows prototypes and fault-injection tests before they become permanent architecture decisions.

## Development and release workflow

Development starts with source code, tests and local verification.

- Build and test the application in small, independent stages.
- Use local debug builds when required to run and verify tests.
- Develop browser integration as source and test it in an unpacked development mode when needed.
- Do not create release executables, packaged browser extensions, installers or updater bundles during normal development.
- Create distributable executables, browser extension packages, installers and update artifacts only after the final build, verification and release gates pass.

A local debug build is a test tool. It is not a release package.

## Engineering principles

- **Correctness before speed** — never trade file integrity for a faster progress display.
- **Safe recovery** — interrupted downloads must resume only from data that is proven safe.
- **No silent failure** — report what failed and what the user can do.
- **Resource limits** — bound memory, buffers, threads, handles and active connections.
- **No surprise overwrite** — preserve existing files unless the user chooses replacement.
- **No auto-execution** — downloaded files are never opened or executed automatically.
- **Privacy by default** — no URL telemetry.
- **Evidence-based performance** — benchmark under controlled, repeatable conditions.

## Project status

**Architecture reset — planning and feasibility stage.**

The previous architecture is not treated as final. The next work is to complete the product requirements, test the candidate technologies on Windows, and record the architecture decisions before building the download engine.

No release binaries, browser packages or installers are being produced at this stage.

---

<div align="center">

  <h3>LESS NOISE. MORE CONTROL.</h3>

  <sub>808s &amp; daydreams.</sub>
  <br />
  <sub>Built by <a href="https://github.com/kaxokaze">kaxokaze</a>.</sub>

</div>
